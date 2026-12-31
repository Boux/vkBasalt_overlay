// The config only has ShowMirrored, but the first technique has to run too
#include "test.fxh"

texture PreparedTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Prepared { Texture = PreparedTex; };

float4 InvertPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

float4 ShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(Prepared, uv);
}

float4 ShowMirroredPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(Prepared, 1.0 - uv);
}

technique Prepare < hidden = true; enabled = true; timeout = 1; > { pass { VertexShader = FullScreenVS; PixelShader = InvertPS; RenderTarget = PreparedTex; } }
technique Show { pass { VertexShader = FullScreenVS; PixelShader = ShowPS; } }
technique ShowMirrored { pass { VertexShader = FullScreenVS; PixelShader = ShowMirroredPS; } }
