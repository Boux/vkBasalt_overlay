#include "ini_file.hpp"

#include <fstream>

namespace vkBasalt
{
    namespace
    {
        std::string trim(const std::string& text)
        {
            const size_t start = text.find_first_not_of(" \t\r\n");
            if (start == std::string::npos)
                return "";
            return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
        }

        bool isComment(const std::string& line)
        {
            return line[0] == ';' || line[0] == '/' || line[0] == '#';
        }
    } // anonymous namespace

    std::optional<IniFile> IniFile::read(const std::string& path)
    {
        std::ifstream file(path);
        if (!file.is_open())
            return std::nullopt;
        return parse(file);
    }

    IniFile IniFile::parse(std::istream& text)
    {
        IniFile     ini;
        std::string section;
        std::string line;
        while (std::getline(text, line))
        {
            if (line.starts_with("\xEF\xBB\xBF"))
                line.erase(0, 3);
            line = trim(line);
            if (line.empty() || isComment(line))
                continue;

            if (line[0] == '[')
            {
                section = trim(line.substr(1, line.find(']') - 1));
                continue;
            }

            const size_t equals = line.find('=');
            if (equals == std::string::npos)
                continue;

            const std::string value = trim(line.substr(equals + 1));
            auto [entry, isNew]     = ini.sections[section].try_emplace(trim(line.substr(0, equals)), value);
            if (!isNew)
                entry->second += "," + value;
        }
        return ini;
    }

    IniFile::Section IniFile::getSection(const std::string& name) const
    {
        auto found = sections.find(name);
        return found == sections.end() ? Section() : found->second;
    }

    std::string IniFile::getText(const std::string& section, const std::string& key) const
    {
        const Section entries = getSection(section);
        auto          found   = entries.find(key);
        return found == entries.end() ? "" : found->second;
    }

    std::vector<std::string> IniFile::getList(const std::string& section, const std::string& key) const
    {
        return splitList(getText(section, key));
    }

    std::vector<std::string> IniFile::splitList(const std::string& text)
    {
        std::vector<std::string> items;
        std::string              item;
        for (size_t i = 0; i <= text.size(); i++)
        {
            const bool isEnd = i == text.size() || (text[i] == ',' && text[i + 1] != ',');
            if (!isEnd)
            {
                item += text[i];
                i += text[i] == ',';
                continue;
            }

            item = trim(item);
            if (!item.empty())
                items.push_back(item);
            item.clear();
        }
        return items;
    }

} // namespace vkBasalt
