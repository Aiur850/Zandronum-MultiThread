"""Matched Windows renderer runs using isolated copies of the player's INI.

Reports RenderView CPU/wall time, not end-to-end FPS. No monsters by default,
so actor simulation does not obscure renderer cost. Validation runs must not
be used as performance results. Only owned child processes are terminated.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument('--exe', type=Path, required=True)
parser.add_argument('--ini', type=Path, required=True)
parser.add_argument('--iwad', type=Path, required=True)
parser.add_argument('--pwad', type=Path)
parser.add_argument('--map', default='MAP01')
parser.add_argument('--renderer', type=int, choices=(0, 1), required=True)
parser.add_argument('--runs', type=int, default=3)
parser.add_argument('--frames', type=int, default=400)
parser.add_argument('--validate', action='store_true')
parser.add_argument('--monsters', action='store_true')
parser.add_argument('--freeze', action='store_true')
parser.add_argument('--start', type=int, nargs=3, metavar=('X', 'Y', 'ANGLE'))
parser.add_argument('--extra', nargs='*', default=[])
args = parser.parse_args()
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
with tempfile.TemporaryDirectory(prefix='zan-render-') as directory:
    root = Path(directory)
    pwad = args.pwad
    if args.start:
        if not pwad:
            parser.error('--start requires a Doom-format PWAD')
        # Change only player-one start coordinates in a temporary copy.
        data = bytearray(pwad.read_bytes())
        _, count, offset = struct.unpack_from('<4sii', data)
        entries = [struct.unpack_from('<ii8s', data, offset + i*16) for i in range(count)]
        index = next(i for i, e in enumerate(entries) if e[2].rstrip(b'\0').decode() == args.map)
        begin, size, name = entries[index+1]
        assert name.rstrip(b'\0') == b'THINGS' and size % 10 == 0
        for pos in range(begin, begin + size, 10):
            if struct.unpack_from('<h', data, pos+6)[0] == 1:
                struct.pack_into('<hhh', data, pos, *args.start)
        pwad = root / 'relocated.wad'
        pwad.write_bytes(data)
    for run in range(args.runs):
        for threaded in ([1] if args.validate else ([0, 1] if run % 2 == 0 else [1, 0])):
            config = root / f'{run}-{threaded}.ini'
            output = root / f'{run}-{threaded}.log'
            shutil.copyfile(args.ini, config)
            command = [str(args.exe.resolve()), '-stdout', '-mtrenderbench', '-nosound', '-noautoload',
                '-iwad', str(args.iwad.resolve()), '-config', str(config), '-width', '1920', '-height', '1080']
            if pwad:
                command += ['-file', str(pwad.resolve())]
            if not args.monsters:
                command += ['-nomonsters']
            if args.freeze:
                command += ['-renderbench-freeze']
            command += ['+fullscreen', '0', '+vid_renderer', str(args.renderer), '+vid_vsync', '0',
                '+cl_capfps', '0', '+vid_maxfps', '0', '+vid_activeinbackground', '1',
                '+r_threaded_render', str(threaded), '+r_render_validate', str(int(args.validate)),
                '+mt_render_frames', str(args.frames), '+map', args.map, *args.extra]
            with output.open('wb') as log:
                child = subprocess.Popen(command, cwd=args.exe.resolve().parent,
                    startupinfo=startup, stdout=log, stderr=subprocess.STDOUT)
                try:
                    deadline = time.monotonic() + 100
                    while time.monotonic() < deadline:
                        data = output.read_text(errors='replace')
                        result = next((line for line in data.splitlines() if 'RENDERBENCH done' in line), None)
                        if result:
                            print(json.dumps(dict(run=run, renderer=args.renderer, threaded=threaded,
                                map=args.map, pwad=str(args.pwad), monsters=args.monsters,
                                start=args.start, validate=args.validate, result=result)), flush=True)
                            break
                        if child.poll() is not None:
                            raise RuntimeError(f'Exit {child.returncode}: {data[-5000:]}')
                        time.sleep(.1)
                    else:
                        raise TimeoutError(data[-5000:])
                finally:
                    if child.poll() is None:
                        child.terminate()
                    child.wait(timeout=10)
