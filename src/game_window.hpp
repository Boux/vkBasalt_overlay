#pragma once

#include <cstdint>
#include <memory>

struct VkWaylandSurfaceCreateInfoKHR;
struct VkXcbSurfaceCreateInfoKHR;
struct VkXlibSurfaceCreateInfoKHR;

namespace vkBasalt
{
    class WaylandConnection;

    // What a swapchain presents to
    struct GameWindow
    {
        uint32_t                           x11Window = 0;  // 0 if unknown
        std::shared_ptr<WaylandConnection> wayland;        // nullptr on X11
    };

    // The window that the surface is created for
    GameWindow getGameWindow(const VkXcbSurfaceCreateInfoKHR* pCreateInfo);
    GameWindow getGameWindow(const VkXlibSurfaceCreateInfoKHR* pCreateInfo);
    GameWindow getGameWindow(const VkWaylandSurfaceCreateInfoKHR* pCreateInfo);

    // Whether the input comes from Wayland, otherwise it comes from X11
    bool usesWaylandInput(const GameWindow& gameWindow);

    bool isGameFocused(const GameWindow& gameWindow);

    // Returns 0 if the game isn't focused or uses Wayland, otherwise the window that mouse positions should be relative to
    uint32_t getFocusedX11Window(const GameWindow& gameWindow);
} // namespace vkBasalt
