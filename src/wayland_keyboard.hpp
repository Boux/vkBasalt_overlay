#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <vector>

#include "keyboard_input.hpp"

struct wl_array;
struct wl_keyboard;
struct wl_keyboard_listener;
struct wl_seat;
struct wl_surface;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

namespace vkBasalt
{
    // Wayland only sends key events while one of the game's surfaces is focused
    class WaylandKeyboard
    {
    public:
        explicit WaylandKeyboard(wl_seat* seat);
        ~WaylandKeyboard();

        WaylandKeyboard(const WaylandKeyboard&) = delete;
        WaylandKeyboard& operator=(const WaylandKeyboard&) = delete;

        // Call before the events of a new frame are dispatched
        void beginFrame();

        bool isFocused() const { return focused; }
        bool isKeyPressed(uint32_t keySym) const;

        // The key presses of this frame
        const KeyboardState& getState() const { return frameState; }

    private:
        struct XkbDeleter
        {
            void operator()(xkb_context* context) const;
            void operator()(xkb_keymap* keymap) const;
            void operator()(xkb_state* state) const;
        };

        static const wl_keyboard_listener listener;

        static void handleKeymap(void* data, wl_keyboard* keyboard, uint32_t format, int32_t fd, uint32_t size);
        static void handleEnter(void* data, wl_keyboard* keyboard, uint32_t serial, wl_surface* surface, wl_array* keys);
        static void handleLeave(void* data, wl_keyboard* keyboard, uint32_t serial, wl_surface* surface);
        static void handleKey(void* data, wl_keyboard* keyboard, uint32_t serial, uint32_t time, uint32_t key, uint32_t state);
        static void handleModifiers(
            void* data, wl_keyboard* keyboard, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t layout);
        static void handleRepeatInfo(void* data, wl_keyboard* keyboard, int32_t rate, int32_t delay);

        void loadKeymap(int fd, uint32_t size);
        void recordKeyPress(uint32_t keycode);

        wl_keyboard*                             keyboard;
        std::unique_ptr<xkb_context, XkbDeleter> context;
        std::unique_ptr<xkb_keymap, XkbDeleter>  keymap;
        std::unique_ptr<xkb_state, XkbDeleter>   state;

        bool                  focused = false;
        std::set<uint32_t>    heldKeys;
        std::vector<uint32_t> frameKeys;  // pressed this frame, maybe already released
        KeyboardState         frameState;
    };
} // namespace vkBasalt
