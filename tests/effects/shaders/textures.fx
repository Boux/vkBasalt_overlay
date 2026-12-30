// Image files in different formats and sizes, and the ways to read them
#include "test.fxh"

texture ColorTex < source = "tiles.png"; > { Width = 64; Height = 64; Format = RGBA8; };
texture GreyTex < source = "tiles.png"; > { Width = 64; Height = 64; Format = R8; };
texture TwoChannelTex < source = "tiles.png"; > { Width = 64; Height = 64; Format = RG8; };
texture ResizedTex < source = "tiles.png"; > { Width = 48; Height = 100; Format = RGBA8; MipLevels = 5; };

sampler Wrap { Texture = ColorTex; AddressU = WRAP; AddressV = WRAP; };
sampler Clamp { Texture = ColorTex; AddressU = CLAMP; AddressV = CLAMP; };
sampler Mirror { Texture = GreyTex; AddressU = MIRROR; AddressV = MIRROR; };
sampler Border { Texture = TwoChannelTex; AddressU = BORDER; AddressV = BORDER; };
sampler Sharp { Texture = ResizedTex; MinFilter = POINT; MagFilter = POINT; MipFilter = POINT; };

float4 TexturesPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 tile = uv * float2(3.0, 2.0);
	float2 inside = frac(tile) * 2.5 - 0.5;
	int index = int(tile.x) + 3 * int(tile.y);
	float3 color;
	if (index == 0)
		color = tex2D(Wrap, inside).rgb;
	else if (index == 1)
		color = tex2D(Clamp, inside).rgb;
	else if (index == 2)
		color = tex2D(Mirror, inside).xxx;
	else if (index == 3)
		color = tex2D(Border, inside).rgb;
	else if (index == 4)
		color = tex2D(Sharp, inside).rgb;
	else
		color = tex2Dlod(Sharp, float4(inside, 0.0, 2.0)).rgb;
	return float4(lerp(tex2D(BackBuffer, uv).rgb, color, 0.8), 1.0);
}

technique Textures
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = TexturesPS;
	}
}
