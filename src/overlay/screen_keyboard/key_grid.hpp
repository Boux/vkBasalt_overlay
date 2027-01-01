#pragma once

#include <optional>
#include <string>
#include <vector>

namespace vkBasalt
{
    enum class KeyPage
    {
        LETTERS,
        CAPITALS,
        SYMBOLS,
        NUMBERS,
    };

    struct GridKey
    {
        std::string label;
        std::string text;  // What it types. Empty for keys that only change the page
        KeyPage     nextPage;
        int         columns = 1;
    };

    using KeyRow = std::vector<GridKey>;

    // The keys of the on-screen keyboard, and which one is selected
    class KeyGrid
    {
    public:
        // Selects the key in the middle
        void open(KeyPage newPage);

        // Shows another page for now, or the last one again without a value. Numbers only have one page
        void hold(std::optional<KeyPage> newPage);

        // By one key, or not at all with 0. The last key is next to the first one
        void move(int horizontal, int vertical);

        // Returns what it types
        std::string pressSelected();

        bool                       isSelected(const GridKey& key) const;
        const std::vector<KeyRow>& getRows() const;
        int                        getColumnCount() const;

    private:
        struct Place
        {
            const GridKey* pKey;
            int            firstColumn;
        };

        Place findSelected() const;

        KeyPage                page = KeyPage::LETTERS;
        std::optional<KeyPage> heldPage;
        int                    row    = 0;
        int                    column = 0;
    };
} // namespace vkBasalt
