#include "gamepad_navigation.hpp"

#include "../keyboard_input.hpp"

#include <algorithm>
#include <iterator>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float       DEAD_ZONE = 0.25f; // Sticks are never exactly in the middle
        constexpr const char* TABS[]    = {"Effects", "Shaders", "Settings", "Diagnostics"};

        struct ButtonKey
        {
            GamepadButtons button;
            ImGuiKey       key;
        };

        constexpr ButtonKey BUTTON_KEYS[] = {
            {GamepadButton::A, ImGuiKey_GamepadFaceDown},    {GamepadButton::B, ImGuiKey_GamepadFaceRight},
            {GamepadButton::X, ImGuiKey_GamepadFaceLeft},    {GamepadButton::Y, ImGuiKey_GamepadFaceUp},
            {GamepadButton::L1, ImGuiKey_GamepadL1},         {GamepadButton::R1, ImGuiKey_GamepadR1},
            {GamepadButton::SELECT, ImGuiKey_GamepadBack},   {GamepadButton::START, ImGuiKey_GamepadStart},
            {GamepadButton::UP, ImGuiKey_GamepadDpadUp},     {GamepadButton::DOWN, ImGuiKey_GamepadDpadDown},
            {GamepadButton::LEFT, ImGuiKey_GamepadDpadLeft}, {GamepadButton::RIGHT, ImGuiKey_GamepadDpadRight},
        };

        bool wasGamepadUsedLast = false;

        float getStrength(float stickPosition)
        {
            return std::max(std::abs(stickPosition) - DEAD_ZONE, 0.0f) / (1.0f - DEAD_ZONE);
        }

        void sendStick(float position, ImGuiKey lessKey, ImGuiKey moreKey)
        {
            const float strength = getStrength(position);
            ImGui::GetIO().AddKeyAnalogEvent(lessKey, strength > 0.0f && position < 0.0f, position < 0.0f ? strength : 0.0f);
            ImGui::GetIO().AddKeyAnalogEvent(moreKey, strength > 0.0f && position > 0.0f, position > 0.0f ? strength : 0.0f);
        }

        // The tab that the gamepad is in
        const char* const* getFocusedTab()
        {
            const ImGuiWindow* pWindow = ImGui::GetCurrentContext()->NavWindow;
            return std::find_if(std::begin(TABS), std::end(TABS), [&](const char* name) { return pWindow && pWindow->RootWindow == ImGui::FindWindowByName(name); });
        }

        const char* getVisibleTab()
        {
            const auto isVisible = [](const char* name) {
                const ImGuiWindow* pWindow = ImGui::FindWindowByName(name);
                return pWindow && (!pWindow->DockIsActive || pWindow->DockTabIsVisible);
            };
            const auto tab = std::find_if(std::begin(TABS), std::end(TABS), isVisible);
            return tab == std::end(TABS) ? TABS[0] : *tab;
        }

        // After a click next to the overlay, ImGui has no window for the gamepad
        bool isFocusLost()
        {
            const ImGuiWindow* pWindow = ImGui::GetCurrentContext()->NavWindow;
            return !pWindow || pWindow->RootWindow->Flags & ImGuiWindowFlags_NoNavFocus;
        }
    } // anonymous namespace

    GamepadState GamepadNavigation::filter(const GamepadState& gamepad)
    {
        isTouched = gamepad.buttons != 0 || getStrength(gamepad.stickX) > 0.0f || getStrength(gamepad.stickY) > 0.0f;
        isIgnoring &= gamepad.buttons != 0;
        return isIgnoring ? GamepadState{gamepad.isConnected} : gamepad;
    }

    void GamepadNavigation::sendToImGui(const GamepadState& gamepad)
    {
        isBusy = ImGui::IsAnyItemActive() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);

        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
        if (gamepad.isConnected)
            io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

        const GamepadButtons buttons = replaceWithBigSteps(gamepad.buttons);
        for (const auto& [button, key] : BUTTON_KEYS)
            io.AddKeyEvent(key, buttons & button);
        sendStick(gamepad.stickX, ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight);
        sendStick(gamepad.stickY, ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown);
    }

    // L1 and R1 change the tab, but on a slider they're one step to the left or right. ImGui makes it 10 times as big with R1
    GamepadButtons GamepadNavigation::replaceWithBigSteps(GamepadButtons buttons)
    {
        const GamepadButtons pressed    = buttons & ~lastButtons & (GamepadButton::L1 | GamepadButton::R1);
        const bool           isOnSlider = ImGui::IsAnyItemActive() && isGamepadOnItem(ImGui::GetActiveID());
        lastButtons = buttons;
        stepButtons = (stepButtons & buttons) | (isOnSlider ? pressed : 0);

        const GamepadButtons step  = stepButtons & pressed;
        const GamepadButtons left  = step & GamepadButton::L1 ? GamepadButton::LEFT | GamepadButton::R1 : 0;
        const GamepadButtons right = step & GamepadButton::R1 ? GamepadButton::RIGHT | GamepadButton::R1 : 0;
        return (buttons & ~stepButtons) | left | right;
    }

    void GamepadNavigation::updateUsedDevice(const KeyboardState& keyboard)
    {
        const ImGuiIO& io          = ImGui::GetIO();
        const bool     isMouseUsed = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || io.MouseWheel != 0.0f || ImGui::IsAnyMouseDown();
        const bool     isOtherUsed = isMouseUsed || !keyboard.lastKeyName.empty();
        wasGamepadUsedLast = isTouched || (wasGamepadUsedLast && !isOtherUsed);
    }

    bool GamepadNavigation::isBackPressed() const
    {
        return !isBusy && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
    }

    bool GamepadNavigation::isDonePressed() const
    {
        return !isBusy && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false);
    }

    void updateFocusedTab()
    {
        if (isGamepadPressed() && isFocusLost())
            ImGui::SetWindowFocus(getVisibleTab());

        // X selects effects. Without this, it would go to the title bar everywhere else
        ImGui::GetCurrentContext()->NavWindowingToggleLayer = false;

        // Together with X, they change the window
        const int direction = int(ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) - int(ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false));
        if (direction == 0 || ImGui::IsAnyItemActive() || ImGui::IsKeyDown(ImGuiKey_GamepadFaceLeft) || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
            return;

        const auto tab = getFocusedTab();
        if (tab == std::end(TABS))
            return;
        const int count = std::size(TABS);
        ImGui::SetWindowFocus(TABS[(tab - std::begin(TABS) + direction + count) % count]);
    }

    bool isGamepadInUse()
    {
        return wasGamepadUsedLast;
    }

    std::string addButtonHint(const char* label, const char* button)
    {
        return wasGamepadUsedLast ? std::string(label) + " (" + button + ")###" + label : label;
    }

    bool isCancelPressed()
    {
        return ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
    }

    bool isGamepadPressed()
    {
        return std::any_of(std::begin(BUTTON_KEYS), std::end(BUTTON_KEYS), [](const ButtonKey& button) { return ImGui::IsKeyPressed(button.key, false); });
    }

    bool isGamepadOnItem(unsigned int itemId)
    {
        return ImGui::GetActiveID() == itemId && ImGui::GetCurrentContext()->ActiveIdSource == ImGuiInputSource_Gamepad;
    }
} // namespace vkBasalt
