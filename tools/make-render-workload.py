"""Generate a small UDMF slope/wall regression fixture; contains no game assets."""
import argparse
from pathlib import Path
import struct

p = argparse.ArgumentParser()
p.add_argument('output', type=Path)
a = p.parse_args()
text = 'namespace="ZDoom";\n'
for x, y, z in [(-2048, -2048, 0), (0, 2048, 512), (2048, -2048, 0)]:
    text += f'vertex {{ x={x}.0; y={y}.0; zfloor={z}.0; }}\n'
text += 'sector { heightfloor=0; heightceiling=1024; texturefloor="FLOOR4_8"; textureceiling="CEIL3_5"; lightlevel=160; }\n'
for i in range(3):
    text += 'sidedef { sector=0; texturemiddle="STARTAN3"; }\n'
    text += f'linedef {{ v1={i}; v2={(i+1)%3}; sidefront={i}; blocking=true; }}\n'
text += 'thing { x=0.0; y=-1024.0; angle=90; type=1; skill1=true; skill2=true; skill3=true; skill4=true; skill5=true; single=true; coop=true; dm=true; }\n'
lumps = [('MAP01', b''), ('TEXTMAP', text.encode()), ('ENDMAP', b'')]
data = bytearray(b'PWAD' + b'\0'*8)
entries = []
for name, content in lumps:
    entries.append((len(data), len(content), name.encode()))
    data += content
offset = len(data)
for entry in entries:
    data += struct.pack('<ii8s', *entry)
struct.pack_into('<ii', data, 4, len(lumps), offset)
a.output.parent.mkdir(parents=True, exist_ok=True)
a.output.write_bytes(data)
print(a.output)
