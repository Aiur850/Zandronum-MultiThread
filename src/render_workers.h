#pragma once
#include "play_profile.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

// Synchronous fork/join. The owner must keep every input and output alive until
// Run returns. Jobs may only access immutable inputs and disjoint outputs.
// No engine callbacks, graphics API calls or nested dispatch from a job.
class RenderWorkers
{
public:
    enum class Task { Render, Movement };
private:
    const std::thread::id owner = std::this_thread::get_id();
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable wake, done;
    bool stopping = false;
    Task current = Task::Render; // Published with the job, fixed through the join.
    size_t generation = 0, remaining = 0, count = 0;
    std::atomic<size_t> next{0};
    void *context = nullptr;
    void (*execute)(void *, size_t) = nullptr;
    std::exception_ptr error;

    void Consume() noexcept
    {
        PlayProfile::Scope profileConsume(current == Task::Movement ? PlayProfile::MoveConsume : PlayProfile::RenderConsume);
        try
        {
            for (size_t i; (i = next.fetch_add(1, std::memory_order_relaxed)) < count;)
                execute(context, i);
        }
        catch (...)
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (!error) error = std::current_exception();
        }
    }
    void Worker()
    {
        size_t seen = 0;
        std::unique_lock<std::mutex> lock(mutex);
        for (;;)
        {
            wake.wait(lock, [&] { return stopping || generation != seen; });
            if (stopping) return;
            seen = generation;
            lock.unlock();
            Consume();
            lock.lock();
            if (--remaining == 0) done.notify_one();
        }
    }
    void Stop() noexcept
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (auto &thread : threads) if (thread.joinable()) thread.join();
    }
public:
    explicit RenderWorkers(unsigned workers = 3)
    {
        try
        {
            threads.reserve(workers);
            for (unsigned i = 0; i < workers; ++i)
                threads.emplace_back([this] { Worker(); });
        }
        catch (...) { Stop(); throw; }
    }
    ~RenderWorkers() { Stop(); }
    RenderWorkers(const RenderWorkers &) = delete;
    RenderWorkers &operator=(const RenderWorkers &) = delete;

    template<class Function> void Run(size_t jobs, Function function, Task task = Task::Render)
    {
        PlayProfile::Scope profileBatch(task == Task::Movement ? PlayProfile::MoveBatch : PlayProfile::RenderBatch);
        if (std::this_thread::get_id() != owner)
            throw std::logic_error("RenderWorkers requires its owner thread");
        if (jobs < 2 || threads.empty())
        {
            for (size_t i = 0; i < jobs; ++i) function(i);
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            current = task;
            count = jobs;
            next.store(0, std::memory_order_relaxed);
            context = &function;
            execute = [](void *p, size_t i) { (*static_cast<Function *>(p))(i); };
            error = nullptr;
            remaining = threads.size();
            ++generation;
        }
        wake.notify_all();
        Consume();
        std::unique_lock<std::mutex> lock(mutex);
        {
            PlayProfile::Scope profileWait(task == Task::Movement ? PlayProfile::MoveWait : PlayProfile::RenderWait);
            done.wait(lock, [&] { return remaining == 0; });
        }
        context = nullptr;
        if (error) std::rethrow_exception(error);
    }
};

inline RenderWorkers &GetRenderWorkers()
{
    static RenderWorkers workers(std::min(3u, std::thread::hardware_concurrency() > 1
        ? std::thread::hardware_concurrency() - 1 : 0));
    return workers;
}
