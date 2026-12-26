#include "vk_swapchain.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace zanvk
{
Swapchain::Swapchain(VulkanDevice &device, HWND window, bool vsync)
    : device(device), window(window), vsync(vsync)
{
    device.RequireOwner();
    if (!window || !device.surface) throw std::invalid_argument("Vulkan presentation requires a window surface");
    try
    {
        VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (unsigned i = 0; i < FramesInFlight; ++i)
        {
            frames[i] = std::make_unique<CommandFrame>(device);
            Check(device.CreateSemaphore(device.device, &info, nullptr, &acquired[i]), "CreateAcquireSemaphore");
        }
        Recreate();
    }
    catch (...)
    {
        DestroyImages();
        for (auto semaphore : acquired) if (semaphore) device.DestroySemaphore(device.device, semaphore, nullptr);
        throw;
    }
}

void Swapchain::DestroyImages() noexcept
{
    for (auto semaphore : finished) if (semaphore) device.DestroySemaphore(device.device, semaphore, nullptr);
    finished.clear(); images.clear(); initialized.clear();
    if (handle) device.DestroySwapchainKHR(device.device, handle, nullptr);
    handle = VK_NULL_HANDLE;
}

Swapchain::~Swapchain()
{
    device.DeviceWaitIdle(device.device);
    DestroyImages();
    for (auto semaphore : acquired) if (semaphore) device.DestroySemaphore(device.device, semaphore, nullptr);
}

bool Swapchain::Recreate()
{
    device.RequireOwner();
    RECT rect{};
    if (!GetClientRect(window, &rect)) throw std::runtime_error("Cannot query Vulkan window size");
    if (IsIconic(window) || rect.right <= rect.left || rect.bottom <= rect.top) return false;
    VkSurfaceCapabilitiesKHR caps{};
    Check(device.GetSurfaceCapabilities(device.physical, device.surface, &caps), "GetSurfaceCapabilities");
    VkExtent2D nextExtent = caps.currentExtent;
    if (nextExtent.width == std::numeric_limits<uint32_t>::max())
    {
        nextExtent.width = std::clamp<uint32_t>(rect.right - rect.left, caps.minImageExtent.width, caps.maxImageExtent.width);
        nextExtent.height = std::clamp<uint32_t>(rect.bottom - rect.top, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!nextExtent.width || !nextExtent.height) return false;
    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        throw std::runtime_error("Vulkan surface does not support transfer presentation");
    uint32_t count = 0;
    Check(device.GetSurfaceFormats(device.physical, device.surface, &count, nullptr), "GetSurfaceFormats");
    std::vector<VkSurfaceFormatKHR> formats(count);
    Check(device.GetSurfaceFormats(device.physical, device.surface, &count, formats.data()), "GetSurfaceFormats");
    if (formats.empty()) throw std::runtime_error("Vulkan surface exposes no image formats");
    auto selected = formats.front();
    bool supported = false;
    for (auto candidate : formats)
        if ((candidate.format == VK_FORMAT_B8G8R8A8_UNORM || candidate.format == VK_FORMAT_R8G8B8A8_UNORM || candidate.format == VK_FORMAT_UNDEFINED) && candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            selected = candidate;
            if (selected.format == VK_FORMAT_UNDEFINED) selected.format = VK_FORMAT_B8G8R8A8_UNORM;
            supported = true; break;
        }
    if (!supported) throw std::runtime_error("Vulkan surface has no supported SDR UNORM format");
    Check(device.GetPresentModes(device.physical, device.surface, &count, nullptr), "GetPresentModes");
    std::vector<VkPresentModeKHR> modes(count);
    Check(device.GetPresentModes(device.physical, device.surface, &count, modes.data()), "GetPresentModes");
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync)
    {
        if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) mode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != modes.end()) mode = VK_PRESENT_MODE_MAILBOX_KHR;
    }
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (auto candidate : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                           VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
        if (caps.supportedCompositeAlpha & candidate) { alpha = candidate; break; }
    uint32_t imageCount = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount) imageCount = std::min(imageCount, caps.maxImageCount);
    // This wait is restricted to recreation; normal frames use individual fences.
    device.WaitIdle();
    for (auto &frame : frames) frame->Wait();
    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = device.surface; info.minImageCount = imageCount;
    info.imageFormat = selected.format; info.imageColorSpace = selected.colorSpace;
    info.imageExtent = nextExtent; info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.preTransform = caps.currentTransform; info.compositeAlpha = alpha;
    info.presentMode = mode; info.clipped = VK_TRUE; info.oldSwapchain = handle;
    VkSwapchainKHR replacement = VK_NULL_HANDLE;
    Check(device.CreateSwapchainKHR(device.device, &info, nullptr, &replacement), "CreateSwapchain");
    DestroyImages();
    handle = replacement;
    extent = nextExtent; format = selected.format;
    Check(device.GetSwapchainImagesKHR(device.device, handle, &count, nullptr), "GetSwapchainImages");
    images.resize(count);
    Check(device.GetSwapchainImagesKHR(device.device, handle, &count, images.data()), "GetSwapchainImages");
    initialized.assign(count, false); finished.resize(count, VK_NULL_HANDLE);
    VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (auto &semaphore : finished) Check(device.CreateSemaphore(device.device, &semaphoreInfo, nullptr, &semaphore), "CreatePresentSemaphore");
    asynchronous = mode != VK_PRESENT_MODE_FIFO_KHR;
    recreate = false;
    return true;
}

