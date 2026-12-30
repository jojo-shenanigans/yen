"""Exercise the replay policy with synthetic launcher and game outcomes."""
import asyncio
import json
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'benchmarks'))
from agent import VERSION, client, compatible, decision

runtime = dict(kind='runtime', available=True, game_scan=True)
result = dict(version=VERSION, platform='windows', arch='x86_64', cwd=None,
              commands=["scan", "refine"], session_versions=[3], session_access=True, sources=[runtime])
doctor = dict(command='doctor', ok=True, schema_version=1, result=result)
assert compatible(doctor, VERSION, live=True)
for failed in (dict(doctor, result=dict(result, commands=[])),
               dict(doctor, result=dict(result, session_versions=[1])),
               dict(doctor, result=dict(result, sources=[None])), None, '', dict(doctor, result={}), dict(doctor, ok=False),
               dict(doctor, schema_version=2),
               dict(doctor, result=dict(result, cwd='/private')),
               dict(doctor, result=dict(result, session_access=False)),
               dict(doctor, result=dict(result, version='unknown')),
               dict(doctor, result=dict(result, sources=[dict(runtime, available=False)]))):
    assert not compatible(failed, VERSION, live=True)

for bad in (dict(ok=False, error=dict(code='STALE_SOURCE', retryable=True)),
            dict(ok=True, result=dict(complete=False, total_matches=0)),
            dict(ok=True, result=dict(complete=True, total_matches=1, matches=[]))):
    try:
        decision(bad)
    except (AssertionError, ValueError):
        continue
    raise AssertionError('Accepted unsafe retry or missing evidence')

from matrix import live_decision

for bad in (dict(ok=False, result=dict(mutation='uncertain'), error=dict(retryable=True)),
            dict(ok=True, result=dict(persistence='known', verified=True), command='write'),
            dict(ok=True, result=dict(coverage='partial', verdict='consistent'))):
    try:
        live_decision(bad)
    except AssertionError:
        continue
    raise AssertionError('Accepted an unsafe live decision')


async def check_workflow():
    for args in (('',), ('one\ntwo',), ('a\tb',), ('x',) * 97, ('é' * 8193,)):
        try:
            client['frame'](args)
        except ValueError:
            continue
        raise AssertionError('Accepted invalid request')
    assert client['frame'](('scan', 'two words')) == b'scan\ttwo words\n'

    caps = dict(doctor, result=dict(result, persistent=True))
    script = """import sys
assert input() == 'doctor\\t--no-path'
print(sys.argv[1], flush=True)
assert input() == 'scan\\t--pid\\t42'
print(sys.argv[2], flush=True)
assert not sys.stdin.read()
"""
    scan = dict(command='scan', schema_version=1, ok=True,
                result=dict(pid=42, complete=True, total_matches=2))
    with tempfile.TemporaryDirectory() as directory:
        for reply in (scan, dict(scan, command='refine'), dict(scan, ok=False),
                      dict(scan, result=dict(scan['result'], pid=43)),
                      dict(scan, result=dict(scan['result'], mutation='uncertain'))):
            argv = [sys.executable, '-c', script, json.dumps(caps), json.dumps(reply)]
            async with client['workflow'](argv, directory, VERSION, timeout=5) as request:
                try:
                    doc = await request('scan', '--pid', '42')
                except RuntimeError:
                    assert reply != scan
                else:
                    assert reply == doc == scan
                try:
                    await request('write' if reply == scan else 'refine')
                except RuntimeError:
                    continue
                raise AssertionError('Accepted edit or continued after failure')


asyncio.run(check_workflow())
