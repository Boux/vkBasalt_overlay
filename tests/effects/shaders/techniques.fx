// The second technique needs what the first one draws
#include "test.fxh"

texture PreparedTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Prepared { Texture = PreparedTex; };

float4 MirrorPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, 1.0 - uv);
}

float4 HalfPreparedPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return uv.x < 0.5 ? tex2D(Prepared, uv) : tex2D(BackBuffer, uv);
}

float4 InvertPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

technique Prepare
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = MirrorPS;
		RenderTarget = PreparedTex;
	}
}

technique HalfPrepared
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = HalfPreparedPS;
	}
}

technique Invert
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = InvertPS;
	}
}
