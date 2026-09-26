"""Compare extracted original light setup with immutable worker calculations."""
from pathlib import Path
import subprocess
root = Path(__file__).resolve().parents[1]
def read(p):
    return (root / p).read_bytes().decode('latin1').replace('\r\n', '\n')
def function(text, signature):
    begin = text.index(signature)
    pos = text.index('{', begin) + 1
    depth = 1
    while depth:
        depth += (text[pos] == '{') - (text[pos] == '}')
        pos += 1
    return text[begin:pos] + '\n'
geo = read('src/gl/utility/gl_geometric.h')
geo = geo[geo.index('class Vector'):geo.index('class Matrix3x4')]
impl = read('src/gl/utility/gl_geometric.cpp')
impl = impl[impl.index('static Vector axis'):]
original = subprocess.check_output(['git', 'show', '8dec1bf:src/gl/dynlights/gl_dynlight1.cpp'], cwd=root).decode('latin1')
current = read('src/gl/dynlights/gl_dynlight1.cpp')
snap = read('src/gl/dynlights/gl_light_snapshot.h')
snap = snap[snap.index('class ADynamicLight;'):]
text = r'''
#include <cmath>
#include <cfloat>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include "../../src/render_workers.h"
#define FIXED2FLOAT(x) (float(x)/65536.0f)
struct vertex_t {float fx,fy;};
struct secplane_t {int a,b,c,d;};
'''
text += geo + impl
text += r'''
struct Target {bool visible=true;bool IsVisibleToPlayer(){return visible;}};
class ADynamicLight {
public:
 int x=0,y=0,z=0,red=0,green=0,blue=0,flags4=0;
 float radius=0;bool owned=false,subtractive=false;Target *target=nullptr;
 float GetRadius(){return radius;} int GetRed(){return red;} int GetGreen(){return green;} int GetBlue(){return blue;}
 bool IsSubtractive(){return subtractive;}
};
constexpr int MF4_ADDITIVE=1,GL_FUNC_REVERSE_SUBTRACT=1,GL_FUNC_ADD=2;
float gl_lights_size=1,gl_lights_intensity=1;
bool gl_lights_additive=false,gl_lights_checkside=true;
#define OVERRIDE_LIGHTS_SIZE_IF_NECESSARY
struct State {int equation;void BlendEquation(int e){equation=e;}} gl_RenderState;
float color[3];
void glColor3f(float r,float g,float b){color[0]=r;color[1]=g;color[2]=b;}
'''
text += snap + function(original, 'bool gl_SetupLight(')
for name in ['GLLightSnapshot gl_SnapshotLight(', 'GLPreparedLight gl_PrepareLight(',
             'void gl_LightCoordinates(', 'GLPreparedWallLight gl_PrepareWallLight(']:
    text += function(current, name)
text += r'''
int main() {
 std::vector<GLLightSnapshot> inputs;
 std::vector<GLPreparedLight> reference;
 Target target;
 for(int i=0;i<20000;++i) {
  Plane p;p.Init(float(i%5-2),float(i%7+1),float(i%3-1),float(i%151-75));
  ADynamicLight a;a.x=(i%701-350)*65536;a.y=(i%503-251)*65536;a.z=(i%401-200)*65536;
  a.radius=float(i%521);a.red=i%256;a.green=i*13%256;a.blue=i*71%256;
  a.owned=i%2;a.target=&target;target.visible=i%7!=0;a.flags4=i%3==0?MF4_ADDITIVE:0;a.subtractive=i%5==0;
  gl_lights_size=(i%4+1)*0.5f;gl_lights_intensity=(i%5+1)*0.25f;gl_lights_additive=i%11==0;gl_lights_checkside=i%3!=0;
  GLPreparedLight expected;
  expected.valid=gl_SetupLight(p,&a,expected.nearPt,expected.up,expected.right,expected.scale,i%33,i%2,i%17==0);
  expected.r=color[0];expected.g=color[1];expected.b=color[2];expected.subtractive=gl_RenderState.equation==GL_FUNC_REVERSE_SUBTRACT;
  reference.push_back(expected);inputs.push_back(gl_SnapshotLight(p,&a,i%33,i%2,i%17==0));
 }
 RenderWorkers workers(3);
 std::vector<GLPreparedLight> output(inputs.size());
 workers.Run(inputs.size(),[&](size_t i){output[i]=gl_PrepareLight(inputs[i]);});
 unsigned accepted=0;
 for(size_t i=0;i<output.size();++i) {
  auto &a=reference[i],&b=output[i];assert(a.valid==b.valid);
  if(!a.valid)continue;
  ++accepted;assert(a.scale==b.scale && a.r==b.r && a.g==b.g && a.b==b.b && a.subtractive==b.subtractive);
  assert(a.nearPt==b.nearPt && a.up==b.up && a.right==b.right);
 }
 std::printf("PASS: %zu original/snapshot lights (%u accepted), exact RGB/geometry/rejection\n",inputs.size(),accepted);
}
'''
out = root / 'build/tests/light_reference_test.cpp'
out.write_text(text)
print(out)
