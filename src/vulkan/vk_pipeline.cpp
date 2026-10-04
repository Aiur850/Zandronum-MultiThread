#include "vk_pipeline.h"
#include "vk_drawlist.h"
#include <array>
#include <cstddef>

namespace zanvk
{
GraphicsPipeline::GraphicsPipeline(VulkanDevice &device, const ShaderCode &code, const PipelineState &state,
                                   std::span<const VkDescriptorSetLayout> descriptors) : device(device)
{
    device.RequireOwner();
    VkShaderModule vertex = VK_NULL_HANDLE, fragment = VK_NULL_HANDLE;
    try
    {
        auto module = [&](const auto &words, VkShaderModule &result) {
            VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            info.codeSize = words.size() * sizeof(uint32_t); info.pCode = words.data();
            Check(device.CreateShaderModule(device.device, &info, nullptr, &result), "CreateShaderModule");
        };
        module(code.vertex, vertex); module(code.fragment, fragment);
        VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VkDeviceAddress)};
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.pushConstantRangeCount = 1; layoutInfo.pPushConstantRanges = &push;
        layoutInfo.setLayoutCount = static_cast<uint32_t>(descriptors.size()); layoutInfo.pSetLayouts = descriptors.data();
        Check(device.CreatePipelineLayout(device.device, &layoutInfo, nullptr, &layout), "CreatePipelineLayout");
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (auto &stage : stages) { stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stage.pName = "main"; }
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = vertex;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fragment;
        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription, 9> attributes{{
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, position)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
            {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, fog)},
            {4, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, glow)},
            {5, 0, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, light)},
            {6, 0, VK_FORMAT_R32_UINT, offsetof(Vertex, parameters)},
            {7, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
            {8, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv1)}
        }};
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1; input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size()); input.pVertexAttributeDescriptions = attributes.data();
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = state.topology;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL; raster.lineWidth = 1.f;
        raster.cullMode = state.cull; raster.frontFace = state.front; raster.depthClampEnable = state.depthClamp;
        raster.depthBiasEnable = state.depthBias; raster.depthBiasConstantFactor = state.biasConstant; raster.depthBiasSlopeFactor = state.biasSlope;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = state.samples;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = state.depthTest; depth.depthWriteEnable = state.depthWrite; depth.depthCompareOp = state.depthCompare;
        depth.stencilTestEnable = state.stencilTest; depth.front = state.stencilFront; depth.back = state.stencilBack;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = state.colorMask; blend.blendEnable = state.blend;
        blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = state.sourceBlend;
        blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = state.destinationBlend;
        blend.colorBlendOp = blend.alphaBlendOp = state.blendOperation;
        VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blending.attachmentCount = 1; blending.pAttachments = &blend;
        VkDynamicState dynamics[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = 3; dynamic.pDynamicStates = dynamics;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1; rendering.pColorAttachmentFormats = &state.color;
        rendering.depthAttachmentFormat = state.depth; rendering.stencilAttachmentFormat = state.stencil;
        VkGraphicsPipelineCreateInfo create{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        create.pNext = &rendering; create.stageCount = 2; create.pStages = stages;
        create.pVertexInputState = &input; create.pInputAssemblyState = &assembly;
        create.pViewportState = &viewport; create.pRasterizationState = &raster;
        create.pMultisampleState = &samples; create.pColorBlendState = &blending;
        create.pDepthStencilState = &depth; create.pDynamicState = &dynamic; create.layout = layout;
        Check(device.CreateGraphicsPipelines(device.device, VK_NULL_HANDLE, 1, &create, nullptr, &handle), "CreateGraphicsPipelines");
    }
    catch (...)
    {
        if (handle) device.DestroyPipeline(device.device, handle, nullptr);
        if (layout) device.DestroyPipelineLayout(device.device, layout, nullptr);
        if (fragment) device.DestroyShaderModule(device.device, fragment, nullptr);
        if (vertex) device.DestroyShaderModule(device.device, vertex, nullptr);
        throw;
    }
    device.DestroyShaderModule(device.device, fragment, nullptr);
    device.DestroyShaderModule(device.device, vertex, nullptr);
}

GraphicsPipeline::~GraphicsPipeline()
{
    if (handle) device.DestroyPipeline(device.device, handle, nullptr);
    if (layout) device.DestroyPipelineLayout(device.device, layout, nullptr);
}
}
