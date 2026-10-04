#include "render_workers.h"
#include "render_span.h"
#include "render_column.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include "r_local.h"
#include "r_plane.h"
#include "r_parallel.h"
#include "v_video.h"
#include "c_cvars.h"
#include "c_console.h"
#include "c_dispatch.h"
#include "m_argv.h"
#include "m_misc.h"
#include "i_system.h"
#include "g_level.h"
#include "network.h"

CVAR(Bool, r_threaded_render, true, CVAR_ARCHIVE | CVAR_NOSETBYACS)
CVAR(Bool, r_render_validate, false, CVAR_NOSETBYACS)
CVAR(Bool, r_threaded_walls, true, CVAR_ARCHIVE | CVAR_NOSETBYACS)
CVAR(Bool, r_threaded_slopes, true, CVAR_ARCHIVE | CVAR_NOSETBYACS)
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
Clock::time_point previousFrame;
double frameInterval = 0;
bool measuring = false;
uint64_t wallJobs = 0, wallPixels = 0, slopeJobs = 0, slopePixels = 0, rasterChecked = 0;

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
    static bool setupDone = false;
    if (measuring && !setupDone && NETWORK_GetState() == NETSTATE_SINGLE)
    {
        setupDone = true;
        if (const char *setup = Args->CheckValue("-renderbench-setup"))
        {
            FString command(setup);
            AddCommandString(command.LockBuffer());
            command.UnlockBuffer();
        }
    }
    if (const char *warmup = Args->CheckValue("-renderbench-warmup-tics"))
        measuring = measuring && level.time >= std::max(0, std::atoi(warmup));
    // Explicit isolated benchmark only: freeze after map startup has completed.
    if (measuring && Args->CheckParm("-renderbench-freeze") && NETWORK_GetState() == NETSTATE_SINGLE)
        level.flags2 |= LEVEL2_FROZEN;
    if (measuring)
    {
        measureStart = Clock::now();
        frameInterval = previousFrame == Clock::time_point{} ? 0 :
            std::chrono::duration<double, std::milli>(measureStart - previousFrame).count();
        previousFrame = measureStart;
    }
    else previousFrame = {};
}

void R_EndRenderMeasure()
{
    if (!measuring) return;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - measureStart).count();
    static unsigned warmup = 0;
    static std::vector<double> samples;
    static std::vector<double> frameSamples;
    static double measuredMilliseconds = 0;
    const char *warmupFrames = Args->CheckValue("-renderbench-warmup-frames");
    if (++warmup <= unsigned(warmupFrames ? std::clamp(std::atoi(warmupFrames), 1, 10000) : 60))
    {
        planeJobs = planePixels = checkedPixels = sortJobs = sortItems = checkedItems = 0;
        wallJobs = wallPixels = slopeJobs = slopePixels = rasterChecked = 0;
        return;
    }
    samples.push_back(ms);
    frameSamples.push_back(frameInterval);
    measuredMilliseconds += frameInterval;
    if (const char *seconds = Args->CheckValue("-renderbench-seconds"))
    {
        if (measuredMilliseconds < std::clamp(std::atof(seconds), 1.0, 300.0)*1000) return;
    }
    else if (samples.size() < size_t(std::min<int>(mt_render_frames, 10000))) return;
    const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
    std::sort(samples.begin(), samples.end());
    const double frameMean = std::accumulate(frameSamples.begin(), frameSamples.end(), 0.0) / frameSamples.size();
    std::sort(frameSamples.begin(), frameSamples.end());
    // Begin-to-begin includes presentation, deferred submission and intervening simulation.
    Printf("FRAMEBENCH done frames=%u mean_ms=%.4f p95_ms=%.4f fps=%.3f\n",
        unsigned(frameSamples.size()), frameMean, frameSamples[frameSamples.size()*95/100], 1000.0/frameMean);
    Printf("RENDERBENCH done renderer=%d threaded=%d width=%d height=%d frozen=%d frames=%u mean_ms=%.4f p95_ms=%.4f "
        "plane_jobs=%llu plane_pixels=%llu checked_pixels=%llu sort_jobs=%llu sort_items=%llu checked_items=%llu wall_jobs=%llu wall_pixels=%llu slope_jobs=%llu slope_pixels=%llu raster_checked=%llu\n",
        int(vid_renderer), int(r_threaded_render), screen->GetWidth(), screen->GetHeight(),
        (level.flags2 & LEVEL2_FROZEN) != 0, unsigned(samples.size()), sum / samples.size(),
        samples[samples.size() * 95 / 100], (unsigned long long)planeJobs,
        (unsigned long long)planePixels, (unsigned long long)checkedPixels,
        (unsigned long long)sortJobs, (unsigned long long)sortItems, (unsigned long long)checkedItems,
        (unsigned long long)wallJobs, (unsigned long long)wallPixels, (unsigned long long)slopeJobs,
        (unsigned long long)slopePixels, (unsigned long long)rasterChecked);
    samples.clear();
    frameSamples.clear();
    measuredMilliseconds = 0;
    warmup = 0;
    mt_render_frames = 0;
    // Explicit benchmark capture after the measured view is complete.
    if (const char *capture = Args->CheckValue("-renderbench-capture"))
        M_ScreenShot(capture);
    if (Args->CheckParm("-renderbench-quit"))
    {
        char command[] = "wait 1; quit";
        AddCommandString(command);
    }
}

