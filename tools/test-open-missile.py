"""Exercise the production empty-space missile path with synthetic live blocks.

Run python tools/test-open-missile.py --asan in a clang-cl x64 shell.
Compare the all-or-nothing query with checking each original substep, including
blocked intermediate steps that have a clear endpoint. No WAD files needed.
"""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]


def part(path, start, end='\n}'):
    source = (root / 'src' / path).read_text('latin1')
    pos = source.index(start)
    return source[pos:source.index(end, pos)] + ('\n}' if end == '\n}' else '')


source = r"""
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using fixed_t = int;
using SDWORD = int;
using SQWORD = long long;
constexpr int MAPBLOCKSHIFT = 7;
enum { BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT, FIXED_MAX=2147483647, FIXED_MIN=-2147483647 };
enum {
    MF_MISSILE=1, MF_NOBLOCKMAP=2, MF_NOCLIP=4, MF_NOSECTOR=8,
    MF_SKULLFLY=16, MF_SPECIAL=32, MF_SOLID=64, MF_SHOOTABLE=128,
    MF2_THRUACTORS=1, MF2_FLOORCLIP=2, MF2_RIP=4, MF2_FLY=8, MF2_BLASTED=16,
    MF2_CANTLEAVEFLOORPIC=32, MF3_FLOORHUGGER=1, MF3_CEILINGHUGGER=2,
    MF3_ISMONSTER=4, MF5_NODROPOFF=1, MF6_INTRYMOVE=1, MF6_TOUCHY=2,
    STFL_POSITIONCHANGED=8
};
int bmaporgx=-256, bmaporgy=-256, bmapwidth=4, bmapheight=4;
int bmapnegx=-257, bmapnegy=-257;
int blockmap[16], blockmaplump[32], validcount, po_NumPolyobjs;
int nodes, gamenodes, numnodes, numgamenodes;
struct line_t;
struct AActor;
struct Plane {
    int z, a=0, b=0;
    int ZatPoint(int,int) const { return z; }
};
struct Ext {
    struct {
        struct { unsigned n=0; unsigned Size() const { return n; } } ffloors;
    } XFloor;
} ext;
struct sector_t {
    enum { floor=17, ceiling=29 };
    int GetTexture(int which) const { return which; }
    Plane floorplane{0}, ceilingplane{128};
    sector_t *heightsec=nullptr;
    bool SecActTarget=true;
    AActor *thinglist=nullptr;
    Ext *e=&ext;
} sec, other;
struct subsector_t { sector_t *sector; } leaf{&sec}, render{&sec}, wrong{&other};
auto *gamesubsectors=&leaf, *subsectors=&leaf;
int foreignX;
subsector_t *P_PointInSubsector(int x,int) {return x==foreignX ? &wrong : &leaf;}
subsector_t *R_PointInSubsector(int,int) {return subsectors;}
struct msecnode_t { AActor *m_thing; sector_t *m_sector; msecnode_t *m_tnext; };
msecnode_t *sector_list;
struct AActor {
    int x=0, y=0, z=16, radius=5, height=8, MaxStepHeight=24;
    int flags=MF_MISSILE|MF_NOBLOCKMAP, flags2=0, flags3=0, flags5=0, flags6=0;
    int STFlags=1, floorz=-1, ceilingz=-1, dropoffz=-1, floorpic=-1, ceilingpic=-1;
    int player=0, BlockNode=0, BlockingLineStub=0;
    int *BlockingLine=&BlockingLineStub;
    AActor *BlockingMobj=this;
    sector_t *Sector=&sec, *floorsector=nullptr, *ceilingsector=nullptr;
    subsector_t *subsector=nullptr;
    AActor **sprev=nullptr, *snext=nullptr;
    msecnode_t *touching_sectorlist=nullptr;
};
struct FCheckPosition { AActor *thing; int x,y; };
struct { int n; void Clear() { n=0; } } spechit;
namespace CollisionCandidates {
    struct Candidate { AActor *actor; };
    std::vector<Candidate> actors[16];
}
""" + '\n'.join([
    part('m_bbox.h', 'class FBoundingBox', '\n#endif'),
    part('p_local.h', 'inline int GetSafeBlockX(int', '// MAXRADIUS'),
    part('basicinlines.h', 'static __forceinline SDWORD Scale ('),
    part('p_map.cpp', 'static inline bool PIT_MayTouch'),
    part('p_map.cpp', 'static bool PIT_HasCandidate'),
    part('p_map.cpp', 'static inline void MoveToSectorHead'),
    part('p_map.cpp', 'static inline bool CanMoveInOpenSpace'),
    part('p_map.cpp', 'static inline void FinishOpenMove'),
    part('p_map.cpp', 'bool P_MoveOpenMissile('),
]) + r"""
// In this fixture each occupied block has a possibly crossing line.
// Production must decline any such block before making a world change.
bool clearSteps(AActor &a, int dx, int dy, int steps)
{
    for (int i=1; i<=steps; ++i)
    {
        int x=a.x+Scale(dx,i,steps), y=a.y+Scale(dy,i,steps);
        FCheckPosition test{&a,x,y};
        FBoundingBox box(x,y,a.radius);
        if (P_PointInSubsector(x,y)->sector!=&sec || PIT_HasCandidate(box,test))
            return false;
        for (int by=(box.Bottom()+256)/128; by<=(box.Top()+256)/128; ++by)
            for (int bx=(box.Left()+256)/128; bx<=(box.Right()+256)/128; ++bx)
            {
                int offset=blockmap[by*4+bx];
                if (blockmaplump[offset]==-1 || blockmaplump[offset+1]!=-1)
                    return false;
            }
    }
    return true;
}

int main()
{
    std::mt19937 rng(1002);
    int fast=0, declined=0;
    for (int n=0; n<50000; ++n)
    {
        for (int k=0; k<16; ++k)
        {
            CollisionCandidates::actors[k].clear();
            blockmap[k]=k*2;
            blockmaplump[2*k]=0;
            blockmaplump[2*k+1]=-1;
        }
        AActor a, first, last, target;
        a.x=int(rng()%255)-127;
        a.y=int(rng()%255)-127;
        a.radius=1+rng()%14;
        int dx=int(rng()%193)-96, dy=int(rng()%193)-96;
        int steps=1+rng()%12;
        int mid=(steps+1)/2;
        target.x=a.x+Scale(dx,mid,steps);
        target.y=a.y+Scale(dy,mid,steps);
        int block=((target.y+256)/128)*4+(target.x+256)/128;
        CollisionCandidates::actors[block].push_back({&target});
        msecnode_t touch{&a,&sec,nullptr};
        a.touching_sectorlist=&touch;
        sec.thinglist=&first;
        first.sprev=&sec.thinglist;
        first.snext=&a;
        a.sprev=&first.snext;
        a.snext=&last;
        last.sprev=&a.snext;
        validcount=117;
        spechit.n=3;
        po_NumPolyobjs=0;
        foreignX=500;
        subsectors=rng()%2 ? &leaf : &render;
        sec.floorplane.a=0;
        sec.heightsec=nullptr;
        ext.XFloor.ffloors.n=0;
        sector_list=nullptr;
        unsigned mode=rng()%30;
        switch (mode)
        {
        case 0: target.flags=MF_SOLID; break;
        case 1: target.flags=MF_SPECIAL; break;
        case 2: target.flags=MF_SHOOTABLE; break;
        case 3: target.flags6=MF6_TOUCHY; break;
        case 4: target.flags=MF_SOLID; a.flags2=MF2_THRUACTORS; break;
        case 5: foreignX=target.x; break;
        case 6: blockmaplump[2*block+1]=7; break;
        case 7: blockmaplump[2*block]=-1; break;
        case 8: ++po_NumPolyobjs; break;
        case 9: sec.floorplane.a=3; break;
        case 10: sec.heightsec=&other; break;
        case 11: ext.XFloor.ffloors.n=1; break;
        case 12: a.z=125; break;
        case 13: a.z=-1; break;
        case 14: a.flags2=MF2_RIP; break;
        case 15: a.flags2=MF2_FLOORCLIP; break;
        case 16: a.flags3=MF3_CEILINGHUGGER; break;
        case 17: a.BlockNode=1; break;
        case 18: touch.m_tnext=&touch; break;
        case 19: sector_list=&touch; break;
        case 20: a.flags|=MF_NOCLIP; break;
        case 21: dx=1000; break;
        case 22: dx=FIXED_MAX; a.x=80; break;
        case 23: dy=FIXED_MIN; a.y=-80; break;
        }
        int x=a.x,y=a.y;
        bool expected=(mode<8 || mode==21 || mode>=24) && clearSteps(a,dx,dy,steps);
        bool ok=P_MoveOpenMissile(&a,dx,dy,steps);
        assert(ok==expected);
        if (ok)
        {
            ++fast;
            assert(a.x==x+dx && a.y==y+dy && validcount==117+4*steps);
            assert(sec.thinglist==&a && a.sprev==&sec.thinglist && a.snext==&first);
            assert(first.sprev==&a.snext && first.snext==&last && last.sprev==&first.snext);
            assert(a.subsector==subsectors && a.floorsector==&sec && a.ceilingsector==&sec);
            assert(a.floorz==0 && a.dropoffz==0 && a.ceilingz==128);
            assert(a.floorpic==17 && a.ceilingpic==29 && a.STFlags==9);
            assert(!a.BlockingLine && !a.BlockingMobj && !spechit.n);
        }
        else
        {
            ++declined;
            assert(a.x==x && a.y==y && validcount==117 && spechit.n==3);
            assert(a.BlockingLine && a.BlockingMobj==&a && !a.subsector);
            assert(a.STFlags==1 && a.floorz==-1 && a.ceilingz==-1);
            assert(sec.thinglist==&first && first.snext==&a && a.sprev==&first.snext);
            assert(a.snext==&last && last.sprev==&a.snext);
        }
        assert(a.touching_sectorlist==&touch && touch.m_thing==&a);
    }
    assert(fast>10000 && declined>20000);
    printf("Missile moves: %d clear, %d declined without changes\n",fast,declined);
}
"""

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    out = root / 'build/tests/open-missile'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'missile.cpp').write_text(source, encoding='latin1')
    flags = ['/fsanitize=address', '/Zi'] if args.asan else []
    subprocess.run(['clang-cl', '/O2', '/std:c++latest', '/EHsc', '/nologo', *flags, 'missile.cpp'],
                   cwd=out, check=True)
    subprocess.run([out / 'missile.exe'], cwd=out, check=True)
