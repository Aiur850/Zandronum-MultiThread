"""Exercise the actual OpenGL qsort callback with independent list contexts."""
from pathlib import Path

source = Path('src/gl/scene/gl_drawinfo.cpp').read_text()
begin = source.index('static int __cdecl dicmp ')
end = source.index('\nvoid GLDrawList::Sort()', begin)
callback = source[begin:end]
header = Path('src/gl/scene/gl_drawinfo.h').read_text()
item_type = header[header.index('enum GLDrawItemType'):header.index('enum DrawListType')]
item = header[header.index('struct GLDrawItem'):header.index('struct SortNode')]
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
''' + item_type + item + r'''
struct FMaterial { int value; };
static_assert(sizeof(GLDrawItem) == 2 * sizeof(int));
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
  list.drawitems.emplace_back(GLDrawItemType(rng()%3),i);
  assert(!list.drawitems.back().outsideView);
 }
 auto reference=lists;
 // The original reference has no visibility flags. Mark some walls in
 // the parallel lists only, including walls sharing a sort key.
 for(auto &list:lists) for(auto &item:list.drawitems)
  item.outsideView = item.rendertype == GLDIT_WALL && (item.index % 3 != 0);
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
  assert(a.outsideView == (b.rendertype == GLDIT_WALL && (b.index % 3 != 0)));
 }
 std::cout << "90000 draw items: original qsort callback order identical across nine parallel lists\n";
}
'''
Path('build/tests/render_list_reference_test.cpp').write_text(prefix + callback + suffix)
