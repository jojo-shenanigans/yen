"""Run the Windows scan profiler against the controlled sandbox only."""
import json
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

if not __debug__ or len(sys.argv) < 4:
    sys.exit("Use Python with assertions and pass launcher, scan-profile.exe and yen-sandbox.exe")

launcher = sys.argv[1:-2]
profile, sandbox = map(Path, sys.argv[-2:])
samples = {}


def invoke(args, requests=None):
    binary = profile.resolve()
    start = time.perf_counter()
    host = time.time_ns() // 100
    proc = subprocess.run([*launcher, binary, *args],
                          input=requests, cwd=directory, capture_output=True, text=True, timeout=60)
    wall = (time.perf_counter() - start) * 1000
    assert proc.returncode == 0, (proc.stdout, proc.stderr)
    cli, = [s for s in proc.stderr.splitlines() if s.startswith("cli-profile ")]
    created, entry, elapsed, fetch, store = map(int, cli.split()[1:])
    launch = (created - host) / 10000
    load = (entry - created) / 10000
    assert 0 <= launch and 0 <= load and launch + load <= wall
    return proc, wall, launch, load, elapsed, fetch, store


def measure(args, case, expected, trial):
    command = [*args, *target, "--limit", "0", "--session", f"{case}{trial}"]
    proc, wall, launch, load, elapsed, fetch, store = invoke([*command, "--json"])
    command[-1] += "p"  # Keep persistent sessions separate from the control.
    requests.append("\t".join(command) + "\n")
    expected_docs.append(json.loads(proc.stdout))
    assert expected_docs[-1]["ok"]
    result = expected_docs[-1]["result"]
    assert result["pid"] == int(pid) and result["total_matches"] == expected, result
    assert not result.get("invalidated_candidates", 0)
    line, = [s for s in proc.stderr.splitlines() if s.startswith("scan-profile ")]
    queries, reads, size, query, read, batch, total, freq = map(int, line.split()[1:])
    expected_io.append((queries, reads, size))
    assert queries > 0 and reads > 0 and size >= expected * 4
    assert query >= 0 and read >= 0 and batch > 0 and total >= query + read + batch and freq > 0
    if args[0] == "refine":
        # Each MiB holds either one u32 or 4,096 values spaced 256 bytes apart.
        span = 4 if case == "sparse" else 4095 * 256 + 4
        assert queries == reads == 64 and size == 64 * span, line
    other = elapsed - total - fetch - store
    tail = wall - launch - load - elapsed * 1000 / freq
    assert min(launch, load, tail, other) >= 0, (launch, load, tail, other)
    assert store > 0 and (fetch > 0 if args[0] == "refine" else fetch == 0)
    if trial:
        times = [t * 1000 / freq for t in (query, read, batch, total)]
        samples.setdefault((args[0], case), []).append(
            [queries, reads, size, *times, wall, launch, load, fetch * 1000 / freq, store * 1000 / freq,
             other * 1000 / freq, tail, wall - times[-1], launch + load])
    return wall


with tempfile.TemporaryDirectory() as directory:
    child = subprocess.Popen([*launcher, sandbox.resolve(), "profile"], cwd=directory,
                             stdout=subprocess.PIPE, text=True)
    try:
        pid = child.stdout.readline().strip()
        assert pid.isdecimal() and child.poll() is None
        target = ["--game", sandbox.name, "--pid", pid]
        controls = []
        sequences = []
        for trial in range(8):
            proc, wall, launch, load, _, fetch, store = invoke(["version", "--quiet"])
            assert not proc.stdout and not fetch and not store and "scan-profile " not in proc.stderr
            if trial:
                controls.append((launch, load, launch + load, wall))
            requests, expected_docs, expected_io = [], [], []
            separate = 0
            for case, value, count in (("dense", "172839465", 262144), ("sparse", "314159265", 64)):
                separate += measure(["scan", "--type", "u32", "--align", "4", "--value", value], case, count, trial)
                separate += measure(["refine", "--unchanged"], case, count, trial)
            proc, wall, launch, load, _, fetch, store = invoke(["--persistent"], "".join(requests))
            assert [json.loads(row) for row in proc.stdout.splitlines()] == expected_docs, proc.stdout
            actual_io = [tuple(map(int, line.split()[1:4])) for line in proc.stderr.splitlines()
                         if line.startswith("scan-profile ")]
            assert actual_io == expected_io and fetch > 0 and store > 0, actual_io
            if trial:
                sequences.append((separate, wall, launch + load))
    finally:
        Path(directory, "stop.fixture").touch()
        child.wait(timeout=10)
    assert child.returncode == 0

print("version launch_ms load_ms pre_main_ms wall_ms")
print("quiet", *(round(statistics.median(c), 3) for c in zip(*controls)))
print("operation case queries reads bytes query_ms read_ms batch_ms game_ms wall_ms "
      "launch_ms load_ms fetch_ms store_ms other_ms tail_ms outside_ms pre_main_ms game_min game_max")
for key, rows in samples.items():
    columns = list(zip(*rows))
    print(*key, *(round(statistics.median(c), 3) for c in columns),
          round(min(columns[6]), 3), round(max(columns[6]), 3))

print("sequence separate_ms persistent_ms persistent_pre_main_ms")
print("median", *(round(statistics.median(c), 3) for c in zip(*sequences)))
print("range", [(round(min(c), 3), round(max(c), 3)) for c in zip(*sequences)])
