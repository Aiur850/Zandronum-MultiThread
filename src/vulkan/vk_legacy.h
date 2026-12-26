#pragma once
#include "vk_present.h"
#include <windows.h>
#include <array>

namespace zanvk
{
struct WallUV { float u, v; };
void DrawWallQuad(float x1, float y1, float x2, float y2, const float *top, const float *bottom,
                  const WallUV *uv);
void DrawFlatFans(const unsigned *first, const unsigned *counts, unsigned size);
void DrawSprite(const float *a, const float *b, const float *c, const float *d,
                float left, float right, float top, float bottom, bool textured,
                const std::array<float, 3> *motion = nullptr);
void SetStandardSpriteProjection(bool standard);
struct SpriteView
{
    std::array<float, 16> modelView, projection;
    bool Outside(const float *a, const float *b, const float *c, const float *d) const;
};
struct FlatPoint { float x, z, y, u, v; };
void DrawFlatLight(const FlatPoint *vertices, unsigned count);
void FinishFlatLights();
unsigned SideMask(const SpriteView &view, float x, float z, float y);
bool GetSpriteView(SpriteView &view);
bool OutsideSpriteView(const float *a, const float *b, const float *c, const float *d);
void Initialize(HWND window, unsigned width, unsigned height, bool validation,
                void (*fatalError)(const char *) = nullptr, unsigned samples = 1);
void Shutdown();
void InstallDispatch();
void Present(bool overlap = false);
void SetVSync(bool enabled);
const char *DeviceName();
unsigned MaxTextureSize();
unsigned ValidationErrors();
#ifdef ZAN_VULKAN_CHECKS
bool ReadRedraw(unsigned char *rgba);
#endif
}
