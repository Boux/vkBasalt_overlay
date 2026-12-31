// Every texture format that compute shaders can write to, compared with what a pixel shader draws
#include "compute.fxh"
#include "cells.fxh"

#define TARGET(NAME, FORMAT, TYPE, CHANNELS) \
	texture Computed##NAME##Tex { Width = 256; Height = 64; Format = FORMAT; }; \
	texture Drawn##NAME##Tex { Width = 256; Height = 64; Format = FORMAT; }; \
	sampler<TYPE> Computed##NAME { Texture = Computed##NAME##Tex; MinFilter = POINT; MagFilter = POINT; }; \
	sampler<TYPE> Drawn##NAME { Texture = Drawn##NAME##Tex; MinFilter = POINT; MagFilter = POINT; }; \
	storage<TYPE> NAME##Storage { Texture = Computed##NAME##Tex; }; \
	void NAME##CS(uint3 id : SV_DispatchThreadID) { tex2Dstore(NAME##Storage, id.xy, getValue((id.xy + 0.5) / float2(256.0, 64.0)).CHANNELS); } \
	void NAME##PS(float4 position : SV_Position, float2 uv : TEXCOORD, out TYPE value : SV_Target) { value = getValue(uv).CHANNELS; }
#define COMPARE(NAME) showDifference(tex2Dfetch(Computed##NAME, pixel), tex2Dfetch(Drawn##NAME, pixel), 0.008)
#define COMPARE_ONE(NAME) showDifference(float4(tex2Dfetch(Computed##NAME, pixel), 0.0, 0.0, 1.0), float4(tex2Dfetch(Drawn##NAME, pixel), 0.0, 0.0, 1.0), 0.008)
#define PASSES(NAME) \
	pass { ComputeShader = NAME##CS<16, 16>; DispatchSizeX = 16; DispatchSizeY = 4; } \
	pass { VertexShader = FullScreenVS; PixelShader = NAME##PS; RenderTarget = Drawn##NAME##Tex; }

float4 getValue(float2 uv)
{
	return float4(uv.x * 3.0 - 1.0, 1.0 - uv.x + uv.y * 0.001, uv.x * uv.y, uv.y);
}

TARGET(One8, R8, float, x)
TARGET(One16, R16, float, x)
TARGET(One16F, R16F, float, x)
TARGET(One32F, R32F, float, x)
TARGET(Two8, RG8, float4, xyzw)
TARGET(Two16, RG16, float4, xyzw)
TARGET(Two16F, RG16F, float4, xyzw)
TARGET(Two32F, RG32F, float4, xyzw)
TARGET(Four8, RGBA8, float4, xyzw)
TARGET(Four16, RGBA16, float4, xyzw)
TARGET(Four16F, RGBA16F, float4, xyzw)
TARGET(Four32F, RGBA32F, float4, xyzw)
TARGET(Four10, RGB10A2, float4, xyzw)

float4 FormatsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	int2 pixel = getPlaceInCell(uv, 4, 4) * float2(256.0, 64.0);
	switch (getCell(uv, 4, 4))
	{
	case 0: return COMPARE_ONE(One8);
	case 1: return COMPARE_ONE(One16);
	case 2: return COMPARE_ONE(One16F);
	case 3: return COMPARE_ONE(One32F);
	case 4: return COMPARE(Two8);
	case 5: return COMPARE(Two16);
	case 6: return COMPARE(Two16F);
	case 7: return COMPARE(Two32F);
	case 8: return COMPARE(Four8);
	case 9: return COMPARE(Four16);
	case 10: return COMPARE(Four16F);
	case 11: return COMPARE(Four32F);
	case 12: return COMPARE(Four10);
	}
	return float4(0.0, 0.0, 0.0, 1.0);
}

technique ComputeFormats
{
	PASSES(One8)
	PASSES(One16)
	PASSES(One16F)
	PASSES(One32F)
	PASSES(Two8)
	PASSES(Two16)
	PASSES(Two16F)
	PASSES(Two32F)
	PASSES(Four8)
	PASSES(Four16)
	PASSES(Four16F)
	PASSES(Four32F)
	PASSES(Four10)
	pass { VertexShader = FullScreenVS; PixelShader = FormatsPS; }
}
