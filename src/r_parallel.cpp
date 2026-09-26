#include "render_workers.h"
#include "render_span.h"
#include <chrono>
#include <cstring>
#include <numeric>
#include "r_local.h"
#include "r_plane.h"
#include "r_parallel.h"
#include "v_video.h"
#include "c_cvars.h"
#include "c_console.h"
#include "m_argv.h"
#include "i_system.h"
#include "g_level.h"
#include "network.h"

CVAR(Bool, r_threaded_render, true, CVAR_ARCHIVE | CVAR_NOSETBYACS)
CVAR(Bool, r_render_validate, false, CVAR_NOSETBYACS)
CVAR(Int, mt_render_frames, 0, CVAR_NOSETBYACS)
EXTERN_CVAR(Int, vid_renderer)
void R_MapPlane(int y, int x1);

namespace
{
using Clock = std::chrono::steady_clock;
std::vector<RenderSpan> spans;
std::vector<uint8_t> expected, initial;
void (*originalSpan)();
bool validateSpans;
uint64_t planeJobs = 0, planePixels = 0, checkedPixels = 0;
uint64_t sortJobs = 0, sortItems = 0, checkedItems = 0;
Clock::time_point measureStart;
bool measuring = false;

void CaptureSpan()
{
    RenderSpan span{dc_destorg + ylookup[ds_y] + ds_x1, ds_source, ds_colormap,
        reinterpret_cast<const uint8_t *>(RGB32k), dc_srcblend, dc_destblend,
        ds_xfrac, ds_yfrac, ds_xstep, ds_ystep, ds_x2 - ds_x1 + 1, ds_xbits, ds_ybits};
    spans.push_back(span);
    if (validateSpans)
    {
        initial.assign(span.dest, span.dest + span.count);
        originalSpan();
        expected.insert(expected.end(), span.dest, span.dest + span.count);
        std::memcpy(span.dest, initial.data(), span.count);
    }
}
}

bool R_ParallelNormalPlane(visplane_t *plane)
{
    if (!r_threaded_render || ds_xbits < 1 || ds_ybits < 1 ||
        ds_xbits + ds_ybits > 31 || plane->maxx - plane->minx < 127) return false;
    // Square camera textures can expose their canvas buffer directly. If a
    // camera sees its own texture, preserve serial read-after-write behavior.
    const uintptr_t sourceBegin = reinterpret_cast<uintptr_t>(ds_source);
    const uintptr_t sourceEnd = sourceBegin + (size_t(1) << (ds_xbits + ds_ybits));
    const uintptr_t targetBegin = reinterpret_cast<uintptr_t>(RenderTarget->GetBuffer());
    const uintptr_t targetEnd = targetBegin + size_t(RenderTarget->GetPitch()) * RenderTarget->GetHeight();
    if (sourceBegin < targetEnd && targetBegin < sourceEnd) return false;
    void (*draw)(const RenderSpan &) = nullptr;
    if (spanfunc == R_DrawSpan) draw = DrawRenderSpan<false, 0>;
    else if (spanfunc == R_DrawSpanMasked) draw = DrawRenderSpan<true, 0>;
    else if (spanfunc == R_DrawSpanTranslucent) draw = DrawRenderSpan<false, 1>;
    else if (spanfunc == R_DrawSpanMaskedTranslucent) draw = DrawRenderSpan<true, 1>;
    else if (spanfunc == R_DrawSpanAddClamp) draw = DrawRenderSpan<false, 2>;
    else if (spanfunc == R_DrawSpanMaskedAddClamp) draw = DrawRenderSpan<true, 2>;
    if (!draw) return false;
    size_t pixels = 0;
    for (int x = plane->minx; x <= plane->maxx; ++x)
        if (plane->bottom[x] > plane->top[x]) pixels += plane->bottom[x] - plane->top[x];
    if (pixels < 65536) return false;

    spans.clear();
    expected.clear();
    validateSpans = r_render_validate;
    originalSpan = spanfunc;
    // Mapping, lighting lookup and allocation stay on the owner. Visplane
    // coverage generates non-overlapping row intervals, even with holes.
    spanfunc = CaptureSpan;
    try { R_MapVisPlane(plane, R_MapPlane); }
    catch (...) { spanfunc = originalSpan; throw; }
    spanfunc = originalSpan;
    if (validateSpans)
    {
        std::vector<std::pair<uintptr_t, uintptr_t>> intervals;
        for (const auto &span : spans)
            intervals.emplace_back(reinterpret_cast<uintptr_t>(span.dest),
                reinterpret_cast<uintptr_t>(span.dest) + span.count);
        std::sort(intervals.begin(), intervals.end());
        for (size_t i = 1; i < intervals.size(); ++i)
            if (intervals[i].first < intervals[i-1].second)
                I_FatalError("Parallel plane has overlapping spans");
    }
    GetRenderWorkers().Run((spans.size() + 7) / 8, [draw](size_t group)
    {
        const size_t end = std::min(spans.size(), group * 8 + 8);
        for (size_t i = group * 8; i < end; ++i) draw(spans[i]);
    });
    ++planeJobs;
    planePixels += pixels;
    if (validateSpans)
    {
        size_t offset = 0;
        for (const auto &span : spans)
        {
            if (std::memcmp(span.dest, expected.data() + offset, span.count) != 0)
                I_FatalError("Parallel plane differs from original span drawer");
            offset += span.count;
        }
        checkedPixels += offset;
    }
    return true;
}

void R_RecordRenderSort(unsigned items, bool parallel, unsigned validated)
{
    sortJobs += parallel;
    sortItems += items;
    checkedItems += validated;
}

void R_BeginRenderMeasure()
{
    measuring = mt_render_frames > 0 && Args->CheckParm("-mtrenderbench");
    // Explicit isolated benchmark only: freeze after map startup has completed.
    if (measuring && Args->CheckParm("-renderbench-freeze") && NETWORK_GetState() == NETSTATE_SINGLE)
        level.flags2 |= LEVEL2_FROZEN;
    if (measuring) measureStart = Clock::now();
}

void R_EndRenderMeasure()
{
    if (!measuring) return;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - measureStart).count();
    static unsigned warmup = 0;
    static std::vector<double> samples;
    if (++warmup <= 60)
    {
        planeJobs = planePixels = checkedPixels = sortJobs = sortItems = checkedItems = 0;
        return;
    }
    samples.push_back(ms);
    if (samples.size() < size_t(std::min<int>(mt_render_frames, 10000))) return;
    const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
    std::sort(samples.begin(), samples.end());
    Printf("RENDERBENCH done renderer=%d threaded=%d width=%d height=%d frozen=%d frames=%u mean_ms=%.4f p95_ms=%.4f "
        "plane_jobs=%llu plane_pixels=%llu checked_pixels=%llu sort_jobs=%llu sort_items=%llu checked_items=%llu\n",
        int(vid_renderer), int(r_threaded_render), screen->GetWidth(), screen->GetHeight(),
        (level.flags2 & LEVEL2_FROZEN) != 0, unsigned(samples.size()), sum / samples.size(),
        samples[samples.size() * 95 / 100], (unsigned long long)planeJobs,
        (unsigned long long)planePixels, (unsigned long long)checkedPixels,
        (unsigned long long)sortJobs, (unsigned long long)sortItems, (unsigned long long)checkedItems);
    samples.clear();
    warmup = 0;
    mt_render_frames = 0;
}
