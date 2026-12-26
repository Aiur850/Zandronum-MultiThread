// Link with src/sfmt/SFMT.cpp. Compare resumable targeting with the scalar
// loop, including the exact next random words after each search.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include "m_random.h"
#include "p_playersearch.h"
FRandom::FRandom() {}
FRandom::~FRandom() {}

template<bool batched>
static int next(FRandom &rng, uint64_t &unvisited, bool *inGame)
{
    if constexpr (batched)
        return rng.NextRandomSlot64(unvisited, PlayerSearchMask(inGame));
    while (unvisited)
    {
        unsigned n = rng(64);
        const uint64_t slot = uint64_t{1} << n;
        bool first = (unvisited & slot) != 0;
        unvisited &= ~slot;
        if (!inGame[n] || !first) continue;
        return n;
    }
    return 64;
}

static void verify()
{
    std::mt19937_64 mix(0x523712fb);
    unsigned checks = 0, visits = 0;
    for (unsigned pass=0; pass<64; ++pass)
    for (unsigned i=0; i<=SFMT::N32; ++i)
    for (unsigned which=0; which<72; ++which)
    {
        auto mask = (which<64) ? uint64_t{1} << which :
                    (which==64) ? 0ull : (which==65) ? ~0ull : mix();
        bool inGame[65]{};
        for (int n=0; n<64; ++n) inGame[n] = (mask >> n) & 1;
        inGame[64] = true;
        if (PlayerSearchMask(inGame) != mask) std::abort();
        FRandom a, b;
        DWORD seed = mix();
        a.InitGenRand(seed);
        b.InitGenRand(seed);
        for (unsigned j=0; j<i; ++j)
            if (a.GenRand32() != b.GenRand32()) std::abort();
        uint64_t am = ~0ull, bm = ~0ull;
        while (true)
        {
            auto x = next<false>(a, am, inGame);
            auto y = next<true>(b, bm, inGame);
            if (x != y || am != bm) std::abort();
            ++visits;
            if (x == 64 || (pass%2 && (mix()&7)==0)) break;
            if ((pass%4)==3)
            {
                unsigned nested = mix()%23;
                for (unsigned k=0; k<nested; ++k)
                    if (a.GenRand32() != b.GenRand32()) std::abort();
                inGame[mix()&63] = (mix()&1)!=0;
            }
        }
        for (unsigned k=0; k<50; ++k)
            if (a.GenRand32() != b.GenRand32()) std::abort();
        ++checks;
    }
    printf("%u exact searches and %u resumes checked\n", checks, visits);
}

int main()
{
    verify();
}
