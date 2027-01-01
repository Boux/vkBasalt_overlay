#define IMGUI_DEFINE_MATH_OPERATORS
#include "window_mover.hpp"

#include "gamepad_navigation.hpp"
#include "help_marker.hpp"
#include "tab_list.hpp"

#include <algorithm>
#include <cmath>

#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float  MOVE_SPEED   = 800.0f; // Pixels per second
        constexpr float  RESIZE_SPEED = 600.0f;
        constexpr ImVec2 MIN_SIZE     = ImVec2(200.0f, 150.0f);

        ImGuiDockNode* getPinnedNode()
        {
            const ImGuiWindow* pFocused = ImGui::GetCurrentContext()->NavWindow;
            return pFocused && isPinned(pFocused->RootWindow) ? pFocused->RootWindow->DockNode : nullptr;
        }

        // The one with the tabs, if the focused window is a tab. Null for menus
        ImGuiWindow* getMovableWindow()
        {
            const ImGuiWindow* pFocused = ImGui::GetCurrentContext()->NavWindow;
            if (!pFocused)
                return nullptr;

            ImGuiWindow* pWindow = pFocused->RootWindowDockTree;
            const bool   isMenu  = pWindow->Flags & ImGuiWindowFlags_Popup && !(pWindow->Flags & ImGuiWindowFlags_Modal);
            return isMenu || pWindow->Flags & ImGuiWindowFlags_NoMove ? nullptr : pWindow;
        }

        bool canResize(const ImGuiWindow* pWindow)
        {
            return !(pWindow->Flags & (ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize));
        }

        ImVec2 getStickDirection(const GamepadState& gamepad)
        {
            return ImVec2(std::copysign(getStickStrength(gamepad.stickX), gamepad.stickX), std::copysign(getStickStrength(gamepad.stickY), gamepad.stickY));
        }

        ImVec2 getDpadDirection(GamepadButtons buttons)
        {
            const auto isHeld = [&](GamepadButtons button) { return buttons & button ? 1.0f : 0.0f; };
            return ImVec2(isHeld(GamepadButton::RIGHT) - isHeld(GamepadButton::LEFT), isHeld(GamepadButton::DOWN) - isHeld(GamepadButton::UP));
        }

        // ImGui only has whole pixels
        ImVec2 takePixels(ImVec2& distance)
        {
            const ImVec2 pixels = ImTrunc(distance);
            distance -= pixels;
            return pixels;
        }

        bool isZero(const ImVec2& vector)
        {
            return vector.x == 0.0f && vector.y == 0.0f;
        }

        // The mouse can put a window partly outside of the screen, and it has to stay there until the stick is used
        void move(ImGuiWindow* pWindow, const ImVec2& pixels)
        {
            const ImVec2 lastPosition = ImMax(ImGui::GetIO().DisplaySize - pWindow->Size, ImVec2(0.0f, 0.0f));
            if (!isZero(pixels))
                ImGui::SetWindowPos(pWindow, ImClamp(pWindow->Pos + pixels, ImVec2(0.0f, 0.0f), lastPosition));
        }

        void resize(ImGuiWindow* pWindow, const ImVec2& pixels)
        {
            const ImVec2 maxSize = ImMax(ImGui::GetIO().DisplaySize - pWindow->Pos, MIN_SIZE);
            if (!isZero(pixels))
                ImGui::SetWindowSize(pWindow, ImClamp(pWindow->SizeFull + pixels, MIN_SIZE, maxSize));
        }

        // Where the closest border between two windows is, in one direction
        ImGuiDockNode* findSplit(ImGuiDockNode* pNode, ImGuiAxis axis)
        {
            ImGuiDockNode* pSplit = pNode->ParentNode;
            while (pSplit && (pSplit->SplitAxis != axis || !pSplit->ChildNodes[0]->IsVisible || !pSplit->ChildNodes[1]->IsVisible))
                pSplit = pSplit->ParentNode;
            return pSplit;
        }

        void moveBorder(ImGuiDockNode* pNode, ImGuiAxis axis, float pixels)
        {
            const ImGuiDockNode* pSplit = findSplit(pNode, axis);
            if (!pSplit || pixels == 0.0f)
                return;

            ImGuiDockNode* pFirst  = pSplit->ChildNodes[0];
            ImGuiDockNode* pSecond = pSplit->ChildNodes[1];
            const float    size    = pFirst->Size[axis] + pSecond->Size[axis];
            const float    minSize = std::min(MIN_SIZE[axis], ImTrunc(size / 2.0f));
            pFirst->SizeRef[axis]  = std::clamp(pFirst->Size[axis] + pixels, minSize, size - minSize);
            pSecond->SizeRef[axis] = size - pFirst->SizeRef[axis];
            ImGui::MarkIniSettingsDirty();
        }
    } // anonymous namespace

    GamepadState WindowMover::update(const GamepadState& gamepad)
    {
        const GamepadState rest = l2.update(gamepad);
        if (l2.isHeld())
            changeWindow(gamepad);
        return rest;
    }

    void WindowMover::changeWindow(const GamepadState& gamepad)
    {
        const float seconds = ImGui::GetIO().DeltaTime;
        unmovedPart += getStickDirection(gamepad) * MOVE_SPEED * seconds;
        unresizedPart += getDpadDirection(gamepad.buttons) * RESIZE_SPEED * seconds;
        const ImVec2 movedPixels   = takePixels(unmovedPart);
        const ImVec2 resizedPixels = takePixels(unresizedPart);

        if (ImGuiDockNode* pPinned = getPinnedNode())
        {
            moveBorder(pPinned, ImGuiAxis_X, resizedPixels.x);
            moveBorder(pPinned, ImGuiAxis_Y, resizedPixels.y);
            return;
        }

        ImGuiWindow* pWindow = getMovableWindow();
        if (!pWindow)
            return;
        move(pWindow, movedPixels);
        if (canResize(pWindow))
            resize(pWindow, resizedPixels);
    }

    void WindowMover::renderHelp() const
    {
        ImGuiDockNode*     pPinned       = getPinnedNode();
        const ImGuiWindow* pWindow       = getMovableWindow();
        const bool         isPinnedSized = pPinned && (findSplit(pPinned, ImGuiAxis_X) || findSplit(pPinned, ImGuiAxis_Y));
        if (!l2.isHeld() || (!pWindow && !isPinnedSized))
            return;

        beginCornerHelp();
        if (pWindow)
            renderInputHelp("Left stick", "move the window");
        if (isPinnedSized)
            renderInputHelp("D-pad", "resize the pinned tab");
        if (pWindow && canResize(pWindow))
            renderInputHelp("D-pad", "resize the window");
        endCornerHelp();
    }
} // namespace vkBasalt
