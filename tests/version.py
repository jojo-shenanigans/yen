import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
version = re.fullmatch(r'#define YEN_VERSION "(\d+\.\d+\.\d+)"\n',
                       (root / 'src/version.h').read_text())[1]
if __name__ == '__main__':
    print(version)
