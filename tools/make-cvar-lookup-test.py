"""Extract production CVAR lifecycle/lookup code for differential tests and timing."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
source = (root / 'src/c_cvars.cpp').read_text()
baseline = subprocess.check_output(['git', 'show', 'a3fb210:src/c_cvars.cpp'], cwd=root).decode()


def function(text, signature):
    begin = text.index(signature)
    start = text.index('{', begin)
    depth = 1
    end = start + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[begin:end] + '\n'


code = r'''
#include <algorithm>
#include <barrier>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#define stricmp _stricmp
#else
#include <strings.h>
#define stricmp strcasecmp
#endif
#define BUILD_ID 0
#define BUILD_RELEASE 1
using DWORD = unsigned;
constexpr unsigned CVAR_AUTO=1, CVAR_ISDEFAULT=2;
enum ECVarType { CVAR_Int };
struct UCVarValue { int Int; };
struct FBaseCVar {
    char *Name;
    unsigned Flags;
    FBaseCVar *m_Next;
    void (*m_Callback)(FBaseCVar &);
    int Value=0;
    FBaseCVar(const char *, DWORD=0, void (*)(FBaseCVar &)=nullptr);
    ~FBaseCVar();
    const char *GetName() const { return Name; }
    UCVarValue GetFavoriteRep(ECVarType *t) { *t=CVAR_Int; return {Value}; }
    void ForceSet(UCVarValue v, ECVarType) { Value=v.Int; }
};
void C_AddTabCommand(const char *) {}
void C_RemoveTabCommand(const char *) {}
char *copystring(const char *s) { auto p=new char[strlen(s)+1]; strcpy(p,s); return p; }
FBaseCVar *CVars=nullptr;
FBaseCVar *FindCVar(const char *, FBaseCVar **);
'''
begin = source.index('static uint64_t CVarLookupRevision')
end = source.index('int cvar_defflags;', begin)
code += source[begin:end]
for sig in ['FBaseCVar::FBaseCVar (const char *var_name', 'FBaseCVar::~FBaseCVar ()',
            'FBaseCVar *FindCVar (const char *var_name']:
    code += function(source, sig)
code += 'namespace reference {\n' + function(baseline, 'FBaseCVar *FindCVar (const char *var_name') + '}\n'
code += r'''
FBaseCVar startupVariable("startup_variable");
void check(const char *name) {
    auto expected=reference::FindCVar(name,nullptr);
    assert(FindCVar(name,nullptr)==expected);
    assert(FindCVar(name,nullptr)==expected);
    FBaseCVar *a=reinterpret_cast<FBaseCVar *>(1), *b=a;
    assert(FindCVar(name,&a)==reference::FindCVar(name,&b));
    assert(a==b);
}
int main() {
    check("STARTUP_VARIABLE");
    check(nullptr); check(""); check("missing");
    auto dynamic=new FBaseCVar("changing");
    check("CHANGING"); dynamic->Value=91;
    assert(FindCVar("changing",nullptr)->Value==91);
    delete dynamic; check("changing");
    dynamic=new FBaseCVar("CHANGING"); check("changing");
    delete dynamic;
    std::string longName(4096,'x');
    { FBaseCVar longVar(longName.c_str()); check(longName.c_str()); }
    { FBaseCVar unnamed(nullptr); check(nullptr); }
    const char *hot[]={"sv_BYOCNuzlocke_enable","sv_BYOCSharedLives_enable",
        "sv_BYOCBreakthrough_enable","sv_BYOCForceRandomClass_enable"};
    std::vector<FBaseCVar *> vars;
    for (auto s:hot) vars.push_back(new FBaseCVar(s));
    for(int i=0;i<2048;++i) vars.push_back(new FBaseCVar(("variable_"+std::to_string(i)).c_str()));
    for(auto v:vars) {
        check(v->Name);
        std::string upper=v->Name;
        for(auto &ch:upper) if(ch>='a'&&ch<='z') ch-='a'-'A';
        check(upper.c_str());
    }
    check("missing"); check("");
    // Keep readers alive across a synchronized delete/recreate to exercise TLS invalidation.
    auto changing=new FBaseCVar("thread_check");
    std::barrier sync(5);
    std::vector<std::thread> readers;
    for(int t=0;t<4;++t) readers.emplace_back([&] {
        for(int phase=0;phase<3;++phase) {
            sync.arrive_and_wait();
            for(int i=0;i<10000;++i) { check(hot[i%4]); check("thread_check"); }
            sync.arrive_and_wait();
        }
    });
    for(int phase=0;phase<3;++phase) {
        if(phase==1) { delete changing; changing=nullptr; }
        if(phase==2) changing=new FBaseCVar("THREAD_CHECK");
        sync.arrive_and_wait(); sync.arrive_and_wait();
    }
    for(auto &r:readers) r.join();
    delete changing;
    using Lookup=FBaseCVar *(*)(const char *, FBaseCVar **);
    for(int run=0;run<3;++run) {
        for(int mode=0;mode<2;++mode) {
            Lookup lookup=mode?FindCVar:reference::FindCVar;
            uintptr_t sum=0;
            auto start=std::chrono::steady_clock::now();
            for(int i=0;i<100000;++i) sum^=reinterpret_cast<uintptr_t>(lookup(hot[i%4],nullptr));
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            printf("{\"run\":%d,\"cached\":%s,\"lookups\":100000,\"ms\":%.6f,\"checksum\":%llu}\n",
                run,mode?"true":"false",ms,(unsigned long long)sum);
        }
    }
    for(auto v:vars) { delete v; check("missing"); }
    assert(CVars==&startupVariable);
    puts("CVAR differential and concurrent-reader checks passed");
}
'''
(root / 'build/cvar-lookup-test.cpp').write_text(code)
