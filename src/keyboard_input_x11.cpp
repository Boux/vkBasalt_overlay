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
    static bool collectsKeyPresses = false;
    static char heldKeys[32]       = {};  // One bit for each keycode, from the last updateKeysX11
    static KeyboardState& pendingState = *new KeyboardState();  // key presses since the last getKeyboardStateX11, never destroyed, see basalt.cpp

    void* getKeyboardDisplay()
    {
        static Display* display = openX11Display();
        return display;
    }

    void setKeyboardEventsEnabledX11(bool enabled)
    {
        collectsKeyPresses = enabled;
        pendingState       = KeyboardState();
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

        KeyCode kc2 = XKeysymToKeycode(display, (KeySym) ks);

        return !!(heldKeys[kc2 >> 3] & (1 << (kc2 & 7)));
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

        const bool        isControlHeld = modifiers.mods & ControlMask;
        const std::string typedText     = isControlHeld ? getControlCharacter(typedKeysym, keysym) : text;
        addKeyPress(pendingState, keysym, keyName ? keyName : "", typedText, modifiers.mods & ShiftMask);
    }

    // Returns 0 without XInput2
    static int startKeyEvents(Display* display)
    {
        const int xiOpcode = getXInputOpcode(display);
        if (xiOpcode)
            setRawEventsEnabled(display, {XI_RawKeyPress, XI_RawKeyRelease}, true);
        XQueryKeymap(display, heldKeys);
        return xiOpcode;
    }

    // Returns whether a key was pressed or released
    static bool readKeyEvents(Display* display, int xiOpcode)
    {
        bool hasKeyEvents = false;
        while (XPending(display) > 0)
        {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type != GenericEvent || event.xcookie.extension != xiOpcode || !XGetEventData(display, &event.xcookie))
                continue;

            hasKeyEvents = true;
            if (collectsKeyPresses && event.xcookie.evtype == XI_RawKeyPress)
                processKeycode(display, ((XIRawEvent*) event.xcookie.data)->detail);
            XFreeEventData(display, &event.xcookie);
        }
        return hasKeyEvents;
    }

    void updateKeysX11()
    {
        Display* display = (Display*) getKeyboardDisplay();
        if (!display)
            return;

        // The game waits for the answer of XQueryKeymap, so only ask when something changed. The events alone aren't enough:
        // they can be old if the game didn't present for a while, and there are none for keys that a tty switch releases.
        static const int xiOpcode = startKeyEvents(display);
        if (readKeyEvents(display, xiOpcode) || !xiOpcode)
            XQueryKeymap(display, heldKeys);
    }

    KeyboardState getKeyboardStateX11()
    {
        Display* kbDisplay = (Display*) getKeyboardDisplay();
        if (!kbDisplay)
            return KeyboardState();

        const unsigned int heldModifiers = getModifierState(kbDisplay).mods;
        pendingState.shift               = heldModifiers & ShiftMask;
        pendingState.ctrl                = heldModifiers & ControlMask;
        return std::exchange(pendingState, KeyboardState());
    }

} // namespace vkBasalt
