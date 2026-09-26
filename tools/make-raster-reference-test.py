"""Extract original wall/slope drawers and current snapshot kernels for comparison."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', '8dec1bf:src/r_plane.cpp'], cwd=root).decode()
current = (root / 'src/r_plane.cpp').read_text()
def function(text, signature):
    begin = text.index(signature)
    pos = text.index('{', begin) + 1
    depth = 1
    while depth:
        depth += (text[pos] == '{') - (text[pos] == '}')
        pos += 1
    return text[begin:pos]
prefix = r'''
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include "../../src/render_workers.h"
#include "../../src/render_column.h"
using BYTE=uint8_t; using DWORD=uint32_t; using SQWORD=int64_t;
using fixed_t=int; using real64=double; using uint32=uint32_t; using int32=int32_t;
#include "../../src/xs_Float.h"
using FVector3=std::array<float,3>;
constexpr int MAXWIDTH=4096, FRACBITS=16, FRACUNIT=65536, NUMCOLORMAPS=32, COLORMAPSHIFT=8, MAXLIGHTVIS=24*FRACUNIT;
#define STACK_ARGS
#define GETPALOOKUP(v,s) std::clamp(((s)-std::min(MAXLIGHTVIS,(v)))>>FRACBITS,0,NUMCOLORMAPS-1)
FVector3 plane_sz,plane_su,plane_sv;
float planelightfloat;
int centery=100,centerx=100,pviewx,pviewy,ds_xbits,ds_ybits,planeshade;
bool plane_shade;
int spanend[MAXWIDTH],ylookup[MAXWIDTH];
BYTE *dc_destorg,*ds_source,*ds_colormap,*tiltlighting[MAXWIDTH];
struct Map { BYTE *Maps; } cmap;
Map *basecolormap=&cmap;
'''
struct = current[current.index('struct TiltedSnapshot'):current.index('static void CalcTiltedLightingSnapshot')]
text = prefix + function(old, 'void STACK_ARGS R_CalcTiltedLighting (') + '\n'
text += function(old, 'void R_MapTiltedPlane (') + '\n' + struct
text += function(current, 'static void CalcTiltedLightingSnapshot(') + '\n'
text += function(current, 'static void DrawTiltedSnapshot(') + '\n'
text += r'''
int main() {
 std::vector<BYTE> source(65536),maps(32*256);
 for(size_t i=0;i<source.size();++i)source[i]=(i*37+i/13)&255;
 for(size_t i=0;i<maps.size();++i)maps[i]=(i*13+i/256)&255;
 cmap.Maps=maps.data();ds_colormap=maps.data();ds_source=source.data();
 std::vector<TiltedSnapshot> jobs;
 std::vector<std::vector<BYTE>> expected,actual;
 expected.reserve(3000);actual.reserve(3000);jobs.reserve(3000);
 for(int bits : {1,3,6,8}) for(int count : {1,2,15,16,17,31,32,33,127,1023})
 for(int shade : {0,8,31,40}) for(int variant=0;variant<4;++variant) {
  expected.emplace_back(count);actual.emplace_back(count);
  const int y=90,x=80;
  ds_xbits=ds_ybits=bits;plane_shade=variant!=0;planeshade=shade*FRACUNIT;
  plane_sz={variant==2 ? -0.00001f : 0.00001f,0.00003f,1.1f};
  plane_su={32123.25f,45321.0f,-1200000.0f};plane_sv={-76543.0f,98765.0f,2300000.0f};
  planelightfloat=variant==3?3000000.0f:700000.0f;pviewx=-23456;pviewy=78901;
  spanend[y]=x+count-1;ylookup[y]=-x;dc_destorg=expected.back().data();
  std::fill_n(tiltlighting,MAXWIDTH,ds_colormap);
  R_MapTiltedPlane(y,x);
  jobs.push_back({plane_sz,plane_su,plane_sv,planelightfloat,y,x,x+count-1,centerx,centery,
   ds_xbits,ds_ybits,planeshade,pviewx,pviewy,plane_shade,ds_source,actual.back().data(),cmap.Maps,ds_colormap});
 }
 RenderWorkers workers(3);
 workers.Run(jobs.size(),[&](size_t i){DrawTiltedSnapshot(jobs[i]);});
 assert(expected==actual);
 for(int bits : {1,8,16,24,31}) for(int count : {1,2,63,1080}) {
  std::vector<BYTE> a(count*8,0),b(a);
  RenderColumn c{b.data(),source.data(),maps.data(),0x12345678u,0x76543210u,count,8,bits};
  // Restrict source indexes to the allocated texture range.
  if(bits<16)continue;
  auto frac=c.frac;
  for(int i=0;i<count;++i){a[i*8]=c.colormap[c.source[frac>>bits]];frac+=c.step;}
  workers.Run(1,[&](size_t){DrawRenderColumn(c);});assert(a==b);
 }
 std::printf("PASS: %zu original/snapshot slope cases and wall columns\n",jobs.size());
}
'''
out = root / 'build/tests/raster_reference_test.cpp'
out.write_text(text)
print(out)
