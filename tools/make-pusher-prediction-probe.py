"""Generate a temporary client prediction audit translation unit; never ship its executable.
Compile using cl_pred.cpp flags from compile_commands.json, substitute its object only
in a diagnostic link. The audit compares original/guarded pointer sequences and
quits after 350 prediction steps. Force a normal cl_pred.cpp rebuild afterward.
"""
from pathlib import Path
import json
root=Path(__file__).resolve().parents[1];d=root/'build/tests';d.mkdir(exist_ok=True)
s=(root/'src/cl_pred.cpp').read_text();s='#include <chrono>\n#include <vector>\n'+s
probe=r'''
        static unsigned checks = 0;
        static double oldNs = 0, newNs = 0;
        static unsigned observed = 0;
        std::vector<DPusher*> reference, candidate;
        const auto before = std::chrono::steady_clock::now();
        TThinkerIterator<DPusher> all;
        while (auto *p = all.Next()) reference.push_back(p);
        const auto middle = std::chrono::steady_clock::now();
        if (DPusher::HasPushers()) {
            TThinkerIterator<DPusher> limited;
            while (auto *p = limited.Next()) candidate.push_back(p);
        }
        const auto after = std::chrono::steady_clock::now();
        if(reference != candidate) I_FatalError("PUSHERCHECK mismatch");
        oldNs += std::chrono::duration<double,std::nano>(middle-before).count();
        newNs += std::chrono::duration<double,std::nano>(after-middle).count();
        observed += unsigned(reference.size());
        if (++checks == 350) {
            Printf("PUSHERCHECK checks=%u matched=1 pushers=%u old_us=%.6f new_us=%.6f\n",checks,observed,oldNs/checks/1000,newNs/checks/1000);
            AddCommandString("quit");
        }
'''
needle='\t\t// Destroyed pushers remain counted until GC, conservatively keeping the scan.'
assert s.count(needle)==1;s=s.replace(needle,probe+'\n'+needle)
p=d/'cl_pred_probe.cpp';p.write_text(s)
print(p)
