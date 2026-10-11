"""Exercise crash-only text reports in isolated Windows server processes."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compatibility', default='3.3-alpha-r260925-2352')
for name in ('exe', 'iwad', 'output'):
    parser.add_argument('--' + name, type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=False)
results = []
cases = [('normal', ['+quit']), ('fatal', ['+error_fatal', 'CRASHTEXT_TEST_FATAL']),
         ('exception', ['+crashout']), ('missing-pk3', [])]
for case, commands in cases:
    folder = (args.output / case).resolve()
    folder.mkdir()
    for name in ('zandronum.pk3', 'fmodex64.dll'):
        if case != 'missing-pk3' or name != 'zandronum.pk3':
            shutil.copyfile(args.exe.parent / name, folder / name)
    shutil.copyfile(args.exe, folder / 'zandronum.exe')
    launcher = folder / 'different-working-directory'
    launcher.mkdir()
    command = [str(folder / 'zandronum.exe'), '-host', '-stdout', '-noautoload', '-nosound',
               '-port', '16678', '-iwad', str(args.iwad.resolve()), '-config', str(folder / 'isolated.ini'),
               '+sv_broadcast', '0', '+sv_updatemaster', '0', '+crashlogs', '0', '+map', 'MAP01'] + commands
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    with (folder / 'stdout.log').open('wb') as log:
        child = subprocess.Popen(command, cwd=launcher, stdout=log, stderr=subprocess.STDOUT, startupinfo=startup)
        try:
            deadline = time.monotonic() + 45
            while child.poll() is None and time.monotonic() < deadline:
                reports = list(folder.glob('zandronum-crash-*.txt'))
                # Fatal errors retain the existing error pane. The text is saved before it.
                if case in ('fatal', 'missing-pk3') and reports:
                    time.sleep(1)
                    break
                time.sleep(.1)
            reports = list(folder.glob('zandronum-crash-*.txt'))
            assert not list(launcher.glob('zandronum-crash-*.txt')), 'Report used working directory'
            if case == 'normal':
                assert child.poll() == 0 and not reports, 'Normal exit created a report or hung'
            else:
                assert len(reports) == 1, f'{case}: expected one crash report'
                text = reports[0].read_text(errors='replace')
                assert args.compatibility in text and 'Build: ' in text
                if case == 'fatal':
                    assert 'CRASHTEXT_TEST_FATAL' in text
                elif case == 'exception':
                    assert 'Exception: 0xC0000005' in text
                    assert 'Detailed Windows crash report:' in text and 'Call trace:' in text
                    assert child.poll() is not None and child.returncode != 0
                else:
                    assert 'Fatal engine error:' in text and 'zandronum.pk3' in text.lower()
            results.append(dict(case=case, exit_code=child.poll(), reports=[p.name for p in reports]))
            (args.output / 'results.json').write_text(json.dumps(results, indent=2))
            print(results[-1], flush=True)
        finally:
            if child.poll() is None:
                child.terminate()
                child.wait(timeout=15)
print('All crash-only text report checks passed.', flush=True)
