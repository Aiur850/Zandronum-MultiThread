"""Compare fixed-tick engine workloads using recorded, trusted singleplayer argv.
Run separately from compilers, profilers and other games. Audio stays enabled;
only the test process's Windows output is muted. Each child gets copied assets
and an isolated configuration. Only owned children are terminated after results.
"""
import argparse,json,pathlib,shutil,subprocess,time
p=argparse.ArgumentParser(description=__doc__)
for n in ('baseline','candidate','ini','command-template','mute-helper','output'):p.add_argument('--'+n,type=pathlib.Path,required=True)
p.add_argument('--runs',type=int,default=3);p.add_argument('--tics',type=int,default=350);p.add_argument('--verify',action='store_true');a=p.parse_args()
root=a.output.resolve();root.mkdir(parents=True,exist_ok=False);records=[]
si=subprocess.STARTUPINFO();si.dwFlags|=subprocess.STARTF_USESHOWWINDOW;si.wShowWindow=0
for pair in range(a.runs):
 for label in (['baseline','candidate'] if pair%2==0 else ['candidate','baseline']):
  folder=root/f'{pair}-{label}';folder.mkdir();binary=getattr(a,label).resolve()
  for asset in binary.parent.iterdir():
   if asset.is_file() and asset.suffix.lower() in ('.dll','.pk3'):shutil.copyfile(asset,folder/asset.name)
  shutil.copyfile(binary,folder/'zandronum.exe');shutil.copyfile(a.ini,folder/'test.ini')
  cmd=json.loads(a.command_template.read_text());cmd[0]=str(folder/'zandronum.exe')
  def arg(key,value):
   if key in cmd:cmd[cmd.index(key)+1]=str(value)
   else:cmd.extend([key,str(value)])
  arg('-config',folder/'test.ini');arg('-renderbench-seconds',99999);arg('-renderbench-capture',folder/'frame.png');arg('+mt_bench_tics',a.tics);arg('+mt_bench_verify',int(a.verify));arg('+vid_maxfps',35)
  (folder/'args.json').write_text(json.dumps(cmd,indent=2));log=folder/'stdout.log';muted=False
  with log.open('wb') as out:
   child=subprocess.Popen(cmd,cwd=folder,stdout=out,stderr=subprocess.STDOUT,startupinfo=si)
   try:
    deadline=time.monotonic()+240
    while time.monotonic()<deadline:
     if not muted:muted=subprocess.run([str(a.mute_helper.resolve()),str(child.pid)],capture_output=True).returncode==0
     data=log.read_text(errors='replace')
     if 'MTBENCH done' in data:break
     if child.poll() is not None:raise RuntimeError(data[-3000:])
     time.sleep(.2)
    else:raise TimeoutError(str(folder))
    if not muted:raise RuntimeError('Could not mute test process')
    record=dict(pair=pair,label=label,muted=muted,evidence=[s for s in data.splitlines() if 'MTBENCH' in s]);records.append(record);(root/'results.json').write_text(json.dumps(records,indent=2));print(json.dumps(record),flush=True)
   finally:
    if child.poll() is None:child.terminate()
    child.wait(timeout=10)
