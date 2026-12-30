"""Exercise the installed command contract in a fresh, private directory."""
from balance import check_fixture, replay
from version import version
import json
import os
import shlex
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
try:
    import jsonschema
except ImportError:
    if os.getenv('YEN_SCHEMA'):
        raise
    validator = None
else:
    schema = json.loads((root/'schemas/response.json').read_text())
    jsonschema.Draft202012Validator.check_schema(schema)
    validator = jsonschema.Draft202012Validator(schema)
    for command in schema["properties"]["command"]["enum"]:
        assert not validator.is_valid(dict(schema_version=1, command=command, ok=True, result={}))
    report = dict(target=1, count=2, outcome="complete", samples=2, gaps=0, elapsed_ms=50,
                  rows=[dict(candidate=1, first_ms=0, matched_last=True),
                        dict(candidate=2, matched_last=False)])
    result = dict(pid=1, type="f64", original="1", value="2", verified=True, propagation=report)
    probe = dict(schema_version=1, command="write", ok=True, result=result)
    validator.validate(probe)
    for bad in (dict(report, gaps=1), dict(report, target=0), dict(report, rows=[]),
                dict(report, outcome="preview"), dict(report, error_code="STALE_SOURCE")):
        assert not validator.is_valid(dict(probe, result=dict(result, propagation=bad)))
    assert not validator.is_valid(dict(probe, command="restore"))
    guarded = dict(session="filtered", type="i32", total_matches=1, guarded=True)
    for invalid in (dict(guarded, type="i64"), dict(guarded, total_matches=2), dict(guarded, guarded=False)):
        assert not validator.is_valid(dict(schema_version=1, command="context", ok=True, result=invalid))
    uncertain = dict(schema_version=1, command="write", ok=False,
                     result=dict(mutation="uncertain", requested_bytes=4, bytes_reported=2),
                     error=dict(code="INCOMPLETE", message="Inspect the target.", retryable=False))
    validator.validate(uncertain)
    for invalid in (dict(uncertain, command="read"),
                    dict(uncertain, error=dict(uncertain["error"], retryable=True)),
                    dict(uncertain, result=dict(uncertain["result"], verified=True)),
                    dict(uncertain, result=dict(mutation="uncertain"))):
        assert not validator.is_valid(invalid)
    sample = dict(outcome='unchanged_in_window', expected='75', observed='75',
                  samples=5, gaps=0, elapsed_ms=400)
    watched = dict(pid=1, type='i32', observation=sample)
    envelope = dict(schema_version=1, command='watch', ok=True, result=watched)
    validator.validate(envelope)
    assert not validator.is_valid(dict(envelope, command='wait'))
    for bad in (dict(sample, samples=0), dict(sample, gaps=1), dict(sample, samples=602),
                dict(sample, error_code='STALE_SOURCE')):
        assert not validator.is_valid(dict(envelope, result=dict(watched, observation=bad)))
    for command in ('write', 'restore'):
        edit = dict(type='i32', original='100', value='90', verified=True, pid=1)
        for key in edit:
            partial = edit.copy()
            del partial[key]
            assert not validator.is_valid(dict(schema_version=1, command=command, ok=True, result=partial))
launcher = sys.argv[1:-2]
exe, sandbox = sys.argv[-2:]
calls = 0


def run(args, status=0, expected=None):
    global calls
    proc = subprocess.run([*launcher, exe, *shlex.split(args), '--json'],
                          cwd=directory, capture_output=True, timeout=45)
    assert proc.returncode == status, (args, proc.returncode, proc.stdout, proc.stderr)
    doc = json.loads(proc.stdout)
    if validator:
        validator.validate(doc)
    assert doc['ok'] == (not status), doc
    if expected:
        if validator:
            validator.validate(expected)
        assert doc['command'] == expected['command'] and doc['schema_version'] == 1
        if status:
            assert doc['error']['code'] == expected['error']['code']
            assert doc['error']['retryable'] is False
        elif 'usage' in expected['result']:
            assert set(expected['result']['usage'].split()) <= set(doc['result']['usage'].split())
        else:
            assert expected['result'].items() <= doc['result'].items()
    calls += 1
    return doc.get('result')


def seal(data):
    checksum = 14695981039346656037
    for byte in data[:-8]:
        checksum = ((checksum ^ byte) * 1099511628211) % (1 << 64)
    struct.pack_into('<Q', data, -8, checksum)


