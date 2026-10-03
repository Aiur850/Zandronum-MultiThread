# NUTS corner flight: client prediction investigation

## Reproduction and evidence

Baseline `1c395b9`, Windows x64 clang-cl C++26. Private localhost server, NUTS MAP01, BYOC 3.0 beta test 6a and Multi Runes 2.5.6. Copied user INI at 1920x1080, full OpenGL lighting and VSync; no autoload or sound. The user changed the private client to fullscreen. The original user INI was not modified.

The initial automated God/Fly run left the platform, rose above the crowd, and activated all 10,432 surviving monsters. It saved a 212-second client capture. That view did not reproduce the claimed sustained sub-1-FPS condition.

The user then flew and fired manually, refining the view to the southwest corner. F9 recorded position (-4463.958, -753.029, 394.060), angle 29.064 degrees. The screenshot shows the width of the room, thousands of monsters, and dense projectiles. The user confirmed performance was bad but no longer below 1 FPS. The final manual client/server captures both finalized normally using F10; the client capture spans 313 seconds and includes restarts of MAP01.

The heaviest approximately five-second client interval in that final capture averaged **13.10 rendered views/s**, followed by intervals near 20-28 views/s. These are interval averages, not minimum instantaneous FPS. The server generally sustained 35 simulation ticks/s during those fighting intervals. Earlier setup/restart activity had isolated longer hitches.

Raw captures:

- `build/nuts-flight-20261003-122810/profiles/20261003T162917Z-26252-3-corner-client.jsonl`
- `build/nuts-flight-20261003-122810/profiles/20261003T162918Z-26116-3-corner-server.jsonl`
- Screenshot: `build/nuts-flight-20261003-122810/corner.png`

The native UI helper was unavailable. Game-native console scripts and user input provided control. WPR CPU recording failed with 0xc5585011; no system profiling policy was changed. A temporary user-mode sampler suspended/resumed the known game thread briefly to capture instruction pointers/stacks. Its samples include waiting and sampler overhead, so are navigation evidence rather than precise CPU utilization measurements. One trial sampled an NVIDIA worker instead of the main thread and was not used to attribute engine CPU work.

Main-thread stacks identify sprite processing/drawing/lighting, NVIDIA waits beneath framebuffer Update, collision work, and `FThinkerIterator::Next` beneath `client_predict_DoPrediction`. Presentation was often about 12-15 ms per rendered frame. This does not establish whether every driver wait is GPU execution, VSync, or driver scheduling. Removing synchronization without frame-pacing/input-latency evidence was not retained as an optimization.

## Retained change

Client prediction repeatedly enumerated every thinker to find `DPusher` objects. Monsters share their default thinker list, so restricting the iterator to that list would not solve the main cost.

`DPusher` now maintains an engine-thread lifetime count, incremented by both native constructors and decremented by its virtual destructor. `HasPushers()` lets prediction omit enumeration when the count is zero. When positive, the original iterator, `Reinit`, and Tick sequence remain intact. Destroyed/unlinked pushers remain counted until GC deletes them, conservatively permitting unnecessary scans rather than skipping live pushers.

Source checks covered both constructors, native reflective construction (`PClass::CreateNew`), network creation, save/load list restoration, GC deletion, and all `ChangeStatNum` sites. No pusher copy construction or additional subclasses occur in this source. No actor order, physics, map/mod code, networking fields, worker behavior, or January compatibility string changed. No new worker or concurrent state is introduced.

## Measurements and validation

A temporary instrumented prediction translation unit enumerated the original and guarded lists, compared their exact pointer sequences, and timed the two queries before running normal prediction. Three independent NUTS runs, 350 comparisons each:

| Run | Original empty scan | Guarded empty scan |
| --- | ---: | ---: |
| 1 | 668.399 microseconds | 0.082 microseconds |
| 2 | 660.032 microseconds | 0.074 microseconds |
| 3 | 609.314 microseconds | 0.077 microseconds |

All 1,050 queries matched and found zero pushers. The robust saving is roughly **0.61-0.67 ms per empty prediction scan**. Sub-microsecond guard measurements include clock resolution/measurement overhead. This is not a measured whole-game FPS percentage.

A generated UDMF test map with wind, current, and point-pusher effects matched all 350 pointer-sequence checks (three pushers per check). Positive-pusher timings are not used as a speedup claim: the first traversal warms caches for the second. The extracted lifetime fixture passed 1,000 cycles in native Windows C++26 and Linux ASan/UBSan, including both constructors, all pusher kinds, placement/native construction, and conservative deferred destruction. These checks are not exhaustive validation of every mod or savegame.

Reproduction helpers:

- `python tools/make-pusher-lifetime-test.py`: extracts production lifetime functions into `build/tests/pusher_lifetime_test.cpp`; compile with assertions enabled and run.
- `python tools/make-pusher-prediction-probe.py`: produces a diagnostic-only replacement translation unit. Compile with the `cl_pred.cpp` entry from `compile_commands.json`, link into a private test executable, and connect to the test server. It verifies 350 prediction steps, prints `PUSHERCHECK`, then exits. Never deliver this executable; force recompilation of the original translation unit for release.

Detailed capture intervals and audit results: [nuts-corner-prediction.json](benchmarks/nuts-corner-prediction.json).

## GitNexus and remaining limits

GitNexus was used for concept queries, symbol context and upstream impact. Prediction/GL member symbols were unresolved; pusher class impact was CRITICAL (14 direct graph entries and 58 reported process groups). Several edges have missing identity or unrelated import expansion. Actual relationships were therefore confirmed in source and the compiler/runtime checks above, not inferred from an empty graph result.

This change reduces client prediction overhead. It does not make this dense scene consistently smooth or resolve all renderer costs. Further renderer work needs controlled draw-submission/GPU and frame-pacing measurements, particularly for the dense translucent projectile view.
