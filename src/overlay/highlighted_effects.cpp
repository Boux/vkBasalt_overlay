#include "highlighted_effects.hpp"

#include <algorithm>
#include <ranges>

namespace vkBasalt
{
    void HighlightedEffects::update(const std::vector<std::string>& currentEffects)
    {
        if (effects == currentEffects)
            return;

        effects = currentEffects;
        rows.clear();
    }

    void HighlightedEffects::toggle(size_t row)
    {
        if (rows.erase(row))
            return;

        rows.insert(row);
        rangeStart = row;
    }

    void HighlightedEffects::extendTo(size_t row)
    {
        if (!contains(rangeStart))
            rangeStart = rows.empty() ? row : *rows.begin();

        const auto [first, last] = std::minmax(rangeStart, row);
        const auto range         = std::views::iota(first, last + 1);
        rows                     = std::set<size_t>(range.begin(), range.end());
    }

    std::set<size_t> HighlightedEffects::getRowsFor(size_t row) const
    {
        return contains(row) ? rows : std::set<size_t>{row};
    }
} // namespace vkBasalt
