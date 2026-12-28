#include "lut_cube.hpp"

#include <algorithm>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace vkBasalt
{
    namespace
    {
        void readTripel(std::istringstream& stream, float& x, float& y, float& z)
        {
            if (!(stream >> x >> y >> z))
                throw std::runtime_error("LUT file has an invalid line: " + stream.str());
        }

        // TODO: DOMAIN_MIN and DOMAIN_MAX describe the input colors, the shader should apply them instead
        unsigned char toByte(float value, float min, float max)
        {
            return static_cast<unsigned char>(255 * std::clamp(value / (max - min), 0.0f, 1.0f));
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
            bool isMin = keyword == "DOMAIN_MIN";
            readTripel(stream, isMin ? minX : maxX, isMin ? minY : maxY, isMin ? minZ : maxZ);
            return;
        }

        // Everything else that isn't a color is a comment, a title or an unknown keyword
        if (keyword.find_first_of("+-.0123456789") != 0)
            return;

        float r, g, b;
        stream.seekg(0);
        readTripel(stream, r, g, b);
        addColor(r, g, b);
    }

    void LutCube::setSize(int newSize)
    {
        if (newSize < 2 || newSize > 256)
            throw std::runtime_error("LUT_3D_SIZE has to be between 2 and 256");

        size      = newSize;
        nextColor = 0;
        colorCube = std::vector<unsigned char>(static_cast<size_t>(size) * size * size * 4, 255);
    }

    void LutCube::addColor(float r, float g, float b)
    {
        if (nextColor == colorCube.size())
            throw std::runtime_error(colorCube.empty() ? "LUT file has colors before LUT_3D_SIZE" : "LUT file has more colors than LUT_3D_SIZE allows");
        if (maxX <= minX || maxY <= minY || maxZ <= minZ)
            throw std::runtime_error("LUT file has a DOMAIN_MAX that isn't larger than DOMAIN_MIN");

        colorCube[nextColor + 0] = toByte(r, minX, maxX);
        colorCube[nextColor + 1] = toByte(g, minY, maxY);
        colorCube[nextColor + 2] = toByte(b, minZ, maxZ);
        nextColor += 4;
    }
} // namespace vkBasalt
