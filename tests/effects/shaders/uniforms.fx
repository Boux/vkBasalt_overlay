// Values that change while the game runs. Every cell is green if its value can be right: the time is different in every
// run. They have different sizes, so a value that's read from the wrong place is red.
#include "cells.fxh"

uniform float FrameTime < source = "frametime"; >;
uniform float2 MousePoint < source = "mousepoint"; >;
uniform bool Key < source = "key"; keycode = 65; >;
uniform float4 Date < source = "date"; >;
uniform int Three < source = "random"; min = 3; max = 3; >;
uniform float3 NoSource;
uniform float Timer < source = "timer"; >;
uniform float2 PingPong < source = "pingpong"; min = 5; max = 6; step = 1; >;
uniform bool HasDepth < source = "bufready_depth"; >;
uniform uint FrameCount < source = "framecount"; >;
uniform float2 MouseDelta < source = "mousedelta"; >;
uniform bool MouseButton < source = "mousebutton"; keycode = 0; >;

bool isDate(float4 date)
{
	return date.x > 2000.0 && date.y >= 1.0 && date.y <= 12.0 && date.z >= 1.0 && date.z <= 31.0 && date.w >= 0.0 && date.w <= 86400.0;
}

bool isRight(int index)
{
	if (index == 0) return FrameTime > 0.0 && FrameTime < 60000.0;
	if (index == 1) return all(MousePoint == 0.0);
	if (index == 2) return !Key;
	if (index == 3) return isDate(Date);
	if (index == 4) return Three == 3;
	if (index == 5) return all(NoSource == 0.0);
	if (index == 6) return Timer > 0.0 && Timer < 600000.0;
	if (index == 7) return PingPong.x > 0.0 && PingPong.x <= 6.0 && abs(PingPong.y) == 1.0;
	if (index == 8) return !HasDepth;
	if (index == 9) return FrameCount > 50 && FrameCount < 1000;
	if (index == 10) return all(MouseDelta == 0.0);
	if (index == 11) return !MouseButton;
	return false;
}

float4 UniformsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float shade = 0.5 + 0.5 * getPlaceInCell(uv, 4, 3).x;
	return isRight(getCell(uv, 4, 3)) ? float4(0.0, shade, 0.0, 1.0) : float4(shade, 0.0, 0.0, 1.0);
}

technique Uniforms
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = UniformsPS;
	}
}
