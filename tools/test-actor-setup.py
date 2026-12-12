"""Differential checks for serialized actor setup.

Run from the repository root with a C++20 compiler. Accepts a compiler
path, e.g. python tools/test-actor-setup.py clang-cl --asan. Uses the actual
movement entry path up to nonzero motion, and stubs external callbacks.
Game replays are still needed to verify full physics and RNG behavior.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def between(text, start, end):
    first = text.index(start)
    return text[first:text.index(end, first)]


def extract(source):
    tick = between(source, 'void AActor::Tick ()', 'void AActor::CheckSectorTransition')
    tics = between(source, 'int AActor::GetTics(FState * newstate)', '\n}') + '\n}'
    tics = tics.replace('AActor::GetTics', 'ticsAfter')
    skin = between(source, 'const int overrideSkin =', '// [AK] Don\'t change')
    interp = between(tick, '// [AK] Don\'t do this for players', '// [BC] There are times')
    xy = between(tick, 'fixed_t oldfloorz = 0;', 'if (ObjectFlags & OF_EuthanizeMe)')
    xy = xy.replace('oldfloorz = floorz;', '++fastPaths; oldfloorz = floorz;')
    move = between(source, 'fixed_t P_XYMovement (AActor *mo,', '\n\tplayer = mo->player;')
    return (header + tics + '\nint skinAfter(){' + skin + 'return overrideSkin;}\n'
            'void interpolateAfter(){' + interp + '}\n'
            'int moveAfter(int cummx,int cummy){' + xy + 'return oldfloorz;}\n'
            + callbacks + move + '\nmo->vCalls+=256; return 22;}\n' + main)


header = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <algorithm>
using std::clamp;
using angle_t = unsigned;
using fixed_t = int;
using secplane_t = int;
struct player_t
{
    bool bSpectating;
    int crouchoffset, crouchfactor, overrideSkin;
};
struct sec
{
    int special;
};
struct FState
{
    int tics, pulls;
    bool Fast, Slow;
    int GetTics()
    {
        ++pulls;
        return tics;
    }
};
int mode;
bool cl_buffercommands;
bool CLIENTDEMO_IsPlaying() { return mode & 1; }
bool CLIENTDEMO_IsUsingCommandBuffers() { return mode & 2; }
bool NETWORK_InClientMode() { return mode & 5; }
int NETWORK_GetState() { return mode & 8 ? 2 : 1; }
int PLAYER_GetOverrideSkin(player_t *p) { return p ? p->overrideSkin : -1; }
#define RUNTIME_CLASS(x) 1
int zacompatflags, i_compatflags;
enum
{
    NETSTATE_SERVER = 2,
    MF2_WINDTHRUST = 1,
    MF2_DORMANT = 2,
    MF_SKULLFLY = 1,
    MF_NOCLIP = 2,
    MF_MISSILE = 4,
    MF4_SCROLLMOVE = 8,
    COMPATF_WALLRUN = 1,
    ZACOMPATF_PLASMA_BUMP_BUG = 1,
    FRACUNIT = 65536,
    MAXMOVE = 30 * FRACUNIT,
    CARRYSTOPSPEED = 20,
    CARRYFACTOR = 32768,
    ANG90 = 90,
    ANG270 = 270,
    ANG180 = 180,
    STATE_IDLE = 0,
    STATE_SEE = 1,
    CM_VELX = 1,
    CM_VELY = 2,
    CM_VELZ = 4,
    FLAGSET_FLAGS = 1
};
int FixedMul(int x, int y) { return int((int64_t(x) * y) >> 16); }
int FixedDiv(int x, int y) { return !y ? INT32_MAX : int((int64_t(x) * 65536) / y); }
#define MIN(x, y) std::min(x, y)
uint64_t fastPaths = 0;
struct AActor;
void P_ThrustMobj(AActor *, int, int);
int P_XYMovement(AActor *, int, int);
int P_OldXYMovement(AActor *);
struct AActor
{
    int x = 1, y = 2, z = 3, angle = 4, PrevX = 0, PrevY = 0, PrevZ = 0, PrevAngle = 0;
    bool fast, slow, chunk;
    int vCalls = 0;
    int flags, flags2, flags4, waterlevel, velx, vely, velz, tics, floorz;
    int *SeeState;
    sec *Sector;
    player_t *player;
    void SetState(int *) { vCalls++; }
    void SetIdle() { vCalls += 2; }
    bool isFast() { return fast; }
    bool isSlow() { return slow; }
    bool IsKindOf(int) { return chunk; }
    bool operator==(const AActor &) const = default;

    int ticsBefore(FState *s)
    {
        int n = s->GetTics();
        if (isFast() && s->Fast) return n - (n >> 1);
        if (isSlow() && s->Slow) return n << 1;
        return n;
    }
    int skinBefore() { return IsKindOf(1) ? -1 : PLAYER_GetOverrideSkin(player); }
    void interpolateBefore()
    {
        bool buffered = CLIENTDEMO_IsPlaying() ? CLIENTDEMO_IsUsingCommandBuffers() : cl_buffercommands;
        if (!NETWORK_InClientMode() || !player || player->bSpectating || !buffered)
        {
            PrevX = x;
            PrevY = y;
            PrevZ = z;
            PrevAngle = angle;
        }
    }
    int moveBefore(int xscroll, int yscroll)
    {
        if (player && !player->bSpectating && (zacompatflags & ZACOMPATF_PLASMA_BUMP_BUG))
            return P_OldXYMovement(this);
        return P_XYMovement(this, xscroll, yscroll);
    }
'''

callbacks = r'''
}
;
void P_ThrustMobj(AActor *a, int dir, int amount)
{
    a->velx += amount;
    a->vely += dir;
}
int P_OldXYMovement(AActor *a)
{
    a->vCalls += 1024;
    return -999;
}
void SERVERCOMMANDS_SetThingFlags(AActor *a, int) { a->vCalls += 4; }
void SERVERCOMMANDS_SetThingState(AActor *a, int) { a->vCalls += 8; }
void SERVERCOMMANDS_MoveThing(AActor *a, int) { a->vCalls += 16; }
void SERVERCOMMANDS_SetThingTics(AActor *a) { a->vCalls += 32; }
'''

main = r'''
int main()
{
    player_t pl{};
    sec sector{};
    int see = 1;
    uint64_t runs = 0;
    for (int n = 0; n < (1 << 18); ++n)
    {
        pl = {bool(n & 4), 0, FRACUNIT, n & 8 ? -1 : 99};
        sector.special = 40 + n % 12;
        AActor m{};
        m.flags = n & 7;
        m.flags2 = (n >> 3) & 3;
        m.flags4 = (n >> 5) & 15;
        m.waterlevel = n % 4;
        m.velx = n & 64 ? 12345 : 0;
        m.vely = n & 128 ? -1000000 : 0;
        m.velz = 999;
        m.floorz = -100;
        m.Sector = &sector;
        m.SeeState = n & 256 ? &see : nullptr;
        m.player = n & 512 ? &pl : nullptr;
        m.fast = n & 1024;
        m.slow = n & 2048;
        m.chunk = n & 4096;
        mode = (n >> 13) & 15;
        cl_buffercommands = n & 256;
        zacompatflags = i_compatflags = n >> 17;
        // Cover dry cases independently of fly flags.
        if (n & 8192) m.waterlevel = 0;
        FState u{n % 80, 0, bool(n & 32), bool(n & 64)}, v = u;
        assert(m.ticsBefore(&u) == m.ticsAfter(&v) && u.pulls == 1 && v.pulls == 1);
        assert(m.skinBefore() == m.skinAfter());
        for (int hor : {-1000, 0, 1})
            for (int vert : {-1, 0, 1000})
            {
                AActor a = m, b = m;
                a.interpolateBefore();
                b.interpolateAfter();
                assert(a == b);
                assert(a.moveBefore(hor, vert) == b.moveAfter(hor, vert));
                assert(a == b);
                ++runs;
            }
    }
    assert(fastPaths > 0 && fastPaths < runs);
    printf("%llu actor setup comparisons passed, %llu movement shortcuts\n", (unsigned long long)runs,
           (unsigned long long)fastPaths);
}
'''

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('compiler', default='clang-cl', nargs='?')
parser.add_argument('--asan', action='store_true')
args = parser.parse_args()
root = Path.cwd()
source = (root / 'src/p_mobj.cpp').read_text(encoding='latin1')
(root / 'build').mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root / 'build') as folder:
    out = Path(folder)
    (out / 'check.cpp').write_text(extract(source), encoding='latin1')
    if Path(args.compiler).stem.lower() in ('clang-cl', 'cl'):
        options = ['/nologo', '/EHsc', '/std:c++latest', '/O2']
        if args.asan:
            options.append('/fsanitize=address')
    else:
        options = ['-std=c++20', '-O2', '-o', 'check.exe']
        if args.asan:
            options.append('-fsanitize=address')
    subprocess.run([args.compiler, *options, 'check.cpp'], cwd=out, check=True)
    subprocess.run([out / 'check.exe'], cwd=out, check=True)
