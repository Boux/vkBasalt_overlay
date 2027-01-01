#include "imgui_overlay.hpp"
#include "ini_file.hpp"
#include "file_browser/file_browser.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* PASTED_PRESET_POPUP = "Import ReShade preset";
        constexpr float       POPUP_WIDTH         = 360.0f;
        constexpr size_t      MAX_VISIBLE_EFFECTS = 12;
        constexpr ImVec4      ERROR_COLOR         = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        constexpr ImVec4      WARNING_COLOR       = ImVec4(1.0f, 0.8f, 0.3f, 1.0f);

        void renderWrappedText(const ImVec4& color, const std::string& text)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::PushTextWrapPos(POPUP_WIDTH);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }

        void renderEffects(const std::vector<ReshadePreset::Effect>& effects)
        {
            const float height = std::min(effects.size(), MAX_VISIBLE_EFFECTS) * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y * 2;
            ImGui::BeginChild("PresetEffects", ImVec2(POPUP_WIDTH, height), ImGuiChildFlags_Borders);
            for (const auto& effect : effects)
            {
                if (effect.isMissing)
                    ImGui::TextColored(ERROR_COLOR, "%s (missing)", effect.name.c_str());
                else
                    ImGui::TextUnformatted(effect.name.c_str());
            }
            ImGui::EndChild();
        }
    } // anonymous namespace

    void ImGuiOverlay::updateClipboard(const GameWindow& gameWindow, bool isPasteKeyPressed)
    {
        if (!textToCopy.empty())
            clipboard.setText(gameWindow, std::exchange(textToCopy, ""));
        if (isPasteKeyPressed || pasteRequested)
            clipboard.startReading(gameWindow);
        pasteRequested = false;

        const std::optional<std::string> text = clipboard.takeText();
        if (!text)
            return;
        if (getFileBrowser().isVisible() && !ImGui::GetIO().WantTextInput)
            return getFileBrowser().goTo(*text);

        const std::optional<size_t> position = std::exchange(pastePosition, std::nullopt);
        std::istringstream stream(*text);
        const IniFile      ini = IniFile::parse(stream);
        if (isReshadePreset(ini))
        {
            pastedPreset = readReshadePreset(ini);
            ImGui::OpenPopup(PASTED_PRESET_POPUP);
            return;
        }

        if (ini.getSection("").contains("effects") && insertCopiedEffects(*text, position))
        {
            showMainView();
            ImGui::SetWindowFocus("Effects");
            return;
        }
        if (position)
        {
            importNotes = {"There are no effects in the clipboard."};
            return;
        }

        ImGuiIO& io = ImGui::GetIO();
        if (inConfigManageMode && !io.WantTextInput)
            importError = "There's no ReShade preset in the clipboard.";

        // For the text field that's being edited, if there's one. It ignores text while Ctrl is held, like right after Ctrl+V
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        io.AddInputCharactersUTF8(text->substr(0, text->find_first_of("\r\n")).c_str());
    }

    void ImGuiOverlay::renderPastedPresetPopup()
    {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal(PASTED_PRESET_POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
            return;

        const size_t effectCount = pastedPreset.effects.size();
        if (effectCount == 0)
            ImGui::TextUnformatted("All effects are turned off in this preset.");
        else
            ImGui::Text("This preset has %zu %s:", effectCount, effectCount == 1 ? "effect" : "effects");
        if (effectCount > 0)
            renderEffects(pastedPreset.effects);
        for (const auto& note : pastedPreset.notes)
            renderWrappedText(WARNING_COLOR, note);

        ImGui::BeginDisabled(effectCount == 0);
        const bool isAccepted = ImGui::Button("Import", ImVec2(80, 0)) || (effectCount > 0 && ImGui::IsKeyPressed(ImGuiKey_Enter));
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(80, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        if (isAccepted)
            importPastedPreset();
        ImGui::EndPopup();
    }

    // It isn't saved until the user chooses a name for it
    void ImGuiOverlay::importPastedPreset()
    {
        switchToConfig(makeUnsavedConfig(pastedPreset, *pEffectRegistry), "");
        ImGui::CloseCurrentPopup();
        ImGui::SetWindowFocus("Effects");
    }

} // namespace vkBasalt
