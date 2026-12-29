#include "game_window.hpp"

#include "keyboard_input_x11.hpp"
#include "vulkan_include.hpp"
#include "wayland_connection.hpp"

#include <vector>

#include <unistd.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <xcb/xcb.h>
#include <vulkan/vulkan_wayland.h>
#include <vulkan/vulkan_xcb.h>
#include <vulkan/vulkan_xlib.h>

namespace vkBasalt
{
    GameWindow getGameWindow(const VkXcbSurfaceCreateInfoKHR* pCreateInfo)
    {
        return {.x11Window = pCreateInfo->window};
    }

    GameWindow getGameWindow(const VkXlibSurfaceCreateInfoKHR* pCreateInfo)
    {
        return {.x11Window = (uint32_t) pCreateInfo->window};
    }

    GameWindow getGameWindow(const VkWaylandSurfaceCreateInfoKHR* pCreateInfo)
    {
        return {.wayland = std::make_shared<WaylandConnection>(pCreateInfo->display, pCreateInfo->surface)};
    }

    bool usesWaylandInput(const GameWindow& gameWindow)
    {
        // gamescope's own layer gives X11 games a Wayland surface, but their input still comes from X11
        return gameWindow.wayland && !gameWindow.wayland->isGamescope();
    }

    bool isGameFocused(const GameWindow& gameWindow)
    {
        return usesWaylandInput(gameWindow) ? gameWindow.wayland->isFocused() : getFocusedX11Window(gameWindow) != 0;
    }

    // From the window itself up to the direct child of the root window. Empty if the window doesn't exist.
    static std::vector<Window> getAncestry(Display* display, Window window)
    {
        std::vector<Window> ancestry;
        Window              root   = None;
        Window              parent = window;
        while (parent != None && parent != root)
        {
            ancestry.push_back(parent);

            Window*      children = nullptr;
            unsigned int childCount;
            if (!XQueryTree(display, ancestry.back(), &root, &parent, &children, &childCount))
                return {};
            if (children)
                XFree(children);
        }
        return ancestry;
    }

    // 0 if the window doesn't say which process it belongs to
    static pid_t getWindowPid(Display* display, Window window)
    {
        static const Atom pidAtom = XInternAtom(display, "_NET_WM_PID", False);

        Atom           type;
        int            format;
        unsigned long  count, remaining;
        unsigned char* data = nullptr;
        if (XGetWindowProperty(display, window, pidAtom, 0, 1, False, XA_CARDINAL, &type, &format, &count, &remaining, &data) != Success || !data)
            return 0;

        const pid_t pid = format == 32 && count == 1 ? *(unsigned long*) data : 0;
        XFree(data);
        return pid;
    }

    static pid_t getPid(Display* display, const std::vector<Window>& ancestry)
    {
        for (Window window : ancestry)
        {
            if (pid_t pid = getWindowPid(display, window))
                return pid;
        }
        return 0;
    }

    uint32_t getFocusedX11Window(const GameWindow& gameWindow)
    {
        if (usesWaylandInput(gameWindow))
            return 0;

        Display* display = (Display*) getKeyboardDisplay();
        if (!display)
            return 0;

        const Window x11Window = gameWindow.x11Window;

        Window focused = None;
        int    revertTo;
        XGetInputFocus(display, &focused, &revertTo);

        // The default without a window manager: keys go to the window under the mouse
        if (focused == PointerRoot)
            return x11Window ? x11Window : DefaultRootWindow(display);

        const std::vector<Window> focusedAncestry = getAncestry(display, focused);
        if (focusedAncestry.empty())
            return 0;

        const std::vector<Window> gameAncestry = getAncestry(display, x11Window);
        if (!gameAncestry.empty() && gameAncestry.back() == focusedAncestry.back())
            return x11Window;

        // Wine can present to a hidden window that isn't inside the focused one, so accept any window of this process
        const pid_t focusedPid = getPid(display, focusedAncestry);
        const bool  isUnknown  = !x11Window && !focusedPid;
        return focusedPid == getpid() || isUnknown ? focused : 0;
    }
} // namespace vkBasalt
