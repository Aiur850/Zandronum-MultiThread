"""Exercise the local-effect collision grid and adaptive spawn policy with extracted production code.

Run with Python 3 and clang-cl in the Visual Studio x64 shell.
Use --asan to enable AddressSanitizer or --cc c++ for a Unix build.
"""
import argparse
from pathlib import Path
import subprocess


def extract(root):
    setup = (root / 'src/p_setup.cpp').read_text(encoding='latin1')
    actions = (root / 'src/thingdef/thingdef_codeptr.cpp').read_text(encoding='latin1')
    header = (root / 'src/collision_grid.h').read_text(encoding='latin1')
    grid = setup[setup.index('namespace CollisionGrid'):setup.index('FPointGrid GamePointGrid')]
    start = actions.index('enum DebrisKind')
    end = actions.index('\n}', actions.index('bool ReduceDebris(', start))
    return '\n'.join([PREFIX, header[header.index('namespace CollisionGrid'):], grid,
                      GRID, MOCK, actions[start:end], SPAWNS])


PREFIX = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string_view>
#include <vector>
using std::clamp;
using fixed_t = int;
constexpr int MAPBLOCKSHIFT = 23;
constexpr int block = 1 << MAPBLOCKSHIFT;
int bmaporgx = -3*block, bmaporgy = -2*block;
int bmapwidth = 7, bmapheight = 5;
int *blockmap, *blockmaplump, po_NumPolyobjs;
enum {BOXLEFT, BOXBOTTOM, BOXRIGHT, BOXTOP};
struct Line { int bbox[4]; };
std::vector<Line> lines;
struct FBoundingBox {
    int l, b, r, t;
    int Left() const {return l;}
    int Bottom() const {return b;}
    int Right() const {return r;}
    int Top() const {return t;}
};
'''

GRID = r'''
void testGrid() {
    using namespace CollisionGrid;
    for (int x=0; x<8; ++x) for (int y=0; y<8; ++y)
    for (int r=x; r<8; ++r) for (int t=y; t<8; ++t) {
        Mask expected=0;
        for (int i=x; i<=r; ++i) for (int j=y; j<=t; ++j)
            expected |= Mask(1) << (8*j+i);
        assert(Rectangle(x,y,r,t)==expected);
    }

    std::mt19937 rng(15402);
    std::vector<int> offsets(bmapwidth*bmapheight);
    std::vector<int> lump;
    for (int i=0; i<60; ++i) {
        int x=bmaporgx+int(rng()%(block*bmapwidth));
        int y=bmaporgy+int(rng()%(block*bmapheight));
        lines.push_back({x,y,x+int(rng()%block)/3,y+int(rng()%block)/3});
    }
    lines.push_back({0,-block,0,block});
    lines.push_back({-block,0,block,0});
    for (int y=0; y<bmapheight; ++y) for (int x=0; x<bmapwidth; ++x) {
        int left=bmaporgx+x*block, bottom=bmaporgy+y*block;
        offsets[y*bmapwidth+x]=int(lump.size());
        lump.push_back(0);
        for (unsigned i=0; i<lines.size(); ++i) {
            auto b=lines[i].bbox;
            if (b[0]<=left+block && b[1]<=bottom+block && b[2]>=left && b[3]>=bottom)
                lump.push_back(i);
        }
        lump.push_back(-1);
    }
    blockmap=offsets.data();
    blockmaplump=lump.data();
    Build();
    int skipped=0, touches=0;
    for (int i=0; i<100000; ++i) {
        int x=bmaporgx+int(rng()%(block*bmapwidth));
        int y=bmaporgy+int(rng()%(block*bmapheight));
        int radius=int(rng()%block)/4;
        FBoundingBox box{x-radius,y-radius,x+radius,y+radius};
        bool possible=MayCross(box);
        skipped+=!possible;
        for (auto &line:lines) {
            auto b=line.bbox;
            if (box.l<b[2] && box.b<b[3] && box.r>b[0] && box.t>b[1]) {
                assert(possible);
                ++touches;
            }
        }
    }
    assert(skipped>0 && touches>0);
    assert(MayCross({-1,-1,1,1}) && MayCross({-2*block,0,block,1}));
    assert(MayCross({bmaporgx-1,0,bmaporgx+1,1}) && MayCross({100,0,-100,1}));
    po_NumPolyobjs=1;
    Build();
    assert(!cells && MayCross({1,1,2,2}));
    po_NumPolyobjs=0;
    bmapwidth=257;
    Build();
    assert(!cells);
    bmapwidth=7;
    offsets[0]=int(lump.size()-1);
    Build();
    assert(cells[0]==~Mask(0));
    Clear();
    assert(MayCross({1,1,2,2}));
    std::printf("100000 queries, %d empty and %d overlapping line bounds checked\n",skipped,touches);
}
'''

MOCK = r'''
using BYTE = unsigned char;
using FName = std::string_view;
constexpr int MF_NOBLOCKMAP=1, MF_NOGRAVITY=2, MF_MISSILE=4, MF_DROPOFF=8, MF_NOCLIP=16;
constexpr int MF2_NOTELEPORT=1, MF2_PCROSS=2, MF2_IMPACT=4, MF3_DONTSPLASH=1;
constexpr int FLOATRANDZ=-888;
void AFP_A_SetTranslucent() {}
void AFP_A_FadeOut() {}
struct FState {
    int Tics{}, TicRange{}, NoDelay{}, Light{}, ParameterIndex=1;
    FState *NextState{};
    void (*ActionFunc)(){};
};
struct {bool constant=true; bool isConstant() const {return constant;}
    auto *Get(int) {return this;}} StateParams;
