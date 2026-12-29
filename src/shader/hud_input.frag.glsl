#version 450
#extension GL_GOOGLE_include_directive : require

// For games that change the colors after the HUD: the finished image, but without the HUD. Below the HUD, the colors of the
// image from before it are changed in the same way.

layout(constant_id = 0) const bool IS_FLIPPED = false;

layout(set=0, binding=0) uniform sampler2D finished;
layout(set=1, binding=0) uniform sampler2D beforeHud;
layout(set=1, binding=1) uniform sampler2D afterHud;

#include "color_curve.h"

layout(location = 0) in vec2 textureCoord;
layout(location = 0) out vec4 fragColor;

// Same as in hud_mask.frag.glsl
const float SAME_COLOR  = 2.0 / 255.0;
const float OTHER_COLOR = 8.0 / 255.0;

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
    vec3 after         = texelFetch(afterHud, copyPosition, 0).rgb;
    vec3 withoutHud    = toFinished(before).rgb;
    vec4 withHud       = toFinished(after);

    float hud = smoothstep(SAME_COLOR, OTHER_COLOR, max(getDifference(before, after), getDifference(withoutHud, withHud.rgb)));

    // Something that was drawn after the colors were changed, for example the Steam overlay. Where the change makes dark colors a
    // lot brighter, small rounding errors look big in the finished image, so they're compared both ways.
    float change  = min(getDifference(finishedColor.rgb, withHud.rgb), getDifference(toHud(finishedColor.rgb), after));
    float isLater = smoothstep(SAME_COLOR + withHud.a, OTHER_COLOR + withHud.a, change);

    fragColor = vec4(mix(finishedColor.rgb, withoutHud, max(hud, isLater)), finishedColor.a);
}