check_fixture()
with tempfile.TemporaryDirectory() as directory:
    subprocess.run([*launcher, sandbox], cwd=directory, check=True, timeout=45)
    assert Path(directory, 'initial.bin').read_bytes() == Path(directory, 'reset.bin').read_bytes()
    assert run('version')['version'] == version
    caps = run('capabilities')
    assert caps['persistent'] is True
    Path(directory, 'two words.bin').write_bytes(b'\x11\x11')
    for alias, canonical in [('4bytes', 'i32'), ('float', 'f32'), ('double', 'f64')]:
        query = '--input initial.bin --value 100 --type '
        assert run('first-scan ' + query + alias) == run('scan ' + query + canonical)
    run('first-scan --input initial.bin --value 100 --type 4bytes --session ui')
    assert run('next-scan --input damaged.bin --session ui --decreased')['total_matches'] == 1
    run('session delete --session ui')
    for option in ([], ['--quiet']):
        result = subprocess.run([*launcher, exe, 'scan', '--input', 'initial.bin', '--type',
                                 '4bytes', '--value', '100', *option], cwd=directory,
                                capture_output=True, check=True, timeout=45)
        if option:
            assert not result.stdout
        else:
            assert b'2 matches (i32)' in result.stdout and b'0x104' in result.stdout
    script = b'\n'.join([
        b'first-scan --input initial.bin --type 4bytes --value 100 --session ui --limit 0',
        b'next-scan --input damaged.bin --decreased --limit 0', b'matches',
        b'next-scan --input missing.bin --decreased', b'undo', b'undo',
        b'first-scan --input "two words.bin" --type u8 --value 17 --session second',
        b'use ui', b'matches', b'write --input initial.bin --type i32 --offset 256 '
        b'--expect 100 --value 25 --output denied.bin', b'session delete --session ui',
        b'next-scan --input "damaged.bin', b'matches\x00', b'x' * 16385,
        b'next-scan --input damaged.bin --value 0', b'undo', b'exit', b''])
    result = subprocess.run([*launcher, exe, '--interactive'], cwd=directory, input=script,
                            capture_output=True, check=True, timeout=45)
    assert b'yen[]> 2 matches (i32), showing 0' in result.stdout
    assert b'yen[ui | 2 candidates]> 1 match' in result.stdout
    assert b'yen[ui | 1 candidate | 0x100 = 75]> 1 match' in result.stdout
    assert b'yen[second | 2 candidates]>' in result.stdout
    assert b'yen[ui | 2 candidates]> 2 matches' in result.stdout
    assert b'yen[ui | 0 candidates]> Restored' in result.stdout
    assert result.stdout.endswith(b'yen[ui | 2 candidates]> ')
    assert b'1 match (i32)' in result.stdout and b'0 matches' in result.stdout
    assert result.stdout.count(b'Restored the previous search') == 2
    assert b'Cannot undo' in result.stderr and result.stderr.count(b'oversized') == 2
    assert not Path(directory, 'denied.bin').exists()
    assert run('matches --session ui')['total_matches'] == 2
    run('session delete --session ui')
    run('session delete --session second')
    script = ('scan --input initial.bin --type i32 --value 100 --session original\n'
              'decreased --input damaged.bin\nstatus\nrestart original 100 --input initial.bin\n'
              'restart other 100 --input initial.bin\nsessions\nclear\n'
              '75 --input damaged.bin\nchanged --input damaged.bin\nundo\n'
              'unchanged --input damaged.bin\nincreased --input initial.bin\nexit\n')
    result = subprocess.run([*launcher, exe, '--interactive'], cwd=directory, input=script,
                            text=True, capture_output=True, check=True, timeout=45)
    assert '1 filtered out, 0 invalidated, 1 remaining' in result.stdout
    assert 'Previous: 100 | Current: 75' in result.stdout and 'Previous: 75 | Current: 100' in result.stdout
    assert 'One candidate.' in result.stdout and 'No matches. Try undo' in result.stdout
    assert 'Session: original | Type: i32' in result.stdout and 'Undo: available' in result.stdout
    assert '* other' in result.stdout and '  original' in result.stdout
    assert 'restart NEW_NAME' in result.stderr and '\033' not in result.stdout + result.stderr
    assert run('matches --session original')['matches'][0]['value'] == '75'
    assert run('matches --session other')['matches'][0]['value'] == '100'
    run('session delete --session other')
    run('session delete --session original')
    if os.name == 'posix' and not launcher:
        import pty
        import select
        import termios
        import time

        def terminal(options, keys):
            master, slave = pty.openpty()
            previous = termios.tcgetattr(slave)
            env = dict(os.environ, TERM='xterm')
            env.pop('NO_COLOR', None)
            try:
                with subprocess.Popen([exe, '--interactive', *options], cwd=directory,
                                      stdin=slave, stdout=slave, stderr=slave, env=env) as child:
                    output = bytearray()
                    deadline = time.monotonic() + 10
                    sent = False
                    try:
                        while time.monotonic() < deadline:
                            if select.select([master], [], [], 0.1)[0]:
                                output.extend(os.read(master, 8192))
                                if not sent and b'yen[]> ' in output:
                                    os.write(master, keys + b'exit\r')
                                    sent = True
                            elif child.poll() is not None:
                                break
                        assert child.poll() == 0 and sent, output
                    finally:
                        if child.poll() is None:
                            child.kill()
                restored = termios.tcgetattr(slave)
                # macOS sets PENDIN when canonical input resumes.
                for attrs in (previous, restored):
                    attrs[3] &= ~getattr(termios, 'PENDIN', 0)
                assert previous == restored
                return output
            finally:
                os.close(slave)
                os.close(master)

        output = terminal([], b'first-s\t--inp\tinitial.bin --ty\t4b\t--value 100 --session keys\r'
                              b'statu\t\r\033[A\rsessions\033[A\033[B\ruse ke\t\r'
                              b'clear\rdecreased --input damaged.bin\rbad\r')
        assert output.count(b'Session: keys | Type: i32') == 2 and b'* keys' in output, output
        assert b'use keys ' in output and b'\033[2J\033[H' in output and b'\033[31m' in output, output
        assert b'\033[36m' in output and b'\033[32m75' in output, output
        plain = terminal(['--no-color'], b'use keys\rbad\r')
        assert b'0x100 = 75' in plain and b'\033[' not in plain, plain
        run('session delete --session keys')
    requests = [
        b'scan\t--input\ttwo words.bin\t--type\tu8\t--value\t17\t--session\tpipe\r',
        b'version\x00', b'', b'version\t', b'version\t--quiet',
        b'75', b'decreased', b'clear', b'sessions', b'status', b'restart\tnew\t100',
        b'version\t' + b'--json\t' * 96 + b'--json',
        b'x' * 16385 + b'version', b'--persistent', b'version\x1a',
        b'refine\t--input\ttwo words.bin\t--session\tpipe\t--unchanged',
        b'version',
    ]
    proc = subprocess.run([*launcher, exe, '--persistent'], cwd=directory, capture_output=True,
                          input=b'\n'.join(requests) + b'\nsession\tdelete\t--session\tpipe', timeout=45)
    assert proc.returncode == 14 and Path(directory, 'yen-pipe.yen').exists(), proc.stderr
    replies = [json.loads(line) for line in proc.stdout.splitlines()]
    assert len(replies) == len(requests), replies
    for reply in replies:
        if validator:
            validator.validate(reply)
    assert all(r['result']['total_matches'] == 2 for r in (replies[0], replies[-2]))
    assert all(not r['ok'] and r['error']['code'] == 'INVALID_ARGUMENT' for r in replies[1:-2])
    assert replies[-1]['result']['version'] == version
    run('session delete --session pipe')
    assert set(range(1, 5)) <= set(caps['session_versions'])
    assert {'scan', 'context', 'session history', 'restore'} <= set(caps['commands'])
    contract = json.loads((root/'tests/contract-0.3.1.json').read_text())
    Path(directory, 'max1').write_bytes(b'\xff' * 8)
    for example in contract['examples']:
        run(example['args'], example['status'], example['response'])
    legacy = Path(directory, 'yen-compat1.yen')
    data = bytearray.fromhex(contract['session'])
    legacy.write_bytes(data)
    assert run('matches --session compat1')['matches'][0]['value'] == str(2**64-1)
    assert legacy.read_bytes() == data
    data[0] = 255
    seal(data)
    legacy.write_bytes(data)
    run('refine --input max1 --session compat1 --unchanged', 11)
    assert legacy.read_bytes() == data
    legacy.unlink()
    doctor = run('doctor')
    assert doctor['cwd']
    private = run('doctor --no-path')
    assert private == dict(doctor, cwd=None)
    assert all(private[k] == v for k, v in caps.items())
    assert private['version'] == version and private['platform'] and private['arch']
    runtime = next(s for s in private['sources'] if s['kind'] == 'runtime')
    for field in ('available', 'game_scan', 'conditional_game_edit'):
        assert runtime[field] is (private['platform'] == 'windows')
    assert not run('doctor --no-path --dir nonexistent')['session_access']
    run('doctor --no-path --no-path', 2)
    run('capabilities --no-path', 2)
    for command in caps['commands']:
        assert run(command+' --help')['usage']
    injection = '$(touch injected)'
    disguised = Path(directory, f'yen-{injection}.yen')
    disguised.write_bytes(b'write --value 42')
    assert run('session list')['sessions'] == []
    run(f'session show --session "{injection}"', 2)
    run(f'scan --input initial.bin --session "{injection}" --type i32 --value 100', 2)
    assert disguised.read_bytes() == b'write --value 42'
    assert not Path(directory, 'injected').exists()
    disguised.unlink()
    for flags in ('--peers pair', '--peer-slot 1', '--authorize-propagation',
                  '--peers pair --peer-slot 1 --authorize-propagation --verify-for 100'):
        run('write --input initial.bin --output unintended.bin --type i32 --offset 256 '
            '--expect 100 --value 101 ' + flags, 2)
    assert not Path(directory, 'unintended.bin').exists()
    run('bad', 2)
    run('read --bad', 2)
    run('read --input missing', 3)
    run('inspect --input .', 1)
    run('read --input initial.bin --type typo --offset 0', 2)
    run('read --input initial.bin --type i64 --offset 510', 5)
    run('scan --input initial.bin --type u8 --unknown --value 0', 2)
    run('scan --input initial.bin --type u8 --unknown --session ../bad', 2)
    run('scan --input initial.bin --type u8 --unknown --limit 1001', 2)
    run('scan --input initial.bin --type u8 --unknown --skip 1073741825', 2)
    assert not run('scan --input initial.bin --type u8 --unknown --skip 1073741824')['matches']
    for name in ('数値 🐈.bin', 'e\u0301.bin'):
        Path(directory, name).write_bytes(b'abc')
        assert run(f'inspect --input "{name}"')['size'] == 3
    if caps['platform'] != 'windows':
        run('scan --game yen-sandbox.exe --session test --type i32 --value 100', 9)
        run('inspect --source runtime --pid 1 --base 0 --length 8', 9)
    original = Path(directory, 'initial.bin').read_bytes()
    Path(directory, 'á b.bin').write_bytes(original)
    assert run('inspect --input "á b.bin"')['size'] == 512
    run('snapshot --input initial.bin --output clone.bin')
    assert Path(directory, 'clone.bin').read_bytes() == original
    run('snapshot --input initial.bin --output initial.bin', 1)
    for typ, value in zip(caps['types'], ['-128','255','-32768','65535','-2147483648',
                          '4294967295','-9223372036854775808','18446744073709551615',
                          '1.25','-2.5','1','FE AB'], strict=True):
        params = '--type '+typ+' --offset 0'
        if typ == 'bytes':
            params += ' --width 2'
            expect = '00 00'
        else:
            params += ' --endian big'
            expect = '0'
        run(f'write --input initial.bin --output {typ}.bin {params} --expect "{expect}" --value "{value}"')
        assert run(f'read --input {typ}.bin {params}')['value'] == value
    assert Path(directory, 'u32.bin').read_bytes()[:4] == b'\xff'*4
    assert Path(directory, 'i16.bin').read_bytes()[:2] == b'\x80\0'
    for typ, bad in [('u8','-1'),('i8','128'),('bool','2'),('i64','-9223372036854775809'),
                     ('u64','18446744073709551616'),('u32','4z'),('f32','nan'),('f64','inf')]:
        run(f'scan --input initial.bin --type {typ} --value {bad}', 2)
    assert run('scan --input initial.bin --type f32 --value 1.26e0 --tolerance 0.02 --align 4')['total_matches'] == 1
    Path(directory, 'floats').write_bytes(struct.pack('<ff', 100, 1))
    between = 'scan --input floats --type f32 --align 4 --op between --tolerance 2'
    run(between+' --value 100.5 --high 99.5', 2)
    assert run(between+' --value 100.5 --high 101')['total_matches'] == 1
    run('scan --input floats --type f32 --align 4 --unknown --session floats')
    saved = Path(directory, 'yen-floats.yen')
    data = bytearray(saved.read_bytes())
    # Keep the v1 checksum valid so matches reaches the invalid candidate.
    struct.pack_into('<f', data, -16, float('nan'))
    seal(data)
    saved.write_bytes(data)
    assert run('session show --session floats')['total_matches'] == 2
    run('matches --session floats', 11)
    run('session delete --session floats')
    Path(directory, 'small').write_bytes(bytes([1,2,3]))
    for op, count in zip('eq ne gt ge lt le between'.split(), [1,2,1,2,1,2,2], strict=True):
        cmd = 'scan --input small --type u8 --value 2 --op '+op
        assert run(cmd+(' --high 3' if op=='between' else ''))['total_matches'] == count
    assert run('scan --input small --type u8 --value 255')['total_matches'] == 0
    assert run('scan --input small --type u8 --unknown --skip 1 --limit 1')['matches'][0]['value'] == '2'
    Path(directory, 'new').write_bytes(bytes([2,2,2]))
    for op,count in zip(caps['operators'][8:],[2,1,1,1,1,1], strict=True):
        cmd = 'compare --input new --previous small --type u8 --op '+op
        assert run(cmd+(' --value 1' if op.endswith('-by') else ''))['total_matches']==count
    assert run('aob --input initial.bin --pattern "D? ad ?? ?f"')['matches'][0]['offset']=='0x130'
    assert run('aob --input new --pattern "02 02"')['total_matches']==2
    assert run('aob --input new --pattern "02 02 02 02"')['total_matches']==0
    run('aob --input new --pattern "?? ??"',2)
    run('aob --input new --pattern "A"',2)
    run('aob --input new --pattern "01 02" --max-pattern 1',2)
    scan='scan --input initial.bin --session health --type i32 --value 100'
    assert run(scan)['total_matches']==2
    run(scan,7)
    assert run('session list')['sessions']==['health']
    assert run('session show --session health')['total_matches']==2
    parent = Path(directory, 'yen-health.yen')
    saved = parent.read_bytes()
    checkpoint = 'session checkpoint --session health --slot '
    run(checkpoint+'0', 2)
    run(checkpoint+'9', 2)
    run(checkpoint+'1 --event ../outside', 2)
    first = Path(directory, 'yen-health.1.yen')
    pending = Path(str(first)+'.tmp')
    pending.write_bytes(b'interrupted')
    run(checkpoint+'1', 1)
    assert not first.exists() and pending.read_bytes() == b'interrupted'
    pending.unlink()
    assert run(checkpoint+'1 --event start')['total_matches'] == 2
    original_checkpoint = first.read_bytes()
    run(checkpoint+'1', 7)
    assert first.read_bytes() == original_checkpoint
    run('session delete --session health', 7)
    assert run('session list')['sessions'] == ['health']
    impostor = Path(directory, 'yen-impostor.yen')
    impostor.write_bytes(original_checkpoint)
    run('session show --session impostor', 11)
    impostor.unlink()
    for slot in range(2, 9):
        run(checkpoint+str(slot))
    for slot in range(2, 9):
        run('session delete --session health --slot '+str(slot))
    for broken in (original_checkpoint[:-1], original_checkpoint + b'x',
                   original_checkpoint[:216] + b'\xff'*8 + original_checkpoint[224:]):
        first.write_bytes(broken)
        run('session delete --session health --slot 1', 11)
        assert first.exists()
    first.write_bytes(original_checkpoint)
    assert parent.read_bytes() == saved
    run('refine --input small --session health --changed',13)
    Path(directory, 'yen-health.yen.tmp').touch()
    run('refine --input damaged.bin --session health --decreased',1)
    Path(directory, 'yen-health.yen.tmp').unlink()
    assert run('refine --input damaged.bin --session health --decreased')['total_matches']==1
    assert run('matches --session health')['matches']==[{'offset':'0x100','value':'75'}]
    for command in ('watch', 'wait'):
        run(command+' --session health', 2)
        run(command+' --session health --game Game.exe', 7)
        run(command+' --session health --game Game.exe --offset 256', 2)
    run('session fork --session health --slot 1 --candidate 1 --as denied --input damaged.bin --unchanged', 2)
    assert not Path(directory, 'yen-denied.yen').exists()
    run(checkpoint+'2 --event spend')
    history = 'session history --session health'
    h = run(history+' --skip 1 --limit 1')
    assert h['total_checkpoints']==2 and h['returned_checkpoints']==1
    assert h['history'][0]['reported_event']=='spend' and h['saved_value']=='75'
    assert run(history+' --skip 8')['history']==[]
    assert run('matches --session health --slot 1')['total_matches']==2
    delta = 'session diff --session health --slot 1'
    d = run(delta)
    assert d['changed']==1 and d['filtered']==1 and d['expired']==d['unchanged']==0
    assert d['matches']==[{'offset':'0x100','value':'75'}]
    assert run(delta+' --to 2 --limit 0')['truncated']
    assert run(delta+' --skip 1')['matches']==[]
    run(delta+' --to 1',2)
    run('session diff --session health --slot 2 --to 1',13)
    health = 'session health --session health'
    assert run(health)['eligible_candidates'] is None
    result = run(health+' --input initial.bin')
    assert result['current_value']=='100' and result['saved_value']=='75'
    run(health+' --input small',13)
    run('session delete --session health --slot 2')
    branch = 'session fork --session health --slot 1 --as bank'
    run(branch, 2)
    run(branch+' --input small', 13)
    run(branch.replace('bank','health')+' --input damaged.bin', 2)
    run(branch.replace('bank','../bad')+' --input damaged.bin', 2)
    branch += ' --input damaged.bin --unchanged'
    bank = run(branch)
    assert bank['session'] == 'bank' and bank['matches'] == [{'offset':'0x104','value':'100'}]
    run(branch, 7)
    assert run('refine --session bank --input healed.bin --changed')['total_matches'] == 0
    assert run('matches --session health')['matches'] == [{'offset':'0x100','value':'75'}]
    assert first.read_bytes() == original_checkpoint
    run('session delete --session bank')
    run('session delete --session health --slot 1')
    assert not first.exists()
    run('session delete --session health')
    run('matches --session health',7)
    run(scan)
    session=Path(directory, 'yen-health.yen')
    session.write_bytes(session.read_bytes()[:-1])
    run('matches --session health',11)
    edit='write --input damaged.bin --output edited.bin --offset 0x100 --type i32 --value 100'
    run(edit+' --expect 76',6)
    assert not run(edit+' --expect 75 --dry-run')['verified']
    assert not Path(directory, 'edited.bin').exists()
    for extra in ('--verify-for 500', '--interval 50', '--source runtime', '--source typo', '--source dump --pid 1',
                  '--source dump --base 0', '--source dump --length 4'):
        run(edit+' --expect 75 '+extra, 2)
    assert run(edit+' --expect 75 --source dump')['verified']
    assert Path(directory, 'edited.bin').read_bytes()==original
    restore='restore --input edited.bin --output restored.bin --offset 256 --type i32 --expect 100 --original '
    run(restore+'inventory-changed.bin',13)
    run(restore+'damaged.bin --source dump')
    assert Path(directory, 'restored.bin').read_bytes()==Path(directory, 'damaged.bin').read_bytes()
    assert Path(directory, 'initial.bin').read_bytes()==original
    with open(Path(directory, 'large'),'wb') as f:
        f.truncate(16<<20)
    run('scan --input large --type u8 --unknown --timeout 1',8)
    assert run('scan --input large --type u8 --unknown --limit 0')['total_matches']==16<<20
    run('scan --input large --type u8 --unknown --end 65537 --session dense --limit 0')
    run('session checkpoint --session dense --slot 1', 12)
    assert not Path(directory, 'yen-dense.1.yen').exists()
    print(calls,'CLI checks passed, schema validation:', bool(validator))

