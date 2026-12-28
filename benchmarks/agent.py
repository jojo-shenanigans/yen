"""Offline native replay. Optional token counts use a pinned local vocabulary."""
import argparse
import json
import os
import resource
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from version import version as VERSION

SCAN = 'scan --input initial.bin --type i32 --value 100 --session hp'
REFINE = 'refine --input damaged.bin --session hp --decreased'
CASES = {
    'unique': ('confirm', '0x100', '75'),
    'ambiguous': ('ask', 2),
    'zero': ('stop', 0),
    'stale': ('stop', 'STALE_SOURCE'),
}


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
        with tempfile.TemporaryFile() as out, subprocess.Popen(
                [exe, *args], cwd=directory, stdout=out) as proc:
            _, code, usage = os.wait4(proc.pid, 0)
            proc.returncode = os.waitstatus_to_exitcode(code)
            peak = max(peak, usage.ru_maxrss)
            assert proc.returncode == status, command
            out.seek(0)
            response = out.read().decode('utf-8')
        doc = json.loads(response)
        assert doc['ok'] is (status == 0) and doc['schema_version'] == 1
        assert doc['command'] == args[0]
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
            assert call('inspect --input initial.bin')['result']['size'] == 512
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
    return calls, outcome, round(elapsed * 1000, 2), peak if sys.platform == 'darwin' else peak * 1024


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
        import tiktoken
        assert tiktoken.__version__ == '0.12.0'
        model = 'gpt-4.1-2025-04-14'
        encoding = tiktoken.encoding_for_model(model)
        assert encoding.name == 'o200k_base'
    instructions = (args.skill / 'SKILL.md').read_text()
    for mode in ('example', 'warm', 'cold'):
        for case in (['unique'] if mode == 'example' else CASES):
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
            row = dict(case=case, mode=mode, baseline=args.baseline, decision=outcome, calls=len(calls),
                       retries=0, user_turns=1, elapsed_ms=ms, peak_bytes=rss,
                       bytes={k: sum(len(x.encode()) for x in v) for k, v in parts.items()})
            if args.tokens:
                row.update(model=model, tokenizer=encoding.name, wrapper='yen-cli-v1')
                row['tokens'] = {k: sum(len(encoding.encode_ordinary(x)) for x in v)
                                 for k, v in parts.items()}
            print(json.dumps(row))


if __name__ == '__main__':
    main()
