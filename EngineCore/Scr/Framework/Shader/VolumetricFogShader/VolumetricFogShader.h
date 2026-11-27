#pragma once
#include "Framework/Shader/ShaderHotReload/ShaderHotReload.h"

#include "Framework/Core/EngineCoreAPI.h"
#include "Framework/Graphics/Resources/ConstantBuffer.h"
#include "Framework/Graphics/Resources/Texture.h"

#include <DirectXMath.h>
#include <SimpleMath.h>
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>

class ENGINECORE_API VolumetricFogShader
{
public:
	struct Settings
	{
		bool  enable = true;
		float density = 0.0105f;
		float heightFalloff = 0.08f;
		float baseHeight = 0.0f;
		float startDistance = 6.0f;
		float maxDistance = 190.0f;
		float anisotropy = 0.72f;
		float lightIntensity = 1.18f;
		float lightShaftStrength = 1.78f;
		float lightShaftFocus = 26.0f;
		float skyFogAmount = 0.055f;
		float ambientIntensity = 0.055f;
		float shadowStrength = 0.98f;
		float shadowSoftness = 0.78f;
		int   stepCount = 64;
		float renderScale = 0.5f;
		int   debugMode = 0;
		DirectX::XMFLOAT3 albedo = { 0.76f, 0.84f, 0.94f };
	};

	bool Init(ID3D12Device* device);
	void Term();

	bool IsReady() const { return m_rootSig && m_psoIntegrate && m_psoComposite; }

	// Expensive ray-march pass. The target stores float4(inscatter.rgb, transmittance).
	bool DrawIntegrate(
		ID3D12GraphicsCommandList* cmd,
		const Texture* sceneColorTex,
		D3D12_GPU_DESCRIPTOR_HANDLE depthSrvGpu,
		D3D12_GPU_DESCRIPTOR_HANDLE shadowSrvGpu,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv,
		const DirectX::XMFLOAT4X4& invProjection,
		const DirectX::XMFLOAT4X4& invView,
		const DirectX::XMFLOAT3& cameraPos,
		const DirectX::XMFLOAT3& lightDirWS,
		const DirectX::XMFLOAT3& lightColor,
		const DirectX::XMFLOAT3& ambientColor,
		const DirectX::XMFLOAT4X4 lightViewProj[4],
		const DirectX::XMFLOAT4& cascadeSplits,
		const DirectX::XMFLOAT2& shadowMapSize,
		float shadowBias,
		float shadowDistance,
		float cascadeFade,
		uint32_t sourceW,
		uint32_t sourceH,
		uint32_t renderW,
		uint32_t renderH,
		const Settings& settings);

	// Full-resolution depth-aware upsample/composite. The source scene itself is never downscaled.
	bool DrawComposite(
		ID3D12GraphicsCommandList* cmd,
		const Texture* sceneColorTex,
		D3D12_GPU_DESCRIPTOR_HANDLE depthSrvGpu,
		const Texture* fogRawTex,
		D3D12_CPU_DESCRIPTOR_HANDLE outputRtv,
		uint32_t outputW,
		uint32_t outputH);

	// 実行中にシェーダーファイルが保存された時に ShaderHotReload から呼ばれる。PSO だけを作り直す。
	bool ReloadPipelines();

private:
	struct FogCB
	{
		DirectX::XMFLOAT4X4 InvProjection;
		DirectX::XMFLOAT4X4 InvView;
		DirectX::XMFLOAT4X4 LightViewProj[4];
		DirectX::XMFLOAT4 ScreenSize;
		DirectX::XMFLOAT4 RenderSize;
		DirectX::XMFLOAT4 CameraPos_Start;
		DirectX::XMFLOAT4 LightDir_MaxDist;
		DirectX::XMFLOAT4 LightColor_Int;
		DirectX::XMFLOAT4 AmbientColor_Int;
		DirectX::XMFLOAT4 FogAlbedo_Dens;
		DirectX::XMFLOAT4 Height_Aniso;
		DirectX::XMFLOAT4 ShadowParams0;
		DirectX::XMFLOAT4 ShadowParams1;
		DirectX::XMFLOAT4 CascadeSplits;
		DirectX::XMFLOAT4 DebugMode;
	};

	bool CreateRootSignature(ID3D12Device* device);
	bool CreatePipelineState(ID3D12Device* device);

private:
	Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSig;
	ShaderReloadHandle m_shaderReload;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoIntegrate;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> m_psoComposite;
	ConstantBuffer<FogCB> m_cb;
};
