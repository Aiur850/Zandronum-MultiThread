# SF227 sound crash and remaining slowdown (2026-10-03)

## Evidence

The user capture `20261003T180436Z-27300-1-server-session.jsonl` is
**singleplayer**, despite its label. It used commit `fe1380e`, the detailed
profiler, OpenGL at 1920x1080, and the recorded Complex/Nexus/Infinity mod stack.
Its final checkpoint is at 25.8 seconds and is not final. The last completed
five-second interval contains 232 frames; it does not record the subsequent
freeze. Therefore that file alone cannot explain the reported one-FPS collapse.

The Windows dump for process 27300 retains an original exception of
`0xc00000fd` (stack overflow) and over 16,000 nested sound-restoration frames.
There are 16,064 distinct recoverable channel addresses in those frames, with
no repeated address. The earlier normal-executable dump for process 25496 has
the same fault, verified with its matching PDB. The later access violation
reported by Windows occurs in the crash reporter while enumerating modules.
The profiling executable's original PDB had been overwritten by a normal
build; a rebuild of unchanged profiling source corroborated its restoration
call sites, but is not claimed to be a GUID-identical original PDB.

`S_RestoreEvictedChannel` recursively visits the entire channel list before
processing it oldest first. A sufficiently long list exhausts the native
stack. This includes virtual/evicted channels, not just audible hardware voices.
The recovered portion of the stack shows a long finite chain, not evidence of
a repeated-pointer cycle.

## Fix and verification

Replace recursion with a local array of channel pointers processed in reverse
order. Keep the restoration, eviction, forgettable and looping rules unchanged.
This preserves the recursive traversal's saved pointers and processing order,
including when restarting a sound affects another channel. No audio cap, mod
change, actor scheduling change, or protocol change is introduced.

GitNexus's pre-edit upstream impact was LOW: `S_RestoreEvictedChannels` and
`S_UpdateSounds`. Source inspection and native tests establish behavior; graph
results alone do not establish C++ semantics.

`tools/make-sound-restore-test.py` generates a native test from the old and new
function bodies. It passed 1,000 old/new comparisons of call order and channel
flags, including restart-induced eviction, plus a 200,000-channel traversal.
Storage and renderer callbacks are mocked; this is not a full FMOD equivalence
test. Generate with Python, then compile the generated
`build/tests/sound-restore-test.cpp` using clang-cl `/O2 /std:c++latest /EHsc`
from the x64 Visual Studio toolchain environment and run the executable.

A private full-mod SF227 singleplayer run with **sound enabled**, copied user
settings at 1920x1080, and benchmark monster activation ran for 199.3 seconds
and closed normally with a final profile. It did not finish the requested
2,100 simulation ticks: severe stalls persisted. This demonstrates removal of
the observed recursion failure in that run, not smooth gameplay or universal
crash freedom.

## Remaining performance problem

The earlier server benchmarks used a supporting client with `-nosound`; they
did not exercise this audio path. Their server timing improvements do not
establish client improvements with audio enabled.

A 12-second sample of the sound-enabled reproduction collected 759 game-thread
stack samples, including sampler overhead. Leading stacks were:

| Stack location | Samples | Share |
| --- | ---: | ---: |
| `S_IsChannelUsed`, actor `A_PlaySound` | 147 | 19.37% |
| `S_RestartSound`, evicted-channel restoration | 144 | 18.97% |
| `S_StartSound`, actor `A_PlaySound` | 133 | 17.52% |
| `S_RelinkSound`, actor destruction through state changes | 125 | 16.47% |
| `S_RelinkSound`, actor destruction through jump actions | 68 | 8.96% |

Other stacks also contain these audio routines. These are sampled stack shares,
not measured exclusive CPU percentages or a promised speedup. Source inspection
finds repeated global channel-list scans in actor channel lookup, replacement,
relinking, and sound-limit checks. Their cost can appear inside actor-state
timings because actor actions invoke the sound engine synchronously. Some later
profile intervals were below one frame per second after the crash fix.

The strongest next optimization is an ordered per-actor sound-channel index,
followed by investigation of sound-ID/limit lookup during restoration. Such an
index must cover channel allocation/return, sound start, relinking, stopping,
savegame loading, shutdown and actor address reuse. It must preserve first-match
and global-list order and be checked against the original scans at runtime.
FMOD callback serialization must be verified before adding shared index state
or attempting worker execution. Neither an index nor new audio threading is
included in this crash fix. No FPS improvement is claimed for the crash fix.
