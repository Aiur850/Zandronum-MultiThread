"""Isolated, repeatable all-monster actor benchmark; never writes the user's INI."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

p = argparse.ArgumentParser()
p.add_argument('--exe', type=Path, required=True)
p.add_argument('--ini', type=Path, required=True)
p.add_argument('--iwad', type=Path, required=True)
p.add_argument('--pwad', type=Path, required=True)
p.add_argument('--runs', type=int, default=3)
p.add_argument('--tics', type=int, default=175)
p.add_argument('--profile', action='store_true')
p.add_argument('--extra', nargs='*', default=[])
a = p.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
with tempfile.TemporaryDirectory(prefix='zan-actors-') as d:
    root = Path(d)
    for run in range(a.runs):
        ini, log = root / f'{run}.ini', root / f'{run}.log'
        shutil.copyfile(a.ini, ini)
        command = [str(a.exe.resolve()), '-stdout', '-mtbench', '-nosound', '-noautoload',
                   '-iwad', str(a.iwad.resolve()), '-file', str(a.pwad.resolve()),
                   '-config', str(ini), '-width', '1920', '-height', '1080',
                   '+fullscreen', '0', '+vid_renderer', '1', '+vid_vsync', '0',
                   '+vid_maxfps', '35', '+vid_activeinbackground', '1',
                   '+rngseed', 'set', '12345', '+mt_bench_tics', str(a.tics),
                   '+mt_bench_aggro', '1', '+mt_bench_profile', str(int(a.profile)),
                   *a.extra, '+map', 'MAP01']
        with log.open('wb') as out:
            child = subprocess.Popen(command, cwd=a.exe.resolve().parent,
                                     startupinfo=startup, stdout=out, stderr=subprocess.STDOUT)
            try:
                deadline = time.monotonic() + 180
                while time.monotonic() < deadline:
                    data = log.read_text(errors='replace')
                    if 'MTBENCH done' in data:
                        assert 'missing=0' in data, data[-3000:]
                        print(json.dumps({'run': run, 'exe': str(a.exe), 'profile': a.profile,
                            'evidence': [s for s in data.splitlines() if 'MTBENCH' in s]}), flush=True)
                        break
                    if child.poll() is not None:
                        raise RuntimeError(data[-5000:])
                    time.sleep(.2)
                else:
                    raise TimeoutError(data[-5000:])
            finally:
                if child.poll() is None:
                    child.terminate()
                child.wait(timeout=10)
