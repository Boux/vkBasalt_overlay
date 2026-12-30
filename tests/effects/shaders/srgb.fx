// Reading and writing with the conversion to linear colors
#include "test.fxh"

sampler LinearBackBuffer { Texture = BackBufferTex; SRGBTexture = true; };

float4 LinearPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(LinearBackBuffer, uv) * 0.5;
}

float4 HalfPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return uv.x < 0.5 ? tex2D(LinearBackBuffer, uv) : tex2D(BackBuffer, uv);
}

technique Srgb
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = LinearPS;
		SRGBWriteEnable = true;
	}
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = HalfPS;
	}
}
