#define IMGUI_DEFINE_MATH_OPERATORS
#include "tab_mover.hpp"

#include "help_marker.hpp"
#include "tab_list.hpp"

#include <algorithm>
#include <utility>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float  MAX_PINNED_PART = 1.0f / 3.0f; // Of the screen, the game should stay visible
        constexpr float  MAX_LOOSE_PART  = 0.6f;
        constexpr ImVec2 MIN_LOOSE_SIZE  = ImVec2(400.0f, 400.0f); // Pinned tabs can be very flat
        constexpr ImVec2 LOOSE_OFFSET    = ImVec2(40.0f, 40.0f); // Otherwise it covers the window that it comes from

        // What pinned tabs are in
        ImGuiDockNode* findScreenNode()
        {
            const ImGuiContext& context = *ImGui::GetCurrentContext();
            const auto&         nodes   = context.DockContext.Nodes.Data;
            const auto          node    = std::ranges::find_if(nodes, [&](const ImGuiStoragePair& pair) {
                const auto* pNode = static_cast<const ImGuiDockNode*>(pair.val_p);
                return pNode && pNode->IsRootNode() && pNode->IsDockSpace() && pNode->LastFrameAlive == context.FrameCount;
            });
            return node == nodes.end() ? nullptr : static_cast<ImGuiDockNode*>(node->val_p);
        }

        bool isAlone(const ImGuiWindow* pTab)
        {
            return !pTab->DockNode || (pTab->DockNode->IsFloatingNode() && pTab->DockNode->Windows.Size == 1);
        }

        // Whether the tab already covers this whole side by itself
        bool isPinnedTo(const ImGuiWindow* pTab, const ImGuiDockNode* pScreen, ImGuiAxis axis, bool isFirst)
        {
            if (!isPinned(pTab) || pTab->DockNode->Windows.Size > 1 || pTab->DockNode->Size[axis ^ 1] < pScreen->Size[axis ^ 1])
                return false;
            const float distance = pTab->DockNode->Pos[axis] - pScreen->Pos[axis];
            return isFirst ? distance == 0.0f : distance + pTab->DockNode->Size[axis] == pScreen->Size[axis];
        }

        void pin(ImGuiWindow* pTab, ImGuiDir side)
        {
            const ImGuiAxis axis    = side == ImGuiDir_Left || side == ImGuiDir_Right ? ImGuiAxis_X : ImGuiAxis_Y;
            const bool      isFirst = side == ImGuiDir_Left || side == ImGuiDir_Up;
            ImGuiDockNode*  pScreen = findScreenNode();
            if (!pScreen || isPinnedTo(pTab, pScreen, axis, isFirst))
                return;

            const float part = std::min(pTab->Size[axis] / pScreen->Size[axis], MAX_PINNED_PART);
            ImGui::DockContextProcessUndockWindow(ImGui::GetCurrentContext(), pTab);
            ImGui::DockContextQueueDock(ImGui::GetCurrentContext(), nullptr, pScreen, pTab, side, isFirst ? part : 1.0f - part, true);
        }

        bool changeOrder(const ImGuiWindow* pTab, int offset)
        {
            ImGuiTabBar*  pTabBar  = getTabBar(pTab);
            ImGuiTabItem* pItem    = pTabBar ? ImGui::TabBarFindTabByID(pTabBar, pTab->TabId) : nullptr;
            const int     position = pItem ? ImGui::TabBarGetTabOrder(pTabBar, pItem) + offset : -1;
            if (offset == 0 || position < 0 || position >= pTabBar->Tabs.Size)
                return false;

            // The mouse can be dragging a tab at the same time, and ImGui only allows one change per frame
            if (pTabBar->ReorderRequestTabId == 0)
                ImGui::TabBarQueueReorder(pTabBar, pItem, offset);
            return true;
        }

        bool moveToWindow(ImGuiWindow* pTab, int direction)
        {
            ImGuiWindow* pTarget = getNeighbor(getVisibleTabs(), pTab, direction);
            if (!pTarget)
                return false;

            // ImGui can delete the node of the target when this one leaves, so it has to be read after that
            ImGui::DockContextProcessUndockWindow(ImGui::GetCurrentContext(), pTab);
            ImGui::DockContextQueueDock(ImGui::GetCurrentContext(), pTarget->DockNode ? nullptr : pTarget, pTarget->DockNode, pTab, ImGuiDir_None, 0.0f, false);
            if (!isPinned(pTarget))
                ImGui::BringWindowToDisplayFront(pTarget->RootWindowDockTree);
            return true;
        }

        void takeOut(ImGuiWindow* pTab)
        {
            if (isAlone(pTab))
                return;

            const ImVec2 screenSize = ImGui::GetIO().DisplaySize;
            const ImVec2 size       = ImTrunc(ImMin(ImMax(pTab->Size, MIN_LOOSE_SIZE), screenSize * MAX_LOOSE_PART));
            const ImVec2 center     = ImTrunc((screenSize - size) * 0.5f);
            const ImVec2 position   = isPinned(pTab) ? center : ImClamp(pTab->Pos + LOOSE_OFFSET, ImVec2(0.0f, 0.0f), screenSize - size);
            ImGui::DockContextProcessUndockWindow(ImGui::GetCurrentContext(), pTab);
            ImGui::SetWindowSize(pTab, size);
            ImGui::SetWindowPos(pTab, position);
            ImGui::BringWindowToDisplayFront(pTab);
        }
    } // anonymous namespace

    GamepadState TabMover::update(const GamepadState& gamepad)
    {
        const GamepadState rest = r2.update(gamepad);
        moveToStart(std::exchange(pEnteredTab, nullptr));
        if (ImGuiWindow* pTab = getFocusedTab())
            moveTab(pTab, r2.getPressed());
        return rest;
    }

    void TabMover::moveTab(ImGuiWindow* pTab, GamepadButtons pressed)
    {
        if (pressed & GamepadButton::A)
            return takeOut(pTab);
        if (pressed & (GamepadButton::L1 | GamepadButton::R1))
            return moveSideways(pTab, pressed & GamepadButton::R1 ? 1 : -1);
        if (pressed & (GamepadButton::LEFT | GamepadButton::RIGHT))
            return pin(pTab, pressed & GamepadButton::LEFT ? ImGuiDir_Left : ImGuiDir_Right);
        if (pressed & (GamepadButton::UP | GamepadButton::DOWN))
            return pin(pTab, pressed & GamepadButton::UP ? ImGuiDir_Up : ImGuiDir_Down);
    }

    // From the end of a window, it goes to the next one
    void TabMover::moveSideways(ImGuiWindow* pTab, int direction)
    {
        if (!changeOrder(pTab, direction) && moveToWindow(pTab, direction) && direction > 0)
            pEnteredTab = pTab;
    }

    // ImGui adds tabs at the end, but one that comes from the left belongs to the start
    void TabMover::moveToStart(const ImGuiWindow* pTab)
    {
        const ImGuiTabBar* pTabBar = pTab ? getTabBar(pTab) : nullptr;
        if (pTabBar)
            changeOrder(pTab, 1 - pTabBar->Tabs.Size);
    }

    void TabMover::renderHelp() const
    {
        const ImGuiWindow* pTab = getFocusedTab();
        if (!r2.isHeld() || !pTab)
            return;

        beginCornerHelp();
        renderInputHelp("D-pad", "pin the tab to a side of the screen");
        if (getVisibleTabs().size() > 1)
            renderInputHelp("L1, R1", "move the tab, also to other windows");
        else if (!isAlone(pTab))
            renderInputHelp("L1, R1", "change the order of the tabs");
        if (!isAlone(pTab))
            renderInputHelp("A", "take the tab out");
        endCornerHelp();
    }
} // namespace vkBasalt
