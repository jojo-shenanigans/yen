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

The [CodeWeavers launcher](https://support.codeweavers.com/en_US/how-do-i-run-an-application-using-the-command-line) selects a bottle. Confirm the translated Windows architecture, mapped cwd and directory access indicators before testing. The indicators are access probes, not write guarantees. The Windows build reads wide arguments, converts UTF-8 paths for file access, writes JSON to stdout and needs no stdin for single commands. Quote each path separately. Relative paths resolve from the mapped Windows cwd. Avoid assumptions about Z: or a fixed installation. The tests use a private host temporary directory and relative Windows data paths, including spaces and accented characters. Capture stderr separately for launcher diagnostics. Exit codes 3 and 13 were observed on termination and restart. The sandbox prints its own PID and range, changes a counter on the test signal and exits on a stop signal or timeout. Never substitute an unrelated target.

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

## Wine scan baseline

Build the Windows targets from the README, then build the opt-in profiler.
Use the same launcher and bottle as in manual validation.

```sh
cmake --build build-win --target scan-profile yen-sandbox --parallel
python3 benchmarks/scan.py "$CX_WINE" --bottle "$BOTTLE" \
  "$PWD/build-win/scan-profile.exe" "$PWD/build-win/yen-sandbox.exe"
```

For the Zig build, substitute tests/scan_profile.c for src/game.c and
tests/cli_profile.c for src/main.c. Name
the output scan-profile.exe. The profiler includes the production game code
and writes aggregate counters to stderr. The release CLI and JSON are unchanged.

The sandbox touches 64 MiB with one dense marker every 256 bytes and one
sparse marker per MiB. Each round scans aligned u32 values across all eligible
regions and refines each saved session with --unchanged. The harness checks
the PID, exact counts (262,144 and 64), zero invalidations and timing bounds.
One warm-up round precedes seven measured rounds in the same sandbox.

QueryPerformanceCounter measures VirtualQueryEx and ReadProcessMemory calls
including IPC. Batch time runs from each read completion to the next query,
read or final process status check. It includes comparisons, candidate storage,
loop overhead and final buffer cleanup. Game time covers yen_game including
process setup. Wall time covers the entire launcher invocation including
session I/O. Timers add overhead. Columns are independent medians in ms
except counts, byte totals and the game range.

CrossOver Preview 20260702, Games bottle, macOS 26.6.2, Apple M5 Max,
Zig 0.14.1 x86_64-windows-gnu -O2, scanner at c7b74a3.

| Case | Queries | Reads | Bytes | Query | Read | Batch | Game | Game min–max | Wall |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Dense scan | 69 | 87 | 86,245,376 | 3.678 | 29.162 | 187.429 | 223.856 | 212.466–233.001 | 537.146 |
| Dense refine | 64 | 64 | 67,108,860 | 3.498 | 21.543 | 5.907 | 32.599 | 31.433–33.247 | 357.199 |
| Sparse scan | 69 | 87 | 86,245,376 | 3.672 | 28.188 | 177.944 | 211.076 | 207.474–224.509 | 513.011 |
| Sparse refine | 64 | 64 | 67,108,864 | 3.590 | 21.116 | 0.268 | 26.662 | 25.737–30.584 | 327.066 |

Other eligible sandbox regions explain the extra scan bytes. Sparse refinement
read 64 MiB for 256 bytes of candidates. Compare byte counts and timings on
the same host before drawing conclusions about changes. A preliminary run
without batch timing had a 44.054 ms median sparse refinement with identical
read volume. Host load and translation can vary across runs. These synthetic
results do not measure game frame times or cold bottle startup.

### Adaptive refinement

The same host, toolchain and fixture were used for a fresh baseline followed
by the adaptive build. The current harness asserts the adaptive byte counts.
Use the original harness for the historical binary. All four refinement runs
below used 64 queries and 64 reads per invocation.

| Case | Bytes | Query | Read | Batch | Game | Game min–max | Wall |
|---|---:|---:|---:|---:|---:|---:|---:|
| Dense baseline rerun | 67,108,860 | 4.753 | 25.607 | 6.295 | 38.755 | 31.309–44.472 | 389.367 |
| Dense adaptive | 67,092,736 | 3.554 | 20.830 | 5.890 | 31.846 | 30.232–110.320 | 408.133 |
| Sparse baseline rerun | 67,108,864 | 4.414 | 22.616 | 0.325 | 28.988 | 26.858–47.555 | 382.438 |
| Sparse adaptive | 256 | 3.889 | 0.805 | 0.208 | 9.122 | 5.847–9.711 | 394.305 |

The sparse read volume fell by a factor of 262,144. These are bytes requested
through ReadProcessMemory. Physical transfers may differ. Dense reads saved
only 16,124 bytes and timings overlapped. End-to-end medians increased for
both refinements. The unchanged initial scan also varied (dense game time
210.659 to 225.015 ms, sparse 210.115 to 227.246 ms). This run supports a
sparse scanner improvement without establishing a CLI speedup.

A second adaptive run with the byte and call assertions enabled passed all
rounds. Dense refinement took 29.823 ms internally and 343.554 ms end to end.
Sparse refinement took 6.018 ms internally and 310.454 ms end to end.
Both byte counts were identical to the first adaptive run.

### Initial integer equality scans

The same CrossOver setup and seven-round protocol produced these medians.
The control includes adaptive refinement. Each scan made 69 queries and
87 reads totaling 86,245,376 bytes. Dense and sparse scans returned 262,144
and 64 matches respectively.

| Scan | Query | Read | Batch | Game | Game min–max | Wall |
|---|---:|---:|---:|---:|---:|---:|
| Dense control | 3.829 | 28.075 | 207.077 | 243.894 | 235.513–256.307 | 568.236 |
| Sparse control | 3.717 | 27.477 | 196.427 | 228.894 | 227.495–233.767 | 541.081 |
| Dense optimized | 3.759 | 25.764 | 34.738 | 66.118 | 63.474–79.431 | 371.325 |
| Sparse optimized | 3.663 | 25.641 | 29.200 | 60.433 | 58.548–60.575 | 359.795 |
| Dense repeat | 3.734 | 27.108 | 34.563 | 67.827 | 65.407–80.349 | 384.736 |
| Sparse repeat | 3.702 | 26.319 | 28.188 | 61.134 | 58.651–68.021 | 367.698 |

Both aligned u32 targets have a nonzero first byte in a mostly zero-filled
fixture. Inputs with frequent first-byte matches may see smaller savings.
These timings do not characterize floats, ranges, patterns or real games.

### CrossOver launch and session costs

The sandbox keeps the bottle warm. Each round also launches the same profiler
with `version --quiet` as a control without a scan or session. All times are ms.

- Launch spans the host timestamp before subprocess creation through the
  Windows creation time reported by GetProcessTimes. It includes host process
  creation and launcher work.
- Load spans Windows creation to the first timestamp inside main. It includes
  Wine initialization, loader and C runtime work. Neither interval isolates
  a particular CrossOver component. Both assume a shared, stable wall clock.
- Pre-main combines launch and load per invocation. QueryPerformanceCounter
  times the original CLI entry point, yen_fetch, yen_store and yen_game.
  Other CLI time excludes those three functions and includes argument handling,
  response formatting, cleanup and scan instrumentation.
- Tail is the remaining host elapsed time after pre-main and the CLI, including
  profiler output, shutdown and pipe handling. Outside is wall minus yen_game
  per invocation. Independent medians may not sum to the displayed totals.

CrossOver Preview 20260702 on the same M5 Max, seven measured rounds after
warm-up. The control took 311.973 ms overall and 291.847 ms before main.

| Operation | Launch | Load | Pre-main | Fetch | Store | Other CLI | Tail | Outside | Game | Wall |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Dense scan | 173.892 | 120.284 | 296.200 | 0 | 7.180 | 1.764 | 3.855 | 309.057 | 61.389 | 370.446 |
| Sparse scan | 177.807 | 113.557 | 290.124 | 0 | 1.665 | 1.533 | 3.740 | 297.379 | 56.295 | 353.300 |
| Dense refine | 183.273 | 112.306 | 295.247 | 8.252 | 6.174 | 1.915 | 3.774 | 314.802 | 31.425 | 346.227 |
| Sparse refine | 174.570 | 114.839 | 289.459 | 1.381 | 0.932 | 1.472 | 8.940 | 300.813 | 5.874 | 306.685 |

An earlier run without the control measured 310.093 ms outside yen_game for
sparse scans, including median launch and load intervals of 180.141 and
119.166 ms. The dominant cost in both runs occurred before main.

### Persistent mode

On the same M5 Max and warm Games bottle, each trial timed a dense scan,
dense refinement, sparse scan and sparse refinement. Separate mode sums four
launcher invocations per trial. Persistent mode sends all four requests over
one pipe with distinct session names from the control. Both timings include
startup, session I/O and exit. Medians and ranges below exclude one warm-up
and include seven measured sequences per run.

| Run | Separate ms (range) | Persistent ms (range) | Persistent pre-main ms |
|---|---:|---:|---:|
| 1 | 1344.602 (1337.829–1355.879) | 456.672 (455.368–462.553) | 281.691 |
| 2 | 1358.466 (1347.281–1396.180) | 467.987 (465.199–475.621) | 293.637 |

All JSON responses matched. The second run also checked identical query
counts, read counts and bytes per operation. This measures a queued fixture
with no client think time. Real clients should wait for each response before
issuing dependent commands. Cold bottle startup and long-lived memory use
were outside this benchmark.
