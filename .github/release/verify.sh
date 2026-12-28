#!/bin/bash
set -euo pipefail
prefix="yen-$(python3 tests/version.py)"
cd dist
shopt -s dotglob nullglob
files=(*)
[[ ${#files[@]} == 3 ]]
for file in "$prefix"-{windows-x64.zip,skill.zip,checksums.txt}; do
  [[ -f "$file" && ! -L "$file" ]]
done
manifest="$prefix-checksums.txt"
[[ "$EXPECTED_DIGEST" =~ ^[0-9a-f]{64}$ ]]
printf '%s  %s\n' "$EXPECTED_DIGEST" "$manifest" | sha256sum --strict -c -
sha256sum "$prefix-windows-x64.zip" "$prefix-skill.zip" | cmp - "$manifest"
