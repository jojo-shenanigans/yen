#!/bin/bash
# Build in a fresh job. Only the manifest digest crosses the approval boundary.
set -euo pipefail
[[ "$EXPECTED_DIGEST" =~ ^[0-9a-f]{64}$ ]]
sudo apt-get update
sudo apt-get install -y --no-install-recommends gcc-mingw-w64-x86-64
cmake -S . -B build -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build --target yen --parallel
python3 tests/package.py build/yen.exe
bash .github/release/verify.sh