def seal(data):
    checksum = 14695981039346656037
    for byte in data[:-8]:
        checksum = ((checksum ^ byte) * 1099511628211) % (1 << 64)
    struct.pack_into('<Q', data, -8, checksum)


check_fixture()
with tempfile.TemporaryDirectory() as directory:
    subprocess.run([*launcher, sandbox], cwd=directory, check=True, timeout=45)
    skill = Path(os.getenv('YEN_TEST_SKILL', root/'skills/yen'))
    workflow = (skill/'references/workflows.md').read_text()
    assert f'target {version} and schema 1' in (skill/'SKILL.md').read_text()
    for line in workflow.splitlines():
        if line.startswith('yen '):
            assert line.endswith(' --json')
            run(line[4:-7])
    assert Path(directory, 'restored.bin').read_bytes() == Path(directory, 'damaged.bin').read_bytes()
    assert run('scan --input initial.bin --type u8 --value 255 --end 16')['total_matches']==0


with tempfile.TemporaryDirectory() as directory:
    reports = list(replay(directory))
    baseline = 'baseline --session points'
    assert run(baseline) == dict(coverage='missing', retained=0, excluded=None)
    run(baseline+' --input turn0.bin --candidates 65537', 2)
    run(baseline+' --input turn0.bin --timeout 0', 2)
    run(baseline+' --input turn0.bin --candidates 0', 2)
    result = run(baseline+' --input turn0.bin')
    assert result == dict(coverage='complete', retained=128, excluded=0)
    assert run(baseline) == result
    run(baseline+' --input turn1.bin', 7)
    run('matches --session points', 7)
    assert run('session list')['sessions'] == []
    display = run('scan --session points --input turn0.bin --type i32 --align 4 --value 33 --limit 0')
    assert display['total_matches'] == 5
    evidence = Path(directory, 'yen-points.b1.yen').read_bytes()
    assert struct.unpack('<128i', evidence[-520:-8]) == struct.unpack(
        '<128i', Path(directory, 'turn0.bin').read_bytes())
    assert run('forget --session points')['removed'] == 1
    assert run('matches --session points --limit 0')['total_matches'] == 5
    assert run(baseline+' --input turn0.bin --candidates 7') == dict(
        coverage='partial', retained=7, excluded=121)
    assert run('forget --session points')['removed'] == 1
    with Path(directory, 'oversized').open('xb') as f:
        f.truncate((16 << 20)+1)
    run(baseline+' --input oversized', 12)
    suggest = 'suggest --session points'
    assert run(suggest)['reason'] == 'missing_baseline'
    groups = 'groups --session points'
    record = 'record --session points --event '
    assert run(groups)['coverage'] == 'missing'
    run(record+'idle --input turn1.bin', 7)
    run(baseline+' --input turn0.bin')
    assert not run(groups)['events']
    assert run(suggest)['reason'] == 'no_actionable_tie'
    for label in ('gain', 'idle --amount 5', 'earn --amount 0', 'spend --amount 4294967296'):
        run(record+label+' --input turn1.bin', 2)
    run(record+'spend --input missing', 3)
    run(record+'spend --input oversized', 12)
    assert not run(groups)['events']
    for i, (event, amount, _) in enumerate(reports[1:], 1):
        flags = f' --amount {amount}' if amount else ''
        assert run(record+event+flags+f' --input turn{i}.bin')['frame'] == i+1
        summary = run(groups)
        assert 'matches' not in summary and sum(summary['groups'].values()) == 128
        assert summary['events'][-1]['reported'] == event
        if i == 2:
            assert run(suggest) == dict(coverage='complete', retained=128, excluded=0,
                                        next='earn', reason='independent_change')
            assert summary['groups']['synchronized'] == 4
            assert summary['groups']['inverse'] == 1
        if i == 3:
            assert summary['events'][-1]['contradictions'] == 1
    assert summary['groups'] == dict(stable=122, increasing=2, decreasing=1,
                                     inverse=0, synchronized=2, mixed=1), summary
    assert run(suggest)['reason'] == 'indistinguishable'
    run(record+'unknown --input turn4.bin')
    run(record+'earn --input turn4.bin')
    run(record+'idle --input turn4.bin')
    run(record+'idle --input turn4.bin', 12)
    assert run(suggest)['reason'] == 'retention_limit'
    lost = Path(directory, 'yen-points.b3.yen')
    lost.unlink()
    run(groups, 14)
    assert run('forget --session points')['removed'] == 7

