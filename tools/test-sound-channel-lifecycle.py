"""Exercise real looping actor sounds across save/load and device reset.

Pass a validation executable built with SOUND_INDEX_VALIDATE to also check
ordered subsequences and game-thread ownership. All files remain in build/.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import time

p = argparse.ArgumentParser()
p.add_argument('--exe', type=Path, required=True)
p.add_argument('--baseline', type=Path, required=True)
p.add_argument('--iwad', type=Path, required=True)
p.add_argument('--ini', type=Path, required=True)
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
folder = root / 'build' / ('sound-lifecycle-' + time.strftime('%Y%m%d-%H%M%S'))
folder.mkdir()
for item in (root / 'build/cpp26').iterdir():
    if item.is_file() and item.suffix.lower() in ('.dll', '.pk3'):
        shutil.copyfile(item, folder / item.name)
shutil.copyfile(a.ini, folder / 'test.ini')
si = subprocess.STARTUPINFO()
si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
si.wShowWindow = 0
for name, source in [('indexed', a.exe), ('baseline', a.baseline)]:
    shutil.copyfile(source, folder / (name + '.exe'))
results = []
for save_engine, load_engine in [('indexed', 'baseline'), ('baseline', 'indexed')]:
    save = (folder / (save_engine + '.zds')).as_posix()
    script = folder / 'actions.cfg'
    script.write_text('wait 70; god; ' + 'loopsound weapons/pistol; ' * 32
                      + f'wait 35; snd_reset; wait 35; save "{save}"\n')
    common = ['-stdout', '-noautoload', '-iwad', str(a.iwad.resolve()), '-config', str(folder / 'test.ini'),
              '-savedir', str(folder), '+fullscreen', '0', '+vid_activeinbackground', '1']
    save_log = folder / (save_engine + '-save.log')
    with save_log.open('wb') as log:
        child = subprocess.Popen([str(folder / (save_engine + '.exe')), *common, '-sound-index-test', str(script), '+map', 'MAP01'],
                                 cwd=folder, stdout=log, stderr=subprocess.STDOUT, startupinfo=si)
        deadline = time.monotonic() + 45
        while child.poll() is None and time.monotonic() < deadline:
            if 'game saved.' in save_log.read_text(errors='replace'):
                break
            time.sleep(0.1)
        subprocess.run(['powershell', '-NoProfile', '-Command',
                        f'(Get-Process -Id {child.pid}).CloseMainWindow()'], capture_output=True)
        try:
            code = child.wait(timeout=15)
        except subprocess.TimeoutExpired:
            child.terminate()
            child.wait()
            raise
    assert code == 0 and Path(save).exists(), save
    assert 'is not a sound' not in save_log.read_text(errors='replace')
    script.write_text('wait 70; snd_reset; wait 70; echo AUDIO_LOAD_DONE; quit\n')
    logpath = folder / (load_engine + '-load.log')
    with logpath.open('wb') as log:
        result = subprocess.run([str(folder / (load_engine + '.exe')), *common, '-loadgame', save, '-sound-index-test', str(script)],
                                cwd=folder, stdout=log, stderr=subprocess.STDOUT, startupinfo=si, timeout=45)
    output = logpath.read_text(errors='replace')
    assert result.returncode == 0 and 'AUDIO_LOAD_DONE' in output, output[-2000:]
    assert 'is not a sound' not in output and 'mismatch' not in output
    results.append({'save': save_engine, 'load': load_engine, 'exit_code': result.returncode})
print(json.dumps({'folder': str(folder), 'results': results}), flush=True)
