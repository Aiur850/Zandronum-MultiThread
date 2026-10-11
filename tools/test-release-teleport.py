from pathlib import Path
import subprocess
import argparse
parser=argparse.ArgumentParser(description='Generate an extracted-source teleport comparison against an upstream release.')
parser.add_argument('--reference', type=Path, required=True, help='Upstream p_teleport.cpp from the target release')
args=parser.parse_args()
root=Path(__file__).resolve().parent.parent
def extract(s,signature):
 a=s.index(signature);i=s.index('{',a)+1;depth=1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
old=extract(args.reference.read_text(),'static AActor *SelectTeleDest')
new=extract((root/'src/p_teleport.cpp').read_text(),'static AActor *SelectTeleDest')
marker='\n\tif (tag != 0)'
assert old.split(marker)[0]==new.split(marker)[0], 'TID/RNG path differs from release'
code=r'''#include <cassert>
#include <vector>
#include <map>
#include <random>
#include <algorithm>
#include <chrono>
#include <iostream>
struct sector_t {std::vector<int> tags;};static sector_t storage[64],*sectors=storage;static int numsectors=64;
static std::vector<int> order;
struct AActor {sector_t*Sector;bool teleport;};static std::vector<AActor> actors;static unsigned long long visits=0;
constexpr int NAME_TeleportDest=1;
template<class T>struct TThinkerIterator {size_t i=0;TThinkerIterator(int){}T*Next(){while(i<actors.size()){++visits;auto*p=&actors[i++];if(p->teleport)return p;}return nullptr;}};
struct Tags {bool SectorHasTag(sector_t*s,int tag){if(!s)return false;return std::find(s->tags.begin(),s->tags.end(),tag)!=s->tags.end();}}tagManager;
struct FSectorTagIterator {int tag;size_t i=0;FSectorTagIterator(int t):tag(t){}int Next(){while(i<order.size()){int n=order[i++];if(tagManager.SectorHasTag(sectors+n,tag))return n;}return -1;}};
template<class K,class V>struct TMap {std::map<K,V> m;V*CheckKey(K k){auto i=m.find(k);return i==m.end()?nullptr:&i->second;}V&operator[](K k){return m[k];}};
'''
for name,s in [('Old',old),('New',new)]:code+='AActor* Select'+name+'(int tag){AActor*searcher;'+marker+s.split(marker,1)[1]+'\n'
code+=r'''int main(){std::mt19937 r(12345);unsigned cases=0;
for(int trial=0;trial<3000;++trial){order.clear();for(int i=0;i<64;++i){order.push_back(i);storage[i].tags={int(r()%8)-2,int(r()%8)-2};}if(trial&1)std::shuffle(order.begin(),order.end(),r);actors.clear();actors.push_back({nullptr,true});for(unsigned i=0,n=r()%400;i<n;++i)actors.push_back({sectors+r()%64,r()%7==0});for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}actors.front().Sector=sectors;actors.back().teleport=!actors.back().teleport;std::reverse(actors.begin(),actors.end());for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}}
std::cout<<cases<<" release teleport differential cases; unchanged TID/RNG prefix\n";
for(int tagged:{1,8,50}){order.clear();for(int i=0;i<64;++i){order.push_back(i);storage[i].tags.clear();}for(int i=0;i<tagged;++i)storage[i].tags={7};actors.assign(10000,{sectors,false});actors.back()={sectors+tagged-1,true};
for(int repeat=0;repeat<3;++repeat)for(int pass=0;pass<2;++pass){int candidate=pass^(repeat&1);auto fn=candidate?SelectNew:SelectOld;visits=0;auto begin=std::chrono::steady_clock::now();for(int n=0;n<1000;++n)assert(fn(7)==&actors.back());auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();std::cout<<"teleport tagged="<<tagged<<" candidate="<<candidate<<" ns_per_query="<<ns/1000<<" visits_per_query="<<visits/1000<<"\n";}}
}'''
out=root/'build/tests/release-teleport-test.cpp';out.parent.mkdir(parents=True,exist_ok=True);out.write_text(code);print(out)
