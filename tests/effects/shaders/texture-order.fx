// Several packages have these files, and the wrong ones aren't images
#include "test.fxh"

texture SharedTex < source = "shared.png"; > { Width = 8; Height = 8; };
texture OwnTex < source = "own.png"; > { Width = 8; Height = 8; };
sampler Shared { Texture = SharedTex; };
sampler Own { Texture = OwnTex; };

float4 TextureOrderPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return uv.x < 0.5 ? tex2D(Shared, uv) : tex2D(Own, uv);
}

technique TextureOrder
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = TextureOrderPS;
	}
}
