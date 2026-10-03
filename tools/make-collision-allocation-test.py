"""Compile the actual old/new block iterators against identical synthetic block lists."""
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1]
def source(path, old=False):
    return (subprocess.check_output(['git', 'show', 'f9236a2:' + path], cwd=root).decode()
            if old else (root / path).read_text())
def iterator(old):
    header = source('src/p_local.h', old)
    header = header[header.index('class FBlockThingsIterator\n'):header.index('class FPathTraverse\n')]
    code = source('src/p_maputl.cpp', old)
    code = code[code.index('FBlockThingsIterator::FBlockThingsIterator()'):code.index('// FPathTraverse :: Intercepts')]
    code = re.sub(r'if \(ActorProfile::enabled\) \+\+ActorProfile::\w+;', '', code)
    return header + code
prefix = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
#define countof(x) (sizeof(x)/sizeof((x)[0]))
using fixed_t = int;
constexpr int MAPBLOCKSHIFT=7, MAPBLOCKSIZE=128;
struct AActor;
struct FBlockNode { AActor *Me; FBlockNode *NextActor, *NextBlock; FBlockNode **PrevBlock; };
struct AActor { int x,y; FBlockNode *BlockNode; };
int bmapwidth=4,bmapheight=4,bmaporgx=0,bmaporgy=0;
FBlockNode *blocklinks[16]{};
int GetSafeBlockX(int x) { return x >> 7; }
int GetSafeBlockY(int y) { return y >> 7; }
void clearbuf(int *p, size_t n, int v) { std::fill_n(p,n,v); }
struct FBoundingBox { int Top()const{return 511;} int Bottom()const{return 0;}
 int Left()const{return 0;} int Right()const{return 511;} };
#include "tarray.h"
static unsigned allocations;
void *M_Malloc(size_t n){++allocations;void*p=malloc(n?n:1);assert(p);return p;}
void *M_Realloc(void*p,size_t n){void*q=realloc(p,n?n:1);assert(q);return q;}
void M_Free(void*p){free(p);}

'''
test = r'''
int main() {
 { allocations=0;original::FBlockThingsIterator old(0,0,0,0);assert(allocations==1); }
 { allocations=0;current::FBlockThingsIterator now(0,0,0,0);assert(allocations==0); }
 { allocations=0;current::FBlockThingsIterator now(FBoundingBox{});assert(allocations==0); }

 for(int n : {0,1,9,10,11,63,64,65,200,1000}) {
  std::vector<AActor> actors(n); std::vector<FBlockNode> nodes(n*16);
  for(int b=0;b<16;++b) {
   blocklinks[b]=n?&nodes[b*n]:nullptr;
   for(int i=0;i<n;++i) {
    actors[i].x=(i*83)%512;actors[i].y=(i*173)%512;
    auto &q=nodes[b*n+i];q.Me=&actors[i];q.NextActor=i+1<n?&nodes[b*n+i+1]:nullptr;
    q.NextBlock=&q;q.PrevBlock=&actors[i].BlockNode;
   }
  }
  for(bool center : {false,true}) for(int lo : {-1,0,1}) {
   original::FBlockThingsIterator a(lo,lo,4,4);
   current::FBlockThingsIterator b(lo,lo,4,4), nested(0,0,3,3);
   int count=0;
   for(;;) { auto x=a.Next(center),y=b.Next(center);assert(x==y);if(!x)break;
    nested.Next(false);++count;assert(count<=n*16);
   }
   assert(center || count==n);
  }
 }
 puts("Original/current collision traversal agrees: overflow, duplicates, bounds, center-only, nested iterators");
}
'''
out = root / 'build/tests/collision_allocation_test.cpp'
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(prefix + '\nnamespace original {\n' + iterator(True) + '\n}\nnamespace current {\n' + iterator(False) + '\n}\n' + test)
print(out)
