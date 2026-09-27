# Profile-guided actor optimization

## Scope and evidence

Implement the accepted recommendations from the MAP01 session
`20260927T161727Z-22904-1-my-session.jsonl`. Baseline: `1c175314`.
The capture is a dedicated server session, not a rendered 1080p client session.
Thinkers account for 98.5% of measured game-tick time. Sampled class totals
exceed direct thinker time and cannot predict an exact speedup.

## Implementation sequence

1. Move checkpoint serialization and flushing to one bounded worker. The owner
   copies measurements and metadata; the worker receives owned values. At most
   one checkpoint is outstanding. Busy periodic checkpoints are coalesced;
   stopping drains work before closing the file and writes a final checkpoint.
2. Exclude label preparation from sampled timings. Add sampled actor phases,
   hidden/active classification, direct ACS timing, script identity, and bounded
   timestamped slow-scope events. Preserve the existing opt-in controls.
3. Benchmark narrow serialized actor candidates: defer client-buffer queries,
   avoid movement preparation for stationary non-skulls after wind processing,
   and reject ineligible respawns before skill lookup. Preserve state transitions,
   inventory callbacks, RNG ordering, conveyors, gravity and respawning.
4. Investigate collision work with finer measurements. Never cache spectator or
   spatial state across callbacks that can mutate actors or the world.
5. Validate with copied INI, deterministic all-monster MAP01 runs, profile
   lifecycle/error tests, compiler diagnostics and January-client connectivity.
   Remove engine candidates without repeatable benefit. Build/package x64,
   review graph changes, commit and push.

## Source and graph constraints

GitNexus 1.6.12 schema-4 index and CLI status agree at baseline; content current.
Capture has Poll/Stop callers (LOW); Scope has eight importing files (MEDIUM).
Actor Tick and RunScript have UNKNOWN caller coverage: source confirms virtual
thinker dispatch and direct/synchronous ACS execution. P_XYMovement has Tick
as caller and six related processes (LOW). Its PDG contains 169 control edges;
the complete query plus source confirms wind precedes zero-motion handling,
which clears SCROLLMOVE and performs special skull state/network behavior.
PIT_CheckLine calls damage and push-special callbacks: a spectator-state cache
across its loop is unsafe. Hidden actors retain potentially meaningful ticking.
OrderedWorker owns inputs, transports exceptions, and joins before destruction.

## Acceptance criteria

- No engine state read by the profiler writer; bounded storage and queue.
- Stop/restart, normal shutdown and writer failure preserve file lifetime.
- Old captures remain readable; new timing rates and overlap are explicit.
- Actor order and January wire compatibility remain unchanged.
- Retained engine changes show measured benefit and matching deterministic state.
- User INI and original profile remain intact. Existing beneficial workers remain.

## Limits

Wall-time sampling is not a CPU stack trace or GPU measurement. Slow events
correlate scope latency with time; they do not establish exclusive causation.
Benchmarks cover selected maps/mods, not every possible mod behavior.
