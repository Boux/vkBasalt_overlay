#version 450
#extension GL_GOOGLE_include_directive : require
#include "draw.glsl"

layout(location = 0) in vec2 inside;
layout(location = 0) out vec4 result;

layout(set = 0, binding = 0) uniform sampler2D source;

vec3 changeColor(vec3 value)
{
    vec2 fromCenter = inside * 2.0 - 1.0;
    switch (change)
    {
        case 1: return pow(value, vec3(1.2));
        case 2: return value * 0.8;
        case 3: return value * (1.0 - 0.3 * dot(fromCenter, fromCenter));
        case 4: return mix(vec3(dot(value, vec3(1.0 / 3.0))), value, 0.5);
        default: return value;
    }
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    if (isFlipped == 1)
        pixel.y = textureSize(source, 0).y - 1 - pixel.y;
    result = vec4(changeColor(texelFetch(source, pixel, 0).rgb), 1.0);
}
