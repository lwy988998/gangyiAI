"""固定地图来源、生成结果及普通CMake构建的篡改拒绝回归。"""
from contextlib import contextmanager
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@contextmanager
def project():
    directory = Path(tempfile.mkdtemp(prefix='gangyi-map-assets-')).resolve()
    try:
        shutil.copytree(ROOT / 'public/vendor/natural-earth', directory / 'public/vendor/natural-earth')
        shutil.copy2(ROOT / 'public/geography-coastline-data.js', directory / 'public/geography-coastline-data.js')
        (directory / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(map_check NONE)\n'
            + f'include("{(ROOT / "cmake/GeographyAssets.cmake").as_posix()}")\n', encoding='utf-8')
        yield directory
    finally:
        if directory.parent != Path(tempfile.gettempdir()).resolve() or not directory.name.startswith('gangyi-map-assets-'):
            raise RuntimeError('拒绝清理测试临时目录之外的路径')
        shutil.rmtree(directory)


def generate(folder):
    return subprocess.run([sys.executable, '-B', str(ROOT / 'scripts/generate_coastline_data.py'), '--root', str(folder), '--check'],
        capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=30)


def configure(folder):
    return subprocess.run(['cmake', '-S', str(folder), '-B', str(folder / 'build')], capture_output=True,
        text=True, encoding='utf-8', errors='replace', timeout=30)


class GeographyAssetsTests(unittest.TestCase):
    def test_fixed_sources_and_derived_file(self):
        with project() as folder:
            result = generate(folder)
            self.assertEqual(result.returncode, 0, result.stderr)
            result = configure(folder)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_changed_source_or_generated_file_is_rejected(self):
        for name in ('public/vendor/natural-earth/ne_110m_coastline.geojson', 'public/geography-coastline-data.js'):
            with self.subTest(name=name), project() as folder:
                file = folder / name
                file.write_bytes(file.read_bytes() + b'\n')
                self.assertNotEqual(generate(folder).returncode, 0)
                result = configure(folder)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('资源摘要不符', result.stderr)

    def test_license_change_rejected_but_checkout_newlines_allowed(self):
        with project() as folder:
            file = folder / 'public/vendor/natural-earth/LICENSE.md'
            raw = file.read_bytes().replace(b'\r\n', b'\n')
            file.write_bytes(raw.replace(b'\n', b'\r\n'))
            self.assertEqual(generate(folder).returncode, 0)
            file.write_bytes(raw + b'changed')
            self.assertNotEqual(generate(folder).returncode, 0)


if __name__ == '__main__':
    unittest.main()
