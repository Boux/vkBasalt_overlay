#include "../field_editor.hpp"
#include "../../../imgui/imgui.h"
#include "../../file_browser/file_browser.hpp"
#include "../../screen_keyboard/screen_keyboard.hpp"

#include <climits>
#include <cstring>
#include <filesystem>

namespace vkBasalt
{
    class StringFieldEditor : public FieldEditor
    {
    public:
        bool render(EffectParam& param) override
        {
            auto& p = static_cast<StringParam&>(param);
            if (!p.items.empty())
                return renderCombo(p);

            bool typed    = renderTextInput(p);
            bool selected = !p.fileTypes.empty() && renderFileBrowser(p);
            return typed || selected;
        }

        void resetToDefault(EffectParam& param) override
        {
            param.resetToDefault();
        }

    private:
        bool renderCombo(StringParam& p)
        {
            if (!ImGui::BeginCombo(p.label.c_str(), p.value.c_str()))
                return false;

            const std::string previous = p.value;
            for (const auto& item : p.items)
                if (ImGui::Selectable(item.c_str(), item == previous))
                    p.value = item;
            ImGui::EndCombo();
            return p.value != previous;
        }

        bool renderTextInput(StringParam& p)
        {
            char text[PATH_MAX];
            strncpy(text, p.value.c_str(), sizeof(text) - 1);
            text[sizeof(text) - 1] = '\0';
            allowTypingWithA(p.label.c_str());
            ImGui::InputText(p.label.c_str(), text, sizeof(text));

            // Wait until editing is finished, auto-apply would load half-typed paths
            if (!ImGui::IsItemDeactivatedAfterEdit() || p.value == text)
                return false;

            p.value = text;
            return true;
        }

        bool renderFileBrowser(StringParam& p)
        {
            const std::string owner = p.effectName + "." + p.name;
            if (ImGui::Button("Browse..."))
                getFileBrowser().open({.owner     = owner,
                                       .kind      = p.name,
                                       .title     = "Select " + p.label,
                                       .fileTypes = p.fileTypes,
                                       .folder    = std::filesystem::path(p.value).parent_path().string()});

            const std::optional<std::string> path = getFileBrowser().render(owner);
            if (!path)
                return false;

            p.value = *path;
            return true;
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::String, StringFieldEditor)

} // namespace vkBasalt
