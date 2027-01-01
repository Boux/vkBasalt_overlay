#include "lut_cube.hpp"

#include <algorithm>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace vkBasalt
{
    namespace
    {
        void readTripel(std::istringstream& stream, float (&tripel)[3])
        {
            if (!(stream >> tripel[0] >> tripel[1] >> tripel[2]))
                throw std::runtime_error("LUT file has an invalid line: " + stream.str());
        }
    } // anonymous namespace

    LutCube::LutCube()
    {
    }
    LutCube::LutCube(const std::string& file)
    {
        std::ifstream cubeStream(file);
        if (!cubeStream.good())
            throw std::runtime_error("couldn't open LUT file: " + file);

        std::string line;

        while (std::getline(cubeStream, line))
        {
            parseLine(line);
        }

        if (colors.empty())
            throw std::runtime_error("LUT file has no LUT_3D_SIZE or LUT_1D_SIZE: " + file);
        if (nextColor != colors.size())
            throw std::runtime_error("LUT file has " + std::to_string(nextColor / 4) + " colors instead of " + std::to_string(colors.size() / 4));
        for (int i = 0; i < 3; i++)
            if (domainMax[i] <= domainMin[i])
                throw std::runtime_error("LUT file has a DOMAIN_MAX that isn't larger than DOMAIN_MIN");
    }
    void LutCube::parseLine(const std::string& line)
    {
        std::istringstream stream(line);
        stream.imbue(std::locale::classic());

        std::string keyword;
        stream >> keyword;

        if (keyword == "LUT_1D_SIZE" || keyword == "LUT_3D_SIZE")
        {
            int newSize = 0;
            stream >> newSize;
            setSize(newSize, keyword == "LUT_3D_SIZE");
            return;
        }
        if (keyword == "DOMAIN_MIN" || keyword == "DOMAIN_MAX")
        {
            readTripel(stream, keyword == "DOMAIN_MIN" ? domainMin : domainMax);
            return;
        }

        // Everything else that isn't a color is a comment, a title or an unknown keyword
        if (keyword.find_first_of("+-.0123456789") != 0)
            return;

        float color[3];
        stream.seekg(0);
        readTripel(stream, color);
        addColor(color);
    }

    std::vector<unsigned char> LutCube::getBytes() const
    {
        std::vector<unsigned char> bytes(colors.size());
        std::transform(colors.begin(), colors.end(), bytes.begin(), [](float value) {
            return static_cast<unsigned char>(255 * std::clamp(value, 0.0f, 1.0f));
        });
        return bytes;
    }

    void LutCube::setSize(int newSize, bool newIs3D)
    {
        if (!colors.empty())
            throw std::runtime_error("LUT files with more than one LUT aren't supported");
        const int maxSize = newIs3D ? 256 : 65536;
        if (newSize < 2 || newSize > maxSize)
            throw std::runtime_error(std::string(newIs3D ? "LUT_3D_SIZE" : "LUT_1D_SIZE") + " has to be between 2 and " + std::to_string(maxSize));

        size   = newSize;
        is3D   = newIs3D;
        colors = std::vector<float>(static_cast<size_t>(size) * (is3D ? size * size : 1) * 4, 1.0f);
    }

    void LutCube::addColor(const float (&color)[3])
    {
        if (nextColor == colors.size())
            throw std::runtime_error(colors.empty() ? "LUT file has colors before its size" : "LUT file has more colors than its size allows");

        std::copy(std::begin(color), std::end(color), colors.begin() + nextColor);
        nextColor += 4;
    }
} // namespace vkBasalt
