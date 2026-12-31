// Every pass changes one cell of the screen and leaves the others alone, each in another way. They have to keep the picture.
// Each pass comes after one that changed something, because a leftover picture could be the right one otherwise.
#include "cells.fxh"

texture HalfDrawnTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler HalfDrawn { Texture = HalfDrawnTex; };

bool isInCell(float2 uv, int cell)
{
	return getCell(uv, 3, 2) == cell;
}

float4 drawOnlyCell(float2 uv, int cell, float3 color)
{
	if (!isInCell(uv, cell))
		discard;
	return float4(color, 1.0);
}

float4 InvertPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

float4 DiscardPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return drawOnlyCell(uv, 0, float3(1.0, 0.6, 0.0));
}

float4 BlendPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return isInCell(uv, 1) ? float4(0.0, 0.3, 0.6, 0.0) : 0.0;
}

float4 MaskPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return isInCell(uv, 2) ? float4(1.0, 0.0, 0.0, 1.0) : float4(tex2D(BackBuffer, uv).r, 0.0, 0.0, 1.0);
}

void QuadVS(in uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD)
{
	uv = float2((id % 2) / 3.0, 0.5 + (id / 2) * 0.5);
	position = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 QuadPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(0.2, 0.9, 0.3, 1.0);
}

float4 StencilPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return drawOnlyCell(uv, 4, 0.0);
}

float4 PurplePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(0.7, 0.2, 0.9, 1.0);
}

float4 DiscardInTexturePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (frac(uv.x * 30.0) < 0.5)
		discard;
	return float4(1.0, 1.0, 1.0, 1.0);
}

float4 ShowTexturePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return isInCell(uv, 5) ? tex2D(HalfDrawn, uv) : tex2D(BackBuffer, uv);
}

void HiddenVS(in uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD)
{
	FullScreenVS(id, position, uv);
	if (tex2Dfetch(HalfDrawn, int2(0, 0)).a == 0.0)
		position.xy = 0.0;
}

technique SkippedPixels
{
	pass { VertexShader = FullScreenVS; PixelShader = StencilPS; RenderTargetWriteMask = 0; StencilEnable = true; StencilPass = REPLACE; StencilRef = 1; }
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
	pass { VertexShader = FullScreenVS; PixelShader = DiscardPS; }
	pass { VertexShader = FullScreenVS; PixelShader = BlendPS; BlendEnable = true; SrcBlend = ONE; DestBlend = ONE; }
	pass { VertexShader = FullScreenVS; PixelShader = MaskPS; RenderTargetWriteMask = 1; }
	pass { VertexShader = QuadVS; PixelShader = QuadPS; VertexCount = 4; PrimitiveTopology = TRIANGLESTRIP; }
	pass { VertexShader = FullScreenVS; PixelShader = PurplePS; StencilEnable = true; StencilFunc = EQUAL; StencilRef = 1; }
	pass { VertexShader = FullScreenVS; PixelShader = PurplePS; RenderTarget = HalfDrawnTex; }
	pass { VertexShader = FullScreenVS; PixelShader = DiscardInTexturePS; RenderTarget = HalfDrawnTex; }
	pass { VertexShader = FullScreenVS; PixelShader = ShowTexturePS; }
}

// The last pass draws to the same image as the first one
technique Cleared
{
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
	pass { VertexShader = QuadVS; PixelShader = QuadPS; VertexCount = 4; PrimitiveTopology = TRIANGLESTRIP; ClearRenderTargets = true; }
}

// Nothing draws to HalfDrawnTex here, so the triangle is always hidden
technique Hidden
{
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
	pass { VertexShader = HiddenVS; PixelShader = PurplePS; }
}
