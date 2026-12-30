#include "keyboard_input_x11.hpp"

#include "logger.hpp"
#include "x11_display.hpp"

#include <utility>

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XInput2.h>
#include <xkbcommon/xkbcommon.h>

namespace vkBasalt
{
    static int xiOpcode = 0;
    static KeyboardState& pendingState = *new KeyboardState();  // key presses since the last getKeyboardStateX11, never destroyed, see basalt.cpp

    void* getKeyboardDisplay()
    {
        static Display* display = openX11Display();
        return display;
    }

    void setKeyboardEventsEnabledX11(bool enabled)
    {
        Display* display = (Display*) getKeyboardDisplay();
        if (!display)
            return;

        if (!xiOpcode)
            xiOpcode = getXInputOpcode(display);
        if (xiOpcode)
            setRawEventEnabled(display, XI_RawKeyPress, enabled);
    }

    uint32_t convertToKeySymX11(std::string key)
    {
        // TODO what if X11 isn't loaded?
        uint32_t result = (uint32_t) XStringToKeysym(key.c_str());
        if (!result)
        {
            Logger::err("invalid key");
        }
        return result;
    }

    bool isKeyPressedX11(uint32_t ks)
    {
        Display* display = (Display*) getKeyboardDisplay();
        if (!display)
            return false;

        char keys_return[32];

        XQueryKeymap(display, keys_return);

        KeyCode kc2 = XKeysymToKeycode(display, (KeySym) ks);

        return !!(keys_return[kc2 >> 3] & (1 << (kc2 & 7)));
    }

    static XkbStateRec getModifierState(Display* kbDisplay)
    {
        XkbStateRec state = {};
        XkbGetState(kbDisplay, XkbUseCoreKbd, &state);
        return state;
    }

    // On Wayland, xkbcommon does the same. With a layout like Cyrillic, the key of the first layout counts.
    static std::string getControlCharacter(KeySym typedKeysym, KeySym firstLayoutKeysym)
    {
        const KeySym keysym = typedKeysym < 0x80 ? typedKeysym : firstLayoutKeysym;
        return keysym < 0x80 ? std::string(1, (char) (keysym & 0x1f)) : "";
    }

    static void processKeycode(Display* kbDisplay, KeyCode keycode)
    {
        const KeySym keysym  = XkbKeycodeToKeysym(kbDisplay, keycode, 0, 0);
        const char*  keyName = XKeysymToString(keysym);

        const XkbStateRec modifiers     = getModifierState(kbDisplay);
        unsigned int      usedModifiers = 0;
        KeySym            typedKeysym   = NoSymbol;
        XkbLookupKeySym(kbDisplay, keycode, XkbBuildCoreState(modifiers.mods, modifiers.group), &usedModifiers, &typedKeysym);

        char text[16] = {};
        xkb_keysym_to_utf8((xkb_keysym_t) typedKeysym, text, sizeof(text));

        const bool isControlHeld = modifiers.mods & ControlMask;
        addKeyPress(pendingState, keysym, keyName ? keyName : "", isControlHeld ? getControlCharacter(typedKeysym, keysym) : text);
    }

    KeyboardState getKeyboardStateX11()
    {
        Display* kbDisplay = (Display*) getKeyboardDisplay();
        if (!kbDisplay || !xiOpcode)
            return KeyboardState();

        // Process keyboard events
        while (XPending(kbDisplay) > 0)
        {
            XEvent ev;
            XNextEvent(kbDisplay, &ev);

            if (ev.xcookie.type == GenericEvent && ev.xcookie.extension == xiOpcode &&
                XGetEventData(kbDisplay, &ev.xcookie))
            {
                if (ev.xcookie.evtype == XI_RawKeyPress)
                {
                    XIRawEvent* rawEvent = (XIRawEvent*)ev.xcookie.data;
                    processKeycode(kbDisplay, rawEvent->detail);
                }
                XFreeEventData(kbDisplay, &ev.xcookie);
            }
        }

        pendingState.shift = getModifierState(kbDisplay).mods & ShiftMask;
        return std::exchange(pendingState, KeyboardState());
    }

} // namespace vkBasalt
