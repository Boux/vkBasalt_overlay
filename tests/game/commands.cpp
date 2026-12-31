#include "commands.hpp"

Commands::Commands(const Gpu& gpu)
    : gpu(gpu),
      pool(gpu.device, vk::CommandPoolCreateInfo{.queueFamilyIndex = gpu.queueFamily}),
      available(gpu.device, vk::SemaphoreCreateInfo{}),
      done(gpu.device, vk::FenceCreateInfo{.flags = vk::FenceCreateFlagBits::eSignaled})
{
}

void Commands::begin()
{
    (void) gpu.device.waitForFences(*done, true, UINT64_MAX);
    gpu.device.resetFences(*done);
    buffers.clear();
    jobs.clear();
    pool.reset();
    addBuffer();
}

void Commands::allocate(std::vector<vk::raii::CommandBuffer>& target, vk::CommandBufferLevel level) const
{
    auto allocated = vk::raii::CommandBuffers(gpu.device, {.commandPool = pool, .level = level, .commandBufferCount = 1});
    target.push_back(std::move(allocated.front()));
}

void Commands::addBuffer()
{
    allocate(buffers, vk::CommandBufferLevel::ePrimary);
    buffers.back().begin({.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
}

void Commands::beginJob(const vk::CommandBufferInheritanceInfo& pass)
{
    using enum vk::CommandBufferUsageFlagBits;
    allocate(jobs, vk::CommandBufferLevel::eSecondary);
    jobs.back().begin({.flags = eOneTimeSubmit | eRenderPassContinue, .pInheritanceInfo = &pass});
    isInJob = true;
}

void Commands::endJob()
{
    isInJob = false;
    jobs.back().end();
    buffers.back().executeCommands(*jobs.back());
}

void Commands::startNext()
{
    submit(nullptr, nullptr);
    addBuffer();
}

void Commands::finish(vk::Semaphore finished)
{
    submit(finished, done);
}

void Commands::submit(vk::Semaphore finished, vk::Fence fence)
{
    buffers.back().end();

    const bool                        isFirst = buffers.size() == 1;
    const vk::SemaphoreSubmitInfo     wait    = {.semaphore = available, .stageMask = vk::PipelineStageFlagBits2::eAllCommands};
    const vk::SemaphoreSubmitInfo     signal  = {.semaphore = finished, .stageMask = vk::PipelineStageFlagBits2::eAllCommands};
    const vk::CommandBufferSubmitInfo buffer  = {.commandBuffer = buffers.back()};
    gpu.queue.submit2(vk::SubmitInfo2{.waitSemaphoreInfoCount   = isFirst ? 1u : 0u,
                                      .pWaitSemaphoreInfos      = &wait,
                                      .commandBufferInfoCount   = 1,
                                      .pCommandBufferInfos      = &buffer,
                                      .signalSemaphoreInfoCount = finished ? 1u : 0u,
                                      .pSignalSemaphoreInfos    = &signal},
                      fence);
}

void Commands::setLayout(vk::Image image, vk::ImageLayout oldLayout, vk::ImageLayout newLayout, vk::ImageAspectFlags aspect)
{
    const vk::ImageMemoryBarrier2 barrier = {.srcStageMask        = vk::PipelineStageFlagBits2::eAllCommands,
                                             .srcAccessMask       = vk::AccessFlagBits2::eMemoryWrite,
                                             .dstStageMask        = vk::PipelineStageFlagBits2::eAllCommands,
                                             .dstAccessMask       = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite,
                                             .oldLayout           = oldLayout,
                                             .newLayout           = newLayout,
                                             .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
                                             .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
                                             .image               = image,
                                             .subresourceRange    = {aspect, 0, 1, 0, 1}};
    buffers.back().pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}
