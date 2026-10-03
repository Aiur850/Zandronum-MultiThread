"""Private NUTS/BYOC/Multi Runes client profiling, preserving the user's INI.
NUTS_CLIENT_EXE selects the candidate; baseline server is always the saved baseline.
NUTS_NO_SPRITE_LIGHTS=1 is diagnostic only. See docs/nuts-client-performance.md.
"""
import os,ctypes,ctypes.wintypes as w,json,pathlib,shutil,subprocess,time
root=pathlib.Path(__file__).resolve().parents[1];build=root/'build/cpp26'
folder=root/'build'/('nuts-client-capture-'+time.strftime('%Y%m%d-%H%M%S'));folder.mkdir()
for p in build.iterdir():
 if p.is_file() and p.suffix.lower() in ('.dll','.pk3'):shutil.copyfile(p,folder/p.name)
shutil.copyfile(pathlib.Path(os.environ.get('NUTS_CLIENT_EXE',str(build/'zandronum-nuts-baseline.exe'))),folder/'zandronum.exe')
shutil.copyfile(build/'zandronum-nuts-baseline.exe',folder/'server.exe')
for role in ('server','client'):shutil.copyfile(build/'zandronum-Aiur850.ini',folder/(role+'.ini'))
startup=subprocess.STARTUPINFO();startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=0
u=ctypes.WinDLL('user32');cb=ctypes.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
u.GetWindowThreadProcessId.argtypes=[w.HWND,ctypes.POINTER(w.DWORD)];u.PostMessageW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM]
def close(p):
 if p.poll() is not None:return
 @cb
 def visit(h,l):
  pid=w.DWORD();u.GetWindowThreadProcessId(h,ctypes.byref(pid))
  if pid.value==p.pid:u.PostMessageW(h,0x104,0x73,0)
  return True
 u.EnumWindows(visit,0)
 try:p.wait(timeout=30)
 except subprocess.TimeoutExpired:p.terminate();p.wait(timeout=10)
common=[str(folder/'zandronum.exe'),'-stdout','-noautoload','-nosound','-iwad','C:/Codex/wad_pk3_development/doom2.wad','-file',*[str(pathlib.Path('C:/Users/Aiur850/AppData/Local/doomseeker/wads')/n) for n in ['nuts.wad','byocv3.0betatest6a.pk3','multi_runes_v2.5.6.pk3']]]
serverargs=common+['-config',str(folder/'server.ini'),'-host','-mtbench','-port','16676','+sv_broadcast','0','+sv_updatemaster','0','+rngseed','set','12345','+mt_bench_aggro','1','+mt_bench_tics','2100','+logfile',str(folder/'server-console.log'),'+map','MAP01']
serverargs[0]=str(folder/'server.exe')
clientargs=common+['-config',str(folder/'client.ini'),'-playprofile','-playprofile-label','nuts-client-auto','-width','1920','-height','1080','+fullscreen','0','+vid_activeinbackground','1','+cl_startasspectator','0','+connect','127.0.0.1:16676']
if os.environ.get('NUTS_NO_SPRITE_LIGHTS'):clientargs+=['+gl_light_sprites','0']
(folder/'commands.json').write_text(json.dumps({'server':serverargs,'client':clientargs},indent=2))
print(folder,flush=True)
client=None
with (folder/'server.log').open('wb') as out,(folder/'client.log').open('wb') as cout:
 server=subprocess.Popen(serverargs,cwd=folder,stdout=out,stderr=subprocess.STDOUT,startupinfo=startup)
 try:
  time.sleep(2)
  client=subprocess.Popen(clientargs,cwd=folder,stdout=cout,stderr=subprocess.STDOUT,startupinfo=startup)
  deadline=time.monotonic()+100;activated=None
  while time.monotonic()<deadline:
   text=''.join(p.read_text(errors='replace') for p in folder.glob('*server-console*'))
   if 'MTBENCH start' in text and activated is None:
    activated=time.monotonic();print([s for s in text.splitlines() if 'MTBENCH start' in s],flush=True)
   if activated is not None and time.monotonic()-activated>=60:break
   if client.poll() is not None or server.poll() is not None:break
   time.sleep(.5)
  close(client)
  print('client exit',client.returncode,flush=True)
  for p in (folder/'profiles').glob('*.jsonl'):
   rows=[json.loads(l) for l in p.read_text().splitlines()];print('capture',p,'final',rows[-1].get('final'),flush=True)
  if activated is None:raise RuntimeError('No monster activation; inspect logs')
 finally:
  if client is not None:close(client)
  if server.poll() is None:server.terminate();server.wait(timeout=10)
