#include "imgui_overlay.hpp"
#include "config_effects.hpp"
#include "effects/effect_registry.hpp"
#include "params/field_editor.hpp"

#include <algorithm>
#include <functional>
#include <numeric>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr const char* EFFECT_MENU = "effect_context";

        std::vector<std::string> getNames(const std::vector<std::string>& effects, const std::set<size_t>& rows)
        {
            std::vector<std::string> names;
            std::ranges::transform(rows, std::back_inserter(names), [&](size_t row) { return effects[row]; });
            return names;
        }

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

    void ImGuiOverlay::moveEffects(const std::set<size_t>& rows, size_t position)
    {
        const std::vector<std::string> effects       = pEffectRegistry->getSelectedEffects();
        const bool                     isHighlighted = highlightedEffects.contains(*rows.begin());
        const auto                     isMoved       = [&](size_t row) { return rows.contains(row); };

        std::vector<size_t> order(effects.size());
        std::iota(order.begin(), order.end(), 0);
        const auto first = std::stable_partition(order.begin(), order.begin() + position, std::not_fn(isMoved));
        std::stable_partition(order.begin() + position, order.end(), isMoved);

        std::vector<std::string> newEffects;
        std::ranges::transform(order, std::back_inserter(newEffects), [&](size_t row) { return effects[row]; });
        if (newEffects == effects)
            return;

        pEffectRegistry->setSelectedEffects(newEffects);
        markDirty();
        if (isHighlighted)
            highlightedEffects.setRange(newEffects, first - order.begin(), first - order.begin() + rows.size() - 1);
    }

    void ImGuiOverlay::copyEffects(const std::set<size_t>& rows)
    {
        textToCopy = getEffectsText(*pEffectRegistry, getNames(pEffectRegistry->getSelectedEffects(), rows));
    }

    void ImGuiOverlay::pasteEffects(size_t position)
    {
        pasteRequested = true;
        pastePosition  = position;
    }

    // Returns false if there are no effects in the text
    bool ImGuiOverlay::insertCopiedEffects(const std::string& text, std::optional<size_t> wantedPosition)
    {
        const std::vector<std::string> newEffects = createEffects(*pEffectRegistry, text);
        if (newEffects.empty())
            return false;

        std::vector<std::string> effects     = pEffectRegistry->getSelectedEffects();
        const std::set<size_t>&  highlighted = highlightedEffects.getRows();
        const size_t             belowList   = highlighted.empty() ? effects.size() : *highlighted.rbegin() + 1;
        const size_t             position    = std::min(wantedPosition.value_or(belowList), effects.size());
        effects.insert(effects.begin() + position, newEffects.begin(), newEffects.end());
        pEffectRegistry->setSelectedEffects(effects);
        highlightedEffects.setRange(effects, position, position + newEffects.size() - 1);
        applyRequested = true;
        checkEffectHistory();
        return true;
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

    void ImGuiOverlay::updateGamepadOnEffect(size_t row)
    {
        // Otherwise ImGui would also go to the title bar with X, and open the effect with Y
        ImGui::SetKeyOwner(ImGuiKey_GamepadFaceLeft, ImGui::GetItemID());
        ImGui::SetKeyOwner(ImGuiKey_GamepadFaceUp, ImGui::GetItemID());

        if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false))
            highlightedEffects.toggle(row);
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false))
            ImGui::OpenPopup(EFFECT_MENU);
    }

    void ImGuiOverlay::renderEffectMenu(size_t row)
    {
        if (!ImGui::BeginPopupContextItem(EFFECT_MENU))
            return;

        const std::set<size_t>         rows        = highlightedEffects.getRowsFor(row);
        const std::vector<std::string> effectNames = getNames(pEffectRegistry->getSelectedEffects(), rows);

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

        const bool isHighlighted = highlightedEffects.contains(row); // The keys only change highlighted rows
        if (ImGui::MenuItem("Copy", isHighlighted ? "Ctrl+C" : nullptr))
            copyEffects(rows);
        if (ImGui::MenuItem("Paste", isHighlighted ? "Ctrl+V" : nullptr))
            pasteEffects(*rows.rbegin() + 1);
        if (ImGui::MenuItem("Insert effects here..."))
        {
            insertPosition  = static_cast<int>(row);
            inSelectionMode = true;
            pendingAddEffects.clear();
        }
        if (ImGui::MenuItem("Remove", isHighlighted ? "Del" : nullptr))
            removeEffects(rows);

        ImGui::EndPopup();
    }

    // For the empty space below the effects
    void ImGuiOverlay::renderEffectListMenu()
    {
        if (!ImGui::BeginPopupContextWindow("effect_list_context", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
            return;

        if (ImGui::MenuItem("Paste"))
            pasteEffects(pEffectRegistry->getSelectedEffects().size());
        ImGui::EndPopup();
    }
} // namespace vkBasalt
