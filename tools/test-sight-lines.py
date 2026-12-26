"""Compare ordered sight contacts and stamps with the previous block traversal.

Run with Python 3, Git and a C++20 compiler in the x64 developer shell.
This covers the candidate collection stage before slope and 3D-floor checks.
"""
from pathlib import Path
import os
import subprocess

root = Path(__file__).resolve().parents[1]
out = root / "build/tests/sight-lines"
out.mkdir(parents=True, exist_ok=True)
original = subprocess.check_output(["git", "show", "894a83a:src/p_sight.cpp"], cwd=root).decode("latin1")
current = (root / "src/p_sight.cpp").read_text(encoding="latin1")
local = (root / "src/p_local.h").read_text(encoding="latin1")


def function(text, signature):
    i = text.index(signature)
    return text[i:text.index("\n}", i) + 2] + "\n"


code = r'''
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
#include <array>
using fixed_t = int;
struct vertex_t { int x, y; };
struct divline_t { int x, y, dx, dy; };
struct line_t {
    vertex_t *v1, *v2;
    int dx, dy, flags, activation, special, args[2];
    bool backsector;
    int validcount;
};
line_t lines[160];
struct intercept_t { bool isaline; struct {line_t *line;} d; };
template<class T> struct List : std::vector<T> {
    unsigned Size() const { return unsigned(this->size()); }
    void Push(T v) { this->push_back(v); }
};
struct Poly { int validcount; List<line_t *> Linedefs; };
struct polyblock_t { Poly *polyobj; polyblock_t *next; };
constexpr int ML_TWOSIDED=1, ML_BLOCKSIGHT=2, ML_BLOCKEVERYTHING=4;
constexpr int SF_SEEPASTBLOCKEVERYTHING=4, SF_SEEPASTSHOOTABLELINES=2;
constexpr int SPAC_Impact=1, ACS_Execute=80, ACS_ExecuteAlways=226;
struct {int levelnum;} level{14};
constexpr int bmapwidth=8, blocks=bmapwidth*bmapwidth;
polyblock_t *heads[blocks], **PolyBlockMap=heads;
int po_NumPolyobjs, blockmap[blocks], blockmaplump[blocks*16], validcount=5;
int sightcounts[6];
List<intercept_t> intercepts;
int DMulScale32(int a, int b, int c, int d) { return int((1LL*a*b + 1LL*c*d)>>32); }
'''
for name in ("inline int P_PointOnLineSide ", "inline int P_PointOnDivlineSide ", "inline void P_MakeDivline "):
    code += function(local, name)

for src, cls in ((original, "Reference"), (current, "Candidate")):
    start = src.index("bool PTR_SightTraverse (intercept_t *in);")
    declarations = src[start:src.index("bool P_SightTraverseIntercepts", start)]
    code += "struct SightCheck { int Flags; divline_t trace;\n" + declarations + "};\n"
    methods = src.index("bool SightCheck::P_SightCheckLine")
    code += src[src.rindex("\n", 0, methods):src.index("bool SightCheck::P_SightTraverseIntercepts")]
    code = code.replace("struct SightCheck {", f"struct {cls} {{").replace("SightCheck::", f"{cls}::")

code += r'''
int main() {
    constexpr unsigned count=160;
    vertex_t vertices[count*2];
    Poly polys[3];
    polyblock_t links[blocks*3];
    std::mt19937 r(41835);
    auto coordinate = [&] { return int(r()%0x10000000)-0x08000000; };
    unsigned checked=0, hits=0, stops=0;
    for (int scene=0; scene<160; ++scene) {
        for (auto &v:vertices) v={coordinate(), coordinate()};
        for (int i=0; i<count; ++i) {
            auto *v=vertices+2*i;
            lines[i]={v,v+1,v[1].x-v->x,v[1].y-v->y,
                int(r()%5 ? ML_TWOSIDED : r()%8),int(r()%2),
                int(r()%2 ? ACS_Execute : ACS_ExecuteAlways),{0,int(r()%2 ? 0 : level.levelnum)},
                r()%17!=0,0};
        }
        po_NumPolyobjs = scene%2 ? 3 : 0;
        for (auto &p:polys) {
            p.Linedefs.clear();
            for(unsigned i=0;i<7;++i) p.Linedefs.push_back(lines+(r()%count));
        }
        for (int c=0;c<blocks;++c) {
            int offset=blockmap[c]=c*16;
            unsigned length=r()%15;
            for (unsigned j=0; j<length; ++j) blockmaplump[++offset]=int(r()%count);
            blockmaplump[++offset]=-1;
            heads[c]=nullptr;
            for (int k=0; k<po_NumPolyobjs; ++k) {
                auto &link=links[3*c+k];
                link={r()%2 ? &polys[r()%3] : nullptr,heads[c]};
                heads[c]=&link;
            }
        }
        for (int t=0;t<1024;++t) {
            divline_t trace{coordinate(),coordinate(),coordinate(),coordinate()};
            if (t%8==0) trace.dx=0;
            if (t%7==0) trace.dy=0;
            if (t%3==0) trace.x=vertices[0].x, trace.y=vertices[0].y;
            if (t%9==0) vertices[1].y=coordinate(), lines[0].dy=vertices[1].y-vertices[0].y;
            lines[t%count].flags ^= ML_BLOCKSIGHT;
            std::array<int, 12> route;
            for (int &i : route) i=int(r()%blocks);
            route[3]=route[1];
            auto run=[&](auto check) {
                ++validcount;
                sightcounts[3]=0;
                intercepts.clear();
                int n=0;
                for (int cell:route) {
                    if (!check.P_SightBlockLinesIterator(cell%8,cell/8)) break;
                    ++n;
                }
                std::vector<int> result{n,sightcounts[3]};
                for (const auto &contact:intercepts) {
                    assert(contact.isaline);
                    result.push_back(int(contact.d.line-lines));
                }
                for (auto &l:lines) result.push_back(l.validcount==validcount);
                for (auto &p:polys) result.push_back(p.validcount==validcount);
                return result;
            };
            auto old=run(Reference{t&7,trace});
            auto now=run(Candidate{t&7,trace});
            assert(old==now);
            hits+=old[1]; stops+=old[0]!=route.size(); ++checked;
        }
    }
    assert(hits && stops && stops<checked);
    printf("Matched %u traces, %u ordered contacts, %u early stops and all line/polyobject stamps\n",
        checked,hits,stops);
}
'''
(out / "oracle.cpp").write_text(code, encoding="latin1")
if os.name == "nt":
    cmd = ["clang-cl", "/nologo", "/std:c++20", "/EHsc", "/O2", "oracle.cpp", "/Fe:oracle.exe"]
else:
    cmd = ["c++", "-std=c++20", "-O2", "oracle.cpp", "-o", "oracle.exe"]
subprocess.run(cmd, cwd=out, check=True)
subprocess.run([str(out / "oracle.exe")], cwd=out, check=True)
