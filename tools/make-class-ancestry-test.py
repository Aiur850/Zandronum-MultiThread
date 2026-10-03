"""Extract production ancestry builder/predicate for differential tests and timings."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
header = (root/'src/dobjtype.h').read_text()
source = (root/'src/dobjtype.cpp').read_text()
old = subprocess.check_output(['git', 'show', '8aa1955:src/dobjtype.h'], cwd=root, text=True)
def query(text):
    start = text.index('\tbool IsAncestorOf (')
    return text[start:text.index('\tinline bool IsDescendantOf', start)]
start = source.index('void PClass::BuildAncestryIndex()')
builder = source[start:source.index('// A harmless non-NULL', start)]
prefix = r'''
#include "class_ancestry.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <unordered_map>
#include <vector>
template<class T> struct Array : std::vector<T> { unsigned Size() const { return unsigned(this->size()); } };
struct PClass {
    PClass *ParentClass = nullptr;
    ClassAncestry::Range Ancestry;
    static inline bool AncestryIndexReady = false;
    static Array<PClass*> m_Types;
    static void BuildAncestryIndex();
QUERY
REFERENCE
};
Array<PClass*> PClass::m_Types;
'''.replace('QUERY', query(header)).replace('REFERENCE', query(old).replace('IsAncestorOf', 'Reference'))
suffix = r'''
template<bool Indexed> double bench(std::vector<PClass> &types, bool mixed) {
    std::vector<unsigned> choices(1000000);
    std::mt19937 rng(123); for(auto &c:choices)c=rng()%types.size();
    auto start=std::chrono::steady_clock::now();size_t matches=0;
    for(int repeat=0;repeat<10;++repeat)for(size_t i=0;i<choices.size();++i) {
        const auto &base=types[mixed?choices[(i+1)%choices.size()]:0];
        auto object=&types[choices[i]];
        matches+=Indexed?base.IsAncestorOf(object):base.Reference(object);
    }
    static volatile size_t sink;sink=matches;
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}
int main() {
    uint64_t checks=0;std::mt19937 rng(12345);
    for(int trial=0;trial<150;++trial) {
        std::vector<PClass> types(160);
        PClass::AncestryIndexReady=false; PClass::m_Types.clear();
        for(size_t i=0;i<types.size();++i) {
            if(i && rng()%8)types[i].ParentClass=&types[rng()%i];
            PClass::m_Types.push_back(&types[i]);
        }
        PClass::BuildAncestryIndex();assert(PClass::AncestryIndexReady);
        for(auto &a:types) {
            assert(!a.IsAncestorOf(nullptr));
            for(auto &b:types){assert(a.IsAncestorOf(&b)==a.Reference(&b));++checks;}
        }
        // Invalidate before reparenting. Old intervals must not affect loading queries.
        PClass::AncestryIndexReady=false;types.back().ParentClass=&types[0];
        for(auto &a:types){assert(a.IsAncestorOf(&types.back())==a.Reference(&types.back()));++checks;}
        PClass::BuildAncestryIndex();assert(PClass::AncestryIndexReady);
        for(auto &a:types){assert(a.IsAncestorOf(&types.back())==a.Reference(&types.back()));++checks;}
        // A class outside the registry falls back even while the index is enabled.
        PClass outsider;outsider.ParentClass=&types[0];
        assert(types[0].IsAncestorOf(&outsider));assert(outsider.IsAncestorOf(&outsider));
        PClass::m_Types.push_back(&outsider);outsider.ParentClass=&outsider;
        PClass::BuildAncestryIndex();assert(!PClass::AncestryIndexReady);
        outsider.ParentClass=nullptr;PClass::m_Types.push_back(&outsider);
        PClass::BuildAncestryIndex();assert(!PClass::AncestryIndexReady);
        PClass::m_Types.pop_back();PClass foreign;outsider.ParentClass=&foreign;
        PClass::BuildAncestryIndex();assert(!PClass::AncestryIndexReady);
    }
    std::vector<int> parents(200000);
    for(int i=0;i<int(parents.size());++i)parents[i]=i-1;
    std::vector<ClassAncestry::Range> ranges;
    assert(ClassAncestry::Build(parents,ranges));assert(ranges[0].Contains(ranges.back()));
    assert(!ranges.back().Contains(ranges[0]));
    parents[0]=int(parents.size())-1;assert(!ClassAncestry::Build(parents,ranges));assert(ranges.empty());
    assert(!ClassAncestry::Build({-2},ranges));assert(!ClassAncestry::Build({2},ranges));
    assert(ClassAncestry::Build({},ranges));assert(ranges.empty());
    printf("ancestry oracle checks=%llu passed; 200000-deep chain and invalid forests passed\n",(unsigned long long)checks);
    std::vector<PClass> types(8192);PClass::m_Types.clear();
    for(size_t i=0;i<types.size();++i){if(i)types[i].ParentClass=&types[(i-1)/2];PClass::m_Types.push_back(&types[i]);}
    PClass::BuildAncestryIndex();assert(PClass::AncestryIndexReady);
    for(int repeat=0;repeat<5;++repeat)for(int mixed=0;mixed<2;++mixed) {
        double before=bench<false>(types,mixed),after=bench<true>(types,mixed);
        printf("mixed=%d reference_ms=%.3f indexed_ms=%.3f\n",mixed,before,after);
    }
}
'''
out=root/'build/tests/class-ancestry-test.cpp'
out.parent.mkdir(parents=True,exist_ok=True)
out.write_text(prefix+builder+suffix)
print(out)
