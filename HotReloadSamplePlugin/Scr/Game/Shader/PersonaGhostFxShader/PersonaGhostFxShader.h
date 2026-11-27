#pragma once

#include "Pch.h"

#include <array>
#include <DirectXMath.h>
#include <string>

#include "Scr/Common/Shader/FullscreenShader2D/HotReloadFullscreenShader2D.h"

namespace HRShader
{
	// ステージセレクトのゴースト（3Dモデル）の、ふれあいのエフェクトを描く。
	//   Draw      : 粒（人魂・キラキラ・Zzz・怒りマーク・汗）
	//   DrawTrail : なでた手の軌跡（光の筋）
	// 動きは PersonaGhostBrain が決め、このクラスは渡された位置と大きさで描くだけ。
	class PersonaGhostFxShader final
	{
	public:
		enum class ParticleType : int
		{
			Wisp = 0,    // 人魂
			Sparkle = 1, // キラキラ
			Sleep = 2,   // Z
			Anger = 3,   // 怒りマーク
			Sweat = 4,   // 汗
		};

		// 位置はゴーストの中心からの相対（ゴーストの高さを1、+Yが下）。
		struct Particle
		{
			DirectX::XMFLOAT2 position{ 0.0f, 0.0f };
			float size = 0.0f;  // 0で無し
			ParticleType type = ParticleType::Wisp;
			float alpha = 1.0f;
		};
		static constexpr int kMaxParticles = 18;

		// 軌跡の点（画面座標）。age は 0..1 で、1 で消える。connect なら1つ前の点と線でつなぐ。
		struct TrailPoint
		{
			DirectX::XMFLOAT2 position{ 0.0f, 0.0f };
			float age = 0.0f;
			bool connect = false;
		};
		static constexpr int kMaxTrail = 18;

		struct TrailParams
		{
			float time = 0.0f;
			float opacity = 1.0f;
			DirectX::XMFLOAT4 trailColor{ 0.85f, 0.75f, 1.0f, 1.0f };
			std::array<TrailPoint, kMaxTrail> trail{};
			int trailCount = 0;
		};

		struct Params
		{
			float time = 0.0f;
			float opacity = 1.0f;
			DirectX::XMFLOAT2 center{ -0.58f, -0.11f };
			float height = 0.46f;
			DirectX::XMFLOAT4 wispColor{ 0.72f, 0.55f, 1.0f, 1.0f };
			DirectX::XMFLOAT4 sparkleColor{ 1.0f, 0.95f, 0.72f, 1.0f };
			DirectX::XMFLOAT4 inkColor{ 0.03f, 0.015f, 0.07f, 1.0f };
			std::array<Particle, kMaxParticles> particles{};
			int count = 0;
		};

		PersonaGhostFxShader() = default;
		~PersonaGhostFxShader() = default;

		bool EnsureReady();
		// srv は何でもよい（シェーダーは読まない）。全画面2Dの土台がテクスチャ付きの描画でだけ大きい定数を渡せるため。
		void Draw(const Params& params, ID3D12DescriptorHeap* srvHeap, D3D12_GPU_DESCRIPTOR_HANDLE dummySrv);
		void DrawTrail(const TrailParams& params, ID3D12DescriptorHeap* srvHeap, D3D12_GPU_DESCRIPTOR_HANDLE dummySrv);
		void Term();

	private:
		FullscreenShader2D m_shader;
	};
}
