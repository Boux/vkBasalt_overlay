// White is close, black is far away
#include "test.fxh"

#ifndef RESHADE_DEPTH_INPUT_IS_REVERSED
	#define RESHADE_DEPTH_INPUT_IS_REVERSED 1
#endif

texture DepthTex : DEPTH;
sampler Depth { Texture = DepthTex; };

float4 DepthPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float distance = tex2D(Depth, uv).x;
#if RESHADE_DEPTH_INPUT_IS_REVERSED
	distance = 1.0 - distance;
#endif
	return float4(saturate((1.0 - distance) * 40.0).xxx, 1.0);
}

technique ShowDepth
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = DepthPS;
	}
}
