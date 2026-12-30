// texelFetch is faster than a sampler here, but it can't read outside of the image
vec4 readNeighbor(sampler2D img, int x, int y)
{
    ivec2 position = ivec2(gl_FragCoord.xy) + ivec2(x, y);
    return texelFetch(img, clamp(position, ivec2(0), textureSize(img, 0) - 1), 0);
}
