#include "logger.hpp"

#include "x11_display.hpp"  // defines a None macro, keep after logger.hpp

#include <X11/extensions/XInput2.h>
#include <cstdlib>
#include <X11/Xlibint.h>  // defines min/max macros, keep last

namespace vkBasalt
{
    // Windows can close before our requests reach them, and Xlib's default error handler exits the process.
    // XSetErrorHandler would replace the game's handler, so suppress errors on our own connection only.
    static int suppressXError(Display*, xError*, XExtCodes*, int* returnCode)
    {
        *returnCode = 0;
        return 1;
    }

    static void suppressXErrors(Display* ownDisplay)
    {
        XExtCodes* codes = XAddExtension(ownDisplay);
        if (codes)
            XESetError(ownDisplay, codes->extension, suppressXError);
    }

    Display* openX11Display()
    {
        const char* disVar = getenv("DISPLAY");
        if (!disVar || !*disVar)
        {
            Logger::debug("no X11 support");
            return nullptr;
        }

        Display* display = XOpenDisplay(disVar);
        if (!display)
        {
            Logger::debug("could not open X11 display");
            return nullptr;
        }

        suppressXErrors(display);
        return display;
    }

    int getXInputOpcode(Display* display)
    {
        int opcode, event, error;
        if (!XQueryExtension(display, "XInputExtension", &opcode, &event, &error))
            return 0;

        // With version 2.0, no raw events arrive while the game has grabbed the mouse or keyboard
        int major = 2, minor = 2;
        return XIQueryVersion(display, &major, &minor) == Success ? opcode : 0;
    }

    void setRawEventsEnabled(Display* display, std::initializer_list<int> eventTypes, bool enabled)
    {
        unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {0};
        for (int eventType : eventTypes)
        {
            if (enabled)
                XISetMask(mask, eventType);
        }

        XIEventMask eventMask = {XIAllMasterDevices, sizeof(mask), mask};
        XISelectEvents(display, DefaultRootWindow(display), &eventMask, 1);
        XSync(display, False);
        if (enabled)
            return;

        XEvent event;
        while (XPending(display) > 0)
            XNextEvent(display, &event);
    }
} // namespace vkBasalt
