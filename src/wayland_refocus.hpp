#pragma once

#include <cstdint>
#include <memory>

#include "wayland_invisible_surface.hpp"

struct wl_callback;
struct wl_callback_listener;
struct wl_display;
struct wl_registry_listener;
struct zwlr_layer_shell_v1;
struct zwlr_layer_surface_v1;
struct zwlr_layer_surface_v1_listener;

namespace vkBasalt
{
    // Compositors only check which surface is under the mouse when it moves, and it can't move while the game has locked
    // the cursor. Clicks then keep going to the old surface. KWin also needs a change of the window under the mouse.
    //
    // This makes them check again by covering the screen with an invisible surface. The requests to show and to remove
    // it are sent together, so it can't stay there if the game freezes or crashes.
    // Does nothing if the compositor doesn't support the layer shell, like GNOME.
    class WaylandRefocus
    {
    public:
        // ownDisplay must not be the game's connection, and can be nullptr
        explicit WaylandRefocus(wl_display* ownDisplay);
        ~WaylandRefocus();

        WaylandRefocus(const WaylandRefocus&) = delete;
        WaylandRefocus& operator=(const WaylandRefocus&) = delete;

        void start();

        // Call every frame while it's pending
        void update();
        bool isPending() const { return isRequested || layerSurface; }

    private:
        static const wl_registry_listener           registryListener;
        static const wl_callback_listener           globalsListener;
        static const zwlr_layer_surface_v1_listener layerSurfaceListener;

        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
        static void handleAllGlobals(void* data, wl_callback* callback, uint32_t);
        static void handleConfigure(void* data, zwlr_layer_surface_v1* layerSurface, uint32_t serial, uint32_t width, uint32_t height);
        static void handleClosed(void* data, zwlr_layer_surface_v1* layerSurface);

        void removeSurface();

        wl_display*             display;
        wl_registry*            registry        = nullptr;
        wl_callback*            globalsCallback = nullptr;  // nullptr when all globals are known
        InvisibleSurfaceGlobals globals;
        zwlr_layer_shell_v1*    layerShell  = nullptr;
        bool                    isRequested = false;

        std::unique_ptr<WaylandInvisibleSurface> surface;
        zwlr_layer_surface_v1*                   layerSurface = nullptr;
    };
} // namespace vkBasalt
