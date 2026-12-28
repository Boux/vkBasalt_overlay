#pragma once

#include <cstdint>
#include <memory>
#include <vector>

struct wl_display;
struct wl_output;
struct wl_output_listener;
struct wl_registry;
struct wl_registry_listener;
struct zxdg_output_manager_v1;
struct zxdg_output_v1;
struct zxdg_output_v1_listener;

namespace vkBasalt
{
    struct Size
    {
        double width  = 0.0;
        double height = 0.0;
    };

    // Mouse positions are relative to the size of the game's surface on the screen, but Wayland doesn't tell which size
    // that is. This estimates it from the screens, the swapchain and the mouse positions so far.
    //
    // The screens come from our own connection, never the game's: compositors report the screen of a surface with every
    // wl_output of the client, and GLFW 3.3 crashes on one that it didn't create.
    class WaylandSurfaceSize
    {
    public:
        WaylandSurfaceSize();
        ~WaylandSurfaceSize();

        WaylandSurfaceSize(const WaylandSurfaceSize&) = delete;
        WaylandSurfaceSize& operator=(const WaylandSurfaceSize&) = delete;

        // Call every frame, never waits for the compositor
        void update();

        void addMousePosition(double x, double y);
        Size estimate(const Size& swapchainSize);

    private:
        struct Output
        {
            wl_output*      output    = nullptr;
            zxdg_output_v1* xdgOutput = nullptr;
            Size            mode;     // in pixels, not rotated
            Size            logical;  // after scaling and rotation, 0 if unknown

            double getScale() const;
        };

        static const wl_registry_listener    registryListener;
        static const wl_output_listener      outputListener;
        static const zxdg_output_v1_listener xdgOutputListener;

        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);

        void createXdgOutput(Output& output);
        bool isPossible(const Size& size) const;

        wl_display*                          display;
        wl_registry*                         registry         = nullptr;
        zxdg_output_manager_v1*              xdgOutputManager = nullptr;
        std::vector<std::unique_ptr<Output>> outputs;

        Size swapchainSize;
        Size furthestPosition;  // of the mouse, since the swapchain has this size
    };
} // namespace vkBasalt
