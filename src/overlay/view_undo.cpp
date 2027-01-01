#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        // A number that was typed into a slider only reaches the parameter in the next frame
        constexpr int FRAMES_TO_CHECK = 2;

        // Typing a text or dragging a slider is one step
        bool isEditing()
        {
            return ImGui::IsAnyItemActive() && ImGui::GetCurrentContext()->ActiveIdHasBeenEditedBefore;
        }

        // Inside of the effects window
        bool canUseKeys()
        {
            const bool isTypingElsewhere = ImGui::IsAnyItemActive() && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
            return !isTypingElsewhere && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
        }
    } // anonymous namespace

    void ImGuiOverlay::checkEffectHistory()
    {
        historyChecks = FRAMES_TO_CHECK;
    }

    // After everything that can change the effects in this frame
    void ImGuiOverlay::updateEffectHistory(const KeyboardState& keyboard)
    {
        if (!pEffectRegistry || !state.config)
            return;

        const bool isKeyPressed = keyboard.undo || keyboard.redo;
        if (isKeyPressed && !inSelectionMode && canUseKeys())
        {
            undoRequested = keyboard.undo;
            redoRequested = keyboard.redo;
            if (ImGui::IsAnyItemActive())
                checkEffectHistory();
            ImGui::ClearActiveID(); // What was typed until now is the step that's undone
        }

        // The first click of a double-click can already move a slider
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && lastClickMadeStep)
            effectHistory.joinLastStep();
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            lastClickMadeStep = false;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Left) || (!keyboard.lastKeyName.empty() && !isKeyPressed) || isGamepadPressed() || screenKeyboard.isOpen())
            checkEffectHistory();

        // The registry still has the old effects while something is pending
        if (pendingConfig || pendingSnapshot || isEditing())
            return;

        if (historyChecks > 0)
        {
            historyChecks--;
            lastClickMadeStep |= effectHistory.update(*pEffectRegistry, state.config, saveConfigName);
        }
        if (historyChecks > 0 || (!undoRequested && !redoRequested))
            return;

        pendingSnapshot = undoRequested ? effectHistory.undo() : effectHistory.redo();
        undoRequested   = false;
        redoRequested   = false;
        if (!pendingSnapshot)
            return;

        saveConfigName[pendingSnapshot->configName.copy(saveConfigName, sizeof(saveConfigName) - 1)] = '\0';
        importNotes.clear();
        showMainView();
    }
} // namespace vkBasalt
