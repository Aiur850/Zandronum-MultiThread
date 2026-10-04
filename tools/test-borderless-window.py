"""Windows borderless integration checks using an isolated game/config per renderer."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import time

p = argparse.ArgumentParser()
for name in ('exe', 'ini', 'iwad', 'mute-helper', 'output'):
    p.add_argument('--' + name, type=Path, required=True)
p.add_argument('--renderers', default='0,1,2')
a = p.parse_args()
u, g = c.WinDLL('user32', use_last_error=True), c.WinDLL('gdi32', use_last_error=True)
u.SetProcessDPIAware()
u.GetDC.argtypes, u.GetDC.restype = [w.HWND], w.HDC
u.ReleaseDC.argtypes = [w.HWND, w.HDC]
g.GetDeviceGammaRamp.argtypes = [w.HDC, c.c_void_p]
u.GetWindowLongW.argtypes, u.GetWindowLongW.restype = [w.HWND, c.c_int], w.LONG
u.GetWindowRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
u.GetClientRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
u.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
u.IsWindowVisible.argtypes = [w.HWND]
u.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
u.MonitorFromWindow.argtypes, u.MonitorFromWindow.restype = [w.HWND, w.DWORD], w.HANDLE
class MonitorInfo(c.Structure):
    _fields_ = [('size', w.DWORD), ('monitor', w.RECT), ('work', w.RECT), ('flags', w.DWORD)]
u.GetMonitorInfoW.argtypes = [w.HANDLE, c.POINTER(MonitorInfo)]
enum_proc = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
u.EnumWindows.argtypes = [enum_proc, w.LPARAM]

def rect_values(rect):
    return [rect.left, rect.top, rect.right, rect.bottom]

def gamma():
    dc = u.GetDC(None)
    try:
        ramp = (w.WORD * 768)()
        if not g.GetDeviceGammaRamp(dc, c.byref(ramp)):
            raise RuntimeError('Cannot read desktop gamma ramp')
        return hashlib.sha256(bytes(ramp)).hexdigest()
    finally:
        u.ReleaseDC(None, dc)

def window_state(pid):
    found = []
    @enum_proc
    def callback(hwnd, unused):
        owner = w.DWORD()
        u.GetWindowThreadProcessId(hwnd, c.byref(owner))
        if owner.value == pid and u.IsWindowVisible(hwnd):
            name = c.create_unicode_buffer(512)
            u.GetWindowTextW(hwnd, name, len(name))
            if 'ZANDRONUM' in name.value.upper():
                rect, client = w.RECT(), w.RECT()
                u.GetWindowRect(hwnd, c.byref(rect))
                u.GetClientRect(hwnd, c.byref(client))
                mi = MonitorInfo()
                mi.size = c.sizeof(mi)
                assert u.GetMonitorInfoW(u.MonitorFromWindow(hwnd, 2), c.byref(mi))
                found.append(dict(title=name.value, rect=rect_values(rect), client=rect_values(client),
                                  monitor=rect_values(mi.monitor), style=u.GetWindowLongW(hwnd, -16) & 0xffffffff,
                                  exstyle=u.GetWindowLongW(hwnd, -20) & 0xffffffff))
        return True
    u.EnumWindows(callback, 0)
    return max(found, key=lambda x: x['client'][2] * x['client'][3]) if found else None

a.output.mkdir(parents=True, exist_ok=False)
original_ini = hashlib.sha256(a.ini.read_bytes()).hexdigest()
results = []
for renderer in map(int, a.renderers.split(',')):
    folder = a.output / str(renderer)
    folder.mkdir()
    for asset in a.exe.resolve().parent.iterdir():
        if asset.suffix.lower() in ('.dll', '.pk3'):
            shutil.copyfile(asset, folder / asset.name)
    shutil.copyfile(a.exe, folder / 'zandronum.exe')
    shutil.copyfile(a.ini, folder / 'test.ini')
    # Commands run after the map exists; startup wait thinkers are discarded on map load.
    setup = ('echo BORDERLESS_STAGE_initial; wait 105; Gamma 2; vid_brightness 0.2; vid_contrast 1.5; '
             'echo BORDERLESS_STAGE_adjusted; wait 105; vid_displaymode 0; wait 35; '
             'echo BORDERLESS_STAGE_windowed; wait 105; vid_displaymode 2; wait 35; '
             'echo BORDERLESS_STAGE_returned; wait 105; quit')
    command = [str((folder/'zandronum.exe').resolve()), '-stdout', '-noautoload', '-mtrenderbench',
               '-renderbench-setup', setup, '-iwad', str(a.iwad.resolve()), '-config', str((folder/'test.ini').resolve()),
               '-width', '1280', '-height', '720', '+vid_renderer', str(renderer), '+vid_displaymode', '2',
               '+vid_vsync', '0', '+vid_maxfps', '60', '+cl_capfps', '0', '+Gamma', '1.3',
               '+vid_brightness', '0.1', '+vid_contrast', '1.2', '+mt_render_frames', '100000', '+map', 'MAP01']
    (folder/'args.json').write_text(json.dumps(command, indent=2))
    before = gamma()
    desktop_size = [u.GetSystemMetrics(0), u.GetSystemMetrics(1)]
    snapshots = {}
    muted = False
    start = time.monotonic()
    with (folder/'stdout.log').open('wb') as out:
        child = subprocess.Popen(command, cwd=folder, stdout=out, stderr=subprocess.STDOUT)
        print(f'renderer={renderer} pid={child.pid}', flush=True)
        try:
            while child.poll() is None and time.monotonic()-start < 75:
                if not muted:
                    muted = subprocess.run([str(a.mute_helper.resolve()), str(child.pid)], capture_output=True).returncode == 0
                log = (folder/'stdout.log').read_text(errors='replace')
                for stage in ('initial', 'adjusted', 'windowed', 'returned'):
                    if stage not in snapshots and f'BORDERLESS_STAGE_{stage}' in log:
                        state = window_state(child.pid)
                        if state:
                            state['gamma'] = gamma()
                            snapshots[stage] = state
                            print(stage, state, flush=True)
                time.sleep(.1)
            if child.poll() is None:
                raise TimeoutError('Game did not exit normally')
        finally:
            if child.poll() is None:
                child.terminate()
                child.wait(timeout=15)
    result = dict(renderer=renderer, before_gamma=before, after_gamma=gamma(), exit_code=child.returncode,
                  muted=muted, stages=snapshots)
    results.append(result)
    (a.output/'results.json').write_text(json.dumps(results, indent=2))
    assert child.returncode == 0 and muted, result
    assert set(snapshots) == {'initial', 'adjusted', 'windowed', 'returned'}, result
    for stage in ('initial', 'adjusted', 'returned'):
        state = snapshots[stage]
        assert state['rect'] == state['monitor'], state
        assert state['client'][2:] == desktop_size, state
        assert state['style'] & 0x80000000 and not state['style'] & 0x00c40000, state
        assert not state['exstyle'] & 8, state  # no always-on-top window
        assert state['gamma'] == before, state
    assert snapshots['windowed']['client'] == [0, 0, 1280, 720], snapshots['windowed']
    assert snapshots['windowed']['style'] & 0x00c00000, snapshots['windowed']
    assert result['after_gamma'] == before, result
assert hashlib.sha256(a.ini.read_bytes()).hexdigest() == original_ini
print('All borderless window/gamma checks passed.', flush=True)
