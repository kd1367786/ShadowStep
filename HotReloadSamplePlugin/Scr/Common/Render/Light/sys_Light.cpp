#include "Pch.h"
#include "Scr/Common/Render/Light/sys_Light.h"

#include "Scr/Common/Render/Light/cmp_Light.h"
#include "Scr/Common/Render/Light/LightVisibilityHooks.h"
#include "Scr/Common/Render/cmp_ModelRenderer.h"
#include "Scr/Common/Render/Light/LightRenderProviderRegistry.h"
#include "Framework/ECS/Components/Move/TransformComponent.h"
#include "Framework/Runtime/EditorRuntimeState.h"

namespace HRGen_sys_Light
{
	static constexpr const char* kTypeKey = HOTRELOAD_TYPE_KEY(sys_Light);

	static void InstallFeature(ECS::World& world)
	{
		world.AddSystem<sys_Light>();
	}

	static Math::Vector3 ToVector3(const DirectX::XMFLOAT3& value)
	{
		return Math::Vector3(value.x, value.y, value.z);
	}

	static DirectX::XMFLOAT3 ToFloat3(const Math::Vector3& value)
	{
		return DirectX::XMFLOAT3(value.x, value.y, value.z);
	}

	static bool IsFinite3(const Math::Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	static Math::Vector3 ResolvePosition(
		ECS::World& world,
		ECS::Entity entity,
		bool followTransform,
		const DirectX::XMFLOAT3& manualPosition,
		const DirectX::XMFLOAT3& localOffset)
	{
		const Math::Vector3 offset = ToVector3(localOffset);
		if (followTransform)
		{
			if (const auto* transform = world.Get<ECS::TransformComponent>(entity))
			{
				const Math::Vector3 worldPosition = Math::Vector3::Transform(offset, transform->world);
				if (IsFinite3(worldPosition)) return worldPosition;
			}
		}

		const Math::Vector3 manual = ToVector3(manualPosition) + offset;
		return IsFinite3(manual) ? manual : Math::Vector3::Zero;
	}

	static Math::Vector3 ResolveDirection(
		ECS::World& world,
		ECS::Entity entity,
		bool followTransformRotation,
		const DirectX::XMFLOAT3& localDirection)
	{
		Math::Vector3 direction = ToVector3(localDirection);
		if (followTransformRotation)
		{
			if (const auto* transform = world.Get<ECS::TransformComponent>(entity))
			{
				const Math::Vector3 rotated = Math::Vector3::TransformNormal(direction, transform->world);
				if (IsFinite3(rotated) && rotated.LengthSquared() > 1.0e-8f)
				{
					direction = rotated;
				}
			}
		}

		if (!IsFinite3(direction) || direction.LengthSquared() <= 1.0e-8f)
		{
			direction = Math::Vector3(0.0f, -1.0f, 0.0f);
		}
		direction.Normalize();
		return direction;
	}

	static ECS::LightRender::RuntimeBinding MakeGenericBinding(
		ECS::cmp_Light& light,
		bool editorPreview)
	{
		ECS::LightRender::RuntimeBinding binding{};
		binding.slot = &light.runtimeSlot;
		binding.status = &light.runtimeStatus;
		binding.appliedStatus = editorPreview ? "Editor: Light適用中" : "Light適用中";
		binding.shadowDroppedStatus = "Light適用 / Cube描画影は上限4灯のためOFF";
		binding.rejectedStatus = "追加ライト上限15灯のため未適用";
		return binding;
	}

	static void ApplyRuntimeBinding(
		ECS::LightRender::RuntimeBinding& binding,
		int slot,
		const std::string& status)
	{
		if (binding.slot) *binding.slot = slot;
		if (binding.status && !status.empty()) *binding.status = status;
	}

	static void Cmd_Rebuild(HotReload::HostContext& host, HotReload::SceneContext& scene)
	{
		if (host.RebuildScenePipelines) host.RebuildScenePipelines(scene);
		if (host.Log)
		{
			const std::string message = HotReload::MakeCommandLabel(kTypeKey, ": rebuild requested");
			host.Log(message.c_str());
		}
	}
}

namespace HRGen_sys_Light
{
	// 平行光を追加ライトとして出す。direction は光の向き (シェーダーでは position に入れ、range < 0 で平行光を表す)。
	static ECS::LightRender::LightSubmission MakeDirectionalSubmission(
		ECS::cmp_Light& light, const DirectX::XMFLOAT3& direction, bool editorPreview)
	{
		ECS::LightRender::LightSubmission submission{};
		submission.light.position = direction;
		submission.light.range = -1.0f;
		submission.light.color = light.color;
		submission.light.intensity = light.intensity;
		// 主平行光以外のDirectionalも影を落とせる。
		// 実際に枠へ入るかは StandardShader が kMaxExtraDirectionalShadows 本まででみる。
		submission.light.shadowStrength = light.castVisualShadow ? light.visualShadowStrength : 0.0f;
		submission.light.shadowBias = light.visualShadowBias;
		submission.light.shadowNormalBias = light.visualShadowNormalBias;
		submission.light.shadowSoftness = light.visualShadowSoftness;
		submission.priority = light.priority;
		submission.runtime = MakeGenericBinding(light, editorPreview);
		return submission;
	}

