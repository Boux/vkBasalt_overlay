#pragma once

#include <cstdint>

#include "clipboard_read.hpp"
#include "wayland_data_control.hpp"

struct ext_data_control_device_v1;
struct ext_data_control_device_v1_listener;
struct ext_data_control_offer_v1;
struct ext_data_control_offer_v1_listener;
struct wl_callback;
struct wl_callback_listener;

namespace vkBasalt
{
    class WaylandClipboardRead : public ClipboardRead
    {
    public:
        WaylandClipboardRead();
        ~WaylandClipboardRead() override;

        WaylandClipboardRead(const WaylandClipboardRead&) = delete;
        WaylandClipboardRead& operator=(const WaylandClipboardRead&) = delete;

        State update() override;

    private:
        static const wl_callback_listener                globalsListener;
        static const ext_data_control_device_v1_listener deviceListener;
        static const ext_data_control_offer_v1_listener  offerListener;

        static void handleGlobalsDone(void* data, wl_callback* callback, uint32_t);
        static void handleDataOffer(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* newOffer);
        static void handleSelection(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* selection);
        static void handlePrimarySelection(void* data, ext_data_control_device_v1* device, ext_data_control_offer_v1* selection);
        static void handleMimeType(void* data, ext_data_control_offer_v1* offer, const char* mimeType);

        void  destroyOffer();
        void  startReceiving();
        State readPipe();

        WaylandDataControl          control;
        wl_callback*                globalsCallback = nullptr;
        ext_data_control_device_v1* device          = nullptr;
        ext_data_control_offer_v1*  offer           = nullptr;
        size_t                      bestTextType;  // Of the offer
        int                         pipe  = -1;    // Where the text arrives
        State                       state = State::Running;
    };
} // namespace vkBasalt
