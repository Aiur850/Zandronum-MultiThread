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
#include "render_workers.h"
constexpr bool mt_ordered_simulation = true;
using fixed_t = int;
using SDWORD = int;
using SQWORD = long long;
constexpr int MAPBLOCKSHIFT = 7, MAPBLOCKSIZE = 128, SECF_UNDERWATER = 1;
enum { BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT, FIXED_MAX=2147483647, FIXED_MIN=-2147483647 };
enum {
    MF_MISSILE=1, MF_NOBLOCKMAP=2, MF_NOCLIP=4, MF_NOSECTOR=8,
    MF_SKULLFLY=16, MF_SPECIAL=32, MF_SOLID=64, MF_SHOOTABLE=128,
    MF2_THRUACTORS=1, MF2_FLOORCLIP=2, MF2_RIP=4, MF2_FLY=8, MF2_BLASTED=16,
    MF2_CANTLEAVEFLOORPIC=32, MF3_FLOORHUGGER=1, MF3_CEILINGHUGGER=2,
    MF3_ISMONSTER=4, MF5_NODROPOFF=1, MF6_INTRYMOVE=1, MF6_TOUCHY=2,
    MF3_DONTOVERLAP=4, MF6_THRUSPECIES=4, MF6_MTHRUSPECIES=8, MF2_NONSHOOTABLE=64,
    BOUNCE_Actors=1, OF_EuthanizeMe=1, COMPATF_MISSILECLIP=1, STFL_POSITIONCHANGED=8
};
int i_compatflags, zadmflags;
constexpr int ZADF_SHOOT_THROUGH_ALLIES = 8;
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
    int MoreFlags=0;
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
    int ObjectFlags=0, projectilepassheight=0, BounceFlags=0, Damage=0;
    AActor *target=nullptr;
    unsigned moveHint=0;
    int waterlevel=0, boomwaterlevel=0;
    int velx=0, vely=0, velz=0;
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
    part('p_map.cpp', 'static inline bool PIT_MissileClears'),
    part('p_map.cpp', 'static inline bool PIT_MayTouch'),
    part('p_map.cpp', 'static bool PIT_HasCandidate'),
    part('p_map.cpp', 'static inline void MoveToSectorHead'),
    part('p_map.cpp', 'static inline bool CanMoveInOpenSpace'),
    part('p_map.cpp', 'static inline void FinishOpenMove'),
    part('p_map.cpp', 'bool P_MoveOpenMissile('),
    part('collision_grid.h', 'namespace CollisionGrid'),
    'CollisionGrid::Mask *CollisionGrid::cells;',
    part('p_sight.cpp', '// All possible target rectangles', 'static int sightcounts'),
    part('p_map.cpp', 'bool P_MoveFastRun('),
    part('p_map.cpp', '// Predict the next endpoints', '// MF5_NOINTERACTION normally'),
    part('p_map.cpp', 'bool P_MoveNonInteractive('),
    part('p_map.cpp', 'bool P_MoveUnblockedMissile('),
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

void checkPredictions()
{
    CollisionGrid::Mask cells[16]{};
    CollisionGrid::cells=cells;
    subsectors=&render;
    foreignX=119;
    AActor a, blocker;
    msecnode_t touch{&a,&sec,nullptr};
    a.touching_sectorlist=&touch;
    sec.thinglist=&a;
    a.sprev=&sec.thinglist;
    a.velx=1;
    a.velz=3;
    a.x=a.y=23;
    assert(OpenDestination(&a,24,23)==&render);
    for (int i=1; i<4096; ++i)
        pendingMoves.push_back({i%200-100,51,5,nullptr,nullptr});
    P_PrepareMoves();
    assert(preparedMoves.size()==4096);
    for (auto q:preparedMoves)
    {
        auto prior=q;
        ResolveMove(q);
        assert(prior.game==q.game && prior.render==q.render);
    }
    assert(preparedMoves[0].x==25);
    // A new actor can enter an empty query after preparation.
    blocker.flags=MF_SOLID;
    blocker.x=25;
    blocker.y=23;
    CollisionCandidates::actors[10].push_back({&blocker});
    validcount=100;
    assert(!P_MoveUnblockedMissile(&a,25,23));
    assert(validcount==100 && a.x==23);
    CollisionCandidates::actors[10].clear();
    a.moveHint=0;
    assert(P_MoveUnblockedMissile(&a,25,23));
    assert(a.x==25 && a.subsector==&render && validcount==104);
    // The same slot must miss for different inputs or a different sector.
    a.moveHint=0;
    assert(!P_MoveUnblockedMissile(&a,119,23));
    a.moveHint=0;
    a.radius=400;
    assert(!P_MoveUnblockedMissile(&a,25,23));
    a.radius=5;
    a.moveHint=0;
    a.Sector=&other;
    assert(!OpenDestination(&a,25,23));
    a.Sector=&sec;
    assert(P_MoveNonInteractive(&a));
    assert(a.x==26 && a.y==23 && a.z==19 && validcount==105);
    a.velx=0;
    a.vely=0;
    assert(P_MoveNonInteractive(&a) && stationary.size()==1);
    assert(P_MoveNonInteractive(&a) && stationary.size()==1);
    a.x=119;
    assert(!P_MoveNonInteractive(&a));
    a.x=26;
    a.radius=400;
    assert(!P_MoveNonInteractive(&a));
    P_ClearMoves();
    assert(stationary.empty() && nextPoint==0);
    assert(preparedMoves.empty() && pendingMoves.empty());
    CollisionGrid::cells=nullptr;
    assert(!P_MoveNonInteractive(&a));
    sec.thinglist=nullptr;
    puts("4096 parallel queries, stale inputs, new contacts and map teardown passed");
}

