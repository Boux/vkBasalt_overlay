#include "wayland_invisible_surface.hpp"

#include "wayland_surface_size.hpp"

#include <algorithm>
#include <cmath>

#include <wayland-client.h>

#include "single-pixel-buffer-v1-client-protocol.h"
#include "viewporter-client-protocol.h"

namespace vkBasalt
{
    constexpr uint32_t GLOBALS_VERSION = 1;

    void InvisibleSurfaceGlobals::bind(wl_registry* registry, uint32_t name, std::string_view interfaceName)
    {
        if (interfaceName == wl_compositor_interface.name)
            compositor = (wl_compositor*) wl_registry_bind(registry, name, &wl_compositor_interface, GLOBALS_VERSION);
        if (interfaceName == wp_viewporter_interface.name)
            viewporter = (wp_viewporter*) wl_registry_bind(registry, name, &wp_viewporter_interface, GLOBALS_VERSION);
        if (interfaceName == wp_single_pixel_buffer_manager_v1_interface.name)
            bufferManager = (wp_single_pixel_buffer_manager_v1*) wl_registry_bind(
                registry, name, &wp_single_pixel_buffer_manager_v1_interface, GLOBALS_VERSION);
    }

    void InvisibleSurfaceGlobals::destroy()
    {
        if (compositor)
            wl_compositor_destroy(compositor);
        if (viewporter)
            wp_viewporter_destroy(viewporter);
        if (bufferManager)
            wp_single_pixel_buffer_manager_v1_destroy(bufferManager);
        *this = InvisibleSurfaceGlobals();
    }

    WaylandInvisibleSurface::WaylandInvisibleSurface(const InvisibleSurfaceGlobals& globals)
        : surface(wl_compositor_create_surface(globals.compositor)),
          viewport(wp_viewporter_get_viewport(globals.viewporter, surface)),
          buffer(wp_single_pixel_buffer_manager_v1_create_u32_rgba_buffer(globals.bufferManager, 0, 0, 0, 0))
    {
    }

    WaylandInvisibleSurface::~WaylandInvisibleSurface()
    {
        wp_viewport_destroy(viewport);
        wl_surface_destroy(surface);
        wl_buffer_destroy(buffer);
    }

    void WaylandInvisibleSurface::setSize(const Size& size)
    {
        // A size of 0 is a protocol error
        const int32_t newWidth  = std::max(1l, std::lround(size.width));
        const int32_t newHeight = std::max(1l, std::lround(size.height));
        if (newWidth == width && newHeight == height)
            return;

        width  = newWidth;
        height = newHeight;
        wp_viewport_set_destination(viewport, width, height);
        wl_surface_attach(surface, buffer, 0, 0);
        wl_surface_damage(surface, 0, 0, width, height);
        wl_surface_commit(surface);
    }
} // namespace vkBasalt
