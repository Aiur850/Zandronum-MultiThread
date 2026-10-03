# Native Vulkan renderer: implementation status

## Status

The native Vulkan 1.4 backend is **in development**, and is not yet connected to
the game's renderer selector. `vid_renderer 2` is not available. Software and
OpenGL still render gameplay; the existing normal and profiling game binaries
do not contain this new backend. No Vulkan gameplay FPS improvement has been
measured.

## Implemented foundation

- Driver-provided Vulkan loader, instance, hardware selection and Windows surface.
- Vulkan 1.4 feature checks and render-thread ownership checks.
- GPU buffers, device-addressable parameter storage, images and explicit barriers.
- Fence-owned command pools; two frames in flight for Windows presentation.
- Per-swapchain-image presentation semaphores; resize and VSync recreation.
- GLSL-to-SPIR-V compilation and vertex/fragment interface linking with glslang.
- Dynamic-rendering graphics pipelines and immutable per-actor parameter records.
- Ordered primitive capture and adjacent-state batching, including quads and strips.

The backend calls Vulkan directly. It neither creates an OpenGL context nor uses
Zink. Device-wide waits are currently restricted to recreation/cleanup and
explicit test completion; ordinary presentation uses frame fences. Resource
owners must retire GPU reads before destroying or reusing their allocations.

## Tests performed (2026-10-03)

Built x64 with Clang 23.1.2, C++26 mode, CMake 4.3.2. Tested both the NVIDIA RTX
4090 (Vulkan 1.4.325) and AMD integrated graphics (Vulkan 1.4.315).

| Test, per GPU | Result |
| --- | --- |
| Device, memory, clear/readback, frame reuse, owner-thread rejection | 7,068 exact pixel checks passed |
| Shader compilation/errors, dynamic draw and scissor, device-address parameters | 6,144 exact pixel checks passed |
| 10,000 quads with distinct parameters, submitted as one indexed Vulkan draw | 40,000 exact pixel checks passed |
| Native Windows presentation with two frames in flight | 24 frames, resize and VSync recreation passed |

All eight GPU runs also passed Khronos validation with synchronization validation
enabled (`VK_LAYER_VALIDATE_SYNC=1`), with zero validation errors. Warnings
reported the machine's older implicit overlay API versions and unused vertex
attributes in the deliberately minimal shader. These are not zero-message runs.
The CPU draw-list test also checks that differing textures, topology and scissor
state split batches, that nonadjacent draws do not reorder, and that parameter
identity and strip winding survive capture.

The first validation-layer build used the MinGW compiler selected by its CMake
configuration and crashed during validation initialization. It was not accepted
as evidence. The successful layer was built with clang-cl from Khronos's
`vulkan-sdk-1.4.363.0` tag, with an external-build-directory source-group fix in
the local dependency checkout. That dependency build is outside the game repo.

## Dependencies

- Vulkan-Headers SDK 1.4.363.0, commit
  `6802bb4733b63ed5efd3adb308a6c885ef180ea1`.
- glslang 16.6.0, commit `e1b562a8bed273a02f30b59b66a5d499793cede5`.
- Runtime loader and hardware driver: supplied by the graphics driver.
- Validation layer: development/testing only, not required for ordinary use.

The CMake subproject fetches pinned sources when needed and accepts an installed
glslang package. No driver, registry, or global environment changes are needed.
Dependency licenses must accompany any eventual binary distribution.

## Remaining work

1. Connect the existing scene frontend to native state/geometry/texture submission.
2. Adapt existing effect and mod shader sources, textures, render targets and matrices.
3. Validate depth/stencil, transparency, fog/lights, models, portals, HUD, wipes,
   gamma and screenshots against the existing renderer.
4. Complete lifetime/error/minimize/reload handling and hardware capability coverage.
5. Expose Vulkan alongside software and OpenGL, preserving the OpenGL default.
6. Run January client/server compatibility checks and repeated controlled gameplay
   measurements at 1920 × 1080 with audio processing enabled and Windows output muted.
7. Build/package normal and profiling executables only with accurate feature status.

A standalone 10,000-quad batch is a correctness demonstration of the submission
mechanism, not a speedup measurement and not a completed game renderer.
