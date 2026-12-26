# Opaque surface visibility in large scenes

The engine now checks ordinary walls, floors and ceilings against the current view after BSP traversal and repairs. It skips an entire flat only if every selected triangle fan is outside. All corners of a fan must lie beyond the same screen edge, with a margin for projection rounding. Different fans can be outside different edges. These checks do not assume that a fence or a masked texture blocks the view.

On Windows builds with the Vulkan backend compiled in, both OpenGL and Vulkan use the captured view. The existing Vulkan wall test still runs in small scenes and secondary views. The extended checks start at 512 opaque-list items in the main view with direct state changes. At 2,048 items and above, `r_threaded_render` lets the existing worker pool split the checks into 16 disjoint ranges. A single large list can use several cores. No worker calls a graphics API or changes a sector. The main thread waits for completion before drawing. The original sort input and decal order remain intact.

Split wall edges, wall decals, special walls, camera textures, stacked or 3D planes, additional repair planes, mismatched buffered vertices and unsupported transforms keep their normal draw path. There is no map, mod, camera position or previous-frame visibility state in the implementation. The software renderer, server simulation and protocol are unchanged.

## SND15 measurements

Baseline `4eb956a`, Windows x64 release, Clang 23, GeForce RTX 4090, 1920 x 1080 windowed, uncapped, VSync off, dynamic lights enabled. FMOD was running and the test processes were muted. Timings include time between frames. Each row is one before/after pair unless otherwise noted. These are local throughput tests. Results vary with the scene, machine and mod settings.

| Scene | Renderer | FPS before | FPS after | Change | 95th percentile frame time before / after |
| --- | --- | ---: | ---: | ---: | ---: |
| Fixed fence view, 7 files | Vulkan | 163.8 | 242.9 | +48.3% | 7.09 / 4.91 ms |
| Fixed fence view, 7 files | OpenGL | 153.7 | 228.9 | +48.9% | 7.62 / 5.04 ms |
| Looking around, 7 files | Vulkan | 161.0 | 258.5 | +60.5% | 8.80 / 5.02 ms |
| Looking around, 7 files | OpenGL | 159.0 | 268.6 | +68.9% | 8.31 / 5.14 ms |
| Looking around, 31 files | Vulkan | 152.7 | 226.4 | +48.3% | 9.45 / 6.66 ms |
| Looking around, 31 files | OpenGL | 141.2 | 191.5 | +35.6% | 9.65 / 7.78 ms |
| Recorded fight, first pair | Vulkan | 236.4 | 290.4 | +22.8% | 11.51 / 10.30 ms |
| Recorded fight, reverse order | Vulkan | 229.7 | 307.6 | +33.9% | 11.82 / 9.60 ms |
| Recorded fight | OpenGL | 229.8 | 269.7 | +17.4% | 11.85 / 11.04 ms |

The isolated camera runs used temporary instrumentation, Lexicon build 133 SND15, Doom II, no monsters, seed 551414, eye position (-48.1, 6426.5, 9818), yaw 351.24 degrees, pitch 0.92 degrees and FOV 90. The sweep added 32 degrees times sin(0.022 times the frame number) to yaw. Timings exclude the first 128 of 1,024 frames for the light set and 960 frames for the full set. The two renderers visited the same number of lines before and after. At the fixed view, submitted floor and ceiling vertices dropped from about 69,400 to 13,000 per frame. OpenGL wall vertices fell from 29,100 to 6,900. Vulkan already clipped these walls.

For the moving fight tests, the normal release executables played the same local client recording for each map, with 125 warm-up tics and 14 measured seconds. Across the two Vulkan pairs, SND15 averaged 233.1 FPS before and 299.0 FPS after (+28.3%). The modded SF227 comparison showed no clear speedup. Vulkan went from 209.4 to 208.2 FPS and OpenGL from 152.1 to 154.8. Their 95th percentile frame times went from 17.48 to 17.24 ms and 19.96 to 20.65 ms, respectively.

## What accounted for the difference with Skynet

In a separate fixed-view comparison of [Skynet Edition a9582bc](https://github.com/MrSatan6666/Zandronum-3.3-Skynet-Edition/tree/a9582bcbbae4211651bec9d5c62926f8618059f6), default OpenGL measured 237 FPS. Disabling `gl_setupthread` lowered it to 139 FPS. Disabling `gl_occlusion` alone gave 254 FPS despite processing more lines. In the 31-file sweep, those three configurations measured 110, 87 and 110 FPS. Parallel setup had a much larger effect than occlusion queries in these views. Skynet's default 31-file performance also depended on batching. Disabling `gl_batching` there gave 150 FPS.

Process CPU time per frame summed across threads at the fixed view was 11.4 ms for Skynet, 8.5 ms for baseline OpenGL and 6.2 ms for baseline Vulkan. The updated build used 5.9 ms and 4.7 ms respectively. CPU time across threads can exceed wall-clock frame time when cores work concurrently. The forks used their own release toolchains and settings, so the toggle comparisons within Skynet are more informative than a direct ranking.

## Verification

- Run `python tools/test-surface-visibility.py` in an x64 developer shell with clang-cl. It tests the production projection math, exclusions, multi-fan VBO offsets and serial and threaded partitions using small scene fixtures.
- `r_render_validate 1` compares worker flags against a serial pass. Full-turn SND15 tests passed on both backends. At a frozen fixed view with synchronized shader time, the before/after captures differed by zero pixels on OpenGL and two pixels on Vulkan. Repeated captures of the unchanged build also varied. These comparisons cover one viewpoint.
- The sprite appearance, BSP projection and draw-list reference tests passed. A stock `3.3-alpha-r260925-2352` client received a snapshot from the updated server. Updated software, OpenGL and Vulkan clients also received snapshots from a stock server.
