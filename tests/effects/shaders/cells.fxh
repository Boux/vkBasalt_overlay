// Splits the screen into cells, so that one picture can show many results
#pragma once
#include "test.fxh"

int getCell(float2 uv, int columns, int rows)
{
	return int(uv.x * columns) + columns * int(uv.y * rows);
}

float2 getPlaceInCell(float2 uv, int columns, int rows)
{
	return frac(uv * float2(columns, rows));
}
