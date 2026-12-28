# Contributing to yen

Start with a small example that someone else can run. Use the included sandbox
or generate a few bytes yourself. Keep saves, process dumps, session files,
personal paths and proprietary files out of issues, logs and patches.
Send suspected vulnerabilities through [security reporting](SECURITY.md).

## Run the checks

Use Linux with CMake 3.20+, Python 3.10+, a 64-bit C17 compiler and Clang.
From the repository root, use a fresh virtual environment.

```sh
python3 -m venv build-env
. build-env/bin/activate
python3 -m pip install jsonschema==4.25.1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
YEN_SCHEMA=1 ctest --test-dir build --output-on-failure
python3 tests/docs.py
clang-format --dry-run --Werror src/*.[ch] tests/*.c
bash tests/fuzz.sh
```

For Windows changes, follow the [Linux cross-build](README.md) and
[Wine sandbox instructions](docs/compatibility.md). Never attach CI to a real game.

## Send a change

Use a focused branch and signed Conventional Commits. Add a regression test.
For a command change, update the [schema](schemas/response.json),
[JSON guide](docs/json.md), [skill](skills/yen/SKILL.md) and examples together.
Describe authorization, data handling and failure behavior in the PR.
Keep the original file intact and preserve the live edit checks.
See the [architecture](docs/architecture.md) and
[community guidelines](https://github.com/jojo-shenanigans/.github/blob/main/CODE_OF_CONDUCT.md).
