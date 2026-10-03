"""Generate a native test using the actual old/new restoration function bodies.
Mocks only channel storage and sound restart/return side effects. Run the generated
C++26 executable to compare ordering and flags, then exercise 200,000 channels.
"""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
def extract(s):
    start=s.index('void S_RestoreEvictedChannel(FSoundChan *chan)')
    return s[start:s.index('\n//====',start)]
old=extract(subprocess.check_output(['git','show','fe1380e:src/s_sound.cpp'],cwd=root,text=True)).replace('S_RestoreEvictedChannel','Reference')
new=extract((root/'src/s_sound.cpp').read_text())
head=r'''
#include <vector>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
template<class T> struct TArray { std::vector<T> a; void Push(T v){a.push_back(v);} unsigned Size()const{return unsigned(a.size());} T& operator[](unsigned i){return a[i];} };
enum {CHAN_EVICTED=1,CHAN_LOOP=2,CHAN_JUSTSTARTED=4,CHAN_FORGETTABLE=8};
struct FSoundChan { FSoundChan* NextChan=nullptr; void* SysChannel=nullptr; unsigned ChanFlags=0,id=0; };
std::vector<FSoundChan> nodes;
std::vector<unsigned> events;
void S_RestartSound(FSoundChan* c){events.push_back(c->id*2);if(c->id%3){c->ChanFlags&=~CHAN_EVICTED;c->SysChannel=c;}if(c->id%5)c->ChanFlags|=CHAN_JUSTSTARTED;if(c->id)c[-1].ChanFlags|=CHAN_EVICTED;}
void S_ReturnChannel(FSoundChan* c){events.push_back(c->id*2+1);c->NextChan=nullptr;c->SysChannel=nullptr;c->ChanFlags=0;}
void setup(unsigned n,unsigned seed){nodes.assign(n,{});events.clear();for(unsigned i=0;i<n;++i){nodes[i].NextChan=i+1<n?&nodes[i+1]:nullptr;nodes[i].id=i;seed=1664525*seed+1013904223;nodes[i].ChanFlags=seed&15;nodes[i].SysChannel=(seed&16)?&nodes[i]:nullptr;}}
std::vector<unsigned> flags(){std::vector<unsigned> r;for(auto& c:nodes)r.push_back(c.ChanFlags|(c.SysChannel?16:0));return r;}
'''
main=r'''
int main(){for(unsigned seed=0;seed<1000;++seed){unsigned n=seed%257;setup(n,seed);Reference(n?nodes.data():nullptr);auto e=events;auto f=flags();setup(n,seed);S_RestoreEvictedChannel(n?nodes.data():nullptr);if(events!=e||flags()!=f)return 1;}setup(200000,42);S_RestoreEvictedChannel(nodes.data());printf("PASS: 1000 old/new order and flag cases; 200000-channel traversal, events=%zu\n",events.size());}
'''
out=root/'build/tests/sound-restore-test.cpp';out.parent.mkdir(exist_ok=True);out.write_text(head+old+new+main);print(out)
