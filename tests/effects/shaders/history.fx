// Needs what it drew in earlier frames
#include "test.fxh"

uniform int FrameCount < source = "framecount"; >;

texture HistoryTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler History { Texture = HistoryTex; };

float4 HistoryPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	// In steps of 64, because vkBasalt can be a few frames ahead: it writes the next number while the GPU still draws
	if (uv.y > 0.95)
		return uv.x * 256.0 < FrameCount / 64 * 64 % 256 ? float4(1.0, 0.5, 0.0, 1.0) : float4(0.0, 0.0, 0.0, 1.0);
	return lerp(tex2D(History, uv), tex2D(BackBuffer, uv), 0.1);
}

float4 CopyPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv);
}

technique Trails
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = HistoryPS;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = CopyPS;
		RenderTarget = HistoryTex;
	}
}
