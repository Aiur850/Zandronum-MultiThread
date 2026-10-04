#pragma once
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

namespace zanvk
{
enum class ProfilePhase { Capture, Sampler, Record, Descriptors, Upload, Present, ReuseWait, Count };
// Opt-in owner-thread diagnostics. These inclusive CPU times are not GPU timings.
struct ProfileData
{
    struct Phase { uint64_t calls=0, samples=0, nanoseconds=0; };
    bool enabled=[] { const char *value=std::getenv("ZAN_VK_PROFILE"); return value && value[0]=='1'; }();
    std::array<Phase, size_t(ProfilePhase::Count)> phases{};
    uint64_t frames=0, batches=0, vertices=0, parameterBytes=0;
    void Report()
    {
        if(!enabled || !frames)return;
        static constexpr const char *names[]{"capture","sampler","record","descriptors","upload","present","reuse_wait"};
        std::fprintf(stderr,"VKPROFILE frames=%llu batches_per_frame=%.1f vertices_per_frame=%.1f parameter_bytes_per_frame=%.1f",
            (unsigned long long)frames,double(batches)/frames,double(vertices)/frames,double(parameterBytes)/frames);
        for(size_t i=0;i<phases.size();++i)
        {
            const auto &p=phases[i];
            std::fprintf(stderr," %s_calls=%.1f %s_ms=%.4f",names[i],double(p.calls)/frames,names[i],
                p.samples?double(p.nanoseconds)*p.calls/p.samples/frames/1e6:0);
        }
        std::fputc('\n',stderr);std::fflush(stderr);
        phases={};frames=batches=vertices=parameterBytes=0;
    }
    void EndFrame(){if(enabled && ++frames==64)Report();}
};
inline ProfileData sceneProfile;
class ProfileScope
{
    using Clock=std::chrono::steady_clock;
    ProfileData::Phase *phase=nullptr;
    Clock::time_point start;
public:
    explicit ProfileScope(ProfilePhase which,unsigned interval=1)
    {
        if(!sceneProfile.enabled)return;
        auto &p=sceneProfile.phases[size_t(which)];
        if((p.calls++ % interval)==0){phase=&p;++p.samples;start=Clock::now();}
    }
    ~ProfileScope(){if(phase)phase->nanoseconds+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();}
};
}
