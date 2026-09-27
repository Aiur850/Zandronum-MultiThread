# Spatial lookup reuse and OpenGL state submission

Baseline: `06a3749`, branch `engine-performance-workers`.

## Scope and invariants

1. Reuse the destination gameplay sector already returned by `P_CheckPosition` when `P_TryMove` relinks a successful move. Use the existing sector-taking `LinkToWorld` overload, retaining the independent rendering BSP traversal and all blockmap/sector-link updates. Do not cache coordinates across calls, change collision/callback order, or parallelize actors.
2. Suppress identical blend/alpha API calls through `FRenderState`. Track desired and submitted values separately, initialize unknown submitted state, invalidate on context initialization, and preserve immediate/direct versus deferred application. Fix the deferred alpha setter's existing incorrect `glBlendFunc` call. Do not reorder or batch geometry, change transparency order, or move GL access to workers.

## Source and graph review

- `P_TryMove` overload has UNKNOWN graph impact. Source callers include `P_Move`, sliding, player movement and the wrapper with local `FCheckPosition`. `P_CheckPosition` assigns `tm.sector` from gameplay nodes before collision callbacks; that field is not rewritten along the successful move path. Rendering nodes are deliberately separate, including for malformed/overlapping sectors. Only one repeated gameplay traversal is removed.
- `BlendFunc` has HIGH graph impact (sprites, flats, portals, 2D effects); alpha/equation setters MEDIUM. `Apply` and `Reset` graph edges are incomplete. Source inspection finds actual setters and Apply uses across sprites, walls, decals, models, sky, portals, wipes, and 2D. Raw changes to these states outside the state manager occur in framebuffer initialization; there are no GL attribute-stack restores in this source.
- All work stays on existing simulation/render owners. Existing network, software raster, GL sorting, and texture workers remain.

## Validation and acceptance

- Build with the existing clang-cl C++26 Windows x64 Release toolchain.
- During explicit actor profiling, compare each reused sector against a fresh gameplay BSP lookup; record checked count. Compare per-tick monster state/RNG traces against baseline, all Oku monsters activated. Benchmark without validation instrumentation.
- Extract the production GL state setters/application into a fixture with a fake driver and an independent desired-state oracle. Cover direct/deferred transitions, repeated/changed states, invalidation/context replacement, reset, alpha thresholds, blend equations, and duplicate-call elimination. Run Windows and sanitizer checks.
- Compare baseline/new frozen OpenGL captures and benchmark RenderView at 1920x1080 using copies of the personal INI; keep visual validation separate from timings. Exercise normal and deferred modes.
- Run January client/server interoperability and packet-worker ordering regression. Preserve `3.3-alpha-r260112-1855` and personal INI.
- Record gains, regressions and uncertainty separately for each component. GitNexus change gate before commit; push and update local package.

## Outcome

Both scoped changes were implemented. Movement observed a 2.56% median thinker-time reduction; default GL frame timings remain inconclusive despite duplicate-call elimination. See `docs/spatial-gl-state.md` and `docs/benchmarks/spatial-gl-state.json` for validation, measurement limits, and the optional benchmark capture hook used identically for old/new rendering comparisons.
