# Movement sector reuse and OpenGL state submission

Baseline: `06a3749`, Windows x64 Release, clang-cl 23.1.2, C++26 mode. Hardware: Ryzen 9 7950X and RTX 4090. Tests use isolated copies of the personal INI at 1920x1080.

## Movement: reuse the checked gameplay sector

`P_CheckPosition` already finds the destination gameplay sector and stores it in the caller's `FCheckPosition`. A successful `P_TryMove` now supplies that result to the existing `LinkToWorld(sector_t *)` overload. This removes one gameplay BSP traversal per successful move. The rendering BSP lookup, sector/blockmap links, collision callbacks, and actor order follow their existing paths. The reuse lives within that move; it introduces no persistent cache or worker.

The distinction between gameplay and rendering nodes matters for overlapping/malformed sectors. This change reuses only the gameplay sector, leaving the separate rendering-subsector lookup intact. Gameplay nodes are assigned during level setup/node construction; moving floors and polyobjects do not change the meaning of this point query during the move. Source inspection found no subsequent assignment to `tm.sector` before relinking.

During explicit `-mtbench +mt_bench_profile 1` runs, each reuse is checked against a fresh gameplay BSP traversal and a mismatch is fatal. Outside profiling, that reference query and its timing/counter are disabled.

### Results

Oku MAP01, seed 12345, 175 ticks, all **23,216** living single-player monsters activated. Four runs per build, ordered baseline/candidate/candidate/baseline in groups of two, with a 35-FPS cap:

| Metric | Baseline | Updated |
| --- | ---: | ---: |
| Median of per-run mean thinker time | 16.9600 ms | 16.5265 ms |
| Run range | 16.315-16.995 ms | 16.045-16.614 ms |

The observed median reduction is **0.4335 ms, or 2.56%**. This measures thinker execution in this single-player workload, not total FPS or a measured dedicated-server speedup. The sample is small and run ranges overlap.

- All **175** per-tick monster-state and selected-RNG traces matched the original baseline.
- Single-player reference validation checked **1,224,334** relinks without a mismatch.
- An official January client joined the updated server. Both packet-worker settings activated all **23,241** living server monsters, and each checked **1,224,324** relinks without a mismatch. Profiling runs are correctness evidence, not performance comparisons.

## OpenGL: filter duplicate blend/alpha submissions

The centralized direct setters now compare requested blend factors, alpha function/threshold, alpha-test enablement, and blend equation with the last submitted values. Desired values are also kept current for direct/deferred mode switches. Submitted state is invalidated at context initialization; the alpha-test cache has an explicit unknown value. An existing deferred-path typo was corrected from `glBlendFunc` to `glAlphaFunc`, and desired alpha-test state is initialized to the renderer's startup default.

Source audit found raw writes to these GL states only in the state manager and framebuffer initialization, with no GL attribute-stack restoration elsewhere. The optimization keeps calls on the render owner and preserves geometry submission order/count, including transparency ordering.

### Results

The extracted production-state fixture passed **200,000** transitions against an independent fake-driver oracle. It covers direct/deferred switches, invalidation, simulated replacement contexts, reset, alpha clamping, and changed/repeated settings. In the repeated direct-state case, the former path would issue 40,000 calls; the updated path issues **four**. This is a focused synthetic call-count result, not a measured whole-game call reduction. Windows C++26 and Linux ASan/UBSan runs passed.

Frozen OpenGL RenderView measurements used Oku MAP01 with monsters visible from `(-10000, 6000, 0)`, uncapped, vsync off. The initial four 1,200-frame runs per build/worker setting were followed by six 2,400-frame runs per setting in reversed build order. Longer-run medians:

| GL sort worker | Baseline | Updated | Observation |
| --- | ---: | ---: | --- |
| Enabled (default) | 0.63050 ms | 0.63365 ms | 0.50% higher, with substantial variation |
| Disabled | 0.67415 ms | 0.66515 ms | 1.34% lower |

The initial enabled-worker medians were 0.6093 versus 0.6424 ms. These runs **do not establish a consistent rendering/FPS gain with the default settings**. The retained change eliminates redundant API submissions and fixes deferred alpha application; its end-to-end timing benefit remains workload dependent. The actor and renderer numbers must not be added together.

### Rendered-output validation

Baseline versus updated direct and deferred paths matched **all 2,073,600 RGB pixels per capture**, across Doom II MAP01, Oku MAP01, and a generated scene containing normal, translucent, additive, subtractive, and fuzzy sprites. These are completed RenderView captures, before subsequent 2D HUD drawing. Local PNGs/logs are in `build/gl-state-capture-{doom2,oku,blends}`. Capture hashes are in the raw evidence.

The optional `-renderbench-capture <path>` hook captures after explicit benchmark measurement finishes. It runs only with the existing benchmark launch/measurement controls and adds no normal-frame work. For capture comparison, the old GL and movement sources were rebuilt with this same hook and inactive extended actor-profile counters. Timing comparisons use the original unmodified baseline executable. The initial delayed-console capture approach failed because level loading/freezing stops those delayed thinkers; it was replaced by the deterministic frame-completion hook.

## Build, compatibility, and review

- Windows x64 engine build passed; AMD64 PE machine and actual C++26 compile commands are recorded in the evidence.
- January client to updated server, and updated software/OpenGL clients to January server: authenticated snapshots received at 1920x1080. One concurrent launch timed out at Windows input initialization; the complete sequential retry passed. Its cause was not established, so concurrent-launch results are not used as performance evidence.
- Software regression compared 48,193,300 plane pixels and 93,000,900 wall pixels successfully. The packet-worker regression produced 1,000 byte-identical packets in order through reconfiguration and orderly shutdown.
- Compatibility string remains `3.3-alpha-r260112-1855`. Existing network compression/transmission, software rendering, GL sorting and texture workers remain enabled as before. No protocol, asset, or personal-INI change is required.
- GitNexus identified HIGH impact for blend-state changes and MEDIUM impact for alpha/equation setters. Some C++ overload/caller and PDG queries were unresolved; those were followed through source rather than treated as safe. All impacted state semantics were checked with the compiler, fixture, and runtime comparisons. Source audit and tested scenarios support this bounded change; they are not a playthrough of every map/mod.

Raw evidence: [spatial-gl-state.json](benchmarks/spatial-gl-state.json). Plan: [spatial/GL plan](plans/2026-09-26-spatial-gl-state.md).

## Reproduce

- `tools/benchmark-actors.py` with the baseline/current EXEs, personal INI, Doom II IWAD and Oku PWAD. Use `--profile --extra +mt_bench_verify 1` for correctness, and omit both for timing.
- `python tools/make-gl-state-test.py`; compile `build/tests/gl-state-test.cpp` with assertions enabled, then run it. ASan/UBSan can use the same generated file.
- `tools/benchmark-renderer.py --renderer 1 --runs 3 --frames 2400 --start -10000 6000 0 --monsters --freeze`, with EXE/INI/IWAD/PWAD arguments.
- `tools/make-gl-state-workload.py <output.wad>` creates the asset-free blend scene. `tools/test-gl-state-captures.py` accepts `--old`, `--new`, `--ini`, `--iwad`, optional `--pwad`, and a fresh `--output` directory. Both capture executables must include the capture hook; to reproduce the baseline build, apply only the capture-hook addition to baseline `06a3749`.
- Existing `tools/test-renderer-compatibility.py` and `tools/benchmark-network.py --count 1000 --reconfigure` cover interoperability and packet ordering.
