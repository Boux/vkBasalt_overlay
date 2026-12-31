#version 450
#extension GL_GOOGLE_include_directive : require
#include "draw.glsl"

layout(location = 0) out vec2 inside;

void main()
{
    bool isFullScreen = rect == vec4(0, 0, 1, 1);
    inside = isFullScreen ? vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) : vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);

    if (gridVertices > 0)
        inside = vec2(float(gl_VertexIndex >> 1) / float(gridVertices / 2 - 1), gl_VertexIndex & 1);

    vec2 position = rect.xy + inside * rect.zw;
    if (isFlipped == 1 && !isFullScreen)
        position.y = 1.0 - position.y;
    gl_Position = vec4(position * 2.0 - 1.0, depth, 1.0);
}
