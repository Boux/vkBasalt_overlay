#pragma once

#include "gpu.hpp"

#include <vector>

// The command buffers of one frame. Games like those on DXVK use several, and can start a new one anywhere.
class Commands
{
public:
    explicit Commands(const Gpu& gpu);

    void begin();
    void startNext();  // Submits what was recorded so far
    void finish(vk::Semaphore finished);

    // Everything in between is recorded in a secondary command buffer
    void beginJob(const vk::CommandBufferInheritanceInfo& pass);
    void endJob();

    vk::Semaphore                  getAvailable() const { return available; }
    const vk::raii::CommandBuffer& operator*() const { return isInJob ? jobs.back() : buffers.back(); }
    const vk::raii::CommandBuffer* operator->() const { return &**this; }

    void setLayout(vk::Image            image,
                   vk::ImageLayout      oldLayout,
                   vk::ImageLayout      newLayout,
                   vk::ImageAspectFlags aspect = vk::ImageAspectFlagBits::eColor);

private:
    void addBuffer();
    void allocate(std::vector<vk::raii::CommandBuffer>& target, vk::CommandBufferLevel level) const;
    void submit(vk::Semaphore finished, vk::Fence fence);

    const Gpu&                           gpu;
    vk::raii::CommandPool                pool;
    vk::raii::Semaphore                  available;
    vk::raii::Fence                      done;
    std::vector<vk::raii::CommandBuffer> buffers;
    std::vector<vk::raii::CommandBuffer> jobs;
    bool                                 isInJob = false;
};
