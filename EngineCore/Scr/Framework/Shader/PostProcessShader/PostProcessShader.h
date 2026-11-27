#pragma once
#include "Framework/Shader/ShaderHotReload/ShaderHotReload.h"
#include "Framework/Graphics/Resources/Texture.h"
#include "Framework/Graphics/Resources/ConstantBuffer.h"
#include "Framework/Graphics/Resources/RenderTarget.h"

class ENGINECORE_API PostProcessShader
{
public:
	struct PostCB
	{
		DirectX::XMFLOAT4 Params0;
		DirectX::XMFLOAT4 Params1;
		DirectX::XMFLOAT4 ScreenSize;
		DirectX::XMFLOAT4 Reserved;
		DirectX::XMFLOAT4 Params2;
		DirectX::XMFLOAT4 Params3;
		DirectX::XMFLOAT4 Params4;
		DirectX::XMFLOAT4 Params5;
	};

	struct ColorGradingSettings
	{
		float exposure = 1.0f;
		float contrast = 1.0f;
		float saturation = 1.0f;
		float temperature = 0.0f;
		float tint = 0.0f;
		float shadowLift = 0.0f;
		float shadowThreshold = 0.30f;
		DirectX::XMFLOAT3 lift = DirectX::XMFLOAT3(0.0f, 0.0f, 0.0f);
		DirectX::XMFLOAT3 gamma = DirectX::XMFLOAT3(1.0f, 1.0f, 1.0f);
		DirectX::XMFLOAT3 gain = DirectX::XMFLOAT3(1.0f, 1.0f, 1.0f);
	};

	// ゲーム側の演出（死亡時など）で、3Dシーンだけに掛ける色の変化。
	// Bloom合成の前段（3D → PostRT のコピー）で掛けるので、後から描く 2D / UI の色は変わらない。
	// 全部 0 なら何もしない。
	struct SceneGradeOverride
	{
		float desaturate = 0.0f;   // 0..1。1で白黒。
		float darken = 0.0f;       // 0..1。全体を暗くする。
		float vignette = 0.0f;     // 0..1。画面の縁から暗くする。
		float contrast = 0.0f;     // -0.9..2。0で変えない。
		DirectX::XMFLOAT3 tint = DirectX::XMFLOAT3(1.0f, 1.0f, 1.0f);
		float tintAmount = 0.0f;   // 0..1。明るさを保ったまま tint の色へ寄せる。
	};
	void SetSceneGradeOverride(const SceneGradeOverride& grade) { m_sceneGrade = grade; }
	const SceneGradeOverride& GetSceneGradeOverride() const { return m_sceneGrade; }

	PostProcessShader() = default;
	~PostProcessShader() = default;

	bool Init();
	void Term();

	// ポストエフェクト設定。
	void Draw(const Texture* srcTex, const DirectX::XMFLOAT4* params = nullptr);
	void DrawFinalToRtv(const Texture* srcTex, D3D12_CPU_DESCRIPTOR_HANDLE dstRtv, uint32_t outW, uint32_t outH, const DirectX::XMFLOAT4* params = nullptr);
	void DrawToRtv(const Texture* srcTex, D3D12_CPU_DESCRIPTOR_HANDLE dstRtv, uint32_t outW, uint32_t outH, const DirectX::XMFLOAT4* params = nullptr);

	void DrawToRtvSDR(const Texture* srcTex, D3D12_CPU_DESCRIPTOR_HANDLE dstRtv, uint32_t outW, uint32_t outH, const DirectX::XMFLOAT4* params = nullptr);

	void DrawBloom(const Texture* sceneTex);
	void DrawBrightBloom(const Texture* sceneTex);
	void DrawBrightBloom(const Texture* sceneTex, D3D12_CPU_DESCRIPTOR_HANDLE outRtv, UINT outW, UINT outH);

	void SetBloomParams(float threshold, float softKnee, float intensity, float blurScale)
	{
		m_threshold = threshold;
		m_softKnee = softKnee;
		m_intensity = intensity;
		m_blurScale = blurScale;
	}

	void SetFinalExposure(float exposure)
	{
		m_colorGrade.exposure = (exposure < 0.0f) ? 0.0f : exposure;
	}

	float GetFinalExposure() const
	{
		return m_colorGrade.exposure;
	}

	// 最終の色調補正の値。2D描画側で「トーンマップ後にこの色を出したい」時に逆算するのに使う。
	const ColorGradingSettings& GetColorGradingSettings() const
	{
		return m_colorGrade;
	}

	// --- 出力ディザ（バンディング対策）---
	// 最終出力を 8bit / 10bit へ丸める直前に、三角分布ノイズを 1LSB 幅で足す。
	// strength は LSB 単位。1.0 が標準、0 で無効。
	void SetOutputDitherStrength(float strength)
	{
		m_ditherStrength = (strength < 0.0f) ? 0.0f : ((strength > 2.0f) ? 2.0f : strength);
	}
	float GetOutputDitherStrength() const { return m_ditherStrength; }

	void SetColorGradingSettings(const ColorGradingSettings& settings);

	void SetColorGrading(float shadowLift, float shadowThreshold, float saturation, float contrast)
	{
		ColorGradingSettings s = m_colorGrade;
		s.shadowLift = shadowLift;
		s.shadowThreshold = shadowThreshold;
		s.saturation = saturation;
		s.contrast = contrast;
		SetColorGradingSettings(s);
	}