for unavailable in (False, True):
    with tempfile.TemporaryDirectory() as directory:
        trace = replay(directory, unavailable=unavailable, collection=not unavailable, validate=True)
        for i, (event, amount, _) in enumerate(trace):
            if i == 0:
                run(baseline+' --input turn0.bin')
                continue
            args = f' --amount {amount}' if amount else ''
            run(record+event+args+f' --input turn{i}.bin')
            if i in (4, 5):
                assert run(suggest)['next'] == 'evidence_gap'
                assert run(groups)['groups']['synchronized'] == 2

with tempfile.TemporaryDirectory() as directory:
    for i, value in enumerate((0, 5, 3, 3)):
        Path(directory, f'turn{i}.bin').write_bytes(struct.pack('<ii', value, value))
    run(baseline+' --input turn0.bin')
    for i, (event, expected) in enumerate(zip(('earn','spend','idle'),
                                               ('spend','idle','evidence_gap')), 1):
        run(record+event+f' --input turn{i}.bin')
        assert run(suggest)['next'] == expected
    run('write --session points --game Game.exe --expect 3 --value 5 --dry-run', 7)


def capture_trace(rows, events, baseline_flags=""):
    for i, (values, label) in enumerate(zip(rows, events, strict=True)):
        Path(directory, f'frame{i}').write_bytes(struct.pack(f'<{len(values)}i', *values))
        command = 'baseline'+baseline_flags if not i else 'record --event '+label
        run(command+f' --session proof --input frame{i}')


