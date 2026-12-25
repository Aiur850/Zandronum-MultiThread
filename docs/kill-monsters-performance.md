# Reducing pauses during `kill monsters`

## What changed

The multiplayer command runs on the server even if issued by a client.
With the Windows GUI, each death could synchronously rebuild and publish
the whole score panel. In an OKU MAP01 sample, 107 of 109 samples inside
the kill loop went through the scoreboard. The UI now gets one refresh
at the end of a server tick when requested. A separate instrumented run
counted 23,241 requests and one final refresh showing zero monsters left.
The atomic flag carries only a request. The simulation thread still reads
game state and produces the text.

The other changes work independently of the server window.

* ACS class counts reuse the already checked, nonmatching prefix of each
  newly spawned thinker list. Removal moves a saved cursor back before
  unlinking. Changing the class, resetting the level or starting the next
  thinker pass discards the cursors. Each query still inspects new entries
  and reads the live eligibility fields of all matches. One single-player
  SF227 kill loop originally examined 67,536,671 fresh entries in 10,251
  requests, spending about 550 ms without finding any matches.
* Script thing IDs share an 8,192-bucket lookup table. Insertion and
  traversal of actors with the same ID retain their original order.
* The network ID allocator tracks how many slots remain free. A full
  search that would wrap all the way back to the cursor can now fail
  immediately. A single-player SF227 trace recorded 58,233 failed
  allocations and 3.84 billion slot checks from the kill tick onward.
  The reserved ID, allocation order, server exhaustion error and 16-bit
  limit are unchanged.
* The client and single-player effects pass can reuse up to 64 ordered
  actor references collected while ticking. Unlinks invalidate references.
  Dense effects, out-of-order passes, late additions and changes that
  could enable effects use the full iterator. Visibility, particle
  generation and effect order are unchanged.

No mod files, network messages, game tick rates or renderer settings changed.
Death scripts, drops and kill replication still run individually.

## Measurements

Compared to `609b14d` on Windows x64, Ryzen 9 7950X, RTX 4090,
clang-cl Release, Vulkan 1920 by 1080, VSync off, FMOD active with the
test process muted. Private loopback tests used one player, a Windows GUI
server and isolated config copies. Load Doom II with `oku2v31c.wad` on
MAP01, or the 31-file Lexicon build 133 / Nexus / Infinity Gods 0.8 setup
on SF227. Enable cheats locally, use seed 551414, join the game, enable
god mode and issue `kill monsters` about 2.4 seconds after joining.

Temporary timing probes measured elapsed time inside `P_Massacre`, from
its start to the client's first completed tick reporting the same
counted kills, and the longest display interval ending within five seconds
of command execution. Times are milliseconds. Counts can differ from
the console kill total because mods can spawn uncounted actors.

| Run | Kill loop before to after | Client count before to after | Longest frame before to after |
| --- | ---: | ---: | ---: |
| OKU, server command, 23,241 kills | 1,701 to 14 | 1,767 to 54 | 50 to 28 |
| SF227, server command, 10,375 counted | 1,223 to 125 | 1,304 to 217 | 496 to 300 |
| SF227, fire then client command, 10,376 counted | 1,289 to 217 | 1,389 to 329 | 591 to 291 |
| SF227, single player, 11,330 kills | 837 to 175 | n/a | 3,674 to 814 |

These are individual observations. Mod spawns and OS scheduling vary.
OKU single-player runs already took about 6-11 ms for the kill loop
in both builds. An older client built from the baseline issued the
command successfully on the new OKU server and processed all 23,241
kills. SF227 can still visibly pause as the engine simulates the burst
of dropped items, lights and other effects across multiple ticks.

## Verification

In a separate SF227 run the effects comparison checked 343 fast passes,
including 118 with active effects, against the full iterator. Seven more
passes used the fallback. Another run compared fresh actor membership
and order with the full scan in 10,271 queries. Both checks had zero
mismatches. The instrumented builds are separate from the distributed
executables.

Run `python tools/test-script-lookups.py --asan` in an x64 VS shell with
clang-cl on PATH and the repository history available. It checks live
counts, removals, script ID ordering, network ID exhaustion, wraparound,
rebuilding and repeated assignments. The upstream teleport comparison
in `tools/test-release-teleport.py` also exercises the shared unlink path.
