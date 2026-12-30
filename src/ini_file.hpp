#ifndef INI_FILE_HPP_INCLUDED
#define INI_FILE_HPP_INCLUDED

#include <istream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vkBasalt
{
    // The .ini files of ReShade. What comes before the first [section] is in the section ""
    class IniFile
    {
    public:
        using Section = std::map<std::string, std::string>;

        static std::optional<IniFile> read(const std::string& path);
        static IniFile                parse(std::istream& text);

        const std::map<std::string, Section>& getSections() const { return sections; }

        // Empty if it doesn't exist
        Section                  getSection(const std::string& name) const;
        std::string              getText(const std::string& section, const std::string& key) const;
        std::vector<std::string> getList(const std::string& section, const std::string& key) const;

        // "a,b" are two items, "a,,b" is one with a comma in it
        static std::vector<std::string> splitList(const std::string& text);

    private:
        std::map<std::string, Section> sections;
    };

} // namespace vkBasalt

#endif // INI_FILE_HPP_INCLUDED
