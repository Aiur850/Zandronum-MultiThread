#pragma once
#include <atomic>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

// Inclusive wall-clock instrumentation. Never holds a lock across engine work.
namespace PlayProfile
{
using Clock = std::chrono::steady_clock;
enum Metric { Loop, GameTick, Thinkers, ThinkerClass, Collision, Sight, Display,
    RenderView, Present, NetworkOutput, RenderBatch, RenderConsume, RenderWait,
    ActorSetup, ActorCarry, ActorXY, ActorZ, ActorWater, ActorStates,
    ACS, ACSScript, MoveBatch, MoveConsume, MoveWait, MetricCount };
inline constexpr const char *Names[] = { "main_loop", "game_tick", "thinkers", "thinker_class",
    "collision", "sight", "display", "render_view", "present", "network_output",
    "render_batch", "render_consume", "render_wait", "actor_setup", "actor_carry",
    "actor_xy", "actor_z", "actor_water", "actor_states", "acs", "acs_script",
    "move_batch", "move_consume", "move_wait" };
static_assert(sizeof(Names) / sizeof(Names[0]) == MetricCount);
inline constexpr unsigned SampleRate = 128, MaxRows = 2048, MaxThreads = 64;
inline constexpr unsigned MaxSlowEvents = 128;
inline constexpr uint64_t SlowThresholdNs = 1000000000ull / 35;
inline unsigned Rate(unsigned metric) noexcept
{
    return metric == ThinkerClass || metric == Collision || metric == Sight ||
        (metric >= ActorSetup && metric <= ActorStates) ? SampleRate : 1;
}
inline std::atomic<uint64_t> Active{0};
struct SlowEvent
{
    uint64_t id = 0, elapsedNs = 0, ns = 0;
    unsigned thread = 0, metric = 0;
    char label[96]{};
};
struct Stats
{
    uint64_t samples = 0, ns = 0, maximum = 0, histogram[32]{};
};
struct Row
{
    unsigned thread, metric;
    std::string label;
    Stats stats;
};
struct Snapshot
{
    std::vector<Row> rows;
    uint64_t dropped = 0;
    std::vector<SlowEvent> slow;
    uint64_t slowCount = 0;
};
struct State
{
    std::mutex mutex;
    uint64_t serial = 0;
    std::atomic<uint64_t> dropped{0};
    std::map<std::thread::id, unsigned> threads;
    std::map<std::tuple<unsigned, unsigned, std::string>, Stats> rows;
    Clock::time_point started;
    std::array<SlowEvent, MaxSlowEvents> slow{};
    uint64_t slowCount = 0;
};
inline State &Data()
{
    // Process lifetime: worker exit and static destruction order cannot invalidate it.
    static State *state = new State;
    return *state;
}
inline uint64_t Begin()
{
    auto &s = Data();
    std::lock_guard<std::mutex> lock(s.mutex);
    Active.store(0, std::memory_order_release);
    s.rows.clear(); s.threads.clear(); s.dropped = 0;
    s.slowCount = 0; s.started = Clock::now();
    s.threads.emplace(std::this_thread::get_id(), 0);
    const uint64_t generation = ++s.serial;
    Active.store(generation, std::memory_order_release);
    return generation;
}
inline void End() noexcept { Active.store(0, std::memory_order_release); }
inline Snapshot Read()
{
    auto &s = Data();
    std::lock_guard<std::mutex> lock(s.mutex);
    Snapshot result;
    result.dropped = s.dropped.load();
    result.slowCount = s.slowCount;
    const uint64_t first = s.slowCount > MaxSlowEvents ? s.slowCount-MaxSlowEvents : 0;
    for (uint64_t i = first; i < s.slowCount; ++i)
        result.slow.push_back(s.slow[i % MaxSlowEvents]);
    result.rows.reserve(s.rows.size());
    for (const auto &entry : s.rows)
        result.rows.push_back({std::get<0>(entry.first), std::get<1>(entry.first),
            std::get<2>(entry.first), entry.second});
    return result;
}
inline void Record(uint64_t generation, Metric metric, const char *label, uint64_t ns) noexcept
{
    if (Active.load(std::memory_order_acquire) != generation) return;
    auto &s = Data();
    try
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (Active.load(std::memory_order_relaxed) != generation) return;
        auto thread = s.threads.find(std::this_thread::get_id());
        if (thread == s.threads.end())
        {
            if (s.threads.size() >= MaxThreads) { ++s.dropped; return; }
            thread = s.threads.emplace(std::this_thread::get_id(), unsigned(s.threads.size())).first;
        }
        const auto key = std::make_tuple(thread->second, unsigned(metric), std::string(label));
        auto row = s.rows.find(key);
        if (row == s.rows.end())
        {
            if (s.rows.size() >= MaxRows) { ++s.dropped; return; }
            row = s.rows.emplace(key, Stats{}).first;
        }
        auto &v = row->second;
        ++v.samples; v.ns += ns; if (ns > v.maximum) v.maximum = ns;
        unsigned bucket = 0;
        for (uint64_t us = ns / 1000; us > 0 && bucket < 31; us >>= 1) ++bucket;
        ++v.histogram[bucket];
        if (ns >= SlowThresholdNs && (metric == GameTick || metric == Thinkers || metric == ACSScript))
        {
            auto &event = s.slow[s.slowCount % MaxSlowEvents];
            event.id = ++s.slowCount;
            event.elapsedNs = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-s.started).count());
            event.ns = ns; event.thread = thread->second; event.metric = metric;
            std::strncpy(event.label, label, sizeof(event.label)-1);
            event.label[sizeof(event.label)-1] = 0;
        }
    }
    catch (...) { ++s.dropped; }
}
class Scope
{
    uint64_t generation = 0;
    Metric metric;
    Clock::time_point start;
    char label[96];
public:
    explicit Scope(Metric m, bool sampled = false) noexcept : metric(m)
    {
        generation = Active.load(std::memory_order_acquire);
        if (!generation) return;
        if (sampled)
        {
            // Independent of all game RNGs and actor iteration periodicity.
            thread_local uint64_t random = 0x9e3779b97f4a7c15ull;
            random ^= random << 13; random ^= random >> 7; random ^= random << 17;
            if ((random & (SampleRate - 1)) != 0) { generation = 0; return; }
        }
        label[0] = 0;
        start = Clock::now();
    }
    explicit operator bool() const noexcept { return generation != 0; }
    void Label(const char *name) noexcept
    {
        if (!generation || !name) return;
        std::strncpy(label, name, sizeof(label)-1);
        label[sizeof(label)-1] = 0;
        start = Clock::now(); // Label preparation is instrumentation, not engine work.
    }
    void Next(Metric next) noexcept
    {
        if (!generation) return;
        Record(generation, metric, label, uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count()));
        metric = next;
        start = Clock::now(); // Exclude recording overhead from the next phase.
    }
    ~Scope()
    {
        if (generation)
            Record(generation, metric, label, uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count()));
    }
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;
};
// Engine owner-thread API; recording above is also safe on existing workers.
void Initialize();
void Poll();
}


