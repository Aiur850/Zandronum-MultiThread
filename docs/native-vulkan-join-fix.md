# Vulkan NUTS multiplayer join failure (2026-10-04)

The initial native renderer aborted after receiving the snapshot from a NUTS
MAP01 server with BYOC 3.0 betatest6a and Multi Runes 2.5.6. The window displayed
only its fatal-error title; captured stdout identified `BlendEquation` and,
after adding the numeric diagnostic, the value `0`.

`gl_GetRenderStyle` maps `STYLEOP_None` to zero. The frontend forwards this
through `FRenderState::Apply`/`BlendEquation` and the native dispatch adapter.
OpenGL rejects an invalid enum without changing the previous state (OpenGL 3.0
specification section 2.5). The adapter instead threw an exception. It now
preserves the previous equation for this existing zero sentinel. Other unsupported
equations still produce an error, now including the numeric value. No actor,
mod, simulation or packet behavior changed.

The new `vulkan-legacy-check` regression sets reverse-subtract, sends zero, then
checks that blue minus red remains blue rather than switching to additive purple.
It failed before the fix and passed after it, with both 1x and 4x MSAA and zero
Khronos synchronization-validation errors.

The original failure was reproduced against the user's running server. A private
server using the same NUTS/BYOC/runes loadout and relevant game flags was then used
to verify the fixed join, snapshot reception and actual 1920x1080 scene rendering.
The spectator client rendered 800 measured frames; the player client entered the
game and rendered 726 frames. Both exited normally. This is
a join regression check, not a new performance benchmark: the monsters were not
activated and the measurement conditions differ from the earlier flight tests.

Earlier NUTS testing was single-player and earlier multiplayer testing used a
simpler scene. Those checks did not cover this multiplayer rendering path.

Local diagnostic artifacts are under `build/vulkan-join-repro`,
`build/vulkan-join-numeric`, `build/vulkan-join-private` and
`build/vulkan-join-player`. To capture future client diagnostics, add `-stdout`
and redirect output to a file when launching from a terminal. The detailed
renderer exception is printed to stderr before invoking the game's fatal handler.

Specification: https://registry.khronos.org/OpenGL/specs/gl/glspec30.pdf
