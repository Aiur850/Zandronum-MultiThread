"""Extract production sector bookkeeping and unblocking for differential tests.

The iterator supplies synthetic geometry decisions. This tests list semantics,
not the unchanged engine geometry implementation. Baseline is b306fa3.
"""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', 'b306fa3:src/p_map.cpp'], cwd=root).decode()
new = (root / 'src/p_map.cpp').read_text()


def function(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


code = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using fixed_t = int;
enum { BOXTOP, BOXBOTTOM, BOXLEFT, BOXRIGHT };
namespace ActorProfile {
bool enabled = false;
uint64_t sectorLines = 0, sectorPairSkips = 0;
struct Scope { explicit Scope(unsigned) {} };
}
struct AActor;
struct msecnode_t;
struct sector_t { msecnode_t *touching_thinglist = nullptr; };
struct msecnode_t {
    sector_t *m_sector;
    AActor *m_thing;
    msecnode_t *m_tprev, *m_tnext, *m_sprev, *m_snext;
    int visited, id;
};
struct Name { const char *GetChars() const { return "fixture"; } };
struct Type { Name TypeName; };
struct AActor {
    int x = 0, y = 0, radius = 32;
    sector_t *Sector = nullptr;
    msecnode_t *touching_sectorlist = nullptr;
    Type _StaticType;
    bool playerClass = false, teammate = false;
    unsigned classChecks = 0, teamChecks = 0;
    bool IsKindOf(int) { ++classChecks; return playerClass; }
    bool IsTeammate(AActor *) { ++teamChecks; return teammate; }
};
struct line_t { sector_t *frontsector, *backsector; int bbox[4], side; };
struct World {
    sector_t sectors[24]{};
    AActor actors[12]{};
    msecnode_t nodes[512]{};
    unsigned allocated = 0;
    std::vector<msecnode_t *> free;
    std::vector<int> events;
    std::vector<line_t> lines;
    msecnode_t *pending = nullptr;
    uint64_t geometryChecks = 0, listSearches = 0;
};
World *world;
#define sector_list (world->pending)
[[noreturn]] void I_FatalError(const char *, const char *) { std::abort(); }
msecnode_t *P_GetSecnode() {
    msecnode_t *n;
    if (world->free.empty()) {
        assert(world->allocated < 512);
        n = &world->nodes[world->allocated];
        n->id = int(world->allocated++);
    } else { n = world->free.back(); world->free.pop_back(); }
    world->events.push_back(n->id + 1);
    return n;
}
void P_PutSecnode(msecnode_t *n) {
    world->events.push_back(-n->id - 1);
    world->free.push_back(n);
}
struct FBoundingBox {
    int left, bottom, right, top;
    FBoundingBox(int x, int y, int r) : left(x-r), bottom(y-r), right(x+r), top(y+r) {}
    int Right() const {return right;} int Left() const {return left;}
    int Top() const {return top;} int Bottom() const {return bottom;}
    int BoxOnLineSide(const line_t *ld) const {++world->geometryChecks; return ld->side;}
};
struct FBlockLinesIterator {
    unsigned index = 0;
    explicit FBlockLinesIterator(const FBoundingBox &) {}
    line_t *Next() {return index < world->lines.size() ? &world->lines[index++] : nullptr;}
};
'''
code += function(new, 'msecnode_t *P_AddSecnode(').replace(
    'node = nextnode;', '++world->listSearches; node = nextnode;', 1)
code += '\n' + function(new, 'msecnode_t *P_DelSecnode(')
code += '\n' + function(old, 'void P_CreateSecNodeList(').replace('P_CreateSecNodeList(', 'OldCreate(', 1)
code += '\n' + function(new, 'void P_CreateSecNodeList(').replace('P_CreateSecNodeList(', 'NewCreate(', 1)
code += r'''
constexpr int ZADF_UNBLOCK_ALLIES = 1, ZADF_UNBLOCK_PLAYERS = 2;
int zadmflags;
#define RUNTIME_CLASS(x) 0
'''
code += function(old, 'bool P_CheckUnblock (').replace('P_CheckUnblock (', 'OldUnblock (', 1)
code += '\n' + function(new, 'bool P_CheckUnblock (').replace('P_CheckUnblock (', 'NewUnblock (', 1)
code += r'''
std::vector<int> snapshot(World &w) {
    std::vector<int> out{int(w.allocated)};
    for (auto &actor : w.actors) {
        msecnode_t *prev = nullptr;
        unsigned limit = 0;
        for (auto *n = actor.touching_sectorlist; n; n = n->m_tnext) {
            assert(++limit <= 24 && n->m_tprev == prev && n->m_thing == &actor);
            out.insert(out.end(), {n->id, int(n->m_sector-w.sectors), n->visited});
            prev = n;
        }
        out.push_back(-999);
    }
    for (auto &sector : w.sectors) {
        msecnode_t *prev = nullptr;
        unsigned limit = 0;
        for (auto *n = sector.touching_thinglist; n; n = n->m_snext) {
            assert(++limit <= 12 && n->m_sprev == prev && n->m_sector == &sector);
            out.insert(out.end(), {n->id, int(n->m_thing-w.actors)});
            prev = n;
        }
        out.push_back(-998);
    }
    for (auto *n : w.free) out.push_back(n->id);
    out.push_back(-997);
    out.insert(out.end(), w.events.begin(), w.events.end());
    return out;
}
int main() {
    World before, after;
    std::mt19937 rng(12345);
    for (unsigned step = 0; step < 30000; ++step) {
        const unsigned actor = rng()%12, sector = rng()%24;
        const int x = int(rng()%100)-50, y = int(rng()%100)-50, radius = int(rng()%65);
        before.lines.clear(); after.lines.clear();
        unsigned count = rng()%65, front = 0, back = 24;
        for (unsigned i = 0; i < count; ++i) {
            if (i%4 == 0) { front = rng()%24; back = rng()%25; }
            int side = int(rng()%3)-1;
            int lx = int(rng()%100)-50, ly = int(rng()%100)-50;
            for (World *w : {&before, &after})
                w->lines.push_back({&w->sectors[front], back == 24 ? nullptr : &w->sectors[back],
                                   {ly+32,ly-32,lx-32,lx+32},side});
        }
        for (World *w : {&before, &after}) {
            world = w; w->events.clear();
            auto &a = w->actors[actor];
            a.x=x; a.y=y; a.radius=radius; a.Sector=&w->sectors[sector];
            sector_list = a.touching_sectorlist; a.touching_sectorlist = nullptr;
            if (w == &before) OldCreate(&a,x,y); else NewCreate(&a,x,y);
            a.touching_sectorlist = sector_list; sector_list = nullptr;
        }
        assert(snapshot(before) == snapshot(after));
    }
    assert(after.geometryChecks < before.geometryChecks && after.listSearches < before.listSearches);
    unsigned scenarios = 0;
    for (int flags = 0; flags < 8; ++flags)
    for (int p1 = 0; p1 < 2; ++p1) for (int p2 = 0; p2 < 2; ++p2)
    for (int team = 0; team < 2; ++team) for (int nulls = 0; nulls < 4; ++nulls) {
        AActor a,b; a.playerClass=p1; b.playerClass=p2; a.teammate=team; zadmflags=flags;
        AActor *first = nulls&1 ? nullptr : &a, *second = nulls&2 ? nullptr : &b;
        bool expected=OldUnblock(first,second); unsigned teams=a.teamChecks;
        a.classChecks=b.classChecks=a.teamChecks=0;
        assert(NewUnblock(first,second)==expected && a.teamChecks==teams);
        if (!(flags&3)) assert(a.classChecks==0 && b.classChecks==0);
        ++scenarios;
    }
    std::printf("PASS: 30000 relinks: actor/sector order, node identity, reuse/free events; %u unblock cases\n", scenarios);
    std::printf("Synthetic geometry checks %llu -> %llu; list searches %llu -> %llu\n",
        (unsigned long long)before.geometryChecks,(unsigned long long)after.geometryChecks,
        (unsigned long long)before.listSearches,(unsigned long long)after.listSearches);
}
'''
target = root / 'build/tests/movement_bookkeeping_test.cpp'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(code)
print(target)