rows = [(33, 0), (33, 10), (33, 25), (33, 25), (67, 25), (67, 30)]
events = ['', 'spend --amount 10', 'spend --amount 15', 'idle', 'earn --amount 34', 'spend --amount 5']
proof = 'relate --session proof --earned 1 --spent 2 --balance '
balances = '33,23,8,8,42,37'
with tempfile.TemporaryDirectory() as directory:
    capture_trace(rows, events)
    assert run(proof+balances) == dict(verdict='consistent', fit_frames=5, holdout=6,
                                       uniqueness='untested')
    assert run(proof+balances.replace('23','22'))['first_issue'] == 2
    failed = run(proof+balances.replace('37','36'))
    assert failed['verdict']=='contradicted' and failed['first_issue']==6
    for invalid in ('33,23,8,8,42', '33,23,,8,42,37', '33.0,23,8,8,42,37',
                    '0x21,23,8,8,42,37', '2147483648,23,8,8,42,37'):
        run(proof+invalid, 2)
    run(proof.replace('spent 2','spent 1')+balances, 2)
    run(proof.replace('spent 2','spent 3')+balances, 13)
    Path(directory, 'yen-proof.b2.yen').unlink()
    run(proof+balances, 14)

with tempfile.TemporaryDirectory() as directory:
    capture_trace(rows[:-1], events[:-1])
    assert run(proof+'33,23,8,8,42')['verdict']=='inconclusive'

