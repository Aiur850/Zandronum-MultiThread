"""Compare vertical movement against 894a83a with stubbed external queries.

Run python tools/test-actor-z.py [compiler] from a Developer shell. Requires
894a83a in Git. Covers gravity, step handling and final bounce replication.
Use game replays for the intervening contacts and callbacks.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def extract(text, label):
    start = text.index("void P_ZMovement (AActor")
    end = text.index("// adjust height", start)
    sync = text.index("// [TIHan/BB] If it's a missile", end)
    ret = text.index("\n}", sync)
    return (text[start:end] + "\n" + text[sync:ret + 2]).replace("P_ZMovement", label)


HEADER = r"""
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
using std::clamp;
using fixed_t = int;
constexpr int FRACUNIT = 65536, WATER_SINK_SPEED = FRACUNIT / 2, WATER_SINK_SMALL_FACTOR = 3,
              WATER_SINK_FACTOR = 2, ZACOMPATF_OLD_ZDOOM_ZMOVEMENT = 1, MF_NOGRAVITY = 1,
              MF_SPECIAL = 2, MF_DROPPED = 4, MF3_ISMONSTER = 1, STFL_POSITIONCHANGED = 4,
              NETSTATE_SERVER = 2, NETFL_BOUNCED_OFF_ACTOR = 16, CM_X = 1, CM_Y = 2, CM_Z = 4,
              CM_VELX = 8, CM_VELY = 16, CM_VELZ = 32, CM_ANGLE = 64;
constexpr int MAX(int x, int y)
{
    return std::max(x, y);
}
int Scale(int x, int y, int z)
{
    return int((long long)x * y / z);
}
struct AActor;
struct Pawn
{
    AActor *mo;
    int viewheight, deltaviewheight;
    struct
    {
        struct
        {
            int forwardmove, sidemove;
        } ucmd;
    } cmd;
    int GetDeltaViewHeight() const
    {
        return (40 * FRACUNIT - viewheight) >> 3;
    }
};
struct AActor
{
    Pawn *player;
    int z, velz, floorz, flags, flags3, STFlags, waterlevel, Mass, NetworkFlags, sync;
    int GetGravity() const
    {
        return flags & MF_NOGRAVITY ? 0 : FRACUNIT;
    }
    bool operator==(const AActor &) const = default;
};
int zacompatflags, mode;
bool CLIENT_PREDICT_IsPredicting()
{
    return mode & 1;
}
bool P_IsSpectatorUnrestricted(AActor *)
{
    return mode & 2;
}
int NETWORK_GetState()
{
    return (mode & 4) ? NETSTATE_SERVER : 0;
}
void SERVERCOMMANDS_MoveThingExact(AActor *m, int mask)
{
    m->sync = mask;
}
"""

MAIN = r"""
int main()
{
    constexpr int count = 1 << 20;
    for (int i = 0; i < count; ++i)
    {
        Pawn p{nullptr, 42 * FRACUNIT, 1, {{i & 1, i & 2}}}, q = p;
        AActor a{};
        a.Mass = 1 + i % 4111;
        a.z = (i % 5 - 2) * FRACUNIT;
        a.velz = ((i / 5) % 7 - 3) * FRACUNIT;
        a.flags = (i >> 2) & 7;
        a.flags3 = (i >> 5) & 1;
        a.NetworkFlags = 128 | ((i >> 2) & NETFL_BOUNCED_OFF_ACTOR);
        a.waterlevel = (i >> 7) & 3;
        mode = (i >> 9) & 7;
        zacompatflags = (i >> 12) & 1;
        AActor b = a;
        if (i & 8192)
        {
            a.player = &p;
            b.player = &q;
        }
        if (i & 16384)
        {
            p.mo = &a;
            q.mo = &b;
        }
        int oldfloor = (i & 32768) ? a.z : 0;
        before(&a, oldfloor);
        after(&b, oldfloor);
        assert(p.viewheight == q.viewheight && p.deltaviewheight == q.deltaviewheight);
        a.player = b.player = nullptr;
        assert(a == b);
    }
    printf("%d vertical movement cases passed\n", count);
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('compiler', default='clang-cl', nargs='?')
    args = parser.parse_args()
    base = subprocess.check_output(['git', 'show', '894a83a:src/p_mobj.cpp']).decode('latin1')
    current = Path('src/p_mobj.cpp').read_text(encoding='latin1')
    fixture = '\n'.join((HEADER, extract(base, 'before'), extract(current, 'after'), MAIN))
    folder = Path('build/sndperf/ccActor')
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        out = Path(tmp)
        (out / 'check.cpp').write_text(fixture, encoding='latin1')
        if Path(args.compiler).stem.lower() in ('clang-cl', 'cl'):
            options = ['/nologo', '/EHsc', '/std:c++latest', '/O2']
        else:
            options = ['-std=c++20', '-O2', '-o', 'check.exe']
        subprocess.run([args.compiler, *options, 'check.cpp'], cwd=out, check=True)
        subprocess.run([out / 'check.exe'], cwd=out, check=True)


if __name__ == '__main__':
    main()
