"""Generate extracted-source teleport differential and timing fixtures."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
def extract(s,signature):
 a=s.index(signature);i=s.index('{',a)+1;depth=1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
old=subprocess.check_output(['git','show','663e646:src/p_teleport.cpp'],cwd=root,text=True)
new=(root/'src/p_teleport.cpp').read_text()
old=extract(old,'static AActor *SelectTeleDest');new=extract(new,'static AActor *SelectTeleDest')
marker='\n\tif (tag != 0)'
assert old.split(marker)[0]==new.split(marker)[0], 'TID/RNG/compatibility path changed'
code=r'''#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <random>
#include <algorithm>
#include <chrono>
#include <iostream>
struct sector_t {int tag,firsttag,nexttag;};static sector_t storage[64],*sectors=storage;static int numsectors=64;
struct AActor {sector_t*Sector;bool teleport;};static std::vector<AActor> actors;static unsigned long long visits=0;
constexpr int NAME_TeleportDest=1;
template<class T>struct TThinkerIterator {size_t i=0;TThinkerIterator(int){}T*Next(){while(i<actors.size()){++visits;auto*p=&actors[i++];if(p->teleport)return p;}return nullptr;}};
void tags(){for(int i=numsectors;--i>=0;)sectors[i].firsttag=-1;for(int i=numsectors;--i>=0;){int j=(unsigned)sectors[i].tag%(unsigned)numsectors;sectors[i].nexttag=sectors[j].firsttag;sectors[j].firsttag=i;}}
'''+extract((root/'src/p_spec.cpp').read_text(),'int P_FindSectorFromTag')+'\n'
for name,s in [('Old',old),('New',new)]:code+='AActor* Select'+name+'(int tag){AActor*searcher;'+marker+s.split(marker,1)[1]+'\n'
code+=r'''int main(){storage[0].tag=7;tags();actors={{nullptr,true}};assert(SelectOld(7)==nullptr);assert(SelectNew(7)==nullptr);std::mt19937 r(12345);unsigned cases=0;
for(int trial=0;trial<2000;++trial){for(auto&s:storage)s.tag=int(r()%8)-2;tags();actors.clear();actors.push_back({nullptr,true});for(unsigned i=0,n=r()%400;i<n;++i)actors.push_back({sectors+r()%64,r()%7==0});for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}if(!actors.empty()){actors.front().Sector=sectors;actors.back().teleport=!actors.back().teleport;std::reverse(actors.begin(),actors.end());for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}}}
std::cout<<cases<<" teleport differential cases; unchanged TID/RNG prefix\n";
for(int tagged:{1,8,50}){for(auto&s:storage)s.tag=0;for(int i=0;i<tagged;++i)storage[i].tag=7;tags();actors.assign(10000,{sectors,false});actors.back()={sectors+tagged-1,true};
for(int repeat=0;repeat<3;++repeat)for(int pass=0;pass<2;++pass){int candidate=pass^(repeat&1);auto fn=candidate?SelectNew:SelectOld;visits=0;auto begin=std::chrono::steady_clock::now();for(int n=0;n<1000;++n)assert(fn(7)==&actors.back());auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();std::cout<<"teleport tagged="<<tagged<<" candidate="<<candidate<<" ns_per_query="<<ns/1000<<" visits_per_query="<<visits/1000<<"\n";}}
}
'''
out=root/'build/tests/shared-teleport-test.cpp';out.parent.mkdir(exist_ok=True);out.write_text(code);print(out)