with tempfile.TemporaryDirectory() as directory:
    capture_trace([(2147483647,-1)] + rows[1:], events)
    assert run(proof+balances)['verdict']=='overflow'


one = 'relate --session proof --balance '+balances
with tempfile.TemporaryDirectory() as directory:
    # Two copies, a constant, a spend-only decoy and a copy wrong only on validation.
    capture_trace([(e,s,s,0,e-s,s if i<5 else 25) for i,(e,s) in enumerate(rows)], events)
    found = run(one+' --earned 1')
    assert found['computed'] == [0,10,25,25,25,30]
    assert found['observed_ids'] == [2,3] and found['uniqueness']=='tied'
    assert found['holdout_rejections']==1
    other = run(one+' --spent 2')
    assert other['computed'] == [33,33,33,33,67,67]
    assert other['observed_ids'] == [1] and other['uniqueness']=='within_capture'
    limited = run(one+' --earned 1 --candidates 2')
    assert limited['truncated'] and limited['verdict']=='inconclusive'
    run(one+' --earned 1 --candidates 0', 2)
    run(one+' --earned 0', 2)
    run(one, 2)
    assert run(one+' --earned 4')['verdict']=='contradicted'

with tempfile.TemporaryDirectory() as directory:
    capture_trace([(e,2147483647) for e,_ in rows], events)
    result = run(one+' --earned 1')
    assert result['verdict']=='inconclusive' and result['observed_ids']==[]
    assert result['computed'][-1]==30
    assert run(one+' --spent 2')['verdict']=='overflow'


