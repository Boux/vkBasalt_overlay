#include "shader_packages/zip_file.hpp"

#include <algorithm>

#include "stb_image.h"

namespace vkBasalt
{
    namespace
    {
        // https://pkware.cachefly.net/webdocs/casestudies/APPNOTE.TXT
        constexpr size_t END_RECORD_SIZE   = 22;
        constexpr size_t MAX_COMMENT_SIZE  = 65535;
        constexpr size_t ENTRY_SIZE        = 46;
        constexpr size_t LOCAL_HEADER_SIZE = 30;

        constexpr uint16_t STORED   = 0;
        constexpr uint16_t DEFLATED = 8;

        // The biggest shader or texture has a few MB. A broken file could claim 4 GB
        constexpr uint32_t MAX_FILE_SIZE = 256u << 20;

        // The caller has to check the size
        uint16_t get16(const std::string& bytes, size_t offset)
        {
            const auto* data = reinterpret_cast<const uint8_t*>(bytes.data()) + offset;
            return data[0] | data[1] << 8;
        }

        uint32_t get32(const std::string& bytes, size_t offset)
        {
            return get16(bytes, offset) | static_cast<uint32_t>(get16(bytes, offset + 2)) << 16;
        }
    } // anonymous namespace

    std::optional<ZipFile> ZipFile::open(const std::string& path)
    {
        ZipFile zip;
        zip.file.open(path, std::ios::binary);
        if (!zip.file.is_open() || !zip.readEntries())
            return std::nullopt;
        return zip;
    }

    // Returns fewer bytes at the end of the file
    std::string ZipFile::readBytes(uint64_t offset, size_t size)
    {
        std::string bytes(size, '\0');
        file.clear();
        file.seekg(offset);
        file.read(bytes.data(), size);
        bytes.resize(std::max<std::streamsize>(file.gcount(), 0));
        return bytes;
    }

    bool ZipFile::readEntries()
    {
        file.seekg(0, std::ios::end);
        const uint64_t    fileSize = file.tellg();
        const uint64_t    endSize  = std::min<uint64_t>(fileSize, END_RECORD_SIZE + MAX_COMMENT_SIZE);
        const std::string end      = readBytes(fileSize - endSize, endSize);
        const size_t      record   = end.rfind("PK\5\6");
        if (record == std::string::npos || record + END_RECORD_SIZE > end.size())
            return false;

        const uint32_t directorySize   = get32(end, record + 12);
        const uint32_t directoryOffset = get32(end, record + 16);
        if (directorySize > fileSize)
            return false;

        const std::string directory = readBytes(directoryOffset, directorySize);
        for (size_t i = 0; i + ENTRY_SIZE <= directory.size();)
        {
            if (directory.compare(i, 4, "PK\1\2") != 0)
                return false;

            const size_t nameSize = get16(directory, i + 28);
            ZipEntry     entry;
            entry.compression    = get16(directory, i + 10);
            entry.compressedSize = get32(directory, i + 20);
            entry.size           = get32(directory, i + 24);
            entry.headerOffset   = get32(directory, i + 42);
            entry.path           = directory.substr(i + ENTRY_SIZE, nameSize);
            entries.push_back(entry);
            i += ENTRY_SIZE + nameSize + get16(directory, i + 30) + get16(directory, i + 32);
        }
        return !entries.empty();
    }

    std::optional<std::string> ZipFile::read(const ZipEntry& entry)
    {
        if (entry.size > MAX_FILE_SIZE || entry.compressedSize > MAX_FILE_SIZE)
            return std::nullopt;

        const std::string header = readBytes(entry.headerOffset, LOCAL_HEADER_SIZE);
        if (header.size() != LOCAL_HEADER_SIZE || !header.starts_with("PK\3\4"))
            return std::nullopt;

        const uint64_t    dataOffset = uint64_t(entry.headerOffset) + LOCAL_HEADER_SIZE + get16(header, 26) + get16(header, 28);
        const std::string data       = readBytes(dataOffset, entry.compressedSize);
        if (data.size() != entry.compressedSize)
            return std::nullopt;

        if (entry.compression == STORED)
            return data;
        if (entry.compression != DEFLATED)
            return std::nullopt;

        std::string content(entry.size, '\0');
        const int   size = stbi_zlib_decode_noheader_buffer(content.data(), content.size(), data.data(), data.size());
        if (size < 0 || static_cast<uint32_t>(size) != entry.size)
            return std::nullopt;
        return content;
    }

} // namespace vkBasalt
