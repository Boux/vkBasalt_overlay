// Textures with one or three dimensions
#include "compute.fxh"

// Compute shaders that write to all three dimensions, and to a smaller mip level

#define VOLUME_SIZE uint3(32, 24, 16)

texture3D VolumeTex { Width = 32; Height = 24; Depth = 16; Format = RGBA16F; MipLevels = 3; };
sampler3D Volume { Texture = VolumeTex; };
storage3D VolumeStorage { Texture = VolumeTex; };

texture3D LevelsTex { Width = 32; Height = 24; Depth = 16; Format = RGBA8; MipLevels = 2; };
sampler3D Levels { Texture = LevelsTex; };
storage3D SmallLevel { Texture = LevelsTex; MipLevel = 1; };

float4 getVolumeColor(float3 uvw)
{
	return float4(uvw.z, 1.0 - uvw.x, 0.5 * uvw.y + 0.25, 1.0);
}

void VolumeCS(uint3 id : SV_DispatchThreadID)
{
	tex3Dstore(VolumeStorage, id, getVolumeColor((id + 0.5) / VOLUME_SIZE));
}

void SmallLevelCS(uint3 id : SV_DispatchThreadID)
{
	tex3Dstore(SmallLevel, id, float4(id / 15.0, 1.0));
}

float4 VolumePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	// Closer to the edge, there aren't enough pixels to blend in the small levels
	float3 uvw = clamp(tex2D(BackBuffer, uv).rgb, 0.125, 0.875);
	float level = floor(uv.y * 3.0);
	uint3 pixel = uint3(uint2(position.xy) % uint2(16, 12), uint(position.x) / 16 % 8);
	float4 small = tex3Dfetch(Levels, pixel, 1);
	if (any(abs(small - float4(pixel / 15.0, 1.0)) > 0.002) || any(tex3Dsize(Levels, 1) != int3(16, 12, 8)))
		return float4(1.0, 0.0, 0.0, 1.0);
	return showDifference(tex3Dlod(Volume, float4(uvw, level)), getVolumeColor(uvw), 0.004);
}

technique Volume
{
	pass { ComputeShader = VolumeCS<8, 8, 8>; DispatchSizeX = 4; DispatchSizeY = 3; DispatchSizeZ = 2; }
	pass { ComputeShader = SmallLevelCS<4, 4, 4>; DispatchSizeX = 4; DispatchSizeY = 3; DispatchSizeZ = 2; GenerateMipMaps = false; }
	pass { VertexShader = FullScreenVS; PixelShader = VolumePS; }
}

// Counts the same pixels in one and in two dimensions, and remembers the last frames in a texture with one pixel

#define BINS 64

texture1D CountsTex { Width = BINS; Format = R32U; };
sampler1D<uint> Counts { Texture = CountsTex; };
storage1D<uint> CountsStorage { Texture = CountsTex; };

texture FlatCountsTex { Width = BINS; Height = 1; Format = R32U; };
sampler<uint> FlatCounts { Texture = FlatCountsTex; };
storage<uint> FlatCountsStorage { Texture = FlatCountsTex; };

texture1D RampTex { Width = BINS; Format = R16F; };
sampler1D Ramp { Texture = RampTex; };
storage1D RampStorage { Texture = RampTex; };

texture1D StateTex { Width = 1; Format = R32U; };
sampler1D<uint> State { Texture = StateTex; };
storage1D<uint> StateStorage { Texture = StateTex; };

void ClearCS(uint3 id : SV_DispatchThreadID)
{
	tex1Dstore(CountsStorage, id.x, 0u);
	tex2Dstore(FlatCountsStorage, uint2(id.x, 0), 0u);
	tex1Dstore(RampStorage, id.x, (id.x + 0.5) / BINS);
	if (id.x == 0)
		tex1Dstore(StateStorage, 0, max(tex1Dfetch(StateStorage, 0), 1000u) + 1u);
}

void CountCS(uint3 id : SV_DispatchThreadID)
{
	uint bin = uint(tex2Dfetch(BackBuffer, id.xy * 4).g * (BINS - 1));
	atomicAdd(CountsStorage, bin, 1u);
	atomicAdd(FlatCountsStorage, uint2(bin, 0), 1u);
}

float4 LinePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	uint bin = uint(uv.x * BINS);
	uint count = tex1Dfetch(Counts, bin);
	uint state = tex1Dfetch(State, 0);
	float position1D = clamp(uv.x, 0.5 / BINS, 1.0 - 0.5 / BINS);
	bool isWrong = count != tex2Dfetch(FlatCounts, uint2(bin, 0)) || tex1Dsize(Counts) != BINS || state <= 1000u || state > 2000u;
	if (isWrong || abs(tex1D(Ramp, uv.x).x - position1D) > 0.002)
		return float4(1.0, 0.0, 0.0, 1.0);
	float bar = count / 4000.0;
	return float4(lerp(tex2D(BackBuffer, uv).rgb * 0.5, float3(0.2, 0.8, 0.4), 1.0 - uv.y < bar), 1.0);
}

technique Line
{
	pass { ComputeShader = ClearCS<64, 1>; DispatchSizeX = 1; DispatchSizeY = 1; }
	pass { ComputeShader = CountCS<8, 8>; DispatchSizeX = BUFFER_WIDTH / 32; DispatchSizeY = BUFFER_HEIGHT / 32; }
	pass { VertexShader = FullScreenVS; PixelShader = LinePS; }
}

// .cube files

texture3D CubeTex < source = "lut.cube"; > { Width = 5; Height = 5; Depth = 5; Format = RGBA32F; };
sampler3D Cube { Texture = CubeTex; };

texture1D CurvesTex < source = "curves.cube"; > { Width = 4; Format = RGBA32F; };
sampler1D Curves { Texture = CurvesTex; };

texture1D RedCurveTex < source = "curves.cube"; > { Width = 4; Format = R32F; };
sampler1D RedCurve { Texture = RedCurveTex; };

texture1D ResizedCurvesTex < source = "curves.cube"; > { Width = 64; Format = RGBA32F; };
sampler1D ResizedCurves { Texture = ResizedCurvesTex; };

static const float3 CURVES[4] = { float3(0.0, 0.5, 0.0), float3(0.2, 0.6, 0.1), float3(0.8, 0.8, 0.5), float3(1.2, 1.0, 1.0) };

float4 FilesPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	int pixel = int(uv.x * 4.0);
	if (any(abs(tex1Dfetch(Curves, pixel) - float4(CURVES[pixel], 1.0)) > 0.0001) || abs(tex1Dfetch(RedCurve, pixel).x - CURVES[pixel].x) > 0.0001)
		return float4(1.0, 0.0, 0.0, 1.0);

	float3 color = tex2D(BackBuffer, uv).rgb;
	if (uv.y > 0.8)
		return float4(tex1D(ResizedCurves, color.r).r, tex1D(ResizedCurves, color.g).g, tex1D(ResizedCurves, color.b).b, 1.0);
	return float4(tex3D(Cube, color * (4.0 / 5.0) + 0.5 / 5.0).rgb, 1.0);
}

technique Files
{
	pass { VertexShader = FullScreenVS; PixelShader = FilesPS; }
}
