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

        if (colorCube.empty())
            throw std::runtime_error("LUT file has no LUT_3D_SIZE: " + file);
        if (nextColor != colorCube.size())
            throw std::runtime_error("LUT file has " + std::to_string(nextColor / 4) + " colors instead of " + std::to_string(colorCube.size() / 4));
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

        if (keyword == "LUT_1D_SIZE")
            throw std::runtime_error("1D LUT files aren't supported");
        if (keyword == "LUT_3D_SIZE")
        {
            int newSize = 0;
            stream >> newSize;
            setSize(newSize);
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

    void LutCube::setSize(int newSize)
    {
        if (newSize < 2 || newSize > 256)
            throw std::runtime_error("LUT_3D_SIZE has to be between 2 and 256");

        size      = newSize;
        nextColor = 0;
        colorCube = std::vector<unsigned char>(static_cast<size_t>(size) * size * size * 4, 255);
    }

    void LutCube::addColor(const float (&color)[3])
    {
        if (nextColor == colorCube.size())
            throw std::runtime_error(colorCube.empty() ? "LUT file has colors before LUT_3D_SIZE" : "LUT file has more colors than LUT_3D_SIZE allows");

        for (int i = 0; i < 3; i++)
            colorCube[nextColor + i] = static_cast<unsigned char>(255 * std::clamp(color[i], 0.0f, 1.0f));
        nextColor += 4;
    }
} // namespace vkBasalt
