#include "../src/render_workers.h"
#include "../src/render_span.h"
#include <array>
#include <cassert>
#include <iostream>
#include <random>

int main()
{
    for (unsigned workers : {0u, 1u, 3u})
    {
        RenderWorkers pool(workers);
        std::vector<int> values(4096);
        for (int repeat = 0; repeat < 200; ++repeat)
        {
            pool.Run(values.size(), [&](size_t i) { values[i] = repeat + int(i); });
            for (size_t i = 0; i < values.size(); ++i) assert(values[i] == repeat + int(i));
        }
        PlayProfile::Begin();
        pool.Run(values.size(), [](size_t) {}, RenderWorkers::Task::Movement);
        pool.Run(values.size(), [](size_t) {});
        PlayProfile::End();
        std::array<unsigned, PlayProfile::MetricCount> samples{};
        for (auto &row : PlayProfile::Read().rows) samples[row.metric] += unsigned(row.stats.samples);
        using namespace PlayProfile;
        assert(samples[MoveBatch] == 1 && samples[RenderBatch] == 1);
        assert(samples[MoveConsume] == (workers ? workers + 1 : 0));
        assert(samples[RenderConsume] == samples[MoveConsume]);
        assert(samples[MoveWait] == (workers ? 1u : 0u) && samples[RenderWait] == samples[MoveWait]);
        pool.Run(0, [](size_t) { assert(false); });
        bool caught = false;
        try { pool.Run(10, [](size_t i) { if (i == 0) throw std::runtime_error("expected"); }); }
        catch (const std::runtime_error &) { caught = true; }
        assert(caught);
        pool.Run(4, [&](size_t i) { values[i] = 77; });
        for (size_t i = 0; i < 4; ++i) assert(values[i] == 77);
        std::thread nonowner([&] {
            bool rejected = false;
            try { pool.Run(1, [](size_t) {}); }
            catch (const std::logic_error &) { rejected = true; }
            assert(rejected);
        });
        nonowner.join();
    }
    std::mt19937 random(12345);
    std::array<uint8_t, 65536> texture;
    std::array<uint8_t, 256> palette;
    std::array<uint8_t, 32768> rgb;
    std::array<uint32_t, 256> foreground, background;
    for (auto &v : texture) v = uint8_t(random());
    for (auto &v : palette) v = uint8_t(random());
    for (auto &v : rgb) v = uint8_t(random());
    for (unsigned i = 0; i < 256; ++i)
    {
        // Legal packed R10G10B10-ish blending entries used by the engine.
        foreground[i] = (i & 31) | ((i & 31) << 10) | ((i & 31) << 20);
        background[i] = (i & 31) | ((i & 31) << 10) | ((i & 31) << 20);
    }
    using Draw = void (*)(const RenderSpan &);
    const Draw functions[] = { DrawRenderSpan<false, 0>, DrawRenderSpan<true, 0>,
        DrawRenderSpan<false, 1>, DrawRenderSpan<true, 1>, DrawRenderSpan<false, 2>, DrawRenderSpan<true, 2> };
    RenderWorkers pool;
    for (Draw draw : functions)
        for (int bits : {1, 4, 6, 8})
        {
            std::vector<uint8_t> serial(1920*1080), parallel(serial.size());
            for (auto &v : serial) v = uint8_t(random());
            parallel = serial;
            std::vector<RenderSpan> jobs;
            for (unsigned y = 0; y < 1080; ++y)
            {
                RenderSpan span{serial.data() + y*1920, texture.data(), palette.data(), rgb.data(),
                    foreground.data(), background.data(), uint32_t(random()), uint32_t(random()), uint32_t(random()), uint32_t(random()), 1920, bits, bits};
                draw(span);
                span.dest = parallel.data() + y*1920;
                jobs.push_back(span);
            }
            pool.Run(jobs.size(), [&](size_t i) { draw(jobs[i]); });
            assert(serial == parallel);
        }
    std::cout << "renderer worker lifecycle, exceptions, ownership and six span modes passed\n";
}