discover = 'discover --session proof --balance '+balances
with tempfile.TemporaryDirectory() as directory:
    assert run(discover)['stop']=='missing_baseline'
    capture_trace([(e,s,e,s+100,e+100,s if i<5 else 25) for i,(e,s) in enumerate(rows)],events)
    result = run(discover)
    assert result['survivors']==3 and result['uniqueness']=='tied'
    assert result['holdout_rejections']==2 and result['persistence']=='unknown'
    assert result['pairs_checked']==9
    assert run(discover+' --pairs 1')['stop']=='pair_limit'
    partial = run(discover+' --candidates 2')
    assert partial['stop']=='candidate_limit' and partial['verdict']=='inconclusive'
    for flags in ('--pairs 0','--pairs 65537','--candidates 0','--timeout 0','--earned 1'):
        run(discover+' '+flags,2)
    assert run(discover.replace('42,37','42,36'))['survivors']==0
    run('matches --session proof',7)
    run('write --session proof --game Game.exe --expect 75 --value 90 --dry-run',7)

with tempfile.TemporaryDirectory() as directory:
    capture_trace(rows[:-1]+[(72,25)], events[:-1]+['earn --amount 5'])
    pair, = run(discover.replace('42,37','42,47'))['explanations']
    assert (pair['validation_frame'],pair['earned'],pair['spent'],pair['validation_balance'])==(6,72,25,47)

