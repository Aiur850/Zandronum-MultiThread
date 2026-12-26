#!/usr/bin/env python3
"""Differential test of the server's sector history using its actual C++ loops."""

import argparse
from pathlib import Path
import subprocess


def fixture(root):
    source = (root / 'src/unlagged.cpp').read_text(encoding='latin1')

    def part(start, end):
        i = source.index(start)
        return source[i:source.index(end, i)]

    return '\n'.join([
        PRELUDE,
        part('namespace\n{\n\tstruct PlaneDistances', 'int reconciliationBlockers'),
        part('void UNLAGGED_RecordSectors(', '\n}') + '\n}',
        part('void UNLAGGED_SwapSectorUnlaggedStatus(', '\n}') + '\n}',
        'void rewindTo(int unlaggedIndex) {',
        part('//reconcile the sectors', '//reconcile the players'),
        'reconciledGame = true; }',
        'void restore() {',
        part('//restore the sectors', 'const int unlaggedIndex'),
        'reconciledGame = false; }',
        TEST,
    ])


PRELUDE = r'''
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
using fixed_t = int;
constexpr int UNLAGGEDTICS = 35, NETSTATE_SERVER = 1;
int gametic, numsectors, network;
int NETWORK_GetState() { return network; }
void swapvalues(int &a, int &b) { std::swap(a, b); }
struct Plane { int d, restoreD; };
struct Sector { Plane floorplane, ceilingplane; };
std::vector<Sector> sectors;
'''

TEST = r'''
struct Original { int floor[UNLAGGEDTICS], ceiling[UNLAGGEDTICS]; };
int main()
{
    std::mt19937 rng(311);
    unsigned checks = 0;
    for (int count : {0, 1, 173, 173, 59})
    {
        UNLAGGED_ClearSectorHistory();
        numsectors = count;
        sectors.assign(count, {});
        std::vector<Original> original(count);
        network = 0;
        UNLAGGED_RecordSectors();
        assert(sectorHistory.empty());
        network = NETSTATE_SERVER;
        for (gametic = 0; gametic < UNLAGGEDTICS * 3; ++gametic)
        {
            for (int i = 0; i < count; ++i)
            {
                const int tic = gametic % UNLAGGEDTICS;
                original[i].floor[tic] = sectors[i].floorplane.d = int(rng());
                original[i].ceiling[tic] = sectors[i].ceilingplane.d = int(rng());
            }
            UNLAGGED_RecordSectors();
            if (count)
            {
                int i = rng() % count;
                bool ceiling = gametic % 2;
                UNLAGGED_ResetPlaneHistory(i, ceiling);
                for (int &d : (ceiling ? original[i].ceiling : original[i].floor)) d = 0;
            }
            const auto present = sectors;
            for (int slot = 0; slot < UNLAGGEDTICS; ++slot)
            {
                auto check = [&](bool now) {
                    for (int i = 0; i < count; ++i)
                    {
                        assert(sectors[i].floorplane.d == (now ? present[i].floorplane.d : original[i].floor[slot]));
                        assert(sectors[i].ceilingplane.d == (now ? present[i].ceilingplane.d : original[i].ceiling[slot]));
                        ++checks;
                    }
                };
                rewindTo(slot);
                check(false);
                UNLAGGED_SwapSectorUnlaggedStatus();
                check(true);
                UNLAGGED_SwapSectorUnlaggedStatus();
                check(false);
                restore();
                check(true);
            }
        }
    }
    std::printf("%u matching sector snapshots, swaps and restores\n", checks);
}
'''


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='clang-cl')
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = root / 'build/tests/sector-history'
    out.mkdir(exist_ok=True, parents=True)
    (out / 'history.cpp').write_text(fixture(root), encoding='latin1')
    command = [args.cc, '/nologo', '/std:c++latest', '/EHsc', '/O2']
    if args.asan:
        command.extend(['/fsanitize=address', '/Zi'])
    subprocess.run([*command, 'history.cpp'], cwd=out, check=True)
    subprocess.run([out / 'history.exe'], cwd=out, check=True)
