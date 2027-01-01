#ifndef ITEMS_FIELD_HPP_INCLUDED
#define ITEMS_FIELD_HPP_INCLUDED

#include <string>
#include <vector>

namespace vkBasalt
{
    // A list to choose from, the value is the position in it. Returns true if the value changed.
    bool renderItemsField(const std::string& label, int& value, const std::vector<std::string>& items);
} // namespace vkBasalt

#endif // ITEMS_FIELD_HPP_INCLUDED
