"""Bitwise differential checks of extracted original/current sprite lighting.

Compiles the production iterator and grid, with small actor/light fixtures. Checks
both light lists, ordering, self/side filters, desaturation, coordinate wrap,
small-list fallback, oversized lights, and invalidation between rendered views.
"""
from pathlib import Path
import subprocess
def function(source, signature):
    start=source.index(signature)
    brace=source.index('{',start)
    depth=1
    end=brace+1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}')
        end+=1
    return source[start:end]


ROOT = Path(__file__).resolve().parents[1]
path = 'src/gl/scene/gl_spritelight.cpp'
old = subprocess.check_output(['git', 'show', 'f9236a2:'+path], cwd=ROOT).decode()
new = (ROOT/path).read_text()
fixture = r'''
#include <cstdio>
#include <cstring>
#include <cassert>
#include <random>
#include <limits>
#include "gl/scene/gl_lightgrid.h"
typedef int32_t fixed_t;
#define FIXED2FLOAT(x) (float(x) / 65536.f)
#define OVERRIDE_LIGHTS_SIZE_IF_NECESSARY
const unsigned MF2_DORMANT=1, MF4_DONTLIGHTSELF=2;
const int CM_DESAT31=31;
float gl_lights_size=1, gl_lights_intensity=1;
struct FVector3 {
 float x,y,z;
 FVector3(float a,float b,float c):x(a),y(b),z(c){}
 float Length() const { return std::sqrt(x*x+y*y+z*z); }
};
struct AActor {};
struct ADynamicLight {
 fixed_t x,y,z; unsigned flags2,flags4; AActor*target;
 float radius; int r,g,b; bool subtractive;
 float GetRadius() const { return radius; }
 int GetRed() const { return r; } int GetGreen() const { return g; }
 int GetBlue() const { return b; } bool IsSubtractive() const { return subtractive; }
};
struct FLightNode { ADynamicLight*lightsource; FLightNode*nextLight; };
struct subsector_t { FLightNode*lighthead[2]; };
struct line_t { fixed_t x; };
int P_PointOnLineSide(fixed_t x,fixed_t,line_t*l) { return x<l->x; }
'''
helpers = new[new.index('namespace\n{'):new.index('//==========================================================================')]
parts = [fixture, helpers,
    function(old, 'bool gl_GetSpriteLight(').replace('gl_GetSpriteLight(', 'Baseline_GetSpriteLight(', 1),
    function(new, 'bool gl_GetSpriteLight('), r'''
int main() {
 std::mt19937 rng(70891); AActor selves[3]; unsigned checks=0;
 for(unsigned trial=0;trial<300;++trial) {
  unsigned n = trial<6 ? unsigned[]{0,1,63,64,65,66}[trial] : 65+rng()%1600;
  std::vector<ADynamicLight> lights(n); std::vector<FLightNode> nodes(n);
  subsector_t sub = {}; unsigned split=n ? rng()%(n+1):0;
  for(unsigned i=0;i<n;++i) {
   auto &l=lights[i]; l.x=int32_t(rng()); l.y=int32_t(rng()); l.z=int32_t(rng());
   if(trial%3==0) { l.x/=32; l.y/=32; l.z/=1024; }
   if(trial%3==1) { l.x=int32_t(uint32_t(INT32_MAX)+rng()%65536); l.y=0; l.z=0; }
   l.flags2=rng()%9==0?MF2_DORMANT:0; l.flags4=rng()%3==0?MF4_DONTLIGHTSELF:0;
   l.target=&selves[rng()%3]; l.radius=float(rng()%1025)/2;
   if(i%13==0) l.radius=4096; if(i%31==0) l.radius=0;
   if(i%97==0) l.radius=-1; if(i%101==0) l.radius=std::numeric_limits<float>::infinity();
   if(i%103==0) l.radius=std::numeric_limits<float>::quiet_NaN();
   l.r=rng()%256; l.g=rng()%256; l.b=rng()%256; l.subtractive=rng()%4==0;
   nodes[i]={&l, i+1<n && i+1!=split ? &nodes[i+1] : nullptr};
  }
  sub.lighthead[0]=split ? &nodes[0]:nullptr;
  sub.lighthead[1]=split<n ? &nodes[split]:nullptr;
  for(int view=0;view<3;++view) {
   gl_lights_size = view==0 ? 1.f : view==1 ? .125f : 8.f;
   gl_lights_intensity = view==2 ? 1.7f : 1.f;
   // Move/resize lights between views while retaining list/subsector addresses.
   if(view) for(auto &l:lights) { l.x=int32_t(uint32_t(l.x)+196608); l.radius*=.9f; }
   FScopedSpriteLightCache scope;
   for(unsigned q=0;q<400;++q) {
    fixed_t x=int32_t(rng()),y=int32_t(rng()),z=int32_t(rng());
    if(n && q%4!=0) {
     auto&l=lights[rng()%n]; x=l.x; y=l.y; z=l.z;
     if(q%4==1) x=int32_t(uint32_t(x)+uint32_t(int(rng()%67108865)-33554432));
     if(q%4==2) { x=int32_t(uint32_t(x)+16777216); y=int32_t(uint32_t(y)+1); }
    }
    AActor*self=q%5==0?nullptr:&selves[rng()%3]; line_t line={int32_t(rng())};
    line_t*lp=q%3?nullptr:&line; int side=rng()%2, desat=int(rng()%36)-2;
    float a[3],b[3]; bool ca=Baseline_GetSpriteLight(self,x,y,z,&sub,desat,a,lp,side);
    bool cb=gl_GetSpriteLight(self,x,y,z,&sub,desat,b,lp,side);
    if(ca!=cb || std::memcmp(a,b,sizeof(a))) {
     std::printf("Mismatch trial=%u view=%d query=%u\n",trial,view,q); return 1;
    }
    if(q%40==0) {
     { FScopedSpriteLightCache nested;
       float c[3];bool cc=gl_GetSpriteLight(self,x,y,z,&sub,desat,c,lp,side);
       assert(cc==ca && std::memcmp(a,c,sizeof(a))==0);
     }
     assert(SpriteLightCacheActive);
     float c[3];bool cc=gl_GetSpriteLight(self,x,y,z,&sub,desat,c,lp,side);
     assert(cc==ca && std::memcmp(a,c,sizeof(a))==0);
    }
    ++checks;
   }
  }
  assert(!SpriteLightCacheActive && SpriteLightCaches.empty());
  float a[3],b[3];
  bool ca=Baseline_GetSpriteLight(nullptr,0,0,0,&sub,0,a,nullptr,0);
  bool cb=gl_GetSpriteLight(nullptr,0,0,0,&sub,0,b,nullptr,0);
  assert(ca==cb && std::memcmp(a,b,sizeof(a))==0);
  assert(SpriteLightCaches.empty());
 }
 // Reuse hint slots across different subsectors and force map rehashes.
 // Revisit earlier grids after slot collisions and cache growth.
 {
  FScopedSpriteLightCache scope;
  std::vector<subsector_t> views(1024);
  ADynamicLight light = {};
  light.radius=8; light.r=170; light.b=48;
  std::vector<FLightNode> nodes(65);
  for (unsigned i=0;i<nodes.size();++i)
   nodes[i]={&light, i+1<nodes.size() ? &nodes[i+1] : nullptr};
  for (unsigned j=0;j<views.size();++j) views[j].lighthead[j%2]=&nodes[j%3];
  for (int pass=0;pass<2;++pass) {
   for (unsigned j=0;j<views.size();++j) {
    auto *sub=&views[pass?views.size()-j-1:j];
    float a[3],b[3];
    bool expected=Baseline_GetSpriteLight(nullptr,0,0,0,sub,0,a,nullptr,0);
    for (int rep=0;rep<3;++rep) {
     bool got=gl_GetSpriteLight(nullptr,0,0,0,sub,0,b,nullptr,0);
     assert(got==expected && std::memcmp(a,b,sizeof(a))==0);
     ++checks;
    }
   }
  }
 }
 std::printf("PASS: %u bitwise sprite-light comparisons\n",checks);
}
'''.replace('unsigned[]{0,1,63,64,65,66}[trial]', '(trial==0?0:trial==1?1:61+trial)')]
(ROOT/'build/sprite-light-test.cpp').write_text('\n'.join(parts))
