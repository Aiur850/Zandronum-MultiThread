"""Build a small ACS library to exercise inline/heap locals across delay and saves."""
import re,struct,zipfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
header=(root/'src/p_acs.h').read_text()
enum=header[header.index('PCD_NOP'):header.index('PCD_NOP')+22000]
# The engine's opcode enumeration is sequential through all instructions used here.
names=re.findall(r'\bPCD_[A-Z0-9_]+\b',enum)
ops={name:i for i,name in enumerate(names)}
assert ops['PCD_PUSHNUMBER']==3 and ops['PCD_ENDLOG']==270
u=lambda *values:struct.pack('<'+'I'*len(values),*values)
program=bytearray();entries=[];sizes=[]
for number,count in enumerate((1,20,21,96),1):
 address=8+len(program);value=987650+number
 instructions=[ops['PCD_PUSHNUMBER'],value,ops['PCD_ASSIGNSCRIPTVAR'],count-1,ops['PCD_DELAYDIRECT'],210,ops['PCD_BEGINPRINT'],ops['PCD_PUSHSCRIPTVAR'],count-1,ops['PCD_PRINTNUMBER'],ops['PCD_ENDLOG'],ops['PCD_TERMINATE']]
 program+=u(*instructions);entries.append(struct.pack('<hhII',number,1,address,0));sizes.append(struct.pack('<hh',number,count))
chunk=lambda name,payload:name+u(len(payload))+payload
blob=b'ACSE'+u(8+len(program))+program+chunk(b'SPTR',b''.join(entries))+chunk(b'SVCT',b''.join(sizes))+chunk(b'LIBR',b'')
out=root/'build/tests/acs-local-storage.pk3'
with zipfile.ZipFile(out,'w') as z:z.writestr('LOADACS','LOCALCHK\n');z.writestr('acs/LOCALCHK.o',blob)
print(out)