	void SetShadowLift(float shadowLift, float shadowThreshold = 0.30f)
	{
		ColorGradingSettings s = m_colorGrade;
		s.shadowLift = shadowLift;
		s.shadowThreshold = shadowThreshold;
		SetColorGradingSettings(s);
	}

	// 32x32x32 = 1024x32, 64x64x64 = 4096x64.
	void SetColorGradingLut(const Texture* lutTex, float intensity);

	// DX11 時代の BeginRT 相当の描画先設定。
	void BeginRit(const float clearColor[4] = nullptr);

	// DX11版の EndBright / Bloom 互換用。
	void EndBright(bool enableBloom = true);

	// StandardShader から呼び出す補助処理。
	D3D12_CPU_DESCRIPTOR_HANDLE GetSceneRtv() const { return m_rtScene.GetRtv(); }
	const Texture* GetSceneTex() const { return &m_texScene; }

	// 実行中にシェーダーファイルが保存された時に ShaderHotReload から呼ばれる。PSO だけを作り直す。
	bool ReloadPipelines();

private:
	bool EnsureSceneTargets();
	bool CreateRootSignature();
	bool CreatePipelineStates();
	bool EnsureBloomTargets(uint32_t sourceW = 0, uint32_t sourceH = 0);
	bool BuildMultiMipBloom(const Texture* sceneTex, const Texture* brightMaskTex, float sceneBrightStrength, float brightMaskStrength);

	static bool CompileFromFile(const std::wstring& path,
		const std::string& entry,
		const std::string& target,
		Microsoft::WRL::ComPtr<ID3DBlob>& outBlob);

	void SetSceneBrightStrength(float v) { m_sceneBrightStrength = v; }

private:
	float m_sceneBrightStrength = 0.0f; // シーン輝度の加算強度（0で無効）。

	Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSig;
	ShaderReloadHandle m_shaderReload;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoCopy;      // SDR 最終トーンマップを R8G8B8A8 バックバッファへ出力。
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoCopyR10;   // SDR 最終トーンマップを R10G10B10A2 バックバッファへ出力するフォールバック。
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoCopyHDR10; // HDR10 最終出力を R10G10B10A2 PQ/Rec.2020 バックバッファへ出力。
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoCopyHDR;   // HDR を R16G16B16A16_FLOAT ターゲットへコピー。
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoExtract;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoDownsample;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoBlur;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoCombine;

	ConstantBuffer<PostCB> m_cb;

	static constexpr uint32_t kBloomMipCount = 5;
	RenderTarget m_rtBloomMip[kBloomMipCount];
	Texture      m_texBloomMip[kBloomMipCount];
	uint32_t     m_bloomMipW[kBloomMipCount] = {};
	uint32_t     m_bloomMipH[kBloomMipCount] = {};


	uint32_t m_bloomW = 0;
	uint32_t m_bloomH = 0;
	bool m_brightUsed = false;
	uint32_t m_brightFrame = 0xFFFFFFFFu;

	float m_threshold = 0.85f;
	float m_softKnee = 0.50f;
	float m_intensity = 1.6f;    // 45.0f でおおよそ 1〜3 倍。
	float m_blurScale = 2.0f;    // 12.0f でおおよそ 2〜4 倍。

	ColorGradingSettings m_colorGrade{};
	SceneGradeOverride m_sceneGrade{};
	// DrawBrightBloom から DrawToRtv へ逃げる時だけ、シーンの色の変化を掛ける。
	bool m_applySceneGradeToCopy = false;
	const Texture* m_colorGradingLutTex = nullptr;
	float m_colorGradingLutIntensity = 0.0f;
	float m_colorGradingLutSize = 0.0f;

	// 出力ディザの強さ（LSB 単位）。既定で有効。
	float m_ditherStrength = 1.0f;

	RenderTarget m_rtScene;
	Texture      m_texScene;
	uint32_t     m_sceneW = 0;
	uint32_t     m_sceneH = 0;

	D3D12_CPU_DESCRIPTOR_HANDLE m_restoreRtv{};
	D3D12_CPU_DESCRIPTOR_HANDLE m_restoreDsv{};
	bool m_hasRestoreTargets = false;


	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoAddBloom;

	static constexpr uint32_t kPostCBPerFrame = 64;

	uint32_t m_cbFrameBase = 0;
	uint32_t m_cbCursor = 0;
	uint32_t m_lastFrameIndex = 0xFFFFFFFFu;

	void BeginPostCBFrame()
	{
		const uint32_t frame = Dx12Device::Instance().GetFrameIndex();
		if (frame != m_lastFrameIndex)
		{
			m_lastFrameIndex = frame;
			m_cbFrameBase = frame * kPostCBPerFrame;
			m_cbCursor = 0;

			m_cb.EnsureSize(m_cbFrameBase + kPostCBPerFrame);
		}
	}

	uint32_t PushPostCB(const PostCB& cb)
	{
		BeginPostCBFrame();

		uint32_t cursor = m_cbCursor;
		if (cursor >= kPostCBPerFrame)
		{
			cursor = kPostCBPerFrame - 1;
		}
		else
		{
			m_cbCursor = cursor + 1;
		}

		const uint32_t idx = m_cbFrameBase + cursor;
		m_cb.Update(cb, idx);
		return idx;
	}


};
