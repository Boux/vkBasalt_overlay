#include "wayland_input_cover.hpp"

#include <utility>

#include <wayland-client.h>

namespace vkBasalt
{
    const wl_callback_listener WaylandInputCover::frameListener = {handleFrame};

    WaylandInputCover::WaylandInputCover(const InvisibleSurfaceGlobals& globals, wl_subcompositor* subcompositor, wl_surface* gameSurface)
        : surface(globals),
          subsurface(wl_subcompositor_get_subsurface(subcompositor, surface.get(), gameSurface)),
          frameCallback(wl_surface_frame(surface.get()))
    {
        wl_subsurface_set_desync(subsurface);
        wl_callback_add_listener(frameCallback, &frameListener, this);
    }

    WaylandInputCover::~WaylandInputCover()
    {
        if (frameCallback)
            wl_callback_destroy(frameCallback);
        wl_subsurface_destroy(subsurface);
    }

    bool WaylandInputCover::takeShown()
    {
        return std::exchange(wasShown, false);
    }

    void WaylandInputCover::handleFrame(void* data, wl_callback* callback, uint32_t)
    {
        auto* self          = (WaylandInputCover*) data;
        self->wasShown      = true;
        self->frameCallback = nullptr;
        wl_callback_destroy(callback);
    }
} // namespace vkBasalt
