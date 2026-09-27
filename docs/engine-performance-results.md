# Engine performance work: results and defaults

Windows x64 Release, clang-cl 23.1.2, engine C++26 mode. Runtime compatibility remains `3.3-alpha-r260112-1855`. Actor ticking, gameplay callbacks and RNG ordering remain serial.

| Area | Result | Default |
|---|---|---|
| Serial collision iterator storage | About 0.8% lower thinker time in final all-aggro Oku single-player comparison; no allocation spill in the measured workload | Enabled |
| Serial sight rejection | Avoid unnecessary sector-index calculation when no reject matrix exists; no separate speed claim | Enabled |
| Software wall/slope rasterization | Oku RenderView median 1.29865 to 1.04260 ms (19.7% lower); generated large-slope scene 1.53100 to 0.43915 ms (71.3% lower) | Enabled |
| Texture upscaling | 512x512 isolated kernels about 2.1?4.3x faster; small-image serial fallbacks | Enabled when upscaling is used |
| Additional command encoding worker | About 0.26 ms/tick measured encoding, with live-state/order dependencies; no profitable worker demonstrated | Remains serial |
| Existing packet compression/transmission worker | Preserved; ordered byte-equality/drain regression passed | Enabled |

These numbers measure different components and workloads; they must not be added together or treated as an overall FPS gain. Renderer tests used copies of the personal INI at 1920x1080, windowed, uncapped, vsync off. The original INI is unchanged. Texture upscaling is disabled in that INI, so the texture worker does not improve FPS with the current setting.

## Validation

- Full Windows engine build and generated protocol translation units compiled in C++26 mode.
- Original/current collision traversal agrees across duplicates, bounds, overflow and nested iterators. Per-tic monster hashes and selected RNG checks matched the capacity-10 and capacity-64 builds for 175 ticks; this is not a complete whole-engine state proof.
- Windows component fixtures: collision iterator; 640 slope/wall cases; actual wall dispatcher with 850,962 pixels and untouched padding; 405 texture cases. Portable raster/texture components passed ASan/UBSan and TSan as documented in their reports.
- Pixel comparisons against the original software drawers; exact serial/parallel texture comparison before upload.
- Official January client joined the new server; new software and OpenGL clients joined the official January server and received authenticated snapshots.
- Final packet regression: 1,000 byte-identical packets in order through codec reconfiguration and orderly shutdown.
- All 23,241 server monsters and 23,216 single-player monsters activated on Oku MAP01, with `missing=0`.
- All PK3 entry contents match the baseline; binary PE machine is AMD64. No personal INI or IWAD is packaged.

See [final validation evidence](benchmarks/final-performance-validation.json), [actor report](serial-actor-optimization.md), [wall/slope report](wall-slope-workers.md), [texture report](texture-workers.md), and [command encoding assessment](server-command-serialization.md).

## Graph and concurrency review

GitNexus query/context/impact and PDG evidence guided navigation. Source, compile commands, Clang diagnostics, exact-output fixtures and runtime instrumentation determined C++ safety. Graph UNKNOWNs were checked against source; incomplete execution-flow coverage was not treated as absence of callers. New jobs use immutable snapshots or input pixels and disjoint outputs, with synchronous owner joins. OpenGL calls, actor state, protocol decisions and client bookkeeping stay on their owners.

Further serialized collision work is documented in [the follow-up report](serial-collision-followup.md), with an additional observed 0.4-0.6% reduction in thinker time against the already optimized build.

The later [movement/collision bookkeeping pass](movement-collision-bookkeeping.md) skips repeated sector-pair work, avoids inactive player-unblocking class checks and makes the unchanged distance helper available for inlining. Six alternating single-player runs per build measured 16.6350 versus 16.6895 ms median thinker time (0.33% higher, overlapping ranges), so this pass does not establish another single-player/FPS speedup. Operation counts and correctness evidence are reported separately from timing.

The same pass's six default-server runs per build measured 37.3870 versus 37.4865 ms (0.27% higher, overlapping ranges). An initially favorable three-run result did not hold after repetition; no consistent default-server improvement is claimed.

[Server recipient selection](server-recipient-selection.md) now avoids full-slot scans for directed commands and skips empty broadcast slots more cheaply. Focused selection costs decreased substantially for sparse servers, but Oku tests with the packet worker enabled showed no reliable whole-tick improvement. The report includes the dense-slot tradeoff and compatibility evidence.

[Movement sector reuse and GL state submission](spatial-gl-state.md) removes a repeated gameplay BSP query on successful movement and filters duplicate blend/alpha submissions. Oku single-player thinker runs observed 2.56% lower median time; the GL change did not establish a consistent default-settings frame-time gain. State/RNG, fresh-BSP-reference, GL pixel, and January interoperability checks passed as detailed in the report.
