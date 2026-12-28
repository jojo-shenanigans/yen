"""Measure stdout for one missing operand against a compact candidate table."""
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def measure(exe, width):
    earned = [33, 33, 33, 33, 67, 67]
    spent = [0, 10, 25, 25, 25, 30]
    columns = [earned, spent] + [[i]*6 for i in range(2, width)]
    events = ('start', 'spend', 'spend', 'idle', 'earn', 'spend')
    with tempfile.TemporaryDirectory() as directory:
        def call(*args):
            return subprocess.check_output([exe, *args, '--session', 'trial', '--json'],
                                           cwd=directory, timeout=10)

        for i, event in enumerate(events):
            path = Path(directory, str(i))
            path.write_bytes(struct.pack(f'<{width}i', *(col[i] for col in columns)))
            args = ['baseline'] if not i else ['record', '--event', event]
            call(*args, '--input', path.name)
        data = call('relate', '--balance', '33,23,8,8,42,37', '--earned', '1')
        assert json.loads(data)['result']['observed_ids'] == [2]
    return dict(columns=width, table_bytes=len(json.dumps(columns, separators=(',', ':'))),
                response_bytes=len(data))


if __name__ == '__main__':
    for size in (4, 32, 1024):
        print(json.dumps(measure(Path(sys.argv[1]).resolve(), size)))
