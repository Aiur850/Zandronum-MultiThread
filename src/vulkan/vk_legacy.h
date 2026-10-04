#pragma once
#include <windows.h>

namespace zanvk
{
bool Active();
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
