# Yen 1.0.0 local readiness review

Tested source: `941cc659bc1e307d345174378ab9b5bb5b90fbe9`. This report
is separate from the tested archives. See the [rehearsal](compatibility.md)
and [measurement method](performance.md). No live models or external samples.

## Matrix v1

Each cell shows cold / warm. Time is wall time in ms and RSS is peak direct
child memory in KiB. Native file tasks and prepared live decisions have
different starting states. Treat timings as single observations.

| Case | Decision | Tokens | Calls | Turns | ms | KiB |
|---|---|---:|---:|---:|---:|---:|
| unique | confirm | 916 / 145 | 4 / 2 | 1 / 1 | 101.26 / 45.05 | 1520 / 1520 |
| ambiguous | ask | 842 / 71 | 3 / 1 | 1 / 1 | 82.28 / 36.94 | 1520 / 1472 |
| zero | stop | 842 / 71 | 3 / 1 | 1 / 1 | 76.77 / 21.49 | 1504 / 1472 |
| stale | stop | 898 / 127 | 4 / 2 | 1 / 1 | 120.31 / 65.92 | 1504 / 1520 |
| resumed | confirm | 1004 / 298 | 5 / 4 | 1 / 1 | 160.01 / 104.04 | 1520 / 1520 |
| derived | consistent | 1116 / 410 | 8 / 7 | 6 / 6 | 236.92 / 152.7 | 1488 / 1488 |
| synchronized | inconclusive | 1139 / 433 | 8 / 7 | 6 / 6 | 227.03 / 203.19 | 1488 / 1488 |
| overwritten | changed | 1812 / 103 | 2 / 1 | 1 / 1 | 10129.09 / 1393.07 | 21808 / 21808 |
| released | expired | 1789 / 80 | 2 / 1 | 1 / 1 | 9974.63 / 1238.61 | 21816 / 21816 |
| concurrent | verified | 1781 / 72 | 2 / 1 | 1 / 1 | 9911.29 / 1175.27 | 21772 / 21732 |
| restored | restored | 1775 / 66 | 2 / 1 | 1 / 1 | 9733.62 / 997.6 | 21772 / 21748 |
| incomplete | inconclusive | 1812 / 103 | 2 / 1 | 1 / 1 | 10024.47 / 1288.45 | 21832 / 21832 |
| partial | stop | 1797 / 88 | 2 / 1 | 1 / 1 | 9865.22 / 1129.2 | 21844 / 21844 |

The first four tasks used 3,498 cold and 414 warm tokens. Equivalent
0.3.1 runs used 5,091 and 747. The remaining tasks have no equivalent
baseline. Native rows used macOS arm64. Live rows used CrossOver Preview
with a synthetic game. A 400 ms watch took 493 ms with four samples and
one missed slot, correctly yielding an inconclusive result. Full CrossOver
suite time was 247.4 seconds. Cold rows reuse one measured preflight.

## Local checks

- Linux amd64, GCC 12.2 and Clang 14.0.6. Release and ASan/UBSan each
  passed 5/5 CTest tests. Both fuzz targets completed 50,000 runs each.
- MinGW-w64 GCC 12-win32 and Wine 8.0. Unit and instrumented live tests
  passed. Two clean clones passed 460 checks each with the packaged CLI,
  extracted skill and schema validation. Both passed offline link checks,
  import checks and binary rebuild comparisons.
- Native macOS passed 5/5, formatting, static analysis and the stress run.
  Local workflow checks passed for pinned actions and validation permissions.
- Both Linux builds produced byte-identical dist directories. SHA-256 follows.

```text
e5ced5ea2df42c375ad127f6ed0890a6b9a022d620adfec8f0ad781e61d90e2d  yen-1.0.0-windows-x64.zip
a97b412e2ac37b6147e475692d5e7ed123356228c977754b191066b1531a2e7b  yen-1.0.0-skill.zip
```

No local validation blockers remain for this revision. Native Windows,
other architectures, real games and hosted CI were not verified. The
non-atomic edit and private-state limitations in [Security](../SECURITY.md)
still apply. Follow the rehearsal rollback instructions on failure.
Rebuild and recheck after any revision change because SOURCE.txt embeds
the commit. Publication requires separate approval.
