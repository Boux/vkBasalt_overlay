#version 450
#extension GL_GOOGLE_include_directive : require

// Puts the effects below the HUD. The HUD was also drawn on a black and a grey image, which tells how see-through it is.
// With CHANGES_COLORS, the game changes the colors after the HUD, and the effects already run on the changed colors.

layout(constant_id = 0) const bool IS_FLIPPED = false;
layout(constant_id = 1) const bool IS_LINEAR  = false;  // The game blends in linear colors, because it draws to an sRGB format

layout(set=0, binding=0) uniform sampler2D withEffects;
layout(set=1, binding=0) uniform sampler2D withoutHud;
layout(set=1, binding=1) uniform sampler2D finished;
layout(set=1, binding=2) uniform sampler2D hudOnBlack;
layout(set=1, binding=3) uniform sampler2D hudOnGrey;

#ifdef CHANGES_COLORS
#include "color_curve.h"
#else
vec4 toFinished(vec3 color) { return vec4(color, 0.0); }
vec3 toHud(vec3 color) { return color; }
#endif

layout(location = 0) in vec2 textureCoord;
layout(location = 0) out vec4 fragColor;

const float GREY = 0.5;

// Every see-through layer of the HUD is rounded
const float SAME_COLOR  = 4.0 / 255.0;
const float OTHER_COLOR = 12.0 / 255.0;

vec3 toBlended(vec3 color)
{
    return IS_LINEAR ? mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), greaterThan(color, vec3(0.04045))) : color;
}

vec3 fromBlended(vec3 color)
{
    return IS_LINEAR ? mix(color * 12.92, 1.055 * pow(max(color, 0.0), vec3(1.0 / 2.4)) - 0.055, greaterThan(color, vec3(0.0031308))) : color;
}

void main()
{
    ivec2 position       = ivec2(gl_FragCoord.xy);
    ivec2 canvasPosition = IS_FLIPPED ? ivec2(position.x, textureSize(hudOnBlack, 0).y - 1 - position.y) : position;

    vec4 finishedColor = texelFetch(finished, position, 0);
    vec3 game          = toBlended(toHud(texelFetch(withoutHud, position, 0).rgb));
    vec3 hud           = texelFetch(hudOnBlack, canvasPosition, 0).rgb;
    vec3 seeThrough    = clamp((texelFetch(hudOnGrey, canvasPosition, 0).rgb - hud) / GREY, 0.0, 1.0);

    // Something that isn't on our images was drawn later, for example the Steam overlay. It's treated like an opaque HUD.
    vec3  expected   = fromBlended(clamp(game * seeThrough + hud, 0.0, 1.0));
    vec4  changed    = toFinished(expected);
    vec3  rest       = finishedColor.rgb - changed.rgb;
    vec3  difference = min(abs(rest), abs(toHud(finishedColor.rgb) - expected));
    float isUnknown  = smoothstep(SAME_COLOR + changed.a, OTHER_COLOR + changed.a, max(difference.r, max(difference.g, difference.b)));

    // Effects can make colors that the game's change never leads to
    vec3 effectColor = texelFetch(withEffects, position, 0).rgb;
    vec3 hudColor    = toHud(effectColor);
    vec3 unreachable = effectColor - toFinished(hudColor).rgb;

    vec3 result = toFinished(fromBlended(toBlended(hudColor) * seeThrough + hud)).rgb + unreachable * seeThrough + rest;
    fragColor    = vec4(mix(result, finishedColor.rgb, isUnknown), finishedColor.a);
}
