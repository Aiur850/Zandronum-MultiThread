# Network, lighting and OpenGL measurements

This pass follows a review of [Skynet Edition](https://github.com/MrSatan6666/Zandronum-3.3-Skynet-Edition/tree/af2c9fdec2d831251e769e1d77e35a1a48e7b023). The comparison baseline is this project's `8b70d67`. No packet layouts, dictionary data, actor ordering or game resources changed. The existing packet worker remains enabled. No new thread accesses the live game world.

## Frame measurements

Windows x64 release build, Clang 23.1.2, Ryzen 9 7950X, GeForce RTX 4090, driver 610.88, 1920 x 1080 windowed, uncapped, VSync off. FMOD 4.44.64 ran with the test process muted. The numbers use `FRAMEBENCH` between frames, including game and presentation work. Each column reports the median of the per-run results.

| Workload | FPS before | FPS after | Change | 95th percentile frame time before / after |
| --- | ---: | ---: | ---: | ---: |
| SND15 moving replay, OpenGL | 143.82 | 215.57 | +49.9% | 16.13 / 12.82 ms |
| Modded SF227 moving replay, Vulkan | 194.22 | 193.85 | -0.2% | 18.31 / 18.51 ms |
| Doom II MAP01 fixed view, OpenGL | 4386 | 4806 | +9.6% | 0.278 / 0.243 ms |

Three runs per moving demo per build used the same local client recordings with movement and gunfire, dynamic lights on, 125 warm-up tics and 14 measured seconds. The SF227 recording used the Nexus Infinity Gods setup. SF227 ranged from 192 to 198 FPS before and 180 to 206 FPS after. There was no clear Vulkan frame rate gain. The four three-second MAP01 runs per build used a frozen view after 100 warm-up frames. All eight captured RGB images matched. These hidden-window throughput tests do not measure input latency or establish minimum FPS in live games.

To repeat with a local recording, use the same IWAD, files in the same order, settings and demo on both builds. Pass `-playdemo <recording.cld> -mtrenderbench +mt_render_frames 100 -renderbench-warmup-tics 125 -renderbench-seconds 14 -renderbench-quit +gl_lights 1 +vid_vsync 0 +vid_maxfps 0 +cl_capfps 0` with `+vid_renderer 1` for OpenGL or `2` for Vulkan. The recordings, mods and captured network data are local only.

## Changes and evidence

1. **Server snapshot and weapon lookup.** Resolve five inventory states and three class references once per snapshot. Search the ready weapon's ancestry for weapon states before falling back to the global search. Alternating old and new checks in a diagnostic build gave the following medians over seven warmed passes. Timings only include the selected operations. They exclude serialization, downloads, network delays and other join work.

   | Operation | MAP01 before / after | Modded SF227 before / after |
   | --- | ---: | ---: |
   | Snapshot filter per actor | 171.37 / 6.83 ns | 474.84 / 36.47 ns |
   | Weapon state owner per local or inherited lookup | 236.30 / 3.22 ns | 4900.96 / 3.64 ns |

   All 59 MAP01 and 26,535 SF227 actor decisions matched. Weapon checks used the first and last states of each loaded weapon and its ancestors. All 606 MAP01 and 5,296 SF227 cases matched, including 4,362 inherited SF227 cases. The same number of unrelated-state fallback checks also matched. The SF227 filter reduction of 92.3% is equivalent to about 11.6 ms across this actor set.

2. **Packet compression.** Set the default `net_zstd_level` to 6. Archived values still override the default. Recompressed 2,581 eligible outgoing SF227 server packets (9,722,365 input bytes) with Zstandard 1.5.7 and the game's 112,640-byte dictionary. The Python replay used precomputed dictionaries, a warm-up and five timed passes alternating level order. All outputs decoded exactly. Level 12 took 99.041 microseconds per packet and produced 6,237,217 bytes. Level 6 took 50.369 microseconds and produced 6,250,717 bytes, saving 49.1% of compression time for 0.22% more compressed bytes. Level 1 added 7.75% more bytes. These measurements exclude transport overhead.

3. **Windows UDP polling.** Retry up to eight times when Winsock reports a peer reset. The loopback test queued two valid packets after each reset. The original loop deferred the first packet on 32 of 32 trials. The updated loop deferred none, preserving all 64 datagrams in order. This measures a polling delay, not internet packet loss.

4. **OpenGL pacing.** On supported Windows OpenGL 4 contexts with normal draw synchronization, wait on a fence for the preceding frame. Keep one fence per context. The former finish path handles unavailable functions, errors, old contexts and special unsynchronized swaps. Moving planes use synchronized buffer mapping. Vulkan bypasses OpenGL pacing. A driver may overlap more work, which can affect input latency.

5. **Dynamic lights.** Reuse static segment projections and per-level scratch slots while preserving link order. The two allocations are capped at 16 MiB and 4 MiB respectively. Maps with polyobjects use live geometry. Oversized maps and failed allocations fall back independently. Temporary in-game instrumentation compared the same relinking workloads on Vulkan. SF227 went from 756.76 to 659.18 ns per call (-12.9%) and SND15 from 1703.16 to 1330.31 ns (-21.9%). Link counts and ordered hashes matched across 707 and 971 ticks respectively. No distance differences were found.

   Defer building sprite light grids until repeated use. A view-scoped hint table falls back to ordered traversal on a miss. A second diagnostic alternated old and new query order every 64 calls with separate caches. Across 82 complete batches of 50,000 SF227 queries, mean time fell from 137.20 to 122.70 ns (-10.6%), including timing overhead. The new path won 81 batches. All RGB bits and change flags matched. Component improvements cannot be added to frame rate results.

6. **Particle lists during saves.** Rebuild particle links before drawing a hardware save thumbnail. A forced expiration between rendering and saving caused a stale list to revisit index zero 5,000 times before a diagnostic safety limit. The rebuilt list contained no stale entries. Both OpenGL and Vulkan saved valid 216 x 162 PNG thumbnails. This is a measured hang fix, with no claimed gameplay FPS gain.

## Regression checks

Run in an x64 developer shell with clang-cl, its ASan runtime and Python available. The first two fixtures use the Git history at `8b70d67`.

- `python tools/test-udp-reset.py` requires Windows loopback ICMP errors.
- `python tools/test-light-links.py --asan` compared 1,600 ordered relinks, including moving geometry and fallback paths.
- `python tools/make-sprite-light-test.py` followed by `clang-cl /std:c++latest /EHsc /O2 /fp:precise /fsanitize=address /Zi /Isrc /Fobuild/sprite-light-test.obj /Febuild/sprite-light-test.exe build/sprite-light-test.cpp` and `build\sprite-light-test.exe` passed 366,144 bitwise comparisons.
- `tools/benchmark-network.py` passed 1,000 packets in serial and worker modes, both with and without `--reconfigure`. Bytes and order matched in each pair and shutdown was clean.
- `tools/test-renderer-compatibility.py` verified authentication and snapshots against the stock 3.3-alpha-r260925-2352 release in both directions. The updated software, OpenGL and Vulkan clients each completed 100 frames on the stock server. The profiling executable wrote a final normal-shutdown checkpoint in a separate Vulkan smoke test.
