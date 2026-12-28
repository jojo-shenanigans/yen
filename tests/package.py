"""Package only the portable executable, license, README and separate skill."""
import hashlib
import sys
import zipfile
from pathlib import Path

exe = Path(sys.argv[1])
assert exe.name == 'yen.exe' and exe.read_bytes()[:2] == b'MZ'
prefix = Path('dist/yen-0.1.0')
prefix.parent.mkdir(exist_ok=True)
checksums = []
for label, files in [('windows-x64', [exe, Path('LICENSE'), Path('README.md')]),
                     ('skill', [Path('skills/yen/SKILL.md'), *sorted(Path('skills/yen/references').glob('*.md'))])]:
    dest = Path(f'{prefix}-{label}.zip')
    with zipfile.ZipFile(dest, 'w') as archive:
        for file in files:
            assert file.is_file() and not file.is_symlink()
            name = file.relative_to('skills').as_posix() if label=='skill' else file.name
            archive.writestr(zipfile.ZipInfo(name), file.read_bytes(), zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(dest) as archive:
        assert archive.testzip() is None
    checksums.append(f'{hashlib.sha256(dest.read_bytes()).hexdigest()}  {dest.name}\n')
Path(f'{prefix}-checksums.txt').write_text(''.join(checksums), encoding='ascii')
