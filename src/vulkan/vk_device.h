#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace zanvk
{
void Check(VkResult result, const char *operation);

// Exactly one thread may access the device. FrameHandoff can lend it to
// the recording thread while the frontend is excluded from the context.
class VulkanDevice
{
public:
    struct Options
    {
        HWND window = nullptr;
        bool validation = false;
        std::string adapter;
    };
    explicit VulkanDevice(const Options &options);
    ~VulkanDevice();
    VulkanDevice(const VulkanDevice &) = delete;
    VulkanDevice &operator=(const VulkanDevice &) = delete;

    void RequireOwner() const;
    uint32_t MemoryType(uint32_t mask, VkMemoryPropertyFlags flags) const;
    void WaitIdle();
    unsigned ValidationErrors() const { return validationErrors.load(); }

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memoryProperties{};
    PFN_vkGetPhysicalDeviceFormatProperties GetFormatProperties = nullptr;
    bool samplerAnisotropy = false;
    bool texturePages = false;

#define ZAN_VK_DEVICE_FUNCTIONS(X) \
    X(DestroyDevice) X(DeviceWaitIdle) X(GetDeviceQueue) \
    X(CreateCommandPool) X(DestroyCommandPool) X(ResetCommandPool) \
    X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) \
    X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(GetFenceStatus) \
    X(CreateSemaphore) X(DestroySemaphore) X(QueueSubmit2) \
    X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) \
    X(AllocateMemory) X(FreeMemory) X(MapMemory) X(UnmapMemory) X(GetBufferDeviceAddress) \
    X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) X(BindImageMemory) \
    X(CreateImageView) X(DestroyImageView) X(CreateSampler) X(DestroySampler) \
    X(CmdPipelineBarrier2) X(CmdCopyBuffer) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) \
    X(CmdBlitImage) X(CmdCopyImage) X(CmdClearColorImage) \
    X(CmdBeginRendering) X(CmdEndRendering) X(CmdClearAttachments) \
    X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateGraphicsPipelines) X(DestroyPipeline) \
    X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) \
    X(CreateDescriptorPool) X(DestroyDescriptorPool) X(ResetDescriptorPool) \
    X(AllocateDescriptorSets) X(UpdateDescriptorSets) \
    X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) \
    X(CmdBindVertexBuffers) X(CmdBindIndexBuffer) X(CmdDraw) X(CmdDrawIndexed) \
    X(CmdSetViewport) X(CmdSetScissor) X(CmdSetStencilReference) \
    X(CreatePipelineCache) X(DestroyPipelineCache) X(GetPipelineCacheData)
#define ZAN_DECLARE_VK(name) PFN_vk##name name = nullptr;
    ZAN_VK_DEVICE_FUNCTIONS(ZAN_DECLARE_VK)
#undef ZAN_DECLARE_VK
    PFN_vkCreateSwapchainKHR CreateSwapchainKHR = nullptr;
    PFN_vkDestroySwapchainKHR DestroySwapchainKHR = nullptr;
    PFN_vkGetSwapchainImagesKHR GetSwapchainImagesKHR = nullptr;
    PFN_vkAcquireNextImageKHR AcquireNextImageKHR = nullptr;
    PFN_vkQueuePresentKHR QueuePresentKHR = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetSurfaceCapabilities = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR GetSurfaceFormats = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR GetPresentModes = nullptr;

private:
    void Initialize(const Options &options);
    void Shutdown() noexcept;
    HMODULE library = nullptr;
    friend class FrameHandoff;
    std::thread::id owner;
    PFN_vkGetInstanceProcAddr getInstanceProc = nullptr;
    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkDestroySurfaceKHR destroySurface = nullptr;
    PFN_vkDestroyDebugUtilsMessengerEXT destroyMessenger = nullptr;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    std::atomic<unsigned> validationErrors{0};
    static VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessage(
        VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
        const VkDebugUtilsMessengerCallbackDataEXT *, void *);
};

class Buffer
{
public:
    Buffer(VulkanDevice &owner, VkDeviceSize bytes, VkBufferUsageFlags usage,
           VkMemoryPropertyFlags memoryFlags);
    ~Buffer();
    Buffer(const Buffer &) = delete;
    Buffer &operator=(const Buffer &) = delete;
    VkBuffer handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void *mapped = nullptr;
    VkDeviceAddress address = 0;
private:
    VulkanDevice &owner;
    void Release() noexcept;
};

class Image
{
public:
    Image(VulkanDevice &owner, uint32_t width, uint32_t height, VkFormat format,
          VkImageUsageFlags usage, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT,
          uint32_t mipLevels = 1, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    ~Image();
    Image(const Image &) = delete;
    Image &operator=(const Image &) = delete;
    void Barrier(VkCommandBuffer command, VkImageLayout next,
                 VkPipelineStageFlags2 sourceStage, VkAccessFlags2 sourceAccess,
                 VkPipelineStageFlags2 destinationStage, VkAccessFlags2 destinationAccess);
    VkImage handle = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageView attachmentView = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format;
    VkExtent2D extent;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageAspectFlags aspect;
    uint32_t mipLevels;
    VkSampleCountFlagBits samples;
private:
    VulkanDevice &owner;
    void Release() noexcept;
};

// Frame-owned objects and mapped allocations must outlive Wait(). A separate
// context per frame in flight prevents reset/reuse while the GPU still reads it.
class CommandFrame
{
public:
    explicit CommandFrame(VulkanDevice &owner);
    ~CommandFrame();
    CommandFrame(const CommandFrame &) = delete;
    CommandFrame &operator=(const CommandFrame &) = delete;
    VkCommandBuffer Begin();
    void Submit(VkSemaphore acquired = VK_NULL_HANDLE, VkSemaphore finished = VK_NULL_HANDLE);
    void Wait();
    bool Ready() const
    {
        owner.RequireOwner();
        return !pending || owner.GetFenceStatus(owner.device, fence) == VK_SUCCESS;
    }
    VkCommandBuffer command = VK_NULL_HANDLE;
private:
    VulkanDevice &owner;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    bool pending = false;
    bool recording = false;
};
}
