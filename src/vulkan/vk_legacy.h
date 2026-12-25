#pragma once
#include <windows.h>

namespace zanvk
{
bool Active();
void DrawFlatFans(const unsigned *first, const unsigned *counts, unsigned size);
void SetStandardSpriteProjection(bool standard);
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
