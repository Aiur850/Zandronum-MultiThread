#include "vk_device.h"
#include "vk_frame_handoff.h"
#include <future>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>

int main(int argc, char **argv)
{
    try
    {
        zanvk::VulkanDevice::Options options;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--validation") == 0) options.validation = true;
            else if (std::strcmp(argv[i], "--adapter") == 0 && i + 1 < argc) options.adapter = argv[++i];
            else throw std::invalid_argument("Usage: vulkan-device-check [--validation] [--adapter substring]");
        }
        zanvk::VulkanDevice device(options);
        std::printf("device=%s api=%u.%u.%u\n", device.properties.deviceName,
                    VK_API_VERSION_MAJOR(device.properties.apiVersion), VK_API_VERSION_MINOR(device.properties.apiVersion),
                    VK_API_VERSION_PATCH(device.properties.apiVersion));
        bool rejected = false;
        std::thread wrongThread([&] { try { device.RequireOwner(); } catch (const std::logic_error &) { rejected = true; } });
        wrongThread.join();
        if (!rejected) throw std::runtime_error("Cross-thread access was not rejected");
        {
            struct Packet
            {
                zanvk::VulkanDevice &device;
                std::promise<void> started, resume;
                bool complete = false;
            } packet{device};
            zanvk::FrameHandoff handoff(device);
            auto started = packet.started.get_future();
            if (!handoff.Start(&packet, [](void *ptr) {
                auto &p = *static_cast<Packet *>(ptr);
                p.device.RequireOwner();
                if (!zanvk::FrameHandoff::OnWorker()) throw std::runtime_error("Wrong recorder");
                p.started.set_value();
                if (p.resume.get_future().wait_for(std::chrono::seconds(5)) != std::future_status::ready)
                    throw std::runtime_error("Frontend did not overlap recording");
                p.complete = true;
            })) throw std::runtime_error("No recording worker");
            auto concurrent = started.wait_for(std::chrono::seconds(5));
            rejected = false;
            std::thread intruder([&] { try { handoff.Acquire(); } catch (const std::logic_error &) { rejected = true; } });
            intruder.join();
            packet.resume.set_value();
            handoff.Acquire();
            device.RequireOwner();
            if (!rejected || !packet.complete || concurrent != std::future_status::ready)
                throw std::runtime_error("Frame handoff failed");
            // Acquire must interrupt an optional wait even when the worker
            // has not reached its wait yet. Reuse the event on a second run.
            for (int i=0;i<2;++i)
            {
                if (!handoff.Start(&handoff, [](void *ptr) {
                    if (static_cast<zanvk::FrameHandoff *>(ptr)->IdleFor(2000))
                        throw std::runtime_error("Missed frame cancellation");
                }, true)) throw std::runtime_error("No recording worker");
                handoff.Acquire();
            }
            if (!handoff.Start(nullptr, [](void *) { throw std::runtime_error("expected worker exception"); }))
                throw std::runtime_error("No recording worker");
            bool caught = false;
            try { handoff.Acquire(); }
            catch (const std::runtime_error &e) { caught = !std::strcmp(e.what(), "expected worker exception"); }
            device.RequireOwner();
            if (!caught || !handoff.Failed()) throw std::runtime_error("Lost worker failure");
        }
        {
            constexpr uint32_t width = 31, height = 19;
            zanvk::Image image(device, width, height, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
            zanvk::Buffer result(device, width * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            zanvk::Buffer address(device, 256, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!address.address) throw std::runtime_error("Buffer device address is zero");
            zanvk::CommandFrame frame(device);
            for (unsigned iteration = 0; iteration < 12; ++iteration)
            {
                auto command = frame.Begin();
                image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              iteration ? VK_PIPELINE_STAGE_2_COPY_BIT : VK_PIPELINE_STAGE_2_NONE,
                              iteration ? VK_ACCESS_2_TRANSFER_READ_BIT : 0,
                              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
                VkClearColorValue color{{iteration % 2 ? 0.f : 1.f, iteration % 2 ? 1.f : 0.f, 0.f, 1.f}};
                VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                device.CmdClearColorImage(command, image.handle, image.layout, &color, 1, &range);
                image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
                VkBufferImageCopy copy{};
                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                copy.imageExtent = {width, height, 1};
                device.CmdCopyImageToBuffer(command, image.handle, image.layout, result.handle, 1, &copy);
                VkMemoryBarrier2 host{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
                host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &host;
                device.CmdPipelineBarrier2(command, &dep);
                frame.Submit();
                frame.Wait();
                auto pixels = static_cast<const unsigned char *>(result.mapped);
                for (unsigned pixel = 0; pixel < width * height; ++pixel)
                {
                    unsigned char expected[4] = {static_cast<unsigned char>(iteration % 2 ? 0 : 255),
                                                 static_cast<unsigned char>(iteration % 2 ? 255 : 0), 0, 255};
                    if (std::memcmp(pixels + pixel * 4, expected, 4)) throw std::runtime_error("GPU readback pixel mismatch");
                }
            }
        }
        device.WaitIdle();
        if (device.ValidationErrors()) throw std::runtime_error("Vulkan validation reported errors");
        std::puts("PASS: 7068 exact pixel checks, frame reuse, device address, thread ownership and resource cleanup");
        return 0;
    }
    catch (const std::exception &error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
}
