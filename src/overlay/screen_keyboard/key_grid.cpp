#include "key_grid.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <numeric>
#include <string_view>

namespace vkBasalt
{
    namespace
    {
        // All rows of a page need the same number of columns
        KeyRow makeRow(std::string_view characters, KeyPage nextPage)
        {
            KeyRow row;
            std::ranges::transform(characters, std::back_inserter(row), [nextPage](char c) { return GridKey{std::string(1, c), std::string(1, c), nextPage}; });
            return row;
        }

        std::map<KeyPage, std::vector<KeyRow>> makePages()
        {
            using enum KeyPage;
            const GridKey space   = {"Space (Y)", " ", LETTERS, 6};
            const GridKey symbols = {"#+= (R2)", "", SYMBOLS, 2};
            const GridKey letters = {"abc", "", LETTERS, 2};
            return {
                {LETTERS,
                 {makeRow("1234567890", LETTERS),
                  makeRow("qwertyuiop", LETTERS),
                  makeRow("asdfghjkl-", LETTERS),
                  makeRow("zxcvbnm_./", LETTERS),
                  {{"Shift (L2)", "", CAPITALS, 2}, space, symbols}}},
                // Only for one letter
                {CAPITALS,
                 {makeRow("1234567890", LETTERS),
                  makeRow("QWERTYUIOP", LETTERS),
                  makeRow("ASDFGHJKL-", LETTERS),
                  makeRow("ZXCVBNM_./", LETTERS),
                  {{"Shift (L2)", "", LETTERS, 2}, space, symbols}}},
                {SYMBOLS,
                 {makeRow("1234567890", SYMBOLS),
                  makeRow("!\"#$%&'()*", SYMBOLS),
                  makeRow("+,:;<=>?@^", SYMBOLS),
                  makeRow("[]{}\\|`~./", SYMBOLS),
                  {letters, space, letters}}},
                {NUMBERS, {makeRow("123", NUMBERS), makeRow("456", NUMBERS), makeRow("789", NUMBERS), makeRow("-0.", NUMBERS)}},
            };
        }

        int wrapAround(int position, int count)
        {
            return (position + count) % count;
        }
    } // anonymous namespace

    void KeyGrid::open(KeyPage newPage)
    {
        page     = newPage;
        heldPage = std::nullopt;
        row      = getRows().size() / 2;
        column   = getColumnCount() / 2;
    }

    void KeyGrid::hold(std::optional<KeyPage> newPage)
    {
        heldPage = page == KeyPage::NUMBERS ? std::nullopt : newPage;
    }

    void KeyGrid::move(int horizontal, int vertical)
    {
        row = wrapAround(row + vertical, getRows().size());
        if (horizontal == 0)
            return;

        const auto [pKey, firstColumn] = findSelected();
        column                         = wrapAround(horizontal > 0 ? firstColumn + pKey->columns : firstColumn - 1, getColumnCount());
    }

    std::string KeyGrid::pressSelected()
    {
        const GridKey& key = *findSelected().pKey;
        page               = heldPage ? KeyPage::LETTERS : key.nextPage;
        return key.text;
    }

    bool KeyGrid::isSelected(const GridKey& key) const
    {
        return &key == findSelected().pKey;
    }

    const std::vector<KeyRow>& KeyGrid::getRows() const
    {
        static const auto& pages = *new std::map<KeyPage, std::vector<KeyRow>>(makePages()); // Never destroyed, see basalt.cpp
        return pages.at(heldPage.value_or(page));
    }

    int KeyGrid::getColumnCount() const
    {
        const KeyRow& keys = getRows().front();
        return std::accumulate(keys.begin(), keys.end(), 0, [](int count, const GridKey& key) { return count + key.columns; });
    }

    KeyGrid::Place KeyGrid::findSelected() const
    {
        int           nextColumn = 0;
        const KeyRow& keys       = getRows()[row];
        const auto    key        = std::ranges::find_if(keys, [&](const GridKey& key) { return column < (nextColumn += key.columns); });
        return {&*key, nextColumn - key->columns};
    }
} // namespace vkBasalt
