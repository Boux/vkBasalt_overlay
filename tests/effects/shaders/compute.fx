// Compute shaders, and what can go wrong between them and the other passes
#include "compute.fxh"

uniform float Strength < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.5;

#define SCREEN_TEXTURE(NAME, FORMAT, LEVELS) \
	texture NAME##Tex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = FORMAT; MipLevels = LEVELS; }; \
	sampler NAME { Texture = NAME##Tex; };
SCREEN_TEXTURE(Computed, RGBA16F, 1)
SCREEN_TEXTURE(Drawn, RGBA16F, 1)
storage ComputedStorage { Texture = ComputedTex; };

// Several passes that need each other

float4 InvertPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(1.0 - tex2D(BackBuffer, uv).rgb, 1.0);
}

float4 blur(float2 uv)
{
	float4 color = 0.0;
	for (int x = -3; x <= 3; x++)
		color += tex2Dlod(BackBuffer, float4(uv + float2(x * 2 + 0.5, 0.0) * PIXEL_SIZE * Strength, 0.0, 0.0));
	return color / 7.0;
}

float4 darken(float4 color, float2 uv)
{
	return color * (0.5 + 0.5 * uv.y);
}

void BlurCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedStorage, id.xy, blur((id.xy + 0.5) * PIXEL_SIZE));
}

float4 BlurPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return blur(uv);
}

void DarkenCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedStorage, id.xy, darken(tex2Dfetch(ComputedStorage, id.xy), (id.xy + 0.5) * PIXEL_SIZE));
}

float4 DarkenPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(0.0, 0.0, 0.0, 0.5 + 0.5 * uv.y);
}

float4 StripesPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(0.1, 0.2, 0.3, 0.0) * (frac(uv.x * 10.0) < 0.3);
}

float4 CompareScreensPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return showDifference(tex2D(Computed, uv), tex2D(Drawn, uv), 0.002);
}

#define DRAW_ADDITION BlendEnable = true; BlendOp = ADD; SrcBlend = ONE; DestBlend = ONE;
#define DRAW_MULTIPLICATION BlendEnable = true; SrcBlend = ZERO; DestBlend = SRCALPHA; SrcBlendAlpha = ZERO; DestBlendAlpha = SRCALPHA;

technique Chain
{
	pass { VertexShader = FullScreenVS; PixelShader = InvertPS; }
	pass { ComputeShader = BlurCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { VertexShader = FullScreenVS; PixelShader = StripesPS; RenderTarget = ComputedTex; DRAW_ADDITION }
	pass { ComputeShader = DarkenCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { ComputeShader = DarkenCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { VertexShader = FullScreenVS; PixelShader = BlurPS; RenderTarget = DrawnTex; }
	pass { VertexShader = FullScreenVS; PixelShader = StripesPS; RenderTarget = DrawnTex; DRAW_ADDITION }
	pass { VertexShader = FullScreenVS; PixelShader = DarkenPS; RenderTarget = DrawnTex; DRAW_MULTIPLICATION }
	pass { VertexShader = FullScreenVS; PixelShader = DarkenPS; RenderTarget = DrawnTex; DRAW_MULTIPLICATION }
	pass { VertexShader = FullScreenVS; PixelShader = CompareScreensPS; }
}

// Smaller levels: made by vkBasalt on the left, by the shader on the right

SCREEN_TEXTURE(ComputedLevels, RGBA16F, 5)
SCREEN_TEXTURE(DrawnLevels, RGBA16F, 5)
SCREEN_TEXTURE(OwnLevels, RGBA16F, 3)
storage ComputedLevelsStorage { Texture = ComputedLevelsTex; };
storage OwnLevel0 { Texture = OwnLevelsTex; };
storage OwnLevel1 { Texture = OwnLevelsTex; MipLevel = 1; };
storage OwnLevel2 { Texture = OwnLevelsTex; MipLevel = 2; };

void CopyCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedLevelsStorage, id.xy, tex2Dfetch(BackBuffer, id.xy));
}

float4 CopyPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv);
}

float4 getStripes(int2 position, int level)
{
	return float4(level == 0, level != 1, level != 0, 1.0) * ((position.x + position.y) / 16 % 2 ? 0.5 : 1.0);
}

void OwnLevelsCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(OwnLevel0, id.xy, getStripes(id.xy, 0));
	if (all(id.xy < uint2(BUFFER_WIDTH, BUFFER_HEIGHT) / 2))
		tex2Dstore(OwnLevel1, id.xy, getStripes(id.xy, 1));
	if (all(id.xy < uint2(BUFFER_WIDTH, BUFFER_HEIGHT) / 4))
		tex2Dstore(OwnLevel2, id.xy, getStripes(id.xy, 2));
}

float4 LevelsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	if (uv.x > 0.5)
		return tex2Dlod(OwnLevels, float4(uv, 0.0, floor(uv.y * 3.0)));
	float4 place = float4(uv, 0.0, floor(uv.y * 5.0));
	return showDifference(tex2Dlod(ComputedLevels, place), tex2Dlod(DrawnLevels, place), 0.002);
}

technique Levels
{
	pass { ComputeShader = CopyCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { ComputeShader = OwnLevelsCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; GenerateMipMaps = false; }
	pass { VertexShader = FullScreenVS; PixelShader = CopyPS; RenderTarget = DrawnLevelsTex; }
	pass { VertexShader = FullScreenVS; PixelShader = LevelsPS; }
}

// How often each brightness is in the picture. Only works if threads count together.

#define BINS 64
#define SAMPLES_X 160
#define SAMPLES_Y 88

texture ComputedCountsTex { Width = BINS; Height = 1; Format = R32U; };
texture SharedCountsTex { Width = BINS; Height = 1; Format = R32U; };
texture DrawnCountsTex { Width = BINS; Height = 1; Format = R32F; };
sampler<uint> ComputedCounts { Texture = ComputedCountsTex; MinFilter = POINT; MagFilter = POINT; };
sampler<uint> SharedCounts { Texture = SharedCountsTex; MinFilter = POINT; MagFilter = POINT; };
sampler DrawnCounts { Texture = DrawnCountsTex; MinFilter = POINT; MagFilter = POINT; };
storage<uint> ComputedCountsStorage { Texture = ComputedCountsTex; };
storage<uint> SharedCountsStorage { Texture = SharedCountsTex; };

groupshared uint counts[BINS];

int getBin(int2 place)
{
	float4 color = tex2Dfetch(BackBuffer, place * int2(BUFFER_WIDTH, BUFFER_HEIGHT) / int2(SAMPLES_X, SAMPLES_Y));
	return min(int(dot(color.rgb, 1.0 / 3.0) * BINS), BINS - 1);
}

void ClearCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedCountsStorage, id.xy, 0u);
	tex2Dstore(SharedCountsStorage, id.xy, 0u);
}

void CountCS(uint3 id : SV_DispatchThreadID)
{
	atomicAdd(ComputedCountsStorage, int2(getBin(id.xy), 0), 1u);
}

void CountTogetherCS(uint3 id : SV_DispatchThreadID, uint index : SV_GroupIndex)
{
	if (index < BINS)
		counts[index] = 0u;
	barrier();
	atomicAdd(counts[getBin(id.xy)], 1u);
	barrier();
	if (index < BINS)
		atomicAdd(SharedCountsStorage, int2(index, 0), counts[index]);
}

void CountVS(in uint id : SV_VertexID, out float4 position : SV_Position)
{
	int bin = getBin(int2(id % SAMPLES_X, id / SAMPLES_X));
	position = float4((bin + 0.5) / BINS * 2.0 - 1.0, 0.0, 0.0, 1.0);
}

float CountPS(float4 position : SV_Position) : SV_Target
{
	return 1.0;
}

float4 HistogramPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	int2 bin = int2(uv.x * BINS, 0);
	uint count = uv.y < 0.5 ? tex2Dfetch(ComputedCounts, bin) : tex2Dfetch(SharedCounts, bin);
	if (count != uint(tex2Dfetch(DrawnCounts, bin).x))
		return float4(1.0, 0.0, 0.0, 1.0);
	return float4((frac((1.0 - uv.y) * 2.0) < count / 2000.0).xxx, 1.0);
}

