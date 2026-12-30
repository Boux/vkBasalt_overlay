#version 450
#extension GL_GOOGLE_include_directive : require
#include "draw.glsl"

layout(location = 0) in vec2 inside;
layout(location = 0) out vec4 result;

float random(vec2 tile)
{
    tile = mod(tile, 64.0);
    return fract(tile.x * 0.754877 + tile.y * 0.569840 + tile.x * tile.y * 0.381966);
}

// Tiles with thin lines on them, brighter to the right. The effects need dark, bright, flat and detailed areas.
void main()
{
    vec2  position = inside * vec2(16.0, 9.0) + offset;
    vec2  tile     = floor(position);
    float light    = inside.x * (0.5 + 0.5 * inside.y) + 0.25 * random(tile);
    vec3  tint     = vec3(random(tile + 3.0), random(tile + 5.0), random(tile + 7.0));
    float line     = step(0.9, fract((position.x * 3.0 + position.y) * 2.0)) * random(tile + 11.0) * 0.4;
    result = vec4(light * (0.6 + 0.4 * tint) + line, 1.0);
}
