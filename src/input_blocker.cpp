#include "input_blocker.hpp"

#include "logger.hpp"
#include "x11_display.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

#include <poll.h>
#include <signal.h>

#include <X11/extensions/XInput2.h>

namespace vkBasalt
{
    using Clock = std::chrono::steady_clock;

    // A frozen game must not keep the mouse
    constexpr auto FRAME_TIMEOUT  = std::chrono::seconds(1);
    constexpr auto CHECK_INTERVAL = std::chrono::milliseconds(50);

    struct Request
    {
        uint32_t          window = 0;
        bool              typing = false;
        Clock::time_point time;
    };

    // Shared between the game's thread and the capture thread
    struct BlockerState
    {
        std::mutex  mutex;
        std::thread thread;
        Request     request;
        MouseState  mouse;
        bool        clicked[3] = {};      // since the last frame, so that clicks shorter than a frame aren't lost
        bool        enabled    = false;   // From config
        bool        running    = false;
        bool        captured   = false;
        bool        failed     = false;   // don't try again until the overlay is reopened
        bool        exiting    = false;

        ~BlockerState()
        {
            {
                std::lock_guard<std::mutex> l(mutex);
                exiting = true;
            }
            if (thread.joinable())
                thread.join();
        }
    };

    static BlockerState& getBlockerState()
    {
        static BlockerState state;
        return state;
    }

