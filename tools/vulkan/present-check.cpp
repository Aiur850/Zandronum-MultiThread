#include "vk_swapchain.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>

int main(int argc, char **argv)
{
    HWND window = nullptr;
    try
    {
        zanvk::VulkanDevice::Options options;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--validation") == 0) options.validation = true;
            else if (std::strcmp(argv[i], "--adapter") == 0 && i + 1 < argc) options.adapter = argv[++i];
            else throw std::invalid_argument("Usage: vulkan-present-check [--validation] [--adapter substring]");
        }
        // Hidden test window: exercise real WSI without stealing game focus.
        window = CreateWindowExW(0, L"STATIC", L"Zandronum Vulkan presentation check", WS_OVERLAPPEDWINDOW,
                                 0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) throw std::runtime_error("Cannot create Vulkan test window");
        options.window = window;
        {
            zanvk::VulkanDevice device(options);
            {
                zanvk::Image image(device, 64, 64, VK_FORMAT_R8G8B8A8_UNORM,
                                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
                zanvk::Swapchain swapchain(device, window, false);
                for (unsigned i = 0; i < 24; ++i)
                {
                    if (i == 8) SetWindowPos(window, nullptr, 0, 0, 640, 480, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOZORDER);
                    if (i == 16) swapchain.SetVSync(true);
                    auto command = swapchain.Begin();
                    if (!command) throw std::runtime_error("Hidden non-minimized test surface has no extent");
                    image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  i ? VK_PIPELINE_STAGE_2_BLIT_BIT : VK_PIPELINE_STAGE_2_NONE,
                                  i ? VK_ACCESS_2_TRANSFER_READ_BIT : 0,
                                  VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
                    VkClearColorValue color{{float(i % 2), 0.f, 1.f, 1.f}};
                    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    device.CmdClearColorImage(command, image.handle, image.layout, &color, 1, &range);
                    image.Barrier(command, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                  VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                  VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
                    swapchain.Present(image);
                    MSG message{};
                    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
                }
                device.WaitIdle(); // Source image must outlive submitted reads.
            }
            if (device.ValidationErrors()) throw std::runtime_error("Vulkan validation reported errors");
            std::printf("PASS: %s: 24 native presentations, two frames in flight, resize and vsync recreation\n", device.properties.deviceName);
        }
        DestroyWindow(window);
        return 0;
    }
    catch (const std::exception &error)
    {
        if (window) DestroyWindow(window);
        std::fprintf(stderr, "%s\n", error.what()); return 1;
    }
}
