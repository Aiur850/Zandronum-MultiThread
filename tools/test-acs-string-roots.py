"""Differential tests for ACS string marking and immediate script dispatch.

Run python tools/test-acs-string-roots.py --asan from a clang-cl x64 shell.
The fixture compiles the engine's mark, list and cache operations verbatim.
"""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
acs = (root / 'src/p_acs.cpp').read_text(encoding='latin1')
header = (root / 'src/p_acs.h').read_text(encoding='latin1')


def section(begin, end):
    start = acs.index(begin)
    return acs[start:acs.index(end, start)]


def function(begin):
    return section(begin, '\n}') + '\n}\n'


prefix = r'''
#include <cassert>
#include <climits>
#include <cstdio>
#include <random>
#include <vector>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif
#define countof(a) (sizeof(a) / sizeof((a)[0]))
struct Entry { unsigned LockCount = 0; };
struct ACSStringPool
{
    struct : std::vector<Entry> { unsigned Size() const { return unsigned(size()); } } Pool;
    void MarkStringArray(const int *, unsigned);
} GlobalACSStrings;
struct DLevelScript
{
    DLevelScript *next = nullptr, *prev = nullptr;
    int *localvars;
    int numlocalvars;
    explicit DLevelScript(std::vector<int> &a) : localvars(a.data()), numlocalvars(int(a.size())) {}
    DLevelScript *GetNext() { return next; }
    bool CollectLocalStringRefs(int *, unsigned &, unsigned) const;
    void MarkLocalVarStrings() { GlobalACSStrings.MarkStringArray(localvars, numlocalvars); }
    void Link();
    void Unlink();
    void PutLast();
    void PutFirst();
    void Start();
};
struct DACSThinker
{
    DLevelScript *Scripts = nullptr, *LastScript = nullptr;
    static DACSThinker *ActiveThinker;
} controller;
DACSThinker *DACSThinker::ActiveThinker = &controller;
struct FACSStack
{
    FACSStack *next;
    DLevelScript *script;
    static FACSStack *head;
};
FACSStack *FACSStack::head;
namespace GC { void WriteBarrier(void *, void *) {} }
'''

tests = r'''
int main()
{
    auto &pool = GlobalACSStrings.Pool;
    std::mt19937 random(84613);
    constexpr int tag = STRPOOL_LIBRARYID_OR;
    for (unsigned n = 0; n < 512; ++n)
    {
        pool.assign(257, {});
        std::vector<int> a(n + 1);
        std::vector<unsigned> expected(pool.size());
        for (unsigned i = 1; i <= n; ++i)
        {
            unsigned value = random();
            if (i % 9 == 0) value = tag | (random() % 300);
            a[i] = int(value);
            if ((value & LIBRARYID_MASK) == tag && (value & ~LIBRARYID_MASK) < pool.size())
                expected[value & ~LIBRARYID_MASK] = 0x80000000;
        }
        GlobalACSStrings.MarkStringArray(a.data() + 1, n);
        for (size_t i = 0; i < pool.size(); ++i) assert(pool[i].LockCount == expected[i]);
    }

    std::vector<int> a{tag+1, tag+60, 19}, b{tag+3}, c{tag+4}, d(4097, tag+15);
    DLevelScript first(a), second(b), event(c), large(d);
    auto check = [&](DLevelScript *active, bool nested, unsigned size=100)
    {
        if (active) active->Start();
        FACSStack outer{nullptr, &event}, running{nested ? &outer : nullptr, active};
        FACSStack::head = active ? &running : nullptr;
        pool.assign(size, {9});
        markLocals();
        std::vector<unsigned> expected(size, 9);
        for (auto *s=controller.Scripts; s; s=s->next)
            for (int j=0; j<s->numlocalvars; ++j)
            {
                unsigned x = s->localvars[j];
                if (x >= tag && x-tag < size) expected[x-tag] |= 0x80000000;
            }
        for (unsigned i=0; i<size; ++i) assert(pool[i].LockCount == expected[i]);
        FACSStack::head = nullptr;
    };
    second.Link();
    first.Link();
    event.Link();
    check(&event, false, 16);
    assert(sleepingRoots.first == &first);
    event.Unlink();
    event.Link();
    c[0] = tag+9;
    check(&event, false);
    assert(pool[60].LockCount == 0x80000009u);
    check(&first, false);
    a[0] = tag+19;
    check(&event, false);
    second.PutFirst();
    check(&second, false);
    second.PutLast();
    check(&event, false);
    FACSStack outer{nullptr, &event};
    FACSStack::head = &outer;
    first.Start();
    a[0] = tag+22;
    check(&first, true);
    check(nullptr, false);
    check(&event, false);
    first.Unlink();
    check(&event, false);
    large.Link();
    event.PutFirst();
    check(&event, false);
    assert(sleepingRoots.first == nullptr);
    large.Unlink();
    check(&event, false);
    puts("ACS scalar reference matched 512 arrays, pool growth, script changes, nesting and overflow");
}
'''

source = '\n'.join([
    prefix, header[header.index('#define LIBRARYID_MASK'):header.index('\n', header.index('#define STRPOOL_LIBRARYID_OR'))],
    function('void ACSStringPool::MarkStringArray('),
    section('namespace\n{\n\tstruct ScriptStringRoots', 'struct FACSStack\n'),
    *(function('void DLevelScript::' + f + ' (') for f in ('Unlink', 'Link', 'PutLast', 'PutFirst')),
    'void DLevelScript::Start() { auto *controller = DACSThinker::ActiveThinker;',
    section('if (FACSStack::head || controller->Scripts', 'FACSStack stackobj(this);'), '}',
    'void markLocals() {', section("// Mark running scripts' local variables.", 'void FBehavior::StaticLockLevelVarStrings()'),
    tests,
])

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--asan', action='store_true')
    options = parser.parse_args()
    out = root / 'build/tests/acs-string-roots'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'roots.cpp').write_text(source, encoding='latin1')
    flags = ['/fsanitize=address', '/Zi'] if options.asan else []
    subprocess.run(['clang-cl', '/O2', '/std:c++latest', '/EHsc', '/nologo', *flags, 'roots.cpp'],
                   cwd=out, check=True)
    subprocess.run([out / 'roots.exe'], cwd=out, check=True)
