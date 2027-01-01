#pragma once

#include <cstdint>

#include "wayland_own_display.hpp"

struct ext_data_control_manager_v1;
struct wl_registry;
struct wl_registry_listener;
struct wl_seat;

namespace vkBasalt
{
    // What we need from the compositor for the clipboard.
    // Never use wl_data_device for this. It only works on the game's connection,
    // and on GNOME a second one there takes the clipboard away from the game.
    class WaylandDataControl
    {
    public:
        WaylandDataControl();
        ~WaylandDataControl();

        WaylandDataControl(const WaylandDataControl&) = delete;
        WaylandDataControl& operator=(const WaylandDataControl&) = delete;

        WaylandOwnDisplay            ownDisplay;
        wl_seat*                     seat    = nullptr; // These two arrive with the first events
        ext_data_control_manager_v1* manager = nullptr; // Not on GNOME

    private:
        static const wl_registry_listener registryListener;
        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);

        wl_registry* registry = nullptr;
    };
} // namespace vkBasalt
