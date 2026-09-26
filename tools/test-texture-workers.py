"""Validate actual Windows texture helpers using generated opaque/alpha PNGs."""
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time
import zlib

p=argparse.ArgumentParser()
for name in ('exe','ini','iwad'):
    p.add_argument('--'+name,type=Path,required=True)
a=p.parse_args()

def png(alpha):
    def chunk(name,data):
        return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    rows=bytearray()
    for y in range(512):
        rows.append(0)
        for x in range(512):
            rows.extend((x%256,y%256,(x^y)%256,0 if alpha and (x+y)%17==0 else 255))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',512,512,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')

startup=subprocess.STARTUPINFO()
startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow=0
with tempfile.TemporaryDirectory(prefix='zan-textures-') as folder:
    root=Path(folder)
    wad=root/'textures.wad'
    subprocess.run(['python',str(Path(__file__).with_name('make-render-workload.py')),str(wad)],check=True,capture_output=True)
    data=wad.read_bytes()
    _,count,offset=struct.unpack_from('<4sii',data)
    lumps=[]
    for i in range(count):
        pos,size,name=struct.unpack_from('<ii8s',data,offset+16*i)
        lumps.append((name,data[pos:pos+size]))
    lumps += [(b'TX_START',b''),(b'STARTAN3',png(False)),(b'FLOOR4_8',png(True)),(b'CEIL3_5',png(False)),(b'TX_END',b'')]
    body=bytearray(b'\0'*12)
    directory=bytearray()
    for name,content in lumps:
        directory+=struct.pack('<ii8s',len(body),len(content),name)
        body+=content
    struct.pack_into('<4sii',body,0,b'PWAD',len(lumps),len(body))
    wad.write_bytes(body+directory)
    for mode in range(1,7):
        config=root/f'{mode}.ini'
        log=root/f'{mode}.log'
        shutil.copyfile(a.ini,config)
        command=[str(a.exe.resolve()),'-stdout','-mtrenderbench','-nosound','-noautoload','-nomonsters',
            '-iwad',str(a.iwad.resolve()),'-file',str(wad),'-config',str(config),'-width','1920','-height','1080',
            '+fullscreen','0','+vid_renderer','1','+vid_vsync','0','+cl_capfps','0','+vid_maxfps','0',
            '+vid_activeinbackground','1','+r_threaded_render','1','+gl_threaded_texture_resize','1',
            '+r_render_validate','1','+gl_texture_hqresize',str(mode),'+mt_render_frames','10','+map','MAP01']
        with log.open('wb') as output:
            child=subprocess.Popen(command,cwd=a.exe.resolve().parent,startupinfo=startup,stdout=output,stderr=subprocess.STDOUT)
            try:
                deadline=time.monotonic()+90
                while time.monotonic()<deadline:
                    text=log.read_text(errors='replace')
                    if 'RENDERBENCH done' in text:
                        checks=[line for line in text.splitlines() if 'TEXTURECHECK' in line]
                        assert any('width=512 height=512' in line for line in checks),text[-4000:]
                        print(json.dumps(dict(mode=mode,checks=checks)),flush=True)
                        break
                    if child.poll() is not None:
                        raise RuntimeError(text[-4000:])
                    time.sleep(.1)
                else:
                    raise TimeoutError(text[-4000:])
            finally:
                if child.poll() is None: child.terminate()
                child.wait(timeout=10)
