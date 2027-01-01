#include "clipboard_x11.hpp"

#include "x11_display.hpp"

#include <algorithm>
#include <iterator>

#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace vkBasalt
{
    constexpr long MAX_PROPERTY_LENGTH = ClipboardRead::MAX_TEXT_SIZE / 4; // X11 counts in 32 bits

    X11ClipboardRead::X11ClipboardRead() : display(openX11Display())
    {
        if (!display)
            return;

        window   = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
        property = XInternAtom(display, "VKBASALT_CLIPBOARD", False);
        XSelectInput(display, window, PropertyChangeMask);
        XConvertSelection(
            display, XInternAtom(display, "CLIPBOARD", False), XInternAtom(display, "UTF8_STRING", False), property, window, CurrentTime);
        XFlush(display);
    }

    X11ClipboardRead::~X11ClipboardRead()
    {
        if (display)
            XCloseDisplay(display);
    }

    ClipboardRead::State X11ClipboardRead::update()
    {
        if (!display)
            return State::Failed;

        State state = State::Running;
        while (state == State::Running && XPending(display) > 0)
        {
            XEvent event;
            XNextEvent(display, &event);
            state = handleEvent(event);
        }
        return text.size() > MAX_TEXT_SIZE ? State::Failed : state;
    }

    ClipboardRead::State X11ClipboardRead::handleEvent(const XEvent& event)
    {
        if (event.type == SelectionNotify)
            return event.xselection.property == None ? State::Failed : readAnswer();

        const bool isNextPart = isInParts && event.type == PropertyNotify && event.xproperty.atom == property && event.xproperty.state == PropertyNewValue;
        return isNextPart ? readNextPart() : State::Running;
    }

    ClipboardRead::State X11ClipboardRead::readAnswer()
    {
        isInParts = takeProperty() == XInternAtom(display, "INCR", False);
        return isInParts ? State::Running : State::Done;
    }

    ClipboardRead::State X11ClipboardRead::readNextPart()
    {
        const size_t previousSize = text.size();
        takeProperty();
        return text.size() == previousSize ? State::Done : State::Running; // The last part is empty
    }

    unsigned long X11ClipboardRead::takeProperty()
    {
        Atom           type = None;
        int            format;
        unsigned long  count, remaining;
        unsigned char* data = nullptr;
        XGetWindowProperty(display, window, property, 0, MAX_PROPERTY_LENGTH, True, AnyPropertyType, &type, &format, &count, &remaining, &data);
        if (!data)
            return type;

        if (format == 8)
            text.append((const char*) data, count);
        XFree(data);
        return type;
    }

    X11ClipboardOffer::X11ClipboardOffer(const std::string& text) : display(openX11Display()), text(text)
    {
        if (!display)
            return;

        const Atom   clipboard = XInternAtom(display, "CLIPBOARD", False);
        const Window window    = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
        XSetSelectionOwner(display, clipboard, window, CurrentTime);
        isActive = XGetSelectionOwner(display, clipboard) == window;
    }

    X11ClipboardOffer::~X11ClipboardOffer()
    {
        if (display)
            XCloseDisplay(display);
    }

    int X11ClipboardOffer::getConnection() const
    {
        return ConnectionNumber(display);
    }

    bool X11ClipboardOffer::update()
    {
        while (isActive && XPending(display) > 0)
        {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == SelectionRequest)
                answer(event);
            if (event.type == SelectionClear)
                isActive = false;
        }
        return isActive;
    }

    void X11ClipboardOffer::answer(const XEvent& event)
    {
        const XSelectionRequestEvent& request  = event.xselectionrequest;
        const Atom                    property = request.property == None ? request.target : request.property; // None comes from very old programs

        XEvent reply               = {};
        reply.xselection.type      = SelectionNotify;
        reply.xselection.requestor = request.requestor;
        reply.xselection.selection = request.selection;
        reply.xselection.target    = request.target;
        reply.xselection.property  = writeProperty(request.requestor, property, request.target) ? property : None;
        reply.xselection.time      = request.time;
        XSendEvent(display, request.requestor, False, NoEventMask, &reply);
        XFlush(display);
    }

    bool X11ClipboardOffer::writeProperty(Window otherWindow, Atom property, Atom type)
    {
        const Atom targets = XInternAtom(display, "TARGETS", False);
        const Atom types[] = {targets, XInternAtom(display, "UTF8_STRING", False), XInternAtom(display, "text/plain;charset=utf-8", False), XA_STRING};
        if (type == targets)
        {
            XChangeProperty(display, otherWindow, property, XA_ATOM, 32, PropModeReplace, (const unsigned char*) types, std::size(types));
            return true;
        }
        if (std::find(std::begin(types), std::end(types), type) == std::end(types))
            return false;

        XChangeProperty(display, otherWindow, property, type, 8, PropModeReplace, (const unsigned char*) text.data(), text.size());
        return true;
    }
} // namespace vkBasalt
