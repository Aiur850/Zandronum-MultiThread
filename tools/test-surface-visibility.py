"""Exercise the renderer's opaque surface tests and worker dispatch without game assets.

Run python tools/test-surface-visibility.py from an x64 developer shell.
Compile the production culling functions, matrix math and worker pool against
small stand-ins for the draw lists and GL state.
"""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "src"


def section(path, start, stop):
    source = (src / path).read_text(encoding="latin1")
    i = source.index(start)
    return source[i:source.index(stop, i)].rstrip() + "\n"


code = r'''
#include "render_workers.h"
#include "vulkan/vk_matrix.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>

namespace zanvk {
bool native = false;
bool Active() { return native; }
''' + section("vulkan/vk_legacy.h", "struct SpriteView", "struct FlatPoint") + section(
    "vulkan/vk_legacy.cpp", "static unsigned ClipMask(", "bool OutsideSpriteView("
) + "}\n" + section("gl/scene/gl_drawinfo.h", "enum GLDrawItemType", "enum Drawpasses") + section(
    "gl/scene/gl_drawinfo.h", "struct GLDrawItem", "struct SortNode"
) + section("gl/scene/gl_wall.h", "enum WallTypes", "struct texcoord") + r'''
template<class T> struct TArray : std::vector<T> {
    size_t Size() const { return this->size(); }
};
struct Texture { bool bHasCanvas = false; } texture;
struct Material { Texture *tex = &texture; } material;
struct Side { bool AttachedDecals = false; } side;
struct Seg { Side *sidedef = &side; } seg;
struct GLWall {
    enum { GLWF_SKYHACK = 4 };
    int flags = 0, type = RENDERWALL_M2S;
    Seg *seg = &::seg;
    Material *gltexture = &material;
    GLSeg glseg{4, 5, 0, 1};
    float zbottom[2]{}, ztop[2]{1, 1};
};
struct FFlatVertex { float x, z, y; };
struct Vertex { float fx, fy; };
struct Line { Vertex *v1; };
struct Sub { unsigned numlines; Line *firstline; } subsectors[2];
struct Sector { int sectornum, subsectorcount; Sub *subsectors[2]; };
enum { SSRF_RENDERFLOOR = 1, SSRF_RENDERCEILING = 2, SSRF_RENDER3DPLANES = 4 };
struct GLFlat {
    Sector *sector;
    Sub *sub = nullptr;
    bool stack = false;
    Material *gltexture = &material;
    int renderflags = SSRF_RENDERFLOOR, vboindex = -1;
    float dz = 0;
    struct { struct {
        double ZatPoint(double, double) const { return 0; }
    } plane; } plane;
};
struct GLDrawList {
    TArray<GLWall> walls;
    TArray<GLFlat> flats;
    TArray<GLDrawItem> drawitems;
};
struct FDrawInfo {
    GLDrawList drawlists[GLDL_TYPES];
    int ss_renderflags[2] = {3, 3};
    bool extraFloor = false, extraCeiling = false;
    bool GetOtherFloorPlanes(int) { return extraFloor; }
    bool GetOtherCeilingPlanes(int) { return extraCeiling; }
} info, *gl_drawinfo = &info;
struct VBO { TArray<FFlatVertex> vbo_shadowdata; } vbo;
struct Renderer { VBO *mVBO = &vbo; } renderer, *GLRenderer = &renderer;
bool gl_direct_state_change = true, gl_seamless = false;
bool r_threaded_render = true, r_render_validate = true, validView = true;
const auto owner = std::this_thread::get_id();
bool gl_GetSurfaceView(zanvk::SpriteView &view) {
    assert(std::this_thread::get_id() == owner);
    view = {zanvk::IdentityMatrix(), zanvk::IdentityMatrix()};
    return validView;
}
void I_FatalError(const char *, ...) { std::abort(); }
''' + section("gl/scene/gl_scene.cpp", "static bool OutsideWall(", "#endif") + r'''
int main() {
    zanvk::SpriteView view;
    gl_GetSurfaceView(view);
    GLWall w;
    assert(OutsideWall(w, view));
    w.glseg.x1 = 2; // guard band
    assert(!OutsideWall(w, view));
    w.glseg.x1 = -5; // straddles the view even though all corners are outside
    assert(!OutsideWall(w, view));
    w.glseg.x1 = 4;
    side.AttachedDecals = true;
    assert(!OutsideWall(w, view));
    side.AttachedDecals = false;
    w.flags = GLWall::GLWF_SKYHACK;
    assert(!OutsideWall(w, view));
    w.flags = 0;
    w.type = RENDERWALL_MIRROR;
    assert(!OutsideWall(w, view));

    Vertex points[] = {{3,0}, {4,0}, {4,1}, {-3,0}, {-4,0}, {-4,1}};
    Line lines[6];
    auto &buffer = vbo.vbo_shadowdata;
    for (int i = 0; i < 6; ++i) {
        lines[i].v1 = points + i;
        buffer.push_back({points[i].fx, 0, points[i].fy});
    }
    subsectors[0] = {3, lines};
    subsectors[1] = {3, lines + 3};
    Sector sector{0, 2, {subsectors, subsectors + 1}};
    GLFlat flat{&sector};
    auto culled = [&] { return OutsideFlat(flat, view, info, buffer); };
    assert(culled()); // separate fans can lie beyond different edges
    points[5].fx = 0;
    assert(!culled());
    info.ss_renderflags[1] = 0;
    assert(culled());
    points[5].fx = -4;
    info.ss_renderflags[0] = 0;
    info.ss_renderflags[1] = 3;
    flat.vboindex = 0;
    assert(culled()); // skipped fan still advances the VBO index
    buffer[5].z = 1;
    assert(!culled());
    buffer[5].z = 0;
    flat.vboindex = 1;
    assert(!culled());
    flat.vboindex = 0;
    info.extraFloor = true;
    assert(!culled());
    flat.renderflags = SSRF_RENDERCEILING;
    assert(culled());
    info.extraCeiling = true;
    assert(!culled());
    info.extraFloor = info.extraCeiling = false;
    flat.renderflags = SSRF_RENDER3DPLANES;
    assert(!culled());
    flat.renderflags = SSRF_RENDERFLOOR;
    flat.stack = true;
    assert(!culled());
    flat.stack = false;
    texture.bHasCanvas = true;
    assert(!culled() && !OutsideWall(GLWall{}, view));
    texture.bHasCanvas = false;

    for (int i = 0; i < GLDL_TYPES; ++i) {
        auto &list = info.drawlists[i];
        list.walls.emplace_back();
        list.flats.push_back(flat);
        for (int j = 0; j < 519 + i; ++j)
            list.drawitems.emplace_back(GLDrawItemType(j % 3), 0);
    }
    auto check = [](bool main, bool walls, bool flats) {
        CullOpaqueSurfaces(main);
        for (int i = 0; i < GLDL_TYPES; ++i) {
            for (auto &item : info.drawlists[i].drawitems) {
                const bool expected = i < GLDL_TRANSLUCENT &&
                    ((item.rendertype == GLDIT_WALL && walls) ||
                     (item.rendertype == GLDIT_FLAT && flats));
                assert(item.outsideView == expected);
                item.outsideView = false;
            }
        }
    };
    for (int i = 0; i < 16; ++i) {
        r_threaded_render = i % 2;
        check(true, true, true);
        gl_seamless = true;
        check(true, false, true);
        gl_seamless = false;
        check(false, false, false);
        zanvk::native = true;
        check(false, true, false);
        validView = false;
        check(true, false, false);
        validView = true;
        zanvk::native = false;
    }
    std::puts("Opaque surface visibility, exclusions and worker partitions passed");
}
'''

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path / "test.cpp").write_text(code, encoding="latin1")
        if os.name == "nt":
            cmd = ["clang-cl", "/nologo", "/std:c++latest", "/EHsc", "/O2",
                   "/I" + str(src), "test.cpp", "/Fe:test.exe"]
        else:
            cmd = ["c++", "-std=c++20", "-pthread", "-O2", "-I" + str(src),
                   "test.cpp", "-o", "test.exe"]
        subprocess.run(cmd, cwd=path, check=True)
        subprocess.run([str(path / "test.exe")], cwd=path, check=True)
