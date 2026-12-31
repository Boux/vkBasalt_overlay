// Other shapes than one triangle, and what the vertex shader can give to the pixel shader
#include "test.fxh"

texture DrawnTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
texture HeightsTex { Width = 64; Height = 1; Format = R32F; };
sampler Drawn { Texture = DrawnTex; };
sampler Heights { Texture = HeightsTex; MinFilter = POINT; MagFilter = POINT; };

struct Vertex
{
	float4 position : SV_Position;
	float3 color : TEXCOORD1;
	nointerpolation float3 flatColor : TEXCOORD2;
	float2 uv : TEXCOORD0;
};

float4 toPosition(float2 uv)
{
	return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 getColor(uint id)
{
	return float3(id % 3 == 0, id % 3 == 1, id % 3 == 2);
}

float HeightsPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return dot(tex2D(BackBuffer, float2(uv.x, 0.4)).rgb, 1.0 / 3.0);
}

float4 BackgroundPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2D(BackBuffer, uv) * 0.3;
}

Vertex StripVS(uint id : SV_VertexID)
{
	Vertex vertex;
	vertex.uv = float2(id / 2 / 7.0, id % 2);
	vertex.position = toPosition(lerp(float2(0.05, 0.05), float2(0.45, 0.3 + 0.1 * (id / 2 % 2)), vertex.uv));
	vertex.color = getColor(id);
	vertex.flatColor = getColor(id + 1);
	return vertex;
}

Vertex TrianglesVS(uint id : SV_VertexID)
{
	Vertex vertex;
	vertex.uv = float2(id % 3 == 1, id % 3 == 2);
	vertex.position = toPosition(float2(0.55 + 0.1 * (id / 3), 0.05) + vertex.uv * float2(0.09, 0.35));
	vertex.color = getColor(id);
	vertex.flatColor = getColor(id / 3);
	return vertex;
}

float4 ShapePS(Vertex vertex) : SV_Target
{
	float2 checks = floor(vertex.position.xy / 8.0);
	float shade = (checks.x + checks.y) % 2.0 * 0.5 + 0.5;
	return float4((vertex.uv.y > 0.5 ? vertex.flatColor : vertex.color) * shade, 1.0);
}

void PointsVS(uint id : SV_VertexID, out float4 position : SV_Position, out float3 color : TEXCOORD)
{
	position = toPosition(float2(id % 40, id / 40) / 40.0 * float2(0.4, 0.4) + float2(0.05, 0.5) + 0.5 * PIXEL_SIZE);
	color = getColor(id);
}

void GraphVS(uint id : SV_VertexID, out float4 position : SV_Position, out float3 color : TEXCOORD)
{
	float height = tex2Dlod(Heights, float4((id + 0.5) / 64.0, 0.5, 0.0, 0.0)).x;
	position = toPosition(float2(0.55 + 0.4 * id / 64.0, 0.95 - 0.2 * height));
	color = 1.0;
}

void LinesVS(uint id : SV_VertexID, out float4 position : SV_Position, out float3 color : TEXCOORD)
{
	position = toPosition(float2(0.55 + 0.4 * (id / 2) / 20.0, id % 2 == 0 ? 0.55 : 0.7) + 0.5 * PIXEL_SIZE);
	color = getColor(id / 2);
}

float4 ColorPS(float4 position : SV_Position, float3 color : TEXCOORD) : SV_Target
{
	return float4(color, 1.0);
}

float4 ShowPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	return tex2Dfetch(Drawn, int4(position.xy, 0, 0));
}

technique Vertices
{
	pass { VertexShader = FullScreenVS; PixelShader = HeightsPS; RenderTarget = HeightsTex; }
	pass { VertexShader = FullScreenVS; PixelShader = BackgroundPS; RenderTarget = DrawnTex; }

	// Blending keeps what the earlier passes drew
#define DRAW(VS, PS, TYPE, COUNT) pass { \
	VertexShader = VS; PixelShader = PS; PrimitiveTopology = TYPE; VertexCount = COUNT; \
	RenderTarget = DrawnTex; BlendEnable = true; SrcBlend = ONE; DestBlend = ZERO; }
	DRAW(StripVS, ShapePS, TRIANGLESTRIP, 16)
	DRAW(TrianglesVS, ShapePS, TRIANGLELIST, 12)
	DRAW(PointsVS, ColorPS, POINTLIST, 1600)
	DRAW(GraphVS, ColorPS, LINESTRIP, 64)
	DRAW(LinesVS, ColorPS, LINELIST, 40)

	pass { VertexShader = FullScreenVS; PixelShader = ShowPS; }
}
