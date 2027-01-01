#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"
#include "params/field_editor.hpp"

#include <algorithm>

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        void resetParameters(EffectRegistry& registry, const std::string& effectName)
        {
            for (auto* param : registry.getParametersForEffect(effectName))
            {
                FieldEditor* editor = FieldEditorFactory::instance().getEditor(param->getType());
                if (editor)
                    editor->resetToDefault(*param);
            }
        }
    } // anonymous namespace

    void ImGuiOverlay::setEffectsEnabled(const std::vector<std::string>& effectNames, bool isEnabled)
    {
        for (const auto& effectName : effectNames)
            pEffectRegistry->setEffectEnabled(effectName, isEnabled);
        markDirty();
    }

    void ImGuiOverlay::resetEffects(const std::vector<std::string>& effectNames)
    {
        const bool hasFailed = std::ranges::any_of(effectNames, [&](const auto& name) { return pEffectRegistry->hasEffectFailed(name); });

        for (const auto& effectName : effectNames)
            pEffectRegistry->resetPreprocessorDefs(effectName);
        if (hasFailed)
            pEffectRegistry->retryFailedEffects();
        for (const auto& effectName : effectNames)
            resetParameters(*pEffectRegistry, effectName);
        markDirty();
    }

    void ImGuiOverlay::removeEffects(const std::set<size_t>& rows)
    {
        std::vector<std::string> effects = pEffectRegistry->getSelectedEffects();
        for (auto row = rows.rbegin(); row != rows.rend(); row++)
            effects.erase(effects.begin() + *row);

        pEffectRegistry->setSelectedEffects(effects);
        markDirty();
    }

    // Right after the row was drawn
    void ImGuiOverlay::updateHighlightedEffects(size_t row)
    {
        const ImGuiIO& io        = ImGui::GetIO();
        const bool     isOpened  = ImGui::IsItemToggledOpen();
        const bool     isClicked = ImGui::IsItemClicked() && !isOpened;

        if (isOpened && !io.KeyCtrl && !io.KeyShift)
            highlightedEffects.clear();
        if (!isClicked || (!io.KeyCtrl && !io.KeyShift))
            return;

        if (io.KeyShift)
            highlightedEffects.extendTo(row);
        else
            highlightedEffects.toggle(row);
        ImGui::SetWindowFocus(); // ImGui doesn't do it for clicks with Ctrl or Shift
    }

    void ImGuiOverlay::renderEffectMenu(size_t row)
    {
        if (!ImGui::BeginPopupContextItem("effect_context"))
            return;

        const std::vector<std::string>& effects = pEffectRegistry->getSelectedEffects();
        const std::set<size_t>          rows    = highlightedEffects.getRowsFor(row);
        std::vector<std::string>        effectNames;
        std::ranges::transform(rows, std::back_inserter(effectNames), [&](size_t i) { return effects[i]; });

        const auto isEnabled = [&](const auto& name) { return pEffectRegistry->isEffectEnabled(name); };
        if (rows.size() > 1)
        {
            ImGui::TextDisabled("%zu effects", rows.size());
            ImGui::Separator();
        }
        if (!std::ranges::all_of(effectNames, isEnabled) && ImGui::MenuItem("Enable"))
            setEffectsEnabled(effectNames, true);
        if (std::ranges::any_of(effectNames, isEnabled) && ImGui::MenuItem("Disable"))
            setEffectsEnabled(effectNames, false);
        if (ImGui::MenuItem("Reset to Defaults"))
            resetEffects(effectNames);

        ImGui::Separator();

        if (ImGui::MenuItem("Insert effects here..."))
        {
            insertPosition  = static_cast<int>(row);
            inSelectionMode = true;
            pendingAddEffects.clear();
        }
        if (ImGui::MenuItem("Remove", highlightedEffects.contains(row) ? "Del" : nullptr))
            removeEffects(rows);

        ImGui::EndPopup();
    }
} // namespace vkBasalt
