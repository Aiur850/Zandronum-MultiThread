"""Compare frozen GL captures with isolated configs; never terminate user games."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from PIL import Image, ImageChops

p = argparse.ArgumentParser()
for name in ('old', 'new', 'ini', 'iwad', 'output'):
    p.add_argument('--' + name, type=Path, required=True)
p.add_argument('--pwad', type=Path)
p.add_argument('--map', default='MAP01')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
with tempfile.TemporaryDirectory(prefix='zan-gl-state-') as directory:
    root = Path(directory)
    for name, exe, direct in [('baseline', a.old, 1), ('candidate', a.new, 1), ('deferred', a.new, 0)]:
        config = root / (name + '.ini')
        shutil.copyfile(a.ini, config)
        capture = (a.output / (name + '.png')).resolve()
        if capture.exists():
            raise RuntimeError(f'Choose a fresh output directory: {capture}')
        command = [str(exe.resolve()), '-stdout', '-nosound', '-noautoload',
                   '-mtrenderbench', '-renderbench-freeze', '-renderbench-capture', str(capture),
                   '-iwad', str(a.iwad.resolve()), '-config', str(config), '-width', '1920', '-height', '1080']
        if a.pwad:
            command += ['-file', str(a.pwad.resolve())]
        command += ['+fullscreen', '0', '+vid_renderer', '1', '+vid_vsync', '0', '+vid_maxfps', '35',
                    '+vid_activeinbackground', '1', '+vid_fps', '0', '+cl_capfps', '1', '+rngseed', 'set', '12345',
                    '+gl_direct_state_change', str(direct), '+mt_render_frames', '100', '+map', a.map]
        with (a.output / (name + '.log')).open('wb') as log:
            child = subprocess.Popen(command, cwd=exe.resolve().parent, startupinfo=startup,
                                     stdout=log, stderr=subprocess.STDOUT)
            try:
                deadline = time.monotonic() + 45
                while time.monotonic() < deadline and child.poll() is None and not capture.exists():
                    time.sleep(.1)
                if not capture.exists():
                    raise RuntimeError(f'{name} capture failed; see {a.output / (name + ".log")}')
                time.sleep(.25)  # Allow the PNG writer to close before terminating the owned child.
            finally:
                if child.poll() is None:
                    child.terminate()
                    child.wait(timeout=10)
    original = Image.open(a.output / 'baseline.png').convert('RGB')
    assert original.size == (1920, 1080)
    for name in ('candidate', 'deferred'):
        current = Image.open(a.output / (name + '.png')).convert('RGB')
        assert current.size == original.size
        difference = ImageChops.difference(original, current)
        changed = sum(pixel != (0, 0, 0) for pixel in difference.getdata())
        print(json.dumps({'map': a.map, 'pwad': str(a.pwad), 'mode': name, 'size': original.size,
                          'changed_pixels': changed, 'baseline_sha256': hashlib.sha256(original.tobytes()).hexdigest(),
                          'current_sha256': hashlib.sha256(current.tobytes()).hexdigest()}), flush=True)
        assert changed == 0, f'{name} differs at {changed} pixels; inspect saved captures'
