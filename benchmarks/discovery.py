"""Compare scripted follow-ups from the same two purchases. Print only aggregate costs."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
from balance import ACTIONS, replay


def measure(exe, generic):
    extra = (('spend', 1), ('spend', 2)) if generic else ()
    actions = ACTIONS[:3] + extra + (('earn', 34), ('idle', 0))
    size = calls = 0
    with tempfile.TemporaryDirectory() as directory:
        def call(*args):
            nonlocal size, calls
            data = subprocess.check_output([exe, *args, '--session', 'trial', '--json'],
                                           cwd=directory, timeout=10)
            calls += 1
            size += len(data)
            return json.loads(data)['result']

        for turn, (event, amount, _) in enumerate(replay(directory, 11, actions=actions)):
            source = ['--input', f'turn{turn}.bin']
            if turn == 0:
                call('baseline', *source)
                continue
            if turn > 2:
                suggestion = call('suggest')['next']
                if not generic or event != 'spend':
                    assert suggestion == event
                else:
                    assert suggestion == 'earn'
            flags = ['--amount', str(amount)] if amount else []
            call('record', '--event', event, *flags, *source)
        assert call('suggest')['reason'] == 'indistinguishable'
        assert call('groups')['groups']['synchronized'] == 2
    return dict(followups=len(actions)-3, calls=calls, stdout_bytes=size)


if __name__ == '__main__':
    binary = Path(sys.argv[1]).resolve()
    generic = measure(binary, True)
    guided = measure(binary, False)
    assert guided['stdout_bytes'] < generic['stdout_bytes']
    print(json.dumps(dict(generic=generic, guided=guided)))
