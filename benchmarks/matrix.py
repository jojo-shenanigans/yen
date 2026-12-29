"""Offline v1 replay costs. Only aggregates leave the fixture directory."""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKILL = ROOT / 'skills/yen'
LIVE = {'overwritten': 'changed', 'released': 'expired', 'concurrent': 'verified',
        'restored': 'restored', 'incomplete': 'inconclusive', 'partial': 'stop'}


def tokenizer():
    import tiktoken
    assert tiktoken.__version__ == '0.12.0'
    encoding = tiktoken.encoding_for_model('gpt-4.1-2025-04-14')
    assert encoding.name == 'o200k_base'
    return encoding


def measure(argv, directory):
    start = time.monotonic()
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err, subprocess.Popen(
            argv, cwd=directory, stdout=out, stderr=err) as proc:
        while True:
            pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
            if pid:
                proc.returncode = os.waitstatus_to_exitcode(status)
                break
            if time.monotonic() - start > 30:
                proc.kill()
                raise subprocess.TimeoutExpired(argv, 30)
            time.sleep(0.001)
        out.seek(0)
        err.seek(0)
        result = subprocess.CompletedProcess(argv, proc.returncode, out.read(), err.read())
    rss = usage.ru_maxrss * (1 if sys.platform == 'darwin' else 1024)
    return result, (time.monotonic() - start) * 1000, rss


def live_decision(doc):
    r = doc['result']
    assert r.get('persistence', 'unknown') == 'unknown'
    if not doc['ok']:
        assert r['mutation'] == 'uncertain' and doc['error']['retryable'] is False
        return 'stop'
    if r.get('coverage') == 'partial':
        assert r['verdict'] == 'inconclusive'
        return 'inconclusive'
    if doc['command'] == 'refine':
        assert r['complete'] and not r['total_matches'] and r['invalidated_candidates']
        return 'expired'
    assert r['verified'] is True
    if 'observation' in r:
        return r['observation']['outcome']
    return 'restored' if doc['command'] == 'restore' else 'verified'


def report_live(samples):
    assert set(samples) == set(LIVE) | {'doctor'}
    encoding = tokenizer() if os.getenv('YEN_TOKENS') else None
    for name, expected in LIVE.items():
        doc = json.loads(samples[name][1])
        assert live_decision(doc) == expected
        for mode in ('warm', 'cold'):
            calls = [samples[name]]
            parts = []
            if mode == 'cold':
                calls.insert(0, samples['doctor'])
                parts = [(SKILL / p).read_text() for p in
                         ('SKILL.md', 'references/crossover.md', 'references/sources.md')]
            for command, response, _, _ in calls:
                parts.extend([command, response])
            size = sum(len(part.encode()) for part in parts)
            assert size <= (16000 if mode == 'cold' else 768)
            row = dict(matrix=1, case=name, mode=mode, calls=len(calls), decision=expected,
                       bytes=size, elapsed_ms=round(sum(c[2] for c in calls), 2),
                       peak_bytes=max(c[3] for c in calls), user_turns=1)
            if encoding:
                row['tokens'] = sum(len(encoding.encode_ordinary(p)) for p in parts)
            print(json.dumps(row))
