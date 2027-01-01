#include "imgui_overlay.hpp"
#include "settings_manager.hpp"
#include "logger.hpp"

#include <algorithm>
#include <cstring>
#include <functional>

#include "imgui/imgui.h"

namespace vkBasalt
{
    void ImGuiOverlay::saveSettings()
    {
        settingsManager.save();
        settingsSaved = true;
    }

    void ImGuiOverlay::renderSettingsView(const KeyboardState& keyboard)
    {
        ImGui::BeginChild("SettingsContent", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);

        ImGui::Text("Key Bindings");
        ImGui::Separator();
        ImGui::TextDisabled("Click a button and press any key to set binding");

        // Helper lambda to render a keybind button
        // Uses local char buffer for display, updates settingsManager on change
        auto renderKeyBind = [&](const char* label, const char* tooltip,
                                 const std::string& currentKey,
                                 std::function<void(const std::string&)> setter,
                                 int bindingId) {
            ImGui::Text("%s", label);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);
            ImGui::SameLine(150);

            bool isListening = (listeningForKey == bindingId);
            const char* buttonText = isListening ? "Press a key..." : currentKey.c_str();

            if (isListening)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.1f, 1.0f));

            if (ImGui::Button(buttonText, ImVec2(100, 0)))
                listeningForKey = isListening ? 0 : bindingId;

            if (isListening)
                ImGui::PopStyleColor();

            // Capture key if listening
            if (isListening && !keyboard.lastKeyName.empty())
            {
                setter(keyboard.lastKeyName);
                listeningForKey = 0;
                saveSettings();
            }
        };

        renderKeyBind("Toggle Effects:", "Key to enable/disable all effects",
                      settingsManager.getToggleKey(),
                      [](const std::string& key) { settingsManager.setToggleKey(key); }, 1);
        renderKeyBind("Reload Config:", "Key to reload the configuration file",
                      settingsManager.getReloadKey(),
                      [](const std::string& key) { settingsManager.setReloadKey(key); }, 2);
        renderKeyBind("Toggle Overlay:", "Key to show/hide this overlay",
                      settingsManager.getOverlayKey(),
                      [](const std::string& key) { settingsManager.setOverlayKey(key); }, 3);
        renderGamepadShortcut();

        ImGui::Spacing();
        ImGui::Text("Overlay Options");
        ImGui::Separator();

        bool blockInput = settingsManager.getOverlayBlockInput();
        if (ImGui::Checkbox("Block game input while overlay is open (experimental)", &blockInput))
        {
            settingsManager.setOverlayBlockInput(blockInput);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("The mouse only controls the overlay.");
            ImGui::Text("X11: the mouse stays inside the game window until you close the overlay or switch to another window.");
            ImGui::Text("X11: keys don't reach the game while you type in an overlay field.");
            ImGui::Text("Wayland: keys always reach the game.");
            ImGui::EndTooltip();
        }

        bool blockGamepad = settingsManager.getOverlayBlockGamepad();
        if (ImGui::Checkbox("Block gamepad input while overlay is open", &blockGamepad))
        {
            settingsManager.setOverlayBlockGamepad(blockGamepad);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The gamepad only controls the overlay.\nIf the game still reacts to it, turn on Steam Input for this game in Steam.");

        bool autoApply = settingsManager.getAutoApply();
        if (ImGui::Checkbox("Auto-apply Changes", &autoApply))
        {
            settingsManager.setAutoApply(autoApply);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Automatically apply parameter changes after a short delay.\nDisable to require manual Apply button clicks.");

        if (autoApply)
        {
            ImGui::Indent();
            ImGui::Text("Delay:");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Delay before automatically applying changes.\nLower values feel more responsive, higher values reduce stutter.");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120);
            int delayVal = settingsManager.getAutoApplyDelay();
            if (ImGui::SliderInt("##autoApplyDelay", &delayVal, 20, 1000, "%d ms"))
                settingsManager.setAutoApplyDelay(delayVal);
            if (ImGui::IsItemDeactivatedAfterEdit())
                saveSettings();
            ImGui::Unindent();
        }

        ImGui::Spacing();
        ImGui::Text("Startup Behavior");
        ImGui::Separator();

        bool enableOnLaunch = settingsManager.getEnableOnLaunch();
        if (ImGui::Checkbox("Enable Effects on Launch", &enableOnLaunch))
        {
            settingsManager.setEnableOnLaunch(enableOnLaunch);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("If enabled, effects are active when the game starts.\nIf disabled, effects start off and must be toggled on.");

        bool depthCapture = settingsManager.getDepthCapture();
        if (ImGui::Checkbox("Depth Capture (requires restart)", &depthCapture))
        {
            settingsManager.setDepthCapture(depthCapture);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Needed for effects that use how far away things are, like depth of field.\nFollows everything the game draws to find the depth of its world. Turn it off if a game crashes or gets slower.\nChanges require restarting the application.");

        bool hudDetection = settingsManager.getHudDetection();
        if (ImGui::Checkbox("HUD Detection (requires restart)", &hudDetection))
        {
            settingsManager.setHudDetection(hudDetection);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Needed for \"Keep effects off the HUD\". Follows everything the game draws to find its HUD.\nTurn it off if a game crashes or gets slower.\nChanges require restarting the application.");

        ImGui::Spacing();
        ImGui::Text("Debug");
        ImGui::Separator();

        bool showDebugWindow = settingsManager.getShowDebugWindow();
        if (ImGui::Checkbox("Show Debug Window", &showDebugWindow))
        {
            settingsManager.setShowDebugWindow(showDebugWindow);
            Logger::setHistoryEnabled(showDebugWindow);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Show debug window with effect registry data and log output.");

        bool frameRecording = settingsManager.getFrameRecording();
        if (ImGui::Checkbox("Frame Recording (requires restart)", &frameRecording))
        {
            settingsManager.setFrameRecording(frameRecording);
            saveSettings();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Adds a \"Frame\" tab to the debug window that lists what the game draws\nand can show the game without its HUD. Makes the game a bit slower.\nChanges require restarting the application.");

        ImGui::Spacing();
        ImGui::Text("About");
        ImGui::Separator();

        if (ImGui::Button("Patch notes..."))
            patchNotesRequested = true;

        ImGui::EndChild();
    }

} // namespace vkBasalt
