# Native Vulkan CPU performance — 2026-10-04

## Results

Three interleaved runs per build per case, full-frame FPS median (range):

| Scene | Before FPS | After FPS | Median gain |
| --- | ---: | ---: | ---: |
| sf227 | 12.072 (11.327–12.162) | 22.101 (21.057–23.358) | 83.1% |
| nuts | 0.768 (0.759–0.770) | 0.835 (0.792–0.837) | 8.7% |
| map01 | 1705.164 (1689.536–1746.142) | 2388.344 (2381.422–2417.254) | 40.1% |
| nuts-freeze | 23.680 (23.648–23.975) | 34.061 (33.093–35.082) | 43.8% |

SF227 improves substantially. The fully active NUTS fight remains below 1 FPS;
this renderer work does not make that pathological workload smooth. Engine freeze
mode demonstrates a larger rendering benefit, but it is **not simulation-free**:
mod actors exempt from time freeze and inventory effects can still run.
These are live fights, not deterministic frame replays, and short runs with very
few NUTS frames do not establish a precise small percentage improvement.

[All runs, frame-time percentiles, activation evidence and binary/config hashes](benchmarks/native-vulkan-performance-2026-10-04.json).
Local evidence: `build/vulkan-perf-final-{case}-{run}-{old|new}/` contains
`results.json`, `0-2/stdout.log`, command arguments, isolated INI and screenshot.

## Changes

- Reuse upload buffers in separate pools for each Vulkan usage. Variable texture
  upload ordering no longer replaces vertex/index/parameter buffers every frame.
- Reuse identical descriptors within a retired-frame lifetime. The key includes
  descriptor layout, image views and samplers; clear it before resetting pools.
- Avoid repeating unchanged pipeline, descriptor, viewport, scissor and stencil
  commands. Bind each draw list's vertex/index buffers once. Draw order is intact.
- Use fixed-size pipeline/sampler keys instead of allocating temporary vectors
  for every captured primitive.

No new worker threads or actor scheduling changes. Resource reuse remains behind
frame fences on the Vulkan owner thread; pending draws retain resources. Upload
pools retain their high-water capacities, as before, now separately per usage.
No formal memory reduction is claimed. Networking workers, sound behavior, mods,
January protocol and `3.3-alpha-r260112-1855` compatibility string are unchanged.
Vulkan remains optional; OpenGL is the default.

## Method and diagnosis

Ryzen 9 7950X, RTX 4090, Vulkan 1.4.325; Clang 23.1.2 Windows x64 Release,
C++26 mode, /O2 and /fp:precise. Baseline commit `f89298a` versus these changes.
1920×1080 fullscreen, uncapped, VSync off, validation and profiling disabled during
FPS measurement. Audio executes normally with only Windows output muted. Each
10-second measurement follows 140 gametics and two warmup frames. Both builds use
the same frozen copy of the user's INI. The personal INI is not edited.

SF227 uses the recorded Complex/LCA/Nexus setup; all 10,607 eligible monsters are
activated (718 actors lack a SeeState). NUTS uses BYOC/runes, all 10,606 monsters
activated, God/Fly, shooting and a corner view over the crowd. Its isolated map
fixture changes only player-1 position/angle, not monster or mod code. MAP01 uses
Doom II with all 19 monsters activated. See local runner
`build/run-vulkan-performance-final.py` and archived command arguments.

Diagnostic baseline captures showed upload CPU bursts around 12 ms/frame in
active SF227 and repeated capture/submission work in NUTS. Detailed play profiles
also show simulation dominates the fully active NUTS fight. These are inclusive
CPU wall timings, not GPU timestamps; overlapping phases must not be added.
Profiling overhead makes diagnostic runs unsuitable as headline FPS measurements.

Incremental experiments supported retaining all changes: upload pooling alone
improved one SF227 trial from 7.919 to 17.670 FPS; descriptor/command changes
improved one reduced-simulation NUTS trial from 23.438 to 29.220 FPS. Repeated
fixed-key ablation runs measured 32.011–33.172 FPS versus 28.566–29.067 without
fixed keys. Those pilots are supporting evidence; the table above is the final
combined repeated comparison.

## Developer diagnostics

Set `ZAN_VK_PROFILE=1` in the launching process environment for optional stderr
`VKPROFILE` output every 64 frames and at shutdown. It reports capture, sampler,
recording, descriptors, uploads, presentation and frame-reuse waits. Frequent
capture/sampler/descriptor phases sample one in 64 calls and extrapolate; other
phases time every call. Diagnostics are off by default and separate from
`playprofile_start` JSONL recordings. No GPU-time claim is made.

## Correctness and navigation

The new upload-order regression failed against the old allocator and passes with
usage-separated pools. Exact pixel checks cover alternating upload/draw order;
descriptor assertions cover reuse and clearing after retirement. Existing scene,
legacy blending (including the NUTS join fix), depth/stencil, effects and MSAA
checks are retained.

GitNexus CLI provided current-index navigation and impact/change analysis because
the MCP connection returned Transport closed. C++ UNKNOWN results and incomplete
PDG coverage were checked against source, compile_commands.json, Clang builds and
runtime validation; empty graph results were never treated as proof of safety.

Final verification: all 14 standalone cases passed (device/draw/batch/present/scene
on NVIDIA and AMD, draw-list invariants, 212 effect variants, legacy 1x and 4x MSAA),
with no validation errors reported. Four January interoperability cases passed:
January client to new server, and new software/OpenGL/Vulkan clients to January
server. The NUTS/BYOC/runes Vulkan spectator and player joins both received their
snapshots, rendered/captured frames and exited normally. Local evidence is in
`build/vulkan-perf-checks/`, `build/vulkan-perf-final-compat.log` and
`build/vulkan-perf-join-{spectator,player}/`.
