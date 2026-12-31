// Includes that only work on Windows, or if all packages are in the same folder. Every cell is green if the right file was found.
#include "Cells.fxh"
#include "cells.fxh"
#include "../Includes/Colors.fxh"
#include "..\..\includes\WITHOUT-GUARD.fxh"
#include "includes/without-guard.fxh"

#if exists "Cells.fxh"
	#define SEES_WRONG_CASE 1
#else
	#define SEES_WRONG_CASE 0
#endif

bool isRight(int index)
{
	if (index == 0) return FROM_COLORS + FROM_NAMES == 0.3 + 0.6;
	if (index == 1) return getWithoutGuard() == 7;
	if (index == 2) return SEES_WRONG_CASE == 0;
	return true;
}

float4 IncludeSearchPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float shade = 0.5 + 0.5 * getPlaceInCell(uv, 2, 2).x;
	return isRight(getCell(uv, 2, 2)) ? float4(0.0, shade, 0.0, 1.0) : float4(shade, 0.0, 0.0, 1.0);
}

technique IncludeSearch
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = IncludeSearchPS;
	}
}
