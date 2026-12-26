#pragma once
#include "vk_device.h"
#include <exception>
#include <cstdio>
#include <stdexcept>
#include <system_error>

namespace zanvk
{
// One completed frame at most. The game owns the context until Start, and
// cannot capture another draw, change resources or read back until Acquire.
// The worker never enters the game, touches a live view or invokes I_FatalError.
class FrameHandoff
{
    VulkanDevice &device;
    const std::thread::id frontend = std::this_thread::get_id();
    std::thread worker;
    HANDLE ready = nullptr, done = nullptr;
    bool pending = false, unavailable = false;
    HANDLE cancel = nullptr;
    bool interruptible = false;
    std::exception_ptr error;
    bool failed = false;
    inline static thread_local bool presenting = false;
    void *packet = nullptr;
    void (*record)(void *) = nullptr;

    void Run() noexcept
    {
        presenting = true;
        for (;;)
        {
            if (WaitForSingleObject(ready, INFINITE) != WAIT_OBJECT_0) std::terminate();
            if (!record) return;
            device.owner = std::this_thread::get_id();
            try { record(packet); }
            catch (...) { error = std::current_exception(); }
            device.owner = frontend;
            if (!SetEvent(done)) std::terminate();
        }
    }

    void Drain() noexcept
    {
        // Windows Vulkan surface calls can synchronously send a message to
        // the window thread. Dispatch sent messages only, never consume the
        // game's queued input or WM_QUIT here.
        if (pending && interruptible && !SetEvent(cancel)) std::terminate();
        while (pending)
        {
            DWORD result = MsgWaitForMultipleObjects(1, &done, FALSE, INFINITE, QS_SENDMESSAGE);
            if (result == WAIT_OBJECT_0) pending = false;
            else if (result == WAIT_OBJECT_0 + 1)
            {
                MSG message;
                PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
            }
            else std::terminate();
        }
    }
public:
    explicit FrameHandoff(VulkanDevice &d) : device(d) {}
    ~FrameHandoff() { Stop(); }
    FrameHandoff(const FrameHandoff &) = delete;
    FrameHandoff &operator=(const FrameHandoff &) = delete;

    static bool OnWorker() noexcept { return presenting; }
    bool Failed() const noexcept { return failed; }

    void Acquire()
    {
        if (std::this_thread::get_id() != frontend)
            throw std::logic_error("Vulkan frontend accessed outside the game thread");
        if (!pending && !failed) return;
        Drain();
        // A failed swap may have submitted a command buffer already. Keep
        // it poisoned until shutdown: never retry or reuse that frame.
        if (error)
        {
            failed = true;
            std::rethrow_exception(error);
        }
    }

    // The first frontend access (including shutdown) cancels the optional
    // redraw. Only the worker waits here, never the window thread.
    bool IdleFor(DWORD milliseconds) const
    {
        return interruptible && WaitForSingleObject(cancel, milliseconds) == WAIT_TIMEOUT;
    }

    bool Start(void *data, void (*task)(void *), bool allowRedraw = false)
    {
        Acquire();
        if (unavailable) return false;
        if (!worker.joinable())
        {
            ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (ready && done)
            {
                try { worker = std::thread(&FrameHandoff::Run, this); }
                catch (const std::system_error &) {}
            }
            if (!worker.joinable())
            {
                unavailable = true;
                Stop();
                return false;
            }
        }
        if (allowRedraw && !cancel) cancel = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        interruptible = allowRedraw && cancel && ResetEvent(cancel);
        packet = data;
        record = task;
        pending = true;
        if (!SetEvent(ready)) std::terminate();
        return true;
    }

    void Stop() noexcept
    {
        if (worker.joinable())
        {
            Drain();
            if (error)
            {
                failed = true;
                try { std::rethrow_exception(error); }
                catch (const std::exception &e) { std::fprintf(stderr, "Vulkan frame failed: %s\n", e.what()); }
                catch (...) { std::fputs("Unknown Vulkan frame failure\n", stderr); }
            }
            record = nullptr;
            if (!SetEvent(ready)) std::terminate();
            worker.join();
        }
        if (ready) CloseHandle(ready);
        if (done) CloseHandle(done);
        if (cancel) CloseHandle(cancel);
        ready = done = cancel = nullptr;
    }
};
}
