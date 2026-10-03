"""Generate a diagnostic state-owner audit; its binary must never be shipped.
Every frame update compares the ancestor-first result to the original full scan.
Alternating timing order reduces cache-warming bias. Uses the real mod class registry.
"""
from pathlib import Path
import json
root=Path(__file__).resolve().parents[1]
out=root/'build/tests';out.mkdir(exist_ok=True)
s=(root/'src/sv_commands.cpp').read_text()
needle='\t// Most transmitted states belong to this actor or one of its ancestors.'
start=s.index(needle);end=s.index('\n\n',start)
s=s[:start]+r'''
    static unsigned checks=0, fallback=0;
    static double oldNs=0,newNs=0;
    const PClass *reference=nullptr,*stateOwner=nullptr;
    const auto oldLookup=[&]{auto t=std::chrono::steady_clock::now();reference=FState::StaticFindStateOwner(pState);oldNs+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count();};
    const auto newLookup=[&]{auto t=std::chrono::steady_clock::now();stateOwner=FState::StaticFindStateOwner(pState,pActor->GetClass()->ActorInfo);if(!stateOwner){++fallback;stateOwner=FState::StaticFindStateOwner(pState);}newNs+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count();};
    if(checks&1){newLookup();oldLookup();}else{oldLookup();newLookup();}
    if(reference!=stateOwner)I_FatalError("OWNER_AUDIT mismatch");
    if(++checks%10000==0)Printf("OWNER_AUDIT checks=%u fallback=%u matched=1 old_us=%.6f new_us=%.6f\n",checks,fallback,oldNs/checks/1000,newNs/checks/1000);
'''+s[end:]
probe=out/'sv_commands_probe.cpp';probe.write_text('#include <chrono>\n'+s)
e=next(e for e in json.loads((root/'build/cpp26/compile_commands.json').read_text()) if e['file'].endswith('/sv_commands.cpp'))
cmd=e['command'].rsplit(' -- ',1)[0]+' -- '+str(probe)
(out/'compile-owner-probe.cmd').write_text('@echo off\ncall "C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul\ncd /d "'+e['directory']+'"\n'+cmd+'\n')
print(probe)
