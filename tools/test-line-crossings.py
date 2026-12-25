"""Compare movement, floor/ceiling and teleport line scans against commit 789ce07 on synthetic blockmaps.

Run python tools/test-line-crossings.py [--asan] from an x64 Developer shell
with clang-cl on PATH. Use --cc for another compiler. Requires 789ce07 in Git.
The test extracts both iterators and the calling loops. It checks ordered
contacts, specials and visit stamps, leaving the actual floor calculations out.
"""
import argparse
from pathlib import Path
import subprocess


def part(text, start, end):
    pos = text.index(start)
    return text[pos:text.index(end, pos)]


def fixture(root):
    def current(name):
        return (root / 'src' / name).read_text(encoding='latin1')

    def previous(name):
        data = subprocess.check_output(['git', 'show', '789ce07:src/' + name], cwd=root)
        return data.decode('latin1')

    def scan(source, namespace):
        header = source('p_local.h')
        util = source('p_maputl.cpp')
        movement = source('p_map.cpp')

        def loop(caller):
            body = movement[movement.index(caller):]
            return part(body, 'while ((ld = it.', '\n\t}') + '\n\t}'

        return '\n'.join([
            'namespace ' + namespace + ' {',
            part(header, 'class FBlockLinesIterator\n', 'class FBlockThingsIterator\n'),
            part(util, 'FBlockLinesIterator::FBlockLinesIterator(int',
                 '// FBlockThingsIterator :: FBlockThingsIterator'),
            part(movement, 'static bool PIT_FindFloorCeiling(', '// A line has been hit'),
            CALLBACK,
            loop('void P_FindFloorCeiling('),
            '} else {',
            loop('bool P_TeleportMove('),
            '}\nreturn true;\n}',
            part(movement, 'bool PIT_CheckLine(', '// A line has been hit'),
            CONTACT,
            part(movement[movement.index('static bool P_CheckPositionImpl('):],
                 'bool good = true;', '\n\tif (!good)'),
            'return std::make_pair(good, spechit);\n}\n}',
        ])

    return '\n'.join([
        PREFIX,
        part(current('m_bbox.h'), 'class FBoundingBox', '\n#endif'),
        part(current('m_bbox.cpp'), 'int FBoundingBox::BoxOnLineSide', '\n}') + '\n}',
        scan(previous, 'baseline'), scan(current, 'candidate'), TEST,
    ])


PREFIX = r"""
#include <algorithm>
#include <climits>
#include <cstdio>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

using fixed_t = int;
constexpr int FIXED_MIN = INT_MIN, FIXED_MAX = INT_MAX;
enum { BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT };
enum { ST_HORIZONTAL, ST_VERTICAL, ST_POSITIVE, ST_NEGATIVE };
struct Vertex { int x, y; };
struct line_t
{
    int validcount, bbox[4], dx, dy, slopetype;
    Vertex *v1;
    bool special;
};
struct LineList : std::vector<line_t *>
{
    size_t Size() const { return size(); }
    void Push(line_t *ld) { push_back(ld); }
};
struct Poly { int validcount; LineList Linedefs; };
struct polyblock_t { Poly *polyobj; polyblock_t *next; };

int validcount, bmaporgx, bmaporgy, bmapwidth = 3, bmapheight = 3;
int blockmap[9], blockmaplump[9 * 24];
polyblock_t **PolyBlockMap;
Poly polys[4];
line_t lines[32];

// Coordinates are whole map units here. Each block spans 128 units.
int GetSafeBlockX(int x) { return x >> 7; }
int GetSafeBlockY(int y) { return y >> 7; }
int P_PointOnLineSide(int x, int y, const line_t *ld)
{
    return (x - ld->v1->x) * ld->dy < (y - ld->v1->y) * ld->dx;
}

struct FCheckPosition {};
std::vector<std::pair<line_t *, int>> contacts;
size_t nestedAt;
bool spectator;
bool P_IsSpectatorUnrestricted(void *) { return spectator; }
"""

CALLBACK = r"""
    contacts.emplace_back(ld, flags);
    if (contacts.size() == nestedAt)
    {
        // A nested scan changes validcount and stamps some outer lines.
        FBlockLinesIterator nested(1, 1, 2, 2);
        while (nested.Next()) {}
    }
    return true;
}

bool scan(const FBoundingBox &box, bool findFloor)
{
    FCheckPosition tmf;
    int flags = 7;
    if (findFloor) ++validcount;
    FBlockLinesIterator it(box);
    line_t *ld;
    if (findFloor) {
"""

CONTACT = r"""
    contacts.emplace_back(ld, 0);
    if (contacts.size() == nestedAt)
    {
        FBlockLinesIterator nested(1, 1, 2, 2);
        while (nested.Next()) {}
        spectator = true;
    }
    return !ld->special;
}

auto move(const FBoundingBox &box, bool startSpectating)
{
    spectator = startSpectating;
    void *thing = nullptr;
    FCheckPosition tm;
    FBlockLinesIterator it(box);
    LineList spechit;
    line_t *ld;
"""

