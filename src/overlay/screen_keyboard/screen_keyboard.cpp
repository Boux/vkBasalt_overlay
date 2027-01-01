#include "screen_keyboard.hpp"

#include "../../keyboard_input.hpp"
#include "../gamepad_navigation.hpp"
#include "../top_window.hpp"

#include <algorithm>
#include <cmath>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float          KEY_SIZE         = 3.0f; // Times the size of the font
        constexpr float          KEY_DISTANCE     = 4.0f;
        constexpr float          SCREEN_DISTANCE  = 20.0f;
        constexpr float          REPEAT_DELAY     = 0.35f;
        constexpr float          REPEAT_TIME      = 0.09f;
        constexpr float          MIN_STICK        = 0.5f;
        constexpr GamepadButtons REPEATED_BUTTONS = GamepadButton::DPAD | GamepadButton::X | GamepadButton::L1 | GamepadButton::R1;

        // The one that's being typed into. After typing a number, ImGui still has the text of that slider when it's only moved
        const ImGuiInputTextState* getUsedTextField()
        {
            const bool isTyping = ImGui::GetCurrentContext()->PlatformImeData.WantTextInput;
            return isTyping ? ImGui::GetInputTextState(ImGui::GetActiveID()) : nullptr;
        }

        // ImGui only puts a text field on top of an item when it's a number
        bool isNumber(ImGuiID usedField)
        {
            return ImGui::TempInputIsActive(usedField);
        }

        // The stick moves in steps here, like the D-pad
        GamepadButtons getStickButton(const GamepadState& gamepad)
        {
            const bool isHorizontal = std::abs(gamepad.stickX) > std::abs(gamepad.stickY);
            if (isHorizontal && std::abs(gamepad.stickX) > MIN_STICK)
                return gamepad.stickX < 0.0f ? GamepadButton::LEFT : GamepadButton::RIGHT;
            if (!isHorizontal && std::abs(gamepad.stickY) > MIN_STICK)
                return gamepad.stickY < 0.0f ? GamepadButton::UP : GamepadButton::DOWN;
            return 0;
        }

        std::optional<KeyPage> getHeldPage(GamepadButtons held)
        {
            if (held & GamepadButton::L2)
                return KeyPage::CAPITALS;
            if (held & GamepadButton::R2)
                return KeyPage::SYMBOLS;
            return std::nullopt;
        }

        int getDirection(GamepadButtons pressed, GamepadButtons less, GamepadButtons more)
        {
            return ((pressed & more) != 0) - ((pressed & less) != 0);
        }

        // At the bottom of the screen, or at the top if it would cover the text
        void beginKeyboardWindow()
        {
            const ImVec2 screenSize = ImGui::GetIO().DisplaySize;
            const bool   isAtTop    = ImGui::GetCurrentContext()->PlatformImeData.InputPos.y > screenSize.y / 2;
            const float  y          = isAtTop ? SCREEN_DISTANCE : screenSize.y - SCREEN_DISTANCE;
            beginTopWindow("Keyboard", ImVec2(screenSize.x / 2, y), ImVec2(0.5f, isAtTop ? 0.0f : 1.0f));
        }

        void renderKey(const GridKey& key, bool isSelected, float size)
        {
            const ImVec2 keySize(key.columns * (size + KEY_DISTANCE) - KEY_DISTANCE, size);
            ImGui::PushID(&key);
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(isSelected ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
            ImGui::Button(key.label.c_str(), keySize);
            ImGui::PopStyleColor();
            ImGui::PopID();
        }

        void renderRow(const KeyRow& row, const KeyGrid& grid, float size)
        {
            for (const GridKey& key : row)
            {
                renderKey(key, grid.isSelected(key), size);
                ImGui::SameLine();
            }
            ImGui::NewLine();
        }
    } // anonymous namespace

    GamepadState ScreenKeyboard::update(const GamepadState& gamepad, KeyboardState& keyboard)
    {
        const GamepadButtons pressed  = getPressedButtons(gamepad.buttons | getStickButton(gamepad));
        const bool           isTyping = getUsedTextField();

        // The button that ends the typing mustn't press something else
        ignoredButtons = isTyping ? gamepad.buttons : ignoredButtons & gamepad.buttons;
        if (!isTyping)
            return {gamepad.isConnected, gamepad.buttons & ~ignoredButtons, gamepad.stickX, gamepad.stickY};

        // After typing with a real keyboard, the first button only shows this one again
        if (isVisible)
            type(gamepad.buttons, pressed, keyboard);
        return {gamepad.isConnected};
    }

    GamepadButtons ScreenKeyboard::getPressedButtons(GamepadButtons buttons)
    {
        const GamepadButtons newButtons = buttons & ~lastButtons;
        const float          lastTime   = heldTime;
        heldTime                        = buttons == lastButtons ? heldTime + ImGui::GetIO().DeltaTime : 0.0f;
        lastButtons                     = buttons;

        const bool isRepeated = heldTime > 0.0f && ImGui::CalcTypematicRepeatAmount(lastTime, heldTime, REPEAT_DELAY, REPEAT_TIME) > 0;
        return isRepeated ? buttons & REPEATED_BUTTONS : newButtons;
    }

    void ScreenKeyboard::type(GamepadButtons held, GamepadButtons pressed, KeyboardState& keyboard)
    {
        grid.hold(getHeldPage(held));
        grid.move(getDirection(pressed, GamepadButton::LEFT, GamepadButton::RIGHT), getDirection(pressed, GamepadButton::UP, GamepadButton::DOWN));
        if (pressed & GamepadButton::A)
            keyboard.typedChars += grid.pressSelected();
        if (pressed & GamepadButton::Y)
            keyboard.typedChars += " ";

        keyboard.backspace |= (pressed & GamepadButton::X) != 0;
        keyboard.left |= (pressed & GamepadButton::L1) != 0;
        keyboard.right |= (pressed & GamepadButton::R1) != 0;
        keyboard.enter |= (pressed & (GamepadButton::START | GamepadButton::B)) != 0;
    }

    void ScreenKeyboard::render()
    {
        const ImGuiInputTextState* pField    = getUsedTextField();
        const ImGuiID              lastField = usedField;
        usedField                            = pField ? pField->ID : 0;
        isVisible                            = pField && isGamepadInUse();
        if (pField && usedField != lastField)
            grid.open(isNumber(usedField) ? KeyPage::NUMBERS : KeyPage::LETTERS);
        if (!isVisible)
            return;

        beginKeyboardWindow();
        renderKeys();
        ImGui::TextDisabled("A: type   X: delete");
        ImGui::TextDisabled("L1, R1: move in the text");
        ImGui::TextDisabled("Start, B: close");
        endTopWindow();
    }

    void ScreenKeyboard::renderKeys() const
    {
        const float size  = std::floor(ImGui::GetFontSize() * KEY_SIZE);
        const float width = grid.getColumnCount() * (size + KEY_DISTANCE) - KEY_DISTANCE;
        const float left  = std::max((ImGui::GetWindowWidth() - width) / 2, ImGui::GetCursorPosX());

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(KEY_DISTANCE, KEY_DISTANCE));
        for (const KeyRow& row : grid.getRows())
        {
            ImGui::SetCursorPosX(left);
            renderRow(row, grid, size);
        }
        ImGui::PopStyleVar();
    }

    void allowTypingWithA(const char* label)
    {
        ImGuiContext& context = *ImGui::GetCurrentContext();
        if (context.NavActivateId != 0 && context.NavActivateId == ImGui::GetID(label))
            context.NavActivateFlags = ImGuiActivateFlags_PreferInput;
    }
} // namespace vkBasalt
