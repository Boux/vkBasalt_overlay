#include "wayland_keyboard.hpp"

#include "logger.hpp"

#include <algorithm>

#include <sys/mman.h>
#include <unistd.h>

#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

namespace vkBasalt
{
    constexpr uint32_t EVDEV_TO_XKB_KEYCODE = 8;

    const wl_keyboard_listener WaylandKeyboard::listener = {
        handleKeymap, handleEnter, handleLeave, handleKey, handleModifiers, handleRepeatInfo};

    void WaylandKeyboard::XkbDeleter::operator()(xkb_context* context) const { xkb_context_unref(context); }
    void WaylandKeyboard::XkbDeleter::operator()(xkb_keymap* keymap) const { xkb_keymap_unref(keymap); }
    void WaylandKeyboard::XkbDeleter::operator()(xkb_state* state) const { xkb_state_unref(state); }

    static bool levelHasKeySym(xkb_keymap* keymap, xkb_keycode_t keycode, xkb_layout_index_t layout, xkb_level_index_t level, xkb_keysym_t keySym)
    {
        const xkb_keysym_t* keySyms;
        const int           count = xkb_keymap_key_get_syms_by_level(keymap, keycode, layout, level, &keySyms);
        return std::find(keySyms, keySyms + count, keySym) != keySyms + count;
    }

    static bool layoutHasKeySym(xkb_keymap* keymap, xkb_keycode_t keycode, xkb_layout_index_t layout, xkb_keysym_t keySym)
    {
        const xkb_level_index_t levelCount = xkb_keymap_num_levels_for_key(keymap, keycode, layout);
        for (xkb_level_index_t level = 0; level < levelCount; level++)
        {
            if (levelHasKeySym(keymap, keycode, layout, level, keySym))
                return true;
        }
        return false;
    }

    // Like XKeysymToKeycode, this ignores the modifiers and the current layout
    static bool keyHasKeySym(xkb_keymap* keymap, xkb_keycode_t keycode, xkb_keysym_t keySym)
    {
        const xkb_layout_index_t layoutCount = xkb_keymap_num_layouts_for_key(keymap, keycode);
        for (xkb_layout_index_t layout = 0; layout < layoutCount; layout++)
        {
            if (layoutHasKeySym(keymap, keycode, layout, keySym))
                return true;
        }
        return false;
    }

    static bool isModifierHeld(xkb_state* state, const char* name)
    {
        return xkb_state_mod_name_is_active(state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
    }

    static xkb_keysym_t getUnmodifiedKeySym(xkb_keymap* keymap, xkb_state* state, xkb_keycode_t keycode)
    {
        const xkb_keysym_t* keySyms;
        const int           count = xkb_keymap_key_get_syms_by_level(keymap, keycode, xkb_state_key_get_layout(state, keycode), 0, &keySyms);
        return count ? keySyms[0] : XKB_KEY_NoSymbol;
    }

    WaylandKeyboard::WaylandKeyboard(wl_seat* seat)
        : keyboard(wl_seat_get_keyboard(seat)), context(xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES))
    {
        wl_keyboard_add_listener(keyboard, &listener, this);
    }

    WaylandKeyboard::~WaylandKeyboard()
    {
        if (wl_keyboard_get_version(keyboard) >= WL_KEYBOARD_RELEASE_SINCE_VERSION)
            wl_keyboard_release(keyboard);
        else
            wl_keyboard_destroy(keyboard);
    }

    void WaylandKeyboard::beginFrame()
    {
        frameKeys.clear();
        frameState = KeyboardState();
    }

    bool WaylandKeyboard::isKeyPressed(uint32_t keySym) const
    {
        if (!keymap)
            return false;

        const auto hasKeySym = [&](uint32_t keycode) { return keyHasKeySym(keymap.get(), keycode, keySym); };
        return std::any_of(heldKeys.begin(), heldKeys.end(), hasKeySym) || std::any_of(frameKeys.begin(), frameKeys.end(), hasKeySym);
    }

    KeyboardState WaylandKeyboard::getState() const
    {
        KeyboardState result = frameState;
        result.shift         = state && isModifierHeld(state.get(), XKB_MOD_NAME_SHIFT);
        result.ctrl          = state && isModifierHeld(state.get(), XKB_MOD_NAME_CTRL);
        return result;
    }

    void WaylandKeyboard::loadKeymap(int fd, uint32_t size)
    {
        void* text = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (text == MAP_FAILED)
            return;

        keymap.reset(xkb_keymap_new_from_string(context.get(), (const char*) text, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
        munmap(text, size);
        state.reset(keymap ? xkb_state_new(keymap.get()) : nullptr);
        if (!state)
            Logger::err("could not load the Wayland keymap");
    }

    void WaylandKeyboard::recordKeyPress(uint32_t keycode)
    {
        if (!state)
            return;

        const xkb_keysym_t keySym = getUnmodifiedKeySym(keymap.get(), state.get(), keycode);

        char name[64] = {};
        xkb_keysym_get_name(keySym, name, sizeof(name));

        char text[16] = {};
        xkb_state_key_get_utf8(state.get(), keycode, text, sizeof(text));

        addKeyPress(frameState, keySym, name, text, isModifierHeld(state.get(), XKB_MOD_NAME_SHIFT));
    }

    void WaylandKeyboard::handleKeymap(void* data, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size)
    {
        if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1)
            ((WaylandKeyboard*) data)->loadKeymap(fd, size);
        close(fd);
    }

    // Keys that were already held before the game got the focus are ignored, they weren't meant for it
    void WaylandKeyboard::handleEnter(void* data, wl_keyboard*, uint32_t, wl_surface*, wl_array*)
    {
        ((WaylandKeyboard*) data)->focused = true;
    }

    void WaylandKeyboard::handleLeave(void* data, wl_keyboard*, uint32_t, wl_surface*)
    {
        auto* self    = (WaylandKeyboard*) data;
        self->focused = false;
        self->heldKeys.clear();
    }

    void WaylandKeyboard::handleKey(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state)
    {
        auto*          self    = (WaylandKeyboard*) data;
        const uint32_t keycode = key + EVDEV_TO_XKB_KEYCODE;
        if (state == WL_KEYBOARD_KEY_STATE_RELEASED)
        {
            self->heldKeys.erase(keycode);
            return;
        }

        self->heldKeys.insert(keycode);
        self->frameKeys.push_back(keycode);
        self->recordKeyPress(keycode);
    }

    void WaylandKeyboard::handleModifiers(
        void* data, wl_keyboard*, uint32_t, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t layout)
    {
        auto* self = (WaylandKeyboard*) data;
        if (self->state)
            xkb_state_update_mask(self->state.get(), depressed, latched, locked, 0, 0, layout);
    }

    void WaylandKeyboard::handleRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {}
} // namespace vkBasalt
