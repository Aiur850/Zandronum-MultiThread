# Play-session profiling

Profiling is **off by default**. It observes normal play; it does not activate monsters, change gameplay, or change the January Zan 3.3 protocol.

## Start a capture

Add these to Doomseeker's **Custom parameters**, or to your executable shortcut:

```
-playprofile -playprofile-label oku-coop
```

The label is optional. Use the same flags for a dedicated server. Capture starts when the main game loop starts, after initial program startup.

You can also use the game console or your server console:

```
playprofile_start oku-coop
playprofile_status
playprofile_stop
```

`playprofile_stop` saves without ending your game. Start again for another session. Starting while already recording keeps the existing capture. Quitting normally automatically saves. Disconnecting, returning to a menu, or changing maps keeps the capture running until you stop it or exit.

## Find your session

The console prints the full filename. Files are saved in **profiles** beside the executable, for example:

```
build/cpp26/profiles/20260927T120000Z-1234-1-oku-coop.jsonl
```

UTC timestamp, process ID, sequence number and sanitized label identify each session. Existing captures are never overwritten. If the folder is not writable or the disk fills, capture stops and reports the error; game execution continues.

A cumulative checkpoint is queued every five seconds, and on observed map/role changes. One worker serializes and flushes copied data. At most one checkpoint is outstanding; a busy writer coalesces periodic requests until it catches up. Normal stop drains the writer and adds a final checkpoint before closing the file. Forced termination/crashes can lose the latest interval and leave a partial final line; completed checkpoints remain usable. Power loss is not guaranteed recoverable. Keep the whole JSONL file and tell the assistant its filename.

## What to capture

Play a representative session with your normal INI, resolution, mods, renderer, frame cap and vsync. Include the slowdown you care about. If diagnosing multiplayer, captures from **both server and client** are useful; they are separate processes and files. Client-only data cannot reveal the server's actor costs.

The profiler records observed map/role, framebuffer dimensions, selected performance settings, WAD basenames, build/compatibility identifiers and timings. It does not record packet contents, passwords, chat or the full command line. Labels and WAD/class names may still reveal which mods you played.

## Analyze

From the repository:

```
python tools/analyze-play-profile.py build/cpp26/profiles/SESSION.jsonl
```

The summary shows subsystem costs, per-thread activity, timing distributions, and the most expensive sampled thinker classes. It tolerates malformed/incomplete lines and reports how many were skipped. Schema 1 checkpoints are **cumulative**: do not add their totals together. Subtract adjacent checkpoints for interval analysis. Metadata is the state observed at checkpoint time, not a precise attribution of every earlier call to that map.

## Interpretation and limits

- Times are **inclusive wall time**, not exclusive CPU time. Nested metrics overlap; adding them double counts. Process CPU seconds separately cover all process threads.
- `main_loop` includes pacing/idle work. `display` and `present` can include vsync/driver waits. `render_view` measures CPU-side rendering/submission, not GPU execution.
- `game_tick` includes the game ticker; `thinkers` measures the serial thinker pass. Thinker-class timing covers virtual Tick calls from that pass, including non-actor thinkers; client player prediction outside that pass is not class-attributed.
- Thinker classes, collision and sight use independent random **1/128** sampling. Estimated totals multiply measured time by 128; rare classes or spikes can be missed. Maxima and percentiles for sampled metrics describe only captured samples.
- Histograms use powers-of-two microsecond buckets. Reported p95 is a bucket upper bound, not an exact percentile. The last bucket is unbounded.
- Thread 0 is the owner/main thread. `render_batch` includes owner work and joining; `render_consume` measures work on each participating thread, and `render_wait` measures owner join waiting. `network_output` includes compression and send on whichever thread executes it.
- At most 64 threads and 2048 aggregate rows are retained. Labels are truncated to 95 bytes; matching prefixes merge. Dropped samples are reported. Memory stays bounded; disk usage grows with session duration and number of classes.
- Stop discards scopes still in progress. Session generations prevent an old scope from entering a restarted capture. Profiler locks only protect measurement bookkeeping and never span engine work or disk IO.
- Every profiler has overhead. Disabled scopes take a flag check; enabled hot scopes are sampled. Snapshot copying remains on the owner, outside `main_loop`; `snapshot_prepare_ms` measures copying/preparing the snapshot, excluding metadata collection and queue submission. JSON serialization and file IO run on a worker; `previous_write_ms` records the preceding worker job's cost. The final write has no later checkpoint reporting its cost.
- These are instrumented scopes, not CPU stack sampling. If unexplained time dominates, targeted CPU/GPU profiling is the next step. A profile finds candidates; an A/B benchmark is needed to prove a speedup.

