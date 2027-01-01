#include "param_list.hpp"

#include <string_view>

#include "field_editor.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    namespace
    {
        // Returns true if it's open
        bool renderCategory(const EffectParam& firstParam)
        {
            const int openFlag = firstParam.isCategoryClosed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen;
            return ImGui::CollapsingHeader(firstParam.category.c_str(), openFlag);
        }

        void renderText(const EffectParam& param)
        {
            for (int i = 0; i < param.spacing; i++)
                ImGui::Spacing();
            if (param.text.empty())
                return;

            ImGui::PushTextWrapPos();
            ImGui::TextUnformatted(param.text.c_str());
            ImGui::PopTextWrapPos();
        }

        // Many shaders have an option without choices, only to show a help text
        bool isOnlyText(const EffectParam& param)
        {
            const auto* pInt = dynamic_cast<const IntParam*>(&param);
            return pInt && pInt->uiType == "radio" && pInt->items.empty();
        }

        bool renderParam(EffectParam& param)
        {
            renderText(param);
            return !isOnlyText(param) && renderFieldEditor(param);
        }
    } // anonymous namespace

    bool renderParamList(const std::vector<EffectParam*>& params)
    {
        std::string_view category;
        bool             isCategoryOpen = true;
        bool             hasChanged     = false;
        for (size_t i = 0; i < params.size(); i++)
        {
            EffectParam& param = *params[i];
            if (param.isHidden)
                continue;

            ImGui::PushID(static_cast<int>(i));
            if (param.category != category)
                isCategoryOpen = param.category.empty() || renderCategory(param);
            category = param.category;
            if (isCategoryOpen)
                hasChanged |= renderParam(param);
            ImGui::PopID();
        }
        return hasChanged;
    }
} // namespace vkBasalt
