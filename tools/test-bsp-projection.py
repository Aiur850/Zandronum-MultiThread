"""Compare the BSP projection cache with ordered, uncached seg traversal.

Run with Python 3 and a C++20 compiler, in an x64 developer shell on Windows.
No game assets or prior build are needed.
"""
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
scene = root / "src/gl/scene"
bsp = (scene / "gl_bsp.cpp").read_text(encoding="latin1")


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2] + "\n"


code = r'''
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
using fixed_t = int;
using int32 = int;
using uint32 = unsigned;
using angle_t = unsigned;
using real64 = double;
#include "xs_Float.h"

constexpr unsigned ANGLE_180 = 0x80000000u, WALLF_POLYOBJ = 4, SSECF_DRAWN = 2;
int viewx, viewy, po_NumPolyobjs, numsubsectors;
struct Clipper { static inline int anglecache; };
struct vertex_t {
    int x, y, angletime = 0;
    angle_t viewangle = 0;
    angle_t GetClipAngle();
};
struct Side { unsigned Flags; };
struct seg_t { vertex_t *v1, *v2; Side *sidedef; int *linedef; };
struct subsector_t { seg_t *firstline; unsigned numlines, flags; void *polys; };
subsector_t *subsectors;
struct GLPortal {
    static inline int depth;
    static int GetRecursion() { return depth; }
    enum { PClip_InFront = 1 };
    int ClipSeg(seg_t *s) { return s->v1->x > 0; }
} portal;
struct Renderer { GLPortal *mCurrentPortal; } renderer;
auto GLRenderer = &renderer;
struct Counter { void Clock() {} void Unclock() {} } ClipWall;
struct sector_t {};
sector_t *currentsector;
subsector_t *currentsubsector;
void AddPolyobjs(subsector_t *) { assert(false); }

struct Visit {
    seg_t *seg;
    angle_t start, end;
    bool operator==(const Visit &) const = default;
};
std::vector<Visit> visits;
void AddFacingLine(seg_t *seg, angle_t start, angle_t end)
{
    visits.push_back({seg, start, end});
}
'''
code += function((scene / "gl_clipper.cpp").read_text(), "angle_t R_PointToPseudoAngle (")
code += function((scene / "gl_clipper.h").read_text(), "inline angle_t vertex_t::GetClipAngle()")
code += bsp[bsp.index("static inline void AddLine("):bsp.index("static void PolySubsector(")]
code += function(bsp, "static inline void AddLines(")
code += r'''
int main()
{
    std::mt19937 random(742);
    int line = 0;
    Side sides[] = {{0}, {WALLF_POLYOBJ}};
    numsubsectors = 2048;
    std::vector<subsector_t> leaves(numsubsectors);
    std::vector<seg_t> segments(numsubsectors * 8);
    std::vector<vertex_t> points(segments.size() + 1);
    subsectors = leaves.data();
    unsigned count = 0;
    for (auto &sub : leaves)
    {
        sub = {&segments[count], 2u + unsigned(random() % 7), SSECF_DRAWN, nullptr};
        for (unsigned j = 0; j < sub.numlines; ++j, ++count)
            segments[count] = {&points[count], &points[count+1], &sides[random()%29 == 0],
                               random()%4 ? &line : nullptr};
    }
    unsigned hits = 0;
    for (int frame = 0; frame < 180; ++frame)
    {
        if (frame % 45 == 0)
        {
            gl_ClearBSPProjection();
            for (auto &p : points)
                p = {int(random()%65536)-32768, int(random()%65536)-32768};
            points[0] = {viewx, viewy};
        }
        if (frame % 11 == 3) ++viewx;
        if (frame % 19 == 5) --viewy;
        GLPortal::depth = frame % 17 == 1;
        renderer.mCurrentPortal = frame % 17 == 2 ? &portal : nullptr;
        po_NumPolyobjs = frame % 17 == 3;
        if (frame == 99) { projection.stamp = ~0u; ++viewx; }
        ++Clipper::anglecache;
        projection.Begin();
        if (GLPortal::depth || renderer.mCurrentPortal || po_NumPolyobjs || frame%45 == 0)
            assert(!projection.active);
        if (frame == 99) assert(!projection.active && projection.ranges.empty());
        for (auto &sub : leaves)
        {
            sub.flags = random()%8 ? SSECF_DRAWN : 0;
            visits.clear();
            if (projection.active && sub.flags &&
                projection.ranges[&sub-subsectors].stamp == projection.stamp) ++hits;
            AddLines(&sub, nullptr);
            unsigned index = 0;
            for (auto *s = sub.firstline; s < sub.firstline + sub.numlines; ++s)
            {
                if (!s->linedef ? bool(sub.flags) : bool(s->sidedef->Flags & WALLF_POLYOBJ)) continue;
                if (renderer.mCurrentPortal && portal.ClipSeg(s)) continue;
                auto angle = [](vertex_t *p) { return R_PointToPseudoAngle(viewx, viewy, p->x, p->y); };
                angle_t a = angle(s->v2), b = angle(s->v1);
                if (a-b < ANGLE_180) continue;
                Visit expected{s, a, b};
                assert(index < visits.size() && visits[index] == expected);
                ++index;
            }
            assert(index == visits.size());
        }
        // A later mirror or portal can still request any vertex lazily.
        auto &v = points[random()%count];
        assert(v.GetClipAngle() == R_PointToPseudoAngle(viewx, viewy, v.x, v.y));
    }
    assert(hits > 100000);
    gl_ClearBSPProjection();
    assert(projection.ranges.empty() && projection.facing.empty());
    printf("Matched 180 views, %u cached subsector visits\n", hits);
}
'''

if __name__ == "__main__":
    out = root / "build/tests/bsp-projection"
    out.mkdir(parents=True, exist_ok=True)
    (out / "test.cpp").write_text(code, encoding="latin1")
    if os.name == "nt":
        cmd = ["clang-cl", "/nologo", "/std:c++20", "/EHsc", "/O2", "/fp:precise",
               "/I" + str(root / "src"), "test.cpp", "/Fe:test.exe"]
    else:
        cmd = ["c++", "-std=c++20", "-O2", "-ffp-contract=off", "-I" + str(root / "src"),
               "test.cpp", "-o", "test.exe"]
    subprocess.run(cmd, cwd=out, check=True)
    subprocess.run([str(out / "test.exe")], cwd=out, check=True)