struct AActor {
    FState *SpawnState{};
    int lightassociations{}, SeeSound{}, DeathSound{}, BounceSound{}, WallBounceSound{};
    int Damage{}, special{}, effects{}, NetworkFlags{}, tid{}, flags4{}, flags5{}, flags6{}, flags7{};
    int flags{}, flags2{}, flags3{}, FloatBobPhase=255;
};
struct Info {int NumOwnedStates; FState *OwnedStates;};
struct PClass {
    FName TypeName{};
    Info *ActorInfo{};
    const PClass *ParentClass{};
    AActor defaults{};
    bool bRuntimeClass=true;
    unsigned Size=sizeof(AActor);
    const PClass *replacement{};
    const PClass *GetReplacement() const {return replacement?replacement:this;}
};
PClass base;
#define RUNTIME_CLASS(T) (&base)
const AActor *GetDefaultByType(const PClass *t){return &t->defaults;}
int gametic, draws;
void pr_spawnmobj(){++draws;}
'''

SPAWNS = r'''
int main() {
    testGrid();
    PClass particle{"ParticleBase",nullptr,&base};
    for (unsigned k=0; k<3; ++k) {
        FState states[19];
        Info info{k==Rock?19:2,states};
        PClass t{k==Rock?"BoulderSmall":k==Spark?"FireSpark":"FireParticleFloat",
                 &info,k==Ember?&particle:&base};
        auto &a=t.defaults;
        a.SpawnState=states;
        a.flags=MF_NOBLOCKMAP | (k==Ember ? MF_NOGRAVITY : MF_MISSILE|MF_DROPOFF);
        if (k==Spark) a.flags|=MF_NOCLIP;
        a.flags2=MF2_NOTELEPORT | (k==Ember ? 0 : MF2_PCROSS|MF2_IMPACT);
        a.flags3=k==Rock ? 0 : MF3_DONTSPLASH;
        if (k==Rock) {
            for (int i=0; i<19; ++i) {
                states[i].Tics=i<8?3:i==8?100:5;
                states[i].NextState=i==18?nullptr:i==7?states:states+i+1;
                if (i>8) states[i].ActionFunc=AFP_A_SetTranslucent;
            }
        } else {
            states[0].Tics=10;
            states[1].Tics=1;
            states[0].NextState=states[1].NextState=states+1;
            states[1].ActionFunc=AFP_A_FadeOut;
        }
        assert(IsSimpleDebris(&t,k));
        draws=0;
        for (int i=0; i<(k==Spark?16:4); ++i) assert(!ReduceDebris(&t,0));
        a.Damage=1; assert(!ReduceDebris(&t,0)); a.Damage=0;
        a.BounceSound=3; assert(!ReduceDebris(&t,0)); a.BounceSound=0;
        a.lightassociations=1; assert(!ReduceDebris(&t,0)); a.lightassociations=0;
        a.NetworkFlags=1; assert(!ReduceDebris(&t,0)); a.NetworkFlags=0;
        t.replacement=&base; assert(!ReduceDebris(&t,0)); t.replacement=nullptr;
        states[0].TicRange=1; assert(!ReduceDebris(&t,0)); states[0].TicRange=0;
        states[0].ActionFunc=AFP_A_FadeOut; assert(!ReduceDebris(&t,0)); states[0].ActionFunc=nullptr;
        StateParams.constant=false; assert(!ReduceDebris(&t,0)); StateParams.constant=true;
        assert(!ReduceDebris(&t,FLOATRANDZ) && draws==0);
        for (int i=1; i<=48; ++i) assert(ReduceDebris(&t,0)==bool(i%16));
        assert(draws==45);
        a.FloatBobPhase=0;
        assert(ReduceDebris(&t,0) && draws==45);
        if (k==Ember) {
            ++gametic;
            assert(!ReduceDebris(&t,0) && draws==45);
        }
    }
    std::puts("Three independent burst budgets, class guards and spawn draws passed");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='clang-cl')
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = root / 'build/tests/local-effects'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'test.cpp').write_text(extract(root), encoding='latin1')
    if Path(args.cc).stem.lower() in ('clang-cl', 'cl'):
        flags = ['/nologo', '/std:c++latest', '/O2', '/EHsc']
        if args.asan:
            flags.extend(['/fsanitize=address', '/Zi'])
    else:
        flags = ['-std=c++20', '-O2', '-o', 'test.exe']
        if args.asan:
            flags.extend(['-fsanitize=address', '-g'])
    subprocess.run([args.cc, *flags, 'test.cpp'], cwd=out, check=True)
    subprocess.run([out / 'test.exe'], cwd=out, check=True)


if __name__ == '__main__':
    main()
