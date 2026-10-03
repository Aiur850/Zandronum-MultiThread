# Engine optimization checkpoint (experimental)

This checkpoint preserves work in progress at the user's request. It is not a
validated performance release. The optional native Vulkan renderer has not yet
been implemented.

## Class ancestry candidate

Class loading builds immutable preorder subtree intervals. Indexed ancestry
queries use an interval comparison; unindexed/loading queries retain the parent
walk. Class creation and deletion invalidate the index. The implementation
passed 3,888,000 standalone comparisons against the original predicate,
including invalid forests and a 200,000-class chain. A focused query benchmark
was approximately 8–12 times faster; this is not an application speedup.

An uncontended, sound-enabled SF227 comparison at 1920 × 1080 used the same
copied user INI, mod order, seed, 105-tic warmup, and 2,100 measured tics. Both
runs activated 10,607 monsters. No manual input was used. Windows muted the
process audio session without disabling game sound processing.

| Run | Mean thinker ms | p95 ms | Maximum ms |
| --- | ---: | ---: | ---: |
| ancestry-clean-baseline-20261003-160938 | 23.247 | 78.090 | 142.297 |
| ancestry-clean-candidate-20261003-161116 | 23.181 | 77.852 | 122.207 |

The 0.28% average difference is not convincing evidence of an end-to-end gain.
The maximum alone is not evidence of a gain either. Both executables included
the ACS debug guard, so this pair isolates the ancestry candidate. Additional
runtime oracle, lifecycle, compatibility, and repeated performance checks remain
outstanding before deciding whether to retain this candidate.

## Other work

- ACS start/finish messages skip string construction when `developer` is false;
  performance validation remains outstanding.
- A per-iterator last-class cache was removed after mixed-class microbenchmarks
  regressed. It is not part of this checkpoint.
- Benchmark warmup allows mod spawners to initialize before monster activation.
- The optional `--mute-helper` benchmark argument mutes only the child process's
  Windows audio session. The user's original INI is not modified.
- Previously published sound-channel indexing remains intact.

## Delivery status

The local normal executable contains the experimental ancestry candidate. The
profiling executable and packaged release have not been updated for this
checkpoint. Full renderer work, runtime validation, and final release packaging
remain pending. Earlier runs with manual input or simultaneous indexing/builds
are excluded from performance claims.
