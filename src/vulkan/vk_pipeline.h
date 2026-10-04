#pragma once
#include "vk_device.h"
#include "vk_shader.h"
#include <span>

namespace zanvk
{
struct PipelineState
{
    VkFormat color = VK_FORMAT_R8G8B8A8_UNORM;
    VkFormat depth = VK_FORMAT_UNDEFINED;
    VkFormat stencil = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    VkBool32 depthTest = VK_FALSE, depthWrite = VK_FALSE, depthClamp = VK_FALSE;
    VkCompareOp depthCompare = VK_COMPARE_OP_LESS;
    VkBool32 stencilTest = VK_FALSE;
    VkStencilOpState stencilFront{}, stencilBack{};
    VkBool32 blend = VK_FALSE;
    VkBlendFactor sourceBlend = VK_BLEND_FACTOR_SRC_ALPHA;
    VkBlendFactor destinationBlend = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkBlendOp blendOperation = VK_BLEND_OP_ADD;
    VkColorComponentFlags colorMask = 15;
    VkBool32 depthBias = VK_FALSE;
    float biasConstant = 0, biasSlope = 0;
};

class GraphicsPipeline
{
public:
    GraphicsPipeline(VulkanDevice &device, const ShaderCode &code, const PipelineState &state,
                     std::span<const VkDescriptorSetLayout> descriptors = {});
    ~GraphicsPipeline();
    GraphicsPipeline(const GraphicsPipeline &) = delete;
    GraphicsPipeline &operator=(const GraphicsPipeline &) = delete;
    VkPipeline handle = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
private:
    VulkanDevice &device;
};
}
