#pragma once
#include "vk_drawlist.h"
#include "vk_effect.h"
#include "vk_pipeline.h"
#include <functional>
#include <memory>
#include <unordered_map>

namespace zanvk
{
class SceneSampler
{
public:
    SceneSampler(VulkanDevice &device, const VkSamplerCreateInfo &info);
    ~SceneSampler();
    SceneSampler(const SceneSampler &) = delete;
    VkSampler handle = VK_NULL_HANDLE;
private:
    VulkanDevice &device;
};

class ScenePipeline
{
public:
    ScenePipeline(VulkanDevice &device, const EffectProgram &effect, const PipelineState &state);
    ~ScenePipeline();
    ScenePipeline(const ScenePipeline &) = delete;
    std::unique_ptr<GraphicsPipeline> graphics;
    VkDescriptorSetLayout descriptorLayout = VK_NULL_HANDLE;
    unsigned textureCount = 0;
    bool texturePage = false;
private:
    VulkanDevice &device;
};

struct SceneBindings
{
    std::shared_ptr<ScenePipeline> pipeline;
    std::array<std::shared_ptr<Image>, 2> textures;
    std::array<std::shared_ptr<SceneSampler>, 2> samplers;
};

// One recorder per frame in flight. Its storage must be cleared only after
// that frame's submission fence has completed (including synchronous readbacks).
// Every object referenced by recorded commands is retained here until Reset.
class SceneFrame
{
public:
    explicit SceneFrame(VulkanDevice &device);
    ~SceneFrame();
    SceneFrame(const SceneFrame &) = delete;
    void Reset(VkCommandBuffer command);
    void Target(std::shared_ptr<Image> color, std::shared_ptr<Image> depth = {}, bool windowOrientation = true,
                std::shared_ptr<Image> resolve = {});
    void EndRendering();
    void Clear(VkImageAspectFlags aspects, const std::array<float, 4> &color,
               float depth, uint32_t stencil, VkRect2D rect);
    void Upload(std::shared_ptr<Image> image, std::span<const std::byte> rgba);
    void Draw(const DrawList &list, const std::function<SceneBindings(const DrawKey &)> &resolve);
    std::shared_ptr<Buffer> Readback(std::shared_ptr<Image> image);
    void Copy(std::shared_ptr<Image> source, std::shared_ptr<Image> destination, const VkImageCopy &region);
    void Blit(std::shared_ptr<Image> source, std::shared_ptr<Image> destination, const VkImageBlit &region);
    uint64_t DrawCalls() const { return drawCalls; }
    uint64_t UploadAllocations() const { return uploadAllocations; }
    uint64_t DescriptorAllocations() const { return descriptorAllocations; }
private:
    void BeginRendering();
    std::shared_ptr<Buffer> UploadBuffer(const void *source, size_t bytes, VkBufferUsageFlags usage);
    VkDescriptorSet AllocateSet(VkDescriptorSetLayout layout);
    VkDescriptorSet PageDescriptors(const TexturePage &page, DrawKey key,
        const std::function<SceneBindings(const DrawKey &)> &resolve);
    VkDescriptorSet Descriptors(const SceneBindings &bindings);
    void Transition(Image &image, VkImageLayout layout, VkPipelineStageFlags2 stage, VkAccessFlags2 access);
    VulkanDevice &device;
    VkCommandBuffer command = VK_NULL_HANDLE;
    bool rendering = false;
    bool windowOrientation = true;
    std::shared_ptr<Image> color, depth, resolve;
    std::vector<std::shared_ptr<void>> retained;
    struct UploadSlot { std::shared_ptr<Buffer> buffer; size_t capacity=0; };
    struct UploadPool { std::vector<UploadSlot> slots; size_t index=0; };
    std::unordered_map<VkBufferUsageFlags,UploadPool> uploads;
    std::vector<VkDescriptorPool> pools;
    using DescriptorKey=std::array<uint64_t,5>;
    struct DescriptorHash
    {
        size_t operator()(const DescriptorKey &key) const noexcept
        {
            size_t hash=0;
            for(auto value:key)hash^=std::hash<uint64_t>{}(value)+0x9e3779b97f4a7c15ull+(hash<<6)+(hash>>2);
            return hash;
        }
    };
    std::unordered_map<DescriptorKey,VkDescriptorSet,DescriptorHash> descriptors;
    size_t poolIndex = 0;
    uint64_t drawCalls = 0;
    uint64_t uploadAllocations = 0;
    uint64_t descriptorAllocations = 0;
};
}
