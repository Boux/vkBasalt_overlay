// The things that shaders are written with: loops, structs, arrays, matrices, conversions...
#include "cells.fxh"

struct Light
{
	float3 color;
	float2 place;
};

static const float WEIGHTS[4] = { 0.1, 0.2, 0.3, 0.4 };
static const float2 CORNERS[3] = { float2(0.2, 0.2), float2(0.8, 0.3), float2(0.5, 0.8) };
static const int COUNT = 3 + 4 / 2;

namespace Helpers
{
	float twice(float value) { return value * 2.0; }
	float2 twice(float2 value) { return value * 2.0 + 0.1; }
}

void swap(inout float a, inout float b)
{
	float old = a;
	a = b;
	b = old;
}

void split(float3 color, out float brightness, out float3 rest)
{
	brightness = dot(color, 1.0 / 3.0);
	rest = color - brightness;
}

Light makeLight(int index)
{
	Light light;
	light.place = CORNERS[index];
	light.color = 0.0;
	light.color[index] = 1.0;
	return light;
}

float3 lights(float2 place)
{
	float3 color = 0.0;
	for (int i = 0; i < 3; i++)
	{
		Light light = makeLight(i);
		color += light.color * saturate(1.0 - distance(light.place, place) * 2.0);
	}
	return color;
}

float loops(float2 place)
{
	float sum = 0.0;
	for (int i = 0, last = 10; i < last; ++i)
	{
		if (i == 2)
			continue;
		if (i > place.x * 10.0)
			break;
		sum += 0.05;
	}
	int steps = 0;
	while (steps < place.y * 5.0)
		steps++;
	do
	{
		sum += 0.02;
	} while (--steps > 0);
	return sum;
}

float3 choices(float2 place)
{
	switch (int(place.x * 5.0))
	{
		case 0:
			return float3(1.0, 0.0, 0.0);
		case 1:
			place.y *= 0.5;
			break;
		default:
			place.y = 1.0 - place.y;
			break;
	}
	return place.y > 0.5 ? float3(0.0, place.y, 0.0) : float3(0.0, 0.0, place.y);
}

float3 swizzles(float2 place)
{
	float4 color = float4(place, 0.3, 0.8);
	color.zy = color.xw;
	color.bgr *= float3(0.5, 0.6, 0.7);
	color.x += color.wwww.y * 0.1;
	return color.zxy;
}

float3 matrices(float2 place)
{
	float2x2 turn = float2x2(0.8, -0.6, 0.6, 0.8);
	float2 turned = mul(turn, place);
	float3x3 wide = float3x3(place, turned, 0.5, 0.2, place * 0.5, 0.1);
	turn[1][0] = 0.1;
	turn._m01 += 0.3;
	return float3(mul(turn, turned), dot(wide[1], wide[2])) + wide._m20_m21_m00 * 0.2;
}

float3 whole(float2 place)
{
	int a = int(place.x * 200.0);
	uint b = uint(place.y * 100.0);
	int3 result = int3(a & 0x3F, (a << 2) ^ b, a | 0x81);
	result.x += a / 7 - ~a % 5;
	b >>= 1u;
	result.y = result.y % 64 + (b != 20u ? 0 : 64);
	return result / 255.0;
}

float3 conversions(float2 place)
{
	bool left = place.x < 0.5;
	bool2 lower = place > 0.4;
	float number = left + lower.y * 0.25;
	int truncated = place.x * 7.9;
	float3 spread = number * 0.5;
	spread.g = truncated / 8.0;
	spread.b = !left && !(lower.x || lower.y) ? 1.0 : 0.2;
	return spread;
}

float3 calls(float2 place)
{
	float a = place.x, b = place.y;
	swap(a, b);
	float brightness;
	float3 rest;
	split(float3(a, b * 0.5, 0.2), brightness, rest);
	return float3(Helpers::twice(brightness) * 0.5, Helpers::twice(rest.xy) * 0.5 + 0.2);
}

float3 arrays(float2 place)
{
	float values[4];
	for (int i = 0; i < 4; i++)
		values[i] = WEIGHTS[i] * (i + 1);
	int index = int(place.x * 4.0);
	values[index] += place.y * 0.3;
	return float3(values[index], values[3 - index], WEIGHTS[index] * COUNT * 0.3);
}

float4 LanguagePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	const float2 place = getPlaceInCell(uv, 3, 3);
	float3 color = 0.0;
	[branch] switch (getCell(uv, 3, 3))
	{
		case 0: color = lights(place); break;
		case 1: color = loops(place); break;
		case 2: color = choices(place); break;
		case 3: color = swizzles(place); break;
		case 4: color = matrices(place); break;
		case 5: color = whole(place); break;
		case 6: color = conversions(place); break;
		case 7: color = calls(place); break;
		case 8: color = arrays(place); break;
	}
	return float4(color, 1.0);
}

technique Language
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = LanguagePS;
	}
}
