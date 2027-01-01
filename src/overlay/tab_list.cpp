#include "tab_list.hpp"

#include <algorithm>
#include <iterator>
#include <tuple>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr ImGuiWindowFlags NO_TAB_FLAGS = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_DockNodeHost;

        bool canBeTab(const ImGuiWindow* pWindow)
        {
            return pWindow->RootWindow == pWindow && !pWindow->IsFallbackWindow && !(pWindow->Flags & NO_TAB_FLAGS);
        }

        bool isVisibleTab(const ImGuiWindow* pWindow)
        {
            // Active is only set again when the window is drawn in this frame
            const bool isOpen = pWindow->Active || pWindow->WasActive;
            return isOpen && canBeTab(pWindow) && (!pWindow->DockIsActive || pWindow->DockTabIsVisible);
        }
    } // anonymous namespace

    ImGuiWindow* getFocusedTab()
    {
        const ImGuiWindow* pFocused = ImGui::GetCurrentContext()->NavWindow;
        return pFocused && canBeTab(pFocused->RootWindow) ? pFocused->RootWindow : nullptr;
    }

    std::vector<ImGuiWindow*> getVisibleTabs()
    {
        const auto position = [](const ImGuiWindow* pWindow) { return std::tuple(pWindow->Pos.x, pWindow->Pos.y, pWindow->ID); };

        std::vector<ImGuiWindow*> tabs;
        std::ranges::copy_if(ImGui::GetCurrentContext()->Windows, std::back_inserter(tabs), isVisibleTab);
        std::ranges::sort(tabs, {}, position);
        return tabs;
    }

    std::vector<ImGuiWindow*> getAllTabs()
    {
        std::vector<ImGuiWindow*> tabs;
        for (ImGuiWindow* pVisible : getVisibleTabs())
        {
            const ImGuiTabBar* pTabBar = getTabBar(pVisible);
            if (pTabBar)
                std::ranges::transform(pTabBar->Tabs, std::back_inserter(tabs), &ImGuiTabItem::Window);
            else
                tabs.push_back(pVisible);
        }
        return tabs;
    }

    ImGuiWindow* getNeighbor(const std::vector<ImGuiWindow*>& tabs, const ImGuiWindow* pTab, int direction)
    {
        const auto tab   = std::ranges::find(tabs, pTab);
        const int  count = static_cast<int>(tabs.size());
        if (tab == tabs.end() || count < 2)
            return nullptr;
        return tabs[(tab - tabs.begin() + direction + count) % count];
    }

    ImGuiTabBar* getTabBar(const ImGuiWindow* pTab)
    {
        return pTab->DockNode ? pTab->DockNode->TabBar : nullptr;
    }

    bool isPinned(const ImGuiWindow* pTab)
    {
        return pTab->DockNode && ImGui::DockNodeGetRootNode(pTab->DockNode)->IsDockSpace();
    }
} // namespace vkBasalt
