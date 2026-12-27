"""Compare movement filters and sector links with the prior client and server code.

From a Visual Studio x64 shell with clang-cl on PATH, run
python tools/test-position-candidates.py
Use --asan to instrument the fixture and pass an alternative compiler as --cc.
A checkout containing commit 2766407 is needed for the previous implementation.
"""
import argparse
from pathlib import Path
import subprocess


def part(source, start, end):
    pos = source.index(start)
    return source[pos:source.index(end, pos)]


def fixture(root):
    source = (root / 'src/p_map.cpp').read_text(encoding='latin1')
    old = subprocess.check_output(
        ['git', 'show', '2766407:src/p_map.cpp'], cwd=root
    ).decode('latin1')
    header = (root / 'src/p_local.h').read_text(encoding='latin1')
    util = (root / 'src/p_maputl.cpp').read_text(encoding='latin1')
    grid = (root / 'src/collision_grid.h').read_text(encoding='latin1')
    buckets = (part(grid, 'namespace CollisionCandidates', 'namespace CollisionGrid') +
               'namespace CollisionCandidates { Bucket storage[16]; Bucket *actors = storage; }')
    assert 'if (PIT_HasCandidate(box, tm, true))' in source
    assert 'if (PIT_MayTouch(th, tm) && !PIT_CheckThing(th, tm))' in source
    # Stop at the first branch involving player or species behavior. The
    # caller records would-be contacts and may mutate actors after each one.
    previous = part(old, 'bool PIT_CheckThing(AActor',
                    '// [BB] Adapted this for ZADF_UNBLOCK_PLAYERS.') + 'return false;\n}\n'
    probe = part(source, 'static inline bool PIT_MissileClears', 'static bool PIT_CheckThing(')
    iterator = part(header, 'class FBlockThingsIterator\n', 'class FPathTraverse\n')
    traversal = part(util, 'FBlockThingsIterator::FBlockThingsIterator()',
                     '// FPathTraverse :: Intercepts')
    bounds = part(header, 'inline int GetSafeBlockX(int', '// MAXRADIUS')

    def method(text, start):
        return part(text, start, '\n}') + '\n}'

    create = 'void P_CreateSecNodeList(AActor'
    sector = '\n'.join([
        SECTOR_PREFIX,
        method(util, 'line_t *FBlockLinesIterator::NextCrossing('),
        method(source, 'msecnode_t *P_AddSecnode(sector_t'),
        method(source, 'msecnode_t *P_DelSecnode(msecnode_t'),
        'namespace old {', method(old, create), '}',
        'namespace now {', method(source, create), '}',
        SECTOR_TEST,
    ])
    vertical = 'bool P_TestMobjZ(AActor'
    return '\n'.join([
        PREFIX, bounds, iterator, traversal, previous, buckets, probe,
        'namespace old {', method(old, vertical), '}',
        'namespace now {', method(source, vertical), '}', TESTS,
    ]), sector


