cbuffer cbPostProcess : register(b0)
{
	float4 Params0;
	float4 Params1;
	float4 ScreenSize;
	float4 Reserved;
	// Scene grade (3D scene only, applied before 2D/UI is drawn on top).
	// All zero = plain copy. Set by PostProcessShader::SetSceneGradeOverride.
	// Params2: desaturate, darken, vignette, contrast
	// Params3: tint rgb, tint amount
	float4 Params2;
	float4 Params3;
};

Texture2D g_SrcTex : register(t0);
SamplerState g_Sampler : register(s0);

struct PSInput
{
	float4 Pos : SV_POSITION;
	float2 UV  : TEXCOORD0;
};

float3 ApplySceneGrade(float3 c, float2 uv)
{
	float desaturate = saturate(Params2.x);
	float darken = saturate(Params2.y);
	float vignette = saturate(Params2.z);
	float contrast = clamp(Params2.w, -0.9, 2.0);
	float tintAmount = saturate(Params3.w);

	c = max(c, 0.0);
	float luma = dot(c, float3(0.2126, 0.7152, 0.0722));

	// Drain color toward luminance.
	c = lerp(c, luma.xxx, desaturate);

	// Re-color with the tint while keeping the brightness shape (monochrome-tint look).
	c = lerp(c, luma * Params3.rgb, tintAmount);

	// Contrast around middle grey in linear HDR (power curve keeps it positive).
	c = 0.18 * pow(max(c / 0.18, 0.0), 1.0 + contrast);

	// Darken the whole image.
	c *= 1.0 - darken;

	// Vignette closing in from the screen edges (aspect corrected).
	float aspect = (ScreenSize.y > 0.0) ? ScreenSize.x / ScreenSize.y : 1.0;
	float2 d = (uv - 0.5) * float2(aspect, 1.0);
	float r = length(d);
	c *= 1.0 - vignette * smoothstep(0.20, 0.95, r);

	return c;
}

float4 main(PSInput input) : SV_TARGET
{
	float4 c = g_SrcTex.Sample(g_Sampler, input.UV);
	if (Params2.x + Params2.y + Params2.z + abs(Params2.w) + Params3.w > 0.0001)
	{
		c.rgb = ApplySceneGrade(c.rgb, input.UV);
	}
	return c;
}
