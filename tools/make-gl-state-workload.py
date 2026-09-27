"""Generate an asset-free sprite blend/alpha regression room for Doom II."""
import argparse
from pathlib import Path
import struct

p = argparse.ArgumentParser()
p.add_argument('output', type=Path)
a = p.parse_args()
text = 'namespace="ZDoom";\n'
points = [(-1024,-1024),(-1024,1024),(1024,1024),(1024,-1024)]
for x,y in points:
    text += f'vertex {{ x={x}.0; y={y}.0; }}\n'
text += 'sector { heightfloor=0; heightceiling=512; texturefloor="FLOOR4_8"; textureceiling="F_SKY1"; lightlevel=192; }\n'
for i in range(4):
    text += 'sidedef { sector=0; texturemiddle="STARTAN3"; }\n'
    text += f'linedef {{ v1={i}; v2={(i+1)%4}; sidefront={i}; blocking=true; }}\n'

def thing(x,y,type):
    return f'thing {{ x={x}.0; y={y}.0; angle=270; type={type}; skill1=true; skill2=true; skill3=true; skill4=true; skill5=true; single=true; coop=true; dm=true; }}\n'

text += thing(0,-768,1).replace('angle=270','angle=90')
decorate = ''
for i,style in enumerate(('Normal','Translucent','Add','Subtract','Fuzzy')):
    decorate += f'actor BlendProbe{i} {20000+i} {{ Radius 16 Height 56 +NOBLOCKMAP +NOGRAVITY RenderStyle {style} Alpha 0.5 States {{ Spawn: POSS A -1\n Stop }} }}\n'
    for row in range(4):
        text += thing((i-2)*96+(row%2)*24,-128+row*56,20000+i)
lumps = [('DECORATE',decorate.encode()),('MAP01',b''),('TEXTMAP',text.encode()),('ENDMAP',b'')]
data = bytearray(b'PWAD'+b'\0'*8)
entries=[]
for name,content in lumps:
    entries.append((len(data),len(content),name.encode()));data+=content
offset=len(data)
for entry in entries:
    data += struct.pack('<ii8s',*entry)
struct.pack_into('<ii',data,4,len(lumps),offset)
a.output.parent.mkdir(parents=True,exist_ok=True)
a.output.write_bytes(data)
print(a.output)
