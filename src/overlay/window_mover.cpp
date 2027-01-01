#define IMGUI_DEFINE_MATH_OPERATORS
#include "window_mover.hpp"

#include "gamepad_navigation.hpp"
#include "help_marker.hpp"

#include <cmath>

#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr GamepadButtons   DPAD            = GamepadButton::UP | GamepadButton::DOWN | GamepadButton::LEFT | GamepadButton::RIGHT;
        constexpr float            MOVE_SPEED      = 800.0f; // Pixels per second
        constexpr float            RESIZE_SPEED    = 600.0f;
        constexpr ImVec2           MIN_SIZE        = ImVec2(200.0f, 150.0f);
        constexpr float            CORNER_DISTANCE = 20.0f;
        constexpr ImGuiWindowFlags HELP_FLAGS      = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking
                                                | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize;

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
    } // anonymous namespace

    GamepadState WindowMover::update(const GamepadState& gamepad)
    {
        // With other buttons, it's the start of a shortcut like L2+R2+L3+R3
        isActive = (gamepad.buttons & ~DPAD) == GamepadButton::L2;
        if (isActive)
            changeWindow(gamepad);

        // What's still held after L2 was released mustn't go to ImGui
        const ImVec2 stick = getStickDirection(gamepad);
        ignoredButtons     = gamepad.buttons & (isActive ? DPAD : ignoredButtons);
        isStickIgnored     = isActive || (isStickIgnored && !isZero(stick));
        return {gamepad.isConnected, gamepad.buttons & ~ignoredButtons, isStickIgnored ? 0.0f : gamepad.stickX, isStickIgnored ? 0.0f : gamepad.stickY};
    }

    void WindowMover::changeWindow(const GamepadState& gamepad)
    {
        ImGuiWindow* pWindow = getMovableWindow();
        if (!pWindow)
            return;

        const float seconds = ImGui::GetIO().DeltaTime;
        unmovedPart += getStickDirection(gamepad) * MOVE_SPEED * seconds;
        move(pWindow, takePixels(unmovedPart));
        if (!canResize(pWindow))
            return;

        unresizedPart += getDpadDirection(gamepad.buttons) * RESIZE_SPEED * seconds;
        resize(pWindow, takePixels(unresizedPart));
    }

    void WindowMover::renderHelp() const
    {
        const ImGuiWindow* pWindow = getMovableWindow();
        if (!isActive || !pWindow)
            return;

        ImGui::SetNextWindowPos(ImGui::GetIO().DisplaySize - ImVec2(CORNER_DISTANCE, CORNER_DISTANCE), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::Begin("Window mover help", nullptr, HELP_FLAGS);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        renderInputHelp("Left stick", "move the window");
        if (canResize(pWindow))
            renderInputHelp("D-pad", "resize the window");
        ImGui::End();
    }
} // namespace vkBasalt
