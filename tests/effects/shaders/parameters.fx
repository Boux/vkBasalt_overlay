// Every type of parameter, and a definition
#include "test.fxh"

#ifndef SWAP_CHANNELS
	#define SWAP_CHANNELS 0
#endif

uniform float Brightness < ui_type = "slider"; ui_min = 0.0; ui_max = 2.0; > = 1.0;
uniform float3 Tint < ui_type = "color"; > = float3(1.0, 1.0, 1.0);
uniform int Mode < ui_type = "combo"; ui_items = "Normal\0Inverted\0Grey\0"; > = 0;
uniform int2 Shift < ui_type = "slider"; ui_min = -50; ui_max = 50; > = int2(0, 0);
uniform uint Levels < ui_type = "slider"; ui_min = 2; ui_max = 255; > = 255;
uniform bool Mirror = false;

float4 ParametersPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (Mirror)
		uv.x = 1.0 - uv.x;
	float3 color = tex2D(BackBuffer, uv + Shift * PIXEL_SIZE).rgb;
	if (Mode == 1)
		color = 1.0 - color;
	if (Mode == 2)
		color = dot(color, float3(0.3, 0.6, 0.1));
#if SWAP_CHANNELS
	color = color.bgr;
#endif
	color *= Brightness * Tint;
	return float4(floor(color * Levels + 0.5) / Levels, 1.0);
}

technique Parameters
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = ParametersPS;
	}
}
