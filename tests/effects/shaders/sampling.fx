// Filters, smaller levels, and every way to read a texture
#include "cells.fxh"

texture TilesTex < source = "tiles.png"; > { Width = 64; Height = 64; Format = RGBA8; MipLevels = 7; };

#define FILTERS(MIN, MAG, MIP) { Texture = TilesTex; MinFilter = MIN; MagFilter = MAG; MipFilter = MIP; AddressU = WRAP; AddressV = WRAP; }
sampler Filter0 FILTERS(POINT, POINT, POINT);
sampler Filter1 FILTERS(POINT, POINT, LINEAR);
sampler Filter2 FILTERS(POINT, LINEAR, POINT);
sampler Filter3 FILTERS(POINT, LINEAR, LINEAR);
sampler Filter4 FILTERS(LINEAR, POINT, POINT);
sampler Filter5 FILTERS(LINEAR, POINT, LINEAR);
sampler Filter6 FILTERS(LINEAR, LINEAR, POINT);
sampler Filter7 FILTERS(LINEAR, LINEAR, LINEAR);
sampler Biased { Texture = TilesTex; MipLODBias = 1.5; AddressU = WRAP; AddressV = WRAP; };
sampler Limited { Texture = TilesTex; MinLOD = 1.0; MaxLOD = 2.0; AddressU = WRAP; AddressV = WRAP; };

float4 filtered(int index, float2 place)
{
	// The upper half makes the texture larger, the lower half makes it smaller, with levels between two others
	float4 at = place.y < 0.5 ? float4(place * 0.4 + 0.15, 0.0, 0.0) : float4(place * 3.0, 0.0, place.x * 4.0);
	if (index == 0) return tex2Dlod(Filter0, at);
	if (index == 1) return tex2Dlod(Filter1, at);
	if (index == 2) return tex2Dlod(Filter2, at);
	if (index == 3) return tex2Dlod(Filter3, at);
	if (index == 4) return tex2Dlod(Filter4, at);
	if (index == 5) return tex2Dlod(Filter5, at);
	if (index == 6) return tex2Dlod(Filter6, at);
	return tex2Dlod(Filter7, at);
}

float4 read(int index, float2 place)
{
	if (index == 8) return tex2D(Biased, place * 2.0);
	if (index == 9) return tex2Dlod(Limited, float4(place, 0.0, place.x * 4.0));
	if (index == 10) return tex2Doffset(Filter0, place, int2(5, -3));
	if (index == 11) return tex2Dlodoffset(Filter0, float4(place, 0.0, 1.0), int2(-4, 2));
	if (index == 12) return tex2Dgather(Filter0, place, 1);
	if (index == 13) return tex2Dgatheroffset(Filter0, place, int2(3, 1), 2);
	if (index == 14) return tex2Dfetch(Filter0, int4(place * 64.0, 0, 0));
	return float4(tex2Dsize(Filter0) / 128.0, tex2Dsize(Filter0, 2).x / 32.0, 1.0);
}

float4 SamplingPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	int cell = getCell(uv, 4, 4);
	float2 place = getPlaceInCell(uv, 4, 4);
	float4 color = cell < 8 ? filtered(cell, place) : read(cell, place);
	return float4(color.rgb, 1.0);
}

technique Sampling
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = SamplingPS;
	}
}
