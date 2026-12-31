// What ReShade's compiler from 2020 got wrong or didn't know. Every cell is green if the result is right.
#include "cells.fxh"

uniform float Weights[5] = { 0.1, 0.2, 0.3, 0.4, 0.5 };
uniform int2 Pairs[2] = { int2(1, 2), int2(3, 4) };

sampler Anisotropic { Texture = BackBufferTex; MinFilter = ANISOTROPIC; MagFilter = ANISOTROPIC; MipFilter = ANISOTROPIC; };

void ColorVS(uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD, out float4 color : COLOR)
{
	FullScreenVS(id, position, uv);
	color = float4(uv, 0.25, 0.5);
}

int choose(int choice, float value)
{
	int result = 0;
	switch (choice)
	{
		case 0:
			result = 10;
			if (value > 2.0)
				result = 20;
			break;
		case 1:
			for (int i = 0; i < 4; i++)
				result += i;
			break;
		case 2:
		case 3:
			result = 30;
			break;
		default:
			result = 40;
			break;
	}
	return result;
}

int scale(int number, float factor)
{
	number *= factor;
	return number;
}

bool isRight(int index, float2 uv, float4 color, int zero)
{
	if (index == 0) return choose(zero, uv.x) == 10;
	if (index == 1) return choose(zero + 1, uv.x) == 6;
	if (index == 2) return choose(zero + 2, uv.x) == 30 && choose(zero + 3, uv.x) == 30 && choose(zero + 4, uv.x) == 40;
	if (index == 3) return scale(zero + 10, 0.5) == 5;
	if (index == 4) return 43758.5453 == 43758.546875;
	if (index == 5) return abs(Weights[zero + 1] - 0.2) < 0.001 && abs(Weights[zero + 4] - 0.5) < 0.001;
	if (index == 6) return Pairs[zero].y == 2 && Pairs[zero + 1].x == 3;
	if (index == 7)
	{
		float exponent;
		return frexp(zero + 6.0, exponent) == 0.75 && exponent == 3.0;
	}
	if (index == 8) return all(abs(color - float4(uv, 0.25, 0.5)) < 0.001);
	if (index == 9) return round(zero + 0.5) == 0.0 && round(zero + 1.5) == 2.0;
	if (index == 10) return all(tex2D(Anisotropic, uv + PIXEL_SIZE * 0.5).rgb == tex2D(BackBuffer, uv + PIXEL_SIZE * 0.5).rgb);
	if (index == 11) return all(tex2Dgather(BackBuffer, uv, 1) == tex2DgatherG(BackBuffer, uv)) && all(tex2DgatherRoffset(BackBuffer, uv, int2(1, 0)) == tex2DgatherR(BackBuffer, uv, int2(1, 0)));
	return false;
}

float4 CorrectionsPS(float4 position : SV_Position, float2 uv : TEXCOORD, float4 color : COLOR) : SV_Target
{
	float shade = 0.5 + 0.5 * getPlaceInCell(uv, 4, 3).x;
	int zero = int(uv.x * 0.5);
	return isRight(getCell(uv, 4, 3), uv, color, zero) ? float4(0.0, shade, 0.0, 1.0) : float4(shade, 0.0, 0.0, 1.0);
}

technique Corrections
{
	pass
	{
		VertexShader = ColorVS;
		PixelShader = CorrectionsPS;
	}
}
