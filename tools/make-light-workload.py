"""Asset-free UDMF fixture with overlapping normal/additive/subtractive lights."""
import argparse
from pathlib import Path
import struct

p = argparse.ArgumentParser()
p.add_argument('output', type=Path)
p.add_argument('--lights', type=int, default=768)
a = p.parse_args()
text = 'namespace="ZDoom";\n'
for x, y, z in [(-384, -384, 0), (0, 384, 128), (384, -384, 0)]:
    text += f'vertex {{ x={x}.0; y={y}.0; zfloor={z}.0; }}\n'
text += 'sector { heightfloor=0; heightceiling=512; texturefloor="FLOOR4_8"; textureceiling="CEIL3_5"; lightlevel=96; }\n'
for i in range(3):
    text += 'sidedef { sector=0; texturemiddle="STARTAN3"; }\n'
    text += f'linedef {{ v1={i}; v2={(i+1)%3}; sidefront={i}; blocking=true; }}\n'
flags = 'skill1=true;skill2=true;skill3=true;skill4=true;skill5=true;single=true;coop=true;dm=true;'
text += f'thing {{ x=0.0;y=-192.0;angle=90;type=1;{flags} }}\n'
for i in range(a.lights):
    text += f'thing {{ x={(i%16)*8-64}.0;y={(i//16%16)*8-64}.0;height={64+i%64}.0;type={9800+(i%3)*10};arg0={i*17%256};arg1={i*31%256};arg2={i*43%256};arg3=255;{flags} }}\n'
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
