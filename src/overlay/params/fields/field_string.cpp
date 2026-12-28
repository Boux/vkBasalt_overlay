#include "../field_editor.hpp"
#include "../../../imgui/imgui.h"
#include "../../../imgui/imfilebrowser.h"

#include <climits>
#include <cstdlib>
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
        ImGui::FileBrowser browser{ImGuiFileBrowserFlags_CloseOnEsc};
        std::string        browserOwner;  // The browser is shared, this is the parameter that opened it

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
            {
                browserOwner = owner;
                browser.SetTitle("Select " + p.label);
                browser.SetTypeFilters(p.fileTypes);
                browser.SetPwd(getStartDirectory(p));
                browser.Open();
            }
            if (browserOwner != owner)
                return false;

            browser.Display();
            if (!browser.HasSelected())
                return false;

            p.value = browser.GetSelected().string();
            browser.ClearSelected();
            return true;
        }

        static std::filesystem::path getStartDirectory(const StringParam& p)
        {
            if (!p.value.empty())
                return std::filesystem::path(p.value).parent_path();

            const char* home = std::getenv("HOME");
            return home ? home : "/";
        }
    };

    REGISTER_FIELD_EDITOR(ParamType::String, StringFieldEditor)

} // namespace vkBasalt
