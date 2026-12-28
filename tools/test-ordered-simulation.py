"""Test the simulation workers without loading mods. Run from a clang-cl x64 shell."""

import argparse
from pathlib import Path
import subprocess


root = Path(__file__).resolve().parents[1]
header = (root / 'src/p_acs.h').read_text('latin1')
begin = header.index('enum', header.index('// P-codes for ACS scripts'))
opcodes = header[begin:header.index('};', begin) + 2]

source = r"""
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
#include "ordered_ticks.h"

struct DLevelScript {
""" + opcodes + r"""
};
enum { APROP_Health = 0 };
#include "acs_prefix.h"

using namespace OrderedTicks;
using S = DLevelScript;
using Bytes = std::vector<unsigned char>;

void opcode(Bytes &code, unsigned value)
{
    if (value >= 240) {
        value -= 240;
        code.push_back(240 + (value >> 8));
    }
    code.push_back(value & 255);
}

ACSPrefix run(const Bytes &code, int health = 0)
{
    ACSPrefix p{};
    p.code = code.data();
    p.length = unsigned(code.size());
    p.numLocals = 2;
    p.before[0] = 5;
    p.before[1] = 12;
    p.health = health;
    p.Evaluate();
    return p;
}

void scripts()
{
    // Health of the activator, a local read, a private write, then
    // a shared write that must remain for the ordinary interpreter.
    Bytes code{S::PCD_PUSH2BYTES,0,0};
    opcode(code, S::PCD_GETACTORPROPERTY);
    code.insert(code.end(), {S::PCD_PUSHSCRIPTVAR,0,S::PCD_ADD,
        S::PCD_ASSIGNSCRIPTVAR,1,S::PCD_INCSCRIPTVAR,1,S::PCD_PUSHSCRIPTVAR,1,
        S::PCD_ASSIGNMAPVAR,0});
    auto p = run(code, 30);
    assert(p.executed == 7 && p.resume == code.size()-2);
    assert(p.depth == 1 && p.stack[0] == 36 && p.writes == 2 && p.reads == 1);
    int locals[2] = {5, 500};
    assert(p.Matches(locals,2,30));
    assert(!p.Matches(locals,1,30) && !p.Matches(locals,2,29));
    ++locals[0];
    assert(!p.Matches(locals,2,30));
    assert(p.before[0]==5 && p.before[1]==12 && p.after[1]==36);
    // Proper handling of underflow, truncated instructions and overflow.
    assert(!run({S::PCD_ASSIGNMAPVAR,0}).executed);
    assert(!run({S::PCD_PUSHSCRIPTVAR,2}).executed);
    assert(!run({S::PCD_PUSHNUMBER,0,0,0}).executed);
    assert(!run({S::PCD_ADD}).executed && !run({255}).executed);
    assert(!run({S::PCD_GOTO,5,0,0,0}).executed);
    auto o=run({S::PCD_PUSHNUMBER,255,255,255,127,S::PCD_PUSHBYTE,1,S::PCD_ADD});
    assert(o.executed==2 && o.depth==2 && o.stack[0]==INT_MAX && o.resume==7);
    auto branch=run({S::PCD_PUSHBYTE,0,S::PCD_IFNOTGOTO,9,0,0,0,
        S::PCD_INCSCRIPTVAR,1,S::PCD_DECSCRIPTVAR,0,S::PCD_TERMINATE});
    assert(branch.executed==3 && branch.depth==0 && branch.after[0]==4 && branch.writes==1);
    assert(run({S::PCD_GOTO,0,0,0,0}).executed==ACSPrefix::Budget);
    Bytes deep;
    for (int j=0; j<20; ++j) deep.insert(deep.end(), {S::PCD_PUSHBYTE,1});
    assert(run(deep).executed==ACSPrefix::StackLimit);
    // The fallback boundary of each truncated prefix must be on a valid byte.
    while (!code.empty()) {
        code.pop_back();
        assert(run(code).resume<=code.size());
    }
    puts("ACS compact bytecode, local and health conflicts, VM boundaries passed");
}

void actors()
{
    Timeline<FlightPage> paths;
    Timeline<StatePage> states;
    constexpr unsigned n = Limit;
    unsigned flight[n], visual[n];
    std::mt19937 rng(12345);
    for (unsigned i=0;i<n;++i) {
        auto *f=paths.Reserve(flight[i], Flight);
        auto *s=states.Reserve(visual[i], Local);
        unsigned j=i%Width;
        f->frames[0][j]={int(i),int(i%37)-12};
        f->gravity[j]=i%7;
        s->programs[j]={double(int(rng()%9)-4)/10, 100, 2, true};
        s->frames[0][j]={FRACUNIT,1000,1};
    }
    unsigned extra=0, age=0;
    assert(!states.Reserve(extra,0) && extra==0);
    assert(!paths.Lookup(flight[0],age));
    for (unsigned k=0;k<Horizon;++k) {
        paths.Prepare(true);
        states.Prepare(true);
        for (unsigned i=0;i<n;++i) {
            const auto *f=paths.Lookup(flight[i],age);
            assert(f && age==k);
            const auto *s=states.Lookup(visual[i],age);
            assert(s && age==k);
            unsigned j=i%Width;
            Motion m=f->frames[0][j];
            Frame a=s->frames[0][j];
            auto &prog=s->programs[j];
            assert(prog.Matches(a,1,1000,FRACUNIT));
            assert(!prog.Matches(a,1,1001,FRACUNIT));
            assert(!prog.Matches(a,2,1000,FRACUNIT));
            assert(!prog.Matches(a,1,1000,FRACUNIT+1));
            for (unsigned t=0;t<=k;++t) {
                m.z+=m.velocity;
                m.velocity-=f->gravity[j];
                if (--a.tics==0) {
                    a.tics=2;
                    a.alpha-=100;
                    a.scale=int((a.scale/65536.0 + prog.delta)*65536.0);
                }
            }
            auto result=f->frames[k+1][j];
            assert(result.z==m.z && result.velocity==m.velocity);
            assert(!result.Airborne(m.z,m.z+10,1));
            assert(!result.Airborne(m.z-1,m.z+10,11));
            assert(result.Airborne(m.z-1,m.z+10,10));
            assert(prog.Matches(s->frames[k+1][j],a.tics,a.alpha,a.scale));
        }
    }
    paths.Prepare(true);
    assert(!paths.Lookup(flight[0],age));
    states.Prepare(false);
    assert(!states.Lookup(visual[0],age));
    auto *page=paths.Reserve(extra, Flight);
    page->frames[0][0]={INT_MAX,1};
    page->gravity[0]=1;
    paths.Prepare(true);
    assert(!paths.Lookup(extra,age));
    Frame frame{};
    Program p{1,100,1,true};
    assert(!p.Next({0,100,1},frame)); // final fade may destroy the actor
    assert(!p.Next({INT_MAX,1000,1},frame));
    puts("131072 actor turns, plane edits, final fades, saturation and expiry passed");
}
int main() { scripts(); actors(); }
"""

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--asan', action='store_true')
    args = parser.parse_args()
    out = root / 'build/tests/ordered-simulation'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'test.cpp').write_text(source, encoding='latin1')
    flags = ['/fsanitize=address', '/Zi'] if args.asan else []
    subprocess.run(['clang-cl', '/O2', '/std:c++latest', '/EHsc', '/nologo',
                    '/I'+str(root / 'src'), *flags, 'test.cpp'], cwd=out, check=True)
    subprocess.run([out / 'test.exe'], cwd=out, check=True)
