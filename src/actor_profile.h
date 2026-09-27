#pragma once
#include <chrono>
#include <cstdint>

// Owner-thread instrumentation, enabled only by the explicit monster benchmark.
namespace ActorProfile
{
inline bool enabled = false;
inline uint64_t calls[5]{}, nanos[5]{}, hashEntries = 0, hashOverflow = 0, hashProbes = 0;
inline uint64_t sectorLines = 0, sectorPairSkips = 0;
struct Scope
{
    using Clock = std::chrono::steady_clock;
    unsigned slot;
    bool active;
    Clock::time_point start;
    explicit Scope(unsigned index) : slot(index), active(enabled)
    {
        if (active) { ++calls[slot]; start = Clock::now(); }
    }
    ~Scope()
    {
        if (active) nanos[slot] += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
    }
};
}
