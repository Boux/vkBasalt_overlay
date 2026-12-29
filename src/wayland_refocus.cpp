#include "wayland_refocus.hpp"

#include "wayland_surface_size.hpp"

#include <wayland-client.h>

// The generated header has a parameter called namespace
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace

namespace vkBasalt
{
    constexpr uint32_t LAYER_SHELL_VERSION = 1;
    constexpr uint32_t ALL_EDGES           = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM
                                 | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
    constexpr int32_t COVER_PANELS = -1;

    const wl_registry_listener           WaylandRefocus::registryListener     = {handleGlobal, [](void*, wl_registry*, uint32_t) {}};
    const wl_callback_listener           WaylandRefocus::globalsListener      = {handleAllGlobals};
    const zwlr_layer_surface_v1_listener WaylandRefocus::layerSurfaceListener = {handleConfigure, handleClosed};

    WaylandRefocus::WaylandRefocus(wl_display* ownDisplay) : display(ownDisplay)
    {
        if (!display)
            return;

        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registryListener, this);
        globalsCallback = wl_display_sync(display);
        wl_callback_add_listener(globalsCallback, &globalsListener, this);
    }

    WaylandRefocus::~WaylandRefocus()
    {
        if (!display)
            return;

        removeSurface();
        globals.destroy();
        if (layerShell)
            zwlr_layer_shell_v1_destroy(layerShell);
        if (globalsCallback)
            wl_callback_destroy(globalsCallback);
        wl_registry_destroy(registry);
    }

    void WaylandRefocus::start()
    {
        isRequested = display != nullptr;
    }

    void WaylandRefocus::update()
    {
        if (!isRequested || globalsCallback || layerSurface)
            return;

        isRequested = false;
        if (!layerShell || !globals.isComplete())
            return;

        // Without an output the compositor picks the screen of the focused window
        surface      = std::make_unique<WaylandInvisibleSurface>(globals);
        layerSurface = zwlr_layer_shell_v1_get_layer_surface(
            layerShell, surface->get(), nullptr, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "vkbasalt-refocus");
        zwlr_layer_surface_v1_add_listener(layerSurface, &layerSurfaceListener, this);
        zwlr_layer_surface_v1_set_anchor(layerSurface, ALL_EDGES);
        zwlr_layer_surface_v1_set_exclusive_zone(layerSurface, COVER_PANELS);
        wl_surface_commit(surface->get());
    }

    void WaylandRefocus::removeSurface()
    {
        if (!layerSurface)
            return;

        zwlr_layer_surface_v1_destroy(layerSurface);
        layerSurface = nullptr;
        surface.reset();
    }

    void WaylandRefocus::handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
    {
        auto*                  self = (WaylandRefocus*) data;
        const std::string_view interfaceName(interface);
        self->globals.bind(registry, name, interfaceName);
        if (interfaceName == zwlr_layer_shell_v1_interface.name)
            self->layerShell =
                (zwlr_layer_shell_v1*) wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, LAYER_SHELL_VERSION);
    }

    void WaylandRefocus::handleAllGlobals(void* data, wl_callback* callback, uint32_t)
    {
        ((WaylandRefocus*) data)->globalsCallback = nullptr;
        wl_callback_destroy(callback);
    }

    void WaylandRefocus::handleConfigure(void* data, zwlr_layer_surface_v1* layerSurface, uint32_t serial, uint32_t width, uint32_t height)
    {
        auto* self = (WaylandRefocus*) data;
        zwlr_layer_surface_v1_ack_configure(layerSurface, serial);

        // Nothing may flush the connection between these two, otherwise a freeze could leave the screen covered
        self->surface->setSize({(double) width, (double) height});
        self->removeSurface();
    }

    void WaylandRefocus::handleClosed(void* data, zwlr_layer_surface_v1*)
    {
        ((WaylandRefocus*) data)->removeSurface();
    }
} // namespace vkBasalt
