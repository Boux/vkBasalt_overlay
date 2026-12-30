// Blending, the write mask, clearing and the stencil buffer
#include "test.fxh"

texture AddedTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Added { Texture = AddedTex; };

float4 QuarterPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv) * 0.4;
}

float4 MarkCirclePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 fromCenter = (uv - 0.5) * float2(BUFFER_WIDTH * BUFFER_RCP_HEIGHT, 1.0);
	if (dot(fromCenter, fromCenter) > 0.15)
		discard;
	return float4(0.0, 0.0, 0.0, 0.0);
}

float4 MarkLeftPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (uv.x > 0.5)
		discard;
	return float4(0.0, 0.0, 0.0, 0.0);
}

float4 AddedPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(Added, uv);
}

float4 InvertedPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

// Can't be visible, because every technique starts with an empty stencil buffer
technique OldStencil
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = MarkLeftPS;
		RenderTarget = AddedTex;
		RenderTargetWriteMask = 0;
		StencilEnable = true;
		StencilPass = REPLACE;
		StencilRef = 1;
	}
}

technique Blending
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = QuarterPS;
		RenderTarget = AddedTex;
		ClearRenderTargets = true;
		BlendEnable = true;
		SrcBlend = ONE;
		DestBlend = ONE;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = QuarterPS;
		RenderTarget = AddedTex;
		BlendEnable = true;
		SrcBlend = ONE;
		DestBlend = ONE;
		RenderTargetWriteMask = 1;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = MarkCirclePS;
		RenderTarget = AddedTex;
		RenderTargetWriteMask = 0;
		StencilEnable = true;
		StencilPass = REPLACE;
		StencilRef = 1;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = AddedPS;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = InvertedPS;
		StencilEnable = true;
		StencilFunc = NOTEQUAL;
		StencilRef = 1;
		BlendEnable = true;
		SrcBlend = ONE;
		DestBlend = ZERO;
	}
}
