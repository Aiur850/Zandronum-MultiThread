"""Compare extracted billboard and light code against 2766407 with a tiny synthetic world.

Run with Python 3 from a checkout with git history and a C++20 compiler
(VS x64 environment with clang-cl, or c++ on Unix). No game assets needed.
"""
import os
from pathlib import Path
import subprocess

root = next(p for p in Path(__file__).resolve().parents if (p / 'src/gl/scene/gl_sprite.cpp').is_file())


def source(path, baseline=False):
    path = 'src/gl/' + path
    if baseline:
        return subprocess.check_output(['git', 'show', '27664077aa11:' + path],
                                       cwd=root, text=True, encoding='latin1')
    return (root / path).read_text(encoding='latin1')


def function(text, signature):
    start = text.index(signature)
    return text[start:text.index('\n}', start) + 2]


code = r'''
#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <random>
#define PI 3.14159265358979323846
#define DEG2RAD(d) ((d)*PI/180.f)
''' + source('utility/gl_geometric.h').replace('#include "r_defs.h"',
        'struct vertex_t { float fx,fy; }; struct secplane_t;') + r'''
struct View
{
    struct
    {
        float Yaw, Pitch;
    } mAngles;
};
struct Quad
{
    Vector v[4];
};
using fixed_t = int;
using angle_t = unsigned;
enum
{
    FlickerLight,
    RandomFlickerLight,
    PointLight,
    SectorLight,
    PulseLight,
    ANGLETOFINESHIFT = 19
};
int finecosine[8192], finesine[8192], validcount, calls;
int FixedMul(int x, int y) { return int((long long)x * y >> 16); }
int FLOAT2FIXED(float x) { return int(x * 65536.f); }
float FIXED2FLOAT(int x) { return x / 65536.f; }
#define OVERRIDE_LIGHTS_SIZE_IF_NECESSARY const float gl_lights_size = 1.25f;
struct subsector_t
{
    int sector;
} world[2048];
subsector_t *R_PointInSubsector(int x, int y)
{
    ++calls;
    return &world[(((unsigned(x) >> 10) * 313 + unsigned(y)) >> 8) % 2048];
}
struct FLightNode
{
    void *lightsource;
    FLightNode *nextTarget;
    FLightNode **prevTarget, *nextLight, **prevLight;
    void *targ;
};
struct {
    FLightNode nodes[1600];
    unsigned count;
    FLightNode *GetNew() { return &nodes[count++]; }
} freelist;
FLightNode *DeleteLightNode(FLightNode *n) { return n->nextTarget; }
struct side_t {};
side_t sides[1200];
auto *subsectors = world;
constexpr int numsubsectors = 2048;
std::unique_ptr<FLightNode *[]> lightSlots;
struct AActor
{
    int x, y, z;
    unsigned angle;
    int bob;
    int GetBobOffset() { return bob; }
};
struct Light
{
    int x, y, z, radius, m_offX, m_offY, m_offZ, PrevX, PrevY, PrevZ, Sector, lighttype, m_intensity[2],
        active;
    float m_currentIntensity;
    AActor *target;
    subsector_t *subsector;
    FLightNode *touching_sides, *touching_subsectors;
    int collected;
    float distance;
    bool IsActive() { return active; }
    void CollectWithinRadius(subsector_t *s, float d)
    {
        collected = s->sector;
        distance = d;
    }
    bool operator==(const Light &) const = default;
};
'''

# Existing slots still require cleanup after switching to an unlit state.
actor = function(source('dynlights/gl_dynlight.cpp'), 'void gl_SetActorLights(')
code += r'''
struct State { short Light; };
struct Slots { unsigned count; unsigned Size() { return count; } };
struct Actor { State *state; Slots dynamiclights; };
bool entersLightLoop(Actor *actor,bool l) {
    bool entered=false;
    [&] {
''' + actor[actor.index('gl_GetActorLights(actor);') + len('gl_GetActorLights(actor);'):actor.index('unsigned int count = 0;')] + r'''
        entered=true;
    }();
    return entered;
}
'''

