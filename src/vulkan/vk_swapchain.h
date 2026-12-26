#pragma once
#include "vk_device.h"
#include <array>
#include <memory>
#include <vector>

namespace zanvk
{
class Swapchain
{
public:
    static constexpr unsigned FramesInFlight = 2;
    Swapchain(VulkanDevice &device, HWND window, bool vsync);
    ~Swapchain();
    Swapchain(const Swapchain &) = delete;
    Swapchain &operator=(const Swapchain &) = delete;
    // Null when minimized or an optional slot is busy. Reuse this frame's CPU/GPU storage
    // only after a successful Begin has retired its submission fence.
    VkCommandBuffer Begin(bool optional = false);
    bool AllowsRedraw() const { return !recreate && asynchronous; }
    void Present(Image &source);
    void SetVSync(bool enabled);
    unsigned FrameIndex() const { return frameIndex; }
    VkExtent2D Extent() const { return extent; }
private:
    bool Recreate();
    void DestroyImages() noexcept;
    VulkanDevice &device;
    HWND window;
    bool vsync;
    bool asynchronous = false;
    bool recreate = true;
    bool recording = false;
    VkSwapchainKHR handle = VK_NULL_HANDLE;
    VkExtent2D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
    unsigned frameIndex = 0;
    uint32_t imageIndex = 0;
    std::array<std::unique_ptr<CommandFrame>, FramesInFlight> frames;
    std::array<VkSemaphore, FramesInFlight> acquired{};
    std::vector<VkImage> images;
    std::vector<VkSemaphore> finished; // Per image: reacquire proves prior present wait has consumed it.
    std::vector<bool> initialized;
};
}
