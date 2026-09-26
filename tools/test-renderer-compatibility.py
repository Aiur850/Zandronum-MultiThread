"""Local January-client interoperability with isolated configs and no broadcast."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
for name in ('new', 'january', 'iwad', 'ini'):
    parser.add_argument('--'+name, type=Path, required=True)
args = parser.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
with tempfile.TemporaryDirectory(prefix='zan-render-compat-') as directory:
    root = Path(directory)
    for new_server, renderer in [(True, 0), (False, 0), (False, 1)]:
        server_exe, client_exe = (args.new, args.january) if new_server else (args.january, args.new)
        prefix = f'{int(new_server)}-{renderer}'
        config = root / (prefix+'-client.ini')
        shutil.copyfile(args.ini, config)
        client_log = root / (prefix+'-client.log')
        with (root/(prefix+'-server.log')).open('wb') as slog, client_log.open('wb') as clog:
            server = subprocess.Popen([str(server_exe.resolve()), '-host', '-stdout', '-nosound', '-noautoload',
                '-port', '16668', '-iwad', str(args.iwad.resolve()), '-config', str(root/(prefix+'-server.ini')),
                '+sv_broadcast', '0', '+sv_updatemaster', '0', '+map', 'MAP01'],
                cwd=server_exe.resolve().parent, startupinfo=startup, stdout=slog, stderr=subprocess.STDOUT)
            client = None
            try:
                time.sleep(1)
                command = [str(client_exe.resolve()), '-stdout', '-nosound', '-noautoload',
                    '-iwad', str(args.iwad.resolve()), '-config', str(config), '+fullscreen', '0',
                    '-width', '1920', '-height', '1080', '+vid_renderer', str(renderer), '+vid_maxfps', '60',
                    '+cl_startasspectator', '0', '+connect', '127.0.0.1:16668']
                if not new_server:
                    command += ['-mtrenderbench', '+r_threaded_render', '1', '+r_render_validate', '1',
                                '+mt_render_frames', '100']
                client = subprocess.Popen(command, cwd=client_exe.resolve().parent, startupinfo=startup,
                    stdout=clog, stderr=subprocess.STDOUT)
                deadline = time.monotonic()+45
                while time.monotonic()<deadline:
                    text = client_log.read_text(errors='replace')
                    if 'Snapshot received.' in text and (new_server or 'RENDERBENCH done' in text):
                        print(json.dumps(dict(new_server=new_server, renderer=renderer, authenticated=True,
                            snapshot_received=True, evidence=[x for x in text.splitlines()
                                if any(marker in x for marker in ('Resolution:', 'Level authenticated!', 'Snapshot received.', 'RENDERBENCH done'))])), flush=True)
                        break
                    if client.poll() is not None or server.poll() is not None:
                        raise RuntimeError('Child exited: '+text[-3000:])
                    time.sleep(.1)
                else:
                    raise TimeoutError(text[-3000:])
            finally:
                for child in (client, server):
                    if child:
                        if child.poll() is None:
                            child.terminate()
                        child.wait(timeout=10)
