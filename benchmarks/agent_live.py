"""Compare response-driven Wine workflows using the production CLI and sandbox."""
import asyncio
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from agent import VERSION, client, decision


async def replay(argv, directory, target, trial, persistent):
    start = time.perf_counter()
    docs = []
    async with client['workflow'](argv, directory, VERSION, persistent=persistent) as request:
        checked = time.perf_counter()
        for case, value, count in (('dense', '172839465', 262144), ('sparse', '314159265', 64)):
            args = [*target, '--session', f'{case}{trial}{int(persistent)}', '--limit', '0']
            scan = await request('scan', '--type', 'u32', '--align', '4', '--value', value, *args)
            assert scan['result']['pid'] == int(target[-1]) and decision(scan) == ('ask', count)
            # The fixture supplies the next known observation without a human delay.
            refine = await request('refine', '--unchanged', *args)
            assert decision(refine) == ('ask', count)
            assert refine['result']['pid'] == int(target[-1])
            assert refine['result']['invalidated_candidates'] == 0
            docs.extend((scan, refine))
        done = time.perf_counter()
    end = time.perf_counter()
    return docs, [(checked - start) * 1000, (done - checked) * 1000, (end - start) * 1000]


async def main():
    launcher = sys.argv[1:-2]
    exe, sandbox = map(Path.resolve, map(Path, sys.argv[-2:]))
    samples = {False: [], True: []}
    with tempfile.TemporaryDirectory() as directory:
        child = subprocess.Popen([*launcher, sandbox, 'profile'], cwd=directory,
                                 stdout=subprocess.PIPE, text=True)
        try:
            pid = child.stdout.readline().strip()
            assert pid.isdecimal() and child.poll() is None
            target = ['--game', sandbox.name, '--pid', pid]
            for trial in range(8):
                results = []
                for persistent in (False, True) if trial % 2 else (True, False):
                    docs, times = await replay([*launcher, exe], directory, target, trial, persistent)
                    results.append(docs)
                    if trial:
                        samples[persistent].append(times)
                assert results[0] == results[1]
        finally:
            Path(directory, 'stop.fixture').touch()
            child.wait(timeout=10)
        assert child.returncode == 0
    print('persistent doctor_ms requests_ms total_ms total_min total_max')
    for mode, rows in samples.items():
        cols = list(zip(*rows))
        print(mode, *(round(statistics.median(c), 3) for c in cols),
              round(min(cols[-1]), 3), round(max(cols[-1]), 3))


if __name__ == '__main__':
    if not __debug__ or len(sys.argv) < 4:
        sys.exit('Use assertions and pass launcher, yen.exe and yen-sandbox.exe')
    asyncio.run(main())
