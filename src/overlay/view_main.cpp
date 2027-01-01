#include "imgui_overlay.hpp"
#include "depth_finder/depth_finder.hpp"
#include "effects/effect_registry.hpp"
#include "settings_manager.hpp"
#include "config_serializer.hpp"
#include "frame_recorder/frame_recorder.hpp"
#include "params/field_editor.hpp"
#include "logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* HUD_DETECTION_POPUP = "HUD Detection";
        constexpr ImVec4      WARNING_COLOR       = ImVec4(1.0f, 0.8f, 0.3f, 1.0f);

        void renderDepthWarning()
        {
            if (DepthFinder::isEnabled())
                return;

            ImGui::SameLine();
            ImGui::TextColored(WARNING_COLOR, "uses depth");
            if (!ImGui::IsItemHovered())
                return;

            if (settingsManager.getDepthCapture())
                ImGui::SetTooltip("Restart the game to turn on Depth Capture.");
            else
                ImGui::SetTooltip("This effect can use how far away things are.\nWithout Depth Capture (Settings tab) those parts of it do nothing or look wrong.");
        }

        // Render a single preprocessor definition input, returns true if value changed
        void renderPreprocessorDef(PreprocessorDefinition& def, EffectRegistry* registry, const std::string& effectName)
        {
            char valueBuf[64];
            strncpy(valueBuf, def.value.c_str(), sizeof(valueBuf) - 1);
            valueBuf[sizeof(valueBuf) - 1] = '\0';

            ImGui::SetNextItemWidth(80);
            if (ImGui::InputText(def.name.c_str(), valueBuf, sizeof(valueBuf)))
                registry->setPreprocessorDefValue(effectName, def.name, valueBuf);

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
            {
                registry->setPreprocessorDefValue(effectName, def.name, def.defaultValue);
                ImGui::ClearActiveID();
            }

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Default: %s\nDouble-click to reset", def.defaultValue.c_str());

            if (def.value != def.defaultValue)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("(modified)");
            }
        }

    } // anonymous namespace

    void ImGuiOverlay::setHudMasked(bool isMasked)
    {
        pEffectRegistry->setHudMasked(isMasked);
        paramsDirty = true;
        lastChangeTime = std::chrono::steady_clock::now();
    }

    void ImGuiOverlay::renderHudDetectionPopup()
    {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal(HUD_DETECTION_POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
            return;

        ImGui::Text("Keeping effects off the HUD needs HUD Detection, which is off.");
        ImGui::Text("It follows everything the game draws, in every game you start with vkBasalt.");
        ImGui::Text("You can turn it off again in the Settings tab.");
        ImGui::Spacing();
        ImGui::Text("Turn on HUD Detection? You have to restart the game after that.");
        ImGui::Spacing();

        bool isAccepted = ImGui::Button("Yes", ImVec2(80, 0));
        ImGui::SameLine();
        bool isRefused = ImGui::Button("No", ImVec2(80, 0));
        if (isAccepted)
        {
            settingsManager.setHudDetection(true);
            saveSettings();
        }
        if (isAccepted || isRefused)
        {
            setHudMasked(isAccepted);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void ImGuiOverlay::renderHudDetectionWarning()
    {
        if (FrameRecorder::isEnabled())
            return;

        ImGui::PushStyleColor(ImGuiCol_Text, WARNING_COLOR);
        if (settingsManager.needsFrameRecorder())
            ImGui::TextWrapped("Restart the game for this to take effect. Save the config first to keep it on.");
        else
            ImGui::TextWrapped("This does nothing, because HUD Detection is off.");
        ImGui::PopStyleColor();

        if (!settingsManager.needsFrameRecorder() && ImGui::Button("Turn on..."))
            ImGui::OpenPopup(HUD_DETECTION_POPUP);
    }

    void ImGuiOverlay::renderHudMaskOption()
    {
        bool isHudMasked = pEffectRegistry->isHudMasked();
        bool isDetectionOff = !FrameRecorder::isEnabled() && !settingsManager.needsFrameRecorder();
        if (ImGui::Checkbox("Keep effects off the HUD (experimental)", &isHudMasked))
        {
            if (isHudMasked && isDetectionOff)
                ImGui::OpenPopup(HUD_DETECTION_POPUP);
            else
                setHudMasked(isHudMasked);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The game's menus, health bars and texts stay as they are.\nDoesn't work in every game. If the HUD isn't found, it gets the effects too.\nSaved with the config.");
        renderHudDetectionPopup();
        if (!pEffectRegistry->isHudMasked())
            return;

        bool showsBehindHud = pEffectRegistry->showsEffectsBehindHud();
        ImGui::Indent();
        if (ImGui::Checkbox("Show effects behind the HUD", &showsBehindHud))
            pEffectRegistry->setEffectsBehindHud(showsBehindHud);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("You see the effects through see-through menus and panels.\nThe HUD is drawn three times for this. Turn it off if the game gets slower or the HUD looks wrong.\nSaved with the config.");

        bool adjustsToColors = pEffectRegistry->adjustsToColorCorrection();
        if (ImGui::Checkbox("Adjust to the game's color correction", &adjustsToColors))
            pEffectRegistry->setAdjustToColorCorrection(adjustsToColors);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Some games change the brightness or colors of the whole picture after drawing the HUD.\nTurn this off if effects are missing or the HUD looks wrong.\nSaved with the config.");
        ImGui::Unindent();

        renderHudDetectionWarning();
    }

    void ImGuiOverlay::renderSaveResult()
    {
        if (!saveFailed && ImGui::GetTime() >= showSavedUntil)
            return;

        ImGui::SameLine();
        if (!saveFailed)
        {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "Saved");
            return;
        }

        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Not saved");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Couldn't write to %s", ConfigSerializer::getConfigsDir().c_str());
    }

    void ImGuiOverlay::renderImportNotes()
    {
        if (importNotes.empty())
            return;

        ImGui::PushStyleColor(ImGuiCol_Text, WARNING_COLOR);
        for (const auto& note : importNotes)
            ImGui::TextWrapped("%s", note.c_str());
        ImGui::PopStyleColor();
        if (ImGui::SmallButton("OK"))
            importNotes.clear();
    }

    void ImGuiOverlay::showMainView()
    {
        inSelectionMode = false;
        inConfigManageMode = false;
        insertPosition = -1;
        addEffectsSearch[0] = '\0';
        pendingAddEffects.clear();
        importError.clear();
    }

    void ImGuiOverlay::renderMainView(const KeyboardState& keyboard)
    {
        if (!pEffectRegistry)
            return;

        // Get a mutable copy of selected effects for this frame
        std::vector<std::string> selectedEffects = pEffectRegistry->getSelectedEffects();

        // Normal mode - show config and effect controls

        // Config section with title
        ImGui::Text("Config:");
        ImGui::SameLine();

        // Initialize config name once - only pre-fill for user configs from configs folder
        static bool nameInitialized = false;
        bool isUserConfig = state.configPath.find("/configs/") != std::string::npos;
        if (!nameInitialized && isUserConfig && !state.configName.empty())
        {
            std::string name = state.configName;
            if (name.ends_with(".conf"))
                name = name.substr(0, name.size() - 5);
            strncpy(saveConfigName, name.c_str(), sizeof(saveConfigName) - 1);
        }
        nameInitialized = true;

        ImGui::SetNextItemWidth(120);
        ImGui::InputTextWithHint("##configname", "Config name", saveConfigName, sizeof(saveConfigName));

        ImGui::SameLine();
        ImGui::BeginDisabled(saveConfigName[0] == '\0');
        if (ImGui::Button("Save"))
            saveCurrentConfig();
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("..."))
            inConfigManageMode = true;
        renderSaveResult();
        renderImportNotes();
        ImGui::Separator();

        bool effectsOn = state.effectsEnabled;
        if (ImGui::Checkbox(effectsOn ? "Effects ON" : "Effects OFF", &effectsOn))
            toggleEffectsRequested = true;
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", settingsManager.getToggleKey().c_str());
        renderHudMaskOption();
        ImGui::Separator();

        // Add Effects button
        if (ImGui::Button("Add Effects..."))
        {
            inSelectionMode = true;
            insertPosition = -1;  // Append to end
            pendingAddEffects.clear();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(selectedEffects.empty());
        if (ImGui::Button("Clear All"))
        {
            selectedEffects.clear();
            pEffectRegistry->clearSelectedEffects();
            paramsDirty = true;
            lastChangeTime = std::chrono::steady_clock::now();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Right-click a slider to type a number.\nHold Shift while dragging for small changes.\nDouble-click to go back to the default.");
        ImGui::Separator();

        // Scrollable effect list (reserve space for footer controls)
        float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetStyle().ItemSpacing.y;
        ImGui::BeginChild("EffectList", ImVec2(0, -footerHeight), false);

        // Show selected effects with their parameters
        float itemHeight = ImGui::GetFrameHeightWithSpacing();

        // Reset drag target each frame
        dragTargetIndex = -1;

        for (size_t i = 0; i < selectedEffects.size(); i++)
        {
            const std::string& effectName = selectedEffects[i];
            ImGui::PushID(static_cast<int>(i));

            // Highlight drop target
            bool isDropTarget = isDragging && dragSourceIndex != static_cast<int>(i);
            if (isDropTarget)
            {
                ImVec2 rowMin = ImGui::GetCursorScreenPos();
                ImVec2 rowMax = ImVec2(rowMin.x + ImGui::GetContentRegionAvail().x, rowMin.y + itemHeight);
                if (ImGui::IsMouseHoveringRect(rowMin, rowMax))
                {
                    dragTargetIndex = static_cast<int>(i);
                    ImGui::GetWindowDrawList()->AddRectFilled(rowMin, rowMax, IM_COL32(100, 100, 255, 50));
                }
            }

            // Check if effect failed to compile
            bool effectFailed = pEffectRegistry ? pEffectRegistry->hasEffectFailed(effectName) : false;
            std::string effectError = effectFailed && pEffectRegistry ? pEffectRegistry->getEffectError(effectName) : "";

            // Checkbox to enable/disable effect (read/write via registry)
            // Disabled for failed effects
            if (effectFailed)
                ImGui::BeginDisabled();

            bool effectEnabled = pEffectRegistry ? pEffectRegistry->isEffectEnabled(effectName) : true;
            if (ImGui::Checkbox("##enabled", &effectEnabled))
            {
                if (pEffectRegistry)
                    pEffectRegistry->setEffectEnabled(effectName, effectEnabled);
                paramsDirty = true;
                lastChangeTime = std::chrono::steady_clock::now();
            }

            if (effectFailed)
                ImGui::EndDisabled();

            ImGui::SameLine();

            // Show failed effects in red
            if (effectFailed)
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));

            const bool isMissing = pEffectRegistry->isEffectMissing(effectName);
            bool treeOpen = ImGui::TreeNode("effect", "%s%s", effectName.c_str(), isMissing ? " (missing)" : effectFailed ? " (FAILED)" : "");

            if (effectFailed)
                ImGui::PopStyleColor();

            // Drag from tree node header for reordering
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
            {
                if (!isDragging)
                {
                    isDragging = true;
                    dragSourceIndex = static_cast<int>(i);
                }
            }

            // Right-click context menu
            if (ImGui::BeginPopupContextItem("effect_context"))
            {
                // Toggle ON/OFF
                if (ImGui::MenuItem(effectEnabled ? "Disable" : "Enable"))
                {
                    if (pEffectRegistry)
                    {
                        pEffectRegistry->setEffectEnabled(effectName, !effectEnabled);
                        paramsDirty = true;
                        lastChangeTime = std::chrono::steady_clock::now();
                    }
                }

                // Reset to defaults
                if (ImGui::MenuItem("Reset to Defaults"))
                {
                    pEffectRegistry->resetPreprocessorDefs(effectName);
                    if (effectFailed)
                        pEffectRegistry->retryFailedEffects();
                    for (auto* param : pEffectRegistry->getParametersForEffect(effectName))
                    {
                        FieldEditor* editor = FieldEditorFactory::instance().getEditor(param->getType());
                        if (editor)
                            editor->resetToDefault(*param);
                    }
                    paramsDirty = true;
                    lastChangeTime = std::chrono::steady_clock::now();
                }

                ImGui::Separator();

                // Insert effects here
                if (ImGui::MenuItem("Insert effects here..."))
                {
                    insertPosition = static_cast<int>(i);
                    inSelectionMode = true;
                    pendingAddEffects.clear();
                }

                // Remove effect
                if (ImGui::MenuItem("Remove"))
                {
                    selectedEffects.erase(selectedEffects.begin() + i);
                    pEffectRegistry->setSelectedEffects(selectedEffects);
                    paramsDirty = true;
                    lastChangeTime = std::chrono::steady_clock::now();
                }

                ImGui::EndPopup();
            }

            if (isMissing)
                renderMissingEffect(effectName);
            else if (pEffectRegistry->readsEffectDepth(effectName))
                renderDepthWarning();

            ImGui::PopID();

            if (!treeOpen)
                continue;

            // Show error for failed effects
            if (effectFailed)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
                ImGui::TextWrapped("Error: %s", effectError.c_str());
                ImGui::PopStyleColor();
                ImGui::TextDisabled("Click Apply or press %s to try again", settingsManager.getReloadKey().c_str());
            }

            // Show preprocessor definitions first (ReShade effects only)
            if (pEffectRegistry)
            {
                auto& defs = pEffectRegistry->getPreprocessorDefs(effectName);
                if (!defs.empty())
                {
                    // Draw background rect behind preprocessor section using channels
                    ImVec2 startPos = ImGui::GetCursorScreenPos();
                    float contentWidth = ImGui::GetContentRegionAvail().x;
                    ImDrawList* drawList = ImGui::GetWindowDrawList();
                    drawList->ChannelsSplit(2);
                    drawList->ChannelsSetCurrent(1);  // Foreground for content

                    if (ImGui::TreeNode("preprocessor", "Preprocessor (%zu)", defs.size()))
                    {
                        ImGui::TextDisabled("Click Apply or press %s to recompile", settingsManager.getReloadKey().c_str());

                        for (size_t defIdx = 0; defIdx < defs.size(); defIdx++)
                        {
                            ImGui::PushID(static_cast<int>(defIdx + 1000));
                            renderPreprocessorDef(defs[defIdx], pEffectRegistry, effectName);
                            ImGui::PopID();
                        }
                        ImGui::TreePop();
                    }

                    // Draw background rect on channel 0 (behind content)
                    ImVec2 endPos = ImGui::GetCursorScreenPos();
                    drawList->ChannelsSetCurrent(0);  // Background
                    drawList->AddRectFilled(
                        startPos,
                        ImVec2(startPos.x + contentWidth, endPos.y),
                        IM_COL32(0, 0, 0, 128),  // 50% opacity black
                        0.0f);
                    drawList->ChannelsMerge();
                }
            }

            // Show parameters for this effect
            auto effectParams = pEffectRegistry->getParametersForEffect(effectName);
            for (size_t paramIdx = 0; paramIdx < effectParams.size(); paramIdx++)
            {
                ImGui::PushID(static_cast<int>(paramIdx));
                if (renderFieldEditor(*effectParams[paramIdx]))
                {
                    if (effectFailed)
                        pEffectRegistry->retryFailedEffects();
                    paramsDirty = true;
                    lastChangeTime = std::chrono::steady_clock::now();
                }
                ImGui::PopID();
            }

            ImGui::TreePop();
        }

        // Handle drag end and reorder
        if (isDragging)
        {
            // Show floating tooltip with dragged effect name
            ImGui::SetTooltip("Moving: %s", selectedEffects[dragSourceIndex].c_str());

            // Check if mouse released
            if (!ImGui::IsMouseDown(0))
            {
                if (dragTargetIndex >= 0 && dragTargetIndex != dragSourceIndex)
                {
                    // Move the effect from source to target
                    std::string moving = selectedEffects[dragSourceIndex];
                    selectedEffects.erase(selectedEffects.begin() + dragSourceIndex);
                    selectedEffects.insert(selectedEffects.begin() + dragTargetIndex, moving);
                    pEffectRegistry->setSelectedEffects(selectedEffects);
                    paramsDirty = true;
                    lastChangeTime = std::chrono::steady_clock::now();
                }
                isDragging = false;
                dragSourceIndex = -1;
                dragTargetIndex = -1;
            }
        }

        ImGui::EndChild();

        ImGui::Separator();
        bool autoApplyVal = settingsManager.getAutoApply();
        if (ImGui::Checkbox("Apply automatically", &autoApplyVal))
        {
            settingsManager.setAutoApply(autoApplyVal);
            saveSettings();
        }
        float applyWidth = ImGui::CalcTextSize("Apply").x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SameLine(ImGui::GetWindowWidth() - applyWidth - ImGui::GetStyle().WindowPadding.x);

        // Apply button is always clickable
        if (ImGui::Button("Apply"))
        {
            pEffectRegistry->retryFailedEffects();
            applyRequested = true;
            paramsDirty = false;
        }
        // Note: Auto-apply is handled globally in imgui_overlay.cpp
    }

} // namespace vkBasalt
