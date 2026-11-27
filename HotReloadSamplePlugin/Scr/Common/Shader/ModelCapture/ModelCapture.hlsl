cbuffer cbPart : register(b0)
{
	row_major float4x4 g_World;
	row_major float4x4 g_ViewProj;
	row_major float4x4 g_View;
	float4 g_LightView;   // xyz: 光が来る向き（ビュー空間）, w: skinned
	float4 g_BaseColor;
};

cbuffer cbBones : register(b1)
{
	row_major float4x4 g_Bones[256];
};

Texture2D    g_Albedo  : register(t0);
SamplerState g_Sampler : register(s0);

struct VSInput
{
	float3 pos    : POSITION;
	float3 normal : NORMAL;
	float4 color  : COLOR;
	float2 uv     : TEXCOORD;
	float4 tangent: TANGENT;
	uint4  bones  : BLENDINDICES;
	float4 weights: BLENDWEIGHT;
};

struct VSOutput
{
	float4 pos     : SV_POSITION;
	float3 normalV : NORMAL;
	float2 uv      : TEXCOORD0;
	float4 color   : COLOR;
};

VSOutput VSMain(VSInput input)
{
	float4 p = float4(input.pos, 1.0f);
	float3 n = input.normal;
	if (g_LightView.w > 0.5f)
	{
		uint4 b = min(input.bones, uint4(255, 255, 255, 255));
		float4x4 skin =
			g_Bones[b.x] * input.weights.x +
			g_Bones[b.y] * input.weights.y +
			g_Bones[b.z] * input.weights.z +
			g_Bones[b.w] * input.weights.w;
		p = mul(p, skin);
		n = mul(n, (float3x3)skin);
	}
	float4 world = mul(p, g_World);
	float3 nWorld = mul(n, (float3x3)g_World);

	VSOutput o;
	o.pos = mul(world, g_ViewProj);
	o.normalV = mul(nWorld, (float3x3)g_View);
	o.uv = input.uv;
	o.color = input.color;
	return o;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
	float4 albedo = g_Albedo.Sample(g_Sampler, input.uv) * g_BaseColor * input.color;
	clip(albedo.a - 0.3f);

	float3 n = normalize(input.normalV);
	// 裏面が見えている時は法線を返す。布のような片面ポリゴンでも陰影が破綻しないように。
	if (n.z > 0.0f) n = -n;

	float3 l = normalize(g_LightView.xyz);
	float light = saturate(dot(n, l) * 0.5f + 0.5f);
	float lum = pow(max(dot(albedo.rgb, float3(0.2126f, 0.7152f, 0.0722f)), 0.0f), 1.0f / 2.2f);
	float rim = 1.0f - saturate(-n.z);
	return float4(light, lum, rim, 1.0f);
}
