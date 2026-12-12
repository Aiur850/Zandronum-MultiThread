"""Compare the production pre-callback actor collision filters with the baseline."""
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
def prefix(text,name):
    begin=text.index('bool PIT_CheckThing(AActor *thing, FCheckPosition &tm)')
    end=text.index('\ttm.thing->BlockingMobj = thing;',begin)
    return text[begin:end].replace('PIT_CheckThing(',name+'(',1)+'\treturn false;\n}\n'

old=subprocess.check_output(['git','show','9553726:src/p_map.cpp'],cwd=root).decode()
new=(root/'src/p_map.cpp').read_text()
# The iterator now performs the pure eligibility test before invoking
# the part that calls P_CheckUnblock and GetSpecies.
assert 'PIT_MayTouch(th, tm) && !PIT_CheckThing(th, tm)' in new
start=new.index('static inline bool PIT_MayTouch(')
may_touch=new[start:new.index('\n}',start)+2]
code=r'''
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <random>
#include <vector>
using fixed_t=int;
constexpr int MF_SOLID=1,MF_SPECIAL=2,MF_SHOOTABLE=4;
constexpr int MF6_TOUCHY=1,MF6_THRUSPECIES=2,MF2_THRUACTORS=1;
std::vector<int> callbacks;
struct AActor {
 int x,y,radius,flags,flags2,flags6,species;
 int GetSpecies(){callbacks.push_back(species);return species;}
};
struct FCheckPosition {AActor *thing;int x,y;};
bool P_CheckUnblock(AActor *a,AActor *b) {
 callbacks.push_back(-1);return a->species==99 && b->species==99;
}
'''+prefix(old,'OriginalFilter')+may_touch+'\n'+prefix(new,'ContactFilter')+r'''
bool CurrentFilter(AActor *thing, FCheckPosition &tm) {
 return !PIT_MayTouch(thing,tm) || ContactFilter(thing,tm);
}
int main() {
 std::mt19937 random(12345);
 for(int i=0;i<200000;++i) {
  auto actor=[&] {
   return AActor{int(random()%1000000)-500000,int(random()%1000000)-500000,
       int(random()%128)*65536,int(random()%8),int(random()%2),int(random()%4),int(random()%100)};
  };
  auto mover=actor(),other=actor();
  FCheckPosition tm{&mover,int(random()%1000000)-500000,int(random()%1000000)-500000};
  AActor *candidate=i%3 ? &other : &mover;
  callbacks.clear();bool expected=OriginalFilter(candidate,tm);auto effects=callbacks;
  callbacks.clear();bool actual=CurrentFilter(candidate,tm);
  assert(actual==expected && callbacks==effects);
 }
 puts("PASS: 200000 original/current collision filters and callback sequences");
}
'''
target=root/'build/tests/collision_filter_test.cpp'
target.parent.mkdir(parents=True,exist_ok=True)
target.write_text(code)
