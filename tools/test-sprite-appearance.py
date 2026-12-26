"""Exercise OpenGL projection guards and Vulkan deferred sprite submission.

Run python tools/test-sprite-appearance.py [compiler] in a developer shell.
Extracts the real eligibility, insert and resolve paths. Projection, material
uploads and appearance calculation are instrumented stand-ins. Use game
replay comparisons to check the final rendered pixels.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def extract(source):
    def block(marker):
        first = source.rindex('#ifdef ZAN_HAS_VULKAN', 0, source.index(marker))
        return source[first:source.index('#endif', first) + len('#endif')]

    enum_start = source.index('enum HWRenderStyle')
    gl_start = source.index('static bool GetOpenGLSpriteView(')
    gl_end = source.index('\n}', gl_start) + 2
    return (HEADER + GL_DRIVER + source[gl_start:gl_end] + GL_TEST +
            source[enum_start:source.index('};', enum_start) + 2] +
            SUBMIT + block('deferredFrac = ticFracToUse') +
            RESOLVE + block('PrepareAppearance(actor, actor->Sector') + MAIN)


HEADER = r"""
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstdint>

#define ZAN_HAS_VULKAN
using fixed_t = int;
int FixedMul(int a, int b) { return int((int64_t(a) * b) >> 16); }
constexpr int STYLEF_TransSoulsAlpha = 1, GLDL_TRANSLUCENT = 0;
namespace zanvk { bool enabled; bool Active() { return enabled; } }
namespace GLPortal { int renderdepth; }
struct { bool mCurrentPortal; int gl_spriteindex; } renderer, *GLRenderer = &renderer;
bool gl_fixedcolormap;
int rendered_sprites;
struct sector_t {
    struct Extra {
        struct {
            struct { int count; int Size() const { return count; } } lightlist;
        } XFloor;
    } *e;
};
struct AActor {
    sector_t *Sector;
    int alpha;
    struct { int Flags; } RenderStyle;
    int PrevX = 9, PrevY = -200, PrevZ = 117, x = -71, y = 119, z = -118;
};
struct Sprite;
struct DrawInfo {
    struct List {
        void AddSprite(Sprite *);
    } drawlists[1];
} info, *gl_drawinfo = &info;
struct Material {
    int lookups;
    bool transparent;
    bool GetTransparent() { ++lookups; return transparent; }
};
"""

GL_DRIVER = r"""
#include <array>
using GLint = int;
constexpr int GL_TEXTURE0 = 100, GL_TEXTURE7 = 107, GL_ACTIVE_TEXTURE = 1;
constexpr int GL_TEXTURE_MATRIX = 2, GL_MODELVIEW_MATRIX = 3, GL_PROJECTION_MATRIX = 4;
namespace zanvk { struct SpriteView { std::array<float, 16> modelView, projection; }; }
namespace GLPortal { int recursion; int GetRecursion() { return recursion; } }
struct { int shadermodel; } gl;
struct {
    int shader, file;
    int CheckNumForFullName(const char *) const { return shader; }
    int GetLumpFile(int id) const { assert(id >= 0); return file; }
} Wads;
int active = GL_TEXTURE0 + 3, modelOffset, reads;
void glGetIntegerv(int key, int *out) { assert(key == GL_ACTIVE_TEXTURE); *out = active; }
void glActiveTexture(int unit) { active = unit; }
void glGetFloatv(int key, float *out) {
    ++reads;
    if (key == GL_TEXTURE_MATRIX) {
        assert(active == GL_TEXTURE7);
        for (int i = 0; i < 16; ++i) out[i] = float(i % 5 == 0);
        out[12] = float(modelOffset);
    } else {
        assert(active == GL_TEXTURE0 + 3);
        for (int i = 0; i < 16; ++i) out[i] = float(key * 16 + i);
    }
}
"""

GL_TEST = r"""
void checkOpenGL() {
    for (int mask = 0; mask < 64; ++mask) {
        renderer.mCurrentPortal = mask & 1;
        GLPortal::recursion = mask & 2;
        Wads.shader = mask & 4 ? -1 : 1;
        Wads.file = mask & 8;
        gl.shadermodel = mask & 16 ? 4 : 3;
        modelOffset = mask & 32;
        reads = 0;
        zanvk::SpriteView view{};
        bool ok = GetOpenGLSpriteView(view);
        assert(ok == (!(mask & 15) && (mask & 48) != 48));
        assert(active == GL_TEXTURE0 + 3);
        if (mask & 15) assert(!reads);
        if (ok) for (int i = 0; i < 16; ++i) {
            assert(view.modelView[i] == GL_MODELVIEW_MATRIX * 16 + i);
            assert(view.projection[i] == GL_PROJECTION_MATRIX * 16 + i);
        }
    }
    std::puts("64 OpenGL projection and texture unit cases passed");
}
"""

SUBMIT = r"""
struct Sprite {
    Material *gltexture;
    AActor *actor;
    void *particle;
    int index, depth, translation, OverrideShader, hw_styleflags, deferredFrac, ThingColor;
    bool fullbright, modelframe;
    int lightlevel, foglevel;
    struct { void Clear() {} } Colormap;
    struct { unsigned AsDWORD; } RenderStyle;
    float trans, z1, z2;

