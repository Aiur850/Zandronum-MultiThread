"""Exercise the actual wall-batch Finish method with disjoint clipped columns."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
source = (root / 'src/r_parallel.cpp').read_text()
begin = source.index('void R_ParallelWall::Finish()')
pos = source.index('{', begin) + 1
depth = 1
while depth:
    depth += (source[pos] == '{') - (source[pos] == '}')
    pos += 1
prefix = r'''
#include <cassert>
#include <cstdio>
#include "../../src/render_workers.h"
#include "../../src/render_column.h"
std::vector<RenderColumn> wallColumns;
std::vector<uint8_t> wallReference;
bool wallActive=true,wallValidate=true;
struct Target { uint8_t *buffer;int height;int GetHeight(){return height;} uint8_t *GetBuffer(){return buffer;} } target;
Target *RenderTarget=&target;
unsigned checkedPixels=0;
void R_RecordRasterBatch(bool,unsigned pixels,unsigned checked){assert(pixels==checked);checkedPixels+=checked;}
void I_FatalError(const char *s){throw std::runtime_error(s);}
class R_ParallelWall { bool active=true;public:void Finish(); };
'''
test = r'''
int main() {
 std::vector<uint8_t> source(65536),cmap(256);
 for(size_t i=0;i<source.size();++i)source[i]=(i*37)&255;
 for(int i=0;i<256;++i)cmap[i]=255-i;
 for(int height : {65,128,255,1080}) for(int pitch : {256,320,333}) {
  std::vector<uint8_t> expected(pitch*height,42),actual(expected);
  target={actual.data(),height};wallColumns.clear();wallReference.clear();
  for(int x=0;x<251;++x) {
   int top=(x*19)%(height/2),count=height-top-(x%13);
   RenderColumn c{expected.data()+top*pitch+x,source.data(),cmap.data(),uint32_t(x*999),1234567u,count,pitch,16};
   DrawRenderColumn(c);c.dest=actual.data()+top*pitch+x;wallColumns.push_back(c);
  }
  for(auto c:wallColumns) for(int y=0;y<c.count;++y)wallReference.push_back(expected[c.dest-actual.data()+y*pitch]);
  R_ParallelWall batch;batch.Finish();assert(actual==expected);
 }
 std::printf("PASS: actual wall-band dispatcher, %u validated pixels, padding untouched\n",checkedPixels);
}
'''
out = root / 'build/tests/wall_band_test.cpp'
out.write_text(prefix + source[begin:pos] + test)
print(out)
