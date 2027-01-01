#ifndef LUT_CUBE_HPP_INCLUDED
#define LUT_CUBE_HPP_INCLUDED

#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <cstdlib>

namespace vkBasalt
{
    /*
       reads .cube files
       4 values stand for rgba
       the alpha value is always 1

       size will be set according to the size in the file, which can be in [2,256] for 3D LUTs and in [2,65536] for 1D LUTs
       a 3D LUT has size * size * size colors, a 1D LUT has size colors

       throws std::runtime_error if the file can't be read or isn't a valid LUT

       See: https://wwwimages2.adobe.com/content/dam/acom/en/products/speedgrade/cc/pdfs/cube-lut-specification-1.0.pdf
    */
    class LutCube
    {
    public:
        std::vector<float> colors;
        int                size = 0;
        bool               is3D = false;

        // range of the input colors that the LUT covers
        float domainMin[3] = {0.0f, 0.0f, 0.0f};
        float domainMax[3] = {1.0f, 1.0f, 1.0f};

        LutCube(const std::string& file);
        LutCube();

        // The colors with one byte for each value
        std::vector<unsigned char> getBytes() const;

    private:
        // position in colors for the next color
        size_t nextColor = 0;

        void parseLine(const std::string& line);

        void setSize(int newSize, bool newIs3D);

        void addColor(const float (&color)[3]);
    };

} // namespace vkBasalt
#endif // LUT_CUBE_HPP_INCLUDED