VkCommandBuffer Swapchain::Begin(bool optional)
{
    device.RequireOwner();
    if (recording) throw std::logic_error("Vulkan presentation frame already recording");
    if (IsIconic(window)) return VK_NULL_HANDLE;
    // Never wait for a display slot or rebuild a surface just to insert
    // an intermediate frame. Leave any recreation to a real game frame.
    if (optional && (!AllowsRedraw() || !frames[frameIndex]->Ready())) return VK_NULL_HANDLE;
    frames[frameIndex]->Wait();
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        if (recreate && !Recreate()) return VK_NULL_HANDLE;
        auto result = device.AcquireNextImageKHR(device.device, handle, optional ? 0 : UINT64_MAX,
            acquired[frameIndex], VK_NULL_HANDLE, &imageIndex);
        if (optional && (result == VK_NOT_READY || result == VK_TIMEOUT)) return VK_NULL_HANDLE;
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            recreate = true;
            if (optional) return VK_NULL_HANDLE;
            continue;
        }
        if (result == VK_SUBOPTIMAL_KHR) recreate = true;
        else Check(result, "AcquireNextImage");
        recording = true;
        return frames[frameIndex]->Begin();
    }
    throw std::runtime_error("Vulkan surface remains out of date after recreation");
}

void Swapchain::Present(Image &source)
{
    device.RequireOwner();
    if (!recording || source.layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
        throw std::logic_error("Vulkan present requires a recording frame and transfer-readable source");
    auto command = frames[frameIndex]->command;
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT; barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.oldLayout = initialized[imageIndex] ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = images[imageIndex]; barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; info.imageMemoryBarrierCount = 1; info.pImageMemoryBarriers = &barrier;
    device.CmdPipelineBarrier2(command, &info);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {static_cast<int32_t>(source.extent.width), static_cast<int32_t>(source.extent.height), 1};
    blit.dstOffsets[1] = {static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1};
    device.CmdBlitImage(command, source.handle, source.layout, images[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT; barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_NONE; barrier.dstAccessMask = 0;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    device.CmdPipelineBarrier2(command, &info);
    frames[frameIndex]->Submit(acquired[frameIndex], finished[imageIndex]);
    initialized[imageIndex] = true; recording = false;
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1; present.pWaitSemaphores = &finished[imageIndex];
    present.swapchainCount = 1; present.pSwapchains = &handle; present.pImageIndices = &imageIndex;
    auto result = device.QueuePresentKHR(device.queue, &present);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) recreate = true;
    else Check(result, "QueuePresent");
    frameIndex = (frameIndex + 1) % FramesInFlight;
}

void Swapchain::SetVSync(bool enabled)
{
    device.RequireOwner();
    if (vsync != enabled) { vsync = enabled; recreate = true; }
}
}
