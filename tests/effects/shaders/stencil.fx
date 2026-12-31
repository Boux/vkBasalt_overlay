// Every stencil operation and comparison. The screen has four columns with different numbers in the stencil buffer.
// Each row uses them for something else.
#include "cells.fxh"

texture ShownTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Shown { Texture = ShownTex; };

float4 drawPart(bool isInside, float3 color)
{
	if (!isInside)
		discard;
	return float4(color, 1.0);
}

#define COLUMN_SHADER(COLUMN) float4 Column##COLUMN##PS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return drawPart(int(uv.x * 4.0) == COLUMN, 0.0); }
COLUMN_SHADER(0) COLUMN_SHADER(1) COLUMN_SHADER(2) COLUMN_SHADER(3)

#define ROW_SHADER(ROW) float4 Row##ROW##PS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return drawPart(int(uv.y * 18.0) == ROW, float3(1.0, 0.8, 0.2)); }
ROW_SHADER(0) ROW_SHADER(1) ROW_SHADER(2) ROW_SHADER(3) ROW_SHADER(4) ROW_SHADER(5)
ROW_SHADER(6) ROW_SHADER(7) ROW_SHADER(8) ROW_SHADER(9) ROW_SHADER(10) ROW_SHADER(11)
ROW_SHADER(12) ROW_SHADER(13) ROW_SHADER(14) ROW_SHADER(15) ROW_SHADER(16) ROW_SHADER(17)

#define NUMBER_SHADER(NUMBER) float4 Number##NUMBER##PS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target { return drawPart(uv.y < 10.0 / 18.0, frac(NUMBER * float3(0.31, 0.43, 0.59))); }
NUMBER_SHADER(0) NUMBER_SHADER(1) NUMBER_SHADER(2) NUMBER_SHADER(3)
NUMBER_SHADER(7) NUMBER_SHADER(253) NUMBER_SHADER(254) NUMBER_SHADER(255)

float4 ClearPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(0.2, 0.2, 0.2, 1.0);
}

float4 ShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(Shown, uv);
}

#define DRAW(SHADER, MASK) VertexShader = FullScreenVS; PixelShader = SHADER; RenderTarget = ShownTex; RenderTargetWriteMask = MASK; BlendEnable = true; StencilEnable = true;
#define FILL(COLUMN, NUMBER) pass { DRAW(Column##COLUMN##PS, 0) StencilPass = REPLACE; StencilRef = NUMBER; }
#define CHANGE(ROW, OPERATION) pass { DRAW(Row##ROW##PS, 0) StencilPass = OPERATION; StencilRef = 7; }
#define COMPARE(ROW, FUNCTION) pass { DRAW(Row##ROW##PS, 15) StencilFunc = FUNCTION; StencilRef = 1; }
#define SHOW(NUMBER) pass { DRAW(Number##NUMBER##PS, 15) StencilFunc = EQUAL; StencilRef = NUMBER; }

technique Stencil
{
	pass { DRAW(ClearPS, 15) }
	FILL(0, 0) FILL(1, 1) FILL(2, 2) FILL(3, 255)

	CHANGE(0, ZERO) CHANGE(1, KEEP) CHANGE(2, REPLACE) CHANGE(3, INVERT)
	CHANGE(4, INCR) CHANGE(5, INCRSAT) CHANGE(6, DECR) CHANGE(7, DECRSAT)
	pass { DRAW(Row8PS, 0) StencilFunc = NEVER; StencilFail = REPLACE; StencilRef = 7; }
	pass { DRAW(Row9PS, 0) StencilPass = REPLACE; StencilRef = 7; StencilWriteMask = 2; }

	COMPARE(10, NEVER) COMPARE(11, LESS) COMPARE(12, EQUAL) COMPARE(13, LEQUAL)
	COMPARE(14, GREATER) COMPARE(15, NOTEQUAL) COMPARE(16, GEQUAL)
	pass { DRAW(Row17PS, 15) StencilFunc = EQUAL; StencilRef = 1; StencilReadMask = 1; }

	SHOW(0) SHOW(1) SHOW(2) SHOW(3) SHOW(7) SHOW(253) SHOW(254) SHOW(255)
	pass { VertexShader = FullScreenVS; PixelShader = ShowPS; }
}
