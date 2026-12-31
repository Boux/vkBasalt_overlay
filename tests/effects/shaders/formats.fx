// Every texture format that shaders can draw to. The upper half of each cell shows which values it can store, the
// lower half how exactly.
#include "cells.fxh"

#define TARGET(NAME, FORMAT) \
	texture NAME##Tex { Width = 256; Height = 64; Format = FORMAT; }; \
	sampler NAME { Texture = NAME##Tex; MinFilter = POINT; MagFilter = POINT; };
TARGET(One8, R8)
TARGET(One16F, R16F)
TARGET(One32F, R32F)
TARGET(Two8, RG8)
TARGET(Two16, RG16)
TARGET(Two16F, RG16F)
TARGET(Two32F, RG32F)
TARGET(Four8, RGBA8)
TARGET(Four16, RGBA16)
TARGET(Four16F, RGBA16F)
TARGET(Four32F, RGBA32F)
TARGET(Four10, RGB10A2)

float4 getValue(float2 uv)
{
	return float4(uv.x * 3.0 - 1.0, 1.0 - uv.x + uv.y * 0.001, uv.x * uv.y, uv.y);
}

void FirstPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float one8 : SV_Target0, out float one16F : SV_Target1, out float one32F : SV_Target2,
	out float2 two8 : SV_Target3, out float2 two16 : SV_Target4, out float2 two16F : SV_Target5, out float2 two32F : SV_Target6, out float4 four8 : SV_Target7)
{
	float4 value = getValue(uv);
	one8 = value.x;
	one16F = value.x;
	one32F = value.x;
	two8 = value.xy;
	two16 = value.xy;
	two16F = value.xy;
	two32F = value.xy;
	four8 = value;
}

void SecondPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float4 four16 : SV_Target0, out float4 four16F : SV_Target1, out float4 four32F : SV_Target2, out float4 four10 : SV_Target3)
{
	four16 = four16F = four32F = four10 = getValue(uv);
}

float4 readFormat(int index, float2 place)
{
	if (index == 0) return tex2D(One8, place);
	if (index == 1) return tex2D(One16F, place);
	if (index == 2) return tex2D(One32F, place);
	if (index == 3) return tex2D(Two8, place);
	if (index == 4) return tex2D(Two16, place);
	if (index == 5) return tex2D(Two16F, place);
	if (index == 6) return tex2D(Two32F, place);
	if (index == 7) return tex2D(Four8, place);
	if (index == 8) return tex2D(Four16, place);
	if (index == 9) return tex2D(Four16F, place);
	if (index == 10) return tex2D(Four32F, place);
	return tex2D(Four10, place);
}

float4 FormatsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 place = getPlaceInCell(uv, 4, 3);
	float4 value = readFormat(getCell(uv, 4, 3), place);
	float3 color = place.x > 0.9 ? value.aaa : value.rgb;
	return float4(place.y < 0.5 ? color * 0.3 + 0.3 : frac(color * 100.0 + 0.05), 1.0);
}

technique Formats
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = FirstPS;
		RenderTarget0 = One8Tex;
		RenderTarget1 = One16FTex;
		RenderTarget2 = One32FTex;
		RenderTarget3 = Two8Tex;
		RenderTarget4 = Two16Tex;
		RenderTarget5 = Two16FTex;
		RenderTarget6 = Two32FTex;
		RenderTarget7 = Four8Tex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = SecondPS;
		RenderTarget0 = Four16Tex;
		RenderTarget1 = Four16FTex;
		RenderTarget2 = Four32FTex;
		RenderTarget3 = Four10Tex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = FormatsPS;
	}
}
