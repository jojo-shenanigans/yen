"""Native Unix CLI timings including file read and process startup."""
import json
import os
import resource
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

exe = Path(sys.argv[1]).resolve()
reps = 3
with tempfile.TemporaryDirectory() as tmp:
    os.chdir(tmp)
    print('| MiB | operation | median ms | min–max ms | MiB/s |')
    print('|---:|---|---:|---:|---:|')
    def measure(label, args, size=0):
        times = []
        for trial in range(reps):
            t = time.perf_counter()
            output = subprocess.check_output([exe, *(str(trial) if x=="TRIAL" else x for x in args)])
            times.append((time.perf_counter() - t) * 1000)
            if output:
                assert json.loads(output)['ok']
        m = statistics.median(times)
        print(f'| {size} | {label} | {m:.2f} | {min(times):.2f}–{max(times):.2f} | {size*1000/m:.1f} |', flush=True)

    measure('startup', ['version','--quiet'])
    for size in (1,16,64,256,1024):
        with open('zero','wb') as f:
            f.truncate(size<<20)
        scan = 'scan --input zero --type u32 --align 4 --value 1'.split()
        measure('scan',scan+['--json'],size)
        measure('AoB',['aob','--input','zero','--pattern','DE AD ?? EF','--json'],size)
        for path in Path(".").glob("yen-*.yen"): path.unlink()
        measure("persist",scan+["--json","--session","TRIAL"],size)
        measure('refine','refine --input zero --session 0 --changed --json'.split(),size)
    with open('zero','wb') as f: f.truncate(1048576)
    for mode in ('--quiet','--json'):
        measure(mode,['scan','--input','zero','--type','u8','--unknown','--end','1000','--limit','1000',mode],1)
    print('\nPeak child RSS (platform units):',resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
