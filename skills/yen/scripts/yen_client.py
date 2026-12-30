"""Sequential Wine scan client. Use a trusted launcher and a private directory."""
import asyncio
import json
from contextlib import asynccontextmanager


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


def frame(args):
    if not 1 <= len(args) <= 96 or any(
            not arg or any(ord(c) < 32 for c in arg) for arg in args):
        raise ValueError("Invalid request arguments")
    line = '\t'.join(args).encode('utf-8')
    if len(line) > 16384:
        raise ValueError("Request too long")
    return line + b'\n'


@asynccontextmanager
async def workflow(argv, directory, version, *, persistent=True, timeout=60):
    """Check the runtime once and yield a sequential observation function."""
    pipe = asyncio.subprocess.PIPE
    process = None
    ready = False
    if persistent:
        process = await asyncio.create_subprocess_exec(
            *argv, '--persistent', cwd=directory, stdin=pipe, stdout=pipe, limit=2**20)

    async def exchange(args):
        line = frame(args)
        status = 0
        if process:
            process.stdin.write(line)
            await process.stdin.drain()
            response = await process.stdout.readline()
            if not response.endswith(b'\n'):
                raise RuntimeError('Incomplete response')
        else:
            child = await asyncio.create_subprocess_exec(
                *argv, *args, '--json', cwd=directory, stdin=asyncio.subprocess.DEVNULL, stdout=pipe)
            try:
                response, _ = await child.communicate()
            finally:
                if child.returncode is None:
                    child.kill()
                    await child.wait()
            status = child.returncode
        doc = json.loads(response.decode('utf-8'))
        if (not isinstance(doc, dict) or doc.get('command') != args[0]
                or doc.get('schema_version') != 1):
            raise RuntimeError('Invalid response envelope')
        if doc.get('ok') is not True:
            if doc.get('error', {}).get('code') == 'STALE_SOURCE':
                raise RuntimeError('STALE_SOURCE')
            raise RuntimeError('Command failed')
        if (status or not isinstance(doc.get('result'), dict)
                or doc['result'].get('mutation') == 'uncertain'):
            raise RuntimeError('Rejected response')
        return doc

    async def request(*args):
        nonlocal ready
        if (not ready or not args or args[0] not in ('scan', 'refine', 'matches')
                or args[0] not in doctor['result']['commands']):
            raise RuntimeError('Expected one observation at a time')
        ready = False
        doc = await asyncio.wait_for(exchange(args), timeout)
        result = doc['result']
        if '--pid' in args and str(result.get('pid')) != args[args.index('--pid') + 1]:
            raise RuntimeError('Unexpected target')
        count = result.get('total_matches')
        if result.get('complete') is not True or type(count) is not int or count < 0:
            raise RuntimeError('Incomplete observation')
        ready = True
        return doc

    try:
        doctor = await asyncio.wait_for(exchange(('doctor', '--no-path')), timeout)
        if not compatible(doctor, version, live=True) or (
                persistent and doctor['result'].get('persistent') is not True):
            raise RuntimeError('Incompatible Wine runtime')
        ready = True
        yield request
    finally:
        ready = False
        if process:
            process.stdin.close()
            try:
                status = await asyncio.wait_for(process.wait(), timeout)
            except asyncio.TimeoutError:
                process.kill()
                await process.wait()
                raise
            if status:
                raise RuntimeError('Persistent process failed')