technique Histogram
{
	pass { ComputeShader = ClearCS<BINS, 1>; DispatchSizeX = 1; DispatchSizeY = 1; }
	pass { ComputeShader = CountCS<8, 8>; DispatchSizeX = SAMPLES_X / 8; DispatchSizeY = SAMPLES_Y / 8; }
	pass { ComputeShader = CountTogetherCS<16, 8>; DispatchSizeX = SAMPLES_X / 16; DispatchSizeY = SAMPLES_Y / 8; }
	pass { VertexShader = CountVS; PixelShader = CountPS; RenderTarget = DrawnCountsTex; ClearRenderTargets = true; DRAW_ADDITION PrimitiveTopology = POINTLIST; VertexCount = SAMPLES_X * SAMPLES_Y; }
	pass { VertexShader = FullScreenVS; PixelShader = HistogramPS; }
}

// What compute shaders wrote in earlier frames

SCREEN_TEXTURE(ComputedHistory, RGBA32F, 1)
SCREEN_TEXTURE(DrawnHistory, RGBA32F, 1)
storage ComputedHistoryStorage { Texture = ComputedHistoryTex; };

void HistoryCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedHistoryStorage, id.xy, lerp(tex2Dfetch(ComputedHistoryStorage, id.xy), tex2Dfetch(BackBuffer, id.xy), 0.1));
}

float4 HistoryPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(tex2D(BackBuffer, uv).rgb, 0.1);
}

float4 CompareHistoryPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return showDifference(tex2D(ComputedHistory, uv).rgbr, tex2D(DrawnHistory, uv).rgbr, 0.01);
}

technique History
{
	pass { ComputeShader = HistoryCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { VertexShader = FullScreenVS; PixelShader = HistoryPS; RenderTarget = DrawnHistoryTex; BlendEnable = true; SrcBlend = SRCALPHA; DestBlend = INVSRCALPHA; }
	pass { VertexShader = FullScreenVS; PixelShader = CompareHistoryPS; }
}

// Functions that write to a storage or read it. They get storages with different formats, some also used without a function.

SCREEN_TEXTURE(ComputedCopy, RGBA8, 1)
SCREEN_TEXTURE(DrawnCopy, RGBA8, 1)
storage ComputedCopyStorage { Texture = ComputedCopyTex; };

void writePicture(storage target, uint2 pixel, uint2 from, float brightness)
{
	tex2Dstore(target, pixel, float4(tex2Dfetch(BackBuffer, from).rgb * brightness, 1.0));
}

void writeMirrored(storage target, uint2 pixel, float brightness)
{
	writePicture(target, pixel, uint2(BUFFER_WIDTH - 1 - pixel.x, pixel.y), brightness);
}

float4 readSwapped(storage source, uint2 pixel)
{
	return tex2Dfetch(source, pixel).bgra;
}

void WriteInFunctionsCS(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= BUFFER_WIDTH || id.y >= BUFFER_HEIGHT)
		return;
	writeMirrored(ComputedStorage, id.xy, 0.8);
	writePicture(ComputedCopyStorage, id.xy, id.xy, 1.0);
}

void ReadInFunctionCS(uint3 id : SV_DispatchThreadID)
{
	tex2Dstore(ComputedStorage, id.xy, tex2Dfetch(ComputedStorage, id.xy) + readSwapped(ComputedCopyStorage, id.xy));
}

float4 CopyPixelsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return float4(tex2Dfetch(BackBuffer, uint2(position.xy)).rgb, 1.0);
}

float4 FunctionsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	uint2 pixel = uint2(position.xy);
	return float4(tex2Dfetch(BackBuffer, uint2(BUFFER_WIDTH - 1 - pixel.x, pixel.y)).rgb * 0.8, 1.0) + tex2Dfetch(DrawnCopy, pixel).bgra;
}

technique Functions
{
	pass { ComputeShader = WriteInFunctionsCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { ComputeShader = ReadInFunctionCS<8, 8>; DispatchSizeX = GROUPS_X; DispatchSizeY = GROUPS_Y; }
	pass { VertexShader = FullScreenVS; PixelShader = CopyPixelsPS; RenderTarget = DrawnCopyTex; }
	pass { VertexShader = FullScreenVS; PixelShader = FunctionsPS; RenderTarget = DrawnTex; }
	pass { VertexShader = FullScreenVS; PixelShader = CompareScreensPS; }
}
