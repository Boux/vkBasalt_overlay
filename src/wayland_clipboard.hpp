#pragma once

#include <cstdint>

#include "clipboard_read.hpp"
#include "wayland_own_display.hpp"

struct ext_data_control_device_v1;
struct ext_data_control_device_v1_listener;
struct ext_data_control_manager_v1;
struct ext_data_control_offer_v1;
struct ext_data_control_offer_v1_listener;
struct wl_callback;
struct wl_callback_listener;
struct wl_registry;
struct wl_registry_listener;
struct wl_seat;

namespace vkBasalt
{
    // Never use wl_data_device for this. It only works on the game's connection,
    // and on GNOME a second one there takes the clipboard away from the game.
    class WaylandClipboardRead : public ClipboardRead
    {
    public:
        WaylandClipboardRead();
        ~WaylandClipboardRead() override;

        WaylandClipboardRead(const WaylandClipboardRead&) = delete;
        WaylandClipboardRead& operator=(const WaylandClipboardRead&) = delete;

        State update() override;

    private:
        static const wl_registry_listener                registryListener;
        static const wl_callback_listener                globalsListener;
        static const ext_data_control_device_v1_listener deviceListener;
        static const ext_data_control_offer_v1_listener  offerListener;

        static void handleGlobal(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
        static void handleGlobalsDone(void* data, wl_callback* callback, uint32_t);
        static void handleDataOffer(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* newOffer);
        static void handleSelection(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* selection);
        static void handlePrimarySelection(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* selection);
        static void handleMimeType(void* data, ext_data_control_offer_v1* offer, const char* mimeType);

        void  destroyOffer();
        void  startReceiving();
        State readPipe();

        WaylandOwnDisplay            ownDisplay;
        wl_registry*                 registry        = nullptr;
        wl_callback*                 globalsCallback = nullptr;
        wl_seat*                     seat            = nullptr;
        ext_data_control_manager_v1* manager         = nullptr;
        ext_data_control_device_v1*  device          = nullptr;
        ext_data_control_offer_v1*   offer           = nullptr;
        size_t                       bestTextType;  // Of the offer
        int                          pipe  = -1;    // Where the text arrives
        State                        state = State::Running;
    };
} // namespace vkBasalt
