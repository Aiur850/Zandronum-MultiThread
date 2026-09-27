# Profile-guided optimization results — 2026-09-27

## Retained changes

- Checkpoint JSON serialization and flushing now run on one bounded worker.
  The owner copies a snapshot and metadata; the worker receives no game objects.
  Periodic capture never waits for that worker. Stop drains it before closing
  the file, including exception cleanup.
- Label preparation no longer inflates sampled class timings. Named/numeric
  ACS dispatch measurements and timestamped slow scopes help investigate stalls.
- A separate `zandronum-profile.exe` adds sampled actor phases and identifies
  actors hidden for map reset. Use it with `-playprofile` for the next actor
  investigation. The regular `zandronum.exe` retains the original actor body.
- Both builds retain the existing network/render workers and compatibility
  string `3.3-alpha-r260112-1855`. Actor ticking is still serialized.

## Candidates removed or rejected

Three narrow actor fast paths were implemented and tested: defer client-buffer
queries, shortcut zero horizontal movement for eligible actors, and reject
ineligible respawns before looking up skill settings. Their median was
20.445 ms/tick against 20.303 ms/tick for the matching baseline. All 350
monster-state/RNG records matched across six runs, but there was no performance
gain. All three changes and their implementation comments were removed.

Skipping hidden or inactive actors wholesale was rejected: their effects,
velocities, water/poison handling, state actions and respawning can matter.
Collision caching across line checks was rejected because damage and push
special callbacks can mutate relevant state. No additional spatial cache is
shipped. Extra collision probes were removed. Actor-phase probes also had an
inactive cost, so they ship only in the diagnostic build; the experimental
actor dispatch/template extraction was removed completely.

## Measurements

Twelve interleaved runs, three per condition, 350 ticks each; Oku MAP01,
23,216 living monsters activated together, copied user INI, OpenGL 1920×1080.

| Condition | Median thinker ms/tick |
| --- | ---: |
| Previous build (`1c175314`) | 20.017 |
| Normal build, capture off | 20.155 |
| Normal build, capture on | 20.498 |
| Diagnostic build, capture on | 20.729 |

The normal disabled result was 0.7% higher, with overlapping run ranges; this
does not establish a gameplay speedup. Capture added about 1.7% in the normal
build and 2.8% in the diagnostic build relative to normal capture-off timing.
All twelve sequences of 350 monster-state/RNG records matched.

In the modded diagnostic capture (Oku + BYOC + Multi Runes), owner snapshot
preparation took 0.056–0.082 ms; preceding worker serialization/write jobs took
2.90–2.97 ms. Metadata collection and queue submission are excluded from the
snapshot figure. This demonstrates moving save work off the owner, not an
overall FPS gain. The capture identified 343 ACS script labels and hidden-actor
phases with zero dropped samples.

## Validation and limits

Windows AMD64 Release builds use clang-cl 23.1.2, C++26 mode and `/O2`.
`compile_commands.json` confirms diagnostic definitions only in that variant.
Removing diagnostic preprocessor blocks reproduces the baseline actor source
exactly. Native core/worker tests and Linux ASan/UBSan passed.

Server console start/stop/restart, normal software/OpenGL client exit at
1920×1080, modded diagnostic exit, unwritable-directory failure, old-profile
analysis and truncated-tail recovery passed. The official January client
joined with network threading both off and on. The packet test preserved all
1,000 packets byte-for-byte and in order through compression reconfiguration.

Scope times are inclusive wall time, not CPU stacks or GPU timing. Sampled
totals retain timer bias and sampling error. Slow events correlate timings;
they do not prove exclusive cause. State hashes cover selected monster fields
and RNG state, not every possible mod behavior. Disk-full failure and GUI
button injection were not automated. Normal stop may wait for pending disk IO.

See `profile-guided-optimization-validation.json` for machine-readable results
and `play-session-profiling.md` for capture/build instructions. No new gameplay
speedup is claimed; the retained changes improve profiling and remove its
synchronous checkpoint writes.