TEST = r"""
template<class Scan>
auto run(Scan scan, const FBoundingBox &box, bool mode)
{
    validcount = 0;
    for (auto &ld : lines) ld.validcount = 0;
    for (auto &poly : polys) poly.validcount = 0;
    contacts.clear();
    auto result = scan(box, mode);
    std::vector<int> stamps{validcount};
    for (auto &ld : lines) stamps.push_back(ld.validcount);
    for (auto &poly : polys) stamps.push_back(poly.validcount);
    return std::make_tuple(stamps, contacts, result);
}

int main()
{
    std::mt19937 rng(12122);
    Vertex vertices[32];
    polyblock_t links[18], *map[9];
    size_t totalContacts = 0;
    for (int trial = 0; trial < 40000; ++trial)
    {
        for (int i = 0; i < 32; ++i)
        {
            auto &ld = lines[i];
            auto &v = vertices[i];
            ld.v1 = &v;
            ld.special = (trial + i) % 3 == 0;
            v.x = rng() % 384;
            v.y = rng() % 384;
            ld.dx = int(rng() % 333) - 166;
            ld.dy = int(rng() % 333) - 166;
            if (rng() % 5 == 0) ld.dx = 0;
            if (rng() % 5 == 0) ld.dy = 0;
            ld.slopetype = !ld.dx ? ST_VERTICAL : !ld.dy ? ST_HORIZONTAL :
                ld.dx * ld.dy > 0 ? ST_POSITIVE : ST_NEGATIVE;
            ld.bbox[BOXLEFT] = std::min(v.x, v.x + ld.dx);
            ld.bbox[BOXRIGHT] = std::max(v.x, v.x + ld.dx);
            ld.bbox[BOXBOTTOM] = std::min(v.y, v.y + ld.dy);
            ld.bbox[BOXTOP] = std::max(v.y, v.y + ld.dy);
        }

        // Reuse lines across static blocks and moving polyobject lists.
        for (auto &poly : polys)
        {
            poly.Linedefs.clear();
            for (int n = 1 + rng() % 10; n > 0; --n)
                poly.Linedefs.Push(&lines[rng() % 32]);
        }
        PolyBlockMap = trial % 5 ? map : nullptr;
        int pos = 0;
        for (int i = 0; i < 9; ++i)
        {
            blockmap[i] = pos;
            blockmaplump[pos++] = 0;
            for (int n = rng() % 23; n > 0; --n) blockmaplump[pos++] = rng() % 32;
            blockmaplump[pos++] = -1;
            links[2*i + 1] = {&polys[rng() % 4], nullptr};
            links[2*i] = {rng() % 3 ? &polys[rng() % 4] : nullptr,
                          rng() % 2 ? &links[2*i + 1] : nullptr};
            map[i] = rng() % 2 ? &links[2*i] : nullptr;
        }

        FBoundingBox box{int(rng() % 512) - 64, int(rng() % 512) - 64, int(rng() % 208)};
        nestedAt = rng() % 7;
        for (bool spectating : {false, true})
        {
            const auto expected = run(baseline::move, box, spectating);
            if (run(candidate::move, box, spectating) != expected)
            {
                std::fprintf(stderr, "Movement mismatch at trial %d, spectator %d\n", trial, spectating);
                return 1;
            }
        }
        for (bool findFloor : {false, true})
        {
            const auto expected = run(baseline::scan, box, findFloor);
            if (run(candidate::scan, box, findFloor) != expected)
            {
                std::fprintf(stderr, "%s scan mismatch at trial %d\n",
                             findFloor ? "Floor" : "Teleport", trial);
                return 1;
            }
            totalContacts += contacts.size();
        }
    }
    std::printf("80000 movement, 40000 floor and 40000 teleport scans matched including stamps and %zu contacts\n",
                totalContacts);
}
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='clang-cl')
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = root / 'build/tests/line-crossings'
    out.mkdir(exist_ok=True, parents=True)
    (out / 'lines.cpp').write_text(fixture(root), encoding='latin1')
    if Path(args.cc).stem.lower() in ('clang-cl', 'cl'):
        command = [args.cc, '/nologo', '/std:c++latest', '/EHsc', '/O2', 'lines.cpp']
        if args.asan:
            command.extend(['/fsanitize=address', '/Zi'])
    else:
        command = [args.cc, '-std=c++20', '-O2', 'lines.cpp', '-o', 'lines.exe']
        if args.asan:
            command.extend(['-fsanitize=address', '-g'])
    subprocess.run(command, cwd=out, check=True)
    subprocess.run([out / 'lines.exe'], cwd=out, check=True)


if __name__ == '__main__':
    main()
