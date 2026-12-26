#include "vk_device.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace zanvk
{
void Check(VkResult result, const char *operation)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (VkResult " + std::to_string(result) + ")");
}

VulkanDevice::VulkanDevice(const Options &options) : owner(std::this_thread::get_id())
{
    try { Initialize(options); }
    catch (...) { Shutdown(); throw; }
}

void VulkanDevice::RequireOwner() const
{
    if (owner != std::this_thread::get_id())
        throw std::logic_error("Vulkan device accessed outside its owning render thread");
}

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanDevice::DebugMessage(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
    auto &self = *static_cast<VulkanDevice *>(user);
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ++self.validationErrors;
    std::fprintf(stderr, "Vulkan validation: %s\n", data->pMessage);
    return VK_FALSE;
}

void VulkanDevice::Initialize(const Options &options)
{
    library = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) throw std::runtime_error("Vulkan loader unavailable; install a Vulkan-capable graphics driver");
    getInstanceProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(library, "vkGetInstanceProcAddr"));
    if (!getInstanceProc) throw std::runtime_error("Vulkan loader has no vkGetInstanceProcAddr");
    auto global = [this](const char *name) {
        auto fn = getInstanceProc(VK_NULL_HANDLE, name);
        if (!fn) throw std::runtime_error(std::string("Vulkan loader missing ") + name);
        return fn;
    };
    uint32_t api = 0;
    Check(reinterpret_cast<PFN_vkEnumerateInstanceVersion>(global("vkEnumerateInstanceVersion"))(&api), "EnumerateInstanceVersion");
    if (api < VK_API_VERSION_1_4) throw std::runtime_error("Native renderer requires a Vulkan 1.4 loader");
    const char *layer = "VK_LAYER_KHRONOS_validation";
    if (options.validation)
    {
        auto enumerate = reinterpret_cast<PFN_vkEnumerateInstanceLayerProperties>(global("vkEnumerateInstanceLayerProperties"));
        uint32_t count = 0;
        Check(enumerate(&count, nullptr), "EnumerateInstanceLayerProperties");
        std::vector<VkLayerProperties> layers(count);
        Check(enumerate(&count, layers.data()), "EnumerateInstanceLayerProperties");
        if (std::none_of(layers.begin(), layers.end(), [layer](auto &p) { return std::strcmp(p.layerName, layer) == 0; }))
            throw std::runtime_error("Validation requested but VK_LAYER_KHRONOS_validation is not installed");
    }
    std::vector<const char *> extensions;
    if (options.window) extensions = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    if (options.validation) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Zandronum";
    app.pEngineName = "Zandronum native Vulkan";
    app.apiVersion = VK_API_VERSION_1_4;
    VkDebugUtilsMessengerCreateInfoEXT debug{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debug.pfnUserCallback = DebugMessage;
    debug.pUserData = this;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.enabledLayerCount = options.validation ? 1 : 0;
    info.ppEnabledLayerNames = options.validation ? &layer : nullptr;
    info.pNext = options.validation ? &debug : nullptr;
    Check(reinterpret_cast<PFN_vkCreateInstance>(global("vkCreateInstance"))(&info, nullptr, &instance), "CreateInstance");
    destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(getInstanceProc(instance, "vkDestroyInstance"));
    auto load = [this](const char *name) {
        auto fn = getInstanceProc(instance, name);
        if (!fn) throw std::runtime_error(std::string("Vulkan instance missing ") + name);
        return fn;
    };
    if (options.validation)
    {
        destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(load("vkDestroyDebugUtilsMessengerEXT"));
        Check(reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(load("vkCreateDebugUtilsMessengerEXT"))(instance, &debug, nullptr, &messenger), "CreateDebugUtilsMessenger");
    }
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR surfaceSupport = nullptr;
    if (options.window)
    {
        destroySurface = reinterpret_cast<PFN_vkDestroySurfaceKHR>(load("vkDestroySurfaceKHR"));
        surfaceSupport = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(load("vkGetPhysicalDeviceSurfaceSupportKHR"));
        GetSurfaceCapabilities = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(load("vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
        GetSurfaceFormats = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(load("vkGetPhysicalDeviceSurfaceFormatsKHR"));
        GetPresentModes = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(load("vkGetPhysicalDeviceSurfacePresentModesKHR"));
        VkWin32SurfaceCreateInfoKHR surfaceInfo{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        surfaceInfo.hinstance = GetModuleHandleW(nullptr);
        surfaceInfo.hwnd = options.window;
        Check(reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(load("vkCreateWin32SurfaceKHR"))(instance, &surfaceInfo, nullptr, &surface), "CreateWin32Surface");
    }
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(load("vkEnumeratePhysicalDevices"));
    auto getProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(load("vkGetPhysicalDeviceProperties"));
    GetFormatProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(load("vkGetPhysicalDeviceFormatProperties"));
    auto getFeatures = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(load("vkGetPhysicalDeviceFeatures2"));
    auto getQueues = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(load("vkGetPhysicalDeviceQueueFamilyProperties"));
    uint32_t count = 0;
    Check(enumerate(instance, &count, nullptr), "EnumeratePhysicalDevices");
    std::vector<VkPhysicalDevice> devices(count);
    Check(enumerate(instance, &count, devices.data()), "EnumeratePhysicalDevices");
    int best = -1;
    for (auto candidate : devices)
    {
        VkPhysicalDeviceProperties props{};
        getProperties(candidate, &props);
        if (props.apiVersion < VK_API_VERSION_1_4 || (!options.adapter.empty() && std::string(props.deviceName).find(options.adapter) == std::string::npos)) continue;
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        f12.pNext = &f13;
        VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        f.pNext = &f12;
        getFeatures(candidate, &f);
        if (!f13.dynamicRendering || !f13.synchronization2 || !f13.shaderDemoteToHelperInvocation || !f12.bufferDeviceAddress || !f.features.shaderInt64 || !f.features.shaderClipDistance || !f.features.depthClamp) continue;
        uint32_t queuesCount = 0;
        getQueues(candidate, &queuesCount, nullptr);
        std::vector<VkQueueFamilyProperties> queues(queuesCount);
        getQueues(candidate, &queuesCount, queues.data());
        for (uint32_t q = 0; q < queuesCount; ++q)
        {
            if (!queues[q].queueCount || !(queues[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
            VkBool32 present = VK_TRUE;
            if (surface) Check(surfaceSupport(candidate, q, surface, &present), "GetPhysicalDeviceSurfaceSupport");
            if (!present) continue;
            int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 100;
            if (score > best) { physical = candidate; properties = props; queueFamily = q; best = score; }
            break;
        }
    }
    if (!physical) throw std::runtime_error("No matching Vulkan 1.4 graphics device supports the required renderer features and presentation queue");
    reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(load("vkGetPhysicalDeviceMemoryProperties"))(physical, &memoryProperties);
    float priority = 1.f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = queueFamily; queueInfo.queueCount = 1; queueInfo.pQueuePriorities = &priority;
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE; f13.synchronization2 = VK_TRUE; f13.shaderDemoteToHelperInvocation = VK_TRUE;
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f12.pNext = &f13; f12.bufferDeviceAddress = VK_TRUE;
    VkPhysicalDeviceFeatures features{};
    VkPhysicalDeviceFeatures2 available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDeviceVulkan12Features capabilities{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    available.pNext = &capabilities;
    getFeatures(physical, &available);
    // Some devices require dynamically uniform indices for implicit derivatives.
    // Keep ordinary sampler bindings there, including for legacy mod shaders.
    VkPhysicalDeviceVulkan12Properties indexing{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
    VkPhysicalDeviceProperties2 details{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    details.pNext = &indexing;
    reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(load("vkGetPhysicalDeviceProperties2"))(physical, &details);
    texturePages = capabilities.shaderSampledImageArrayNonUniformIndexing && indexing.quadDivergentImplicitLod;
    f12.shaderSampledImageArrayNonUniformIndexing = texturePages;
    samplerAnisotropy = available.features.samplerAnisotropy != 0;
    features.samplerAnisotropy = available.features.samplerAnisotropy;
    features.shaderInt64 = features.shaderClipDistance = features.depthClamp = VK_TRUE;
    const char *swapchainExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.pNext = &f12; deviceInfo.pEnabledFeatures = &features;
    deviceInfo.queueCreateInfoCount = 1; deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = surface ? 1 : 0;
    deviceInfo.ppEnabledExtensionNames = surface ? &swapchainExtension : nullptr;
    Check(reinterpret_cast<PFN_vkCreateDevice>(load("vkCreateDevice"))(physical, &deviceInfo, nullptr, &device), "CreateDevice");
    auto deviceProc = reinterpret_cast<PFN_vkGetDeviceProcAddr>(load("vkGetDeviceProcAddr"));
    // Load destruction first so initialization failure can release the device.
    DestroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(deviceProc(device, "vkDestroyDevice"));
#define ZAN_LOAD_VK(name) name = reinterpret_cast<PFN_vk##name>(deviceProc(device, "vk" #name)); if (!name) throw std::runtime_error("Missing Vulkan device function vk" #name);
    ZAN_VK_DEVICE_FUNCTIONS(ZAN_LOAD_VK)
    if (surface)
    {
        ZAN_LOAD_VK(CreateSwapchainKHR) ZAN_LOAD_VK(DestroySwapchainKHR)
        ZAN_LOAD_VK(GetSwapchainImagesKHR) ZAN_LOAD_VK(AcquireNextImageKHR) ZAN_LOAD_VK(QueuePresentKHR)
    }
#undef ZAN_LOAD_VK
    GetDeviceQueue(device, queueFamily, 0, &queue);
}

void VulkanDevice::WaitIdle() { RequireOwner(); Check(DeviceWaitIdle(device), "DeviceWaitIdle"); }

uint32_t VulkanDevice::MemoryType(uint32_t mask, VkMemoryPropertyFlags flags) const
{
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i)
        if ((mask & (1u << i)) && (memoryProperties.memoryTypes[i].propertyFlags & flags) == flags) return i;
    throw std::runtime_error("No compatible Vulkan memory type");
}

void VulkanDevice::Shutdown() noexcept
{
    if (device)
    {
        if (DeviceWaitIdle) DeviceWaitIdle(device);
        if (DestroyDevice) DestroyDevice(device, nullptr);
        device = VK_NULL_HANDLE;
    }
    if (surface && destroySurface) destroySurface(instance, surface, nullptr);
    if (messenger && destroyMessenger) destroyMessenger(instance, messenger, nullptr);
    if (instance && destroyInstance) destroyInstance(instance, nullptr);
    if (library) FreeLibrary(library);
    surface = VK_NULL_HANDLE; messenger = VK_NULL_HANDLE; instance = VK_NULL_HANDLE; library = nullptr;
}

VulkanDevice::~VulkanDevice() { Shutdown(); }

Buffer::Buffer(VulkanDevice &owner, VkDeviceSize bytes, VkBufferUsageFlags usage, VkMemoryPropertyFlags flags)
    : size(bytes), owner(owner)
{
    owner.RequireOwner();
    if (!bytes) throw std::invalid_argument("Vulkan buffer size must be nonzero");
    // The frame allocator uses coherent mappings; noncoherent mappings need an
    // explicit flush/invalidate API before they can be accepted here.
    if ((flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) && !(flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
        throw std::invalid_argument("Mapped Vulkan buffers require coherent memory");
    try
    {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes; info.usage = usage;
        Check(owner.CreateBuffer(owner.device, &info, nullptr, &handle), "CreateBuffer");
        VkMemoryRequirements req{};
        owner.GetBufferMemoryRequirements(owner.device, handle, &req);
        VkMemoryAllocateFlagsInfo addressInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
        addressInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size; alloc.memoryTypeIndex = owner.MemoryType(req.memoryTypeBits, flags);
        alloc.pNext = (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) ? &addressInfo : nullptr;
        Check(owner.AllocateMemory(owner.device, &alloc, nullptr, &memory), "AllocateBufferMemory");
        Check(owner.BindBufferMemory(owner.device, handle, memory, 0), "BindBufferMemory");
        if (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) Check(owner.MapMemory(owner.device, memory, 0, VK_WHOLE_SIZE, 0, &mapped), "MapMemory");
        if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
        {
            VkBufferDeviceAddressInfo addressQuery{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
            addressQuery.buffer = handle;
            address = owner.GetBufferDeviceAddress(owner.device, &addressQuery);
        }
    }
    catch (...) { Release(); throw; }
}

void Buffer::Release() noexcept
{
    if (mapped) owner.UnmapMemory(owner.device, memory);
    if (handle) owner.DestroyBuffer(owner.device, handle, nullptr);
    if (memory) owner.FreeMemory(owner.device, memory, nullptr);
}
Buffer::~Buffer() { Release(); }

Image::Image(VulkanDevice &owner, uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t mipLevels, VkSampleCountFlagBits samples)
    : format(format), extent{width, height}, aspect(aspect), mipLevels(mipLevels), samples(samples), owner(owner)
{
    owner.RequireOwner();
    if (!width || !height) throw std::invalid_argument("Vulkan image dimensions must be nonzero");
    try
    {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D; info.format = format; info.extent = {width, height, 1};
        info.mipLevels = mipLevels; info.arrayLayers = 1; info.samples = samples;
        info.tiling = VK_IMAGE_TILING_OPTIMAL; info.usage = usage;
        Check(owner.CreateImage(owner.device, &info, nullptr, &handle), "CreateImage");
        VkMemoryRequirements req{};
        owner.GetImageMemoryRequirements(owner.device, handle, &req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = owner.MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        Check(owner.AllocateMemory(owner.device, &alloc, nullptr, &memory), "AllocateImageMemory");
        Check(owner.BindImageMemory(owner.device, handle, memory, 0), "BindImageMemory");
        VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        viewInfo.image = handle; viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D; viewInfo.format = format;
        viewInfo.subresourceRange = {aspect, 0, mipLevels, 0, 1};
        Check(owner.CreateImageView(owner.device, &viewInfo, nullptr, &view), "CreateImageView");
        if (mipLevels > 1)
        {
            viewInfo.subresourceRange.levelCount = 1;
            Check(owner.CreateImageView(owner.device, &viewInfo, nullptr, &attachmentView), "CreateImageAttachmentView");
        }
        else attachmentView = view;
    }
    catch (...) { Release(); throw; }
}

void Image::Barrier(VkCommandBuffer command, VkImageLayout next, VkPipelineStageFlags2 sourceStage,
                    VkAccessFlags2 sourceAccess, VkPipelineStageFlags2 destinationStage, VkAccessFlags2 destinationAccess)
{
    owner.RequireOwner();
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = sourceStage; barrier.srcAccessMask = sourceAccess;
    barrier.dstStageMask = destinationStage; barrier.dstAccessMask = destinationAccess;
    barrier.oldLayout = layout; barrier.newLayout = next;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = handle; barrier.subresourceRange = {aspect, 0, mipLevels, 0, 1};
    VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.imageMemoryBarrierCount = 1; info.pImageMemoryBarriers = &barrier;
    owner.CmdPipelineBarrier2(command, &info);
    layout = next;
}

void Image::Release() noexcept
{
    if (attachmentView && attachmentView != view) owner.DestroyImageView(owner.device, attachmentView, nullptr);
    if (view) owner.DestroyImageView(owner.device, view, nullptr);
    if (handle) owner.DestroyImage(owner.device, handle, nullptr);
    if (memory) owner.FreeMemory(owner.device, memory, nullptr);
}
Image::~Image() { Release(); }

CommandFrame::CommandFrame(VulkanDevice &owner) : owner(owner)
{
    owner.RequireOwner();
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex = owner.queueFamily;
    Check(owner.CreateCommandPool(owner.device, &poolInfo, nullptr, &pool), "CreateCommandPool");
    try
    {
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = pool; alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; alloc.commandBufferCount = 1;
        Check(owner.AllocateCommandBuffers(owner.device, &alloc, &command), "AllocateCommandBuffers");
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        Check(owner.CreateFence(owner.device, &fenceInfo, nullptr, &fence), "CreateFence");
    }
    catch (...) { owner.DestroyCommandPool(owner.device, pool, nullptr); throw; }
}

void CommandFrame::Wait()
{
    owner.RequireOwner();
    if (pending) { Check(owner.WaitForFences(owner.device, 1, &fence, VK_TRUE, UINT64_MAX), "WaitForFrame"); pending = false; }
}

VkCommandBuffer CommandFrame::Begin()
{
    owner.RequireOwner();
    if (recording) throw std::logic_error("Vulkan frame already recording");
    Wait();
    Check(owner.ResetCommandPool(owner.device, pool, 0), "ResetCommandPool");
    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(owner.BeginCommandBuffer(command, &info), "BeginCommandBuffer");
    recording = true;
    return command;
}

void CommandFrame::Submit(VkSemaphore acquired, VkSemaphore finished)
{
    owner.RequireOwner();
    if (!recording) throw std::logic_error("Vulkan frame is not recording");
    Check(owner.EndCommandBuffer(command), "EndCommandBuffer");
    recording = false;
    VkCommandBufferSubmitInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    commandInfo.commandBuffer = command;
    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = acquired; wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = finished; signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount = 1; submit.pCommandBufferInfos = &commandInfo;
    submit.waitSemaphoreInfoCount = acquired ? 1 : 0; submit.pWaitSemaphoreInfos = acquired ? &wait : nullptr;
    submit.signalSemaphoreInfoCount = finished ? 1 : 0; submit.pSignalSemaphoreInfos = finished ? &signal : nullptr;
    Check(owner.ResetFences(owner.device, 1, &fence), "ResetFrameFence");
    Check(owner.QueueSubmit2(owner.queue, 1, &submit, fence), "QueueSubmit2");
    pending = true;
}

CommandFrame::~CommandFrame()
{
    if (pending) owner.WaitForFences(owner.device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (fence) owner.DestroyFence(owner.device, fence, nullptr);
    if (pool) owner.DestroyCommandPool(owner.device, pool, nullptr);
}
}
