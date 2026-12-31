// White is close, black is far away
#include "test.fxh"

#ifndef RESHADE_DEPTH_INPUT_IS_REVERSED
	#define RESHADE_DEPTH_INPUT_IS_REVERSED 1
#endif

texture DepthTex : DEPTH;
sampler Depth { Texture = DepthTex; };

float getDepth(float2 uv)
{
	float distance = tex2Dlod(Depth, float4(uv, 0.0, 0.0)).x;
#if RESHADE_DEPTH_INPUT_IS_REVERSED
	distance = 1.0 - distance;
#endif
	return saturate((1.0 - distance) * 40.0);
}

float4 DepthPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(getDepth(uv).xxx, 1.0);
}

technique ShowDepth
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = DepthPS;
	}
}

texture ComputedDepthTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = R32F; };
sampler ComputedDepth { Texture = ComputedDepthTex; };
storage<float> ComputedDepthStorage { Texture = ComputedDepthTex; };

void DepthCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedDepthStorage, id.xy, getDepth((id.xy + 0.5) * PIXEL_SIZE));
}

float4 ComputedDepthPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(tex2D(ComputedDepth, uv).x, 0.0, 0.0, 1.0);
}

technique ComputeDepth
{
	pass
	{
		ComputeShader = DepthCS<8, 8>;
		DispatchSizeX = (BUFFER_WIDTH + 7) / 8;
		DispatchSizeY = (BUFFER_HEIGHT + 7) / 8;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = ComputedDepthPS;
	}
}
