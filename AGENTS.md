# Developing yen

Preserve repository visibility. Only the owner can explicitly authorize a transition to public visibility. Never upload samples, memory dumps or build products to external services. Releases, mirrors and Pages each require separate explicit owner approval.

Use only Linux runners for CI and packaging. Cross-compile Windows x64 with MinGW-w64 and exercise binaries under Wine. Never provision a macOS runner without explicit owner permission. Do not enable Windows runners.

Read [the build instructions](README.md) and [architecture](docs/architecture.md). Keep parsing, comparison and scanning in src/core.c independent of the CLI and platform. Keep file I/O and Win32 access in src/storage.c. Use C17, snake_case, yen_ for exported functions, checked lengths and explicit ownership. Keep game access in src/game.c. Only explicit single-candidate numeric write or restore commands may request process write rights. Reject executable memory, arbitrary address writes and stale identities. Never overwrite input files. Treat paths, saved state and values as untrusted.

Run the README build and CTest commands. Use `clang-format -i src/*.[ch] tests/*.c`, `python3 tests/docs.py` and `python3 benchmarks/run.py build/yen` on Unix. Allow several GiB of memory for stress runs. Follow [compatibility](docs/compatibility.md) for CrossOver testing. Keep native file tests separate from Windows live tests.

Update the response schema, skill references, tests and American English documentation together. Document measurements and limitations. Follow [CTest](https://cmake.org/cmake/help/latest/module/CTest.html), [GCC warnings](https://gcc.gnu.org/onlinedocs/gcc/Warning-Options.html), [Clang sanitizers](https://clang.llvm.org/docs/AddressSanitizer.html) and [GitHub Actions security](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions). Pin Actions by full SHA. Keep validation read-only except for CodeQL security-event uploads. Only the gated release job may attest and publish packages. Never infer publication approval from passing checks.
