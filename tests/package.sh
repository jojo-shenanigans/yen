#!/bin/bash
set -euo pipefail
python3 tests/package.py build/yen.exe
(cd dist && sha256sum -c ./*-checksums.txt)
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
version=$(python3 tests/version.py)
python3 -m zipfile -e "dist/yen-$version-windows-x64.zip" "$dir"
cmp build/yen.exe "$dir/yen.exe"
wine "$dir/yen.exe" version --json | python3 -c 'import json,sys; assert json.load(sys.stdin)["result"]["version"] == sys.argv[1]' "$version"
imports=$(x86_64-w64-mingw32-objdump -p "$dir/yen.exe" | awk '/DLL Name:/ {print tolower($3)}' | LC_ALL=C sort -u)
diff -u <(printf '%s\n' kernel32.dll msvcrt.dll shell32.dll) <(echo "$imports")
cmake -S . -B "$dir/rebuild" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build "$dir/rebuild" --target yen --parallel
cmp build/yen.exe "$dir/rebuild/yen.exe"
python3 -m zipfile -e "dist/yen-$version-skill.zip" "$dir/installed"
diff -r skills/yen "$dir/skills/yen"
diff -r --exclude=LICENSE skills/yen "$dir/installed/yen"
YEN_TEST_SKILL="$dir/installed/yen" python3 tests/test.py wine "$dir/yen.exe" "$PWD/build/yen-sandbox.exe"
