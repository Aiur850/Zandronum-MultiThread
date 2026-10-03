#include "vk_drawlist.h"
#include "vk_pipeline.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

int main(int argc, char **argv)
{
    try
    {
        zanvk::VulkanDevice::Options options;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--validation") == 0) options.validation = true;
            else if (std::strcmp(argv[i], "--adapter") == 0 && i + 1 < argc) options.adapter = argv[++i];
            else throw std::invalid_argument("Usage: vulkan-batch-check [--validation] [--adapter substring]");
        }
        auto shader = zanvk::CompileShaderPair("batched-sprites", R"(#version 450
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
layout(location=0) in vec4 position;
layout(location=6) in uint parameterOffset;
layout(buffer_reference, std430, buffer_reference_align=16) readonly buffer Parameters { vec4 color; };
layout(push_constant) uniform Draw { uint64_t base; } draw;
layout(location=0) out vec4 shade;
void main() { gl_Position=position; shade=Parameters(draw.base+uint64_t(parameterOffset)).color; }
)", R"(#version 450
layout(location=0) in vec4 shade;
layout(location=0) out vec4 color;
void main() { color=shade; }
)");
        constexpr unsigned grid = 100, width = grid * 2, height = grid * 2;
        zanvk::DrawList list;
        zanvk::DrawKey key;
        for (unsigned y = 0; y < grid; ++y) for (unsigned x = 0; x < grid; ++x)
        {
            std::array<zanvk::Vertex, 4> quad{};
            float left = float(x) * 2 / grid - 1, right = float(x + 1) * 2 / grid - 1;
            float top = float(y) * 2 / grid - 1, bottom = float(y + 1) * 2 / grid - 1;
            quad[0].position = {left, top, 0, 1}; quad[1].position = {right, top, 0, 1};
            quad[2].position = {right, bottom, 0, 1}; quad[3].position = {left, bottom, 0, 1};
            std::array<float, 4> params{float(x % 2), float(y % 2), float((x + y) % 2), 1};
            list.Append(key, zanvk::Primitive::Quads, quad, std::as_bytes(std::span(params)));
        }
        if (list.Batches().size() != 1) throw std::runtime_error("Expected exactly one native sprite batch");
        zanvk::VulkanDevice device(options);
        {
            zanvk::GraphicsPipeline pipeline(device, shader, {});
            zanvk::Image image(device, width, height, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
            constexpr auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            zanvk::Buffer vertices(device, list.Vertices().size() * sizeof(zanvk::Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, coherent);
            zanvk::Buffer indices(device, list.Indices().size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, coherent);
            zanvk::Buffer params(device, list.Parameters().size(), VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, coherent);
            zanvk::Buffer pixels(device, width * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, coherent);
            std::memcpy(vertices.mapped, list.Vertices().data(), static_cast<size_t>(vertices.size));
            std::memcpy(indices.mapped, list.Indices().data(), static_cast<size_t>(indices.size));
            std::memcpy(params.mapped, list.Parameters().data(), static_cast<size_t>(params.size));
            zanvk::CommandFrame frame(device);
            auto command = frame.Begin();
            image.Barrier(command, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            attachment.imageView = image.view; attachment.imageLayout = image.layout;
            attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo begin{VK_STRUCTURE_TYPE_RENDERING_INFO};
            begin.renderArea = {{0, 0}, {width, height}}; begin.layerCount = 1;
            begin.colorAttachmentCount = 1; begin.pColorAttachments = &attachment;
            device.CmdBeginRendering(command, &begin);
            device.CmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle);
            VkViewport viewport{0, 0, float(width), float(height), 0, 1};
            VkRect2D scissor{{0, 0}, {width, height}};
            device.CmdSetViewport(command, 0, 1, &viewport); device.CmdSetScissor(command, 0, 1, &scissor);
            device.CmdSetStencilReference(command, VK_STENCIL_FACE_FRONT_AND_BACK, 0);
            VkDeviceSize offset = 0;
            device.CmdBindVertexBuffers(command, 0, 1, &vertices.handle, &offset);
            device.CmdBindIndexBuffer(command, indices.handle, 0, VK_INDEX_TYPE_UINT32);
            device.CmdPushConstants(command, pipeline.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                    0, sizeof(params.address), &params.address);
            device.CmdDrawIndexed(command, list.Batches()[0].indexCount, 1, 0, 0, 0);
            device.CmdEndRendering(command);
            image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy copy{}; copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; copy.imageExtent = {width, height, 1};
            device.CmdCopyImageToBuffer(command, image.handle, image.layout, pixels.handle, 1, &copy);
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &barrier;
            device.CmdPipelineBarrier2(command, &dep);
            frame.Submit(); frame.Wait();
            auto data = static_cast<const unsigned char *>(pixels.mapped);
            for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x)
            {
                unsigned tx = x / 2, ty = y / 2;
                std::array<unsigned char, 4> expected{static_cast<unsigned char>(tx % 2 * 255),
                    static_cast<unsigned char>(ty % 2 * 255), static_cast<unsigned char>((tx + ty) % 2 * 255), 255};
                if (std::memcmp(data + (y * width + x) * 4, expected.data(), 4))
                    throw std::runtime_error("Batched per-sprite GPU parameter or geometry mismatch");
            }
        }
        if (device.ValidationErrors()) throw std::runtime_error("Vulkan validation reported errors");
        std::printf("PASS: %s: 10000 distinct sprite parameter records, one indexed Vulkan draw, 40000 exact pixel checks\n", device.properties.deviceName);
        return 0;
    }
    catch (const std::exception &error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
}
