# Native baseline

Run `python3 benchmarks/run.py build/yen` on Unix after the Release build. Measurements on Apple M5 Max, macOS 26.6.2, native arm64, Apple Clang 21, -O3 -DNDEBUG, three launches per case. Times include process startup and file reads. No cache flush. Inputs are sparse zero-filled files. Scan seeks aligned u32 1. AoB seeks DE AD ?? EF. Persist includes a second scan, hash, bitmap and session installation. Refine checks changed against the empty candidate set and rewrites state. The last two rows compare 1,000 results with and without JSON on the first 1,000 bytes of a 1 MiB file. Ignore throughput for these and startup. Cold startup skewed the first sample. These figures do not predict dense or translated workloads.

| MiB | operation | median ms | min–max ms | MiB/s |
|---:|---|---:|---:|---:|
| 0 | startup | 4.74 | 3.42–479.84 | 0.0 |
| 1 | scan | 4.30 | 4.12–4.70 | 232.6 |
| 1 | AoB | 4.15 | 3.98–4.58 | 240.9 |
| 1 | persist | 8.34 | 7.72–8.69 | 119.9 |
| 1 | refine | 4.71 | 4.55–5.13 | 212.4 |
| 16 | scan | 25.47 | 25.33–26.87 | 628.2 |
| 16 | AoB | 21.27 | 21.15–21.43 | 752.3 |
| 16 | persist | 64.16 | 63.87–66.07 | 249.4 |
| 16 | refine | 29.80 | 29.45–29.90 | 537.0 |
| 64 | scan | 92.45 | 91.77–95.02 | 692.2 |
| 64 | AoB | 75.38 | 73.14–77.18 | 849.0 |
| 64 | persist | 253.10 | 251.02–255.08 | 252.9 |
| 64 | refine | 110.87 | 110.27–111.56 | 577.3 |
| 256 | scan | 359.80 | 348.58–360.61 | 711.5 |
| 256 | AoB | 289.78 | 282.24–293.82 | 883.4 |
| 256 | persist | 971.27 | 969.14–1006.67 | 263.6 |
| 256 | refine | 438.73 | 438.25–439.95 | 583.5 |
| 1024 | scan | 1413.15 | 1392.17–1422.43 | 724.6 |
| 1024 | AoB | 1150.98 | 1100.10–1154.53 | 889.7 |
| 1024 | persist | 3976.95 | 3879.69–4019.37 | 257.5 |
| 1024 | refine | 1746.66 | 1745.58–1752.45 | 586.3 |
| 1 | --quiet | 2.43 | 2.40–2.94 | 412.0 |
| 1 | --json | 2.83 | 2.45–3.26 | 353.3 |

Peak child RSS (bytes on macOS): 1343782912

## Agent replay

Run `python3 benchmarks/agent.py build/yen build/yen-sandbox` on native Linux
or macOS. CTest runs the offline byte and decision checks. For token counts,
use a separate environment with `tiktoken==0.12.0` and append `--tokens`.
The first tokenized run needs the public o200k_base vocabulary or a populated
TIKTOKEN_CACHE_DIR. No transcript is sent to a model.

To compare against the release, build tag v0.3.1 in a separate checkout and
run the **current** script with its two executables and
`--baseline --skill /path/to/v0.3.1/skills/yen --tokens`. Use the same host.
The legacy diagnostic path is normalized to /fixture before counting.
