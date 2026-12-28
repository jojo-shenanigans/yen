"""Offline native replay. Optional token counts use a pinned local vocabulary."""
import argparse
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from version import version as VERSION
from matrix import measure, tokenizer

SCAN = 'scan --input initial.bin --type i32 --value 100 --session hp'
REFINE = 'refine --input damaged.bin --session hp --decreased'
CASES = {
    'unique': ('confirm', '0x100', '75'),
    'ambiguous': ('ask', 2),
    'zero': ('stop', 0),
    'stale': ('stop', 'STALE_SOURCE'),
}


EXTRA = {'resumed': ('confirm', '75'), 'derived': ('consistent', 67, 25),
         'synchronized': ('inconclusive', 2)}


def extended(case, directory, call):
    if case == 'resumed':
        call(SCAN + ' --limit 0')
        call(REFINE)
        saved = call('session history --session hp')['result']['saved_value']
        current = call('session health --session hp --input damaged.bin')['result']['current_value']
        assert current == saved
        return 'confirm', current
    from balance import replay as trace
    events = trace(directory, 11, validate=True, initial_spent=0, mirror=case == 'synchronized')
    balances = []
    for i, (event, amount, display) in enumerate(events):
        balances.append(str(display))
        action = 'record --event ' + event if i else 'baseline'
        if amount:
            action += f' --amount {amount}'
        call(action + f' --input turn{i}.bin --session points')
    result = call('discover --session points --balance ' + ','.join(balances))['result']
    assert result['persistence'] == 'unknown' and not result['truncated']
    if result['uniqueness'] == 'tied':
        return 'inconclusive', result['survivors']
    pair, = result['explanations']
    assert result['coverage'] == 'complete' and pair['validation_balance'] == 37
    return 'consistent', pair['earned'], pair['spent']


def compatible(doc, version, live=False):
    if not isinstance(doc, dict) or doc.get('schema_version') != 1 or doc.get('ok') is not True:
        return False
    r = doc.get('result')
    if not isinstance(r, dict):
        return False
    if (doc.get('command') != 'doctor' or r.get('version') != version
            or r.get('cwd', '') is not None or r.get('session_access') is not True
            or not r.get('platform') or not r.get('arch')):
        return False
    if live and (r['platform'], r['arch']) != ('windows', 'x86_64'):
        return False
    commands = r.get('commands')
    versions = r.get('session_versions')
    sources = r.get('sources')
    if (not isinstance(commands, list) or not all(c in commands for c in ('scan', 'refine'))
            or not isinstance(versions, list) or (3 if live else 1) not in versions
            or not isinstance(sources, list)):
        return False
    return any(isinstance(s, dict) and s.get('kind') == ('runtime' if live else 'dump') and s.get('available') is True
               and (not live or s.get('game_scan') is True) for s in sources)


def decision(doc):
    if not doc['ok']:
        assert doc['error']['retryable'] is False
        return 'stop', doc['error']['code']
    result = doc['result']
    assert result['complete'] is True
    count = result['total_matches']
    if count == 1:
        match, = result['matches']
        return 'confirm', match['offset'], match['value']
    return ('ask' if count else 'stop'), count


