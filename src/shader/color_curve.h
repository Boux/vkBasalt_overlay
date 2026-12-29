// What the game does to the colors after the HUD, filled by ColorCurveBuffer

layout(set=2, binding=0) uniform ColorCurve
{
    vec4 finishedColors[256];  // The alpha value is how far off this can be
    vec4 hudColors[256];
};

// From the image with the HUD to the finished one. The alpha value is how far off it can be
vec4 toFinished(vec3 color)
{
    vec3  level = clamp(color, 0.0, 1.0) * 255.0;
    ivec3 low   = ivec3(level);
    ivec3 high  = min(low + 1, 255);
    vec4  red   = mix(finishedColors[low.r], finishedColors[high.r], level.r - low.r);
    vec4  green = mix(finishedColors[low.g], finishedColors[high.g], level.g - low.g);
    vec4  blue  = mix(finishedColors[low.b], finishedColors[high.b], level.b - low.b);
    return vec4(red.r, green.g, blue.b, max(red.a, max(green.a, blue.a)));
}

vec3 toHud(vec3 color)
{
    vec3  level = clamp(color, 0.0, 1.0) * 255.0;
    ivec3 low   = ivec3(level);
    ivec3 high  = min(low + 1, 255);
    return vec3(mix(hudColors[low.r].r, hudColors[high.r].r, level.r - low.r),
                mix(hudColors[low.g].g, hudColors[high.g].g, level.g - low.g),
                mix(hudColors[low.b].b, hudColors[high.b].b, level.b - low.b));
}