for name, baseline in [('old', True), ('current', False)]:
    sprite = source('scene/gl_sprite.cpp', baseline)
    light = source('dynlights/a_dynlight.cpp', baseline)
    code += '\nnamespace ' + name + ' {\n'
    if baseline:
        draw = function(sprite, 'void GLSprite::Draw(')
        start = draw.index('float xcenter')
        end = draw.index('\n', draw.index('v4 = mat * Vector', start))
        code += r'''
    Quad billboard(const View *GLRenderer,float x1,float y1,float z1,float x2,float y2,float z2) {
        Quad q;
        auto &[v1,v2,v3,v4]=q.v;
''' + draw[start:end] + '\n        return q;\n    }\n'
        code += 'struct ADynamicLight : Light { void UpdateLocation(); void LinkLight(); };\n'
    else:
        code += r'''
    struct GLSprite { float x1,y1,z1,x2,y2,z2; struct Quad; };
    const View *GLRenderer;
''' + function(sprite, 'static const Matrix3x4 &BillboardRotation(') + '\n'
        code += function(sprite, 'struct GLSprite::Quad') + r''';
    Quad billboard(const View *view,float x1,float y1,float z1,float x2,float y2,float z2) {
        GLRenderer = view;
        GLSprite::Quad q;
        q.Prepare(GLSprite{x1,y1,z1,x2,y2,z2}, &BillboardRotation());
        return {{q.v1,q.v2,q.v3,q.v4}};
    }
    struct ADynamicLight : Light {
        struct LinkIndex;
        void UpdateLocation();
        void LinkLight(subsector_t *start = nullptr);
        void CollectWithinRadius(subsector_t *s, float d, LinkIndex &) { Light::CollectWithinRadius(s,d); }
    };
''' + function(light, 'struct ADynamicLight::LinkIndex') + ';\n'
    for method in ('UpdateLocation', 'LinkLight'):
        code += function(light, 'void ADynamicLight::' + method + '(') + '\n'
    code += '}\n'

