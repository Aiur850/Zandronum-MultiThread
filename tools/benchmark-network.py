"""Windows loopback regression: ordered byte-identical serial/worker packets.
Run with --exe <build/cpp26/zandronum.exe> --iwad <doom2.wad>.
Uses temporary configurations, a private server, and UDP ports 16669/16670.
"""
import argparse
import hashlib
import json
from pathlib import Path
import socket
import subprocess
import tempfile
import threading
import time


def run(exe, iwad, threaded, root, count, reconfigure):
    packets = []
    stop = threading.Event()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
    sock.bind(('127.0.0.1', 16670))
    sock.settimeout(.1)

    def receive():
        while not stop.is_set():
            try:
                packets.append(sock.recvfrom(65535)[0])
            except socket.timeout:
                pass

    listener = threading.Thread(target=receive)
    listener.start()
    log = root / ('threaded.log' if threaded else 'serial.log')
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    command = [str(exe), '-host', '-mtbench', '-port', '16669', '-iwad', str(iwad),
               '-config', str(root / f'config-{threaded}.ini'),
               '+logfile', str(log), '+sv_broadcast', 'false', '+sv_updatemaster', 'false',
               '+net_threaded_output', str(int(threaded)), '+mt_netbench_packets', str(count),
               '+mt_netbench_reconfigure', str(int(reconfigure)), '+mt_netbench_quit', 'true', '+map', 'MAP01']
    process = subprocess.Popen(command, cwd=exe.parent, startupinfo=startup)
    try:
        deadline = time.monotonic() + 45
        text = ''
        while time.monotonic() < deadline:
            files = list(root.glob(log.name + '*'))
            if files:
                text = files[0].read_text(errors='replace')
            if 'MTNETBENCH packets=' in text and len(packets) >= count:
                break
            if process.poll() not in (None, 0):
                raise RuntimeError(f'Engine exited {process.returncode}: {text[-2000:]}')
            time.sleep(.1)
        lines = [line for line in text.splitlines() if 'MTNETBENCH' in line]
        if len(packets) != count or not lines:
            raise RuntimeError(f'Expected {count} datagrams, received {len(packets)}; log: {text[-2000:]}')
        if process.wait(timeout=10) != 0:
            raise RuntimeError('Orderly shutdown failed')
        return packets, lines[-1]
    finally:
        if process.poll() is None:
            process.terminate()
        process.wait(timeout=10)
        stop.set()
        listener.join()
        sock.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--iwad', type=Path, required=True)
    parser.add_argument('--count', type=int, default=1000)
    parser.add_argument('--reconfigure', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='zan-mt-net-') as folder:
        serial, a = run(args.exe.resolve(), args.iwad.resolve(), False, Path(folder), args.count, args.reconfigure)
        threaded, b = run(args.exe.resolve(), args.iwad.resolve(), True, Path(folder), args.count, args.reconfigure)
        if serial != threaded:
            raise AssertionError('Packet bytes/order differ between serial and threaded modes')
        print(json.dumps({'packets': len(serial), 'byte_identical_in_order': True,
                          'reconfigure': args.reconfigure, 'orderly_shutdown': True,
                          'sha256': hashlib.sha256(b''.join(serial)).hexdigest(),
                          'serial': a, 'threaded': b}, indent=2))
