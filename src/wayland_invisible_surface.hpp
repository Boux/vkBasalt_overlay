#pragma once

#include <cstdint>
#include <string_view>

struct wl_buffer;
struct wl_compositor;
struct wl_registry;
struct wl_surface;
struct wp_single_pixel_buffer_manager_v1;
struct wp_viewport;
struct wp_viewporter;

namespace vkBasalt
{
    struct Size;

    // What a connection needs to create invisible surfaces
    struct InvisibleSurfaceGlobals
    {
        wl_compositor*                     compositor    = nullptr;
        wp_viewporter*                     viewporter    = nullptr;
        wp_single_pixel_buffer_manager_v1* bufferManager = nullptr;

        // Call for every global of the registry
        void bind(wl_registry* registry, uint32_t name, std::string_view interfaceName);
        void destroy();
        bool isComplete() const { return compositor && viewporter && bufferManager; }
    };

    // A transparent surface that receives mouse input. It needs a role before it gets a size.
    class WaylandInvisibleSurface
    {
    public:
        explicit WaylandInvisibleSurface(const InvisibleSurfaceGlobals& globals);
        ~WaylandInvisibleSurface();

        WaylandInvisibleSurface(const WaylandInvisibleSurface&) = delete;
        WaylandInvisibleSurface& operator=(const WaylandInvisibleSurface&) = delete;

        wl_surface* get() const { return surface; }

        // Shows the surface the first time
        void setSize(const Size& size);

    private:
        wl_surface*  surface;
        wp_viewport* viewport;
        wl_buffer*   buffer;
        int32_t      width  = 0;
        int32_t      height = 0;
    };
} // namespace vkBasalt
