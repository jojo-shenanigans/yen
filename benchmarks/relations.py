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


def evaluate(exe, runs=10):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
    from balance import replay
    cases = dict(zero=dict(initial_spent=0), nonzero={}, collection=dict(collection=True),
                 unavailable=dict(unavailable=True), mirror=dict(mirror=True),
                 decoy=dict(decoy=True), cache_only=dict(unavailable=True, cache=True))
    for name, options in cases.items():
        hits = false_positives = rejected = unresolved = 0
        for seed in range(runs):
            with tempfile.TemporaryDirectory() as cwd:
                def call(*args):
                    data = subprocess.check_output([exe, *args, '--session', 'trial', '--json'],
                                                   cwd=cwd, timeout=10)
                    return json.loads(data)['result']

                reports = []
                trace = replay(cwd, seed, validate=True, **options)
                for i, (event, amount, display) in enumerate(trace):
                    reports.append(str(display))
                    args = ['record', '--event', event] if i else ['baseline']
                    if amount:
                        args.extend(['--amount', str(amount)])
                    call(*args, '--input', f'turn{i}.bin')
                result = call('discover', '--balance', ','.join(reports))
                assert result['persistence'] == 'unknown' and not result['truncated']
                assert result['survivors'] == len(result['explanations'])
                rejected += result['holdout_rejections']
                unresolved += result['verdict'] == 'inconclusive'
                # The evaluator alone knows which series are direct operands.
                start = options.get('initial_spent', 7)
                for pair in result['explanations']:
                    assert pair['validation_balance'] == 37
                    if (pair['earned'], pair['spent']) == (67+start, 25+start):
                        hits += 1
                    else:
                        false_positives += 1
        print(json.dumps(dict(case=name, runs=runs, direct=hits, false_positives=false_positives,
                              rejected=rejected, inconclusive=unresolved)))


if __name__ == '__main__':
    for size in (4, 32, 1024):
        print(json.dumps(measure(Path(sys.argv[1]).resolve(), size)))
    evaluate(Path(sys.argv[1]).resolve())
