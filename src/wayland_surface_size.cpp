#include "wayland_surface_size.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include <poll.h>

#include <wayland-client.h>

#include "xdg-output-unstable-v1-client-protocol.h"

namespace vkBasalt
{
    // wl_output 2 adds events that we don't need, zxdg_output_v1 only needs version 1
    constexpr uint32_t OUTPUT_VERSION     = 1;
    constexpr uint32_t XDG_OUTPUT_VERSION = 1;

    // Scaled sizes are rounded
    constexpr double ROUNDING_TOLERANCE = 2.0;

    // Borders and the title bar move the game inside of its surface
    constexpr double BORDER_TOLERANCE    = 10.0;
    constexpr double TITLE_BAR_TOLERANCE = 40.0;

    const wl_registry_listener WaylandSurfaceSize::registryListener = {handleGlobal, [](void*, wl_registry*, uint32_t) {}};

    const wl_output_listener WaylandSurfaceSize::outputListener = {
        .geometry = [](void*, wl_output*, int32_t, int32_t, int32_t, int32_t, int32_t, const char*, const char*, int32_t) {},
        .mode =
            [](void* data, wl_output*, uint32_t flags, int32_t width, int32_t height, int32_t) {
                if (flags & WL_OUTPUT_MODE_CURRENT)
                    ((Output*) data)->mode = {(double) width, (double) height};
            },
    };

    const zxdg_output_v1_listener WaylandSurfaceSize::xdgOutputListener = {
        .logical_position = [](void*, zxdg_output_v1*, int32_t, int32_t) {},
        .logical_size     = [](void* data, zxdg_output_v1*, int32_t width, int32_t height) {
            ((Output*) data)->logical = {(double) width, (double) height};
        },
        .done = [](void*, zxdg_output_v1*) {},
    };

    // The mode isn't rotated but the logical size is, so compare the longest sides
    double WaylandSurfaceSize::Output::getScale() const
    {
        return std::max(mode.width, mode.height) / std::max(logical.width, logical.height);
    }

    WaylandSurfaceSize::WaylandSurfaceSize() : display(wl_display_connect(nullptr))
    {
        if (!display)
            return;

        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registryListener, this);
    }

    WaylandSurfaceSize::~WaylandSurfaceSize()
    {
        if (!display)
            return;

        for (auto& output : outputs)
        {
            if (output->xdgOutput)
                zxdg_output_v1_destroy(output->xdgOutput);
            wl_output_destroy(output->output);
        }
        if (xdgOutputManager)
            zxdg_output_manager_v1_destroy(xdgOutputManager);
        wl_registry_destroy(registry);
        wl_display_disconnect(display);
    }

    void WaylandSurfaceSize::update()
    {
        if (!display)
            return;

        wl_display_dispatch_pending(display);
        wl_display_flush(display);
        if (wl_display_prepare_read(display) != 0)
            return;

        pollfd connection = {wl_display_get_fd(display), POLLIN, 0};
        if (poll(&connection, 1, 0) > 0)
            wl_display_read_events(display);
        else
            wl_display_cancel_read(display);
        wl_display_dispatch_pending(display);
    }

    void WaylandSurfaceSize::addMousePosition(double x, double y)
    {
        furthestPosition = {std::max(furthestPosition.width, x), std::max(furthestPosition.height, y)};
    }

    // Mouse positions can only prove that a size is too small
    bool WaylandSurfaceSize::isPossible(const Size& size) const
    {
        return furthestPosition.width <= size.width + BORDER_TOLERANCE && furthestPosition.height <= size.height + TITLE_BAR_TOLERANCE;
    }

    Size WaylandSurfaceSize::estimate(const Size& pixels)
    {
        if (pixels.width != swapchainSize.width || pixels.height != swapchainSize.height)
            furthestPosition = {};
        swapchainSize = pixels;

        std::vector<Size> fullscreenSizes;
        std::vector<Size> otherSizes = {pixels};
        for (const auto& output : outputs)
        {
            if (!output->mode.width || !output->logical.width)
                continue;

            const Size&  logical      = output->logical;
            const double scale        = output->getScale();
            const bool   isFullscreen = std::abs(logical.width * scale - pixels.width) <= ROUNDING_TOLERANCE
                                      && std::abs(logical.height * scale - pixels.height) <= ROUNDING_TOLERANCE;
            if (isFullscreen)
                fullscreenSizes.push_back(logical);
            otherSizes.push_back({pixels.width / scale, pixels.height / scale});
            otherSizes.push_back(logical);  // fullscreen with a lower resolution than the screen
        }

        std::sort(otherSizes.begin(), otherSizes.end(), [](const Size& a, const Size& b) { return a.width < b.width; });

        std::vector<Size> sizes = fullscreenSizes;
        sizes.insert(sizes.end(), otherSizes.begin(), otherSizes.end());
        const auto size = std::find_if(sizes.begin(), sizes.end(), [this](const Size& size) { return isPossible(size); });
        return size == sizes.end() ? sizes.back() : *size;
    }

    void WaylandSurfaceSize::createXdgOutput(Output& output)
    {
        output.xdgOutput = zxdg_output_manager_v1_get_xdg_output(xdgOutputManager, output.output);
        zxdg_output_v1_add_listener(output.xdgOutput, &xdgOutputListener, &output);
    }

    void WaylandSurfaceSize::handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
    {
        auto*                  self = (WaylandSurfaceSize*) data;
        const std::string_view interfaceName(interface);
        if (interfaceName == zxdg_output_manager_v1_interface.name)
        {
            self->xdgOutputManager =
                (zxdg_output_manager_v1*) wl_registry_bind(registry, name, &zxdg_output_manager_v1_interface, XDG_OUTPUT_VERSION);
            for (auto& output : self->outputs)
                self->createXdgOutput(*output);
        }

        if (interfaceName != wl_output_interface.name)
            return;

        Output& output = *self->outputs.emplace_back(std::make_unique<Output>());
        output.output  = (wl_output*) wl_registry_bind(registry, name, &wl_output_interface, OUTPUT_VERSION);
        wl_output_add_listener(output.output, &outputListener, &output);
        if (self->xdgOutputManager)
            self->createXdgOutput(output);
    }
} // namespace vkBasalt
