# September 2026 upstream release integration

The official Doomseeker-cached Windows executable reports
`3.3-alpha-r260925-2352` and changeset `0bf8926534b3`.
Upstream uses Mercurial. Its complete changeset is
`0bf8926534b39096bc4e60573f2b933c021267db`, timestamp `1790380379`
(2026-09-25 23:52:59 UTC). Our original imported base was
`318c98576461451b96de517c589204cd3f326725`.

Both snapshots were exported from
https://foss.heptapod.net/zandronum/zandronum-stable. Their complete 48-file
difference was applied with a three-way merge against the original Git import.
Of these, 38 files match the release after normalizing line endings; 10 retain
local build, profiling, or optimization changes. The history pull includes
additional ancestral backports, so its transfer count is not a count of new
changes on our base's branch.

## Features and compatibility

The update includes multiple sector tags and line IDs, UDMF plane equations,
compatibility tag overrides, ACS tag-zero counting fixes, PlayerPawn
`RejumpDelay` with ACS/serialization/network handling, updated cursors, and
upstream save version 4523.

The January exclusions are removed: `PlayerSetSelectedInventory` uses the
original upstream implementation and `zstddict.bin` is restored. Runtime
identity is `3.3-alpha-r260925-2352`; protocol byte **91** is derived from the
target timestamp modulo 256. Release time, revision, and master-server metadata
use this pinned upstream identity. Crash reports and profiles retain the
separate local Git build revision.

Network workers, software rendering workers, OpenGL/Vulkan optimizations,
serialized actor/ACS/collision/sound improvements, borderless mode, profiling
and automatic crash reports remain present.

The optimized teleport search uses the new tag manager, scans thinkers once,
retains the first destination per matching sector, and selects according to
upstream tag-iterator priority. This handles compatibility tags appended out
of sector-number order. TID/RNG selection matches the release source; final
collision checking and teleport placement are unchanged.

## Validation

- Normal and profiling Windows x64 C++26 builds compile and link.
- Every rebuilt PK3 entry matches the official release byte for byte.
- Official September client to new server: authenticated snapshot received.
- New software/OpenGL/Vulkan clients to official September server:
  authenticated snapshots and 100-frame renderer validation passed at
  1920 x 1080, with workers enabled.
- 78,000 extracted-source teleport comparisons passed, including multiple
  tags, reordered tag priority, absent destinations and reordered thinkers.
  The fixture substitutes test containers/iterators and does not exhaustively
  test the native tag manager or every teleport map.
- With 10,000 thinkers and 50 tagged sectors, thinker visits fell from
  500,000 to 10,000 per query. Fixture timings were about 219-222 microseconds
  upstream and 4.5-4.8 microseconds optimized. This is a synthetic query result,
  not an application-wide performance estimate.
- A new MAP01 save loaded in the official release. Reverse save/load was not
  established: the automation's startup save command was discarded.
- Crash-only logging checks passed for normal exit, fatal engine error,
  access violation and missing PK3. Normal exit produced no report.
- The network regression delivered 1,000 serial/worker packets byte-identically
  in order through compression reconfiguration and orderly shutdown. A
  profiling-build server run flushed a finalized profile with the new identity.

Regenerate the teleport fixture with
`python tools/test-release-teleport.py --reference <upstream-p_teleport.cpp>`.
Compile the generated `build/tests/release-teleport-test.cpp` with assertions
enabled and `/O2 /MT /std:c++latest`, then run it.
Interoperability uses `tools/test-renderer-compatibility.py --reference` with
the official executable; `--january` remains an alias for historical commands.
Crash tests accept `--compatibility` for other build identities.

GitNexus identified CRITICAL shared name/version headers and HIGH ACS
property-query/sector-neighbor helpers. UNKNOWN and unresolved macro/dynamic
callers were confirmed in source. Its graph supplements compiler/runtime
evidence; absent execution flows do not establish safety.

## Distribution

Replace **both** `zandronum.exe` and `zandronum.pk3` from `build/cpp26`.
The FMOD DLL is unchanged. This build targets September and no longer targets
January client/server compatibility. Every mod, demo, savegame and game mode
has not been exhaustively tested.
