# Renderer workers

Preserve the network output worker and January 3.3 wire compatibility. Actor
threading experiment commits were reverted; no thinker concurrency is retained.

## Ownership and ordering

* Software: `R_DrawNormalPlane` -> `R_MapVisPlane` -> `R_MapPlane` runs mapping
  on the owner. Capture each disjoint span's destination, texture, colormap,
  blending tables and fixed-point coordinates. Rasterize sufficiently large
  planes with a persistent bounded pool, joining before returning to the caller.
  Never parallelize different planes: their translucent coverage can overlap.
  Existing serial functions remain the reference and small-job fallback.
  Camera textures can alias their canvas: reject parallel dispatch when the
  sampled source range overlaps the destination canvas buffer.
* OpenGL: retain GL/context ownership and all draw calls. Sort independent
  opaque/masked lists concurrently at the existing pass boundaries. The qsort
  comparator needs a thread-local list context. Keep each list's existing qsort
  algorithm and transparent BSP sorting. Do not move multipass sorts ahead of
  base/light passes.
* Additionally sort large sprite-only leaves using immutable depth/index keys.
  Join before touching SortNodes. Require unique keys and subtraction-safe
  ranges; otherwise use legacy qsort. Validate exact order in both compatibility
  modes. Partitioning/splitting of translucent walls and planes stays serial.
* Pool: three helpers maximum, owner participates, synchronous exception
  propagation after join, no outstanding work across frames/portals/map changes.
* No actor, RNG, protocol, packet worker or user INI changes.

## Evidence and validation

GitNexus impacts: R_DrawNormalPlane LOW (R_DrawSinglePlane); RenderScene LOW
(DrawScene -> ProcessScene -> RenderViewpoint); D_Display LOW (D_DoomLoop).
Sort/dicmp/GLDrawList UNKNOWN: array receiver and callback edges unresolved.
Source confirms nine Sort sites in RenderScene and the qsort callback. MCP
staleness metadata remains inconsistent with the freshly rebuilt CLI index.
Incremental indexing later produced corrupt symbol strings. A forced full
reindex restored coherent change reports: 28 files / 104 mapped symbols, no
partial/truncated flags, low reported risk. Missing process/call edges are
limitations of the graph, not evidence of zero runtime impact. RenderScene
call-site changes were also inspected directly and compiled by clang-cl.

Validate pool lifecycle, reuse, exceptions, disjoint writes and serial equality
with standalone tests and sanitizers. Validate captured software spans against
the original span functions and GL list order against serial qsort at runtime.
Build with the existing x64 clang-cl C++26 compile database. Measure renderer
time in matched serial/threaded runs with vsync/frame cap disabled, report
coverage and frame-time limits. Inspect source for any additional renderer path;
legacy Polymost is debug polygon drawing, not another complete game renderer.
