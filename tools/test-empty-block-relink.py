"""Compare in-place movement to production unlink/link in an empty static block."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
out = root / 'build/tests/empty-block'
out.mkdir(parents=True, exist_ok=True)
parser = argparse.ArgumentParser()
parser.add_argument('--asan', action='store_true')
args = parser.parse_args()


def part(path, start, end='\n}'):
    text = (root / 'src' / path).read_text('latin1')
    at = text.index(start)
    return text[at:text.index(end, at)] + ('\n}' if end == '\n}' else '')


code = r'''
#include <vector>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <random>
using fixed_t = int;
constexpr int MAPBLOCKSHIFT = 7, MF_NOSECTOR = 1, MF_NOBLOCKMAP = 2;
int bmaporgx, bmaporgy, bmapwidth=2, bmapheight=2, bmapnegx=-257, bmapnegy=-257;
int validcount, po_NumPolyobjs, blockmap[4]={0,2,4,6}, blockmaplump[]={0,-1,0,-1,0,-1,0,-1};
int nodes, gamenodes, numnodes, numgamenodes;
struct AActor;
struct line_t;
struct sector_t { AActor *thinglist; } sec;
struct subsector_t { sector_t *sector; } leaf{&sec}, render{&sec};
auto gamesubsectors=&leaf, subsectors=&leaf;
subsector_t *R_PointInSubsector(int,int) {return subsectors;}
struct msecnode_t { AActor *m_thing; sector_t *m_sector; msecnode_t *m_tnext; };
msecnode_t *sector_list;
#define Printf(...) abort()
using std::max;
using std::min;
#define MAX max
#define MIN min
enum {BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT, FIXED_MAX=2147483647, FIXED_MIN=-2147483647};
''' + part('m_bbox.h','class FBoundingBox','\n#endif') + part('p_local.h','inline int GetSafeBlockX(int','// MAXRADIUS') + part('actor.h','struct FBlockNode\n{') + r''';
FBlockNode *blocklinks[4];
struct AActor {
    int x=48, y=48, radius=5, flags=0;
    sector_t *Sector;
    subsector_t *subsector;
    AActor **sprev, *snext;
    FBlockNode *BlockNode;
    msecnode_t *touching_sectorlist, touch;
    void UnlinkFromWorld();
    void LinkToWorld() {abort();}
    void LinkToWorld(sector_t *);
};
// In a line-free block with one matching sector node the only observable
// effect of rechecking touched sectors is the new visit stamp.
void P_CreateSecNodeList(AActor *a,int,int) {
    ++validcount;
    assert(sector_list == &a->touch && a->Sector == sector_list->m_sector);
}
''' + part('collision_grid.h','namespace CollisionCandidates','namespace CollisionGrid') + r'''
namespace CollisionCandidates { Bucket *actors = new Bucket[4]; }
''' + part('p_maputl.cpp','FBlockNode *FBlockNode::FreeBlocks','// BLOCK MAP ITERATORS') + part('p_maputl.cpp','void AActor::UnlinkFromWorld') + part('p_maputl.cpp','void AActor::LinkToWorld (sector_t *sec)') + part('p_map.cpp','static inline void MoveToSectorHead') + part('p_map.cpp','static bool RelinkInEmptyBlock') + r'''
int main() {
    AActor a[64]{};
    std::vector<AActor *> order;
    for (auto &v:a) {
        v.touch={&v,&sec,nullptr};
        sector_list=&v.touch;
        v.LinkToWorld(&sec);
        order.insert(order.begin(),&v);
    }
    std::mt19937 r(678);
    auto check=[&] {
        auto **s=&sec.thinglist;
        auto **b=&blocklinks[0];
        for(auto *t:order) {
            assert(*s==t && t->sprev==s && *b==t->BlockNode && (*b)->PrevActor==b);
            assert(t->touching_sectorlist==&t->touch && t->Sector==&sec);
            assert(CollisionCandidates::actors[0][(*b)->candidateIndex].node==*b);
            s=&t->snext;
            b=&(*b)->NextActor;
        }
        assert(!*s && !*b && !sector_list);
    };
    int before=validcount;
    for(int i=0;i<50000;++i) {
        auto *t=&a[r()%64];
        subsectors=(i&2)?&render:&leaf;
        auto *old=t->BlockNode;
        if(i&1) {
            po_NumPolyobjs=1;
            assert(!RelinkInEmptyBlock(t,48,48,&leaf));
            po_NumPolyobjs=0;
            blockmap[0]=7; // Malformed list with no dummy, last word is -1.
            assert(!RelinkInEmptyBlock(t,48,48,&leaf));
            blockmap[0]=0;
            blockmaplump[1]=1;
            assert(!RelinkInEmptyBlock(t,48,48,&leaf));
            blockmaplump[1]=-1;
            assert(!RelinkInEmptyBlock(t,127,48,&leaf));
            assert(!RelinkInEmptyBlock(t,150,48,&leaf));
            check();
            assert(RelinkInEmptyBlock(t,48,48,&leaf));
        } else {
            t->UnlinkFromWorld();
            t->LinkToWorld(&sec);
        }
        assert(t->BlockNode==old && t->subsector==subsectors && validcount==before+i+1);
        order.erase(std::find(order.begin(),order.end(),t));
        order.insert(order.begin(),t);
        check();
    }
    AActor debris{};
    debris.flags=MF_NOBLOCKMAP;
    debris.touch={&debris,&sec,nullptr};
    sector_list=&debris.touch;
    debris.LinkToWorld(&sec);
    auto *head=blocklinks[0];
    assert(RelinkInEmptyBlock(&debris,48,48,&leaf));
    assert(!debris.BlockNode && head==blocklinks[0] && sec.thinglist==&debris);
    debris.UnlinkFromWorld();
    sector_list=nullptr;
    check();
    puts("50000 mixed relinks and 125000 fallbacks matched");
    // Synthetic cost of the eligible case only, excluding BSP traversal.
    for(int pass=0;pass<4;++pass) {
        auto start=std::chrono::steady_clock::now();
        for(int i=0;i<1000000;++i) {
            auto *t=&a[i%64];
            if(pass==1||pass==2) {assert(RelinkInEmptyBlock(t,48,48,&leaf));}
            else {t->UnlinkFromWorld();t->LinkToWorld(&sec);}
        }
        printf("%s %.3f ms\n",pass==1||pass==2?"fast":"base",
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    }
}
'''
(out / 'relink.cpp').write_text(code, encoding='latin1')
flags = ['/fsanitize=address', '/Zi'] if args.asan else []
subprocess.run(['clang-cl', '/O2', '/std:c++latest', '/EHsc', '/nologo', *flags, 'relink.cpp'], cwd=out, check=True)
subprocess.run([out / 'relink.exe'], cwd=out, check=True)
