# SND15 sprite bursts and movement

The second SND15 client profile at revision `0f5e599` showed two large
costs at the same time. Between the 10 and 15 second checkpoints, the
game spent 2.28 seconds ticking thinkers and 2.18 seconds in the display
call. It completed 188 frames in 5.02 seconds (37.5 FPS). Sampled thinker
counts suggest about 11,600 FireSpark and 10,400 BoulderSmall updates
per tick. ACS accounted for about 22 ms over the entire interval. The
profile contains aggregate measurements and no replay of the camera path.

## Changes

* **Visibility.** For large, unsplit actor lists in Vulkan, project each
  billboard once and reject offscreen quads before sorting. The same
  conservative side-plane test applies in both paths. A sample from the
  stress test had 12,920 offscreen quads among 33,396 sprite visits.
* **Submission.** Capture all four vertices together. Reuse shader blocks
  only after a full byte comparison and pipelines only after a complete
  key match. Grow reusable geometry buffers with bounded headroom.
  Translucent draws retain their original ordering and adjacent batching.
  In one busy frame the shader data fell from 8,727,616 to 187,072 bytes
  with the same 134,082 vertices, 216,816 indices and 18,564 batches.
  Grouping by texture did worse in testing and was discarded.
* **Movement.** Use the existing crossing iterator for line contacts and
  sector links. This also helps moving effects that need their sector
  membership updated even when they ignore collisions. Unrestricted
  spectators still collect every eligible special. A contact can change
  spectator state. Recheck it before advancing to the next contact.
* **Light links.** A temporary index finds existing links as a light moves.
  A crowded index falls back to list lookup. Link order stays intact.
  In separate instrumentation the mean relink time per tick fell from
  0.788 to 0.692 ms across two runs per build. The ordered hashes of
  linked sides and subsectors agreed at all 189 measured ticks.
* **Worker preparation.** With `r_threaded_render` enabled, the render
  workers transform and test groups of 256 sprites using fixed view
  matrices. The owner reads actor flags, waits for the workers, then
  applies lighting and submits the sorted visible quads. Mixed geometry,
  models, ambiguous sort keys, nonstandard transforms and lists under
  1,024 entries keep the existing path. Actor ticks remain serial.

The movement changes apply to the client and server. The light changes
apply to OpenGL and Vulkan. The new draw and preparation paths are Vulkan
specific. There are no new settings, network messages or asset changes.

## Measurements

Windows x64 Clang Release, RTX 4090, Vulkan at 1920 x 1080, threaded
rendering on. The ordinary replay and final 45-boulder comparison
requested a 144 FPS limit and VSync. The same recorded
SND15 fight used Lexicon build 133 with Nexus and Infinity Gods 0.8.
The player fired three times and moved around under god mode. The test
used a hidden window with sound processing enabled and output muted.
Presentation timing may differ during interactive play.

Frame rates use the reciprocal of mean frame time between consecutive
display completions. The slowest second counts completions over rolling
1,000 ms windows. Each number below is a median of run statistics.
The baseline was `0f5e599`. Frame times include game logic. Display time
is a subset of frame time and includes presentation.

| Workload | FPS | Slowest second, FPS | 95th percentile frame, ms | Display, ms/frame | Thinkers, ms/tick |
| --- | ---: | ---: | ---: | ---: | ---: |
| Recorded fight | 111.99 to 112.82 | 89.0 to 84.0 | 18.36 to 18.13 | 6.03 to 6.01 | 7.15 to 7.02 |
| Burst with 45 boulders/tick | 14.68 to 20.81 | 9 to 14 | 106.82 to 75.70 | 23.02 to 17.00 | 16.75 to 15.97 |
| Burst with 95 boulders/tick | 9.17 to 15.10 | 5 to 6.5 | 191.58 to 144.67 | 27.49 to 19.31 | 19.52 to 18.13 |

The stress tests added real client-side mod actors to the same demo in
test builds only. Per tick from 146 through 419, a deterministic generator
requested 485 FireSpark, 57 FireParticleFloat, 3 ApocalypseMeteor and
either 45 or 95 BoulderSmall spawns near the player. Timings cover ticks
215 through 403. The two workloads averaged 37,279 and 45,607 thinker
updates per tick. These tests exaggerate overdraw and estimate the effect
of sustained bursts. They cannot predict the exact gain on a live server.

The 45-boulder workload used five runs per build. It includes a slow
baseline outlier (6.73 FPS). The last two comparisons used the final
code with nested-view protection and refactored projection checks.
Those runs alone averaged 14.47 and 20.28 FPS. The 95-boulder stress
test used two runs per build before those final safeguards. The ordinary
replay used three valid runs per build, the final code, no added actors
and ticks 117 through 999. A run with stationary coordinates and no
thinker updates during that interval was rejected and repeated. Average FPS in ordinary play was
within run-to-run variation. The slowest seconds were 92, 89 and 89 FPS
before and 84, 83 and 97 FPS after. The median fell despite the best run
improving. There was no consistent improvement for this lighter route.

## Verification

* A fixed-step replay matched all 455 recorded ticks for thinker counts
  and hashes of actor position, velocity, state duration, health, sprite,
  frame and alpha. Coverage is limited to those fields.
* With texture sorting disabled and the view time fixed for comparison,
  all six sampled frames matched a baseline image in at least one run.
  Two varied between runs. A separate in-process comparison checked
  over 6.8 million draw submissions against the source vertex and
  shader data and the original pipeline map. The optimized stream uses
  different offsets for reused shader blocks.
* `tools/test-line-crossings.py --asan` compares movement, spectator,
  floor and teleport scans, including nested scans, callback order and
  visit stamps. `tools/test-position-candidates.py --asan` covers
  sector membership. `tools/test-visual-updates.py` compares billboard
  math and light updates and exercises the index overflow path.
* The Vulkan draw-list and legacy tests cover parameter collisions, list
  reset, textured and untextured quads and view snapshots. The scene,
  batch, draw and effect checks and the multisampled legacy test also ran.
