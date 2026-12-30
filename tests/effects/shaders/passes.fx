// The number of passes that draw to the screen decides which images they take turns with. The result shows if one is
// missing, or if they run in another order.
#include "test.fxh"

float4 ShiftPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv + float2(20.0, 10.0) * PIXEL_SIZE);
}

float4 MirrorPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, float2(1.0 - uv.x, uv.y));
}

float4 InvertLeftPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float4 color = tex2D(BackBuffer, uv);
	return uv.x < 0.4 ? float4(1.0 - color.rgb, 1.0) : color;
}

#define SHIFT  pass { VertexShader = FullScreenVS; PixelShader = ShiftPS; }
#define MIRROR pass { VertexShader = FullScreenVS; PixelShader = MirrorPS; }
#define INVERT pass { VertexShader = FullScreenVS; PixelShader = InvertLeftPS; }

technique OnePass { INVERT }
technique TwoPasses { INVERT MIRROR }
technique ThreePasses { INVERT MIRROR SHIFT }
technique FourPasses { SHIFT INVERT MIRROR INVERT }
