#include "keyboard_input_x11.hpp"

#include "logger.hpp"
#include "x11_display.hpp"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XInput2.h>

namespace vkBasalt
{
    static int xiOpcode = 0;
    static std::string typedCharsAccumulator;
    static std::string lastKeyNameAccumulator;
    static bool backspacePressed = false;
    static bool deletePressed = false;
    static bool enterPressed = false;
    static bool leftPressed = false;
    static bool rightPressed = false;
    static bool homePressed = false;
    static bool endPressed = false;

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

    // Helper to process a keycode and update state
    static void processKeycode(Display* kbDisplay, KeyCode keycode)
    {
        KeySym keysym = XkbKeycodeToKeysym(kbDisplay, keycode, 0, 0);

        // Capture key name for keybind editor (skip modifier keys)
        if (keysym != XK_Shift_L && keysym != XK_Shift_R &&
            keysym != XK_Control_L && keysym != XK_Control_R &&
            keysym != XK_Alt_L && keysym != XK_Alt_R &&
            keysym != XK_Super_L && keysym != XK_Super_R)
        {
            const char* keyName = XKeysymToString(keysym);
            if (keyName)
                lastKeyNameAccumulator = keyName;
        }

        // Handle special keys
        if (keysym == XK_BackSpace) backspacePressed = true;
        else if (keysym == XK_Delete) deletePressed = true;
        else if (keysym == XK_Return || keysym == XK_KP_Enter) enterPressed = true;
        else if (keysym == XK_Left) leftPressed = true;
        else if (keysym == XK_Right) rightPressed = true;
        else if (keysym == XK_Home) homePressed = true;
        else if (keysym == XK_End) endPressed = true;
        else
        {
            const bool shifted = isKeyPressedX11(XK_Shift_L) || isKeyPressedX11(XK_Shift_R);

            KeySym actualSym = XkbKeycodeToKeysym(kbDisplay, keycode, 0, shifted ? 1 : 0);
            if (actualSym >= 0x20 && actualSym <= 0x7E)
            {
                typedCharsAccumulator += (char)actualSym;
            }
        }
    }

    KeyboardState getKeyboardStateX11()
    {
        KeyboardState state;

        Display* kbDisplay = (Display*) getKeyboardDisplay();
        if (!kbDisplay || !xiOpcode)
            return state;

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

        state.typedChars = typedCharsAccumulator;
        state.lastKeyName = lastKeyNameAccumulator;
        state.backspace = backspacePressed;
        state.del = deletePressed;
        state.enter = enterPressed;
        state.left = leftPressed;
        state.right = rightPressed;
        state.home = homePressed;
        state.end = endPressed;

        // Reset accumulators
        typedCharsAccumulator.clear();
        lastKeyNameAccumulator.clear();
        backspacePressed = false;
        deletePressed = false;
        enterPressed = false;
        leftPressed = false;
        rightPressed = false;
        homePressed = false;
        endPressed = false;

        return state;
    }

} // namespace vkBasalt