	// ApplyLights の cmp_Light 収集。主平行光は Priority 最大の1灯だけで、負けた側は追加平行光へ回す。
	struct LightCollectState
	{
		bool editorPreview = false;
		bool hasCamera = false;
		Math::Vector3 camera{};
		std::vector<ECS::LightRender::LightSubmission>* additional = nullptr;
		ECS::cmp_Light* primaryDirectional = nullptr;
		int primaryPriority = (std::numeric_limits<int>::min)();
	};

	static void CollectLight(ECS::World& world, ECS::Entity entity, ECS::cmp_Light& light, LightCollectState& state)
	{
		light.Sanitize();
		light.runtimeSlot = -1;
		// ライト1個につき毎フレーム走るので、内容が変わったときだけ入れ替える。
		const char* nextStatus = light.enabled ? "Light候補" : "Light無効";
		if (light.runtimeStatus != nextStatus) light.runtimeStatus = nextStatus;
		if (!light.enabled) return;

		// ゲーム固有の状態と連動したON/OFF（例: ゴール非表示ならライトも消す）は
		// LightVisibilityHooks に登録されたフィルタで判定する。保存値 light.enabled は変更しない。
		{
			const char* hiddenStatus = nullptr;
			if (!LightVisibilityHooks::IsVisible(world, entity, &hiddenStatus))
			{
				light.runtimeStatus = hiddenStatus ? hiddenStatus : "外部条件によりLight OFF";
				return;
			}
		}

		const Math::Vector3 position = ResolvePosition(world, entity, light.followTransform, light.manualPosition, light.localOffset);
		light.runtimePosition = ToFloat3(position);

		if (light.type == static_cast<int>(ECS::LightType::Directional))
		{
			light.runtimeDirection = ToFloat3(ResolveDirection(world, entity, light.followTransformRotation, light.direction));
			if (light.replaceEnvironmentDirectional && (!state.primaryDirectional || light.priority > state.primaryPriority))
			{
				// 主平行光から降格した側も、追加平行光として影を落とせるようにする。
				if (state.primaryDirectional)
				{
					state.additional->push_back(MakeDirectionalSubmission(
						*state.primaryDirectional, state.primaryDirectional->runtimeDirection, state.editorPreview));
				}
				state.primaryDirectional = &light;
				state.primaryPriority = light.priority;
				return;
			}
			state.additional->push_back(MakeDirectionalSubmission(light, light.runtimeDirection, state.editorPreview));
			return;
		}

		ECS::LightRender::LightSubmission candidate{};
		candidate.light.position = ToFloat3(position);
		candidate.light.range = light.range;
		candidate.light.color = light.color;
		candidate.light.intensity = light.intensity;
		candidate.light.shadowStrength = light.castVisualShadow ? light.visualShadowStrength : 0.0f;
		candidate.light.shadowBias = light.visualShadowBias;
		candidate.light.shadowNormalBias = light.visualShadowNormalBias;
		candidate.light.shadowSoftness = light.visualShadowSoftness;
		candidate.light.shadowNear = 0.10f;
		if (light.type == static_cast<int>(ECS::LightType::Spot))
		{
			light.runtimeDirection = ToFloat3(ResolveDirection(world, entity, light.followTransformRotation, light.direction));
			candidate.light.direction = light.runtimeDirection;
			candidate.light.spotInnerCos = light.SpotInnerCos();
			candidate.light.spotOuterCos = light.SpotOuterCos();
			candidate.light.spotFalloff = light.spotFalloff;
			candidate.light.lightType = 1;
		}
		candidate.priority = light.priority;
		candidate.distanceSq = state.hasCamera ? (position - state.camera).LengthSquared() : 0.0f;
		candidate.runtime = MakeGenericBinding(light, state.editorPreview);
		state.additional->push_back(std::move(candidate));
	}

