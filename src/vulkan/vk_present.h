#pragma once

// Frame boundary hooks for the game and crash handler. No Windows or GL types.
namespace zanvk
{
bool Active();
void FinishPresent();
bool OnPresentationThread() noexcept;
}
