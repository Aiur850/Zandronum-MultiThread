# Multithreading build

This branch adds **asynchronous packet compression and transmission** for both
clients and dedicated servers, plus bounded workers for software plane drawing
and OpenGL sorting. Both features default to enabled. Actor simulation remains
serial; the unsuccessful actor sight-preparation experiment was reverted.

## Use

Renderer workers are controlled independently by `r_threaded_render true`
(default); `r_threaded_render false` selects the original serial span/sort paths.
See [Renderer workers](renderer-workers.md) for scope, validation and timings.

The Windows x64 executable is `build/cpp26/zandronum.exe`. Enable the worker
with the console command `net_threaded_output true`, or launch with
`+net_threaded_output true`. Use `net_threaded_output false` to return to
synchronous output. The setting is archived and defaults to **true**. An existing
INI value overrides this default; set `net_threaded_output true` once if your
configuration previously saved it as false. The monster stress test did not
show an improvement in simulation time.

`mt_netstats` drains the queue and reports packet count, encode/send time and
time spent in the submitting API. Submission time excludes completion work
collected elsewhere and must not be interpreted as total main-thread CPU time.

The runtime compatibility string remains `3.3-alpha-r260112-1855`. Protocol
numbering, packet payloads and the January compatibility exclusions inherited
from the parent branch are retained. No INI or user WAD is included in the
distribution. The user's supplied `zandronum-Aiur850.ini` was preserved; client
validation used a separate copy.

## Ownership and lifetime

* The game thread copies outgoing packet bytes, destination, socket, compression
  settings and accounting category into an owned job. Workers never inspect
  actors, CVARs, client tables, receive buffers or engine logging.
* One output worker owns encoding while active. Its private 128 KiB scratch
  buffer is separate from the receive buffer. Huffman decoding reads the
  initialized tree; encoding alone mutates the codec's BitWriter. This split
  was checked in `src/huffman/huffcodec.cpp`, not inferred from graph edges.
* FIFO submission preserves send order. The 256-job bound includes queued,
  executing and completed jobs. Saturation waits for progress and collects
  completions; it does not discard packets.
* Successful-send statistics and errors are delivered on the game thread.
  The queue catches execution exceptions and rethrows them when collected.
  Failure to start the worker falls back to synchronous output.
* Synchronous output first drains earlier jobs. Mode changes, codec destruction
  and compression-level changes drain outstanding work. Network destruction
  joins the worker before releasing codec resources.
* Windows GUI shutdown requests termination with an atomic flag. The game
  thread performs cleanup; the GUI no longer suspends the game thread while
  it might hold a queue lock.
* RCON console text is copied through a mutex-protected queue, then packetized
  on the game thread. Delivery can be deferred until the next server tick.
  The engine's other existing GUI/game shared-state paths were not comprehensively
  redesigned or proven race-free by this work.

## Validation performed (2026-09-26)

* LLVM/clang-cl 23.1.2, Release C++26 mode, static MSVC runtime; executable
  inspected as `IMAGE_FILE_MACHINE_AMD64`. The engine compile database uses
  `-std:c++latest` and `/fp:precise`. Bundled music emulation still uses C++14.
* Worker tests passed on Windows with clang-cl, and Linux/WSL with GCC C++14.
  Linux AddressSanitizer/UndefinedBehaviorSanitizer and ThreadSanitizer passed
  the isolated worker test. TSan needed `setarch x86_64 -R` for this WSL runtime.
  These are queue tests, not whole-engine sanitizer runs.
* 1,000 deterministic loopback packets matched byte-for-byte **in order**
  between serial and threaded modes. Coverage includes small and large packets,
  Huffman and Zstandard paths. A second run changed compression level, enabled
  smart fallback, and toggled threaded output during the workload; equality
  and orderly engine exit passed again.
* Official January client joined the threaded server, authenticated and received
  its snapshot. The new threaded client joined an official January server.
  The latter used a copy of the supplied INI with OpenGL at 1920x1080; windowed
  mode and disabled autoload were explicit test overrides.
* A fresh clone exposed asset line-ending conversion that broke protected-lump
  authentication. `.gitattributes` now preserves the compatible asset bytes,
  including two mixed-ending files. Every entry in the three generated PK3s
  was compared against the working parent build and matched after this fix.
* The native UI automation helper was unavailable. The new cooperative GUI
  close path was source-reviewed; orderly shutdown through the engine's `quit`
  command was executed. An automated click of the GUI close button was not tested.

## Measurements

Machine: AMD Ryzen 9 7950X, 16 physical cores / 32 logical processors.

`oku2v31c.wad` MAP01 SHA-256:
`882e88ff7999aa226ecd97eff757df32159226f9039968555a3c08a030307d25`.

Three paired runs used RNG seed 12345, an official January client, 175 measured
ticks, no player input, and an invulnerable player target. All **23,241 living
monsters** were assigned that target and placed in their See state in one pass;
every reported sample counted 23,241 living monster ticks with valid targets.
This deliberately bypasses dormancy/ambush for the benchmark only.

| Mean thinker time per tick | Serial output | Threaded output |
| --- | ---: | ---: |
| Run 1 | 38.171 ms | 38.785 ms |
| Run 2 | 39.682 ms | 39.925 ms |
| Run 3 | 38.171 ms | 39.148 ms |
| Mean of runs | 38.675 ms | 39.286 ms |

The threaded result is approximately 1.6% slower in this thinker measurement.
The small sample does not establish the cause or statistical significance.
There is **no demonstrated monster-ticking improvement**. Actor work is still
serial and frequently exceeds the 28.57 ms budget for 35 ticks/second.

One final synthetic 1,000-packet burst completed in 22.738 ms serial versus
11.828 ms threaded. With mid-run reconfiguration it took 21.831 ms versus
15.963 ms. These short loopback workload timings are not gameplay FPS, WAN
latency, sustained server throughput, or a representative multiplayer speedup.
Raw results are in `docs/benchmarks/`.

## Reproduce

Use `tools/build-windows-cpp26.ps1` as described in `windows-cpp26.md` from an
x64 Visual Studio developer shell. Worker unit test:

```powershell
clang-cl /nologo /EHsc /std:c++latest /MT /O2 tests/ordered_worker_test.cpp /Fe:build/tests/ordered_worker_test.exe
build/tests/ordered_worker_test.exe
python tools/benchmark-network.py --exe build/cpp26/zandronum.exe --iwad C:/path/doom2.wad
python tools/benchmark-network.py --exe build/cpp26/zandronum.exe --iwad C:/path/doom2.wad --reconfigure
python tools/benchmark-monsters.py --server build/cpp26/zandronum.exe --client C:/path/january/zandronum.exe --iwad C:/path/doom2.wad --pwad C:/path/oku2v31c.wad
```

The scripts use temporary INIs and local UDP ports 16666, 16669 and 16670.
The monster script terminates its test processes after sampling. The packet
script checks orderly exit. Neither changes the normal player INI.

Manual monster instrumentation requires `-mtbench`, `mt_bench_aggro true`
and `mt_bench_tics 175`, plus a live player. These intentionally alter the
test world and should only be used in an isolated benchmark session.

## Further work and limits

The benchmark supports investigating actor cost next. Directly parallelizing
`TickThinkers` is unsafe: tick order, fresh thinkers, virtual action callbacks,
shared RNG, damage/spawning and GC affect one another. A next implementation
needs separately profiled calculations with immutable inputs and ordered
commit of results. No rendering parallelism or gameplay-wide performance
increase is claimed. Long sessions, all mods, voice, all RCON workflows, and
all GUI interactions have not been exhaustively tested.