PREFIX = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using fixed_t = int;
using SQWORD = long long;
int i_compatflags, zadmflags;
constexpr int ZADF_SHOOT_THROUGH_ALLIES = 8;
enum
{
    MAPBLOCKSHIFT = 7,
    MAPBLOCKSIZE = 128,
    MF_SOLID = 1,
    MF_SPECIAL = 2,
    MF_SHOOTABLE = 4,
    MF6_TOUCHY = 8,
    MF2_THRUACTORS = 16,
    MF_NOCLIP = 16, MF_CORPSE = 32, MF_ICECORPSE = 64, MF_MISSILE = 128,
    MF4_ACTLIKEBRIDGE = 1, MF6_THRUSPECIES = 16, ZACOMPATF_OLD_BRIDGE_DROPS = 1,
    MF3_DONTOVERLAP=4, MF6_MTHRUSPECIES=32, MF2_NONSHOOTABLE=64, MF_SKULLFLY=256,
    MF2_BLASTED=128, BOUNCE_Actors=1, OF_EuthanizeMe=1, COMPATF_MISSILECLIP=1,
    FIXED_MIN=-2147483647, FIXED_MAX=2147483647
};
constexpr int bmapwidth = 4, bmapheight = 4, bmaporgx = 0, bmaporgy = 0;
int bmapnegx = -255, bmapnegy = -255;
#define countof(x) (sizeof(x) / sizeof((x)[0]))
struct AActor;
struct FBlockNode
{
    AActor *Me;
    FBlockNode *NextActor, *NextBlock, **PrevBlock;
    int BlockIndex;
    unsigned candidateIndex;
};
struct AActor
{
    int x, y, radius, flags, flags2, flags6;
    FBlockNode *BlockNode;
    int z, height, flags4, species;
    bool player;
    AActor *target;
    int flags3, ObjectFlags, projectilepassheight, BounceFlags, Damage;
    bool intersects(AActor *other) const
    {
        return abs(x-other->x)<radius+other->radius && abs(y-other->y)<radius+other->radius;
    }
    bool IsKindOf(int) const { return player; }
    int GetSpecies() const { return species; }
};
#define RUNTIME_CLASS(x) 1
int zacompatflags;
bool P_CheckUnblock(AActor *a,AActor *b) { return a->player && b->player; }
struct FCheckPosition
{
    AActor *thing;
    int x, y;
};
struct FBoundingBox
{
    int x, y, r;
    FBoundingBox(int x,int y,int r): x(x),y(y),r(r) {}
    int Left() const { return x - r; }
    int Right() const { return x + r; }
    int Top() const { return y + r; }
    int Bottom() const { return y - r; }
};
FBlockNode *blocklinks[16]{};
namespace ActorProfile
{
constexpr bool enabled = false;
unsigned hashProbes, hashEntries, hashOverflow;
} // namespace ActorProfile
void clearbuf(int *p, size_t n, int v)
{
    std::fill_n(p, n, v);
}
template <class T> struct TArray
{
    std::vector<T> v;
    TArray() = default;
    void Clear() { v.clear(); }
    size_t Size() const { return v.size(); }
    void Grow(size_t n) { v.reserve(v.size() + n); }
    size_t Reserve(size_t n)
    {
        auto i = v.size();
        v.resize(i + n);
        return i;
    }
    T &operator[](size_t i) { return v[i]; }
};
'''

TESTS = r'''
template <bool gate>
std::vector<int> visits(AActor *world, int size, FCheckPosition tm, bool mutate)
{
    std::vector<int> result;
    FBoundingBox box{tm.x, tm.y, tm.thing->radius};
    if (gate && !PIT_HasCandidate(box, tm))
        return result;
    FBlockThingsIterator it(box);
    while (auto *other = it.Next())
    {
        if (gate ? !PIT_MayTouch(other, tm) : PIT_CheckThing(other, tm))
            continue;
        int j = int(other - world);
        result.push_back(j);
        if (mutate)
        {
            auto &next = world[(j + 1) % size];
            next.flags6 ^= MF6_TOUCHY;
            next.x = tm.x;
            next.y = tm.y;
            if (j % 13 == 0)
                tm.thing->flags2 ^= MF2_THRUACTORS;
            else
                tm.thing->radius += j % 5;
        }
    }
    return result;
}
int main()
{
    // A large search and a nested one both see the first encounter of
    // each actor, even through multiple table expansions and reversed links.
    {
        constexpr int n = 6000;
        std::vector<AActor> actors(n);
        std::vector<FBlockNode> links(n * 2);
        for (int i = 0; i < n; ++i)
        {
            auto &a = actors[i];
            auto &first = links[2*i], &second = links[2*i+1];
            a.BlockNode = &first;
            first = {&a, blocklinks[0], &second, &a.BlockNode};
            second = {&a, nullptr, nullptr, &first.NextBlock};
            blocklinks[0] = &first;
            if (i) links[2*i-1].NextActor = &second;
            else blocklinks[1] = &second;
        }
        FBlockThingsIterator outer(0, 0, 1, 0);
        for (int i = n-1; i >= 0; --i)
        {
            assert(outer.Next() == &actors[i]);
            if (i == 256)
            {
                FBlockThingsIterator inner(0, 0, 1, 0);
                for (int j = n-1; j >= 0; --j) assert(inner.Next() == &actors[j]);
                assert(!inner.Next());
            }
        }
        assert(!outer.Next());
        blocklinks[0] = blocklinks[1] = nullptr;
    }
    // Keep one live bucket while flags and coordinates change without
    // relinking. Include both signed limits and the exact tangency boundary.
    AActor mover{}, other{};
    FBlockNode node{&other};
    CollisionCandidates::Link(&node);
    for (int radius : {0, 1, 7, 15})
        for (int dx : {INT32_MIN, -16, -15, -1, 0, 1, 15, 16, INT32_MAX})
            for (int dy : {INT32_MIN, -14, 0, 14, INT32_MAX})
                for (int flags : {0, int(MF_SOLID), int(MF_SPECIAL), int(MF_SHOOTABLE)})
                {
                    mover.radius = radius;
                    other.flags = flags;
                    other.x = int(unsigned(dx) + 64u);
                    other.y = int(unsigned(dy) + 64u);
                    bool hit = flags && -radius < dx && dx < radius && -radius < dy && dy < radius;
                    assert(PIT_HasCandidate({64, 64, radius}, {&mover, 64, 64}) == hit);
                }
    CollisionCandidates::Unlink(&node);

    std::mt19937 rng(2341256);
    auto r = [&](int n) { return int(rng() % n); };
    unsigned vertical = 0, hits = 0;
    unsigned count = 0, negative = 0, positive = 0, blocked = 0, callbacks = 0;
    for (int n : {1, 4, 9, 25, 64, 65, 96, 256})
    {
        std::vector<AActor> world(n);
        std::vector<FBlockNode> nodes(n * 16);
        for (int trial = 0; trial < 256; ++trial)
        {
            std::fill_n(blocklinks, 16, nullptr);
            for (int j = 0; j < n; ++j)
            {
                auto &a = world[j];
                a = {r(512), r(512), r(90), r(15), r(16), r(16), nullptr};
                if (trial % 5 == 0)
                    a.flags = a.flags6 = 0;
                if (trial % 7 == 0)
                    a.flags2 |= MF2_THRUACTORS;
                if (trial % 9 == 0)
                    a.flags = 0, a.flags6 = MF6_TOUCHY;
                if (trial % 16 == 0)
                    a.radius = 32;
                auto **prev = &a.BlockNode;
                for (int b = 0; b < 16; ++b)
                {
                    if (trial % 3 && b != (a.x / 128 + (a.y / 128) * 4) && r(8))
                        continue;
                    auto &node = nodes[j * 16 + b];
                    node = {&a, blocklinks[b], nullptr, prev};
                    *prev = &node;
                    prev = &node.NextBlock;
                    blocklinks[b] = &node;
                    node.BlockIndex = b;
                    CollisionCandidates::Link(&node);
                }
            }
            // Exercise swap-and-pop on a non-tail entry, then reinsert it
            // without changing the authoritative contact list.
            for (auto &bucket : CollisionCandidates::storage)
                if (!bucket.empty())
                {
                    auto *node = bucket.front().node;
                    CollisionCandidates::Unlink(node);
                    CollisionCandidates::Link(node);
                }
            auto clean = world;
            for (int test = 0; test < 128; ++test)
            {
                auto &a = world[r(n)];
                int x = r(640) - 64, y = r(640) - 64;
                if (test % 2 == 0)
                    x = r(442) + 35, y = r(442) + 35;
                if (test % 4 == 0)
                    x = 128 * (r(5)), y = 128 * (r(5));
                if (test % 7 == 0)
                    x = world[0].x + world[0].radius + a.radius, y = world[0].y;
                if (test % 11 == 0)
                    x = world[0].x + world[0].radius + a.radius - 1, y = world[0].y;
                bool mutate = (test & 1) != 0;
                FCheckPosition tm{&a, x, y};
                bool possible = PIT_HasCandidate({x, y, a.radius}, tm);
                negative += !possible;
                blocked += bool(a.flags2 & MF2_THRUACTORS);
                auto stock = visits<false>(world.data(), n, tm, mutate);
                std::copy(clean.begin(), clean.end(), world.begin());
                auto candidate = visits<true>(world.data(), n, tm, mutate);
                std::copy(clean.begin(), clean.end(), world.begin());
                assert(stock == candidate);
                positive += !stock.empty();
                callbacks += unsigned(stock.size());
                ++count;
            }
            // Keep the same block links. Vary vertical overlap, team and
            // species rules, target, bridge, and first vs. highest contact.
            std::mt19937 positions(trial * 257 + n);
            for (auto &a : world)
            {
                a.z = positions()%80;
                a.height = positions()%96;
                a.flags |= positions() & 0xf0;
                a.flags4 = positions() & 1;
                if (positions()%5 == 0) a.flags6 |= MF6_THRUSPECIES;
                a.player = positions()%7 == 0;
                a.target = &world[positions()%n];
                a.species = positions()%3;
            }
            zacompatflags = trial & 1;
            for (auto &a : world)
            for (bool quick : {true, false})
            {
                AActor *oldBlocker=&a, *newBlocker=&a;
                const bool ok = old::P_TestMobjZ(&a,quick,&oldBlocker);
                assert(now::P_TestMobjZ(&a,quick,&newBlocker)==ok && oldBlocker==newBlocker);
                hits += !ok;
                ++vertical;
            }
            for (auto &node : nodes)
                if (node.Me)
                {
                    auto &bucket = CollisionCandidates::actors[node.BlockIndex];
                    assert(bucket.at(node.candidateIndex).node == &node);
                    CollisionCandidates::Unlink(&node);
                    node.Me = nullptr;
                }
            for (const auto &bucket : CollisionCandidates::storage) assert(bucket.empty());
        }
    }
    assert(hits && hits < vertical);
    printf("matched %u vertical checks including %u blockers\n",vertical,hits);
    printf(
        "queries %u, rejected by probe %u, positive %u, THRUACTORS %u, matched callbacks %u\n",
        count, negative, positive, blocked, callbacks);
}
'''


SECTOR_PREFIX = r'''
#include <array>
#include <vector>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <random>
using fixed_t = int;
struct msecnode_t;
struct sector_t
{
    int id;
    msecnode_t *touching_thinglist;
};
struct AActor
{
    int x = 0, y = 0, radius = 0;
    sector_t *Sector;
    struct
    {
        struct
        {
            const char *GetChars() { return "test"; }
        } TypeName;
    } _StaticType;
};
struct msecnode_t
{
    bool visited;
    sector_t *m_sector;
    AActor *m_thing;
    msecnode_t *m_tprev, *m_tnext, *m_sprev, *m_snext;
};
struct line_t
{
    sector_t *frontsector, *backsector;
    int bbox[4] = {-10, 10, -10, 10};
    bool touches;
};
enum
{
    BOXLEFT,
    BOXRIGHT,
    BOXBOTTOM,
    BOXTOP
};
struct FBoundingBox
{
    FBoundingBox(int, int, int) {}
    int Right() const { return 1; }
    int Left() const { return -1; }
    int Top() const { return 1; }
    int Bottom() const { return -1; }
    int BoxOnLineSide(line_t *l) const { return l->touches ? -1 : 1; }
};
std::vector<line_t> lines;
struct FBlockLinesIterator
{
    size_t pos = 0;
    FBlockLinesIterator(FBoundingBox const &) {}
    line_t *NextCrossing(const FBoundingBox &box);
    line_t *Next() { return pos >= lines.size() ? nullptr : &lines[pos++]; }
};
void I_FatalError(const char *, const char *) { abort(); }
msecnode_t arena[100];
int cursor = 0;
msecnode_t *sector_list;
msecnode_t *P_GetSecnode() { return &arena[cursor++]; }
void P_PutSecnode(msecnode_t *p) { p->m_thing = nullptr; }
'''
SECTOR_TEST = r'''
int main()
{
    std::mt19937 rng(12345);
    std::array<sector_t, 10> sectors{};
    int singles = 0;
    for (int t = 0; t < 50000; ++t)
    {
        AActor thing{0, 0, 0, &sectors[rng() % 10]};
        std::vector<sector_t *> oldnodes;
        int ns = t % 3 == 0 ? 1 : rng() % 8;
        for (int i = 0; i < ns; ++i)
            oldnodes.push_back(ns == 1 && t % 2 == 0 ? thing.Sector : &sectors[rng() % 10]);
        if (oldnodes.size() == 1 && oldnodes.front() == thing.Sector) ++singles;
        lines.clear();
        for (int j = rng() % 24; j > 0; --j)
        {
            line_t ld{&sectors[rng() % 10], rng() % 2 ? &sectors[rng() % 10] : nullptr};
            ld.touches = rng() % 2;
            if (rng() % 4 == 0) ld.bbox[BOXLEFT] = 4;
            lines.push_back(ld);
        }
        auto run = [&](auto f) {
            sector_list = nullptr;
            cursor = 0;
            for (auto &sec : sectors) sec.touching_thinglist = nullptr;
            for (auto *p : oldnodes) sector_list = P_AddSecnode(p, &thing, sector_list);
            f(&thing, 0, 0);
            std::vector<int> order;
            msecnode_t *prev = nullptr;
            for (auto *p = sector_list; p; p = p->m_tnext)
            {
                assert(p->m_thing == &thing && p->m_tprev == prev &&
                       p->m_sector->touching_thinglist == p);
                order.push_back(int(p->m_sector - sectors.data()));
                order.push_back(int(p - arena));
                prev = p;
            }
            for (auto &sec : sectors)
                order.push_back(sec.touching_thinglist ? int(sec.touching_thinglist - arena) : -1);
            return order;
        };
        auto a = run(old::P_CreateSecNodeList);
        auto b = run(now::P_CreateSecNodeList);
        assert(a == b);
    }
    printf("50000 matching ordered sector lists incl. %d single-center prior lists\n", singles);
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='clang-cl')
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = root / 'build/tests/position-candidates'
    out.mkdir(exist_ok=True, parents=True)
    command = [args.cc, '/nologo', '/std:c++latest', '/EHsc', '/O2']
    if args.asan:
        command.extend(['/fsanitize=address', '/Zi'])
    for name, code in zip(('probe', 'sector'), fixture(root)):
        (out / (name + '.cpp')).write_text(code, encoding='latin1')
        subprocess.run([*command, name + '.cpp'], cwd=out, check=True)
        subprocess.run([out / (name + '.exe')], cwd=out, check=True)


if __name__ == '__main__':
    main()
