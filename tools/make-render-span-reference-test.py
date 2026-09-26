"""Generate a standalone test from the actual legacy C span drawer bodies."""
from pathlib import Path

source = Path('src/r_draw.cpp').read_text()
names = ['R_DrawSpanP_C', 'R_DrawSpanMaskedP_C', 'R_DrawSpanTranslucentP_C',
         'R_DrawSpanMaskedTranslucentP_C', 'R_DrawSpanAddClampP_C', 'R_DrawSpanMaskedAddClampP_C']
functions = []
for name in names:
    begin = source.index('void ' + name + ' (void)')
    brace = source.index('{', begin)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    functions.append(source[begin:end])
prefix = r'''
#include "../../src/render_span.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <random>
using BYTE = uint8_t;
using DWORD = uint32_t;
using dsfixed_t = uint32_t;
BYTE *dc_destorg;
const BYTE *ds_source, *ds_colormap;
DWORD *dc_srcblend, *dc_destblend;
DWORD ds_xfrac, ds_yfrac, ds_xstep, ds_ystep;
int ds_x1, ds_x2, ds_y, ds_xbits, ds_ybits;
int ylookup[1] = {0};
BYTE RGB32k[32][32][32];
'''
suffix = r'''
int main() {
 std::mt19937 rng(777);
 std::array<BYTE, 65536> texture;
 std::array<BYTE, 256> palette;
 std::array<DWORD, 256> fg, bg;
 std::array<BYTE, 4096> legacy, captured;
 for(auto &v:texture) v=BYTE(rng());
 for(auto &v:palette) v=BYTE(rng());
 for(auto &r:RGB32k) for(auto &g:r) for(auto &v:g) v=BYTE(rng());
 void(*original[])() = {R_DrawSpanP_C, R_DrawSpanMaskedP_C, R_DrawSpanTranslucentP_C,
  R_DrawSpanMaskedTranslucentP_C, R_DrawSpanAddClampP_C, R_DrawSpanMaskedAddClampP_C};
 void(*draw[])(const RenderSpan&) = {DrawRenderSpan<false,0>, DrawRenderSpan<true,0>,
  DrawRenderSpan<false,1>, DrawRenderSpan<true,1>, DrawRenderSpan<false,2>, DrawRenderSpan<true,2>};
 for(int mode=0;mode<6;++mode) for(int bits:{1,4,6,8}) for(int ybits:{1,5,6,8}) for(int run=0;run<100;++run) {
  unsigned alpha=rng()%65, beta=mode>=4?64:64-alpha;
  for(auto &v:fg) { unsigned r=rng()%256,g=rng()%256,b=rng()%256;
   v=((r*alpha)>>4)<<20 | ((g*alpha)>>4) | (((b*alpha)>>4)<<10);
   if(mode>=4 && alpha>0 && alpha<64) v &= 0x3feffbff; }
  for(auto &v:bg) { unsigned r=rng()%256,g=rng()%256,b=rng()%256;
   v=((r*beta)>>4)<<20 | ((g*beta)>>4) | (((b*beta)>>4)<<10); }
  for(auto &v:legacy) v=BYTE(rng());
  captured=legacy;
  ds_source=texture.data(); ds_colormap=palette.data(); dc_srcblend=fg.data(); dc_destblend=bg.data();
  ds_xfrac=rng(); ds_yfrac=rng(); ds_xstep=rng(); ds_ystep=rng();
  ds_xbits=bits; ds_ybits=ybits; ds_x1=0; ds_x2=run==0?0:4095; ds_y=0; dc_destorg=legacy.data();
  original[mode]();
  RenderSpan span{captured.data(),ds_source,ds_colormap,reinterpret_cast<const BYTE*>(RGB32k),
   dc_srcblend,dc_destblend,ds_xfrac,ds_yfrac,ds_xstep,ds_ystep,ds_x2+1,bits,ybits};
  draw[mode](span);
  assert(legacy==captured);
 }
 std::cout << "9600 original-source span comparisons passed (six modes, 16 sizes, varied alpha)\n";
}
'''
Path('build/tests/render_span_reference_test.cpp').write_text(prefix + '\n'.join(functions) + suffix)
