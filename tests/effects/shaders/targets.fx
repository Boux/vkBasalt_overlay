// Textures that passes draw to: several at once, other sizes and formats, and smaller levels
#include "test.fxh"

texture HalfSizeTex { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = RGBA8; };
texture BrightTex { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = RGBA16F; };
texture LevelsTex { Width = 256; Height = 256; Format = RGBA8; MipLevels = 7; };
texture SingleTex { Width = 1; Height = 1; Format = R32F; };

sampler HalfSize { Texture = HalfSizeTex; };
sampler Bright { Texture = BrightTex; };
sampler Levels { Texture = LevelsTex; };
sampler Single { Texture = SingleTex; };

void SplitPS(float4 position : SV_Position, float2 uv : TEXCOORD, out float4 color : SV_Target0, out float4 bright : SV_Target1)
{
	color = tex2D(BackBuffer, uv);
	bright = float4(color.rgb * step(0.6, color.rgb) * 4.0, 1.0);
}

float4 CopyPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(HalfSize, uv);
}

float SinglePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return dot(tex2Dlod(Levels, float4(0.5, 0.5, 0.0, 6.0)).rgb, 1.0 / 3.0);
}

float4 CombinePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (uv.y > 0.9)
		return float4(tex2D(Single, uv).xxx, 1.0);
	if (uv.x < 0.33)
		return tex2D(HalfSize, uv);
	if (uv.x < 0.66)
		return float4(tex2D(Bright, uv).rgb * 0.25, 1.0);
	return tex2Dlod(Levels, float4(uv, 0.0, 4.0));
}

technique Targets
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = SplitPS;
		RenderTarget0 = HalfSizeTex;
		RenderTarget1 = BrightTex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = CopyPS;
		RenderTarget = LevelsTex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = SinglePS;
		RenderTarget = SingleTex;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = CombinePS;
	}
}
