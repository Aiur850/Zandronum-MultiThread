# Software walls and slopes

`r_threaded_walls` and `r_threaded_slopes` default to true and also require `r_threaded_render`. Small surfaces remain serial (at least 128 columns and 65,536 covered pixels are required). Actor ticking and OpenGL calls are unaffected.

## Ownership

Wall texture lookup, light lookup and original column clipping stay on the owner. Captured columns preserve the original single/four-column fraction updates and colormap choices, including the original four-column bottom-tail choice. Workers rasterize disjoint 64-row bands, then join before `NetUpdate`. Canvas and warped wall textures retain the serial path. The optional wall path is restricted to the portable drawers, matching the current NOASM x64 build.

Slope snapshots copy plane coefficients, lighting inputs, texture offsets, destination and immutable texture/colormap pointers. Each executing thread owns its lighting scratch. The original mapper remains the fallback and validation reference. Self-referencing canvas buffers are rejected from the parallel path. The original 16-pixel perspective approximation and one-pixel tail behavior are preserved.

No worker changes texture caches, CVARs, actor state or renderer globals. The owner waits before reusing captured buffers. The only shared writes are disjoint framebuffer intervals. Worker-pool synchronization was previously covered by lifecycle/exception tests; extracted slope kernels passed ASan, UBSan and TSan.

## Results at 1920x1080

Four alternating pairs, 60 warmup and 1,200 measured frames per run, without pixel validation:

| Workload | Previous threaded renderer | New threaded renderer | Time reduction |
|---|---:|---:|---:|
| Oku MAP01 start, no monsters | 1.29865 ms | 1.04260 ms | 19.7% |
| Generated triangle with sloped floor | 1.53100 ms | 0.43915 ms | 71.3% |

Values are medians of mean `RenderView` time. The prior binary is commit 8dec1bf with its plane/sprite workers already enabled. These are renderer measurements, not whole-game FPS or server performance. The synthetic fixture emphasizes large surfaces and is not representative of every map.

The first implementation dispatched narrow columns and regressed Oku by roughly 26%. It was replaced by row bands after measurement; that implementation is not enabled or retained as an option.

## Verification

- Oku validation compared 59,697,000 wall pixels and 63,351,700 existing flat-plane pixels against the original routines.
- The slope fixture compared 387,964,800 wall/slope pixels in the initial validation run; the final band implementation is also exercised separately.
- 640 extracted original/snapshot slope cases cover texture sizes, constant/varying lighting, both gradient directions and short/16-pixel/tail spans. ASan, UBSan and TSan passed.
- The original user INI and WAD are not changed. `tools/make-render-workload.py` creates a separate fixture containing map data only.

Use `tools/benchmark-renderer.py --validate` separately from timing runs. `tools/make-raster-reference-test.py` generates the component test under `build/tests`.
