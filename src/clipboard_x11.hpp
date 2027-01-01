#pragma once

#include "clipboard_offer.hpp"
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

    class X11ClipboardOffer : public ClipboardOffer
    {
    public:
        explicit X11ClipboardOffer(const std::string& text);
        ~X11ClipboardOffer() override;

        X11ClipboardOffer(const X11ClipboardOffer&) = delete;
        X11ClipboardOffer& operator=(const X11ClipboardOffer&) = delete;

        int  getConnection() const override;
        bool update() override;

    private:
        void answer(const _XEvent& event);

        // Returns false if the other program wants something else than text
        bool writeProperty(unsigned long otherWindow, unsigned long property, unsigned long type);

        _XDisplay*  display;
        std::string text;
        bool        isActive = false;
    };
} // namespace vkBasalt
