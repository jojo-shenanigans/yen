"""Assemble deterministic ZIPs from an explicit list of distribution files."""
import hashlib
import os
import posixpath
import re
import subprocess
import sys
import zipfile
from pathlib import Path

from version import version

if not __debug__ or sys.platform != 'linux':
    sys.exit('Use Python without -O on Linux.')
exe = Path(sys.argv[1])
assert exe.name == 'yen.exe' and exe.read_bytes()[:2] == b'MZ'
commit = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()
assert re.fullmatch('[0-9a-f]{40}', commit)
dirty = subprocess.check_output(['git', 'status', '--porcelain'])
if os.environ.get('GITHUB_ACTIONS') == 'true':
    assert not dirty and commit == os.environ['GITHUB_SHA'], 'Unexpected build revision'
prefix = Path(f'dist/yen-{version}')
prefix.parent.mkdir(exist_ok=True)
checksums = []
skill = ['skills/yen/SKILL.md', 'skills/yen/scripts/yen_client.py', *['skills/yen/references/' + name + '.md'
         for name in ('commands', 'crossover', 'errors', 'sources', 'workflows')]]
docs = ['README.md', 'LICENSE', 'CONTRIBUTING.md', 'CHANGELOG.md', 'SECURITY.md',
        'THIRD_PARTY_NOTICES.md', 'AGENTS.md', 'docs/banner.png', 'schemas/response.json',
        *['docs/' + name + '.md' for name in ('architecture', 'compatibility', 'json', 'performance', 'report')]]
windows = {name: Path(name) for name in docs + skill}
windows['yen.exe'] = exe
for package in ['mingw-w64-common', 'mingw-w64-x86-64-dev', 'gcc-mingw-w64-x86-64']:
    windows[f'licenses/{package}.txt'] = Path('/usr/share/doc') / package / 'copyright'
standalone = {name.removeprefix('skills/'): Path(name) for name in skill}
standalone['yen/LICENSE'] = Path('LICENSE')
for label, files in [('windows-x64', windows), ('skill', standalone)]:
    dest = Path(f'{prefix}-{label}.zip')
    with zipfile.ZipFile(dest, 'w') as archive:
        for name, file in sorted(files.items()):
            assert file.is_file() and not file.is_symlink(), file
            archive.writestr(zipfile.ZipInfo(name), file.read_bytes(), zipfile.ZIP_DEFLATED)
        archive.writestr(zipfile.ZipInfo('SOURCE.txt'), f'{commit}{"-dirty" if dirty else ""}\n')
    with zipfile.ZipFile(dest) as archive:
        assert archive.testzip() is None
        for name in archive.namelist():
            if name.endswith('.md'):
                for link in re.findall(r'\]\(([^)]+)\)', archive.read(name).decode()):
                    if not link.startswith(('https://', 'mailto:')):
                        target = posixpath.normpath(posixpath.join(posixpath.dirname(name), link))
                        assert target in archive.namelist(), (name, link)
    checksums.append(f'{hashlib.sha256(dest.read_bytes()).hexdigest()}  {dest.name}\n')
Path(f'{prefix}-checksums.txt').write_text(''.join(checksums), encoding='ascii')
