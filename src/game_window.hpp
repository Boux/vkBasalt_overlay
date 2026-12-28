#pragma once

#include <cstdint>

struct VkXcbSurfaceCreateInfoKHR;
struct VkXlibSurfaceCreateInfoKHR;

namespace vkBasalt
{
    // The X11 window that the surface is created for
    uint32_t getSurfaceWindow(const VkXcbSurfaceCreateInfoKHR* pCreateInfo);
    uint32_t getSurfaceWindow(const VkXlibSurfaceCreateInfoKHR* pCreateInfo);

    // gameWindow is the window that the swapchain presents to, 0 if unknown.
    // Returns 0 if the game isn't focused, otherwise the window that mouse positions should be relative to.
    uint32_t getFocusedGameWindow(uint32_t gameWindow);
} // namespace vkBasalt