code += r'''
int main()
{
    State unlit{0}, lit{1};
    Actor actor{&unlit, {0}};
    if (entersLightLoop(&actor, false) || !entersLightLoop(&actor, true)) return 1;
    actor.state = &lit;
    if (!entersLightLoop(&actor, false)) return 1;
    actor.state = &unlit;
    actor.dynamiclights.count = 1;
    if (!entersLightLoop(&actor, false)) return 1;
    actor.state = nullptr;
    if (entersLightLoop(&actor, true)) return 1;

    // More targets than index slots, with repeats and two independent lists.
    current::ADynamicLight test{};
    FLightNode *threads[1200]{}, *heads[2]{};
    for (int pass=0; pass<3; ++pass)
    {
        if (pass == 1) lightSlots.reset(new FLightNode *[numsubsectors + 1200]());
        if (pass == 2) lightSlots.reset();
        current::ADynamicLight::LinkIndex index;
        for (auto *h : heads) index.Mark<side_t>(h);
        for (int j=0; j<1200; ++j)
        {
            int i = pass == 1 ? 1199-j : j;
            if (pass == 2 && i % 5 == 0) continue;
            index.Add(threads[i], &sides[i], &test, heads[i%2]);
            index.Add(threads[i], &sides[i], &test, heads[i%2]);
        }
        if (freelist.count != 1200) return 1;
        for (int k=0; k<2; ++k)
        {
            auto **prev = &heads[k];
            for (int i=1198+k; i>=0; i-=2)
            {
                auto *node = *prev;
                if (node != threads[i] || node->prevTarget != prev || node->prevLight != &threads[i] ||
                    node->targ != &sides[i] || node->nextLight ||
                    node->lightsource != ((pass == 2 && i % 5 == 0) ? nullptr : &test)) return 1;
                prev = &node->nextTarget;
            }
            if (*prev) return 1;
        }
    }
    std::mt19937 rng(323);
    auto xy = [&]() { return int(rng() % 2000000000) - 1000000000; };
    for (int i = 0; i < 8192; ++i)
    {
        finecosine[i] = int(65536. * cos(i * 2 * PI / 8192));
        finesine[i] = int(65536. * sin(i * 2 * PI / 8192));
    }
    for (int i = 0; i < 2048; ++i) world[i].sector = i;
    int before = 0, after = 0;
    View v{};
    for (int i = 0; i < 50000; ++i)
    {
        // Repeated angles, single-axis changes, and returning from a different view.
        switch (i % 8)
        {
        case 0:
            v = {{0.f, -0.f}};
            break;
        case 1:
            v = {{-0.f, 0.f}};
            break;
        case 2:
            v.mAngles.Yaw = float(xy()) / 1500000;
            break;
        case 4:
            v.mAngles.Pitch = float(xy()) / 12000000;
            break;
        case 6:
            v.mAngles.Pitch = (i & 8) ? 90.f : -90.f;
            break;
        }
        float a[6];
        for (auto &x : a) x = i % 11 ? float(xy()) / 32000 : (rng() % 2 ? 0.f : -0.f);
        auto draw = [&](auto f) { return f(&v, a[0], a[1], a[2], a[3], a[4], a[5]); };
        auto q = draw(old::billboard), r = draw(current::billboard);
        for (int j = 0; j < 4; ++j)
            if (memcmp(&q.v[j][0], &r.v[j][0], 3 * sizeof(float)))
            {
                printf("Billboard mismatch at %d, vertex %d\n", i, j);
                return 1;
            }
        old::ADynamicLight b{};
        current::ADynamicLight c{};
        AActor owner{xy(), xy(), xy(), unsigned(rng()), xy() >> 12};
        b.x = xy();
        b.y = xy();
        b.z = xy();
        b.active = rng() % 4;
        b.target = rng() % 4 ? &owner : nullptr;
        b.lighttype = rng() % 5;
        b.m_intensity[1] = rng() % 256;
        b.m_currentIntensity = float(rng() % 256);
        b.m_offX = i % 2 ? xy() / 100 : 0;
        b.m_offZ = i % 3 ? xy() / 100 : 0;
        b.m_offY = xy() / 200;
        static_cast<Light &>(c) = b;
        for (int step = 0; step < 4; ++step)
        {
            if (step == 2)
            {
                owner.x = xy();
                owner.angle = rng();
                owner.bob = xy() >> 12;
            }
            validcount = calls = 0;
            if (step == 3)
                b.LinkLight();
            else
                b.UpdateLocation();
            int count = validcount, reads = calls;
            before += calls;
            validcount = calls = 0;
            if (step == 3)
                c.LinkLight();
            else
                c.UpdateLocation();
            after += calls;
            if (static_cast<const Light &>(b) != static_cast<const Light &>(c) || validcount != count ||
                calls > reads)
            {
                printf("Light mismatch at %d, step %d\n", i, step);
                return 1;
            }
        }
    }
    printf("Matched 50000 quads and 200000 light steps. Subsector queries %d -> %d\n", before, after);
    return after >= before;
}
'''

if __name__ == '__main__':
    out = root / 'build/tests/visual-updates'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'test.cpp').write_text(code, encoding='latin1')
    if os.name == 'nt':
        cmd = ['clang-cl', '/nologo', '/std:c++20', '/EHsc', '/fp:precise', 'test.cpp', '/Fe:test.exe']
    else:
        cmd = ['c++', '-std=c++20', '-ffp-contract=off', 'test.cpp', '-o', 'test.exe']
    subprocess.run(cmd, cwd=out, check=True)
    subprocess.run([str(out / 'test.exe')], cwd=out, check=True)
