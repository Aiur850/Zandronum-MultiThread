"""Compare the hardware renderer's light-link code against 8b70d67.

Run in an x64 Developer shell with clang-cl on PATH. Use --asan with a
compiler that supplies the address sanitizer runtime. No game data required.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = "src/gl/dynlights/a_dynlight.cpp"

HEADER = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <vector>
using fixed_t = int32_t;
#define FIXED2FLOAT(f) ((f) / float(65536))
static int DMulScale32(int a, int b, int c, int d) {
    return int((int64_t(a)*b + int64_t(c)*d) >> 32);
}
constexpr int MF4_ADDITIVE = 1;
"""

TYPES = r"""
struct ADynamicLight;
struct subsector_t;
struct side_t;
struct FLightNode {
    FLightNode **prevTarget, *nextTarget, **prevLight, *nextLight;
    ADynamicLight *lightsource;
    void *targ;
};
template<class T> struct FreeList {
    T *GetNew() { return new T; }
    void Release(T *p) { delete p; }
};
struct vertex_t { int x, y; };
struct line_t { int validcount; };
struct side_t { FLightNode *lighthead[2]; };
struct seg_t {
    vertex_t *v1, *v2;
    side_t *sidedef;
    line_t *linedef;
    seg_t *PartnerSeg;
    subsector_t *Subsector;
};
struct subsector_t {
    FLightNode *lighthead[2];
    int validcount;
    seg_t *firstline;
    unsigned numlines;
};
struct ADynamicLight {
    int x, y, radius, flags4;
    FLightNode *touching_sides, *touching_subsectors;
    struct LinkIndex;
    float DistToSeg(seg_t *);
    void CollectWithinRadius(subsector_t *, float, LinkIndex &);
    void LinkLight(subsector_t *);
};
constexpr int N = 384;
int numsubsectors = N, numsides = N, numsegs = 2*N, po_NumPolyobjs;
subsector_t subsectors[N];
vertex_t vertices[2*N];
side_t sides[N];
line_t lines[N];
seg_t segs[2*N];
bool gl_lights_additive;
subsector_t *R_PointInSubsector(int, int) { return subsectors; }
"""

RUN = r"""
std::vector<int> run(int mode) {
    std::vector<int> result;
    ADynamicLight lights[3] = {};
    for (int i = 0; i < N; ++i) {
        auto &s = subsectors[i];
        s.firstline = segs + 2*i;
        s.numlines = 2;
        int x = (i - N/2) * 65536;
        vertices[2*i] = {x, -65536};
        vertices[2*i+1] = {x, i == 0 ? -65536 : 65536};
        for (int j = 0; j < 2; ++j) {
            int k = 2*i + j;
            int neighbor = (i + (j ? 1 : N - 1)) % N;
            segs[k] = {vertices + k, vertices + (k^1),
                       i % 11 ? sides + i : nullptr, lines + i,
                       segs + 2*neighbor + (j^1), &s};
        }
    }
    prepare(mode);
    lights[1].flags4 = MF4_ADDITIVE;
    for (int step = 0; step < 400; ++step) {
        if (mode == 2) vertices[2*(step % N)].x += 65536;
        auto &l = lights[step % 3];
        int index = (step * 137) % N;
        l.x = (index - N/2) * 65536 + 173;
        l.y = step * 31;
        l.radius = step >= 397 ? 0 : (step % 7 ? (step % 12) : N) * 65536;
        l.LinkLight(&subsectors[index]);
        checkSlots();
        auto record = [&](FLightNode **head, auto *base) {
            for (auto **p = head; *p; p = &(*p)->nextTarget) {
                auto *node = *p;
                assert(node->lightsource == &l && node->prevTarget == p);
                assert(*node->prevLight == node);
                result.push_back(int(static_cast<decltype(base)>(node->targ) - base));
            }
            result.push_back(-1);
        };
        record(&l.touching_sides, sides);
        record(&l.touching_subsectors, subsectors);
        for (int j = 0; j < N; ++j) {
            for (auto **heads : {sides[j].lighthead, subsectors[j].lighthead}) {
                for (int h = 0; h < 2; ++h) {
                    for (auto **p = heads+h; *p; p = &(*p)->nextLight) {
                        assert((*p)->prevLight == p && *(*p)->prevTarget == *p);
                        result.push_back(int((*p)->lightsource - lights));
                    }
                    result.push_back(-1);
                }
            }
        }
    }
    for (auto &l : lights) assert(!l.touching_sides && !l.touching_subsectors);
    clear();
    return result;
}
"""

AFTER = r"""
void prepare(int mode) {
    po_NumPolyobjs = mode == 2;
    if (mode == 0) return;
    gl_PrepareLightLinks();
    assert(lightSlots && bool(lightSegs) == (mode != 2));
    if (mode == 3) lightSlots.reset();
}
void checkSlots() {
    if (lightSlots) for (int i=0; i<2*N; ++i) assert(!lightSlots[i]);
}
void clear() {
    gl_ClearLightLinks();
    assert(!lightSegs && !lightSlots);
}
"""

MAIN = r"""
int main() {
    for (int mode = 0; mode < 4; ++mode) {
        assert(before::run(mode) == after::run(mode));
    }
    puts("1600 ordered relinks matched including uncached, direct, moving and hash paths.");
}
"""


def extract(source, name, start, hooks):
    code = source[source.index(start):source.index("void ADynamicLight::UnlinkLight")]
    return "\n".join(("namespace " + name + " {", TYPES, code, hooks, RUN, "}"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--asan", action="store_true")
    parser.add_argument("--cc", default="clang-cl")
    args = parser.parse_args()
    old = subprocess.check_output(["git", "show", "8b70d67:" + SOURCE], cwd=ROOT).decode("latin1")
    new = (ROOT / SOURCE).read_text(encoding="latin1")
    before = extract(old, "before", "static FreeList<FLightNode>",
                     "void prepare(int) {} void checkSlots() {} void clear() {}")
    after = extract(new, "after", "// The render BSP's XY geometry", AFTER)
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder)
        (path / "links.cpp").write_text("\n".join((HEADER, "int validcount;", before, after, MAIN)),
                                        encoding="latin1")
        cmd = [args.cc, "/nologo", "/std:c++latest", "/EHsc", "/O2", "/fp:precise"]
        if args.asan:
            cmd.extend(["/fsanitize=address", "/Zi"])
        subprocess.run([*cmd, "links.cpp"], cwd=path, check=True)
        subprocess.run([path / "links.exe"], cwd=path, check=True)


if __name__ == "__main__":
    main()
