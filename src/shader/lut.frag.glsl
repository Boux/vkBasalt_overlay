#version 450

layout(set=0, binding=0) uniform sampler2D img;
layout(set=1, binding=0) uniform sampler3D lut;

//Only works with cubes not with cuboids
layout(constant_id = 0) const int lutSize = 32;
layout(constant_id = 1) const int flipGB = 0;

//range of the input colors that the lut covers
layout(constant_id = 2) const float domainMinR = 0.0;
layout(constant_id = 3) const float domainMinG = 0.0;
layout(constant_id = 4) const float domainMinB = 0.0;
layout(constant_id = 5) const float domainMaxR = 1.0;
layout(constant_id = 6) const float domainMaxG = 1.0;
layout(constant_id = 7) const float domainMaxB = 1.0;

layout(location = 0) in vec2 textureCoord;
layout(location = 0) out vec4 fragColor;

#define textureLod0Offset(img, coord, offset) textureLodOffset(img, coord, 0.0f, offset)
#define textureLod0(img, coord) textureLod(img, coord, 0.0f)

void main()
{
    vec4 color;
    if(flipGB != 0)
    {
        color = textureLod0(img,textureCoord).rbga;
    }
    else
    {
        color = textureLod0(img,textureCoord);
    }

    //see https://developer.nvidia.com/gpugems/GPUGems2/gpugems2_chapter24.html
    vec3 scale = (vec3(lutSize) - 1.0) / vec3(lutSize);
    vec3 offset = 1.0 / (2.0 * vec3(lutSize));

    vec3 domainMin = vec3(domainMinR, domainMinG, domainMinB);
    vec3 domainMax = vec3(domainMaxR, domainMaxG, domainMaxB);
    vec3 lutCoord  = clamp((color.rgb - domainMin) / (domainMax - domainMin), 0.0, 1.0);

    fragColor = vec4(textureLod0(lut, scale * lutCoord + offset).rgb, color.a);
}
