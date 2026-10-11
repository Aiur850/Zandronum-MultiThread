# Windows x64 C++26 build

Current builds target `3.3-alpha-r260925-2352`; see
[the upstream integration report](upstream-release-260925-2352.md).
The January compatibility section below records the original build target.

This branch builds the engine in C++26 mode with stable LLVM/Clang 23.1.2,
the Visual Studio 2022 14.44 MSVC libraries, and Windows SDK 10.0.26100.0.
Clang implements a subset of C++26; this is not a claim of complete standard
support. Release builds use `/O2`, the static MSVC runtime, and precise
floating-point handling with Clang. The engine uses infinity/NaN sentinels,
so Clang's `/fp:fast` assumptions are inappropriate here.

## Build

Install CMake 3.25 or newer (4.3.2 used for this build), Ninja, Python 3,
LLVM 23.1.2, and Visual Studio's C++ and Windows SDK components. Use an x64
Visual Studio developer PowerShell. Supply paths to x64 FMOD Ex 4.44,
OpenSSL, Opus, Zstandard, and the DirectX SDK:

```powershell
./tools/build-windows-cpp26.ps1 `
  -LLVMRoot C:/toolchains/LLVM `
  -FmodApi C:/deps/fmod/api `
  -OpenSSLRoot C:/deps/openssl-x64-static `
  -OpusInclude C:/deps/opus/include -OpusLibrary C:/deps/opus/opus.lib `
  -ZstdInclude C:/deps/zstd/include -ZstdLibrary C:/deps/zstd/zstd.lib `
  -DirectXRoot 'C:/Program Files (x86)/Microsoft DirectX SDK (February 2010)'
```

The output is `build/cpp26/zandronum.exe` and the accompanying PK3s and
`fmodex64.dll`. The same executable runs the client or, with `-host`, the
dedicated server. Copy the package into a new directory and provide your own
IWAD. `compile_commands.json` records the compiler invocation for each source.
Do not reuse a build directory configured with another compiler.

The bundled Game Music Emu 0.6 dependency retains C++14 privately; the engine
and its tools use the requested standard. Existing CI jobs explicitly retain
C++14 for their older GCC/MSVC toolchains; they do not validate this C++26 build.
Compiler modernization does not by itself establish a gameplay speedup.

## January network compatibility

Runtime version: **3.3-alpha-r260112-1855**.
Protocol byte: **162**, derived from upstream revision `2d4749b0fa1d`'s
timestamp `1768244130`. Source provenance remains separate from this identity.
The existing version checks, packet layouts, authentication, compression
framing, savegame version, and demo version are retained.

Two later additions must be excluded to interoperate with January clients:

* The March Zstandard dictionary is removed from the engine PK3. January's
  dictionary ID is zero; Zstandard itself and Huffman remain available.
* The later `PlayerSetSelectedInventory` server command is not transmitted.
  Local selection still works, but server-driven ACS inventory selection is
  unavailable in this compatibility build. The command ID is retained so other
  command numbers do not change. This tradeoff was explicitly chosen in favor
  of January client compatibility.

Adding a custom `zstddict` lump to a mod still requires matching dictionaries
on both peers, as upstream requires. A version label is not a promise of
compatibility with every other 3.3 development revision.

## Validation

See `windows-cpp26-validation.md` for the compiler, runtime, and interoperability
checks performed for this build and the remaining coverage limitations.
