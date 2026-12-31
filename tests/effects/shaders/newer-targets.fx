// Texture formats and pass settings that ReShade got after 2020, each cell shows one
#include "cells.fxh"

#define TARGET(NAME, FORMAT, TYPE) \
	texture NAME##Tex { Width = 256; Height = 64; Format = FORMAT; }; \
	sampler2D<TYPE> NAME { Texture = NAME##Tex; MinFilter = POINT; MagFilter = POINT; };
TARGET(One16, R16, float)
TARGET(OneInt, R32I, int)
TARGET(OneUint, R32U, uint)
TARGET(FourInt, RGBA32I, int4)
TARGET(FourUint, RGBA32U, uint4)
TARGET(Three11, RG11B10F, float4)
TARGET(Added, RGBA8, float4)
TARGET(Replaced, RGBA8, float4)

texture LevelsTex { Width = 256; Height = 64; MipLevels = 3; };
sampler Levels { Texture = LevelsTex; };
texture StenciledTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; };
sampler Stenciled { Texture = StenciledTex; };

void NumbersPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float one16 : SV_Target0, out int oneInt : SV_Target1, out uint oneUint : SV_Target2,
	out int4 fourInt : SV_Target3, out uint4 fourUint : SV_Target4, out float3 three11 : SV_Target5)
{
	one16 = uv.x;
	oneInt = int(uv.x * 100000.0) - 50000;
	oneUint = uint(uv.x * 100000.0) + 4000000000;
	fourInt = int4(uv.xyxy * 1000.0) - 500;
	fourUint = uint4(uv.xyxy * 1000.0);
	three11 = float3(uv, 1.5) * 2.0;
}

void BlendPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float4 added : SV_Target0, out float4 replaced : SV_Target1)
{
	added = replaced = float4(uv * 0.4, 0.2, 1.0);
}

void BlendAgainPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float4 added : SV_Target0, out float4 replaced : SV_Target1)
{
	added = replaced = float4(uv.yx * 0.5, 0.8, 1.0);
}

float4 WhitePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return 1.0; }
float4 DarkPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return float4(uv * 0.5, 0.0, 1.0); }

void LeftHalfVS(uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD)
{
	FullScreenVS(id, position, uv);
	position.x = position.x * 0.5 - 0.5;
}

float3 readCell(int index, float2 place)
{
	if (index == 0) return frac(tex2D(One16, place) * float3(1.0, 256.0, 65535.0));
	if (index == 1) return (tex2Dfetch(OneInt, int2(place * float2(256.0, 64.0))) + 50000) / 100000.0;
	if (index == 2) return (tex2Dfetch(OneUint, int2(place * float2(256.0, 64.0))) - 4000000000) / 100000.0;
	if (index == 3) return (tex2Dfetch(FourInt, int2(place * float2(256.0, 64.0))).xyz + 500) / 1000.0;
	if (index == 4) return tex2Dfetch(FourUint, int2(place * float2(256.0, 64.0))).xyz / 1000.0;
	if (index == 5) return tex2D(Three11, place).rgb / 3.0;
	if (index == 6) return tex2D(Added, place).rgb;
	if (index == 7) return tex2D(Replaced, place).rgb;
	if (index == 8) return tex2Dlod(Levels, float4(place, 0.0, place.x < 0.5 ? 0.0 : 2.0)).rgb;
	return tex2D(Stenciled, place).rgb;
}

float4 NewerTargetsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(readCell(getCell(uv, 5, 2), getPlaceInCell(uv, 5, 2)), 1.0);
}

technique NewerTargets
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = NumbersPS;
		RenderTarget0 = One16Tex;
		RenderTarget1 = OneIntTex;
		RenderTarget2 = OneUintTex;
		RenderTarget3 = FourIntTex;
		RenderTarget4 = FourUintTex;
		RenderTarget5 = Three11Tex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = BlendPS;
		RenderTarget0 = AddedTex;
		RenderTarget1 = ReplacedTex;
		ClearRenderTargets = true;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = BlendAgainPS;
		RenderTarget0 = AddedTex;
		RenderTarget1 = ReplacedTex;
		BlendEnable0 = true;
		BlendEnable1 = false;
		SrcBlend = ONE;
		DestBlend = ONE;
		RenderTargetWriteMask1 = 0x3;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = WhitePS;
		RenderTarget = LevelsTex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = DarkPS;
		RenderTarget = LevelsTex;
		GenerateMipMaps = false;
	}
	pass
	{
		VertexShader = LeftHalfVS;
		RenderTarget = StenciledTex;
		ClearRenderTargets = true;
		StencilEnable = true;
		StencilPass = REPLACE;
		StencilRef = 1;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = WhitePS;
		RenderTarget = StenciledTex;
		StencilEnable = true;
		StencilFunc = EQUAL;
		StencilRef = 1;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = NewerTargetsPS;
	}
}
