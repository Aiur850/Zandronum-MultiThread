# Windows C++26 validation — 2026-09-26

## Build evidence

* LLVM 23.1.2, CMake 4.3.2, Ninja, MSVC 14.44.35207 and Windows SDK
  10.0.26100.0; Release, AMD64, static MSVC runtime.
* The LLVM installer SHA-256 matched the upstream release asset:
  `e9d9141524f2c9fe4bf9f37012efe34f0aa745617be9e21fface9104703c55e5`.
* Complete engine compilation and linking succeeded. All 452 engine C++
  entries in `compile_commands.json` used Clang's `-std:c++latest` mapping
  for CMake's required C++26 mode and `/fp:precise`, with no `/MD` override.
* `llvm-readobj --file-headers --coff-imports` identified the executable as
  `IMAGE_FILE_MACHINE_AMD64 (0x8664)`. Imports are Windows libraries plus
  the delayed FMOD Ex 64-bit DLL.
* `zandronum.exe --version <file>` reported `3.3-alpha-r260112-1855` and
  source revision `318c98576461`.
* Dependencies used: FMOD Ex 4.44.64, OpenSSL 3.6.1, Opus 1.5.2, and the
  installed x64 static Zstandard library, plus the bundled libraries.

## Runtime checks

### Windows server GUI correction

The initial clang-cl build omitted `serverconsole.rc`: CMake selected the
GNU-style resource branch solely because the compiler identified as Clang.
That executable could host a server without creating its Windows dialog.
The resource branch now excludes MSVC-compatible compilers, so clang-cl
compiles both Windows resource files with the Windows SDK resource compiler.
After rebuilding, a local MAP01 dedicated server opened a visible, responsive
window titled `Unnamed Zandronum server`. The executable at `build/cpp26`
and the distribution archives were replaced with this corrected build.

Tests used a local Doom II IWAD and MAP01, isolated configuration files,
loopback UDP ports 16666/16667, and disabled server master-list updates and
LAN broadcasting. The official reference executable was Doomseeker's cached
January release, whose `--version` reported `2d4749b0fa1d` as its source hash.
It was not rebuilt or patched for these tests.

| Server | Client | Result |
| --- | --- | --- |
| New x64 C++26 | New x64 C++26, software renderer | Connected, level authenticated, snapshot received |
| New x64 C++26 | Official January Windows client, software renderer | Connected, level authenticated, player entered game, snapshot received |
| Official January Windows server | New x64 C++26, OpenGL renderer | Connected, level authenticated, player entered game, snapshot received |

The final two tests used the precise-floating-point build. OpenGL initialized
on an NVIDIA RTX 4090 with OpenGL 4.6. FMOD initialized and loaded version
4.44.64 in the new OpenGL client; master volume was zero. No microphone was
available, so voice capture was not tested. GeoIP.dat was not installed during
the test; the optional country lookup reported its absence.

An initial reference-client connection failed with a dictionary mismatch.
The repository's dictionary was introduced on 2026-03-14. Removing it restored
January's dictionary ID zero, and the official client then passed connection,
authentication, spawning and snapshot transfer. The later inventory-selection
command is also suppressed as documented in `windows-cpp26.md`.

## Graph and source review

GitNexus MCP query, context, impact and detect_changes were used throughout.
The automap clipping edit had a CRITICAL upstream impact result through
`AM_drawMline` and `AM_Drawer`; its only change removes three obsolete
`register` specifiers. MD5's `Update` and `Final` reach `MD5Transform`, whose
only change also removes `register`. Console-key handling reaches
`C_HandleKey`, and ban-list callbacks reach the modified save helper.

Several definitions resolve separately from declarations, and some functions,
build files and resource macros return UNKNOWN or no graph node. Source and
compiler diagnostics were used to confirm those sites. The graph's empty
affected-process result is not evidence of no gameplay impact.

The Windows timer path was checked in source: `I_SelectTimer` explicitly
selects the polled timer; the alternative event-driven selection is commented
out. The helper-thread implementation uses Win32 events and a critical section.
No concurrency or synchronization implementation was changed. Compiler commands
and live connection/rendering logs confirm the executed build, but these smoke
tests are not a race-detector run or a proof of all thread interactions.

## Limits

This validates compilation and basic client/server interoperability. It does
not exhaustively test mods, every game mode, demos/savegames, long sessions,
voice capture, or every rendering effect. No representative performance
benchmark was completed, so no speedup percentage is claimed. C++26 support
in Clang remains partial; the old bundled music-emulation library is compiled
in C++14 mode. Legacy CI compiler jobs also explicitly select C++14.

The packet structures, command numbers, save/demo versions and network checks
were not redesigned. The unsigned casts in authentication switch labels retain
their original 32-bit bit patterns. The compatibility limitations above remain
part of this build's behavior.
