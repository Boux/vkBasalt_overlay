#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace vkBasalt
{
    // The rows that the user marked in the list of effects. EffectRegistry calls all effects of the config "selected"
    class HighlightedEffects
    {
    public:
        // Rows are positions in this list, so nothing is highlighted anymore when it changes
        void update(const std::vector<std::string>& currentEffects);

        void toggle(size_t row);
        void extendTo(size_t row);
        void clear() { rows.clear(); }

        // After the user's own change to the list, last is included
        void setRange(const std::vector<std::string>& currentEffects, size_t first, size_t last);

        bool contains(size_t row) const { return rows.contains(row); }

        const std::set<size_t>& getRows() const { return rows; }

        // All highlighted rows if this is one of them, otherwise only this one
        std::set<size_t> getRowsFor(size_t row) const;

    private:
        std::vector<std::string> effects;
        std::set<size_t>         rows;
        size_t                   rangeStart = 0; // Only counts while it's highlighted, otherwise the user can't see where a range starts
    };
} // namespace vkBasalt
