"""Isolated Windows server/January-client benchmark on a supplied PWAD.
Prints activation evidence and thinker timings; does not modify normal INIs.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
for option in ('server', 'client', 'iwad', 'pwad'):
    parser.add_argument('--' + option, type=Path, required=True)
parser.add_argument('--runs', type=int, default=3)
parser.add_argument('--profile', action='store_true')
args = parser.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
results = []
with tempfile.TemporaryDirectory(prefix='zan-mt-monsters-') as folder:
    root = Path(folder)
    for run in range(args.runs):
        for threaded in (False, True):
            prefix = f'{run}-{int(threaded)}'
            log = root / (prefix + '-server.log')
            common = ['-iwad', str(args.iwad.resolve()), '-file', str(args.pwad.resolve())]
            server = subprocess.Popen([str(args.server.resolve()), '-host', '-mtbench', '-port', '16666', *common,
                '-config', str(root / (prefix + '-server.ini')), '+logfile', str(log),
                '+sv_broadcast', 'false', '+sv_updatemaster', 'false', '+rngseed', 'set', '12345',
                '+mt_bench_aggro', 'true', '+mt_bench_tics', '175', '+mt_bench_profile', str(int(args.profile)),
                '+net_threaded_output', str(int(threaded)), '+map', 'MAP01'],
                cwd=args.server.resolve().parent, startupinfo=startup)
            client = None
            try:
                time.sleep(2)
                client = subprocess.Popen([str(args.client.resolve()), '-stdout', '-nosound', *common,
                    '-config', str(root / (prefix + '-client.ini')), '+vid_renderer', '0', '+vid_maxfps', '35',
                    '+cl_startasspectator', 'false', '+connect', '127.0.0.1:16666'],
                    cwd=args.client.resolve().parent, startupinfo=startup, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                deadline = time.monotonic() + 120
                text = ''
                while time.monotonic() < deadline:
                    logs = list(root.glob(log.name + '*'))
                    if logs:
                        text = logs[0].read_text(errors='replace')
                    if 'MTBENCH done' in text:
                        break
                    if server.poll() is not None:
                        raise RuntimeError(f'Server exited {server.returncode}: {text[-2000:]}')
                    time.sleep(.25)
                lines = [line for line in text.splitlines() if 'MTBENCH' in line]
                if 'MTBENCH done' not in text or 'missing=0' not in text:
                    raise RuntimeError('Incomplete activation/benchmark: ' + text[-3000:])
                result = {'run': run, 'threaded': threaded, 'evidence': lines}
                results.append(result)
                print(json.dumps(result), flush=True)
            finally:
                if client:
                    client.terminate()
                    client.wait(timeout=10)
                server.terminate()
                server.wait(timeout=10)
