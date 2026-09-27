"""Verify the inlined fixed-point helper retains its exact original body."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', 'b306fa3:src/p_maputl.cpp'], cwd=root).decode()
new = (root / 'src/p_local.h').read_text()


def body(source):
    start = source.index('fixed_t P_AproxDistance (fixed_t dx, fixed_t dy)')
    start = source.index('{', start)
    return source[start:source.index('}', start)+1]


assert body(old) == body(new), 'Only definition visibility may change'
code = r'''
#include <cassert>
#include <climits>
#include <cstdlib>
#include <cstdio>
#include <random>
using fixed_t = int;
'''
code += 'fixed_t Original(fixed_t dx, fixed_t dy)\n' + body(old)
code += '\ninline fixed_t Current(fixed_t dx, fixed_t dy)\n' + body(new)
code += r'''
int main() {
    unsigned cases = 0;
    auto check = [&](int x,int y) {
        assert(Current(x,y)==Original(x,y));
        const long long ax=std::abs((long long)x), ay=std::abs((long long)y);
        assert(Current(x,y)==ax+ay-(ax<ay?ax:ay)/2);
        ++cases;
    };
    for (int x=-256;x<=256;++x) for (int y=-256;y<=256;++y) check(x,y);
    std::mt19937 random(12345);
    for (int i=0;i<1000000;++i)
        check(int(random()%(1u<<30))-(1<<29),int(random()%(1u<<30))-(1<<29));
    for (int x : {INT_MAX, -INT_MAX, INT_MAX-1, -INT_MAX+1}) {check(x,0);check(0,x);}
    std::printf("PASS: exact original helper body; %u distance comparisons\n", cases);
}
'''
target = root / 'build/tests/distance_inline_test.cpp'
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(code)
print(target)
