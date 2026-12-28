"""Exercise the replay policy with synthetic launcher and game outcomes."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'benchmarks'))
from agent import VERSION, compatible, decision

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
