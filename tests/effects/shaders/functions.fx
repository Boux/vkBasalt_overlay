// Every built-in function for numbers, each in its own cell
#include "cells.fxh"

float3 callFunction(int index, float x, float y)
{
	float3 a = float3(x, y, x * y);
	float3 b = float3(0.7 - y, x + 0.3, 0.5);
	float3 small = float3(x, y, 0.3) * 0.5;
	float3 positive = abs(a) + 0.1;
	float3x3 rotated = float3x3(a, b, float3(0.2, 0.4, x));
	float3 result = 0.0;

	if (index == 0) result = abs(a);
	if (index == 1) result = acos(small);
	if (index == 2) result = all(a > 0.0);
	if (index == 3) result = any(a > 0.0);
	if (index == 4) result = asfloat(asint(a) ^ asint(1.0) ^ asint(1.0));
	if (index == 5) result = asin(small);
	if (index == 6) result = (asuint(positive) >> 20) * 0.001;
	if (index == 7) result = atan(a);
	if (index == 8) result = atan2(a, b);
	if (index == 9) result = ceil(a);
	if (index == 10) result = clamp(a, -0.5, b);
	if (index == 11) result = cos(a);
	if (index == 12) result = cosh(a);
	if (index == 13) result = cross(a, b);
	if (index == 14) result = ddx(a) * 20.0;
	if (index == 15) result = ddy(a) * 20.0;
	if (index == 16) result = degrees(a) * 0.01;
	if (index == 17) result = determinant(rotated);
	if (index == 18) result = distance(a, b);
	if (index == 19) result = dot(a, b);
	if (index == 20) result = exp(a) * 0.3;
	if (index == 21) result = exp2(a) * 0.3;
	if (index == 22) result = faceforward(a, b, a);
	if (index == 23) result = floor(a);
	if (index == 24) result = frac(a);
	if (index == 25) result = (asint(a) >> 23) * 0.002;
	if (index == 26) result = fwidth(a) * 20.0;
	if (index == 27) result = isinf(1.0 / floor(positive));
	if (index == 28) result = isnan(sqrt(floor(a)));
	if (index == 29) result = ldexp(a, round(b));
	if (index == 30) result = length(a);
	if (index == 31) result = lerp(a, b, 0.3);
	if (index == 32) result = log(positive);
	if (index == 33) result = log10(positive);
	if (index == 34) result = log2(positive);
	if (index == 35) result = mad(a, b, 0.2);
	if (index == 36) result = max(a, b);
	if (index == 37) result = min(a, b);
	if (index == 38) { float3 whole; result = modf(a * 2.0, whole) + whole * 0.2; }
	if (index == 39) result = mul(rotated, a);
	if (index == 40) result = mul(a, rotated);
	if (index == 41) result = mul(rotated, transpose(rotated))[1];
	if (index == 42) result = normalize(a);
	if (index == 43) result = pow(positive, b);
	if (index == 44) result = radians(a * 50.0);
	if (index == 45) result = rcp(positive);
	if (index == 46) result = reflect(a, normalize(b));
	if (index == 47) result = refract(normalize(a), normalize(b), 0.8);
	if (index == 48) result = round(a);
	if (index == 49) result = rsqrt(positive);
	if (index == 50) result = saturate(a);
	if (index == 51) result = sign(a);
	if (index == 52) result = sin(a);
	if (index == 53) { float3 cosine; sincos(a, result, cosine); result += cosine * 0.3; }
	if (index == 54) result = sinh(a);
	if (index == 55) result = smoothstep(-0.5, 0.8, a);
	if (index == 56) result = sqrt(positive);
	if (index == 57) result = step(a, b);
	if (index == 58) result = tan(small);
	if (index == 59) result = tanh(a);
	if (index == 60) result = trunc(a);
	if (index == 61) result = a % 0.7;
	if (index == 62) result = (int3(a * 10.0) % 4) * 0.2;
	if (index == 63) result = abs(int3(a * 10.0)) * 0.1;
	return result;
}

float4 FunctionsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float2 inside = getPlaceInCell(uv, 8, 8) * 4.0 - 2.0;
	return float4(callFunction(getCell(uv, 8, 8), inside.x, inside.y) * 0.25 + 0.5, 1.0);
}

technique Functions
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = FunctionsPS;
	}
}
