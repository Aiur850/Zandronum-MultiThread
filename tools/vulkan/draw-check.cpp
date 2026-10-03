#include "vk_device.h"
#include "vk_shader.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace
{
struct Pipeline
{
    zanvk::VulkanDevice &device;
    VkShaderModule vertex = VK_NULL_HANDLE, fragment = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline handle = VK_NULL_HANDLE;
    ~Pipeline()
    {
        if (handle) device.DestroyPipeline(device.device, handle, nullptr);
        if (layout) device.DestroyPipelineLayout(device.device, layout, nullptr);
        if (fragment) device.DestroyShaderModule(device.device, fragment, nullptr);
        if (vertex) device.DestroyShaderModule(device.device, vertex, nullptr);
    }
};
}

int main(int argc, char **argv)
{
    try
    {
        zanvk::VulkanDevice::Options options;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--validation") == 0) options.validation = true;
            else if (std::strcmp(argv[i], "--adapter") == 0 && i + 1 < argc) options.adapter = argv[++i];
            else throw std::invalid_argument("Usage: vulkan-draw-check [--validation] [--adapter substring]");
        }
        const std::string vertex = R"(#version 450
#extension GL_EXT_buffer_reference : require
layout(buffer_reference, std430, buffer_reference_align=16) readonly buffer Parameters { vec4 color; };
layout(push_constant) uniform Draw { Parameters parameters; } draw;
layout(location=0) out vec4 shade;
void main() {
    vec2 p[3] = vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));
    gl_Position=vec4(p[gl_VertexIndex],0,1);
    shade=draw.parameters.color;
})";
        const std::string fragment = R"(#version 450
layout(location=0) in vec4 shade;
layout(location=0) out vec4 color;
void main() { color=shade; }
)";
        bool badShaderRejected = false;
        try { zanvk::CompileShaderPair("invalid-check", "#version 450\nvoid main(){BROKEN;}", fragment); }
        catch (const std::runtime_error &) { badShaderRejected = true; }
        if (!badShaderRejected) throw std::runtime_error("Invalid shader was not rejected");
        auto code = zanvk::CompileShaderPair("draw-check", vertex, fragment);
        zanvk::VulkanDevice device(options);
        std::printf("device=%s\n", device.properties.deviceName);
        {
            Pipeline pipeline{device};
            auto module = [&](const auto &words, VkShaderModule &result) {
                VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                info.codeSize = words.size() * sizeof(uint32_t); info.pCode = words.data();
                zanvk::Check(device.CreateShaderModule(device.device, &info, nullptr, &result), "CreateShaderModule");
            };
            module(code.vertex, pipeline.vertex); module(code.fragment, pipeline.fragment);
            VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VkDeviceAddress)};
            VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            layoutInfo.pushConstantRangeCount = 1; layoutInfo.pPushConstantRanges = &range;
            zanvk::Check(device.CreatePipelineLayout(device.device, &layoutInfo, nullptr, &pipeline.layout), "CreatePipelineLayout");
            VkPipelineShaderStageCreateInfo stages[2]{};
            for (auto &stage : stages) { stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stage.pName = "main"; }
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT; stages[0].module = pipeline.vertex;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = pipeline.fragment;
            VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            viewport.viewportCount = viewport.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            raster.polygonMode = VK_POLYGON_MODE_FILL; raster.lineWidth = 1.f;
            VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineColorBlendAttachmentState blend{};
            blend.colorWriteMask = 15;
            VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            blending.attachmentCount = 1; blending.pAttachments = &blend;
            VkDynamicState dynamics[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dynamic.dynamicStateCount = 2; dynamic.pDynamicStates = dynamics;
            VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
            VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
            rendering.colorAttachmentCount = 1; rendering.pColorAttachmentFormats = &format;
            VkGraphicsPipelineCreateInfo create{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            create.pNext = &rendering; create.stageCount = 2; create.pStages = stages;
            create.pVertexInputState = &input; create.pInputAssemblyState = &assembly;
            create.pViewportState = &viewport; create.pRasterizationState = &raster;
            create.pMultisampleState = &samples; create.pColorBlendState = &blending;
            create.pDynamicState = &dynamic; create.layout = pipeline.layout;
            zanvk::Check(device.CreateGraphicsPipelines(device.device, VK_NULL_HANDLE, 1, &create, nullptr, &pipeline.handle), "CreateGraphicsPipelines");
            constexpr unsigned width = 32, height = 24;
            zanvk::Image image(device, width, height, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
            constexpr auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            zanvk::Buffer params(device, 16, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, coherent);
            zanvk::Buffer readback(device, width * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, coherent);
            zanvk::CommandFrame frame(device);
            for (unsigned repeat = 0; repeat < 8; ++repeat)
            {
                auto command = frame.Begin();
                std::array<float, 4> color{repeat % 2 ? 1.f : 0.f, 0.f, repeat % 2 ? 0.f : 1.f, 1.f};
                std::memcpy(params.mapped, color.data(), sizeof(color));
                image.Barrier(command, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                              repeat ? VK_PIPELINE_STAGE_2_COPY_BIT : VK_PIPELINE_STAGE_2_NONE,
                              repeat ? VK_ACCESS_2_TRANSFER_READ_BIT : 0,
                              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
                VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
                attachment.imageView = image.view; attachment.imageLayout = image.layout;
                attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                attachment.clearValue.color = {{0.f, 1.f, 0.f, 1.f}};
                VkRenderingInfo begin{VK_STRUCTURE_TYPE_RENDERING_INFO};
                begin.renderArea = {{0, 0}, {width, height}}; begin.layerCount = 1;
                begin.colorAttachmentCount = 1; begin.pColorAttachments = &attachment;
                device.CmdBeginRendering(command, &begin);
                device.CmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle);
                VkViewport vp{0.f, 0.f, float(width), float(height), 0.f, 1.f};
                VkRect2D scissor{{4, 3}, {width - 8, height - 6}};
                device.CmdSetViewport(command, 0, 1, &vp); device.CmdSetScissor(command, 0, 1, &scissor);
                device.CmdPushConstants(command, pipeline.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(params.address), &params.address);
                device.CmdDraw(command, 3, 1, 0, 0);
                device.CmdEndRendering(command);
                image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
                VkBufferImageCopy copy{}; copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; copy.imageExtent = {width, height, 1};
                device.CmdCopyImageToBuffer(command, image.handle, image.layout, readback.handle, 1, &copy);
                VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
                barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &barrier;
                device.CmdPipelineBarrier2(command, &dep);
                frame.Submit(); frame.Wait();
                const auto *pixels = static_cast<const unsigned char *>(readback.mapped);
                for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x)
                {
                    bool drawn = x >= 4 && x < width - 4 && y >= 3 && y < height - 3;
                    std::array<unsigned char, 4> expected = drawn
                        ? std::array<unsigned char, 4>{static_cast<unsigned char>(repeat % 2 ? 255 : 0), 0, static_cast<unsigned char>(repeat % 2 ? 0 : 255), 255}
                        : std::array<unsigned char, 4>{0, 255, 0, 255};
                    if (std::memcmp(pixels + (y * width + x) * 4, expected.data(), 4)) throw std::runtime_error("Draw/scissor pixel mismatch");
                }
            }
        }
        device.WaitIdle();
        if (device.ValidationErrors()) throw std::runtime_error("Vulkan validation reported errors");
        std::puts("PASS: 6144 exact draw/scissor pixel checks, shader errors, SPIR-V compilation, device-address parameters and frame reuse");
        return 0;
    }
    catch (const std::exception &error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
}
