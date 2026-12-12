// Replay identical draws through the original scan, counter and bit mask.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Result
{
    unsigned draws, visits, found;
    uint64_t order;
    bool operator==(const Result &) const = default;
};

enum class Method { Scan, Counter, Mask };

template<Method method>
Result run(const std::vector<unsigned> &draws, uint64_t eligible)
{
    bool searched[64]{};
    unsigned remaining = 64;
    uint64_t unvisited = ~uint64_t{0};
    Result result{};
    for (unsigned n : draws)
    {
        if (method == Method::Mask ? !unvisited : !remaining) break;
        ++result.draws;
        const uint64_t slot = uint64_t{1} << n;
        if constexpr (method == Method::Mask)
        {
            const bool firstVisit = (unvisited & slot) != 0;
            unvisited &= ~slot;
            if (!firstVisit) continue;
        }
        else
        {
            if (searched[n]) continue;
            searched[n] = true;
            if constexpr (method == Method::Counter) --remaining;
            else
            {
                remaining = 0;
                for (bool visited : searched)
                    if (!visited) { remaining = 1; break; }
            }
        }
        ++result.visits;
        result.order = (result.order ^ n) * 1099511628211ULL;
        if (eligible & slot) { result.found = n + 1; break; }
    }
    return result;
}

int main()
{
    uint64_t seed = 42;
    auto random = [&]() { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; };
    std::vector<std::vector<unsigned>> sequences(10000);
    for (auto &v : sequences)
    {
        for (int i = 0; i < 1200; ++i) v.push_back(random() % 64);
        for (unsigned i = 0; i < 64; ++i) v.push_back(i);
    }
    unsigned checks = 0;
    for (auto &v : sequences)
        for (unsigned n = 0; n < 67; ++n)
        {
            uint64_t eligible = n < 64 ? uint64_t{1} << n : n == 64 ? 0 : n == 65 ? ~uint64_t{0} : random();
            auto reference = run<Method::Scan>(v, eligible);
            if (run<Method::Counter>(v, eligible) != reference || run<Method::Mask>(v, eligible) != reference)
                return 1;
            ++checks;
        }
    uint64_t sum = 0;
    auto measure = [&]<Method method>(const char *label) {
        auto start = std::chrono::steady_clock::now();
        for (int repeat = 0; repeat < 20; ++repeat)
            for (auto &v : sequences) sum += run<method>(v, 0).order;
        printf("%s ms=%.3f\n", label,
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    };
    measure.operator()<Method::Scan>("scan");
    measure.operator()<Method::Counter>("counter");
    measure.operator()<Method::Mask>("mask");
    printf("equivalence_checks=%u checksum=%llu\n", checks, (unsigned long long)sum);
}
