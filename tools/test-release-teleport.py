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
thinkers=(root/'src/dthinker.cpp').read_text()
collect=extract(thinkers,'void DThinker::CollectTeleportDests')
remove=extract(thinkers,'void DThinker::Remove()')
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
static unsigned long long visits=0;
constexpr int NAME_TeleportDest=1, STAT_FIRST_THINKING=1, MAX_STATNUM=4, OF_Sentinel=1;
struct PClass {static const PClass* FindClass(int){static PClass type;return &type;}};
template<class T>struct TArray:std::vector<T> {
    void Push(T v){this->push_back(v);}
    unsigned Size()const{return unsigned(this->size());}
};
struct AActor;
struct DThinker {
    DThinker *NextThinker=nullptr,*PrevThinker=nullptr;
    unsigned ObjectFlags=0;
    bool teleport=false;
    const PClass *PeekClass() const{return nullptr;}
    bool IsKindOf(const PClass*)const{++visits;return teleport;}
    static void CollectTeleportDests(TArray<AActor*>&);
    void Remove();
};
struct AActor:DThinker {
    sector_t *Sector;
    AActor(sector_t *s,bool dest):Sector(s){teleport=dest;}
};
// This fixture does not run the particle pass.
static constexpr bool EffectScanRequired=true;
static const PClass *FreshCheckType;
static DThinker *CheckedThrough[MAX_STATNUM+1];
static TArray<AActor *> EffectActors;
static std::vector<AActor> actors;
struct FThinkerList {
    DThinker head,*Sentinel=&head;
    FThinkerList(){head.ObjectFlags=OF_Sentinel;head.NextThinker=head.PrevThinker=&head;}
    DThinker *GetHead(){return head.NextThinker==Sentinel?nullptr:head.NextThinker;}
    void append(DThinker *it){
        it->PrevThinker=head.PrevThinker;
        it->NextThinker=Sentinel;
        head.PrevThinker->NextThinker=it;
        head.PrevThinker=it;
    }
};
static FThinkerList Thinkers[MAX_STATNUM+1],FreshThinkers[MAX_STATNUM+1];
static std::vector<AActor*> TeleportDests[MAX_STATNUM+1];
static const PClass *TeleportDestType;
// This fixture never calls ACS ThingCount.
constexpr bool HaveActorMatches=false;
struct ActorMatches { const PClass *type; };
ActorMatches &MatchesFor(const PClass *){static ActorMatches entry;return entry;}
static DThinker *NextToThink,*NextToPrefetch;
namespace GC {void WriteBarrier(DThinker*,DThinker*){}}
// Split the reference order across both lists at each stat number.
void linkActors(bool split=true){
    TeleportDestType=nullptr; // New level
    for(size_t i=0;i<actors.size();++i){
        size_t group=split?i*(2*MAX_STATNUM)/actors.size():0;
        (group%2?FreshThinkers:Thinkers)[1+group/2].append(&actors[i]);
    }
}
void unlinkActors(){
    for(auto& a:actors)a.Remove();
    TArray<AActor*> remaining;
    DThinker::CollectTeleportDests(remaining);
    assert(remaining.empty());
}

template<class T>struct TThinkerIterator {size_t i=0;TThinkerIterator(int){}T*Next(){while(i<actors.size()){++visits;auto*p=&actors[i++];if(p->teleport)return p;}return nullptr;}};
struct Tags {bool SectorHasTag(sector_t*s,int tag){if(!s)return false;return std::find(s->tags.begin(),s->tags.end(),tag)!=s->tags.end();}}tagManager;
struct FSectorTagIterator {int tag;size_t i=0;FSectorTagIterator(int t):tag(t){}int Next(){while(i<order.size()){int n=order[i++];if(tagManager.SectorHasTag(sectors+n,tag))return n;}return -1;}};
template<class K,class V>struct TMap {std::map<K,V> m;V*CheckKey(K k){auto i=m.find(k);return i==m.end()?nullptr:&i->second;}V&operator[](K k){return m[k];}};
'''
code+=collect+'\n'+remove+'\n'
for name,s in [('Old',old),('New',new)]:code+='AActor* Select'+name+'(int tag){AActor*searcher;'+marker+s.split(marker,1)[1]+'\n'
code+=r'''int main(){std::mt19937 r(12345);unsigned cases=0;
for(int trial=0;trial<3000;++trial){order.clear();for(int i=0;i<64;++i){order.push_back(i);storage[i].tags={int(r()%8)-2,int(r()%8)-2};}if(trial&1)std::shuffle(order.begin(),order.end(),r);actors.clear();actors.push_back({nullptr,true});for(unsigned i=0,n=r()%400;i<n;++i)actors.push_back({sectors+r()%64,r()%7==0});linkActors();for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}actors.front().Sector=sectors;
for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}
unlinkActors();actors.back().teleport=!actors.back().teleport;std::reverse(actors.begin(),actors.end());linkActors();for(int t=-3;t<10;++t){assert(SelectOld(t)==SelectNew(t));++cases;}unlinkActors();}
std::cout<<cases<<" release teleport differential cases; unchanged TID/RNG prefix\n";
for(int tagged:{1,8,50}){order.clear();for(int i=0;i<64;++i){order.push_back(i);storage[i].tags.clear();}for(int i=0;i<tagged;++i)storage[i].tags={7};actors.assign(10000,{sectors,false});actors.back()={sectors+tagged-1,true};linkActors(false);
for(int repeat=0;repeat<3;++repeat)for(int pass=0;pass<2;++pass){int candidate=pass^(repeat&1);auto fn=candidate?SelectNew:SelectOld;visits=0;auto begin=std::chrono::steady_clock::now();for(int n=0;n<1000;++n)assert(fn(7)==&actors.back());auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();std::cout<<"teleport tagged="<<tagged<<" candidate="<<candidate<<" ns_per_query="<<ns/1000<<" visits_per_query="<<visits/1000<<"\n";}unlinkActors();}
}'''
out=root/'build/tests/release-teleport-test.cpp';out.parent.mkdir(parents=True,exist_ok=True);out.write_text(code);print(out)