void checkTrails()
{
    CollisionGrid::Mask cells[16]{};
    CollisionGrid::cells=cells;
    for (int i=0; i<16; ++i) { blockmap[i]=2*i; blockmaplump[2*i+1]=-1; }
    AActor a, blocker;
    msecnode_t touch{&a,&sec,nullptr};
    a.touching_sectorlist=&touch;
    sec.thinglist=&a;
    a.sprev=&sec.thinglist;
    a.x=a.y=16;
    auto decline=[&](int dz=0) {
        assert(!P_MoveFastRun(&a,2,0,dz,32));
        assert(a.x==16 && a.y==16 && a.z==16 && validcount==100 && a.BlockingMobj==&a);
    };
    validcount=100;
    foreignX=32; decline();
    foreignX=120;
    decline(-1); decline(4);
    a.waterlevel=1; decline(); a.waterlevel=0;
    sec.MoreFlags=SECF_UNDERWATER; decline(); sec.MoreFlags=0;
    a.flags2=MF2_RIP; decline(); a.flags2=0;
    blockmaplump[21]=5; decline(); blockmaplump[21]=-1;
    blocker.x=32; blocker.y=16; blocker.flags=MF_SOLID;
    CollisionCandidates::actors[10].push_back({&blocker});
    decline();
    blocker.flags=0;
    assert(P_MoveFastRun(&a,2,0,1,32));
    assert(a.x==80 && a.y==16 && a.z==48 && validcount==228 && !a.BlockingMobj);
    CollisionCandidates::actors[10].clear();
    CollisionGrid::cells=nullptr;
    sec.thinglist=nullptr;
}

void checkSightGrid()
{
    std::mt19937 rng(69);
    for (int size: {1, 4, 35, 79, 256})
    {
        bmapwidth=size;
        bmapheight=1+size/2;
        std::vector<CollisionGrid::Mask> cells(size*bmapheight);
        for (auto &cell: cells) if (rng()%29==0) cell=1;
        CollisionGrid::cells=cells.data();
        P_BuildSightGrid();
        for (int n=0; n<20000; ++n)
        {
            int a=rng()%size, b=rng()%bmapheight, c=rng()%size, d=rng()%bmapheight;
            bool clear=true;
            for(int y=std::min(b,d); clear && y<=std::max(b,d); ++y)
                for(int x=std::min(a,c); x<=std::max(a,c); ++x)
                    if (cells[y*size+x]) { clear=false; break; }
            assert(EmptySightRectangle(a,b,c,d)==clear);
        }
        po_NumPolyobjs=1;
        assert(!EmptySightRectangle(0,0,0,0));
        po_NumPolyobjs=0;
        P_ClearSightGrid();
        assert(!EmptySightRectangle(0,0,0,0));
    }
    CollisionGrid::cells=nullptr;
    bmapwidth=bmapheight=4;
}

int main()
{
    checkSightGrid();
    checkTrails();
    checkPredictions();
    AActor missile, target;
    target.flags=MF_SOLID;
    target.z=0;
    missile.z=target.height;
    assert(!PIT_MissileClears(&target,&missile)); // touching at the boundary
    missile.z++;
    assert(PIT_MissileClears(&target,&missile));
    target.projectilepassheight=30;
    assert(!PIT_MissileClears(&target,&missile));
    target.projectilepassheight=-30;
    assert(PIT_MissileClears(&target,&missile));
    i_compatflags=COMPATF_MISSILECLIP;
    assert(!PIT_MissileClears(&target,&missile));
    i_compatflags=0;
    missile.flags6=MF6_THRUSPECIES;
    assert(!PIT_MissileClears(&target,&missile));
    missile.flags6=MF6_MTHRUSPECIES;
    assert(!PIT_MissileClears(&target,&missile));
    missile.flags6=0;
    missile.flags2=MF2_BLASTED;
    assert(!PIT_MissileClears(&target,&missile));
    missile.flags2=0;
    missile.flags3=MF3_DONTOVERLAP;
    assert(!PIT_MissileClears(&target,&missile));
    missile.flags3=0;
    missile.z=target.z;
    missile.BounceFlags=BOUNCE_Actors;
    assert(!PIT_MissileClears(&target,&missile));
    missile.target=&target;
    assert(PIT_MissileClears(&target,&missile));
    target.player=1;
    zadmflags=ZADF_SHOOT_THROUGH_ALLIES;
    assert(!PIT_MissileClears(&target,&missile));
    target.player=zadmflags=0;
    target.ObjectFlags=OF_EuthanizeMe;
    assert(!PIT_MissileClears(&target,&missile));
    target.ObjectFlags=0;
    missile.Damage=1;
    assert(!PIT_MissileClears(&target,&missile));
    missile.target=nullptr;
    target.flags=MF_SPECIAL;
    missile.Damage=0;
    assert(PIT_MissileClears(&target,&missile));
    missile.flags |= MF_SOLID;
    assert(!PIT_MissileClears(&target,&missile));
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
    subprocess.run(['clang-cl', '/O2', '/std:c++latest', '/EHsc', '/nologo', '/I'+str(root / 'src'), *flags, 'missile.cpp'],
                   cwd=out, check=True)
    subprocess.run([out / 'missile.exe'], cwd=out, check=True)
