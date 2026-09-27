"""Extract production blend/alpha state code for an independent fake-driver oracle."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
header = (root / 'src/gl/renderer/gl_renderstate.h').read_text()
source = (root / 'src/gl/renderer/gl_renderstate.cpp').read_text()

def function(text, signature):
    start = text.index(signature)
    begin = text.index('{', start)
    depth = 1
    end = begin + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]

declarations = header[header.index('struct FStateAttr'):header.index('extern FRenderState')]
apply = source[source.index('void FRenderState::Apply(bool'):source.index('\tif (forcenoshader || !ApplyShader())')]+ '}\n'
code = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
constexpr int GL_SRC_ALPHA=1, GL_ONE_MINUS_SRC_ALPHA=2, GL_GEQUAL=3,
    GL_FUNC_ADD=4, GL_ALPHA_TEST=5;
bool gl_direct_state_change=true;
struct PalEntry { int d; };
struct State {
    int src=1,dst=2,func=3,eq=4;
    float threshold=.5f;
    bool alpha=true;
    bool operator==(const State& b) const {
        return src==b.src && dst==b.dst && func==b.func && eq==b.eq &&
            threshold==b.threshold && alpha==b.alpha;
    }
} driver;
uint64_t calls=0;
void glBlendFunc(int src,int dst) { ++calls; driver.src=src;driver.dst=dst; }
void glAlphaFunc(int func,float threshold) { ++calls;driver.func=func;driver.threshold=std::clamp(threshold,0.f,1.f); }
void glBlendEquation(int eq) { ++calls;driver.eq=eq; }
void glEnable(int flag) { assert(flag==GL_ALPHA_TEST);++calls;driver.alpha=true; }
void glDisable(int flag) { assert(flag==GL_ALPHA_TEST);++calls;driver.alpha=false; }
'''+declarations+'\nint FStateAttr::ChangeCounter=0;\n'+function(source,'void FRenderState::Reset()')+'\n'+apply+r'''
int main() {
    FRenderState cache;
    State desired,expected=driver;
    std::mt19937 rng(12345);
    for(unsigned i=0;i<200000;++i) {
        switch(rng()%9) {
        case 0: {
            const int src=rng()%5,dst=rng()%5;
            cache.BlendFunc(src,dst);desired.src=src;desired.dst=dst;
            if(gl_direct_state_change) { expected.src=src;expected.dst=dst; }
            break;
        }
        case 1: {
            const int func=rng()%4;const float threshold=float(int(rng()%9)-2)/4;
            cache.AlphaFunc(func,threshold);desired.func=func;desired.threshold=threshold;
            if(gl_direct_state_change) { expected.func=func;expected.threshold=std::clamp(threshold,0.f,1.f); }
            break;
        }
        case 2:
            desired.alpha=rng()%2;cache.EnableAlphaTest(desired.alpha);
            if(gl_direct_state_change) expected.alpha=desired.alpha;
            break;
        case 3:
            desired.eq=rng()%4;cache.BlendEquation(desired.eq);
            if(gl_direct_state_change) expected.eq=desired.eq;
            break;
        case 4:
            cache.Apply();
            if(!gl_direct_state_change) { expected=desired;expected.threshold=std::clamp(expected.threshold,0.f,1.f); }
            break;
        case 5: gl_direct_state_change=!gl_direct_state_change;break;
        case 6: cache.Reset();desired=State{};break;
        case 7:
            // A new context/raw initialization invalidates previous submissions.
            driver=expected=State{int(rng()%5),int(rng()%5),int(rng()%4),int(rng()%4),.25f,bool(rng()%2)};
            cache.InvalidateBlendState();break;
        case 8: cache.InvalidateBlendState();break;
        }
        assert(driver==expected);
    }
    for(bool direct:{false,true}) {
        gl_direct_state_change=direct;cache.Reset();calls=0;
        for(unsigned i=0;i<10000;++i) {
            cache.BlendFunc(1,2);cache.AlphaFunc(3,.5f);cache.EnableAlphaTest(true);cache.BlendEquation(4);cache.Apply();
        }
        assert(calls==4);
        printf("PASS duplicate submissions direct=%d requests=40000 driver_calls=%llu\n",direct,(unsigned long long)calls);
    }
    printf("PASS 200000 state transitions against independent driver oracle\n");
}
'''
path = root / 'build/tests/gl-state-test.cpp'
path.parent.mkdir(parents=True, exist_ok=True)
path.write_text(code)
print(path)
