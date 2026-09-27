param(
    [Parameter(Mandatory)][string]$LLVMRoot,
    [Parameter(Mandatory)][string]$FmodApi,
    [Parameter(Mandatory)][string]$OpenSSLRoot,
    [Parameter(Mandatory)][string]$OpusInclude,
    [Parameter(Mandatory)][string]$OpusLibrary,
    [Parameter(Mandatory)][string]$ZstdInclude,
    [Parameter(Mandatory)][string]$ZstdLibrary,
    [Parameter(Mandatory)][string]$DirectXRoot,
    [string]$BuildDirectory = 'build/cpp26',
    [int]$Jobs = 12,
    [switch]$ActorProfileDetails
)
$ErrorActionPreference = 'Stop'
$sourceRoot = Split-Path $PSScriptRoot
$clang = Join-Path $LLVMRoot 'bin/clang-cl.exe'
if (!(Test-Path $clang)) { throw "clang-cl not found: $clang" }
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    throw 'Run from an x64 Visual Studio developer PowerShell (MSVC and Windows SDK required).'
}
$env:PATH = (Join-Path $LLVMRoot 'bin') + ';' + $env:PATH
$env:DXSDK_DIR = $DirectXRoot
$build = [IO.Path]::GetFullPath((Join-Path $sourceRoot $BuildDirectory))
& cmake -S $sourceRoot -B $build -G Ninja `
    "-DCMAKE_C_COMPILER=$clang" "-DCMAKE_CXX_COMPILER=$clang" `
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=26 `
    "-DPLAYPROFILE_ACTOR_DETAILS=$($ActorProfileDetails.IsPresent)" `
    -DFORCE_INTERNAL_ZLIB=ON -DFORCE_INTERNAL_BZIP2=ON `
    -DFORCE_INTERNAL_JPEG=ON -DFORCE_INTERNAL_GME=ON `
    "-DFMOD_INCLUDE_DIR=$FmodApi/inc" "-DFMOD_LIBRARY=$FmodApi/lib/fmodex64_vc.lib" `
    "-DOPENSSL_ROOT_DIR=$OpenSSLRoot" -DOPENSSL_USE_STATIC_LIBS=TRUE `
    "-DOPUS_INCLUDE_DIR=$OpusInclude" "-DOPUS_LIBRARIES=$OpusLibrary" `
    "-DZSTD_INCLUDE_DIR=$ZstdInclude" "-DZSTD_LIBRARY=$ZstdLibrary"
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }
& cmake --build $build --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
Copy-Item -LiteralPath (Join-Path $FmodApi 'fmodex64.dll') -Destination $build
Write-Output "Built $build/zandronum.exe; compilation database: $build/compile_commands.json"
