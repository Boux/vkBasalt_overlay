#version 450

// Keeps the effects off the HUD: what changed after the image without the HUD was copied is taken from the finished image

layout(set=0, binding=0) uniform sampler2D withEffects;
layout(set=1, binding=0) uniform sampler2D withoutHud;
layout(set=1, binding=1) uniform sampler2D finished;

layout(location = 0) in vec2 textureCoord;
layout(location = 0) out vec4 fragColor;

// Games can round or dither the finished image, and faint shadows around the HUD shouldn't end abruptly
const float SAME_COLOR  = 2.0 / 255.0;
const float OTHER_COLOR = 8.0 / 255.0;

void main()
{
    ivec2 position      = ivec2(gl_FragCoord.xy);
    vec4  finishedColor = texelFetch(finished, position, 0);
    vec4  change        = finishedColor - texelFetch(withoutHud, position, 0);
    vec3  difference    = abs(change.rgb);
    float hud           = smoothstep(SAME_COLOR, OTHER_COLOR, max(difference.r, max(difference.g, difference.b)));

    // Without the change, the soft edges of the HUD would be cut off
    fragColor = mix(texelFetch(withEffects, position, 0) + change, finishedColor, hud);
}
