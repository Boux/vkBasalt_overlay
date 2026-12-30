#pragma once

#include <initializer_list>

#include <X11/Xlib.h>

// X11's macros conflict with the rest of the code, so only the X11 input files can include this
namespace vkBasalt
{
    // Our own connection, X errors on it are ignored. Returns nullptr without X11.
    Display* openX11Display();

    // Returns 0 without XInput2
    int getXInputOpcode(Display* display);

    // Raw events arrive no matter which window is focused. Disabling also drops the events that weren't read yet.
    void setRawEventsEnabled(Display* display, std::initializer_list<int> eventTypes, bool enabled);
} // namespace vkBasalt