	// Priority が高い順、同じなら近い順。
	template <class Submission>
	static bool HigherPriorityFirst(const Submission& a, const Submission& b)
	{
		if (a.priority != b.priority) return a.priority > b.priority;
		return a.distanceSq < b.distanceSq;
	}
}

void ECS::sys_Light::ApplyLights(ECS::World& world, bool editorPreview, bool resetRuntimeCounters)
{
	// 汎用ライト描画システムはcmp_Lightと登録済みProviderの汎用Submissionだけを扱う。
	// ゲーム固有ComponentはProvider側が変換するため、このファイルから直接参照しない。
	if (!world.IsGlobalRenderStatePublishingEnabled()) return;

	auto& shader = ShaderManager::Instance().Standard();
	DirectX::XMFLOAT3 cameraPosition{};
	const bool hasCamera = shader.TryGetSceneCameraPosition(cameraPosition);

	// 毎フレーム確保し直さず、システムが持つ配列を使い回す。
	auto& additional = m_additionalScratch;
	additional.clear();
	additional.reserve(32);
	auto& visualZones = m_visualZoneScratch;
	visualZones.clear();
	visualZones.reserve(32);

	HRGen_sys_Light::LightCollectState state{};
	state.editorPreview = editorPreview;
	state.hasCamera = hasCamera;
	state.camera = HRGen_sys_Light::ToVector3(cameraPosition);
	state.additional = &additional;
	world.ViewAll<ECS::cmp_Light>([&](ECS::Entity entity, ECS::cmp_Light& light)
		{
			HRGen_sys_Light::CollectLight(world, entity, light, state);
		});

	ECS::LightRender::CollectContext providerContext{};
	providerContext.editorPreview = editorPreview;
	providerContext.resetRuntimeCounters = resetRuntimeCounters;
	providerContext.hasCamera = hasCamera;
	providerContext.cameraPosition = cameraPosition;
	ECS::LightRender::CollectProviders(world, providerContext, additional, visualZones);

	if (ECS::cmp_Light* primary = state.primaryDirectional)
	{
		shader.SetDirectionalLight(primary->runtimeDirection, primary->color, primary->intensity);
		primary->runtimeSlot = 0;
		primary->runtimeStatus = editorPreview ? "Editor: 主平行光として適用" : "主平行光として適用";
	}
	UploadAdditionalLights(additional);
	UploadVisualZones(visualZones);
}

// 追加ライトを Priority 順に枠 (kMaxLights - 1) へ入れる。影の枠 (Cube 点光源 / 追加平行光) は別に数え、溢れた分は影だけ切る。
void ECS::sys_Light::UploadAdditionalLights(std::vector<ECS::LightRender::LightSubmission>& additional)
{
	std::stable_sort(additional.begin(), additional.end(), HRGen_sys_Light::HigherPriorityFirst<ECS::LightRender::LightSubmission>);

	const int appliedCount = (std::min)(static_cast<int>(additional.size()), kMaxLights - 1);
	int cubeShadowCount = 0;
	// 追加平行光の影枠。StandardShader側でも同じ本数で切るが、
	// ここで数えておくと「枠に入らず影が落ちなかった」状態をInspectorへ出せる。
	int extraDirectionalShadowCount = 0;
	auto& upload = m_uploadScratch;
	upload.clear();
	upload.reserve(static_cast<size_t>(appliedCount));
	for (int i = 0; i < appliedCount; ++i)
	{
		auto& submission = additional[static_cast<size_t>(i)];
		PointLight uploadLight = submission.light;
		if (uploadLight.shadowStrength > 0.0f)
		{
			const bool directional = uploadLight.range < 0.0f;
			int& shadowCount = directional ? extraDirectionalShadowCount : cubeShadowCount;
			const int shadowLimit = directional ? kMaxExtraDirectionalShadows : kMaxPointShadowLights;
			if (shadowCount >= shadowLimit) uploadLight.shadowStrength = 0.0f;
			else ++shadowCount;
		}
		upload.push_back(uploadLight);

		const bool visualShadowDropped = submission.light.shadowStrength > 0.0f && uploadLight.shadowStrength <= 0.0f;
		const std::string& status = visualShadowDropped && !submission.runtime.shadowDroppedStatus.empty()
			? submission.runtime.shadowDroppedStatus
			: submission.runtime.appliedStatus;
		HRGen_sys_Light::ApplyRuntimeBinding(submission.runtime, i + 1, status);
	}
	for (size_t i = static_cast<size_t>(appliedCount); i < additional.size(); ++i)
	{
		HRGen_sys_Light::ApplyRuntimeBinding(additional[i].runtime, -1, additional[i].runtime.rejectedStatus);
	}
	ShaderManager::Instance().Standard().SetAdditionalLights(upload.empty() ? nullptr : upload.data(), appliedCount);
}

// 高PriorityのZoneを残し、適用順は低Priority→高Priorityにして最終結果を高Priority側で上書きする。
void ECS::sys_Light::UploadVisualZones(std::vector<ECS::LightRender::ZoneSubmission>& visualZones)
{
	std::stable_sort(visualZones.begin(), visualZones.end(), HRGen_sys_Light::HigherPriorityFirst<ECS::LightRender::ZoneSubmission>);
	for (size_t i = static_cast<size_t>(kMaxLocalEnvironmentZones); i < visualZones.size(); ++i)
	{
		HRGen_sys_Light::ApplyRuntimeBinding(visualZones[i].runtime, -1, visualZones[i].runtime.rejectedStatus);
	}
	if (visualZones.size() > static_cast<size_t>(kMaxLocalEnvironmentZones))
		visualZones.resize(static_cast<size_t>(kMaxLocalEnvironmentZones));

	std::stable_sort(visualZones.begin(), visualZones.end(), [](const auto& a, const auto& b)
		{
			if (a.priority != b.priority) return a.priority < b.priority;
			return a.distanceSq > b.distanceSq;
		});

	auto& visualUpload = m_visualUploadScratch;
	visualUpload.clear();
	visualUpload.reserve(visualZones.size());
	for (size_t i = 0; i < visualZones.size(); ++i)
	{
		visualUpload.push_back(visualZones[i].zone);
		HRGen_sys_Light::ApplyRuntimeBinding(visualZones[i].runtime, static_cast<int>(i), visualZones[i].runtime.appliedStatus);
	}
	ShaderManager::Instance().Standard().SetLocalEnvironmentZones(
		visualUpload.empty() ? nullptr : visualUpload.data(), static_cast<int>(visualUpload.size()));
}

void ECS::sys_Light::Update(ECS::World& world, float dt)
{
	(void)dt;
	ApplyLights(world, false, true);
}

void ECS::sys_Light::EditorPreview(ECS::World& world, float dt)
{
	(void)dt;
	ApplyLights(world, true, true);
}

void ECS::sys_Light::PreDraw(ECS::World& world)
{
	const bool editorPreview = !EditorRuntimeState::ShouldRunGameSimulation();
	ApplyLights(world, editorPreview, false);
}

void Register_sys_Light(HotReload::HostContext& host, HotReload::SceneContext& scene)
{
	(void)scene;
	bool registered = false;
	if (host.RegisterEcsInstaller)
	{
		registered = HOTRELOAD_REGISTER_ECS_INSTALLER_AUTO(host, "Default", sys_Light, 1100, &HRGen_sys_Light::InstallFeature);
	}

	HOTRELOAD_REGISTER_REBUILD_COMMAND_AUTO(host, sys_Light, &HRGen_sys_Light::Cmd_Rebuild);

	if (host.Log)
	{
		const std::string message = registered
			? HotReload::MakePrefixedLabel("Registered HotReload ECS system: ", HRGen_sys_Light::kTypeKey)
			: HotReload::MakePrefixedLabel("RegisterEcsInstaller unavailable or failed: ", HRGen_sys_Light::kTypeKey);
		host.Log(message.c_str());
	}
}