    void Submit(AActor *thing, sector_t *rendersector, fixed_t ticFracToUse) {
"""

RESOLVE = r"""
        // Any fallback must reach the existing immediate calculation.
        index = -1;
    }
    void PrepareAppearance(AActor *a, sector_t *sector, int x, int y, int z, int pending) {
        assert(a == actor && sector == a->Sector);
        assert(x == a->PrevX + FixedMul(deferredFrac, a->x - a->PrevX));
        assert(y == a->PrevY + FixedMul(deferredFrac, a->y - a->PrevY));
        assert(z == a->PrevZ + FixedMul(deferredFrac, a->z - a->PrevZ));
        // Simulate an intervening upload with the opposite transparency.
        assert((pending == STYLEHW_DeferredAlpha) != gltexture->transparent);
        hw_styleflags = STYLEHW_Normal;
        ++resolved;
    }
    int resolved;
    void Draw() {
"""

MAIN = r"""
    }
};
Sprite slot{};
void DrawInfo::List::AddSprite(Sprite *item) { slot = *item; }

int main() {
    checkOpenGL();
    sector_t::Extra ext{};
    sector_t sector{&ext}, fake{&ext};
    AActor a{&sector};
    int cases = 0, deferred = 0;
    for (int depth : {-1234, 0, 42})
    for (int bits = 0; bits < 1024; ++bits)
    for (int frac : {0, 1, 12345, 32768, 65535, 65536}) {
        ++cases;
        Material mat{0, bool(bits & 512)};
        Sprite s{};
        s.gltexture = &mat;
        s.depth = depth;
        s.z1 = 91.5f;
        s.z2 = 24.5f;
        s.modelframe = bits & 1;
        gl_fixedcolormap = bits & 2;
        ext.XFloor.lightlist.count = bits & 4;
        a.alpha = bits & 8 ? 0 : 32768;
        a.RenderStyle.Flags = bits & 16 ? STYLEF_TransSoulsAlpha : 4;
        renderer.mCurrentPortal = bits & 32;
        GLPortal::renderdepth = bits & 64 ? 2 : 1;
        zanvk::enabled = !(bits & 128);
        renderer.gl_spriteindex = 73;
        rendered_sprites = 0;
        s.Submit(&a, bits & 256 ? &fake : &sector, frac);
        if ((bits & 511) || depth > 0) {
            assert(s.index == -1 && renderer.gl_spriteindex == 73);
            assert(!mat.lookups && !rendered_sprites);
            continue;
        }
        ++deferred;
        assert(rendered_sprites == 1 && renderer.gl_spriteindex == 74);
        assert(slot.actor == &a && !slot.particle && slot.deferredFrac == frac);
        assert(slot.index == 73 && slot.depth == depth && slot.resolved == 0);
        assert(mat.lookups == 1);
        mat.transparent = !mat.transparent;
        Sprite piece = slot;
        piece.z1 = 60;
        piece.Draw();
        piece.Draw();
        assert(piece.resolved == 1 && slot.resolved == 0);
        slot.Draw();
        assert(slot.resolved == 1 && slot.z1 == 91.5f && piece.z1 == 60);
        assert(mat.lookups == 1);
    }
    assert(deferred == 24);
    std::printf("%d sprite dispatch cases passed\n", cases);
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('compiler', default='clang-cl', nargs='?')
    args = parser.parse_args()
    source = Path('src/gl/scene/gl_sprite.cpp').read_text(encoding='latin1')
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path / 'test.cpp').write_text(extract(source), encoding='latin1')
        if Path(args.compiler).stem.lower() in ('clang-cl', 'cl'):
            options = ['/nologo', '/EHsc', '/std:c++latest', '/O2']
        else:
            options = ['-std=c++20', '-O2', '-o', 'test.exe']
        subprocess.run([args.compiler, *options, 'test.cpp'], cwd=path, check=True)
        subprocess.run([path / 'test.exe'], cwd=path, check=True)


if __name__ == '__main__':
    main()
