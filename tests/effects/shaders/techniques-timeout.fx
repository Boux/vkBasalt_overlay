// Some techniques stop after a moment. The picture is only right without them, and red if one stops too late or too early.
#include "test.fxh"

uniform int FrameCount < source = "framecount"; >;

texture OnceTex { Width = 1; Height = 1; Format = R32F; };
sampler Once { Texture = OnceTex; };

texture LongTex { Width = 1; Height = 1; Format = R32F; };
sampler Long { Texture = LongTex; };

float FramePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return FrameCount + 1;
}

float4 RedPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0, 0.0, 0.0, 0.5);
}

float4 CheckPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float once = tex2Dfetch(Once, int2(0, 0)).x;
	float framesSinceLong = FrameCount + 1 - tex2Dfetch(Long, int2(0, 0)).x;
	// vkBasalt can be a few frames ahead: it writes the next number while the GPU still draws
	bool isWrong = once < 1.0 || FrameCount - once < 20.0 || abs(framesSinceLong) > 8.0;
	return isWrong ? float4(1.0, 0.0, 0.0, 1.0) : tex2D(BackBuffer, uv);
}

technique Once < timeout = 1; > { pass { VertexShader = FullScreenVS; PixelShader = FramePS; RenderTarget = OnceTex; } }
technique Long < timeout = 600000; > { pass { VertexShader = FullScreenVS; PixelShader = FramePS; RenderTarget = LongTex; } }
technique FlashBefore < timeout = 1; > { pass { VertexShader = FullScreenVS; PixelShader = RedPS; } }
technique Check { pass { VertexShader = FullScreenVS; PixelShader = CheckPS; } }
technique FlashAfter < timeout = 1; >
{
	pass { VertexShader = FullScreenVS; PixelShader = RedPS; BlendEnable = true; SrcBlend = SRCALPHA; DestBlend = INVSRCALPHA; }
}
