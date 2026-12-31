// Parameters with several numbers, between others that must still get their own value
#include "cells.fxh"

uniform float First = 0.9;
uniform float2x2 Turn = float2x2(0.8, -0.6, 0.6, 0.8);
uniform uint3 Steps < ui_min = 1; ui_max = 20; > = uint3(4, 8, 16);
uniform bool2 Sides = bool2(false, true);
uniform float4 Last < ui_type = "color"; > = float4(0.2, 0.6, 0.4, 1.0);

float4 ConstantsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 place = getPlaceInCell(uv, 5, 1);
	int cell = getCell(uv, 5, 1);
	if (cell == 0)
		return float4((First * place.x).xxx, 1.0);
	if (cell == 1)
		return float4(mul(Turn, place) * 0.5 + 0.5, 0.0, 1.0);
	if (cell == 2)
		return float4(floor(place.x * Steps) / Steps, 1.0);
	if (cell == 3)
		return float4(Sides.x, Sides.y, 0.0, 1.0) * place.x;
	return float4(Last.rgb * Last.a, 1.0);
}

technique Constants
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = ConstantsPS;
	}
}
