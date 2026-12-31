// Macros, conditions and includes. Every cell is green if the preprocessor did what it should.
#include "cells.fxh"
#include "includes\colors.fxh"
#include "includes/colors.fxh"
#include "includes/names.fxh"

#ifndef CHOICE
	#define CHOICE 2
#endif

#if CHOICE == 1
	#define CHOSEN 0
#elif CHOICE > 1 && !defined(MISSING)
	#define CHOSEN 1
#else
	#define CHOSEN 0
#endif

#ifdef MISSING
	#error "this definition doesn't exist"
	#include "missing.fxh"
#endif

#define JOIN(a, b) a##b
#define COUNTED(name) name + name
#define SUM(a, b) ((a) + (b))
#define LONG(value) \
	float longMacro() \
	{ \
		return value; \
	}
LONG(0.25)

#define NESTED SUM(SUM(1, 2), JOIN(1, 0))
#define TEMPORARY 1
#undef TEMPORARY

#if (1 + 2 * 3 == 7) && (0x10 >> 2 == 4) && (7 % 4 == 3) && (-1 < 0) && (~0 == -1) || MISSING
	#define ARITHMETIC 1
#else
	#define ARITHMETIC 0
#endif

bool isRight(int index)
{
	if (index == 0) return CHOSEN == 1;
	if (index == 1) return ARITHMETIC == 1;
	if (index == 2) return NESTED == 13;
	if (index == 3) return longMacro() == 0.25;
	if (index == 4) return FROM_COLORS + FROM_NAMES == 0.3 + 0.6;
	if (index == 5) return JOIN(CHO, SEN) == 1;
#ifndef TEMPORARY
	if (index == 6) return true;
#endif
	if (index == 7) return abs(BUFFER_WIDTH * BUFFER_RCP_WIDTH - 1.0) < 0.001;
	if (index == 8) return BUFFER_COLOR_BIT_DEPTH == 8 && BUFFER_COLOR_SPACE == 1;
	if (index == 9) return __RENDERER__ >= 0x20000 && __RESHADE__ >= 40700;
	if (index == 10) return __RESHADE_PERFORMANCE_MODE__ == 1;
	if (index == 11) return COUNTED(2) * 3 == 8;
	return false;
}

float4 DefinitionsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	float shade = 0.5 + 0.5 * getPlaceInCell(uv, 4, 3).x;
	return isRight(getCell(uv, 4, 3)) ? float4(0.0, shade, 0.0, 1.0) : float4(shade, 0.0, 0.0, 1.0);
}

technique Definitions
{
	pass
	{
		VertexShader = FullScreenVS;
		PixelShader = DefinitionsPS;
	}
}
