# Compatibility and reproduction

| Environment | Status | Evidence |
|---|---|---|
| macOS 26.6.2 arm64 | Verified working for files | Apple Clang 21 Release and sanitizer CTest |
| CrossOver Preview 20260702 on Apple M5 Max | Verified working for tested operations | x86-64 CLI suite plus controlled process tests |
| macOS native live access | Unsupported | Structured exit 9 |
| Windows x64 native | Historical file and known-range tests before 0.2.0 | [Prior native test](https://github.com/jojo-shenanigans/yen/actions/runs/52212197534/job/161458556580) |
| Linux x64 native | Verified working for files | [Linux tests](https://github.com/jojo-shenanigans/yen/actions/workflows/ci.yml) |
| Wine | [Linux validation](https://github.com/jojo-shenanigans/yen/actions/workflows/ci.yml) | MinGW-w64 cross-build and controlled runtime tests |
| Named game edits | Verified working in CrossOver Preview with yen-sandbox | 100 → 75 → 90 → 75, stale restart rejected |

All hosted builds and packaging run on Linux. Native Windows results above are historical. The Zig example only builds a local executable. Use the Linux MinGW-w64 build in the README for current packages. The following is an alternative Linux cross-build with Zig as a C compiler. Use an empty build-win directory. Build the sandbox separately by replacing the four source paths with tests/sandbox.c and the output with build-win/yen-sandbox.exe.

```sh
zig cc -target x86_64-windows-gnu -std=c17 -O2 -s -Wall -Wextra -Werror src/core.c src/main.c src/storage.c src/game.c -o build-win/yen.exe

```

## Manual validation

Use a disposable private working directory and an authorized x64 bottle. Set CX_WINE to the wine launcher under the installed CrossOver application's Contents/SharedSupport/CrossOver/bin, and BOTTLE to the exact name. From the source root run:

```sh
"$CX_WINE" --bottle "$BOTTLE" "$PWD/build-win/yen.exe" doctor --json
python3 tests/test.py "$CX_WINE" --bottle "$BOTTLE" "$PWD/build-win/yen.exe" "$PWD/build-win/yen-sandbox.exe"
python3 tests/live.py "$CX_WINE" --bottle "$BOTTLE" "$PWD/build-win/yen.exe" "$PWD/build-win/yen-sandbox.exe"
```

The [CodeWeavers launcher](https://support.codeweavers.com/en_US/how-do-i-run-an-application-using-the-command-line) selects a bottle. Confirm the translated Windows architecture, mapped cwd and directory access indicators before testing. The indicators are access probes, not write guarantees. The Windows build reads wide arguments, converts UTF-8 paths for file access, writes JSON to stdout and needs no stdin. Quote each path separately. Relative paths resolve from the mapped Windows cwd. Avoid assumptions about Z: or a fixed installation. The tests use a private host temporary directory and relative Windows data paths, including spaces and accented characters. Capture stderr separately for launcher diagnostics. Exit codes 3 and 13 were observed on termination and restart. The sandbox prints its own PID and range, changes a counter on the test signal and exits on a stop signal or timeout. Never substitute an unrelated target.

For [Wine](https://gitlab.winehq.org/wine/wine/-/tree/master/loader) on Linux, set WINEPREFIX to the existing authorized prefix. Replace the launcher and bottle arguments with wine. Use [winepath](https://gitlab.winehq.org/wine/wine/-/tree/master/programs/winepath) for data path conversion. Test this independently of CrossOver. Wine server startup, drive mappings, locale, working directory and translation support can differ. A missing launcher or prefix is an environment failure. Invalid JSON or incorrect target values after startup require investigation.

## Observation checks

Build the test-only MinGW target with `cmake --build build-win --target failed-readback`.
To include write counts, access checks, delayed overwrite, interruption and
failure cases, run the live suite with the instrumented binary available.

```sh
YEN_TEST_READBACK="$PWD/build-win/failed-readback.exe" YEN_SCHEMA=1 \
  python3 tests/live.py "$CX_WINE" --bottle "$BOTTLE" \
  "$PWD/build-win/yen.exe" "$PWD/build-win/yen-sandbox.exe"
```

The schema checks require jsonschema. The test binary records Win32 calls on
stderr and invokes the console handler directly to simulate an interrupt.
The fixture acknowledges an overwrite before the next read. The harness does
not assume a write completed after a fixed sleep. None of these controls ship
in the CLI.

In a local CrossOver Preview run, a 400 ms watch with a 100 ms interval took
417 ms for five samples. A forced scheduling gap yielded two samples and three
missed slots. A verified 75 → 90 edit was observed at 42 on the first sample
in one test and on the second sample in another. These are controlled results.
Startup, translation, clock resolution and scheduling can delay real reads.
The reported window excludes launcher startup. Console signal forwarding
depends on the launcher. Forced termination may leave no final JSON.

## Local release rehearsal

Start with two independent clean Linux checkouts of the same commit and
identical compilers. Run the native and Wine validation steps in ci.yml.
In each Windows build run `bash tests/package.sh` under Wine. This checks
archive integrity, local links, imports, binary reproducibility, skill parity
and the installed workflow against synthetic files. Compare the two checksum
manifests with cmp and run sha256sum -c in both dist directories. Require
identical SOURCE.txt entries matching the tested commit. Run tests/docs.py
for pinned actions and validation permissions. Record CrossOver separately.
Keep packages local. On failure discard the build and return to the previous
trusted binary and matching skill. Preserve original files and isolate session
state before downgrading. A binary downgrade cannot undo a game edit.
