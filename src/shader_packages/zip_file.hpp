#ifndef ZIP_FILE_HPP_INCLUDED
#define ZIP_FILE_HPP_INCLUDED

#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace vkBasalt
{
    struct ZipEntry
    {
        std::string path;
        uint32_t    compressedSize = 0;
        uint32_t    size           = 0;
        uint32_t    headerOffset   = 0;
        uint16_t    compression    = 0;
    };

    // Reads the .zip files that GitHub makes. Encrypted files and zip64 aren't supported
    class ZipFile
    {
    public:
        static std::optional<ZipFile> open(const std::string& path);

        const std::vector<ZipEntry>& getEntries() const { return entries; }

        std::optional<std::string> read(const ZipEntry& entry);

    private:
        std::ifstream         file;
        std::vector<ZipEntry> entries;

        std::string readBytes(uint64_t offset, size_t size);
        bool        readEntries();
    };

} // namespace vkBasalt

#endif // ZIP_FILE_HPP_INCLUDED
