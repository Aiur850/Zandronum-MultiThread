"""Exercise the renderer's real subsector walks without game assets.

Run python tools/test-map-sections.py [--asan] in an x64 Developer shell
with clang-cl on PATH. Only the geometry and the later merge pass are stubbed.
"""

import argparse
from pathlib import Path
import subprocess


def fixture(root):
    source = (root / 'src/gl/data/gl_setup.cpp').read_text(encoding='latin1')

    def function(signature):
        start = source.index(signature)
        return source[start:source.index('\n}', start) + 2]

    walk = source[source.index('struct SubsectorFrame'):source.index('static void DoSetMapSection')]
    return r"""
#include <cassert>
#include <cstdio>
#include <vector>

using DWORD = unsigned;
struct subsector_t;
struct seg_t { seg_t *PartnerSeg; subsector_t *Subsector; };
struct subsector_t {
    seg_t *firstline;
    DWORD numlines;
    short mapsection;
    int hacked, render_sector;
};
subsector_t *subsectors;
int numsubsectors, sections;
int MergeMapSections(int count) { return sections = count; }
struct { void Resize(int) {} } currentmapsection;
""" + '\n'.join([walk, function('static void DoSetMapSection('),
                 function('static void SetMapSections('), function('static void SpreadHackedFlag(')]) + r"""

int main()
{
    SubsectorStack stack;
    // Branch, cycle, unpaired edge, different render sectors and isolated island.
    subsector_t nodes[5]{};
    seg_t edges[9]{};
    auto link = [&](int a, int b, int x, int y) {
        edges[a] = {&edges[b], &nodes[x]};
        edges[b] = {&edges[a], &nodes[y]};
    };
    link(0, 3, 0, 1);
    link(1, 5, 0, 2);
    link(4, 7, 1, 3);
    link(6, 8, 2, 3);
    nodes[0] = {edges, 3, 0, 1, 0};
    nodes[1] = {edges+3, 2, 0, 2, 0};
    nodes[2] = {edges+5, 2, 0, 0, 1};
    nodes[3] = {edges+7, 2, 0, 0, 0};
    subsectors = nodes;
    numsubsectors = 5;
    std::vector<int> order;
    bool seen[5] = {true};
    WalkSubsectors(stack, nodes, [&](subsector_t *next) {
        int i = int(next - nodes);
        order.push_back(i);
        if (seen[i]) return false;
        return seen[i] = true;
    });
    assert((order == std::vector<int>{1,0,3,1,2,0,3,2}));
    SpreadHackedFlag(stack, nodes);
    assert(nodes[1].hacked == 3 && nodes[2].hacked == 0 && nodes[3].hacked == 1);
    SetMapSections(stack);
    assert(stack.empty() && sections == 2 && nodes[4].mapsection == 2);
    for (int i = 0; i < 4; ++i) assert(nodes[i].mapsection == 1);

    // Both traversals must handle a chain far deeper than the Windows call stack.
    numsubsectors = 131072;
    std::vector<subsector_t> chain(numsubsectors);
    std::vector<seg_t> lines(2 * numsubsectors);
    subsectors = chain.data();
    for (int i = 0; i < numsubsectors; ++i) {
        seg_t *pair = &lines[2*i];
        chain[i] = {pair, 2, 0, 2, 0};
        pair[0] = {i ? pair-1 : nullptr, &chain[i]};
        pair[1] = {i+1 < numsubsectors ? pair+2 : nullptr, &chain[i]};
    }
    chain[0].hacked |= 1;
    SpreadHackedFlag(stack, subsectors);
    SetMapSections(stack);
    assert(stack.empty() && sections == 1);
    for (const auto &sub : chain) assert(sub.mapsection == 1 && sub.hacked == 3);
    std::puts("Subsector order, flags, sections and 131072-node chain passed.");
}
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = root / 'build/tests/map-sections'
    out.mkdir(exist_ok=True, parents=True)
    (out / 'sections.cpp').write_text(fixture(root), encoding='latin1')
    command = ['clang-cl', '/nologo', '/std:c++latest', '/EHsc', '/O2', 'sections.cpp']
    if args.asan:
        command.extend(['/fsanitize=address', '/Zi'])
    subprocess.run(command, cwd=out, check=True)
    subprocess.run([out / 'sections.exe'], cwd=out, check=True)


if __name__ == '__main__':
    main()
