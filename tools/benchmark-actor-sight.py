"""Actor sight experiment: rotating serial/prepared/parallel runs with January client.
Prints activation evidence and thinker timings; does not modify normal INIs.
"""
import argparse
import json
import re
from pathlib import Path
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
for option in ('server', 'client', 'iwad', 'pwad'):
    parser.add_argument('--' + option, type=Path, required=True)
parser.add_argument('--runs', type=int, default=3)
parser.add_argument('--modes', type=int, nargs='+', default=[0,1,2])
parser.add_argument('--tics', type=int, default=175)
parser.add_argument('--verify', action='store_true')
args = parser.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
results = []
with tempfile.TemporaryDirectory(prefix='zan-mt-monsters-') as folder:
    root = Path(folder)
    for run in range(args.runs):
        for mode in args.modes[run % len(args.modes):] + args.modes[:run % len(args.modes)]:
            prefix = f'{run}-{mode}'
            log = root / (prefix + '-server.log')
            common = ['-iwad', str(args.iwad.resolve()), '-file', str(args.pwad.resolve())]
            server = subprocess.Popen([str(args.server.resolve()), '-host', '-mtbench', '-port', '16666', *common,
                '-config', str(root / (prefix + '-server.ini')), '+logfile', str(log),
                '+sv_broadcast', 'false', '+sv_updatemaster', 'false', '+rngseed', 'set', '12345',
                '+mt_bench_aggro', 'true', '+mt_bench_tics', str(args.tics),
                '+net_threaded_output', 'true', '+actor_sight_mode', str(mode),
                '+actor_sight_verify', str(int(args.verify)), '+map', 'MAP01'],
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
                lines = [line for line in text.splitlines() if 'MTBENCH' in line or 'MTSIGHT' in line]
                if 'MTBENCH done' not in text or 'missing=0' not in text:
                    raise RuntimeError('Incomplete activation/benchmark: ' + text[-3000:])
                verified = sum(int(value) for value in re.findall(r'verified=(\d+)', text))
                if args.verify and mode != 0 and verified == 0:
                    raise RuntimeError('No prepared sight results were verified; use the visibility-validation copy')
                result = {'run': run, 'actor_sight_mode': mode, 'verify': args.verify, 'evidence': lines}
                results.append(result)
                print(json.dumps(result), flush=True)
            finally:
                if client:
                    client.terminate()
                    client.wait(timeout=10)
                server.terminate()
                server.wait(timeout=10)
