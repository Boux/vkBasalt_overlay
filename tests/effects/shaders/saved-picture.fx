// The last pass saves the finished picture for the next frame. The right half shows what it saved from the left half.
#include "test.fxh"

texture SavedTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler Saved { Texture = SavedTex; };

float4 InvertLeftPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float3 color = tex2D(BackBuffer, uv).rgb;
	return float4(uv.x < 0.5 ? 1.0 - color : color, 1.0);
}

float4 SwapChannelsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv).bgra;
}

float4 TintAndShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (uv.x < 0.5)
		return float4(tex2D(BackBuffer, uv).rgb * float3(1.0, 0.8, 0.5), 1.0);
	return tex2D(Saved, uv - float2(0.5, 0.0));
}

float4 SavePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv);
}

#define SCREEN_PASS(SHADER) pass { VertexShader = FullScreenVS; PixelShader = SHADER; }
#define SAVE_PASS pass { VertexShader = FullScreenVS; PixelShader = SavePS; RenderTarget = SavedTex; }

technique SaveAfterOne { SCREEN_PASS(TintAndShowPS) SAVE_PASS }
technique SaveAfterTwo { SCREEN_PASS(InvertLeftPS) SCREEN_PASS(TintAndShowPS) SAVE_PASS }
technique SaveAfterThree { SCREEN_PASS(InvertLeftPS) SCREEN_PASS(SwapChannelsPS) SCREEN_PASS(TintAndShowPS) SAVE_PASS }
