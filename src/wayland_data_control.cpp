#include "wayland_data_control.hpp"

#include <string_view>

#include <wayland-client.h>

#include "ext-data-control-v1-client-protocol.h"

namespace vkBasalt
{
    constexpr uint32_t MANAGER_VERSION = 1;
    constexpr uint32_t SEAT_VERSION    = 1;

    const wl_registry_listener WaylandDataControl::registryListener = {handleGlobal, [](void*, wl_registry*, uint32_t) {}};

    WaylandDataControl::WaylandDataControl()
    {
        if (!ownDisplay.get())
            return;

        registry = wl_display_get_registry(ownDisplay.get());
        wl_registry_add_listener(registry, &registryListener, this);
    }

    WaylandDataControl::~WaylandDataControl()
    {
        if (manager)
            ext_data_control_manager_v1_destroy(manager);
        if (seat)
            wl_seat_destroy(seat);
        if (registry)
            wl_registry_destroy(registry);
    }

    void WaylandDataControl::handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t)
    {
        auto*                  self = (WaylandDataControl*) data;
        const std::string_view interfaceName(interface);
        if (interfaceName == ext_data_control_manager_v1_interface.name)
            self->manager =
                (ext_data_control_manager_v1*) wl_registry_bind(registry, name, &ext_data_control_manager_v1_interface, MANAGER_VERSION);
        if (interfaceName == wl_seat_interface.name && !self->seat)
            self->seat = (wl_seat*) wl_registry_bind(registry, name, &wl_seat_interface, SEAT_VERSION);
    }
} // namespace vkBasalt