void R_RecordRasterBatch(bool slope, unsigned pixels, unsigned checked)
{
    if (slope) { ++slopeJobs; slopePixels += pixels; }
    else { ++wallJobs; wallPixels += pixels; }
    rasterChecked += checked;
}

namespace
{
std::vector<RenderColumn> wallColumns;
std::vector<uint8_t> wallReference;
bool wallActive = false, wallValidate = false;
int wallBits = 0;
void SaveWallReference(const RenderColumn &c)
{
    for (int i = 0; i < c.count; ++i) wallReference.push_back(c.dest[i*c.pitch]);
}
}

R_ParallelWall::R_ParallelWall(int bits, int x1, int x2, const short *top, const short *bottom, bool textureEligible)
{
#if !defined(X86_ASM) && !defined(X64_ASM)
    if (!r_threaded_render || !r_threaded_walls || wallActive || !textureEligible || bits < 1 || bits > 31 || x2-x1 < 127) return;
    size_t pixels = 0;
    for (int x = x1; x <= x2; ++x) if (bottom[x] > top[x]) pixels += bottom[x]-top[x];
    if (pixels < 65536) return;
    active = wallActive = true;
    wallBits = bits;
    wallValidate = r_render_validate;
    wallColumns.clear();
    wallReference.clear();
#endif
}
R_ParallelWall::~R_ParallelWall()
{
    if (active) wallActive = false;
}
unsigned R_ParallelWall::Column()
{
    RenderColumn c{dc_dest, dc_source, dc_colormap, uint32_t(dc_texturefrac), uint32_t(dc_iscale), dc_count, dc_pitch, wallBits};
    wallColumns.push_back(c);
    if (wallValidate) { dovline1(); SaveWallReference(c); }
    return c.frac + c.step * uint32_t(c.count);
}
void R_ParallelWall::FourColumns()
{
    const size_t begin = wallColumns.size();
    for (int i = 0; i < 4; ++i)
        wallColumns.push_back({dc_dest+i, bufplce[i], palookupoffse[i], uint32_t(vplce[i]), uint32_t(vince[i]), dc_count, dc_pitch, wallBits});
    if (wallValidate)
    {
        dovline4();
        for (size_t i = begin; i < wallColumns.size(); ++i) SaveWallReference(wallColumns[i]);
    }
    else for (int i = 0; i < 4; ++i) vplce[i] = uint32_t(vplce[i]) + uint32_t(vince[i])*uint32_t(dc_count);
}
void R_ParallelWall::Finish()
{
    if (!active) return;
    // Horizontal bands keep neighboring columns in one worker's cache and
    // prevent workers repeatedly writing different bytes of the same lines.
    static std::vector<int> rows;
    rows.clear();
    int first = RenderTarget->GetHeight(), last = 0;
    const uintptr_t buffer = reinterpret_cast<uintptr_t>(RenderTarget->GetBuffer());
    for (const auto &c : wallColumns)
    {
        const int row = (reinterpret_cast<uintptr_t>(c.dest)-buffer)/c.pitch;
        rows.push_back(row);
        first = std::min(first, row);
        last = std::max(last, row+c.count);
    }
    GetRenderWorkers().Run((last-first+63)/64, [first](size_t band)
    {
        const int top = first+int(band)*64, bottom = top+64;
        for (size_t i = 0; i < wallColumns.size(); ++i)
        {
            RenderColumn c = wallColumns[i];
            const int begin = std::max(0, top-rows[i]);
            const int end = std::min(c.count, bottom-rows[i]);
            if (begin >= end) continue;
            c.dest += begin*c.pitch;
            c.frac += c.step*uint32_t(begin);
            c.count = end-begin;
            DrawRenderColumn(c);
        }
    });
    unsigned pixels = 0;
    for (const auto &c : wallColumns)
    {
        if (wallValidate)
            for (int y = 0; y < c.count; ++y)
                if (c.dest[y*c.pitch] != wallReference[pixels+y]) I_FatalError("Parallel wall differs from original drawer");
        pixels += c.count;
    }
    R_RecordRasterBatch(false, pixels, wallValidate ? pixels : 0);
    active = wallActive = false;
}