for options in (dict(initial_spent=0), {}, dict(collection=True), dict(unavailable=True),
                dict(mirror=True), dict(decoy=True), dict(unavailable=True, cache=True)):
    with tempfile.TemporaryDirectory() as directory:
        for i,(event,amount,visible) in enumerate(replay(directory,validate=True,**options)):
            command='record --event '+event if i else 'baseline'
            if amount:
                command+=f' --amount {amount}'
            run(command+f' --session proof --input turn{i}.bin')
            if i==4:
                assert run(discover.rsplit(',',1)[0])['stop']=='need_events'
        result=run(discover)
        assert result['persistence']=='unknown'
        if options.get('collection') or options==dict(unavailable=True):
            assert result['verdict']=='inconclusive' and not result['explanations']
            continue
        assert result['survivors']==(2 if options.get('mirror') else 1)
        assert result['holdout_rejections']==int(options.get('decoy',False))
        offset=options.get('initial_spent',7)+(100 if options.get('cache') else 0)
        assert (67+offset,30+offset,37) in {
            (e['earned'],e['spent'],e['validation_balance']) for e in result['explanations']}
        for e in result['explanations']:
            assert e['validation_frame']==6
            assert e['earned']-e['spent']==e['validation_balance']==37
            ids=f" --earned {e['earned_id']} --spent {e['spent_id']}"
            assert run(one+ids)['verdict']=='consistent'

with tempfile.TemporaryDirectory() as directory:
    capture_trace([(e,)*300+(s,)*300 for e,s in rows], events)
    result = run(discover)
    assert result['pairs_checked']==result['survivors']==4096
    assert result['stop']=='pair_limit' and result['verdict']=='inconclusive'
    assert len(result['explanations'])==8 and result['truncated']
    result = run(discover+' --pairs 65536')
    assert result['survivors']==65536 and len(result['explanations'])==8

with tempfile.TemporaryDirectory() as directory:
    capture_trace([(e, s, 0) for e, s in rows], events, ' --candidates 2')
    result = run(discover)
    assert result['coverage']=='partial' and result['survivors']==1
    assert result['verdict']=='inconclusive' and result['uniqueness']=='unknown'
    if validator:
        for invalid in (dict(result, verdict='consistent'), dict(result, persistence='known')):
            assert not validator.is_valid(dict(schema_version=1, command='discover',
                                               ok=True, result=invalid))

with tempfile.TemporaryDirectory() as directory:
    # Exercise the guarded reader without attaching to a live process.
    path = Path(directory, 'yen-guarded.yen')
    header = [4, 1, 1, 0, 1, 5, 4, 0, 1, 4, 0, 1, 1, 1, 2, 0, 3]
    data = bytearray(struct.pack('<17QiIQQIQ', *header, 8, 29, 4096, 4096, 123, 0))
    seal(data)
    path.write_bytes(data)
    assert run('session show --session guarded')['guarded']
    assert run('matches --session guarded')['matches'][0]['value']=='123'
    for offset, fmt, value in [(40,'Q',8), (48,'Q',8), (72,'Q',1), (96,'Q',2),
                               (136,'i',0), (136,'i',2), (136,'i',-4), (136,'i',68),
                               (144,'Q',2**64-8)]:
        broken = data.copy()
        struct.pack_into('<'+fmt, broken, offset, value)
        seal(broken)
        path.write_bytes(broken)
        run('session show --session guarded',11)
    for broken in (data[:-1],data+b'x',data[:140]+bytes(4)+data[144:]):
        path.write_bytes(broken)
        run('matches --session guarded',11)
    run('context --session guarded --as new --relative 8 --value 29',2)

print(calls, 'checks including guarded session examples passed')
