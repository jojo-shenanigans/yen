"""Package the CLI with its README assets and the skill separately."""
import hashlib
import sys
import zipfile
from pathlib import Path

exe = Path(sys.argv[1])
assert exe.name == 'yen.exe' and exe.read_bytes()[:2] == b'MZ'
prefix = Path('dist/yen-0.2.1')
prefix.parent.mkdir(exist_ok=True)
checksums = []
windows_files = [exe, Path('LICENSE'), Path('README.md'), Path('docs/banner.png'),
                 Path('THIRD_PARTY_NOTICES.md')]
skill_files = [Path('skills/yen/SKILL.md'), *sorted(Path('skills/yen/references').glob('*.md'))]
for label, files in [('windows-x64', windows_files), ('skill', skill_files)]:
    dest = Path(f'{prefix}-{label}.zip')
    with zipfile.ZipFile(dest, 'w') as archive:
        for file in files:
            assert file.is_file() and not file.is_symlink()
            if label == 'skill':
                name = file.relative_to('skills').as_posix()
            else:
                name = file.name if file == exe else file.as_posix()
            archive.writestr(zipfile.ZipInfo(name), file.read_bytes(), zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(dest) as archive:
        assert archive.testzip() is None
    checksums.append(f'{hashlib.sha256(dest.read_bytes()).hexdigest()}  {dest.name}\n')
Path(f'{prefix}-checksums.txt').write_text(''.join(checksums), encoding='ascii')
