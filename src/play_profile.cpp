#include "play_profile.h"
#include "ordered_worker.h"
#include <memory>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <iomanip>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define USE_WINDOWS_DWORD
#include <windows.h>
#else
#include <unistd.h>
#include <sys/resource.h>
#endif
#include "c_console.h"
#include "c_dispatch.h"
#include "c_cvars.h"
#include "cmdlib.h"
#include "g_level.h"
#include "doomstat.h"
#include "m_argv.h"
#include "network.h"
#include "v_video.h"
#include "version.h"
#include "w_wad.h"
#include "i_system.h"


namespace PlayProfile
{
namespace
{
FILE *file = nullptr;
std::string filename, metadata, lastMap;
int lastRole = -1;
Clock::time_point started, checkpoint;
double cpuStarted = 0, writeMs = 0;
unsigned sessionNumber = 0;
bool initialized = false, registered = false;
struct Checkpoint
{
    Snapshot data;
    std::string metadata, reason;
    double elapsed, cpu, previousWrite;
    bool final;
    double prepareMs = 0;
};
std::unique_ptr<OrderedWorker<Checkpoint, double>> writer;
bool writePending = false;
void Completed(const Checkpoint &, double milliseconds)
{
    writeMs = milliseconds;
    writePending = false;
}
std::string Quote(const char *text)
{
    std::ostringstream out;
    out << '"';
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text ? text : ""); *p; ++p)
    {
        // ASCII JSON escapes also make arbitrary legacy WAD/class bytes valid JSON.
        if (*p == '"' || *p == '\\') out << '\\' << char(*p);
        else if (*p < 32 || *p >= 127)
            out << "\\u00" << std::hex << std::setw(2) << std::setfill('0') << unsigned(*p) << std::dec;
        else out << char(*p);
    }
    out << '"';
    return out.str();
}
double CpuSeconds()
{
#ifdef _WIN32
    FILETIME creation, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return -1;
    ULARGE_INTEGER k, u;
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    return (k.QuadPart + u.QuadPart) / 1e7;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage)) return -1;
    return usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
        (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
#endif
}
std::string Metadata()
{
    std::ostringstream out;
    const int state = NETWORK_GetState();
    out << "{\"map\":" << Quote(level.mapname) << ",\"role\":"
        << Quote(state == NETSTATE_SERVER ? "server" : state == NETSTATE_CLIENT ? "client" : "singleplayer")
        << ",\"width\":" << (screen ? screen->GetWidth() : 0)
        << ",\"height\":" << (screen ? screen->GetHeight() : 0)
        << ",\"paused\":" << (paused ? "true" : "false")
        << ",\"gamestate\":" << int(gamestate) << ",\"settings\":{";
    bool first = true;
    for (const char *name : {"vid_renderer", "vid_vsync", "cl_capfps", "vid_maxfps", "r_threaded_render",
        "r_threaded_walls", "r_threaded_slopes", "net_threaded_output", "gl_texture_hqresize", "gl_threaded_texture_resize"})
    {
        if (auto *var = FindCVar(name, nullptr))
        {
            if (!first) out << ',';
            first = false;
            out << Quote(name) << ':' << Quote(var->GetGenericRep(CVAR_String).String);
        }
    }
    out << "},\"wads\":[";
    for (int i = 0; i < Wads.GetNumWads(); ++i)
    {
        if (i) out << ',';
        const std::string name = std::filesystem::path(Wads.GetWadName(i)).filename().string();
        out << Quote(name.c_str());
    }
    out << "]}";
    return out.str();
}
void Write(const std::string &line)
{
    if (std::fwrite(line.data(), 1, line.size(), file) != line.size() ||
        std::fputc('\n', file) == EOF || std::fflush(file) != 0)
        throw std::runtime_error("profile write failed (check available disk space)");
}
double SerializeCheckpoint(const Checkpoint &job)
{
    const auto before = Clock::now();
    const auto &data = job.data;
    std::ostringstream out;
    out << std::setprecision(12) << "{\"type\":\"checkpoint\",\"final\":" << (job.final ? "true" : "false")
        << ",\"reason\":" << Quote(job.reason.c_str()) << ",\"elapsed_s\":"
        << job.elapsed
        << ",\"process_cpu_s\":" << job.cpu
        << ",\"previous_write_ms\":" << job.previousWrite << ",\"snapshot_prepare_ms\":" << job.prepareMs
        << ",\"dropped_samples\":" << data.dropped
        << ",\"metadata\":" << job.metadata << ",\"rows\":[";
    bool first = true;
    for (const auto &row : data.rows)
    {
        if (!first) out << ',';
        first = false;
        const auto &v = row.stats;
        const unsigned rate = Rate(row.metric);
        out << "{\"thread\":" << row.thread << ",\"metric\":" << Quote(Names[row.metric])
            << ",\"label\":" << Quote(row.label.c_str()) << ",\"sample_rate\":" << rate
            << ",\"samples\":" << v.samples << ",\"total_ns\":" << v.ns << ",\"max_ns\":" << v.maximum
            << ",\"histogram\":[";
        for (unsigned i = 0; i < 32; ++i) { if (i) out << ','; out << v.histogram[i]; }
        out << "]}";
    }
    out << "],\"slow_event_count\":" << data.slowCount << ",\"slow_events\":[";
    first = true;
    for (const auto &event : data.slow)
    {
        if (!first) out << ',';
        first = false;
        out << "{\"id\":" << event.id << ",\"elapsed_ns\":" << event.elapsedNs
            << ",\"ns\":" << event.ns << ",\"thread\":" << event.thread
            << ",\"metric\":" << Quote(Names[event.metric])
            << ",\"label\":" << Quote(event.label) << '}';
    }
    out << "]}";
    Write(out.str());
    return std::chrono::duration<double, std::milli>(Clock::now()-before).count();
}
void Capture(bool final, const char *reason)
{
    const auto before = Clock::now();
    Checkpoint job{Read(), metadata, reason,
        std::chrono::duration<double>(before-started).count(), CpuSeconds()-cpuStarted, writeMs, final};
    job.prepareMs = std::chrono::duration<double, std::milli>(Clock::now()-before).count();
    writer->Submit(std::move(job), Completed);
    writePending = true;
    checkpoint = before;
}
void Failure(const char *message)
{
    End();
    writer.reset(); // Join before closing the FILE, including worker exceptions.
    writePending = false;
    if (file) { std::fclose(file); file = nullptr; }
    Printf("PLAYPROFILE stopped: %s. Completed checkpoints: %s\n", message, filename.c_str());
}
void Stop(const char *reason)
{
    if (!file) return;
    End();
    try
    {
        writer->Flush(Completed);
        Capture(true, reason);
        writer->Stop(Completed);
        writer.reset();
    }
    catch (const std::exception &e) { Failure(e.what()); return; }
    const int result = std::fclose(file);
    file = nullptr;
    Printf("PLAYPROFILE %s: %s\n", result == 0 ? "saved" : "close failed; inspect checkpoints", filename.c_str());
}
void Shutdown() { Stop("normal_shutdown"); }
void Start(const char *label)
{
    if (file) { Printf("PLAYPROFILE already recording: %s\n", filename.c_str()); return; }
    try
    {
        if (!registered) { atterm(Shutdown); registered = true; }
        std::string safe;
        for (const unsigned char *p = reinterpret_cast<const unsigned char *>(label ? label : "play"); *p && safe.size() < 48; ++p)
            safe += ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_') ? char(*p) : '_';
        if (safe.empty()) safe = "play";
        const auto dir = std::filesystem::path(progdir.GetChars()) / "profiles";
        std::filesystem::create_directories(dir);
        const auto now = std::chrono::system_clock::now();
        const auto time = std::chrono::system_clock::to_time_t(now);
        const auto utc = *std::gmtime(&time);
#ifdef _WIN32
        const unsigned pid = GetCurrentProcessId();
#else
        const unsigned pid = getpid();
#endif
        std::ostringstream name;
        name << std::put_time(&utc, "%Y%m%dT%H%M%SZ") << '-' << pid << '-' << ++sessionNumber << '-' << safe << ".jsonl";
        filename = (dir / name.str()).string();
        file = std::fopen(filename.c_str(), "wx"); // Never overwrite another capture.
        if (!file) throw std::runtime_error("cannot create profile file beside executable");
        metadata = Metadata();
        lastMap = level.mapname; lastRole = NETWORK_GetState();
        std::ostringstream header;
        header << "{\"type\":\"session\",\"schema\":1,\"label\":" << Quote(safe.c_str())
#ifdef PLAYPROFILE_ACTOR_DETAILS
            << ",\"actor_details\":true"
#else
            << ",\"actor_details\":false"
#endif
            << ",\"compatibility\":" << Quote(DOTVERSIONSTR_REV) << ",\"git\":" << Quote(PLAYPROFILE_SOURCE_REV)
            << ",\"build\":" << Quote(__DATE__ " " __TIME__) << ",\"pointer_bits\":" << sizeof(void*)*8
            << ",\"sample_rate\":" << SampleRate << ",\"max_rows\":" << MaxRows << ",\"max_threads\":" << MaxThreads
            << ",\"async_writer\":true,\"slow_threshold_ns\":" << SlowThresholdNs
            << ",\"max_slow_events\":" << MaxSlowEvents
            << ",\"timing\":\"inclusive wall time; thread 0 is owner; not GPU time; sampled totals are estimates\""
            << ",\"metadata\":" << metadata << '}';
        Write(header.str());
        started = checkpoint = Clock::now(); cpuStarted = CpuSeconds(); writeMs = 0;
        writer = std::make_unique<OrderedWorker<Checkpoint, double>>(1, SerializeCheckpoint);
        writePending = false;
        Begin();
        Printf("PLAYPROFILE recording: %s\nUse playprofile_stop to save, or exit normally.\n", filename.c_str());
    }
    catch (const std::exception &e) { Failure(e.what()); }
}
}
void Initialize()
{
    if (initialized) return;
    initialized = true;
    if (Args->CheckParm("-playprofile"))
        Start(Args->CheckValue("-playprofile-label"));
}
void Poll()
{
    if (!Active.load(std::memory_order_relaxed)) return;
    try
    {
        writer->Collect(Completed);
        // Coalesce cumulative checkpoints while a slow disk is busy; never wait during play.
        if (writePending) return;
        const bool changed = lastMap != level.mapname || lastRole != NETWORK_GetState();
        if (!changed && Clock::now()-checkpoint < std::chrono::seconds(5)) return;
        metadata = Metadata();
        lastMap = level.mapname; lastRole = NETWORK_GetState();
        Capture(false, changed ? "map_or_role_change" : "periodic");
    }
    catch (const std::exception &e) { Failure(e.what()); }
}
}
CCMD(playprofile_start) { PlayProfile::Start(argv.argc() > 1 ? argv[1] : "play"); }
CCMD(playprofile_stop) { PlayProfile::Stop("console_stop"); }
CCMD(playprofile_status)
{
    Printf("PLAYPROFILE %s: %s\n", PlayProfile::Active.load() ? "recording" : "off", PlayProfile::filename.c_str());
}



