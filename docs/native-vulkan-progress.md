# Native Vulkan renderer

## Using it

Choose **Options > Set video mode > Renderer > Vulkan**, then restart the game.
Alternatively launch with `-vulkan` or `+vid_renderer 2`. Return to OpenGL with
`+vid_renderer 1`; software remains `+vid_renderer 0`. OpenGL remains the default.
The normal and detailed profiling builds are `build/cpp26/zandronum.exe` and
`build/cpp26/zandronum-profile.exe`. The user's INI is unchanged.

The Windows x64 renderer now submits scenes and effects directly through Vulkan,
without an OpenGL context or Zink. It retains the existing scene frontend through
a dispatch adapter. Networking workers, actor ordering, and January compatibility
string `3.3-alpha-r260112-1855` are preserved.

A Vulkan 1.4 device/driver is required, including the startup-checked buffer device
address, shader int64, clipping, depth clamp, dynamic rendering, synchronization2,
and demote-to-helper features. Earlier Vulkan support alone is insufficient.
Validation layers are optional development tools, not runtime requirements.

## Integrated functionality

- Native Windows presentation, two frames in flight, fence-controlled resource
  retirement, resize and VSync changes.
- Ordered geometry, immutable shader parameters, matrices, depth/stencil,
  transparency/blending, fog and lights.
- Existing effect sources compiled to SPIR-V; 212 engine variants checked.
- Fixed-function equivalents for HUD, alpha testing, clip planes, model vertex
  arrays, sphere mapping, texture combiners and wipe composition.
- Mipmapped/anisotropic textures, render targets, screen-to-texture copies,
  readback/screenshots and multisampled screen rendering with resolve.
- Upload allocations reused after each frame retires; adjacent batching preserves
  draw order. Ordinary presentation does not wait for the entire device.
- Deleted texture/renderbuffer names preserve attachments in unbound framebuffers.
  A lifetime regression test failed before the fix and passes afterward.

This is playable in the tested scenes, not exhaustive parity for every mod.
Unsupported custom shader interfaces produce errors. Native quad-buffer stereo
and OpenGL occlusion queries are not implemented; portal visibility uses the
existing conservative fallback. Partial color-mask clears, wide lines and flat
fixed-function shading are outside the implemented engine subset. Existing engine
calls use full/zero clear masks, width-one lines and smooth shading. Arbitrary
external OpenGL extensions are not a compatibility target.

## Performance update (2026-10-04)

[Repeated heavy-scene measurements and Vulkan CPU optimizations](native-vulkan-performance-2026-10-04.md).
The measurements below are historical results from the initial integration.

## Verification (2026-10-03)

Built x64 Release with Clang 23.1.2, C++26 mode (`-std:c++latest`), `/O2`,
`/fp:precise` and CMake 4.3.2. GitNexus navigation was confirmed against source,
compiler diagnostics and runtime tests; incomplete C++ graph coverage was not
interpreted as proof of safety.

| Check | Result |
| --- | --- |
| Device/memory/owner-thread/frame reuse | 7,068 exact pixels per GPU |
| Shader errors, draw/scissor, device-address parameters | 6,144 exact pixels per GPU |
| 10,000 distinct-parameter quads in one indexed draw | 40,000 exact pixels per GPU |
| Two-frame presentation | 24 frames, resize and VSync per GPU |
| Scene alpha/depth/stencil, textures, copy/orientation/lifetime | 3,072 exact pixels per GPU |
| CPU ordered batching/topology/parameter identity | Passed |
| Effects and uniform/interface diagnostics | 212 engine variants passed |
| Legacy adapter, 1x and 4x MSAA | Pixels, mipmaps, FBOs, clipping, wipe combiner and deleted attachment retention passed |
| Gameplay | DOOM II MAP01, modded SF227 and NUTS corner flight rendered and exited normally |
| Display/map changes | Window 1280x720 to fullscreen 1920x1080, VSync toggle and MAP01 to MAP02 passed |
| January interoperability | New server/January client and January server/new software, OpenGL and Vulkan clients authenticated and received snapshots |

Device/draw/batch/presentation/scene suites passed on RTX 4090 (Vulkan 1.4.325)
and AMD integrated graphics (1.4.315), with Khronos synchronization validation
and zero validation errors. Legacy/MSAA and gameplay validation passed on RTX
4090. Overlay API and unused shader attribute warnings remain; these were not
zero-message runs. Tests do not imply visual inspection of every map/model/mod.

## Gameplay performance

Three-run median full-frame FPS on the RTX 4090:

| Scene | OpenGL | Vulkan | Interpretation |
| --- | ---: | ---: | --- |
| DOOM II MAP01 | 1,582.52 | 1,749.76 | +10.6% in this light scene |
| Modded SF227 | 24.58 | 10.42 | 57.6% slower |
| Modded NUTS corner flight | 0.767 | 0.763 | No meaningful improvement; severe stalls remain |

See [measurement data](benchmarks/native-vulkan-gameplay.json) for all runs,
medians, activation counts, fixture provenance and compatibility results.
`FRAMEBENCH` measures full-frame wall time, including simulation, deferred
submission and presentation. `RENDERBENCH` alone measures frontend work and is
not a valid cross-API FPS comparison. These are not GPU timestamp measurements.

Tests used a copy of the user's INI, fullscreen 1920x1080, RTX 4090, uncapped FPS,
VSync off, validation off, audio processing enabled and Windows output muted.
Three interleaved repetitions per renderer used RNG seed 12345, 140 game tics
plus two frames of warmup, then at least ten seconds of measurement. No builds,
indexing or other game tests ran concurrently. Eligible monsters were activated
together. SF227 activated 10,607 actors; 718 lacked a usable SeeState. NUTS
activated all 10,606 monsters.

NUTS used God/Fly, ascent and firing from a corner facing across the room. The
isolated fixture relocates/rotates only the player-one start; no monster or mod
logic changed. Frame captures confirm the crowded view. These are live fights,
not deterministic recorded-demo frame replays: catch-up and render cadence can
change the sampled scene. Ten seconds yields very few frames in the worst case.
Small differences are not reliable gains. Earlier frame-warmup pilots and
validation-enabled runs are excluded from the final performance comparison.

The backend is not a general performance win. Heavy scenes can be slower and
NUTS still stalls with either API. OpenGL therefore remains the default. A
per-draw uniform shader experiment had no clear benefit and was removed. The
10,000-quad standalone test proves correctness, not gameplay speedup. Further
native submission optimization requires separate profiling and measured results.

## Reproduction and dependencies

`tools/benchmark-vulkan-gameplay.py` records isolated configs, exact arguments,
logs, frame captures and results. Supply `--exe`, `--ini`, `--iwad`, `--output`
and `--mute-helper` (the existing process audio helper). `--commands` imports
ordered IWAD/mod arguments from a recorded client session; `--setup` supplies
singleplayer console commands. Use `--allow-unactivatable` only for a documented
missing-SeeState case. WADs and personal INIs are not included in the repository.

Standalone tests build from `tools/vulkan/CMakeLists.txt`. Game CMake fetches
Vulkan-Headers SDK 1.4.363.0 (`6802bb4733b63ed5efd3adb308a6c885ef180ea1`) and
glslang 16.6.0 (`e1b562a8bed273a02f30b59b66a5d499793cede5`). Bundled glslang
matches the game's static CRT; explicitly selected installed packages must match
the consumer's runtime. The Vulkan loader comes from the graphics driver.
Dependency notices are copied into `build/cpp26/licenses/vulkan` and must
accompany binary distributions alongside the existing game licenses.
