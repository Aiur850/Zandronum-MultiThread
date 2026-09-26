"""Make a separate test WAD with MAP01 REJECT cleared to exercise sight geometry.
Never use this altered map's timings as results for the original map.
"""
import argparse
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--input', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
if args.input.resolve() == args.output.resolve() or args.output.exists():
    parser.error('Output must be a new, separate file')
data = bytearray(args.input.read_bytes())
if data[:4] not in (b'IWAD', b'PWAD'):
    parser.error('Input is not a WAD')
count, directory = struct.unpack_from('<ii', data, 4)
active = False
for index in range(count):
    offset, size, name = struct.unpack_from('<ii8s', data, directory + 16 * index)
    name = name.rstrip(b'\0')
    if name == b'MAP01':
        active = True
    elif active and name == b'REJECT':
        if offset < 0 or size < 0 or offset + size > len(data):
            parser.error('Invalid REJECT range')
        data[offset:offset + size] = bytes(size)
        with args.output.open('xb') as output:
            output.write(data)
        print('Created visibility-validation copy:', args.output)
        break
else:
    parser.error('MAP01 REJECT not found')
