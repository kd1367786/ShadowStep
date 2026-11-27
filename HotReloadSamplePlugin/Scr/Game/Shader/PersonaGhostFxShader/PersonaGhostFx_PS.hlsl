// ステージセレクトのゴースト（3Dモデル）の、ふれあいのエフェクト。
//   mode 0（g_C[0].w < 0.5）: 粒（人魂・キラキラ・Zzz・怒りマーク・汗）
//   mode 1                  : なでた手の軌跡（光の筋）
// 2D UI（上の帯など）より手前に出すため、sys_PersonaGhostFx（518）が描く。
// 座標は cmp_PersonaBackdrop と同じ。画面中心が原点、縦を1、+Yが下。

cbuffer cbHotReloadFullscreen : register(b0)
{
	float4 g_C[23];
};

// ---- mode 0: 粒 ----
// g_C[0]: time, opacity, aspect, mode
// g_C[1]: centerX, centerY, height, -（ゴーストの位置と大きさ）
// g_C[2]: 人魂の色  g_C[3]: キラキラの色  g_C[4]: 墨
// g_C[5..22]: 粒 18個。x, y（中心からの相対。高さを1）, size（0で無し）, type + alpha * 0.99
//
// ---- mode 1: 軌跡 ----
// g_C[1]: 軌跡の色 rgb
// g_C[5..22]: 軌跡の点 18個（古い順）。x, y（画面座標）, 経過 0..1, 0: 無し / 1: 線の始まり / 2: 前の点とつなぐ
static const int kFirstParticle = 5;
static const int kParticleCount = 18;

struct PSInput
{
	float4 Pos : SV_POSITION;
	float2 UV  : TEXCOORD0;
};

void Over(inout float4 acc, float3 color, float alpha)
{
	alpha = saturate(alpha);
	acc.rgb = color * alpha + acc.rgb * (1.0f - alpha);
	acc.a = alpha + acc.a * (1.0f - alpha);
}

float SMin(float a, float b, float k)
{
	float h = saturate(0.5f + 0.5f * (b - a) / k);
	return lerp(b, a, h) - k * h * (1.0f - h);
}

float SdSegment(float2 p, float2 a, float2 b)
{
	float2 pa = p - a;
	float2 ba = b - a;
	float h = saturate(dot(pa, ba) / max(dot(ba, ba), 1.0e-6f));
	return length(pa - ba * h);
}

// 幅 aa の境目を持つ塗り。d<0 が内側。
float Fill(float d, float aa)
{
	return 1.0f - smoothstep(-aa, aa, d);
}


