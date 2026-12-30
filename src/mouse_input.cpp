#include "mouse_input.hpp"

#include "input_blocker.hpp"
#include "x11_display.hpp"

#include <X11/extensions/XInput2.h>

namespace vkBasalt
{
    static int xiOpcode = 0;
    static float scrollAccumulator = 0.0f;

    static Display* getMouseDisplay()
    {
        static Display* display = openX11Display();
        return display;
    }

    void setMouseEventsEnabled(bool enabled)
    {
        Display* display = getMouseDisplay();
        if (!display)
            return;

        if (!xiOpcode)
            xiOpcode = getXInputOpcode(display);
        if (xiOpcode)
            setRawEventsEnabled(display, {XI_RawButtonPress}, enabled);
    }

    MouseState getMouseState(uint32_t window)
    {
        MouseState state;

        Display* display = getMouseDisplay();
        if (!display)
            return state;

        // Process scroll events
        while (XPending(display) > 0)
        {
            XEvent ev;
            XNextEvent(display, &ev);
            if (ev.xcookie.type == GenericEvent && ev.xcookie.extension == xiOpcode &&
                XGetEventData(display, &ev.xcookie))
            {
                if (ev.xcookie.evtype == XI_RawButtonPress)
                {
                    int button = ((XIRawEvent*)ev.xcookie.data)->detail;
                    if (button == 4) scrollAccumulator += 1.0f;
                    else if (button == 5) scrollAccumulator -= 1.0f;
                }
                XFreeEventData(display, &ev.xcookie);
            }
        }

        if (getCapturedMouseState(state))
            return state;

        // Get pointer state
        Window root, child;
        int rootX, rootY;
        unsigned int mask;

        if (window && XQueryPointer(display, window, &root, &child, &rootX, &rootY, &state.x, &state.y, &mask))
        {
            state.hasPosition = true;
            state.leftButton = mask & Button1Mask;
            state.middleButton = mask & Button2Mask;
            state.rightButton = mask & Button3Mask;
        }

        state.scrollDelta = scrollAccumulator;
        scrollAccumulator = 0.0f;
        return state;
    }

} // namespace vkBasalt
