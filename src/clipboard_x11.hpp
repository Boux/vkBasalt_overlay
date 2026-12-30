#pragma once

#include "clipboard_read.hpp"

struct _XDisplay;
union _XEvent;

namespace vkBasalt
{
    class X11ClipboardRead : public ClipboardRead
    {
    public:
        X11ClipboardRead();
        ~X11ClipboardRead() override;

        X11ClipboardRead(const X11ClipboardRead&) = delete;
        X11ClipboardRead& operator=(const X11ClipboardRead&) = delete;

        State update() override;

    private:
        State handleEvent(const _XEvent& event);
        State readAnswer();
        State readNextPart();

        // Returns the type of the property, and adds its content to the text
        unsigned long takeProperty();

        _XDisplay*    display;
        unsigned long window   = 0;
        unsigned long property = 0;
        bool          isInParts = false;  // Long texts arrive one part after the other
    };
} // namespace vkBasalt
