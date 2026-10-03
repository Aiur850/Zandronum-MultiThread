"""Run an isolated sound-enabled singleplayer benchmark using recorded mod order.

Requires local assets from the input profile. Never edits the supplied INI.
Use the same tics, seed, display settings and mod order for comparisons.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import time

p = argparse.ArgumentParser()
p.add_argument('--exe', type=Path, required=True)
p.add_argument('--commands', type=Path, required=True, help='Prior fixture commands.json with client argv')
p.add_argument('--ini', type=Path, required=True)
p.add_argument('--tics', type=int, default=700)
p.add_argument('--label', default='sound-index')
p.add_argument('--timeout', type=int, default=300)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
exe = a.exe.resolve()
assets = root / 'build/cpp26'
folder = root / 'build' / (a.label + '-' + time.strftime('%Y%m%d-%H%M%S'))
folder.mkdir()
for item in assets.iterdir():
    if item.is_file() and item.suffix.lower() in ('.dll', '.pk3'):
        shutil.copyfile(item, folder / item.name)
shutil.copyfile(exe, folder / 'zandronum.exe')
pdb = exe.with_suffix('.pdb')
if pdb.exists():
    shutil.copyfile(pdb, folder / 'zandronum.pdb')
shutil.copyfile(a.ini, folder / 'test.ini')
base = json.loads(a.commands.read_text())['client']
common = base[base.index('-iwad'):base.index('-config')]
args = [str(folder / 'zandronum.exe'), '-stdout', '-noautoload', '-mtbench', *common,
        '-config', str(folder / 'test.ini'), '-playprofile', '-playprofile-label', a.label,
        '-width', '1920', '-height', '1080', '+fullscreen', '0', '+vid_activeinbackground', '1',
        '+rngseed', 'set', '12345', '+mt_bench_aggro', '1', '+mt_bench_tics', str(a.tics),
        '+logfile', 'console.log', '+map', 'SF227']
(folder / 'args.json').write_text(json.dumps(args, indent=2))
si = subprocess.STARTUPINFO()
si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
si.wShowWindow = 0
start = time.monotonic()
with (folder / 'stdout.log').open('wb') as out:
    child = subprocess.Popen(args, cwd=folder, stdout=out, stderr=subprocess.STDOUT, startupinfo=si)
    print(json.dumps({'folder': str(folder), 'pid': child.pid}), flush=True)
    (folder / 'pid.txt').write_text(str(child.pid))
    completed = False
    while child.poll() is None and time.monotonic() - start < a.timeout:
        if 'MTBENCH done samples=' in (folder / 'stdout.log').read_text(errors='replace'):
            completed = True
            break
        time.sleep(0.25)
    if child.poll() is None:
        # Close only this fixture's own process, allowing profile finalization.
        subprocess.run(['powershell', '-NoProfile', '-Command',
                        f'(Get-Process -Id {child.pid}).CloseMainWindow()'], capture_output=True)
        try:
            code = child.wait(timeout=45)
        except subprocess.TimeoutExpired:
            child.terminate()
            code = child.wait()
        if not completed:
            print('Benchmark timed out; do not treat this as a completed fixed-work sample.', flush=True)
    else:
        code = child.returncode
result = {'folder': str(folder), 'exit_code': code, 'completed': completed,
          'wall_seconds': time.monotonic() - start}
(folder / 'result.json').write_text(json.dumps(result, indent=2))
print(json.dumps(result), flush=True)
