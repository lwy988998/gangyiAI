"""唯一自编例文的实际CMake嵌入和坏资料拒绝；失败不能替换旧生成头。"""
from contextlib import contextmanager
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BEGIN, END = '/* GY_CLOZE_JSON_BEGIN */', '/* GY_CLOZE_JSON_END */'


@contextmanager
def project():
    directory = Path(tempfile.mkdtemp(prefix='gangyi-cloze-build-')).resolve()
    try:
        (directory / 'public').mkdir()
        shutil.copy2(ROOT / 'public/cloze-example-data.js', directory / 'public/cloze-example-data.js')
        (directory / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(cloze_check NONE)\n'
            + f'include("{(ROOT / "cmake/ClozeExample.cmake").as_posix()}")\n', encoding='utf-8')
        yield directory
    finally:
        if directory.parent != Path(tempfile.gettempdir()).resolve() or not directory.name.startswith('gangyi-cloze-build-'):
            raise RuntimeError('拒绝清理专用临时测试目录以外的路径')
        shutil.rmtree(directory)


def configure(folder):
    return subprocess.run(['cmake', '-S', str(folder), '-B', str(folder / 'build')], capture_output=True,
        text=True, encoding='utf-8', errors='replace', timeout=30)


class ClozeBuildTests(unittest.TestCase):
    def test_valid_example_is_the_exact_embedded_source(self):
        with project() as folder:
            result = configure(folder)
            self.assertEqual(result.returncode, 0, result.stderr)
            script = (folder / 'public/cloze-example-data.js').read_text(encoding='utf-8')
            raw = script.split(BEGIN)[1].split(END)[0].strip()
            header = (folder / 'build/generated/cloze_example_data.hpp').read_text(encoding='utf-8')
            self.assertIn(raw, header)
            self.assertEqual(json.loads(raw)['id'], 'cloze-connectors-20261204-v1')

    def test_private_fields_and_bad_metadata_preserve_the_old_header(self):
        mutations = [(key, lambda data, key=key: data.update({key: None})) for key in
            ('answer', 'answers', 'correctAnswer', 'correctAnswers', 'solution', 'solutions', 'score',
             'expectedChoices', 'correctOptionIds', 'assessmentCriteria')]
        mutations += [('option_answer', lambda data: data['options'][0].update(correct=True)),
                      ('schema_bool', lambda data: data.update(schemaVersion=True)),
                      ('wrong_version', lambda data: data.update(id='other-example')),
                      ('missing_fragment', lambda data: data['fragments'].pop()),
                      ('raw_delimiter', lambda data: data['fragments'].__setitem__(0, ')GY_CLOZE')),
                      ('wrong_source', lambda data: data.update(sourceUrl='https://example.org'))]
        with project() as folder:
            self.assertEqual(configure(folder).returncode, 0)
            header = folder / 'build/generated/cloze_example_data.hpp'
            before = header.read_bytes()
            file = folder / 'public/cloze-example-data.js'
            script = file.read_text(encoding='utf-8')
            prefix, rest = script.split(BEGIN)
            raw, suffix = rest.split(END)
            for name, mutate in mutations:
                with self.subTest(case=name):
                    data = json.loads(raw)
                    mutate(data)
                    file.write_text(prefix + BEGIN + json.dumps(data, ensure_ascii=False) + END + suffix, encoding='utf-8')
                    self.assertNotEqual(configure(folder).returncode, 0)
                    self.assertEqual(header.read_bytes(), before)

    def test_missing_duplicate_or_reordered_markers_are_rejected(self):
        with project() as folder:
            file = folder / 'public/cloze-example-data.js'
            original = file.read_text(encoding='utf-8')
            cases = [original.replace(BEGIN, ''), original.replace(END, ''), original + BEGIN,
                     original + END, original.replace(BEGIN, 'PLACEHOLDER').replace(END, BEGIN).replace('PLACEHOLDER', END)]
            for index, case in enumerate(cases):
                with self.subTest(case=index):
                    file.write_text(case, encoding='utf-8')
                    self.assertNotEqual(configure(folder).returncode, 0)


if __name__ == '__main__':
    unittest.main()
