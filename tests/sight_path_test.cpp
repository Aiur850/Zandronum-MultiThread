#include "../src/sight_path.h"
#include "../src/ordered_worker.h"
#include <cassert>
#include <random>
#include <thread>
#include <memory>
#include <iostream>
using namespace ActorSight;
static bool Equal(const Path &a,const Path &b) {
    return a.valid==b.valid && a.x==b.x && a.y==b.y && a.dx==b.dx && a.dy==b.dy &&
        a.corners==b.corners && a.anomalies==b.anomalies && a.cells==b.cells;
}
int main() {
    constexpr int u=65536;
    Input i{64*u,64*u,448*u,64*u,0,0,8,8};
    auto p=Prepare(i);
    assert(p.valid && p.cells==std::vector<Cell>({{0,0},{1,0},{2,0},{3,0}}));
    i={64*u,64*u,64*u,448*u,0,0,8,8};
    assert(Prepare(i).cells==std::vector<Cell>({{0,0},{0,1},{0,2},{0,3}}));
    i={64*u,64*u,192*u,192*u,0,0,8,8};
    p=Prepare(i);
    assert(p.valid && p.cells==std::vector<Cell>({{0,0},{1,0},{0,1},{1,1}}));
    i={0,0,0,0,0,0,8,8}; p=Prepare(i);
    assert(p.x==u && p.y==u && p.valid);
    i.x1=-u; assert(!Prepare(i).valid);
    i.x1=INT32_MIN; i.x2=INT32_MAX; assert(!i.Safe() && !Prepare(i).valid);
    i={64*u,64*u,192*u,192*u,0,0,8,8};
    auto changed=i; ++changed.x2; assert(!(i==changed));
    changed=i; ++changed.originX; assert(!(i==changed));
    changed=i; ++changed.width; assert(!(i==changed));
    Input large{-16000*u,-16000*u,15800*u,15800*u,-16320*u,-16320*u,256,256};
    assert(large.Safe() && Prepare(large).valid);
    std::mt19937 random(12345);
    const auto owner=std::this_thread::get_id();
    using Worker=OrderedWorker<Input,Path>;
    std::vector<std::unique_ptr<Worker>> workers;
    for(int n=0;n<4;++n) workers.emplace_back(new Worker(8,[&](const Input &job) {
        assert(std::this_thread::get_id()!=owner); return Prepare(job);
    }));
    unsigned completed=0;
    auto consume=[&](const Input &job,const Path &path) {
        assert(std::this_thread::get_id()==owner);
        assert(Equal(path,Prepare(job)));
        assert(path.cells.size()<=300);
        ++completed;
    };
    for(unsigned n=0;n<20000;++n) {
        const int span=(n%2) ? 32000*u : 4096*u;
        const int origin=(n%2) ? -16000*u : 0;
        Input job{int(random()%span)+origin,int(random()%span)+origin,
            int(random()%span)+origin,int(random()%span)+origin,origin,origin,256,256};
        workers[n%4]->Submit(job,consume);
    }
    for(auto &worker:workers) worker->Stop(consume);
    assert(completed==20000);
    std::cout<<"Sight path tests passed: 20000 parallel comparisons and boundary cases\n";
}
