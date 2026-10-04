"""Build an isolated UDMF map exercising repeated tagged-sector teleports.
This fixture is generated under build/tests; it never changes a gameplay mod.
"""
from pathlib import Path
import re,struct,json
root=Path(__file__).resolve().parents[1]
h=(root/'src/p_acs.h').read_text();h=h[h.index('PCD_NOP'):h.index('PCD_NOP')+22000]
ops={n:i for i,n in enumerate(re.findall(r'\bPCD_[A-Z0-9_]+\b',h))};assert ops['PCD_LSPEC3DIRECT']==11
u=lambda *v:struct.pack('<'+'I'*len(v),*v)
program=u(*([ops['PCD_LSPEC3DIRECT'],71,0,0,7]*8+[ops['PCD_DELAYDIRECT'],1,ops['PCD_GOTO'],8]))
sptr=struct.pack('<hhII',1,4,8,0)
behavior=b'ACSE'+u(8+len(program))+program+b'SPTR'+u(len(sptr))+sptr
text=['namespace="ZDoom";']
for i in range(50):
 x=(i%10)*320;y=(i//10)*320
 for dx,dy in ((0,0),(0,256),(256,256),(256,0)):text.append(f'vertex {{ x={x+dx}.0; y={y+dy}.0; }}')
 text.append('sector { heightfloor=0; heightceiling=128; texturefloor="FLOOR0_1"; textureceiling="CEIL1_1"; lightlevel=160; id=7; }')
 for j in range(4):
  text.append(f'sidedef {{ sector={i}; texturemiddle="STARTAN3"; }}')
  text.append(f'linedef {{ v1={4*i+j}; v2={4*i+(j+1)%4}; sidefront={4*i+j}; blocking=true; }}')
def thing(x,y,type):text.append(f'thing {{ x={x}.0; y={y}.0; type={type}; skill1=true; skill2=true; skill3=true; skill4=true; skill5=true; single=true; dm=true; coop=true; }}')
thing(128,128,1);thing(9*320+128,4*320+128,14)
for i in range(10000):thing(128,128,9001)
lumps=[('MAP01',b''),('TEXTMAP','\n'.join(text).encode()),('BEHAVIOR',behavior),('ENDMAP',b'')]
body=bytearray();directory=bytearray()
for name,data in lumps:directory+=struct.pack('<II8s',12+len(body),len(data),name.encode());body+=data
path=root/'build/tests/shared-teleport.wad';path.parent.mkdir(exist_ok=True);path.write_bytes(b'PWAD'+u(len(lumps),12+len(body))+body+directory)
cmd=json.loads((root/'build/engine-stacks-nuts/0-2/args.json').read_text());a=cmd.index('-file');b=cmd.index('-config');cmd[a:b]=['-file',str(path)]
if '-renderbench-setup' in cmd:
 i=cmd.index('-renderbench-setup');del cmd[i:i+2]
cmd[cmd.index('+map')+1]='MAP01'
(root/'build/tests/shared-teleport-args.json').write_text(json.dumps(cmd,indent=2));print(path)
