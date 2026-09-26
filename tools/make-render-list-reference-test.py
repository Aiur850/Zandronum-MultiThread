"""Exercise the actual OpenGL qsort callback with independent list contexts."""
from pathlib import Path

source = Path('src/gl/scene/gl_drawinfo.cpp').read_text()
begin = source.index('static int __cdecl dicmp ')
end = source.index('\nvoid GLDrawList::Sort()', begin)
callback = source[begin:end]
prefix = r'''
#include "../../src/render_workers.h"
#include <array>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <random>
#ifndef _MSC_VER
#define __cdecl
#endif
enum { GLDIT_FLAT, GLDIT_WALL, GLDIT_SPRITE, GLDIT_POLY };
struct FMaterial { int value; };
struct GLDrawItem { int rendertype, index; };
struct GLFlat { FMaterial *gltexture; int lightlevel; };
struct GLWall { FMaterial *gltexture; int lightlevel, flags; };
using GLSprite = GLFlat;
struct GLDrawList {
 std::vector<GLFlat> flats;
 std::vector<GLWall> walls;
 std::vector<GLSprite> sprites;
 std::vector<GLDrawItem> drawitems;
};
static thread_local GLDrawList *sortinfo;
'''
suffix = r'''
int main() {
 std::mt19937 rng(4545);
 std::array<FMaterial, 64> materials;
 std::array<GLDrawList, 9> lists;
 for(auto &list:lists) for(int i=0;i<10000;++i) {
  list.flats.push_back({&materials[rng()%64],int(rng()%256)});
  list.walls.push_back({&materials[rng()%64],int(rng()%256),int(rng()%256)});
  list.sprites.push_back({&materials[rng()%64],int(rng()%256)});
  list.drawitems.push_back({int(rng()%3),i});
 }
 auto reference=lists;
 for(auto &list:reference) {
  sortinfo=&list; qsort(list.drawitems.data(),list.drawitems.size(),sizeof(GLDrawItem),dicmp);
 }
 GetRenderWorkers().Run(lists.size(),[&](size_t i) {
  auto &list=lists[i]; sortinfo=&list;
  qsort(list.drawitems.data(),list.drawitems.size(),sizeof(GLDrawItem),dicmp);
 });
 for(size_t i=0;i<lists.size();++i) for(size_t j=0;j<lists[i].drawitems.size();++j) {
  const auto &a=lists[i].drawitems[j], &b=reference[i].drawitems[j];
  assert(a.rendertype==b.rendertype && a.index==b.index);
 }
 std::cout << "90000 draw items: original qsort callback order identical across nine parallel lists\n";
}
'''
Path('build/tests/render_list_reference_test.cpp').write_text(prefix + callback + suffix)
