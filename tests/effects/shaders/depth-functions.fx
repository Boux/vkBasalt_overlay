// Reads the depth in a function that's called by another one. The depth is only captured if vkBasalt notices that.
#include "test.fxh"

texture DepthTex : DEPTH;
texture DistanceTex { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = R32F; };
sampler Depth { Texture = DepthTex; };
sampler Distance { Texture = DistanceTex; };

float readAnything(sampler source, float2 uv)
{
	return tex2Dlod(source, float4(uv, 0.0, 0.0)).x;
}

float getDistance(float2 uv)
{
	return readAnything(Depth, uv);
}

float4 InvertPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

float DistancePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return getDistance(uv);
}

float4 ShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(tex2D(BackBuffer, uv).rg, frac(tex2D(Distance, uv).x * 20.0), 1.0);
}

technique WithoutDepth
{
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
}

technique WithDepth
{
	pass { VertexShader = FullScreenVS; PixelShader = DistancePS; RenderTarget = DistanceTex; }
	pass { VertexShader = FullScreenVS; PixelShader = ShowPS; }
}
