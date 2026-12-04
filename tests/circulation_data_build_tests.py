"""事实表到C++的真实CMake构建：有效闭环与拒绝坏资料，失败不替换旧生成头。"""
from contextlib import contextmanager
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BEGIN, END = '/* GY_CIRCULATION_JSON_BEGIN */', '/* GY_CIRCULATION_JSON_END */'


@contextmanager
def project():
    directory = Path(tempfile.mkdtemp(prefix='gangyi-circulation-build-')).resolve()
    try:
        (directory / 'public').mkdir()
        shutil.copy2(ROOT / 'public/circulation-data.js', directory / 'public/circulation-data.js')
        (directory / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(circulation_check NONE)\n'
            + f'include("{(ROOT / "cmake/CirculationData.cmake").as_posix()}")\n', encoding='utf-8')
        yield directory
    finally:
        if directory.parent != Path(tempfile.gettempdir()).resolve() or not directory.name.startswith('gangyi-circulation-build-'):
            raise RuntimeError('拒绝清理临时测试目录之外的路径')
        shutil.rmtree(directory)


def configure(folder):
    return subprocess.run(['cmake', '-S', str(folder), '-B', str(folder / 'build')], capture_output=True,
        text=True, encoding='utf-8', errors='replace', timeout=30)


class CirculationBuildTests(unittest.TestCase):
    def test_valid_data_is_the_embedded_source(self):
        with project() as folder:
            result = configure(folder)
            self.assertEqual(result.returncode, 0, result.stderr)
            script = (folder / 'public/circulation-data.js').read_text(encoding='utf-8')
            raw = script.split(BEGIN)[1].split(END)[0].strip()
            header = (folder / 'build/generated/circulation_data.hpp').read_text(encoding='utf-8')
            self.assertIn(raw, header)
            self.assertIn('human-double-circulation-20261204-v1', header)

    def test_bad_graph_or_metadata_keeps_the_old_header(self):
        def wrong_next(data):
            data['nodes'][0]['nextId'] = 'left_atrium'

        def duplicate(data):
            data['nodes'][1]['id'] = data['nodes'][0]['id']

        def missing(data):
            data['nodes'].pop()

        def wrong_model(data):
            data['model'] = 'fetal_model'

        def raw_delimiter(data):
            data['nodes'][0]['note'] = ')GY_CIRCULATION'

        for mutate in (wrong_next, duplicate, missing, wrong_model, raw_delimiter):
            with self.subTest(case=mutate.__name__), project() as folder:
                self.assertEqual(configure(folder).returncode, 0)
                header = folder / 'build/generated/circulation_data.hpp'
                before = header.read_bytes()
                file = folder / 'public/circulation-data.js'
                script = file.read_text(encoding='utf-8')
                prefix, rest = script.split(BEGIN)
                raw, suffix = rest.split(END)
                data = json.loads(raw)
                mutate(data)
                file.write_text(prefix + BEGIN + json.dumps(data, ensure_ascii=False) + END + suffix, encoding='utf-8')
                self.assertNotEqual(configure(folder).returncode, 0)
                self.assertEqual(header.read_bytes(), before)

    def test_missing_or_duplicate_markers_are_rejected(self):
        for suffix in (BEGIN, END):
            with self.subTest(marker=suffix), project() as folder:
                file = folder / 'public/circulation-data.js'
                file.write_text(file.read_text(encoding='utf-8') + suffix, encoding='utf-8')
                self.assertNotEqual(configure(folder).returncode, 0)


if __name__ == '__main__':
    unittest.main()
