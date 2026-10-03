# Ordered sound-channel lookup (2026-10-03)

## Result

Sound-enabled full-mod SF227 singleplayer, 1920x1080 OpenGL, copied user settings,
same mod order, seed and 700 measured thinker ticks per run:

| Build | Mean thinker time, two runs | Captured average FPS | Worst main-loop stall |
| --- | --- | --- | --- |
| Baseline `6809250` (stack-overflow fix already included) | 203.8 / 236.6 ms | 1.61 / 0.48 | 13.42 / 14.35 s |
| Ordered actor/sound indices | 28.5 / 30.3 ms | 7.78 / 4.48 | 1.59 / 1.58 s |
| Final indices, excluding evicted channels from sound-limit search | 23.6 / 24.2 ms | 9.39 / 8.56 | 0.46 / 0.89 s |

The average thinker time across these tests fell about **89.1%**. Restricting
the sound-limit index to eligible channels reduced it a further **18.6%** relative
to the first index. This is a workload-specific observation, not a universal
application speedup or a claim that SF227 is now consistently smooth.

These changes benefit clients and singleplayer. Dedicated servers do not mix
game audio; no dedicated-server performance improvement is claimed here.

## Implementation and ordering

`TOrderedSoundChannels` maps an actor or sound ID to an intrusive list containing
only matching channels. Its map elements retain stable addresses across rehashes.
Lookup does not allocate. Removal is constant time apart from the hash lookup.
New channels normally insert at the head; relinking and restoring an older
channel insert by its original 64-bit creation ordinal. Query traversal is
proportional to matching channels, rather than all sounds in the map.

The global `Channels` list is unchanged. Actor and original-ID lists include
evicted sounds; resolved-ID lists include only non-evicted sounds because those
alone count toward nearby-sound limits. The original predicates, seen-mask
updates, first-match rules, compatibility flags and early limit exit remain in
place. In particular, the restart exemption is not moved ahead of the limit
count, and a first-match sound-ID mismatch is not changed into an any-match test.

Membership is maintained at allocation, initialization, return, relinking,
stop/detach, eviction, restart success/failure and savegame load. Null actor keys
are retained where the original query would match them. The union-only predicate
in `S_StopAllSoundsFromActor` is deliberately unchanged. Transient links add
56 bytes per channel on x64, plus map storage for distinct keys. Actor layout,
savegame fields and network messages are unchanged. Existing network/render
workers and the compatibility string `3.3-alpha-r260112-1855` are retained.

No audio worker was introduced. Source inspection of the FMOD update/callback
path, Clang C++26 builds using `compile_commands.json`, and runtime ownership
checks support the existing serialized channel-access model. GitNexus navigated
these paths; its graph is not relied on to prove thread safety.

## Validation

- The production index passed 100,000 randomized lifecycle operations and
  2,697,456 comparisons against a sorted global-list oracle, including rekeying,
  reuse, empty/null-equivalent keys and rehashing. A 200,000-channel list passed.
  Deliberately replacing ordered insertion with unconditional head insertion
  caused the test to fail, confirming that it detects ordering regressions.
- Five million comparisons used the actual old/current query function bodies:
  used-channel results and seen masks, first-match actor playback, singular
  sounds, and nearby-sound limits. Position calculation was mocked identically
  for both versions. This does not establish complete renderer equivalence.
- In a full-mod validation run, 2,812,914 queries included 20,682 complete
  indexed/global subsequence comparisons. All 1,109,605 observed channel
  callbacks passed thread ownership checks. No mismatch occurred. Checks cover
  the first 20,000 queries and every 4,096th query thereafter; they are not
  exhaustive for every possible runtime state.
- Real engine fixtures created 32 looping actor sounds and exercised sound-device
  reset and save/load in both directions between baseline and indexed sound code.
  Both loaded successfully; the indexed paths also passed their runtime oracles.
  The fixture delays commands until the level exists. Startup `wait` thinkers
  would otherwise be discarded on map load, and queued commands following a save
  can themselves be serialized; the harness accounts for both behaviors.
- The earlier stack-overflow regression still passes 1,000 old/new restoration
  cases and a 200,000-channel traversal.
- The final release candidate completed a longer 2,100-tick SF227 run and exited
  normally with a final capture: mean thinker time 25.36 ms, p95 45.33 ms.

Diagnostic code is guarded by `SOUND_INDEX_VALIDATE` and absent from normal and
profiling delivery builds. It does not add release lookup or callback overhead.
Diagnostic fixture executables additionally contain a command hook and must not
be used as delivery binaries. Their baseline sound implementation comes from
`6809250`, compiled against the current transient channel layout; the wire/save
representation remains unchanged.

## Reproduction

From an x64 Visual Studio environment with the project's Clang toolchain:

1. Compile/run `tools/test-sound-channel-index.cpp` with
   `clang-cl /O2 /std:c++latest /EHsc` and assertions enabled (no `/DNDEBUG`).
2. Run `python tools/make-sound-query-test.py`, then compile/run the generated
   `build/tests/sound-query-test.cpp` with the same options.
3. Build normally using `tools/build-windows-cpp26.ps1` and the project's existing
   dependency arguments. Run `python tools/build-sound-index-validation.py` with
   Ninja and CMake on PATH to create diagnostic fixtures and restore the normal
   object/executable afterwards.
4. Run `tools/test-sound-channel-lifecycle.py --exe <indexed-fixture.exe>
   --baseline <baseline-fixture.exe> --iwad <doom2.wad> --ini <user.ini>`.
5. Run `tools/benchmark-sound-channels.py --exe <candidate.exe>
   --commands <prior-fixture-commands.json> --ini <user.ini> --tics 700`.
   The command manifest supplies local IWAD/mod paths. Runs copy the INI, assets
   and executable into a private build folder; they do not modify mod files or
   the supplied INI. Profile captures finalize when each test closes normally.

## Measurement limits and remaining work

Raw aggregates and executable hashes are in
`benchmarks/sound-channel-index.json`. Timing runs use release executables without
validation instrumentation. FPS is rendered frames divided by capture duration,
including startup/initial actor work within the capture. It applies to the fixture
camera, not every possible view or fight. No exact audio waveform comparison was
performed.

The initial activation pass encounters replacement spawners with no SeeState;
over 10,000 targeted monsters appear later. Early targeting timing differs between
runs. Audio completion follows wall time, so fixed-seed runs are not exact
deterministic replays. Baseline runs also overlapped brief diagnostic compilation;
the large results are useful workload evidence, not a tightly controlled CPU-only
measurement. These limits preclude attributing every millisecond to one lookup.

After the first index, 760 game-thread stack samples still put about a third of
samples in nearby-sound checks. This motivated the active-channel index. Further
optimization should be based on fresh client and server profiles separately;
remaining actor, collision, script and rendering work is not eliminated by this
audio change. No sound cap, sound throttling, mod alteration or actor parallelism
is introduced.
