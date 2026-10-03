# Native Vulkan backend checks

This separate CMake project exercises the backend while game integration is
under development. It does not alter the game's renderer selection or INI.
Use a Visual Studio x64 developer prompt with CMake, Ninja and clang-cl on PATH:

```text
cmake -S tools/vulkan -B build/vulkan-checks -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/vulkan-checks
build\vulkan-checks\vulkan-device-check.exe
build\vulkan-checks\vulkan-draw-check.exe
build\vulkan-checks\vulkan-present-check.exe
build\vulkan-checks\vulkan-drawlist-check.exe
build\vulkan-checks\vulkan-batch-check.exe
```

CMake fetches pinned Khronos headers and glslang sources if not supplied. An
installed glslang 16.6 package can be selected with `CMAKE_PREFIX_PATH`.
The implementation was built with CMake 4.3.2 and Clang 23.1.2 in C++26 mode.

The GPU checks accept `--adapter NVIDIA` or `--adapter AMD` to choose a matching
device. With no match they exit with an error; they do not silently select a
different adapter. `--validation` requires the Khronos validation layer. Point
the process environment's `VK_LAYER_PATH` at its directory if it is not already
registered. Set `VK_LAYER_VALIDATE_SYNC=1` to enable synchronization validation.
These environment settings apply only to the test process and its children.

The presentation check creates a hidden Windows surface without taking focus.
The other checks render offscreen or operate entirely on CPU data. A nonzero
exit code or any Vulkan validation error is a failure. Pixel comparisons are
exact, and the invalid shader test must be rejected by the compiler.

See [implementation status](../../docs/native-vulkan-progress.md) for the distinction
between these checks and the unfinished game renderer integration.