## Detailed actor and script measurements

Both executables support the same launch flag and console commands. The normal
`zandronum.exe` includes coarse/class measurements, ACS diagnostics, slow events
and asynchronous saving. For extra actor phases, select `zandronum-profile.exe`
in Doomseeker and use `-playprofile` as usual. Use the normal executable for
ordinary play; the diagnostic executable adds instrumentation overhead.

Measurements added in this update:

- Sampled `actor_setup` (interpolation, effects and early exits), `actor_carry`
  (conveyors/slopes), `actor_xy`, `actor_z`, `actor_water` (including poison),
  and `actor_states` (state actions/respawn checks). Labels distinguish actors
  hidden for map reset from other actors. Each selected actor uses one 1/128
  sampling decision for its phases. Early exits naturally omit later phases.
  These phase rows require the diagnostic executable.
- Direct `acs` controller timing and `acs_script` dispatch timing, including
  synchronous calls outside the controller. Labels are script names or numbers,
  copied before execution. Delayed/suspended script checks are included.
- End timestamps for `game_tick`, `thinkers`, and `acs_script` scopes lasting
  at least one 35-Hz tick (about 28.57 ms). A ring retains the latest 128 events
  per checkpoint. The analyzer deduplicates event IDs across checkpoints and
  reports coverage; sustained stalls can overwrite events between checkpoints.

Timings are inclusive: ACS, actor actions and game ticks can overlap. A slow
event establishes timing correlation, not exclusive cause. Class label
preparation is excluded from its timer; clock/probe costs and sampling error
remain. Do not add class estimates to phase or coarse totals.

The normal build compiles the original actor body with no phase probes or
extra dispatch wrapper. Actor ticking remains serialized, in the original
order. No actor, pickup, RNG, respawn or network protocol rules change.

For source builds, `tools/build-windows-cpp26.ps1 -ActorProfileDetails` (with
the usual dependency arguments) enables the diagnostic variant. Copy its
`zandronum.exe` to `zandronum-profile.exe`, then build without that switch to
restore the normal executable. The CMake equivalent is
`-DPLAYPROFILE_ACTOR_DETAILS=ON`; the option defaults to OFF. Captures record
`actor_details` so the analyzer can identify which variant produced them.

## Validation (2026-09-27)

The numbers in this section describe the original profiler. See
`profile-guided-optimization.md` for the subsequent changes and measurements.

Windows x64 clang-cl 23.1.2 release build. Software and OpenGL clients captured at 1920x1080 and saved a final record on normal window exit. Server console start/stop/restart was exercised through startup console commands, then packet-benchmark shutdown saved the restarted session. Forced termination retained readable periodic checkpoints. The standalone core passed native clang-cl C++26 and Linux ASan/UBSan checks for concurrent snapshots/recording, restart generations and capacity bounds.

Three interleaved runs per condition on Oku MAP01, 175 ticks each, activated all 23,216 monsters:

| Condition | Median thinker time |
| --- | ---: |
| Previous build | 18.345 ms/tick |
| New build, capture off | 18.288 ms/tick |
| New build, capture on | 18.542 ms/tick |

Capture added about 1.4% in this workload. Disabled timing stayed within run variation. All 175 actor-state/RNG records matched across all nine runs. This is a limited benchmark, not a universal overhead bound or proof that every game path is unchanged. Machine-readable summary: `play-session-profiling-validation.json`.

With capture enabled, the packet regression also preserved all 1,000 packet bytes and their order across serial/worker modes and compression reconfiguration. A blocked output folder was handled without preventing orderly game exit, and the analyzer recovered a valid capture with a truncated last line. An initial hidden-window server GUI command harness timed out because its synthetic button messages were not delivered; startup console commands and the core lifecycle checks provided the command-path validation instead. Interactive server GUI clicks were not automated successfully.

