#pragma once
#include <windows.h>
#include <array>

namespace zanvk
{
bool Active();
void DrawFlatFans(const unsigned *first, const unsigned *counts, unsigned size);
void DrawSprite(const float *a, const float *b, const float *c, const float *d,
                float left, float right, float top, float bottom, bool textured);
void SetStandardSpriteProjection(bool standard);
struct SpriteView
{
    std::array<float, 16> modelView, projection;
    bool Outside(const float *a, const float *b, const float *c, const float *d) const;
};
bool GetSpriteView(SpriteView &view);
bool OutsideSpriteView(const float *a, const float *b, const float *c, const float *d);
void Initialize(HWND window, unsigned width, unsigned height, bool validation,
                void (*fatalError)(const char *) = nullptr, unsigned samples = 1);
void Shutdown();
void InstallDispatch();
void Present();
void SetVSync(bool enabled);
const char *DeviceName();
unsigned MaxTextureSize();
unsigned ValidationErrors();
}
