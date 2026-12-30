"""Pass a launcher and its flags, then absolute paths to yen and yen-sandbox."""
import os
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'benchmarks'))
from agent import compatible, VERSION
from matrix import measure, report_live

if not __debug__:
    sys.exit('Scoring requires assertions')
if os.getenv("YEN_SCHEMA"):
    from jsonschema import Draft202012Validator
    validator = Draft202012Validator(json.loads(
        (Path(__file__).resolve().parents[1] / "schemas/response.json").read_text()))
else:
    validator = None

launcher = sys.argv[1:-2]
yen, sandbox = sys.argv[-2:]


def check_window(observation, value, complete="unchanged_in_window"):
    assert observation["outcome"] == ("inconclusive" if observation["gaps"] else complete)
    assert observation["elapsed_ms"] >= 400 and observation["observed"] == value
    assert 1 <= observation["samples"] <= 5 and observation["samples"] + observation["gaps"] >= 5


def start(directory, mode="live"):
    child = subprocess.Popen([*launcher, sandbox, mode], cwd=directory,
                             stdout=subprocess.PIPE, text=True)
    pid, base = child.stdout.readline().split()
    return child, ["--source", "runtime", "--pid", pid, "--base", base, "--length", "512"]


with tempfile.TemporaryDirectory() as directory:
    ranges = []

    samples = {}

    def check(command, source, code=0, binary=yen, writes=None, access=None, case=None):
        args = [*command.split(), *source, "--json"]
        argv = [*launcher, binary, *args]
        if case and os.getenv("YEN_TEST_READBACK"):
            assert case not in samples
            proc, elapsed, peak = measure(argv, directory)
            samples[case] = ("yen " + " ".join(args), proc.stdout.decode(), elapsed, peak)
        else:
            proc = subprocess.run(argv, cwd=directory, capture_output=True, timeout=30)
        assert proc.returncode == code, (proc.stdout, proc.stderr)
        if writes is not None:
            ranges.clear()
            for line in proc.stderr.splitlines():
                if line.startswith(b"write-call:"):
                    _, address, width = line.split(b":")
                    ranges.append((int(address,16), int(width)))
            assert len(ranges)==writes and all(width==4 for _,width in ranges), proc.stderr
            assert proc.stderr.count(b"write-access") == (writes if access is None else access), proc.stderr
            assert b"writer-still-open" not in proc.stderr
        data = json.loads(proc.stdout)
        if 'observation' in data.get('result', {}):
            assert len(proc.stdout) <= 512
        if validator:
            validator.validate(data)
        if data.get("result", {}).get("mutation") == "uncertain":
            assert code in (14,15) and not data["error"]["retryable"]
        assert data["ok"] == (code == 0)
        print(command, data, flush=True)
        return data.get("result")

    def instrument(command, args, marker=None, code=0, writes=0, access=None, case=None):
        if marker:
            Path(directory, marker).touch(exist_ok=False)
        try:
            return check(command, args, code, os.environ["YEN_TEST_READBACK"], writes, access, case)
        finally:
            if marker:
                Path(directory, marker).unlink()

    if os.getenv("YEN_TEST_READBACK"):
        doctor = check("doctor --no-path", [], case="doctor")
        assert compatible(json.loads(samples["doctor"][1]), VERSION, live=True)
        assert any(source.get("conditional_game_edit") for source in doctor["sources"])
    child, source = start(directory)
    target = ["--game", "yen-sandbox.exe", "--pid", source[3]]
    game = [*target, "--session", "health"]
    limited = check("baseline --session bounded --candidates 128", target)
    assert limited == dict(coverage="partial", retained=128, excluded=None)
    assert check("baseline --session range", source)["retained"] == 128
    first = check("scan --type i32 --value 100 --limit 0", game)
    assert first["total_matches"] >= 3
    script = (f"first-scan {' '.join(target)} --session console --type 4bytes --value 176402833\n"
              "unchanged\nundo\n0\nrestart fresh 176402833\nstatus\n"
              "use health\nnext-scan --unchanged\nexit\n")
    console = subprocess.run([*launcher, yen, "--interactive"], input=script, text=True,
                             cwd=directory, capture_output=True, check=True, timeout=30)
    prompt = f"yen[console | yen-sandbox.exe | PID {source[3]} | "
    assert prompt + "0 candidates]> " in console.stdout, console
    assert console.stdout.endswith(f"yen[health | {first['total_matches']} candidates]> "), console
    assert "Restored the previous search" in console.stdout, console
    assert "0 matches (i32)" in console.stdout and "INVALID_ARGUMENT" in console.stderr, console
    assert check("matches --session console", [])["total_matches"] == 0
    assert "Session: fresh | Type: i32" in console.stdout and "0 invalidated, 0 remaining" in console.stdout
    assert check("matches --session fresh", [])["total_matches"] == 1
    check("session delete --session fresh", [])
    check("session delete --session console", [])
    check("watch", game, 16)
    check("session checkpoint --slot 1 --event start", ["--session", "health"])
    transient = [*target, "--session", "temporary"]
    unique = check("scan --type i32 --value 176402833", transient)
    assert unique["total_matches"] == 1
    address = unique["matches"][0]["offset"]
    assert console.stdout.count(prompt + f"1 candidate | {address} = 176402833]> ") == 3, console
    check("session checkpoint --slot 1", ["--session", "temporary"])
    check("write --expect 100 --value 90", game, 16)
    check("write --expect 100 --value 90 --offset 256", game, 2)
    check("scan --type bytes --value AA", [*target, "--session", "bad"], 2)
    assert check("session show --session health", [])["source"] == "game"
    assert check("inspect", source)["birth"] != "0"
    assert check("read --type i32 --offset 260", source)["value"] == "100"
    assert check("scan --session live --type i32 --unknown --align 4 --limit 0", source)["total_matches"] == 128
    check("refine --session live --changed", [*source[:-1], "511"], 13)
    Path(directory, "damage.fixture").touch()
    deadline = time.monotonic() + 5
    while check("read --type i32 --offset 256", source)["value"] != "75":
        assert time.monotonic() < deadline
        time.sleep(0.05)
    narrowed = check("refine --decreased", game)
    check("record --session range --event spend --amount 25", source)
    check("record --session bounded --event unknown", target)
    assert check("groups --session range", [])["groups"]["synchronized"] >= 1
    assert check("groups --session bounded", [])["coverage"] == "partial"
    discovery = check("discover --session bounded --balance 100,75", [], case="incomplete")
    assert discovery["coverage"] == "partial" and discovery["verdict"] == "inconclusive"
    check("write --session bounded --expect 75 --value 90 --dry-run", target, 7)
    assert narrowed["total_matches"] == 1 and narrowed["matches"][0]["value"] == "75"
    invalidated = narrowed["invalidated_candidates"]
    assert invalidated >= 1
    # The unchanged maximum is filtered while the released allocation expires.
    assert first["total_matches"] - narrowed["total_matches"] - invalidated >= 1
    check("write --expect 176402833 --value 1", transient, 13)
    check("watch", transient, 13)
    check("session fork --slot 1 --as expired", transient, 13)
    assert not Path(directory, "yen-expired.yen").exists()
    empty = check("refine --unchanged", transient, case="released")
    assert empty["total_matches"] == 0 and empty["invalidated_candidates"] == 1
    assert check("refine --unchanged", game)["invalidated_candidates"] == 0
    assert check("matches --session health", [])["matches"] == narrowed["matches"]
    session = Path(directory, "yen-health.yen")
    original = session.read_bytes()
    check("session checkpoint --slot 2 --event spend", ["--session", "health"])
    delta = check("session diff --slot 1 --to 2", ["--session", "health"])
    assert delta["expired"] == invalidated and delta["filtered"] >= 1 and delta["changed"] == 1
    checkpoint = Path(directory, "yen-health.2.yen")
    before = checkpoint.read_bytes()
    check("write --expect 75 --value 90 --slot 2", game, 2)
    for flags in ("--interval 0", "--interval 9", "--interval 1001", "--duration 60001",
                  "--duration 0", "--duration 6010 --interval 10"):
        check("watch " + flags, game, 2)
    for flags in ("--stable-for 0", "--stable-for 6000", "--stable-for 200 --changed",
                  "--changed --increased", "--decreased --value 75", "--timeout 0",
                  "--value 2147483648"):
        check("wait " + flags, game, 2)
    wait = "wait --timeout 400 --interval 100 "
    waited = check(wait + "--changed", game)["observation"]
    check_window(waited, "75", "timeout")
    steady = check(wait + "--stable-for 200", game)["observation"]
    if steady["outcome"] != "matched":
        assert steady["gaps"] and steady["outcome"] == "inconclusive"
    equal = check(wait + "--value 75", game)["observation"]
    assert equal["samples"] == 1 and equal["outcome"] == "matched"
    watch = "watch --duration 400 --interval 100"
    stable = check(watch, game)["observation"]
    check_window(stable, "75")
    if os.getenv("YEN_TEST_READBACK"):
        assert instrument(wait + "--stable-for 200", game, "gap.fixture")["observation"]["outcome"] == "inconclusive"
        assert instrument(wait + "--changed", game, "cancel.fixture")["observation"]["outcome"] == "cancelled"
        instrument(watch, game, "fail-sample.fixture", code=14)
        gap = instrument(watch, game, "gap.fixture")["observation"]
        assert gap["gaps"] and gap["outcome"] == "inconclusive"
        late = instrument("wait --stable-for 100 --timeout 100", game, "gap.fixture")
        assert late["observation"]["outcome"] == "inconclusive"
        assert instrument(watch, game, "cancel.fixture")["observation"]["outcome"] == "cancelled"
    assert session.read_bytes() == original
    edit = "write --expect 75 --value 90"
    for flags in ("--interval 100", "--verify-for 0", "--verify-for 100 --dry-run",
                  "--verify-for 100 --interval 101"):
        check(edit + " " + flags, game, 2)
    if os.getenv("YEN_TEST_READBACK"):
        observed_edit = edit + " --verify-for 500 --interval 100"
        for marker, sample_count in (("early.fixture", 1), ("delayed.fixture", 2)):
            result = instrument(observed_edit, game, marker, writes=1,
                                case="overwritten" if sample_count == 1 else None)
            Path(directory, "overwrite.fixture").unlink()
            Path(directory, "overwrite.done").unlink()
            observation = result["observation"]
            assert result["verified"] and observation["outcome"] == "changed"
            assert observation["expected"] == "90" and observation["observed"] == "42"
            assert observation["samples"] == sample_count and session.read_bytes() == original
            assert check("restore --expect 42", game)["verified"]
        for marker, error in (("fail-followup.fixture", "INCOMPLETE"),
                              ("deny-followup.fixture", "PERMISSION_DENIED")):
            failed = instrument(observed_edit, game, marker, writes=1)
            assert failed["verified"] and failed["observation"]["outcome"] == "inconclusive"
            assert failed["observation"]["error_code"] == error
            assert check("read --type i32 --offset 256", source)["value"] == "90"
            assert check("restore --expect 90", game)["verified"]
            assert session.read_bytes() == original
    check("write --expect 74 --value 90", game, 6)
    assert not check("write --expect 75 --value 90 --dry-run", game)["verified"]
    assert check("read --type i32 --offset 256", source)["value"] == "75"
    held = check(edit + " --verify-for 400", game)
    assert held["verified"]
    check_window(held["observation"], "90")
    assert check("read --type i32 --offset 256", source)["value"] == "90"
    resumed = check("session health", game)
    assert resumed["current_value"] == "90" and resumed["saved_value"] == "75"
    assert session.read_bytes() == original
    fork = check("session fork --slot 2 --as branch --increased", game)
    assert fork["session"] == "branch" and fork["matches"][0]["value"] == "90"
    branch = [*target, "--session", "branch"]
    check("session fork --slot 2 --as branch", game, 7)
    assert check("restore --expect 90 --dry-run", branch)["value"] == "90"
    assert check("restore --expect 90 --dry-run", game)["value"] == "75"
    assert checkpoint.read_bytes() == before
    for predicate in ("--changed", "--increased", "--value 90"):
        match = check(wait + predicate, game)["observation"]
        assert match["outcome"] == "matched" and match["samples"] == 1
    changed = check(watch, game)["observation"]
    assert changed["outcome"] == "changed" and changed["samples"] == 1
    assert changed["expected"] == "75" and changed["observed"] == "90"
    assert session.read_bytes() == original
    check("write --expect 75 --value 90", game, 6)
    signal = Path(directory, "overwrite.fixture")
    signal.touch(exist_ok=False)
    deadline = time.monotonic() + 5
    while not Path(directory, "overwrite.done").exists():
        assert time.monotonic() < deadline
        time.sleep(0.01)
    signal.unlink()
    Path(directory, "overwrite.done").unlink()
    assert check("read --type i32 --offset 256", source)["value"] == "42"
    assert check(wait + "--decreased", game)["observation"]["outcome"] == "matched"
    assert check("restore --expect 42", game)["verified"]
    assert check("write --expect 75 --value 90", game)["verified"]
    check("restore --expect 91", game, 6)
    restored = check("restore --expect 90 --verify-for 400", game)
    assert restored["verified"] and restored["observation"]["expected"] == "75"
    check_window(restored["observation"], "75")
    assert check("read --type i32 --offset 256", source)["value"] == "75"
    # A subsequent change requires a fresh expectation. Refinement moves the baseline.
    assert check("write --expect 75 --value 90", game)["verified"]
    assert check("refine --changed", game)["matches"][0]["value"] == "90"
    assert check("write --expect 90 --value 80", game)["verified"]
    Path(directory, "spend.fixture").touch()
    deadline = time.monotonic() + 5
    while check("read --type i32 --offset 256", source)["value"] != "70":
        assert time.monotonic() < deadline
    check("restore --expect 80", game, 6)
    assert not check("restore --expect 70 --dry-run", game)["verified"]
    assert check("restore --expect 70", game)["verified"]
    assert check("read --type i32 --offset 256", source)["value"] == "90"
    if os.getenv("YEN_TEST_READBACK"):
        instrument("write --expect 90 --value 81", game, "fail-verify.fixture", 15, 1)
        assert check("read --type i32 --offset 256", source)["value"] == "81"
        assert check("restore --expect 81", game)["verified"]
    check("refine --session live --unchanged --limit 0", source)
    assert check("aob --pattern DE", source)["total_matches"] == 1
    check("snapshot --output live.bin", source)
    Path(directory, "stop.fixture").touch()
    child.wait(timeout=90)
    Path(directory, "stop.fixture").unlink()
    check("inspect", source, 3)
    other, restarted = start(directory)
    check("refine --session live --changed", restarted, 13)
    game = ["--game", "yen-sandbox.exe", "--pid", restarted[3], "--session", "health"]
    check("session health", game, 13)
    check("record --session bounded --event idle", game[:4], 13)
    check("record --session range --event idle", restarted, 13)
    check("session fork --slot 2 --as restarted", game, 13)
    assert not Path(directory, "yen-restarted.yen").exists()
    check("watch", game, 13)
    check("refine --changed", game, 13)
    check("write --expect 90 --value 75", game, 13)
    check("restore --expect 90", game, 13)
    Path(directory, "stop.fixture").touch()
    other.wait(timeout=90)

    # Isolate the duplicate counter experiment from the other live scenarios.
    Path(directory, "stop.fixture").unlink()
    child, region = start(directory, "precision")
    region[-1] = "8192"
    target = ["--game", "yen-sandbox.exe", "--pid", region[3]]
    duplicates = [*target, "--session", "duplicates"]

    def field(offset):
        return int(check(f"read --type u32 --offset {offset}", region)["value"])

    def probe(command, args, code=0):
        if os.getenv("YEN_TEST_READBACK"):
            return instrument(command, args, code=code)
        return check(command, args, code)

    try:
        group = [*target, "--session", "mirrors"]
        origin = [*target, "--session", "origin"]
        hits = check("scan --type u32 --value 172839465", group)["matches"]
        assert [int(m["offset"], 16) for m in hits] == [int(region[5], 16) + i for i in (64, 68, 72)]
        check("session checkpoint --session mirrors --slot 1", [])
        probe("session fork --slot 1 --candidate 1 --unchanged --as origin", group)
        plan = "write --expect 172839465 --value 99999 --peers mirrors --peer-slot 1"
        apply = plan + " --authorize-propagation --verify-for 500 --interval 50"
        for invalid in (plan, plan + " --verify-for 500", plan + " --authorize-propagation",
                        apply + " --dry-run", apply.replace("--peer-slot 1", ""),
                        apply.replace("--peers mirrors", ""), apply + " --quiet",
                        apply.replace("99999", "172839465")):
            probe(invalid, origin, 2)
        probe(apply, group, 16)
        preview = probe(plan + " --dry-run", origin)
        assert not preview["verified"] and preview["propagation"]["outcome"] == "preview"
        assert field(64) == field(68) == field(72) == 172839465
        def propagate(marker=None):
            if os.getenv("YEN_TEST_READBACK"):
                result = instrument(apply, origin, marker, writes=1)
                assert ranges == [(int(region[5], 16) + 64, 4)]
            else:
                result = check(apply, origin)
            assert result["verified"]
            return result["propagation"]

        report = propagate()
        assert report["target"] == 1 and report["count"] == 3
        assert report["outcome"] == ("inconclusive" if report["gaps"] else "complete")
        assert [r["matched_last"] for r in report["rows"]] == [True, True, False]
        assert ["first_ms" in r for r in report["rows"]] == [True, True, False]
        assert field(64) == field(68) == 99999 and field(72) == 172839465
        probe(apply, origin, 6)
        assert check("restore --expect 99999", origin)["verified"]
        if os.getenv("YEN_TEST_READBACK"):
            for marker, outcome in (("fail-group.fixture", "inconclusive"),
                                    ("gap.fixture", "inconclusive"),
                                    ("cancel.fixture", "cancelled")):
                deadline = time.monotonic() + 5
                while field(68) != 172839465:
                    assert time.monotonic() < deadline
                    time.sleep(0.02)
                interrupted = propagate(marker)
                assert interrupted["outcome"] == outcome
                if marker == "fail-group.fixture":
                    assert interrupted["error_code"] and interrupted["rows"] == []
                if marker == "gap.fixture":
                    assert interrupted["gaps"] > 0
                assert check("restore --expect 99999", origin)["verified"]

        pair = [*target, "--session", "pair"]
        rows = check("scan --type f64 --value 81927.125", pair)["matches"]
        # Wine can retain additional copies on the stack.
        offsets = [int(row["offset"], 16) for row in rows]
        index = offsets.index(int(region[5], 16) + 136)
        assert index > 0 and offsets[index-1] == offsets[index] - 8
        ordinal = str(index + 1)
        check("session checkpoint --session pair --slot 1", [])
        pick = "session fork --slot 1 --as second --unchanged --candidate "
        for invalid in ("0", str(len(rows)+1), "-1", "18446744073709551616"):
            probe(pick + invalid, pair, 2)
        probe(pick.replace("--unchanged", "--changed") + "1", pair, 2)
        probe(pick + ordinal, [*target[:2], "--session", "pair"], 2)
        assert not Path(directory, "yen-second.yen").exists()
        selected_row = probe(pick + ordinal, pair)
        assert selected_row["matches"] == [rows[index]] and selected_row["candidate"] == index + 1
        probe(pick + ordinal, pair, 7)
        single = [*target, "--session", "second"]
        edit_double = "write --expect 81927.125 --value 99999"
        probe(edit_double, pair, 16)
        probe(edit_double + " --candidate 2", pair, 2)
        assert not probe(edit_double + " --dry-run", single)["verified"]
        assert check(edit_double, single)["verified"]
        probe(pick.replace("second", "stalevalue") + ordinal, pair, 6)
        assert not Path(directory, "yen-stalevalue.yen").exists()
        assert check("read --offset 128 --type f64", region)["value"] == "81927.125"
        assert check("read --offset 136 --type f64", region)["value"] == "99999"
        assert check("restore --expect 99999", single)["verified"]
        assert check("matches --session pair --slot 1", [])["matches"] == rows
        # A separate transition filters out incidental copies before probing f64.
        Path(directory, "refresh.fixture").touch()
        assert child.stdout.readline().strip() == "refreshed"
        assert check("refine --value 36216.75", pair)["total_matches"] == 2
        check("session checkpoint --session pair --slot 2", [])
        probe("session fork --slot 2 --candidate 2 --as right --unchanged", pair)
        right = [*target, "--session", "right"]
        double_plan = "write --expect 36216.75 --value 99999 --peers pair --peer-slot 2"
        probe(double_plan.replace("--peers pair --peer-slot 2", "--peers mirrors --peer-slot 1")
              + " --dry-run", right, 13)
        assert probe(double_plan + " --dry-run", right)["propagation"]["target"] == 2
        double_report = check(double_plan + " --authorize-propagation --verify-for 200", right)
        assert [r["matched_last"] for r in double_report["propagation"]["rows"]] == [False, True]
        assert check("restore --expect 99999", right)["verified"]
        found = check("scan --type u32 --value 314159265", duplicates)
        assert found["total_matches"] == 2
        tick = field(4092)
        change = "write --expect 314159265 --value 987654321"
        probe(change, duplicates, 16)
        assert field(0) == field(4088) == 314159265
        assert field(4092) > tick
        context = "context --as selected --relative 8 --value 29"
        selected = [*target, "--session", "selected"]
        original = Path(directory, "yen-duplicates.yen").read_bytes()
        for args, code in (("12 --value 71",16), ("8 --value 28",6), ("-4 --value 17",5),
                           ("0 --value 29",2), ("3 --value 29",2), ("68 --value 29",2),
                           ("18446744073709551616 --value 29",2), ("8 --value 4294967296",2)):
            probe("context --as selected --relative "+args, duplicates, code)
            assert not Path(directory, "yen-selected.yen").exists()
        for flag in ("--offset 0", "--base 0", "--type u64", "--width 8", "--slot 1"):
            probe(context+" "+flag, duplicates, 2)
        result = probe(context,duplicates)
        assert result == dict(session="selected",type="u32",total_matches=1,guarded=True)
        probe(context, duplicates, 7)
        assert Path(directory, "yen-duplicates.yen").read_bytes() == original
        assert check("session show --session selected", [])["guarded"]
        row = check("matches --session selected", [])["matches"][0]
        assert int(row["offset"],16) == int(region[5],16)+4088
        probe("refine --unchanged",selected,9)
        check("session checkpoint --session selected --slot 1", [])
        probe("session fork --slot 1 --as bypass",selected,9)
        address = int(region[5], 16)+4088
        undo = "restore --expect 987654321"
        saved = Path(directory, "yen-selected.yen").read_bytes()

        def guarded(command, code=0, marker=None, writes=0, case=None):
            if not os.getenv("YEN_TEST_READBACK"):
                return check(command, selected, code)
            result = instrument(command, selected, marker, code, writes,
                                int("--dry-run" not in command), case)
            assert ranges == [(address, 4)]*writes
            return result

        def shift(active):
            flag = Path(directory, "shift.fixture")
            if active:
                flag.touch()
            else:
                flag.unlink()
            deadline = time.monotonic()+5
            while field(4096) != (30 if active else 29):
                assert time.monotonic() < deadline
                time.sleep(0.01)

        for flag in ("--offset 0", "--type u64", "--width 8"):
            probe(change+" "+flag, selected, 2)
        probe("write --expect 0 --value 90", selected, 6)
        assert not guarded(change+" --dry-run")["verified"]
        shift(True)
        guarded(change, 6)
        guarded(change+" --dry-run", 6)
        assert field(4088)==314159265
        shift(False)
        tick = field(4092)
        assert guarded(change, writes=1, case="concurrent")["verified"]
        assert field(4088)==987654321 and field(0)==314159265 and field(4092)>tick
        guarded(change, 6)
        assert not guarded(undo+" --dry-run")["verified"]
        shift(True)
        guarded(undo, 6)
        assert field(4088)==987654321
        shift(False)
        tick = field(4092)
        assert guarded(undo, writes=1, case="restored")["verified"]
        assert field(4088)==field(0)==314159265 and field(4092)>tick
        if os.getenv("YEN_TEST_READBACK"):
            partial = guarded(change, 14, "partial.fixture", 1, case="partial")
            assert partial == dict(mutation="uncertain", requested_bytes=4, bytes_reported=2)
            live = field(4088)
            assert live == (314159265 & 0xffff0000) | (987654321 & 0xffff)
            failed = guarded(f"restore --expect {live}", 15, "fail-verify.fixture", 1)
            assert failed == dict(mutation="uncertain", requested_bytes=4, bytes_reported=4)
            assert field(4088)==field(0)==314159265
        assert Path(directory, "yen-selected.yen").read_bytes()==saved
        Path(directory, "release.fixture").touch()
        assert child.stdout.readline().strip()=="released"
        region[-1]="4096"
        probe(context.replace("selected","expired"), duplicates, 13)
        guarded(change,13)
        guarded("restore --expect 314159265",13)
        assert field(4088)==field(0)==314159265
        Path(directory, "replace.fixture").touch()
        replacement = child.stdout.readline().strip()
        assert replacement and int(replacement, 16) != int(region[5], 16)
        guarded(change,13)
        probe(context.replace("selected","stale"), duplicates, 13)
        expired = check("refine --unchanged", duplicates)
        assert expired["total_matches"] == 0 and expired["invalidated_candidates"] == 2
        region[5] = replacement
        assert field(0) == field(4088) == 314159265
    finally:
        Path(directory, "stop.fixture").touch()
        child.wait(timeout=90)

if os.getenv("YEN_TEST_READBACK"):
    report_live(samples)
