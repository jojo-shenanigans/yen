import re
import sys
from pathlib import Path


def channel(value):
    # Bound the version used in Git refs and archive names. Build metadata
    # may contain hyphens and does not determine the release channel.
    match = re.fullmatch(
        r'(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}'
        r'(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?'
        r'(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?', value
    ) if len(value) <= 128 else None
    if not match:
        raise ValueError("Invalid SemVer version")
    identifiers = match[1]
    if not identifiers:
        return "stable"
    if any(part.isdigit() and len(part) > 1 and part.startswith("0")
           for part in identifiers.split(".")):
        raise ValueError("Leading zero in numeric prerelease identifier")
    return "prerelease"


root = Path(__file__).resolve().parents[1]
header = re.fullmatch(r'#define YEN_VERSION "([^"\n]+)"\n',
                      (root / 'src/version.h').read_text())
if not header:
    raise ValueError("Invalid version header")
version = header[1]
release_channel = channel(version)

if __name__ == '__main__':
    if len(sys.argv) == 1:
        print(version)
    elif sys.argv[1:] == ['--channel', 'v' + version]:
        print(release_channel)
    else:
        sys.exit("Expected --channel and the exact version tag")
