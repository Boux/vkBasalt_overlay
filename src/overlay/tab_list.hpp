#pragma once

#include <vector>

struct ImGuiTabBar;
struct ImGuiWindow;

// The tabs are ImGui's dockable windows. Several of them can share one window on the screen
namespace vkBasalt
{
    // Null if the focus isn't in a tab, for example in a popup
    ImGuiWindow* getFocusedTab();

    // The open tab of each window, from left to right
    std::vector<ImGuiWindow*> getVisibleTabs();

    // All tabs in the order on the screen
    std::vector<ImGuiWindow*> getAllTabs();

    // The next (1) or previous (-1) one, and from the end back to the start. Null if there's no other one
    ImGuiWindow* getNeighbor(const std::vector<ImGuiWindow*>& tabs, const ImGuiWindow* pTab, int direction);

    // Null if the tab is alone in its window
    ImGuiTabBar* getTabBar(const ImGuiWindow* pTab);

    // Pinned tabs belong to a window that covers the whole screen
    bool isPinned(const ImGuiWindow* pTab);
} // namespace vkBasalt
