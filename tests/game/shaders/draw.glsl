// The same as Draw in painter.hpp
layout(push_constant) uniform Draw
{
    vec4  rect;
    vec4  color;
    float depth;
    float offset;
    int   pattern;
    int   change;
    int   isFlipped;
    int   gridVertices;
};
