#include "../src/play_profile.h"
#include <cassert>
#include <memory>
#include <thread>
#include <numeric>
int main()
{
    using namespace PlayProfile;
    { Scope disabled(Loop); assert(!disabled); }
    Begin();
    { Scope scope(GameTick); }
    auto old = std::make_unique<Scope>(Loop);
    End();
    const auto first = Read();
    assert(first.rows.size() == 1 && first.rows[0].stats.samples == 1);
    Begin(); old.reset(); assert(Read().rows.empty());
    std::atomic<bool> run{true};
    std::thread worker([&] { while(run) { Scope work(NetworkOutput); } });
    for (int i=0;i<5000;++i) { Scope work(ThinkerClass,true); if(work) work.Label("monster"); }
    for (int i=0;i<20;++i) { auto data=Read(); End(); Begin(); }
    run=false; worker.join(); End();
    Begin();
    for (unsigned i=0;i<MaxRows+10;++i) { Scope s(ThinkerClass); s.Label(std::to_string(i).c_str()); }
    End();
    const auto data=Read();
    assert(data.rows.size()==MaxRows && data.dropped==10);
    for(const auto &r:data.rows) assert(std::accumulate(std::begin(r.stats.histogram),std::end(r.stats.histogram),uint64_t(0))==r.stats.samples);
}

