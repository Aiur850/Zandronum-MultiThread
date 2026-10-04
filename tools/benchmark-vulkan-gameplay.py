"""Matched end-to-end renderer measurements; keeps audio processing enabled.

Uses isolated copies of the supplied INI and preserves logs/captures. Muting is
per-process Windows output, never -nosound. Run serially on an otherwise idle PC.
"""
import argparse
import json
import re
from pathlib import Path
import shutil
import subprocess
import time

p = argparse.ArgumentParser()
p.add_argument('--exe', type=Path, required=True)
p.add_argument('--ini', type=Path, required=True)
p.add_argument('--iwad', type=Path, required=True)
p.add_argument('--commands', type=Path, help='Recorded client argv supplying ordered -file assets')
p.add_argument('--pwad', type=Path)
p.add_argument('--map', default='MAP01')
p.add_argument('--output', type=Path, required=True)
p.add_argument('--mute-helper', type=Path, required=True)
p.add_argument('--frames', type=int, default=3000)
p.add_argument('--runs', type=int, default=3)
p.add_argument('--renderers', nargs='+', type=int, default=[1, 2])
p.add_argument('--validation', action='store_true')
p.add_argument('--freeze', action='store_true')
p.add_argument('--timeout', type=int, default=240)
p.add_argument('--seconds', type=float, default=15)
p.add_argument('--warmup-tics', type=int, default=140)
p.add_argument('--setup', default='', help='Explicit singleplayer console commands after the map loads')
p.add_argument('--allow-unactivatable', action='store_true', help='Allow actors with no SeeState; report their missing count')
a = p.parse_args()
if not 1 <= a.frames <= 10000:
    p.error('--frames must be between 1 and 10000')
a.output.mkdir(parents=True, exist_ok=True)
common = ['-iwad', str(a.iwad.resolve())]
if a.commands:
    original = json.loads(a.commands.read_text())['client']
    common = original[original.index('-iwad'):original.index('-config')]
if a.pwad:
    common += ['-file', str(a.pwad.resolve())]
results = []
for run in range(a.runs):
    for renderer in a.renderers[::1 if run % 2 == 0 else -1]:
        folder = a.output / f'{run}-{renderer}'
        folder.mkdir(exist_ok=False)
        for asset in a.exe.resolve().parent.iterdir():
            if asset.suffix.lower() in ('.dll', '.pk3'):
                shutil.copyfile(asset, folder / asset.name)
        shutil.copyfile(a.exe, folder / 'zandronum.exe')
        shutil.copyfile(a.ini, folder / 'test.ini')
        args = [str((folder / 'zandronum.exe').resolve()), '-stdout', '-noautoload',
                '-mtrenderbench', '-renderbench-quit', '-renderbench-capture', 'frame.png',
                '-renderbench-seconds', str(a.seconds), '-renderbench-warmup-tics', str(a.warmup_tics),
                '-renderbench-warmup-frames', '2',
                '-mtbench', *common, '-config', str((folder / 'test.ini').resolve()),
                '-width', '1920', '-height', '1080', '+fullscreen', '1',
                '+vid_renderer', str(renderer), '+vid_vsync', '0', '+cl_capfps', '0',
                '+vid_maxfps', '0', '+vid_activeinbackground', '1', '+gl_debug', str(int(a.validation)),
                '+rngseed', 'set', '12345', '+mt_bench_aggro', '1', '+mt_bench_tics', '21000',
                '+mt_bench_warmup', '105',
                '+mt_render_frames', str(a.frames), '+map', a.map]
        if a.setup:
            args += ['-renderbench-setup', a.setup]
        if a.freeze:
            args += ['-renderbench-freeze']
        (folder / 'args.json').write_text(json.dumps(args, indent=2))
        start = time.monotonic()
        muted = False
        with (folder / 'stdout.log').open('wb') as out:
            si = subprocess.STARTUPINFO()
            si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            si.wShowWindow = 0
            child = subprocess.Popen(args, cwd=folder, stdout=out, stderr=subprocess.STDOUT, startupinfo=si)
            print(json.dumps({'run': run, 'renderer': renderer, 'pid': child.pid}), flush=True)
            try:
                while child.poll() is None and time.monotonic() - start < a.timeout:
                    if not muted:
                        muted = subprocess.run([str(a.mute_helper.resolve()), str(child.pid)], capture_output=True).returncode == 0
                    time.sleep(.1)
                if child.poll() is None:
                    raise TimeoutError('Gameplay benchmark did not finish normally')
            finally:
                if child.poll() is None:
                    child.terminate()
                    child.wait(timeout=15)
        log = (folder / 'stdout.log').read_text(errors='replace')
        evidence = [line for line in log.splitlines() if any(marker in line for marker in
                    ('FRAMEBENCH done', 'RENDERBENCH done', 'MTBENCH start', 'Native Vulkan', 'Resolution:'))]
        result = dict(run=run, renderer=renderer, exit_code=child.returncode, muted=muted,
                      validation=a.validation, frozen=a.freeze, evidence=evidence)
        results.append(result)
        (a.output / 'results.json').write_text(json.dumps(results, indent=2))
        print(json.dumps(result), flush=True)
        activation = re.search(r'MTBENCH start tics=\d+ living=(\d+) activated=(\d+) missing=(\d+)', log)
        activation_ok = activation and int(activation[2]) > 0 and (int(activation[3]) == 0 or a.allow_unactivatable)
        if child.returncode or not muted or 'FRAMEBENCH done' not in log or not activation_ok:
            raise RuntimeError('Invalid run; inspect ' + str(folder / 'stdout.log'))
