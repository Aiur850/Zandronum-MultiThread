"""Interleaved private-server A/B stress runs using a play profile's exact WAD order.
Requires Windows and matching client/server protocol binaries. Uses copied INIs;
never edits mods. The benchmark hook activates every living monster with a SeeState.
Logs and results remain under build/. Force-closing owned children means these are
benchmark console logs, not finalized play-profile sessions.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import time

p=argparse.ArgumentParser(description=__doc__)
for name in ('baseline','candidate','ini','capture','wads-dir'):
    p.add_argument('--'+name,type=Path,required=True)
p.add_argument('--runs',type=int,default=3)
p.add_argument('--tics',type=int,default=700)
p.add_argument('--port',type=int,default=16687)
a=p.parse_args()
root=Path(__file__).resolve().parents[1]
records=[json.loads(s) for s in a.capture.read_text(encoding='utf-8-sig').splitlines()]
meta=next(r['metadata'] for r in reversed(records) if r.get('type')=='checkpoint')
wads=[a.wads_dir/n for n in meta['wads'] if ':' not in n and n not in ('zandronum.pk3','doom2.wad')]
for f in [a.baseline,a.candidate,a.ini,a.wads_dir/'doom2.wad',*wads]:
    if not f.is_file():p.error('Missing '+str(f))
startup=subprocess.STARTUPINFO();startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
output=root/'build'/('server-ab-'+time.strftime('%Y%m%d-%H%M%S'));output.mkdir()
for pair in range(a.runs):
    modes=[('baseline',a.baseline),('candidate',a.candidate)]
    if pair%2:modes.reverse()
    for mode,binary in modes:
        folder=output/f'{pair}-{mode}';folder.mkdir()
        for asset in a.candidate.resolve().parent.iterdir():
            if asset.is_file() and asset.suffix.lower() in ('.dll','.pk3'):
                shutil.copyfile(asset,folder/asset.name)
        for role,exe in [('server',binary),('client',a.baseline)]:
            shutil.copyfile(exe,folder/(role+'.exe'));shutil.copyfile(a.ini,folder/(role+'.ini'))
        common=['-stdout','-noautoload','-nosound','-iwad',str((a.wads_dir/'doom2.wad').resolve()),'-file',*[str(f.resolve()) for f in wads]]
        serverargs=[str(folder/'server.exe'),*common,'-config',str(folder/'server.ini'),'-host','-mtbench','-port',str(a.port),'+sv_broadcast','0','+sv_updatemaster','0','+sv_cheats','1','+rngseed','set','12345','+mt_bench_aggro','1','+mt_bench_tics',str(a.tics),'+logfile','server-console.log','+map',meta['map']]
        clientargs=[str(folder/'client.exe'),*common,'-config',str(folder/'client.ini'),'-width','640','-height','480','+fullscreen','0','+vid_maxfps','35','+vid_activeinbackground','1','+cl_startasspectator','0','+logfile','client-console.log','+connect',f'127.0.0.1:{a.port}']
        client=None
        with (folder/'server.log').open('wb') as out,(folder/'client.log').open('wb') as cout:
            server=subprocess.Popen(serverargs,cwd=folder,stdout=out,stderr=subprocess.STDOUT,startupinfo=startup)
            try:
                time.sleep(3)
                client=subprocess.Popen(clientargs,cwd=folder,stdout=cout,stderr=subprocess.STDOUT,startupinfo=startup)
                deadline=time.monotonic()+240
                while time.monotonic()<deadline:
                    data=''.join(f.read_text(errors='replace') for f in folder.glob('server-console.log*'))
                    if 'MTBENCH done' in data:break
                    if server.poll() is not None or client.poll() is not None:raise RuntimeError('Process exited; see '+str(folder))
                    time.sleep(.5)
                else:raise TimeoutError(str(folder))
                result={'pair':pair,'mode':mode,'map':meta['map'],'binary_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),'evidence':[s for s in data.splitlines() if 'MTBENCH' in s]}
                (folder/'result.json').write_text(json.dumps(result,indent=2))
                print(json.dumps(result),flush=True)
            finally:
                for child in (client,server):
                    if child is not None and child.poll() is None:child.terminate();child.wait(timeout=10)