    // Returns a request without a window when the mouse has to be released
    static Request getRequest()
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        const bool isFrozen = Clock::now() - state.request.time > FRAME_TIMEOUT;
        return state.exiting || isFrozen ? Request() : state.request;
    }

    // Grabbing the mouse devices themselves is the only way to block a game that has captured the cursor or that reads
    // raw input. Lives on its own thread and X11 connection: closing the connection is what releases everything, and
    // that also happens when the game crashes. Never grabs the keyboard, so the desktop's shortcuts always work.
    class MouseCapture
    {
    public:
        MouseCapture(Display* display, int xiOpcode)
            : display(display), xiOpcode(xiOpcode), root(DefaultRootWindow(display)), focused(getFocus())
        {
            unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {0};
            XISetMask(mask, XI_HierarchyChanged);
            XIEventMask eventMask = {XIAllDevices, sizeof(mask), mask};
            XISelectEvents(display, root, &eventMask, 1);
        }

        // Returns when the mouse has to be released. Returns false if it can't be captured.
        bool run()
        {
            for (Request request = getRequest(); request.window && getFocus() == focused; request = getRequest())
            {
                // A button that is released during the grab would stay pressed for the rest of the desktop
                if (!grabbed && !isButtonDown() && !grabDevices())
                    return false;
                if (devicesChanged)
                    return true;

                if (grabbed)
                    updateWindow(request);
                processEvents();
            }
            return true;
        }

    private:
        Window getFocus()
        {
            Window window = None;
            int    revertTo;
            XGetInputFocus(display, &window, &revertTo);
            return window;
        }

        bool isButtonDown()
        {
            Window       pointerRoot, child;
            int          rootX, rootY, windowX, windowY;
            unsigned int mask = 0;
            XQueryPointer(display, root, &pointerRoot, &child, &rootX, &rootY, &windowX, &windowY, &mask);
            x = rootX;
            y = rootY;
            return mask & (Button1Mask | Button2Mask | Button3Mask | Button4Mask | Button5Mask);
        }

        // The position of XTEST devices can be set directly, their raw events mix both kinds of movement
        static bool isRelative(const XIDeviceInfo& device)
        {
            if (std::strstr(device.name, "XTEST"))
                return false;

            return std::any_of(device.classes, device.classes + device.num_classes, [](const XIAnyClassInfo* pClass) {
                auto* pValuator = (const XIValuatorClassInfo*) pClass;
                return pClass->type == XIValuatorClass && pValuator->number == 0 && pValuator->mode == XIModeRelative;
            });
        }

        bool grabDevice(const XIDeviceInfo& device)
        {
            unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {0};
            XISetMask(mask, XI_ButtonPress);
            XISetMask(mask, XI_ButtonRelease);
            XISetMask(mask, isRelative(device) ? XI_RawMotion : XI_Motion);

            XIEventMask eventMask = {device.deviceid, sizeof(mask), mask};
            int result = XIGrabDevice(display, device.deviceid, root, CurrentTime, None, GrabModeAsync, GrabModeAsync, False, &eventMask);
            if (result == GrabSuccess)
                return true;

            Logger::err("could not capture " + std::string(device.name) + ", XIGrabDevice returned " + std::to_string(result));
            return false;
        }

        bool grabDevices()
        {
            int           count   = 0;
            XIDeviceInfo* devices = XIQueryDevice(display, XIAllDevices, &count);
            if (!devices)
                return false;

            grabbed = std::all_of(devices, devices + count, [this](const XIDeviceInfo& device) {
                return device.use != XISlavePointer || !device.enabled || grabDevice(device);
            });
            XIFreeDeviceInfo(devices);

            // Pressed just before the grab, start over
            devicesChanged = isButtonDown();
            return grabbed;
        }

        bool isAnyKeyDown()
        {
            char keys[32] = {};
            XQueryKeymap(display, keys);
            return std::any_of(keys, keys + sizeof(keys), [](char key) { return key; });
        }

        // An invisible window inside of the game's window. It hides the cursor, which doesn't move during the grab.
        // While typing it also receives the keys instead of the game, because the cursor is on it.
        void createCover(Window window)
        {
            if (cover)
                XDestroyWindow(display, cover);

            const char empty  = 0;
            XColor     black  = {};
            Pixmap     pixmap = XCreateBitmapFromData(display, root, &empty, 1, 1);

            XSetWindowAttributes attributes = {};
            attributes.override_redirect    = True;
            attributes.cursor               = XCreatePixmapCursor(display, pixmap, pixmap, &black, &black, 0, 0);

            // Larger than any game window, the parent clips it
            cover = XCreateWindow(
                display, window, 0, 0, 32767, 32767, 0, 0, InputOnly, CopyFromParent, CWOverrideRedirect | CWCursor, &attributes);
            XMapRaised(display, cover);
            XFreeCursor(display, attributes.cursor);
            XFreePixmap(display, pixmap);

            coverParent = window;
            coverTyping = false;
        }

        void updateWindow(const Request& request)
        {
            if (request.window != coverParent)
                createCover(request.window);

            // A key that is pressed in one state and released in the other would look stuck to the game
            if (request.typing != coverTyping && !isAnyKeyDown())
            {
                coverTyping = request.typing;
                XSelectInput(display, cover, coverTyping ? KeyPressMask | KeyReleaseMask : NoEventMask);
            }

            Window       unusedWindow;
            int          unusedX, unusedY;
            unsigned int width = 1, height = 1, borderWidth, depth;
            XTranslateCoordinates(display, request.window, root, 0, 0, &windowX, &windowY, &unusedWindow);
            XGetGeometry(display, request.window, &unusedWindow, &unusedX, &unusedY, &width, &height, &borderWidth, &depth);
            windowWidth  = width;
            windowHeight = height;
        }

        void setButton(int button, bool pressed)
        {
            BlockerState& state = getBlockerState();

            std::lock_guard<std::mutex> l(state.mutex);
            bool* buttons[] = {&state.mouse.leftButton, &state.mouse.middleButton, &state.mouse.rightButton};
            if (button >= 1 && button <= 3)
            {
                *buttons[button - 1] = pressed;
                state.clicked[button - 1] |= pressed;
            }
            if (button == 4 && pressed)
                state.mouse.scrollDelta += 1.0f;
            if (button == 5 && pressed)
                state.mouse.scrollDelta -= 1.0f;
        }

        void moveBy(const XIRawEvent& event)
        {
            const double* value = event.valuators.values;
            if (XIMaskIsSet(event.valuators.mask, 0))
                x += *value++;
            if (XIMaskIsSet(event.valuators.mask, 1))
                y += *value;
        }

        void handleEvent(const XGenericEventCookie& cookie)
        {
            switch (cookie.evtype)
            {
                case XI_RawMotion: return moveBy(*(XIRawEvent*) cookie.data);
                case XI_ButtonPress: return setButton(((XIDeviceEvent*) cookie.data)->detail, true);
                case XI_ButtonRelease: return setButton(((XIDeviceEvent*) cookie.data)->detail, false);
                case XI_Motion:
                    x = ((XIDeviceEvent*) cookie.data)->root_x;
                    y = ((XIDeviceEvent*) cookie.data)->root_y;
                    return;
                case XI_HierarchyChanged:
                    // Plugged in, unplugged, or a tty switch. Our own grabs only send XISlaveDetached.
                    if (((XIHierarchyEvent*) cookie.data)->flags & (XIDeviceEnabled | XIDeviceDisabled))
                        devicesChanged = true;
                    return;
            }
        }

        void readEvents()
        {
            while (XPending(display) > 0)
            {
                XEvent event;
                XNextEvent(display, &event);
                if (event.type != GenericEvent || event.xcookie.extension != xiOpcode || !XGetEventData(display, &event.xcookie))
                    continue;

                handleEvent(event.xcookie);
                XFreeEventData(display, &event.xcookie);
            }
        }

        void publishPosition()
        {
            x = std::clamp<double>(x, windowX, windowX + windowWidth - 1);
            y = std::clamp<double>(y, windowY, windowY + windowHeight - 1);

            BlockerState& state = getBlockerState();

            std::lock_guard<std::mutex> l(state.mutex);
            state.mouse.hasPosition = true;
            state.mouse.x  = x - windowX;
            state.mouse.y  = y - windowY;
            state.captured = state.request.window;
        }

        // Reads events until the next check
        void processEvents()
        {
            const auto deadline = Clock::now() + CHECK_INTERVAL;
            for (auto now = Clock::now(); now < deadline; now = Clock::now())
            {
                readEvents();
                if (grabbed)
                    publishPosition();

                pollfd fd = {ConnectionNumber(display), POLLIN, 0};
                poll(&fd, 1, std::chrono::ceil<std::chrono::milliseconds>(deadline - now).count());
            }
        }

        Display*     display;
        int          xiOpcode;
        Window       root;
        Window       focused;
        Window       cover          = None;
        Window       coverParent    = None;
        bool         coverTyping    = false;
        bool         grabbed        = false;
        bool         devicesChanged = false;
        double       x              = 0;
        double       y              = 0;
        int          windowX        = 0;
        int          windowY        = 0;
        int          windowWidth    = 1;
        int          windowHeight   = 1;
    };

    static bool captureMouse()
    {
        Display* display = openX11Display();
        if (!display)
            return false;

        const int  xiOpcode = getXInputOpcode(display);
        const bool success  = xiOpcode && MouseCapture(display, xiOpcode).run();
        XCloseDisplay(display);
        return success;
    }

    static void runCaptureThread()
    {
        const bool    success = captureMouse();
        BlockerState& state   = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.running  = false;
        state.captured = false;
        state.failed   = !success;
        state.mouse    = MouseState();
        std::fill(std::begin(state.clicked), std::end(state.clicked), false);
    }

    static std::thread startCaptureThread()
    {
        // The signal handlers of the game or Wine must not run on our thread
        sigset_t blocked, previous;
        sigfillset(&blocked);
        sigdelset(&blocked, SIGSYS);
        pthread_sigmask(SIG_BLOCK, &blocked, &previous);
        std::thread thread(runCaptureThread);
        pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        return thread;
    }

    void initInputBlocker(bool enabled)
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.enabled = enabled;
        Logger::debug(std::string("Input blocking ") + (enabled ? "enabled" : "disabled"));
    }

    void blockInput(uint32_t window, bool typing)
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.request  = {state.enabled ? window : 0, typing, Clock::now()};
        state.captured = state.captured && state.request.window;
        if (!state.request.window || state.running || state.failed || state.exiting)
            return;

        if (state.thread.joinable())
            state.thread.join();
        state.running = true;
        state.thread  = startCaptureThread();
    }

    void unblockInput()
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.request  = Request();
        state.captured = false;
        state.failed   = false;
    }

    bool getCapturedMouseState(MouseState& mouse)
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        if (!state.captured)
            return false;

        mouse = state.mouse;
        mouse.leftButton |= state.clicked[0];
        mouse.middleButton |= state.clicked[1];
        mouse.rightButton |= state.clicked[2];

        state.mouse.scrollDelta = 0.0f;
        std::fill(std::begin(state.clicked), std::end(state.clicked), false);
        return true;
    }
} // namespace vkBasalt
