"""确认全部公开资源进入发行清单，并由实际发行服务逐字节提供。"""
import hashlib
import json
import os
from pathlib import Path
import sys
from urllib.parse import quote
from urllib.request import urlopen

import classroom_v560_fixture as fixture


def main():
    executable = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    output.mkdir(parents=True, exist_ok=False)
    repo = Path(__file__).resolve().parents[1]
    runtime = executable.parent
    os.environ['GANGYI_FIXTURE_RUNTIME_DIR'] = str(runtime)
    manifest = json.loads((runtime / 'public-assets-manifest.json').read_text(encoding='utf-8-sig'))
    entries = manifest['files']
    expected_paths = {path.relative_to(repo).as_posix() for path in (repo / 'public').rglob('*') if path.is_file()}
    assert len(entries) == len({entry['path'] for entry in entries})
    assert {entry['path'] for entry in entries} == expected_paths, '公开资源清单不完整'
    checked = []
    with fixture.start_session(executable) as (info, _, _):
        assert info['packagedAssets'] and Path(info['runtimeDirectory']) == runtime
        for entry in entries:
            relative = Path(entry['path'])
            assert not relative.is_absolute() and '..' not in relative.parts and relative.parts[0] == 'public'
            original = (repo / relative).read_bytes()
            installed = (runtime / relative).read_bytes()
            assert original == installed and hashlib.sha256(installed).hexdigest() == entry['sha256'], entry['path']
            with urlopen(info['base'] + '/' + quote('/'.join(relative.parts[1:])), timeout=10) as response:
                assert response.read() == installed, entry['path']
            checked.append(entry['path'])
    report = dict(passed=True, runtimeDirectory=str(runtime), allSourcePublicFilesIncluded=True,
                  allFilesServedByteExactly=True, checkedAssets=checked, paidModelRequests=0)
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(dict(passed=True, checkedAssets=len(checked), paidModelRequests=0), ensure_ascii=False))


if __name__ == '__main__':
    main()
