"""Generate a standalone differential test of the engine's BSP acceleration.

Compile build/tests/point-grid.cpp as C++26 with clang++ -O2 -fwrapv.
Wraparound models the original x86 coordinate subtraction at map extremes.
"""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = root / "src"


def section(file, start, end):
    source = (src / file).read_text(encoding="latin1")
    first = source.index(start)
    return source[first:source.index(end, first)] + "\n"


code = r"""
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using SDWORD = int32_t;
using SQWORD = int64_t;
using BYTE = uint8_t;
using fixed_t = SDWORD;
constexpr int FRACBITS = 16, MAPBLOCKSIZE = 128 << FRACBITS;
constexpr int FIXED_MIN = INT32_MIN, FIXED_MAX = INT32_MAX;
int bmapwidth, bmapheight;
fixed_t bmaporgx, bmaporgy;
struct subsector_t { unsigned id; };
"""
code += section("r_defs.h", "struct node_t\n{", "// An entire BSP tree")
code += section("basicinlines.h", "static __forceinline SDWORD DMulScale32 ", "\n").replace("__forceinline", "inline")
code += section("r_utility.h", "inline int R_PointOnSide ", "angle_t R_PointToAngle2")
code += section("p_pointgrid.h", "class FPointGrid", "extern FPointGrid")
code += section("p_setup.cpp", "void FPointGrid::Build(", "extern polyblock_t")
code += r"""
int main()
{
    std::mt19937 rng(12345);
    FPointGrid grid;
    subsector_t leaves[128]{};
    node_t nodes[127]{};
    unsigned checks = 0;
    for (int trial = 0; trial < 256; ++trial)
    {
        auto coord = [&]() -> int { return trial & 1 ? int(rng()) : int(rng()) / 16; };
        bmaporgx = coord();
        bmaporgy = coord();
        bmapwidth = trial % 23 == 0 ? 513 : 32;
        bmapheight = trial % 29 == 0 ? 0 : 32;
        const int count = trial % 17 == 0 ? 0 : trial % 13 == 0 ? 1 : 127;
        for (int i = 0; i < count; ++i)
        {
            auto &n = nodes[i];
            n.x = coord(); n.y = coord();
            n.dx = i % 7 ? int(rng()) : 0;
            n.dy = i % 9 ? int(rng()) : INT32_MIN;
            for (int side = 0; side < 2; ++side)
            {
                const int child = 2*i + side;
                if (child < 128) n.children[side] = reinterpret_cast<BYTE *>(&leaves[child]) + 1;
                else n.children[side] = &nodes[child - 128];
            }
        }
        grid.Build(nodes, count);
        auto check = [&](int x, int y)
        {
            auto *expected = leaves;
            if (count)
            {
                auto *node = &nodes[count - 1];
                do node = static_cast<node_t *>(node->children[R_PointOnSide(x,y,node)]);
                while (!(uintptr_t(node) & 1));
                expected = reinterpret_cast<subsector_t *>(reinterpret_cast<BYTE *>(node) - 1);
            }
            if (grid.Find(x, y, nodes, count, leaves) != expected) std::abort();
            ++checks;
        };
        check(INT32_MIN, INT32_MAX);
        check(INT32_MAX, INT32_MIN);
        for (int i = 0; i < count; ++i) check(nodes[i].x, nodes[i].y);
        for (int i = 0; i < 20000; ++i)
        {
            const unsigned size = MAPBLOCKSIZE / 2;
            auto offset = [&]() { return rng() % 64 * size + (i % 3 ? rng() % size : rng() % 3 - 1); };
            check(int(bmaporgx + offset()), int(bmaporgy + offset()));
            check(int(rng()), int(rng()));
        }
    }
    printf("%u BSP traversal checks passed\n", checks);
}
"""
out = root / "build/tests/point-grid.cpp"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(code, encoding="utf-8")
print(out)
