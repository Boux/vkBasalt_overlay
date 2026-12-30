#version 450
#extension GL_GOOGLE_include_directive : require
#include "draw.glsl"

layout(location = 0) in vec2 inside;
layout(location = 0) out vec4 result;

const int SOFT_EDGES = 1;
const int STRIPES    = 2;

void main()
{
    result = color;
    if (pattern == SOFT_EDGES)
        result.a *= smoothstep(0.0, 0.5, inside.x) * smoothstep(0.0, 0.5, 1.0 - inside.x);
    if (pattern == STRIPES && fract(inside.x * 20.0) < 0.5)
        discard;
}
