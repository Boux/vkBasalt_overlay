#pragma once
#include "test.fxh"

#define GROUPS_X ((BUFFER_WIDTH + 7) / 8)
#define GROUPS_Y ((BUFFER_HEIGHT + 7) / 8)

// The compute and pixel shaders do the same, so what they made has to be the same too. It's red where it isn't,
// and nothing else is as red.
float4 showDifference(float4 computed, float4 drawn, float tolerance)
{
	return any(abs(computed - drawn) > tolerance) ? float4(1.0, 0.0, 0.0, 1.0) : saturate(computed) * 0.9;
}
