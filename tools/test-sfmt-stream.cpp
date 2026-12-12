// Link with src/sfmt/SFMT.cpp and hash stdout as binary data.
// Baseline 4812c72, little-endian x64, MEXP=607, 579770368 bytes, SHA-256
// 9195d934e92410b7228825343c6b4e84a0415c09e14db9e3a432081037f3d3dd
#include "m_random.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

// Isolate the actual generator from the engine-wide registry.
FRandom::FRandom() {}
FRandom::~FRandom() {}

template<class T>
static void emit(const T *data, size_t count)
{
    if (std::fwrite(data, sizeof(T), count, stdout) != count) std::abort();
}

int main()
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
    static_assert(SFMT::N32 == 20);
    static_assert(alignof(FRandom) <= 8);
    alignas(16) unsigned char storage[sizeof(FRandom) + 8];
    for (unsigned n = 0; n < 512; ++n)
    {
        FRandom &rng = *new (storage + (n % 2) * 8) FRandom;
        DWORD seed = n * 0x9e3779b9u;
        DWORD keys[] = {seed, ~seed, n, 0xa13f4521u};
        auto reset = [&]() {
            if (n & 2) rng.InitByArray(keys, 4);
            else rng.InitGenRand(seed);
        };
        reset();
        for (int i = 0; i < 10001; ++i)
        {
            const auto value = rng.GenRand32();
            emit(&value, 1);
        }
        reset();
        for (int i = 0; i < 5001; ++i)
        {
            const auto value = rng.GenRand64();
            emit(&value, 1);
        }
        reset();
        alignas(16) DWORD words[1026];
        for (int size = SFMT::N32; size <= 1024; size += 4)
        {
            rng.FillArray32(words + 2, size);
            emit(words + 2, size);
        }
        reset();
        alignas(16) QWORD pairs[513];
        for (int size = SFMT::N64; size <= 512; size += 2)
        {
            rng.FillArray64(pairs + 1, size);
            emit(pairs + 1, size);
        }
        rng.~FRandom();
    }
    return std::fflush(stdout) != 0;
}
