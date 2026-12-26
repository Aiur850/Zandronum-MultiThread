"""Compare StaticSpawn's plane shortcut with the full P_FindFloorCeiling scan.

Run python tools/test-actor-spawn-planes.py [compiler] in a Developer shell.
The line iterator, bounding box, plane assignment and spawn branch come from
the checkout. Stub 3D floor and midtexture callbacks make lost visits visible.
"""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile


def fixture(root):
    shared = runpy.run_path(str(root / 'tools/test-line-crossings.py'))
    part = shared['part']

    def src(name):
        return (root / 'src' / name).read_text(encoding='latin1')

    actor = src('p_mobj.cpp')
    return '\n'.join([
        shared['PREFIX'].replace('struct FCheckPosition {};', ''),
        part(src('m_bbox.h'), 'class FBoundingBox', '\n#endif'),
        part(src('m_bbox.cpp'), 'int FBoundingBox::BoxOnLineSide', '\n}') + '\n}',
        part(src('p_local.h'), 'class FBlockLinesIterator\n', 'class FBlockThingsIterator\n'),
        part(src('p_maputl.cpp'), 'FBlockLinesIterator::FBlockLinesIterator(int',
             '// FBlockThingsIterator :: FBlockThingsIterator'),
        STUBS,
        part(src('p_map.cpp'), 'void P_FindFloorCeiling(AActor', '\n}') + '\n}',
        part(actor, 'static bool HasOnlySpawnPlanes(', '\n}') + '\n}',
        'void spawn(AActor *actor, bool SpawningMapThing) {',
        part(actor, 'if (!SpawningMapThing && !HasOnlySpawnPlanes', '\n\t}\n\telse if'),
        '}', TEST,
    ])


STUBS = r"""
#include <cassert>
int po_NumPolyobjs, probes;
struct Floors { int count; int Size() const { return count; } };
struct Extra { struct { Floors ffloors; } XFloor; };
struct sector_t {
    Extra *e;
    enum { floor, ceiling };
    int GetTexture(int plane) const { return 100 + plane; }
};
struct AActor {
    int x, y, z, radius;
    sector_t *Sector, *floorsector, *ceilingsector;
    int floorz, dropoffz, ceilingz, floorpic, ceilingpic;
    bool operator==(const AActor &) const = default;
};
struct FCheckPosition : AActor { AActor *thing; bool touchmidtex, abovemidtex; };
enum { FFCF_ONLYSPAWNPOS = 1, FFCF_3DRESTRICT = 2 };
void P_GetFloorCeilingZ(FCheckPosition &p, int flags)
{
    ++probes;
    assert(flags == (FFCF_ONLYSPAWNPOS | FFCF_3DRESTRICT));
    if (p.thing->Sector->e->XFloor.ffloors.Size())
        p.floorz = p.dropoffz = 77;
}
void PIT_FindFloorCeiling(line_t *, FCheckPosition &p, int)
{
    p.touchmidtex = p.abovemidtex = true;
    p.floorz = 33;
    p.floorpic = 837;
}
"""

TEST = r"""
int main()
{
    Extra data{};
    sector_t sec{&data};
    Vertex v{194, 128};
    lines[0] = {0, {256, 128, 194, 194}, 0, 128, ST_VERTICAL, &v, false};
    polys[0].Linedefs.Push(lines);
    polyblock_t link{&polys[0], nullptr}, *map[9]{};
    map[4] = &link;
    // Block 4 is the middle of a 3x3 map. Line 0 belongs to this block.
    blockmaplump[1] = blockmaplump[4] = -1; // [0,-1] and [0,0,-1]
    int count = 0;
    for (int mode = 0; mode < 8; ++mode)
    {
        po_NumPolyobjs = mode & 1;
        PolyBlockMap = po_NumPolyobjs ? map : nullptr;
        data.XFloor.ffloors.count = mode & 2;
        blockmap[4] = mode & 4 ? 2 : 0;
        auto check = [&](int x, int y, int r, bool singleEmpty, bool mapThing = false) {
            AActor a{x, y, 128, r, &sec, nullptr, nullptr, 13, 13, 290, -1, -1}, b = a;
            auto reset = [] {
                validcount = 3;
                probes = polys[0].validcount = lines[0].validcount = 0;
            };
            auto stamps = [] { return std::make_tuple(validcount, polys[0].validcount, lines[0].validcount); };
            reset();
            if (mapThing) {
                a.floorsector = a.ceilingsector = &sec;
                a.floorpic = 100;
                a.ceilingpic = 101;
            } else {
                P_FindFloorCeiling(&a, FFCF_ONLYSPAWNPOS);
            }
            const auto expected = stamps();
            reset();
            spawn(&b, mapThing);
            assert(a == b && expected == stamps());
            assert(probes == int(!mapThing && !(singleEmpty && !(mode & 3))));
            ++count;
        };
        check(194, 150, 8, !(mode & 4)); // line contact when populated
        check(150, 150, 8, !(mode & 4)); // stamp even for a missed line
        check(194, 150, 8, false, true); // deferred map spawn
        check(270, 150, 8, true);        // empty neighbor
        check(260, 150, 8, false);       // overlaps block 4
        check(194, 120, 8, false);       // touches block 4 boundary
        check(8, 8, 8, true);
        check(7, 8, 8, false);
        check(385, 385, 0, false);
    }
    printf("%d spawn plane and visit comparisons passed\n", count);
}
"""


if __name__ == '__main__':
    root = Path(__file__).resolve().parents[1]
    compiler = sys.argv[1] if len(sys.argv) > 1 else 'clang-cl'
    msvc = Path(compiler).stem.lower() in ('clang-cl', 'cl')
    flags = ['/nologo', '/EHsc', '/std:c++latest', '/O2'] if msvc else ['-std=c++20', '-O2', '-o', 'check.exe']
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder)
        (out / 'check.cpp').write_text(fixture(root), encoding='latin1')
        subprocess.run([compiler, *flags, 'check.cpp'], cwd=out, check=True)
        subprocess.run([out / 'check.exe'], cwd=out, check=True)
