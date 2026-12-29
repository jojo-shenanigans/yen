#!/bin/bash
set -euo pipefail
flags=(-std=c17 -D_POSIX_C_SOURCE=200809L "-fsanitize=fuzzer,address,undefined" -fno-sanitize-recover=all -Isrc)
clang "${flags[@]}" tests/fuzz.c src/core.c -lm -o build/fuzz
clang "${flags[@]}" tests/fuzz_input.c src/{core,storage,game}.c -lm -o build/fuzz-input
build/fuzz -runs=50000
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
(
  cd "$dir"
  "$OLDPWD/build/yen-sandbox"
  "$OLDPWD/build/yen" scan --input initial.bin --type i32 --value 100 --session seed --quiet
  "$OLDPWD/build/yen" session checkpoint --session seed --slot 1 --event start --quiet
  mkdir corpus
  mv yen-seed.yen yen-seed.1.yen corpus/
  printf '%s' 'matches --session seed --skip 18446744073709551615 --limit 1000' > corpus/page
  printf '%s' 'read --input café.bin --offset 0 --type u8' > corpus/path
)
build/fuzz-input -runs=50000 -max_len=4096 "$dir/corpus"
