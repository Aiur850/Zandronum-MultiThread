"""Extract old/new ACS dispatch bodies for an order/flag differential harness."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
current = (root / 'src/p_acs.cpp').read_text()
baseline = subprocess.check_output(
    ['git', 'show', 'f1961e8:src/p_acs.cpp'], cwd=root, text=True)


def body(source):
    start = source.index('void FBehavior::StartTypedScripts (')
    end = source.index('// [BC] These next two functions', start)
    return source[start:end]


index_start = current.index('\t// Preserve the final script order')
index_end = current.index('\n\tif (Format == ACS_Old)', index_start)
index_body = current[index_start:index_end]
index_body = (index_body[:index_body.index('const int number')] +
              index_body[index_body.index('if (Scripts[i].Type == SCRIPT_Event)'):])
index_body = index_body[:index_body.index('if (EventScripts.Size())')]
prefix = r'''
#include <cassert>
#include <vector>
#include <random>
#include <iostream>
using WORD = unsigned short;
constexpr int SCRIPT_Event=16, SCRIPT_Kill=17, SCRIPT_Unloading=13, NETSTATE_SERVER=2, ACS_ALWAYS=1;
struct AActor {};
struct ScriptPtr { int Number, Type, Flags; };
template<class T> struct Array : std::vector<T> {
    int Size() const { return int(this->size()); }
    void Push(T value) { this->push_back(value); }
};
struct FBehavior {
    std::vector<ScriptPtr> storage;
    ScriptPtr* Scripts;
    int NumScripts;
    Array<int> EventScripts, KillScripts;
    FBehavior(std::vector<ScriptPtr> values) : storage(values), Scripts(storage.data()), NumScripts(int(storage.size())) {
        int i;
INDEX_BODY
    }
    void Old(WORD,AActor*,bool,int,bool,bool,int,int);
    void New(WORD,AActor*,bool,int,bool,bool,int,int);
};
std::vector<std::vector<int>> trace;
int networkState, action;
bool compatibility, candidate, nested;
FBehavior* active;
bool ACS_IsScriptClientSide(const ScriptPtr* ptr) {
    return (ptr->Flags & 2) || (compatibility && (ptr->Flags & 1));
}
int NETWORK_GetState() { return networkState; }
void dispatch(WORD type, bool onlyClient, bool runNow=true, bool always=true) {
    if(candidate) active->New(type,nullptr,always,11,runNow,onlyClient,22,33);
    else active->Old(type,nullptr,always,11,runNow,onlyClient,22,33);
}
struct DLevelScript {
    void RunScript() {
        trace.push_back({2});
        if(action==1) compatibility=!compatibility;
        if(action==2) networkState=networkState==NETSTATE_SERVER?0:NETSTATE_SERVER;
        if(action==3 && !nested) {
            nested=true;
            dispatch(SCRIPT_Event,false);
            nested=false;
        }
    }
} running;
DLevelScript* P_GetScriptGoing(AActor*,void*,int number,const ScriptPtr* ptr,FBehavior* module,int* args,int count,int flags) {
    trace.push_back({1, number, int(ptr-module->Scripts), args[0],args[1],args[2],count,flags});
    return &running;
}
void SERVERCOMMANDS_ACSScriptExecute(int number,AActor*,int,int,int,int* args,int count,bool always) {
    trace.push_back({3,number,args[0],args[1],args[2],count,int(always)});
}
'''.replace('INDEX_BODY', index_body)
suffix = r'''
int main() {
    std::mt19937 rng(12345);
    unsigned cases=0;
    for(int sample=0;sample<100;++sample) {
        std::vector<ScriptPtr> scripts;
        for(int i=0;i<sample;++i)
            scripts.push_back({int(rng()%20)-10,int(rng()%18),int(rng()%4)});
        FBehavior module(scripts);
        active=&module;
        for(int type: {0,1,13,16,17,65535})
        for(int flags=0;flags<32;++flags)
        for(action=0;action<4;++action) {
            std::vector<std::vector<int>> expected;
            for(int mode=0;mode<2;++mode) {
                candidate=mode;
                compatibility=flags&1;
                networkState=(flags&2)?NETSTATE_SERVER:0;
                nested=false;
                trace.clear();
                dispatch(WORD(type),flags&4,flags&8,flags&16);
                if(!mode) expected=trace;
                else assert(expected==trace);
            }
            ++cases;
        }
    }
    std::cout << cases << " dispatch cases passed: order, duplicates, empty tables, live flags, server routing, nested events.\n";
}
'''
output = prefix + body(baseline).replace('FBehavior::StartTypedScripts', 'FBehavior::Old')
output += body(current).replace('FBehavior::StartTypedScripts', 'FBehavior::New') + suffix
(root / 'build/event-dispatch-test.cpp').write_text(output)
