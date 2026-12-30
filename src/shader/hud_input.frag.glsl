#version 450
#extension GL_GOOGLE_include_directive : require

// For games that change the colors after the HUD: the finished image, but without the HUD. We know what the game turns the
// image from before the HUD into. Where the finished image is something else, there's HUD, or something that was drawn after
// the colors were changed, for example the Steam overlay.

layout(constant_id = 0) const bool IS_FLIPPED = false;

layout(set=0, binding=0) uniform sampler2D finished;
layout(set=1, binding=0) uniform sampler2D beforeHud;

#include "color_curve.h"

layout(location = 0) in vec2 textureCoord;
layout(location = 0) out vec4 fragColor;

// Stricter than in hud_mask.frag.glsl. Otherwise, the effects would be visible behind see-through HUD on dark parts of the game
const float SAME_COLOR  = 1.0 / 255.0;
const float OTHER_COLOR = 2.0 / 255.0;

float getDifference(vec3 a, vec3 b)
{
    vec3 difference = abs(a - b);
    return max(difference.r, max(difference.g, difference.b));
}

void main()
{
    ivec2 position     = ivec2(gl_FragCoord.xy);
    ivec2 copyPosition = IS_FLIPPED ? ivec2(position.x, textureSize(beforeHud, 0).y - 1 - position.y) : position;

    vec4 finishedColor = texelFetch(finished, position, 0);
    vec3 before        = texelFetch(beforeHud, copyPosition, 0).rgb;
    vec4 withoutHud    = toFinished(before);

    // Where the change makes dark colors a lot brighter, small rounding errors look big in the finished image, so they're
    // compared both ways
    float difference = min(getDifference(finishedColor.rgb, withoutHud.rgb), getDifference(toHud(finishedColor.rgb), before));
    float isOther    = smoothstep(SAME_COLOR + withoutHud.a, OTHER_COLOR + withoutHud.a, difference);

    fragColor = vec4(mix(finishedColor.rgb, withoutHud.rgb, isOther), finishedColor.a);
}
