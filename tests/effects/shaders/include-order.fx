// Several packages have these files, and the wrong ones don't compile
#include "test.fxh"
#include "shared.fxh"
#include "own.fxh"

float4 IncludeOrderPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(uv.x < 0.5 ? getShared(uv) : getOwn(uv), 1.0);
}

technique IncludeOrder
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = IncludeOrderPS;
	}
}
