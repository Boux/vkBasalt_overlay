#include "scene.hpp"

#include <array>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

namespace
{
    constexpr vk::Extent2D SIZE         = {1280, 720};
    constexpr vk::Extent2D RESIZED_SIZE = {1024, 576};

    // The effects only come back when the swapchain stays the same for a while
    constexpr auto PAUSE_AFTER_REPLACING = std::chrono::milliseconds(300);

    void run(const Options& options)
    {
        const Gpu gpu;
        Swapchain swapchain(gpu, options.format, SIZE);
        auto      scene          = std::make_unique<Scene>(gpu, options, swapchain);
        auto      framesInFlight = std::array{Commands(gpu), Commands(gpu)};

        for (uint32_t frame = 1; frame <= options.frames; frame++)
        {
            if (frame == options.newSwapchain || frame == options.resize)
            {
                swapchain.replace(frame == options.resize ? RESIZED_SIZE : swapchain.extent);
                scene = std::make_unique<Scene>(gpu, options, swapchain);
                std::this_thread::sleep_for(PAUSE_AFTER_REPLACING);
            }

            Commands& commands = framesInFlight[frame % framesInFlight.size()];
            commands.begin();
            const uint32_t index = swapchain.acquire(commands.getAvailable());
            scene->draw(commands, index, frame);
            commands.finish(swapchain.getFinished(index));
            swapchain.present(index);
        }
        gpu.device.waitIdle();
    }
} // namespace

int main(int argc, char** argv)
{
    try
    {
        run(Options::read(argc, argv));
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
