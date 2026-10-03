"""Extract the production pusher lifetime guard into a focused lifecycle fixture."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
s = (root / 'src/p_spec.cpp').read_text()
def function(signature):
    start = s.index(signature)
    brace = s.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (s[end] == '{') - (s[end] == '}')
        end += 1
    return s[start:end]
prefix = r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>
constexpr int FRACBITS = 16;
struct line_t { int dx = 0, dy = 0; };
struct AActor { int x = 0, y = 0; };
int P_AproxDistance(int x, int y) { return std::abs(x) + std::abs(y); }
struct DPusher {
 enum EPusher { p_push, p_pull, p_wind, p_current };
 DPusher(); DPusher(EPusher,line_t*,int,int,AActor*,int); ~DPusher();
 static bool HasPushers();
 line_t *m_pLine; AActor *m_Source;
 int m_Angle,m_Type,m_Xmag,m_Ymag,m_Magnitude,m_Radius,m_X,m_Y,m_Affectee;
 void ChangeValues(int magnitude,int angle) { m_Magnitude=magnitude; m_Xmag=magnitude; m_Ymag=angle; }
};
static unsigned PusherCount = 0;
'''
code = '\n'.join(function(x) for x in ['bool DPusher::HasPushers ()', 'DPusher::~DPusher ()', 'DPusher::DPusher ()', 'DPusher::DPusher (DPusher::EPusher'])
suffix = r'''
int main() {
 assert(!DPusher::HasPushers());
 for(int cycle=0;cycle<1000;++cycle) {
   std::vector<DPusher*> pushers;
   for(int type=0;type<4;++type) {
     pushers.push_back(new DPusher(static_cast<DPusher::EPusher>(type),nullptr,32,0,nullptr,0));
     assert(DPusher::HasPushers());
   }
   // The reflective savegame loader invokes the native default constructor.
   alignas(DPusher) unsigned char memory[sizeof(DPusher)];
   auto *loaded = new(memory) DPusher;
   assert(PusherCount==5);
   // Destroy unlinks a thinker; GC later calls its destructor. Counting it
   // during that interval must conservatively retain the original scan.
   assert(DPusher::HasPushers());
   for(auto *p:pushers) delete p;
   assert(DPusher::HasPushers() && PusherCount==1);
   loaded->~DPusher();
   assert(!DPusher::HasPushers());
 }
 puts("PASS: 1000 pusher lifetime cycles; both constructors, all pusher kinds, reflective construction, conservative deferred deletion");
}
'''
p=root/'build/tests/pusher_lifetime_test.cpp';p.parent.mkdir(parents=True,exist_ok=True);p.write_text(prefix+code+suffix)
print(p)
