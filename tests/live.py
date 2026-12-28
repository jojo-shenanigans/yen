"""Pass a launcher and its flags, then absolute paths to yen and yen-sandbox."""
import json
import subprocess
import sys
import tempfile
import time

launcher = sys.argv[1:-2]
yen, sandbox = sys.argv[-2:]


def start(directory):
    child = subprocess.Popen([*launcher, sandbox, "live"], cwd=directory,
                             stdout=subprocess.PIPE, text=True)
    pid, base = child.stdout.readline().split()
    return child, ["--source", "runtime", "--pid", pid, "--base", base, "--length", "512"]


with tempfile.TemporaryDirectory() as directory:
    def check(command, source, code=0):
        proc = subprocess.run([*launcher, yen, *command.split(), *source, "--json"],
                              cwd=directory, capture_output=True, timeout=30)
        assert proc.returncode == code, (proc.stdout, proc.stderr)
        data = json.loads(proc.stdout)
        assert data["ok"] == (code == 0)
        print(command, data, flush=True)
        return data.get("result")

    child, source = start(directory)
    assert check("inspect", source)["birth"] != "0"
    assert check("read --type i32 --offset 260", source)["value"] == "100"
    assert check("scan --session live --type i32 --unknown --align 4 --limit 0", source)["total_matches"] == 128
    check("refine --session live --changed", [*source[:-1], "511"], 13)
    time.sleep(1.2)
    check("refine --session live --unchanged --limit 0", source)
    assert check("aob --pattern DE", source)["total_matches"] == 1
    check("snapshot --output live.bin", source)
    child.wait(timeout=90)
    check("inspect", source, 3)
    other, restarted = start(directory)
    check("refine --session live --changed", restarted, 13)
    other.wait(timeout=90)
