"""Generate a differential fixture from production ACS local-variable storage paths."""
from pathlib import Path
import subprocess,re
root=Path(__file__).resolve().parents[1]
old=subprocess.check_output(['git','show','2902016:src/p_acs.cpp'],cwd=root,text=True)
new=(root/'src/p_acs.cpp').read_text();header=(root/'src/p_acs.h').read_text()
size=int(re.search(r'#define LOCAL_SIZE\s+(\d+)',header)[1])
def snippets(source):
 c=source[source.index('DLevelScript::DLevelScript (AActor *who'):]
 c=c[c.index('\tnumlocalvars ='):c.index('\tpc = module')]
 d=source[source.index('DLevelScript::~DLevelScript ()'):source.index('void DLevelScript::Unlink')]
 d=d[d.index('{')+1:d.rindex('}')]
 s=source[source.index('void DLevelScript::Serialize ('):];s=s[s.index('\tif (arc.IsLoading())'):s.index('\n\tif (arc.IsStoring ())')]
 return c,d,s
code=r'''#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <memory>
#include <algorithm>
#include <iostream>
using SDWORD=int32_t;using DWORD=uint32_t;
template<class T>T MIN(T a,T b){return std::min(a,b);}
struct Code {int VarCount,ArgCount;};
struct Archive {bool loading;std::vector<int32_t> bytes;size_t offset=0;bool IsLoading(){return loading;}Archive &operator<<(int32_t& v){if(loading)v=bytes.at(offset++);else bytes.push_back(v);return *this;}};
'''+f'constexpr int LOCAL_SIZE={size};\n'
for name,source in [('Old',old),('New',new)]:
 c,d,s=snippets(source)
 code+=f'''struct {name} {{
 SDWORD *localvars=nullptr;SDWORD inlineLocalVars[LOCAL_SIZE];int numlocalvars=0;
 {name}()=default;
 {name}(const Code *code,const int *args,int argcount){{{c}}}
 ~{name}(){{{d}}}
 void Serialize(Archive &arc){{DWORD i;{s}}}
}};
'''
code+=r'''int main(){unsigned cases=0;int args[]{4,8,15,16,23,42};
for(int n:{0,1,3,19,20,21,64,256,4096})for(int argc=0;argc<=6;++argc){
 Code c{n,std::min(n,6)};Old a(&c,args,argc);New b(&c,args,argc);
 assert((b.localvars==b.inlineLocalVars)==(n<=LOCAL_SIZE));
 for(int i=0;i<n;++i){assert(a.localvars[i]==b.localvars[i]);a.localvars[i]=b.localvars[i]=i*37-15;}
 New nested(&c,args,argc);assert(!n||nested.localvars!=b.localvars);
 Archive oa{false},nb{false};a.Serialize(oa);b.Serialize(nb);assert(oa.bytes==nb.bytes);
 Old ra;New rb;ra.numlocalvars=rb.numlocalvars=n;Archive oldLoad{true,oa.bytes},newLoad{true,oa.bytes};ra.Serialize(oldLoad);rb.Serialize(newLoad);
 assert((rb.localvars==rb.inlineLocalVars)==(n<=LOCAL_SIZE));
 for(int i=0;i<n;++i)assert(ra.localvars[i]==rb.localvars[i]);
 ++cases;
}
std::cout<<cases<<" ACS local-storage construction/restore/nesting differential cases passed\n";}
'''
output=root/'build/tests/acs-local-storage-test.cpp';output.parent.mkdir(exist_ok=True);output.write_text(code)
print(output)
