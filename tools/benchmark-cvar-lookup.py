"""Interleaved engine A/B runs with unchanged mods, isolated INIs and mod data."""
import argparse
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--baseline', type=Path, required=True)
p.add_argument('--candidate', type=Path, required=True)
p.add_argument('--ini', type=Path, required=True)
p.add_argument('--iwad', type=Path, required=True)
p.add_argument('--wads', type=Path, nargs='+', required=True)
p.add_argument('--runs', type=int, default=3)
p.add_argument('--tics', type=int, default=700)
p.add_argument('--profile', action='store_true')
a = p.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
user32 = ctypes.WinDLL('user32')
callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]

for pair in range(a.runs):
    modes = [('baseline', a.baseline), ('candidate', a.candidate)]
    if pair % 2:
        modes.reverse()
    for mode, binary in modes:
        binary = binary.resolve()
        with tempfile.TemporaryDirectory(prefix='zan-cvar-ab-') as temp:
            folder = Path(temp)
            for f in binary.parent.iterdir():
                if f.is_file() and f.suffix.lower() in ('.dll', '.pk3'):
                    shutil.copyfile(f, folder / f.name)
            exe = folder / 'zandronum.exe'
            shutil.copyfile(binary, exe)
            shutil.copyfile(a.ini, folder / 'test.ini')
            command = [str(exe), '-stdout', '-mtbench', '-nosound', '-noautoload',
                       '-iwad', str(a.iwad.resolve()), '-file',
                       *[str(w.resolve()) for w in a.wads], '-config', str(folder / 'test.ini'),
                       '-width', '1920', '-height', '1080', '+fullscreen', '0',
                       '+vid_renderer', '1', '+vid_vsync', '0', '+vid_maxfps', '35',
                       '+vid_activeinbackground', '1', '+rngseed', 'set', '12345',
                       '+mt_bench_tics', str(a.tics), '+mt_bench_aggro', '1',
                       '+mt_bench_verify', '1']
            if a.profile:
                command += ['+playprofile_start', 'cvar-ab']
            command += ['+map', 'MAP01']
            log = folder / 'test.log'
            with log.open('wb') as out:
                child = subprocess.Popen(command, cwd=folder, startupinfo=startup,
                                         stdout=out, stderr=subprocess.STDOUT)
                try:
                    deadline = time.monotonic() + 240
                    while time.monotonic() < deadline:
                        data = log.read_text(errors='replace')
                        if 'MTBENCH done' in data:
                            break
                        if child.poll() is not None:
                            raise RuntimeError(data[-5000:])
                        time.sleep(.2)
                    else:
                        raise TimeoutError(data[-5000:])
                    assert 'missing=0' in data, data[-5000:]

                    @callback
                    def close_window(hwnd, unused):
                        pid = wintypes.DWORD()
                        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
                        if pid.value == child.pid:
                            user32.PostMessageW(hwnd, 0x104, 0x73, 0)
                        return True

                    user32.EnumWindows(close_window, 0)
                    child.wait(timeout=30)
                    assert child.returncode == 0, child.returncode
                    record = {'pair': pair, 'mode': mode, 'exe': str(binary),
                              'profile': a.profile, 'exit': child.returncode,
                              'evidence': [s for s in data.splitlines() if 'MTBENCH' in s]}
                    if a.profile:
                        captures = list((folder / 'profiles').glob('*.jsonl'))
                        assert len(captures) == 1
                        capture = [json.loads(s) for s in captures[0].read_text().splitlines()]
                        assert capture[-1]['final']
                        record['session'] = capture[0]
                        record['checkpoint'] = capture[-1]
                    print(json.dumps(record), flush=True)
                finally:
                    if child.poll() is None:
                        child.terminate()
                        child.wait(timeout=10)