float SdTriangle(float2 p, float2 p0, float2 p1, float2 p2)
{
	float2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
	float2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
	float2 pq0 = v0 - e0 * saturate(dot(v0, e0) / dot(e0, e0));
	float2 pq1 = v1 - e1 * saturate(dot(v1, e1) / dot(e1, e1));
	float2 pq2 = v2 - e2 * saturate(dot(v2, e2) / dot(e2, e2));
	float s = sign(e0.x * e2.y - e0.y * e2.x);
	float2 d = min(min(float2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
		float2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
		float2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
	return -sqrt(d.x) * sign(d.y);
}

// 人魂（ひとだま）。下が丸く、上へ揺らめきながら細く尖る炎。
float SdWisp(float2 u, float time, float seed)
{
	// 上へ行くほど横へゆらす
	float k = saturate((0.25f - u.y) / 1.2f);
	u.x -= sin(time * 7.0f + seed * 6.2831f + u.y * 3.0f) * 0.22f * k * k;
	float dc = length(u - float2(0.0f, 0.25f)) - 0.48f;
	float dt = SdTriangle(u, float2(0.0f, -0.98f), float2(-0.40f, 0.12f), float2(0.40f, 0.12f));
	return SMin(dc, dt, 0.12f);
}

float4 DrawParticles(float2 ac, float aa)
{
	float2 c = g_C[1].xy;
	float h = max(g_C[1].z, 1.0e-4f);
	float3 wispCol = g_C[2].rgb;
	float time = g_C[0].x;
	float3 sparkleCol = g_C[3].rgb;
	float3 inkCol = g_C[4].rgb;

	float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
	[loop]
	for (int i = 0; i < kParticleCount; ++i)
	{
		float4 pt = g_C[kFirstParticle + i];
		float size = pt.z * h;
		if (size <= 1.0e-4f) continue;
		float2 pos = c + pt.xy * h;
		float2 u = (ac - pos) / size;
		if (any(abs(u) > 1.4f)) continue;

		float type = floor(pt.w);
		float alpha = saturate(frac(pt.w) / 0.99f);
		float aaU = aa / size;
		float d = 1.0f;
		float3 fillCol = wispCol;
		float border = 0.16f;
		float3 borderCol = float3(1.0f, 1.0f, 1.0f);

		if (type < 0.5f)            // 人魂
		{
			float seed = frac(dot(pt.xy, float2(12.9898f, 78.233f)) * 4.37f);
			d = SdWisp(u, time, seed);
			border = 0.0f;
			// 青白いにじみ
			float halo = (1.0f - smoothstep(-0.05f, 0.55f, d)) * 0.45f;
			Over(acc, wispCol, halo * alpha);
		}
		else if (type < 1.5f)       // キラキラ
		{
			float s = sqrt(abs(u.x)) + sqrt(abs(u.y));
			d = (s - 1.0f) * 0.35f;
			fillCol = sparkleCol;
			border = 0.0f;
			// 光のにじみ
			float glow = (1.0f - smoothstep(0.0f, 0.9f, length(u))) * 0.35f;
			Over(acc, sparkleCol, glow * alpha);
		}
		else if (type < 2.5f)       // Z
		{
			float2 a0 = float2(-0.45f, -0.45f), a1 = float2(0.45f, -0.45f);
			float2 a2 = float2(-0.45f, 0.45f), a3 = float2(0.45f, 0.45f);
			d = min(min(SdSegment(u, a0, a1), SdSegment(u, a1, a2)), SdSegment(u, a2, a3)) - 0.12f;
			fillCol = float3(1.0f, 1.0f, 1.0f);
			borderCol = inkCol;
			border = 0.12f;
		}
		else if (type < 3.5f)       // 怒りマーク
		{
			float2 qa = abs(u);
			float dArc = abs(length(qa - float2(1.0f, 1.0f)) - 0.72f) - 0.13f;
			dArc = max(dArc, max(qa.x, qa.y) - 1.0f);
			d = dArc;
			fillCol = float3(1.0f, 0.22f, 0.30f);
		}
		else                        // 汗
		{
			float dc = length(u - float2(0.0f, 0.2f)) - 0.45f;
			float dt = SdTriangle(u, float2(0.0f, -0.85f), float2(-0.38f, 0.05f), float2(0.38f, 0.05f));
			d = SMin(dc, dt, 0.05f);
			fillCol = float3(0.62f, 0.86f, 1.0f);
		}

		if (border > 0.0f) Over(acc, borderCol, Fill(d - border, aaU) * alpha);
		Over(acc, fillCol, Fill(d, aaU) * alpha);
		// 人魂の芯は白く
		if (type < 0.5f)
		{
			float dCore = length((u - float2(0.0f, 0.28f)) / float2(0.55f, 0.6f)) - 0.45f;
			Over(acc, lerp(wispCol, float3(1.0f, 1.0f, 1.0f), 0.75f), Fill(dCore * 0.5f, aaU) * alpha * 0.9f);
		}
	}
	return acc;
}

// ---------------------------------------------------------------
// mode 1: なでた手の軌跡
// ---------------------------------------------------------------
float4 DrawTrail(float2 ac, float aa)
{
	float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
	float3 col = g_C[1].rgb;
	float core = 0.0f;
	float glow = 0.0f;
	float sparkle = 0.0f;
	[loop]
	for (int i = 0; i < kParticleCount; ++i)
	{
		float4 p = g_C[kFirstParticle + i];
		if (p.w < 0.5f) continue;
		float age = saturate(p.z);
		float life = pow(1.0f - age, 1.3f);
		// 新しいほど太く柔らかい。手でなでた跡のように、ふわっと広がって細く消える
		float width = lerp(0.016f, 0.004f, age);
		float d;
		if (p.w > 1.5f && i > 0 && g_C[kFirstParticle + i - 1].w > 0.5f)
		{
			d = SdSegment(ac, g_C[kFirstParticle + i - 1].xy, p.xy);
		}
		else
		{
			d = length(ac - p.xy);
		}
		if (d > width * 4.0f + 0.03f) continue;
		core = max(core, Fill(d - width * 0.3f, aa) * life);
		glow = max(glow, exp(-(d * d) / (width * width * 5.0f)) * life);

		// 軌跡の上できらめく小さな星（点ごとに明滅をずらす）
		float fi = float(i);
		float2 starPos = p.xy + float2(sin(fi * 12.9898f), cos(fi * 78.233f)) * width * 1.5f;
		float2 su = (ac - starPos) / max(width * 1.3f, 1.0e-4f);
		float star = sqrt(abs(su.x)) + sqrt(abs(su.y));
		float twinkle = saturate(0.5f + 0.5f * sin(g_C[0].x * 18.0f + fi * 1.7f));
		sparkle = max(sparkle, Fill((star - 1.0f) * width * 0.4f, aa) * life * twinkle);
	}
	Over(acc, col, glow * 0.7f);
	Over(acc, lerp(col, float3(1.0f, 1.0f, 1.0f), 0.85f), core * 0.9f);
	Over(acc, float3(1.0f, 0.97f, 0.85f), sparkle);
	return acc;
}

float4 main(PSInput input) : SV_TARGET
{
	float opacity = saturate(g_C[0].y);
	if (opacity <= 0.001f) discard;
	float aspect = max(g_C[0].z, 0.01f);
	float2 ac = float2((input.UV.x - 0.5f) * aspect, input.UV.y - 0.5f);
	float aa = max(fwidth(ac.y), 1.0e-4f) * 0.9f;

	float4 acc;
	if (g_C[0].w > 0.5f)
	{
		acc = DrawTrail(ac, aa);
	}
	else
	{
		acc = DrawParticles(ac, aa);
	}
	if (acc.a <= 0.001f) discard;
	return float4(saturate(acc.rgb / acc.a), saturate(acc.a) * opacity);
}