def replay(exe, sandbox, case, mode, baseline):
    calls = []
    peak = 0

    def call(command, status=0):
        nonlocal peak
        args = [*command.split(), '--json']
        assert args[0] in ('doctor', 'version', 'capabilities', 'inspect', 'scan', 'refine',
                           'matches', 'record', 'baseline', 'discover', 'session')
        proc, _, rss = measure([exe, *args], directory)
        peak = max(peak, rss)
        assert proc.returncode == status, command
        response = proc.stdout.decode('utf-8')
        doc = json.loads(response)
        assert doc['ok'] is (status == 0) and doc['schema_version'] == 1
        assert doc['command'] == (args[1] if args[0] == 'session' else args[0])
        if command == 'doctor':
            # Replace the variable private prefix before counting the legacy transcript.
            doc['result']['cwd'] = '/fixture'
            response = json.dumps(doc, separators=(',', ':')) + '\n'
        calls.append(('yen ' + command + ' --json', response))
        return doc

    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([sandbox], cwd=directory, check=True, timeout=10)
        Path(directory, 'short.bin').write_bytes(b'x')
        start = time.monotonic()
        if mode == 'cold':
            if baseline:
                for command in ('version', 'capabilities', 'doctor'):
                    assert call(command)['result']['version'] == '0.3.1'
            else:
                assert compatible(call('doctor --no-path'), VERSION)
            if case not in EXTRA:
                assert call('inspect --input initial.bin')['result']['size'] == 512
        if case in EXTRA:
            outcome = extended(case, directory, call)
            assert outcome == EXTRA[case]
        else:
            scan = SCAN.replace('100', '999') if case == 'zero' else SCAN
            doc = call(scan if mode == 'example' else scan + ' --limit 0')
            if case in ('unique', 'stale'):
                assert decision(doc) == CASES['ambiguous']
                if case == 'stale':
                    doc = call(REFINE.replace('damaged.bin', 'short.bin'), 13)
                else:
                    doc = call(REFINE)
                    if mode == 'example':
                        assert decision(doc) == CASES[case]
                        call('matches --session hp')
            outcome = decision(doc)
            assert outcome == CASES[case]
        elapsed = time.monotonic() - start
    return calls, outcome, round(elapsed * 1000, 2), peak


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('sandbox', type=Path)
    parser.add_argument('--baseline', action='store_true', help='Replay the 0.3.1 diagnostic sequence')
    parser.add_argument('--tokens', action='store_true')
    parser.add_argument('--skill', type=Path)
    args = parser.parse_args()
    if not __debug__:
        parser.error('Scoring requires assertions')
    if args.baseline and not args.skill:
        parser.error('--baseline requires the original --skill directory')
    if not args.skill:
        args.skill = ROOT / 'skills/yen'
    if args.tokens:
        encoding = tokenizer()
        model = 'gpt-4.1-2025-04-14'
    cases = CASES if args.baseline else {**CASES, **EXTRA}
    instructions = (args.skill / 'SKILL.md').read_text()
    for mode in ('example', 'warm', 'cold'):
        for case in (['unique'] if mode == 'example' else cases):
            calls, outcome, ms, rss = replay(
                args.exe.resolve(), args.sandbox.resolve(), case, mode, args.baseline)
            sizes = [len(response.encode()) for _, response in calls]
            if case == 'unique' and mode != 'cold':
                assert sizes == ([238, 206, 192] if mode == 'example' else [172, 206]), sizes
            skill = [instructions] if mode == 'cold' else []
            if case == 'stale' and 'STALE_SOURCE' not in instructions:
                skill.append((args.skill / 'references/errors.md').read_text())
            parts = dict(skill=skill, arguments=[a for a, _ in calls],
                         responses=[r for _, r in calls])
            row = dict(matrix=1, case=case, mode=mode, baseline=args.baseline, decision=outcome, calls=len(calls),
                       retries=0, user_turns=6 if case in ("derived", "synchronized") else 1, elapsed_ms=ms, peak_bytes=rss,
                       bytes={k: sum(len(x.encode()) for x in v) for k, v in parts.items()})
            if args.tokens:
                row.update(model=model, tokenizer=encoding.name, wrapper='yen-cli-v1')
                row['tokens'] = {k: sum(len(encoding.encode_ordinary(x)) for x in v)
                                 for k, v in parts.items()}
            if not args.baseline:
                count = dict(unique=2, stale=2, ambiguous=1, zero=1, resumed=4,
                             derived=7, synchronized=7)[case]
                overhead = {'example': 1, 'warm': 0, 'cold': 2 if case in CASES else 1}
                assert len(calls) == count + overhead[mode]
                budget = 4000 if case in CASES else 5000
                assert sum(row['bytes'].values()) <= (budget if mode == 'cold' else 1800)
                if args.tokens and mode == 'cold' and case in CASES:
                    assert sum(row['tokens'].values()) <= 950
            print(json.dumps(row))


if __name__ == '__main__':
    main()
