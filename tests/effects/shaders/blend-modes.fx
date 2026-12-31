// Every way to blend, each in its own cell. The lowest part of a cell shows the alpha channel.
#include "cells.fxh"

texture BlendedTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Blended { Texture = BlendedTex; };

float4 BackgroundPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 place = getPlaceInCell(uv, 4, 4);
	return float4(place.x, 0.6, 1.0 - place.x, 0.3 + 0.5 * place.y);
}

float4 drawCell(float2 uv, int cell)
{
	if (getCell(uv, 4, 4) != cell)
		discard;
	float2 place = getPlaceInCell(uv, 4, 4);
	return float4(place.y, 1.0 - place.y, 0.7, 0.9 - 0.6 * place.x);
}

float4 ShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float4 color = tex2D(Blended, uv);
	return float4(getPlaceInCell(uv, 4, 4).y > 0.8 ? color.aaa : color.rgb, 1.0);
}

#define CELL_SHADER(CELL) float4 Cell##CELL##PS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return drawCell(uv, CELL); }
CELL_SHADER(0) CELL_SHADER(1) CELL_SHADER(2) CELL_SHADER(3)
CELL_SHADER(4) CELL_SHADER(5) CELL_SHADER(6) CELL_SHADER(7)
CELL_SHADER(8) CELL_SHADER(9) CELL_SHADER(10) CELL_SHADER(11)
CELL_SHADER(12) CELL_SHADER(13) CELL_SHADER(14) CELL_SHADER(15)

#define BLEND(CELL, SOURCE, DEST, OPERATION, SOURCE_ALPHA, DEST_ALPHA, OPERATION_ALPHA) pass { \
	VertexShader = FullScreenVS; PixelShader = Cell##CELL##PS; RenderTarget = BlendedTex; BlendEnable = true; \
	SrcBlend = SOURCE; DestBlend = DEST; BlendOp = OPERATION; \
	SrcBlendAlpha = SOURCE_ALPHA; DestBlendAlpha = DEST_ALPHA; BlendOpAlpha = OPERATION_ALPHA; }

technique BlendModes
{
	pass { VertexShader = FullScreenVS; PixelShader = BackgroundPS; RenderTarget = BlendedTex; }

	BLEND(0, ZERO, INVDESTALPHA, ADD, ONE, ZERO, ADD)
	BLEND(1, ONE, INVDESTCOLOR, ADD, ZERO, ONE, ADD)
	BLEND(2, SRCCOLOR, DESTALPHA, ADD, SRCALPHA, ZERO, ADD)
	BLEND(3, SRCALPHA, DESTCOLOR, ADD, INVSRCALPHA, ZERO, ADD)
	BLEND(4, INVSRCCOLOR, INVSRCALPHA, ADD, DESTALPHA, ZERO, ADD)
	BLEND(5, INVSRCALPHA, INVSRCCOLOR, ADD, INVDESTALPHA, ZERO, ADD)
	BLEND(6, DESTCOLOR, SRCALPHA, ADD, ZERO, SRCALPHA, ADD)
	BLEND(7, DESTALPHA, SRCCOLOR, ADD, ZERO, INVSRCALPHA, ADD)
	BLEND(8, INVDESTCOLOR, ONE, ADD, ZERO, DESTALPHA, ADD)
	BLEND(9, INVDESTALPHA, ZERO, ADD, ZERO, INVDESTALPHA, ADD)
	BLEND(10, ONE, ONE, SUBTRACT, ONE, ONE, REVSUBTRACT)
	BLEND(11, ONE, ONE, REVSUBTRACT, ONE, ONE, SUBTRACT)
	BLEND(12, ONE, ONE, MIN, ONE, ONE, MAX)
	BLEND(13, ONE, ONE, MAX, ONE, ONE, MIN)
	BLEND(14, SRCALPHA, INVSRCALPHA, ADD, ONE, INVSRCALPHA, ADD)

	pass { VertexShader = FullScreenVS; PixelShader = Cell15PS; RenderTarget = BlendedTex; BlendEnable = true; RenderTargetWriteMask = 10; }
	pass { VertexShader = FullScreenVS; PixelShader = ShowPS; }
}
