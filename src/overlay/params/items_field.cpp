#include "items_field.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    bool renderItemsField(const std::string& label, int& value, const std::vector<std::string>& items)
    {
        std::string itemsStr;
        for (const auto& item : items)
            itemsStr += item + '\0';
        itemsStr += '\0';
        return ImGui::Combo(label.c_str(), &value, itemsStr.c_str());
    }
} // namespace vkBasalt
