#include "Application/Application.h"
#include "Framework/Input/SoftwareCursor.h"
#include "Framework/Core/ExceptionDiagnostics.h"
#include "Scr/ProjectConfig/ProjectSettings.h"
#include "Framework/Core/CpuTimer.h"
#include "Application/Benchmark/AppBenchmark.h"
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include "Framework/Core/AppMath.h"
#include "Framework/Core/FrameLimiter.h"
#include "Framework/Core/JobSystem.h"
#include "Framework/Shader/ShaderHotReload/ShaderHotReload.h"
#include "Framework/Debug/CpuScopeProfiler.h"
#include "Framework/Runtime/GamePauseState.h"
#include "Framework/Core/StringUtil.h"
#include "Framework/Runtime/RuntimeDisplaySettings.h"
#include "Framework/Runtime/RuntimePlainFogSettings.h"
#include "Framework/Debug/Win32DebugExceptionFilter.h"
#include "Framework/Graphics/Upscaling/TemporalJitter.h"
#include "Framework/HotReload/HotReloadPluginLocator.h"
#include "Framework/Platform/Win32AppWindow.h"
#include "Framework/Platform/Win32FileDialog.h"
#include "Framework/Platform/Win32PathUtils.h"
#include "Framework/Environment/SolarPosition.h"
#include "Framework/Environment/WeatherProfile.h"
#include "Framework/Shader/DeferredLightingShader/DeferredLightingFullscreenPass.h"
#include "Framework/Shader/SSRShader/ScreenSpaceReflectionFullscreenPass.h"
#include <exception>
#include "Framework/HotReload/HotReloadDllManager.h"
#include "Editor/ImGuiManager.h"
#include "Editor/FreeCamera/FreeCamera.h"
#include "Framework/Graphics/RayTracing/DxrReflection.h"



using Microsoft::WRL::ComPtr;

namespace
{

	// 起動時の最初のScene。変更したい場合はここだけを書き換える。
	constexpr SceneId kStartupSceneId = kDefaultSceneId;


	double GetFramePacingTargetFps(FramePacingMode mode)
	{
		switch (mode)
		{
		case FramePacingMode::Fixed30:  return 30.0;
		case FramePacingMode::Fixed60:  return 60.0;
		case FramePacingMode::Fixed120: return 120.0;
		case FramePacingMode::Fixed144: return 144.0;
		default: return 0.0;
		}
	}

	bool IsVSyncFramePacing(FramePacingMode mode)
	{
		return mode == FramePacingMode::VSync;
	}

	UINT GetDxgiLatencyFromPreset(DxgiFrameLatencyPreset preset)
	{
		switch (preset)
		{
		case DxgiFrameLatencyPreset::LowLatency:  return 1u;
		case DxgiFrameLatencyPreset::Performance: return 3u;
		case DxgiFrameLatencyPreset::Balanced:
		default: return 2u;
		}
	}

	UINT GetDxgiLatencyForFramePacing(FramePacingMode mode, DxgiFrameLatencyPreset preset)
	{
		// LowLatencyは入力遅延優先なので1固定。
		if (mode == FramePacingMode::LowLatency)
			return 1u;

		// VSyncはPresentが主な待機点になるため、DXGI側はBalancedにして揺れを減らす。
		if (mode == FramePacingMode::VSync)
			return 2u;

		return GetDxgiLatencyFromPreset(preset);
	}

	bool ShouldUseDxgiFrameLatencyWait(FramePacingMode mode)
	{
		// 待機方式を1つに寄せる。
		// Fixed系: FrameLimiterを主役にするのでDXGI waitは切る。
		// VSync: Present/VSyncを主役にするのでDXGI waitは切る。
		// LowLatency: DXGI waitを主役にする。
		return mode == FramePacingMode::LowLatency;
	}


	bool NearlyEqualFps(double a, double b)
	{
		return std::abs(a - b) < 0.001;
	}


}



namespace
{
	FramePacingMode ToApplicationFramePacingMode(RuntimeDisplaySettings::FramePacingMode mode)
	{
		switch (mode)
		{
		case RuntimeDisplaySettings::FramePacingMode::Unlimited:  return FramePacingMode::Unlimited;
		case RuntimeDisplaySettings::FramePacingMode::Fixed30:    return FramePacingMode::Fixed30;
		case RuntimeDisplaySettings::FramePacingMode::Fixed120:   return FramePacingMode::Fixed120;
		case RuntimeDisplaySettings::FramePacingMode::Fixed144:   return FramePacingMode::Fixed144;
		case RuntimeDisplaySettings::FramePacingMode::VSync:      return FramePacingMode::VSync;
		case RuntimeDisplaySettings::FramePacingMode::LowLatency: return FramePacingMode::LowLatency;
		case RuntimeDisplaySettings::FramePacingMode::Fixed60:
		default:
			return FramePacingMode::Fixed60;
		}
	}

	DxgiFrameLatencyPreset ToApplicationLatencyPreset(RuntimeDisplaySettings::DxgiLatencyPreset preset)
	{
		switch (preset)
		{
		case RuntimeDisplaySettings::DxgiLatencyPreset::LowLatency:  return DxgiFrameLatencyPreset::LowLatency;
		case RuntimeDisplaySettings::DxgiLatencyPreset::Performance: return DxgiFrameLatencyPreset::Performance;
		case RuntimeDisplaySettings::DxgiLatencyPreset::Balanced:
		default:
			return DxgiFrameLatencyPreset::Balanced;
		}
	}
}


// Raw Input と ImGui へウィンドウメッセージを渡す。
static bool HandleAppWindowMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	// TPS/FPS用のRaw InputはImGuiより先に拾う。
	// ImGuiがPlay中にhandled=falseを返しても、WM_INPUT自体はここで必ず蓄積する。
	MOUSE.HandleWindowMessage(hWnd, msg, wParam, lParam);
	return ImGuiManager::Instance().WndProcHandler(hWnd, msg, wParam, lParam);
}

bool Application::Init(HINSTANCE hInst, uint32_t width, uint32_t height, bool fullScreen)
{
	const double startupBeginMs = CpuTimer::NowMs();
	double startupPhaseMs = startupBeginMs;
	auto LogStartupPhase = [&](const char* name)
	{
		const double nowMs = CpuTimer::NowMs();
		Debug::Logger::Instance().Info("StartupPerf", "%s: %.2f ms (total %.2f ms)",
			name ? name : "phase", nowMs - startupPhaseMs, nowMs - startupBeginMs);
		startupPhaseMs = nowMs;
	};

	// Scene / ECS の初期化より前にワーカーを立てておく。
	JobSystem::Instance().Init();

	if (fullScreen)
	{
		const RECT mon = Win32AppWindow::GetPrimaryMonitorRect();
		width = static_cast<uint32_t>((std::max)(LONG(1), mon.right - mon.left));
		height = static_cast<uint32_t>((std::max)(LONG(1), mon.bottom - mon.top));
	}

	m_width = width;
	m_height = height;
	m_windowFullScreen = fullScreen;
	m_renderer.SetDisplayMode(m_width, m_height, m_windowFullScreen);

	Win32AppWindow::CreateDesc windowDesc{};
	windowDesc.instance = hInst;
	windowDesc.width = width;
	windowDesc.height = height;
	windowDesc.fullScreen = fullScreen;
	windowDesc.messageHandler = HandleAppWindowMessage;
	windowDesc.title = PROJECT_WINDOW_TITLE;
	m_hWnd = Win32AppWindow::Create(windowDesc);
	if (!m_hWnd)
		return false;
	LogStartupPhase("Window creation");

	// Visual StudioでProject1だけをビルド/実行した時や、コピー環境から起動した時に、
	// カレントディレクトリが x64/Debug や別プロジェクト側へずれることがある。
	// その状態で相対パスの Data/Scene / Asset / HotReloadSamplePlugin.dll を読みに行くと、
	// SceneFactory が空になったり別コピーのPluginを拾ったりして、起動直後の黒画面につながる。
	// 起動直後に一度だけ、この実行ファイルから辿れるプロジェクトルートへ作業フォルダを固定する。
	try
	{
		const std::filesystem::path projectRoot = Win32PathUtils::GetProjectRootPath();
		if (!projectRoot.empty())
		{
			::SetCurrentDirectoryW(projectRoot.wstring().c_str());
		}
	}
	catch (...) { Debug::LogCaughtExceptionNoThrow("Application", "作業ディレクトリ設定"); }

	// Reuse the previous process' most recently loaded Scene asset manifest. This worker only
	// reads source files into the OS cache and overlaps with D3D12/shader startup. It is especially
	// useful for Visual Studio Stop Debugging -> F5 -> reopen the same heavy Stage.
	SceneManager::Instance().StartColdStartupAssetWarmup();

	if (!CreateDevice()) { return false; }
	LogStartupPhase("D3D12 + shaders + startup GPU resources");
	// 物理ワールド
	if (!Physics::PhysicsWorld::Instance().Init())
		return false;
	LogStartupPhase("Physics world init");

	// scene LoadJson() より前に HotReload DLL を読み込む必要がある。読み込みが遅れると、DLL側ECSの
	// cmp_Camera などのコンポーネントをJSONから復元できない。
	HotReload::TryAutoLoadDefaultPluginBeforeSceneLoad();
	LogStartupPhase("HotReload plugin load");

	// シーン JSON の保存/読み込みに、Application 側の環境状態も同梱する。
	m_renderer.Environment().RegisterSceneEnvironmentJsonHooks();

	// Audio must be ready before SceneManager::Init().
	// SceneStage.Start can fire while the startup scene is being initialized.
	// If the audio engine is initialized afterwards, a startup BGM PlayCue request is
	// consumed while MyAudio has no engine and the title BGM never starts.
	MyAudio::Instance().Init();
	LogStartupPhase("Audio init");

	// シーン
	SceneManager::Instance().SetStartupSceneId(kStartupSceneId);
	if (!SceneManager::Instance().Init())
		return false;
	LogStartupPhase("Startup scene create/load");
	// Plugin/scene startup can create additional PSOs after CreateDevice(). Persist them now too so
	// Visual Studio Stop Debugging still leaves a complete cache for the next F5 process.
	FlushGraphicsPipelineStateDiskCache();
	m_startupTotalMs = CpuTimer::NowMs() - startupBeginMs;
	Debug::Logger::Instance().Info("StartupPerf", "Application::Init complete: %.2f ms", m_startupTotalMs);

	m_bench = AppBenchmark::CreateFromEnvironment();
	return true;
}

void Application::Release()
{
	m_renderer.Environment().SaveWeatherHdriSettings();

	// 最後に投入したフレームがまだ GPU 上で実行中の可能性がある。
	// すぐに破棄を始めると終了時クラッシュにつながるため、先に同期する。
	Dx12Device::Instance().WaitForGpu();

	// バックグラウンドジョブ（シーン先読み・コライダー構築・HDRI読み込み）は物理やアセットキャッシュを使う。
	// それらを破棄する前に、未着手のジョブを捨てて実行中のジョブの完了を待つ。
	JobSystem::Instance().StopBackground();
	ShaderHotReload::Instance().Shutdown();

	// SRVディスクリプタやGPUリソースを解放するものは、デバイス破棄前に停止する。

	// Effekseer管理
	EffekseerManagerDX12::Instance().Term();

	// UI / シーン
	ImGuiManager::Instance().SetRenderTechUiCallback(std::function<void()>{});
	BaseScene::ClearSceneJsonHooks();
	if (auto weatherHdriEditor = ImGuiManager::Instance().GetEditor<WeatherHdriEditor>())
	{
		weatherHdriEditor->ClearContext();
	}
	ImGuiManager::Instance().Shutdown();
	SceneManager::Instance().Term();

	// 描画パイプラインの GPU リソース (SRV アロケータを使う) を、デバイス破棄前に解放する。
	m_renderer.ReleaseGpuResources();

	// 物理
	Physics::PhysicsWorld::Instance().Term();

	// シェーダー / オーディオ / デバイス
	ShaderManager::Instance().Term();
	MyAudio::Instance().Release();
	Dx12Device::Instance().Term();

	// フレームジョブは ParallelFor / Wait で同期完了済み、バックグラウンドジョブは冒頭で停止済みなので、
	// ここでは空のワーカーを止めるだけ。
	JobSystem::Instance().Term();
}

void Application::Execute()
{
	// 初期化直後にタイマー基準をリセットし、初回フレームのdtが極端に大きくならないようにする。
	FpsCounter::Instance().ResetTiming();
	while (RunFrame())
	{
	}
	Release();
}

// 1フレーム分の更新と描画。アプリを終了する時は false。
bool Application::RunFrame()
{
	if (!PumpInputAndCheckExit()) return false;

	m_currentCpuFrameProfile = {};
	if (Debug::CpuScopeProfiler::IsEnabled() && !m_bench)
	{
		++m_cpuScopeProfilerFrames;
	}
	if (m_bench && m_bench->Update(*this)) return false;

	ApplyPerFrameSettings();

	// 最小化中に通常の描画ループを回すと次の問題が起きる。
	// - Present が DXGI_STATUS_OCCLUDED を返し、高速ループでFPSが跳ねる。
	// - 環境によってはフレームレイテンシ待ちが止まり続ける。
	// 最小化中は待機して描画をスキップする。
	if (::IsIconic(m_hWnd))
	{
		m_frameLimiter.Reset();
		FpsCounter::Instance().ResetTiming();
		::Sleep(16);
		return true;
	}

	// ImGui で要求されたウィンドウ/解像度変更は、DX12フレーム開始前の安全な境界で反映する。
	if (!ApplyPendingWindowSizeChange()) return false;

	// FPS Limit が Off / VSync / LowLatency の場合は、ここではSleepしない。
	// 固定FPS系だけ FrameLimiter で待たせ、待ち時間はImGuiで見えるようにする。
	if (GetFramePacingTargetFps(m_framePacingMode) > 0.0)
	{
		m_currentCpuFrameProfile.limiterWaitMs = m_frameLimiter.Wait();
	}
	else
	{
		m_frameLimiter.Reset();
		m_currentCpuFrameProfile.limiterWaitMs = 0.0;
	}

	const FrameTiming timing = AdvanceFrameTiming();
	UpdateEnvironmentResources(timing.gameplayDeltaSeconds);

	// HotReload のDLL再読込は Scene 保存/破棄や FreeLibrary/LoadLibrary を伴う。
	// DX12 の BeginFrame 後に実行すると、開いたコマンドリストや描画中リソースを
	// 抱えたまま Scene/DLL を差し替えて固まる原因になるため、フレーム開始前に処理する。
	{ Debug::CpuScope _cpuScope("App/ImGuiManager::Update"); ImGuiManager::Instance().Update(); }

	if (!UpdateScene()) return false;

	// FSR3 の遅延初期化と Frame Generation の ON/OFF（SwapChain 差し替え）は、コマンドリストを開く前に適用する。
	{ Debug::CpuScope _cpuScope("App/ApplyFsr3RuntimeRequests"); m_renderer.ApplyFsr3RuntimeRequests(); }

	// 保存された .hlsl の検知と PSO の作り直し。作り直しは GPU を待つので、コマンドリストを開く前に行う。
	// DLL 再読込（ImGuiManager::Update）や Scene 更新でシェーダーが作られた後に呼ぶ。
	{ Debug::CpuScope _cpuScope("App/ShaderHotReload"); ShaderHotReload::Instance().Update(); }

	{
		const std::array<float, 4> clearColor{ 0.1f, 0.1f, 0.15f, 1.0f };
		const double beginFrameStartMs = CpuTimer::NowMs();
		Dx12Device::Instance().BeginFrame(clearColor.data());
		m_currentCpuFrameProfile.beginFrameMs = CpuTimer::NowMs() - beginFrameStartMs;
	}
	if (Dx12Device::Instance().IsDeviceLost())
	{
		static bool s_shown = false;
		if (!s_shown)
		{
			s_shown = true;
			MessageBoxW(m_hWnd, L"GPU device lost or hung. Rendering has been stopped.\n\nPlease close the application.", L"DX12", MB_OK | MB_ICONERROR);
		}
		::Sleep(16);
		return true;
	}

	RenderAndPresent(timing);
	RecordCpuFrameProfile();
	return true;
}

// ウィンドウメッセージと入力を処理する。終了が要求されたら false。
bool Application::PumpInputAndCheckExit()
{
	bool exitRequested = false;
	MSG msg = {};
	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
	{
		if (msg.message == WM_QUIT) exitRequested = true;
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	KEY.Update();
	MOUSE.Update();
	SoftwareCursor::Update();
	if (RuntimeDisplaySettings::IsEscExitEnabled() && KEY.ButtonPush(VK_ESCAPE)) exitRequested = true;
	if (RuntimeDisplaySettings::ConsumeApplicationExitRequest()) exitRequested = true;

	// Play 中だけ有効なゲームプレイ確認用キー (ワールド移動・全クリア・無敵・太陽停止)。
	m_gameplayDebugHotkeys.Update();
	return !exitRequested;
}

// 設定画面・ImGui からの変更と、フレームペーシングの設定を反映する。
void Application::ApplyPerFrameSettings()
{
	{ Debug::CpuScope _cpuScope("App/ApplyUserSettings"); ApplyUserSettings(false); }
	ApplyRuntimeDisplaySettingRequests();
	m_renderer.ApplyRuntimePlainFogSettingRequests();

	auto& dev = Dx12Device::Instance();
	// CPU を GPU より1フレーム以上先行させない（Dx12Device::SetWaitPreviousFrame）。
	// GPU に数フレーム分の描画が積まれると、その間にフレームごとの資源が書き換わって GPU が止まる
	// （垂直同期 ON で毎回 DXGI_ERROR_DEVICE_HUNG になっていた）。GPU が重い設定・環境では
	// 固定フレームレートでも同じ積み上がりが起きるので、どのモードでも1フレームに抑える。
	// CPU の更新処理と前フレームの GPU 描画は、これまでどおり並行して進む。
	dev.SetWaitPreviousFrame(true);
	dev.SetVSyncEnabled(IsVSyncFramePacing(m_framePacingMode));
	dev.SetFrameLatencyWaitEnabled(ShouldUseDxgiFrameLatencyWait(m_framePacingMode));
	const UINT desiredLatency = GetDxgiLatencyForFramePacing(m_framePacingMode, m_dxgiFrameLatencyPreset);
	if (dev.GetMaximumFrameLatency() != desiredLatency)
	{
		dev.SetMaximumFrameLatency(desiredLatency);
	}

	const double targetFps = GetFramePacingTargetFps(m_framePacingMode);
	if (!NearlyEqualFps(m_appliedFrameLimiterTargetFps, targetFps))
	{
		m_frameLimiter.SetTargetFps(targetFps);
		m_appliedFrameLimiterTargetFps = targetFps;
	}
}

// フレーム時間を進め、ゲーム・エフェクト・時刻それぞれの経過時間を決める。
Application::FrameTiming Application::AdvanceFrameTiming()
{
	const bool avgUpdated = FpsCounter::Instance().Tick();
	m_currentCpuFrameProfile.frameRawMs = FpsCounter::Instance().GetRawDeltaSeconds() * 1000.0;

	FrameTiming timing{};
	timing.frameDeltaSeconds = static_cast<float>(FpsCounter::Instance().GetDeltaSeconds());
	timing.runGameSimulation = ImGuiManager::Instance().ShouldRunGameSimulation();

	// Edit/Play切替時は、前モードの局所ライトとテンポラル照明履歴を持ち越さない。
	// Play開始で正常に戻るように見えていたのは、Camera切替による履歴リセットが偶然効いていたため。
	if (!m_hasPreviousSimulationMode || m_previousSimulationMode != timing.runGameSimulation)
	{
		m_hasPreviousSimulationMode = true;
		m_previousSimulationMode = timing.runGameSimulation;
		auto& standard = ShaderManager::Instance().Standard();
		standard.ClearAdditionalLights();
		standard.ClearLocalEnvironmentZones();
		m_renderer.ResetTemporalState();
	}

	const bool editorPlayPaused = GamePauseState::IsEditorPlayPaused();
	// F4「時間だけ流れる」モード。ゲーム更新・物理は止めたまま、Time of Dayだけ進める。
	const bool editorTimeOnly = GamePauseState::IsEditorTimeOnly();
	const bool gameplayPaused = SceneManager::Instance().AreGameUpdatesStopped() || editorPlayPaused || editorTimeOnly;
	timing.gameplayDeltaSeconds = (timing.runGameSimulation && gameplayPaused) ? 0.0f : timing.frameDeltaSeconds;
	// エフェクトもゲーム内時間で流す。ECS/物理と同じ倍率を掛けることで、
	// 時間操作の加速中は破壊・炎などの演出も同じだけ早送りされる。
	// 巻き戻し中は0にして凍結する（Effekseerは逆再生を持たないため、
	// 進み続けて見た目だけ未来へ行くよりは止める方が破綻しない）。
	// Edit中はScaleGameplayDeltaを通さず、従来どおりプレビューを流す。
	timing.effectDeltaSeconds = timing.runGameSimulation
		? GamePauseState::ScaleGameplayDelta(timing.gameplayDeltaSeconds)
		: timing.gameplayDeltaSeconds;

	// AutoTime はゲーム実行中だけ進める。Edit中は手動調整の値を保持する。
	// ただし、つまみ式時間操作UI中はPause/Rewindでも太陽を独立更新する。
	// これにより停止中の現在太陽方向をPlayerの日向判定へ渡せる。
	// F4の時間だけ流れるモード中も、ゲームは止めたままTime of Dayを進める。
	// Sceneの切り替え中（読み込み・フェード）は時刻を止める。リトライの読み込み直しは
	// ゲームを止めずに切り替わるため、ここで進めると操作できるようになる前に
	// 時計と成長する木だけが先に進み、初回（ステージセレクトから入る時は止まっている）と食い違っていた。
	const bool explicitTimeManipulation = GamePauseState::IsTimeOfDayOverrideActive();
	const bool sceneSwitching = SceneManager::Instance().IsSwitching();
	if (timing.runGameSimulation && !sceneSwitching &&
		(!gameplayPaused || editorTimeOnly || (explicitTimeManipulation && !editorPlayPaused)))
	{
		m_renderer.Environment().UpdateTimeOfDayAuto(timing.frameDeltaSeconds);
	}

	if (avgUpdated) UpdateWindowTitle();
	return timing;
}

void Application::UpdateWindowTitle()
{
	// ウィンドウタイトルは文字化け防止のためASCII/UTF-16だけで構成する。形式: <title> | FPS <value>
	std::wostringstream woss;
	woss << PROJECT_WINDOW_TITLE << L" | FPS " << std::fixed << std::setprecision(1) << FpsCounter::Instance().GetSmoothFps();
	SetWindowTextW(m_hWnd, woss.str().c_str());
}

// HDRI / IBL の読み込みと切り替えを進める。
void Application::UpdateEnvironmentResources(float gameplayDeltaSeconds)
{
	Debug::CpuScope _cpuEnvScope("App/Environment (HDRI / IBL)");
	{ Debug::CpuScope _cpuScope("App/Environment/UpdateHdriEnvironmentAsync"); ShaderManager::Instance().Standard().UpdateHdriEnvironmentAsync(); }

	// セレクタ評価の前にカバー/クロスフェードを進める。これにより、
	// スムーズなHDRI切り替えがTime of Day境界から1フレーム遅れるのを防ぐ。
	m_renderer.Environment().UpdateWeatherHdriVisualTransition(gameplayDeltaSeconds);

	// リソース選択/再構築の前に最新の太陽/空定数を反映する。
	// 描画パスでも後から反映するが、HDRI起動・手続き型フォールバック・
	// 手動IBL再構築を現在時刻と同期させるためにここでも行う。
	m_renderer.Environment().ApplyTimeOfDayToLighting();
	{ Debug::CpuScope _cpuScope("App/Environment/ApplyWeatherHdriSelection"); m_renderer.Environment().ApplyWeatherHdriSelection(false); }

	m_renderer.ApplyPendingSkyRequests();
}

// Scene切替・Scene生成・GPUアップロードは、メイン描画コマンドリストを開く前に進める。
// 以前はMain3D描画中に SceneManager::Update() を呼んでいたため、
// Scene Init のアップロードコマンドと現在フレームの描画記録が同じDirect Queue上で重なり、
// 起動初期の灰色画面や、ロード95%付近で止まる原因になっていた。終了が要求されたら false。
bool Application::UpdateScene()
{
	const double sceneUpdateStartMs = CpuTimer::NowMs();

	// 地面投影インジケーターの収集を始める。
	// この後の ECS Update で視界コーン / 攻撃予告が Push し、
	// ライティング後のインジケーターパスが読む。順番を崩さないこと。
	RuntimeGroundIndicators::BeginFrame();

	// 日向判定。ECS Update が判定点を Push する前に、
	// 前フレームまでに GPU が書き終わった結果を配っておく。
	// こうすると ECS はこのフレームの Update 中に最新の結果を読める。
	RuntimeShadowQuery::AdvanceFrame();
	m_renderer.PublishShadowQueryResults();
	RuntimeShadowQuery::BeginFrame();

	{ Debug::CpuScope _cpuScope("App/SceneManager::Update"); SceneManager::Instance().Update(); }

	// DirectXTK AudioEngine requires a regular per-frame update.
	// Keep it after scene/system updates so sounds requested by ECS/NodeGraph
	// are serviced continuously during gameplay and UI operation.
	{ Debug::CpuScope _cpuScope("App/MyAudio::Update"); MyAudio::Instance().Update(); }

	m_currentCpuFrameProfile.sceneUpdateMs = CpuTimer::NowMs() - sceneUpdateStartMs;
	m_currentCpuFrameProfile.physicsStepMs = SceneManager::Instance().GetLastCpuProfile().physicsStepMs;

	const bool exitRequested = RuntimeDisplaySettings::ConsumeApplicationExitRequest();

	// Sceneが切り替わったフレームでは、TAA / FSR3 / SSGI / GTAO / Depth履歴を必ず破棄する。
	// これをしないと、前Sceneの深度・カラー履歴が新Sceneへ再投影され、
	// 「切り替え後のSceneに前のオブジェクトが薄く残る」ように見える。
	m_renderer.NotifySceneSerial(SceneManager::Instance().GetSceneChangeSerial());
	return !exitRequested;
}

void Application::RenderAndPresent(const FrameTiming& timing)
{
	ID3D12GraphicsCommandList* cmd = Dx12Device::Instance().GetCmdList();
	auto& gpuProfiler = Dx12Device::Instance().GetGpuProfiler();
	const uint32_t frameRenderGpuSectionId = gpuProfiler.Begin(cmd, "FrameRender");
	// アクティブカメラは1フレームに1回だけ取得してキャッシュする (FrameRenderer::RenderScene)。
	// 同じフレーム中に再取得すると、エディタ/ゲームカメラ切替でテンポラル再構築が揺れる。
	FrameRenderer::FrameContext frame{};
	frame.cmd = cmd;
	frame.runGameSimulation = timing.runGameSimulation;
	frame.effectDeltaSeconds = timing.effectDeltaSeconds;
	m_renderer.RenderFrame(frame);
	m_currentCpuFrameProfile.sceneDrawMs = frame.sceneDrawMs;
	m_currentCpuFrameProfile.motionVectorMs = frame.motionVectorMs;
	gpuProfiler.End(cmd, frameRenderGpuSectionId);

	{
		GpuScopedSection _gpuPresentCopy(gpuProfiler, cmd, "PresentCopy");
		Debug::CpuScope _gpuPresentCopyCpu("App/PresentCopy");
		m_renderer.DrawToBackBuffer();
	}

	// FSR3 Frame Generation: SwapChain へ中間フレームの生成を要求する。
	m_renderer.SubmitFrameGeneration(ImGuiManager::Instance().GetEditorUiVisible());

	// ReleaseでもImGui/エディタを描画する。
	// この環境はReleaseでもホットリロード、ノード、GameScreenを使う前提。
	{ Debug::CpuScope _cpuScope("App/ImGuiManager::Editor_Draw"); ImGuiManager::Instance().Editor_Draw(cmd); }
	{ Debug::CpuScope _cpuScope("App/Dx12Device::EndFrame"); Dx12Device::Instance().EndFrame(); }
}

// CPU 待ち時間・DXR・GPU 合計時間をこのフレームのプロファイルへ入れ、表示用に確定する。
void Application::RecordCpuFrameProfile()
{
	const auto& waits = Dx12Device::Instance().GetLastCpuWaitStats();
	m_currentCpuFrameProfile.dxgiFrameLatencyWaitMs = waits.dxgiFrameLatencyWaitMs;
	m_currentCpuFrameProfile.fenceWaitMs = waits.fenceWaitMs;
	m_currentCpuFrameProfile.presentMs = waits.presentMs;

	const auto& dxrCpu = DxrReflection::InstanceRef().GetLastCpuProfile();
	m_currentCpuFrameProfile.dxrBuildMs = dxrCpu.buildTlasMs;
	m_currentCpuFrameProfile.dxrDispatchMs = dxrCpu.dispatchRecordMs;
	m_currentCpuFrameProfile.dxrCompositeMs = dxrCpu.compositeRecordMs;

	double gpuTotalMs = 0.0;
	for (const auto& section : Dx12Device::Instance().GetGpuProfiler().GetLastResults())
	{
		if (section.name == "FrameRender")
		{
			gpuTotalMs = section.ms;
			break;
		}
	}
	m_currentCpuFrameProfile.gpuTotalMs = gpuTotalMs;
	m_lastCpuFrameProfile = m_currentCpuFrameProfile;
}








void Application::QueueWindowSizeChange(uint32_t width, uint32_t height, bool fullScreen)
{
	if (fullScreen)
	{
		const RECT monitor = Win32AppWindow::GetPrimaryMonitorRect();
		width = static_cast<uint32_t>((std::max)(LONG(1), monitor.right - monitor.left));
		height = static_cast<uint32_t>((std::max)(LONG(1), monitor.bottom - monitor.top));
	}

	width = (std::max)(uint32_t(320), width);
	height = (std::max)(uint32_t(240), height);

	if (!fullScreen)
	{
		// ウィンドウはタイトルバーを含めて作業領域に収まる大きさまで（大きい時は 16:9 のまま縮める）。
		RECT work{};
		::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
		const float maxW = static_cast<float>((std::max)(LONG(640), work.right - work.left));
		const float maxH = static_cast<float>((std::max)(LONG(360), work.bottom - work.top - 40));
		const float fit = (std::min)({ 1.0f, maxW / static_cast<float>(width), maxH / static_cast<float>(height) });
		width = static_cast<uint32_t>(static_cast<float>(width) * fit) & ~1u;
		height = static_cast<uint32_t>(static_cast<float>(height) * fit) & ~1u;
	}

	m_pendingWindowWidth = width;
	m_pendingWindowHeight = height;
	m_pendingWindowFullScreen = fullScreen;
	m_pendingWindowSizeChange = true;
}

void Application::ApplyRuntimeDisplaySettingRequests()
{
	RuntimeDisplaySettings::WindowSizeRequest windowRequest{};
	if (RuntimeDisplaySettings::ConsumeWindowSizeRequest(windowRequest))
	{
		QueueWindowSizeChange(windowRequest.width, windowRequest.height, windowRequest.fullScreen);
	}

	RuntimeDisplaySettings::FramePacingRequest pacingRequest{};
	if (RuntimeDisplaySettings::ConsumeFramePacingRequest(pacingRequest))
	{
		m_framePacingMode = ToApplicationFramePacingMode(pacingRequest.mode);
		m_dxgiFrameLatencyPreset = ToApplicationLatencyPreset(pacingRequest.latencyPreset);
		m_appliedFrameLimiterTargetFps = -1.0;
	}
}

bool Application::ApplyPendingWindowSizeChange()
{
	if (!m_pendingWindowSizeChange)
		return true;

	const uint32_t width = m_pendingWindowWidth;
	const uint32_t height = m_pendingWindowHeight;
	const bool fullScreen = m_pendingWindowFullScreen;
	m_pendingWindowSizeChange = false;
	const bool renderScaleRecreate = m_renderer.ConsumeRenderScaleRecreateRequest();

	if (width == m_width && height == m_height && fullScreen == m_windowFullScreen)
	{
		// ウィンドウサイズが同じでも、renderScale が変わったなら内部解像度の RT を作り直す。
		// 以前はここで return していたため、renderScale の変更が反映されなかった。
		if (!renderScaleRecreate)
			return true;
		Dx12Device::Instance().WaitForGpu();
		if (!m_renderer.RecreateSizeDependentResources(m_width, m_height))
		{
			Debug::Logger::Instance().Error("Window", "Render target recreate failed for render scale %.2f", m_renderer.GetRenderScale());
			return false;
		}
		FpsCounter::Instance().ResetTiming();
		return true;
	}

	Dx12Device::Instance().WaitForGpu();

	bool windowOk = false;
	if (fullScreen)
	{
		windowOk = Win32AppWindow::SetBorderlessFullscreen(m_hWnd);
	}
	else
	{
		windowOk = Win32AppWindow::SetWindowedClientSize(m_hWnd, width, height, false);
	}
	if (!windowOk)
	{
		Debug::Logger::Instance().Warn("Window", "Failed to apply window placement. Continuing with DXGI resize.");
	}

	m_windowFullScreen = fullScreen;
	m_renderer.SetDisplayMode(m_width, m_height, m_windowFullScreen);
	if (!Dx12Device::Instance().Resize(width, height))
	{
		Debug::Logger::Instance().Error("Window", "Dx12Device resize failed: %ux%u", width, height);
		return false;
	}

	if (!m_renderer.RecreateSizeDependentResources(width, height))
	{
		Debug::Logger::Instance().Error("Window", "Render target recreate failed: %ux%u", width, height);
		return false;
	}

	FpsCounter::Instance().ResetTiming();
	return true;
}

bool Application::CreateDevice()
{
	// HDR10 出力は任意。非対応環境では Dx12Device 側で SDR にフォールバックする。
	Dx12Device::Instance().SetHDR10OutputRequested(m_renderer.PrefersHdr10Output());

	// デバイス初期化
	if (!Dx12Device::Instance().Init(m_hWnd, m_width, m_height))
	{
		MessageBoxA(m_hWnd, "Dx12Device::Init failed. See Visual Studio Output for D3D12 errors.", "D3D12 Init Error", MB_OK | MB_ICONERROR);
		return false;
	}
	if (!ShaderManager::Instance().Init())
		return false;
	// 保存済みの時刻・天候を反映し、起動時の空 (HDRI / 手続き型 IBL) を用意する。
	m_renderer.Environment().LoadStartupSky(m_hWnd);

	// 内部解像度の RT・画面空間エフェクト・FSR3 など、描画パイプラインの GPU リソースを作る。
	if (!m_renderer.Initialize())
		return false;

	// UI
	if (!ImGuiManager::Instance().Init(m_hWnd, Dx12Device::Instance().GetDevice()))
	{
		Debug::Logger::Instance().Error("ImGui", "ImGuiManager initialization failed.");
		return false;
	}
	ImGuiManager::Instance().SetRenderTechUiCallback([this]()
		{
			m_renderSettingsWindow.DrawRenderTechnologyWindow(m_renderer, MakeRenderSettingsHost());
		});

	if (auto weatherHdriEditor = ImGuiManager::Instance().GetEditor<WeatherHdriEditor>())
	{
		weatherHdriEditor->BindEnvironment(m_renderer.Environment(), m_hWnd);
	}
	// 描画パイプラインの決まった位置でエディタの処理を呼んでもらう (基盤はエディタを直接知らない)。
	FrameRenderer::EditorHooks editorHooks;
	editorHooks.preDrawFreeCamera = []()
		{
			if (auto freeCamera = ImGuiManager::Instance().GetEditor<FreeCameraEditor>())
				freeCamera->PreDraw();
		};
	editorHooks.preDrawEditor = []() { ImGuiManager::Instance().PreDraw(); };
	editorHooks.isFreeCameraActive = []()
		{
			auto freeCamera = ImGuiManager::Instance().GetEditor<FreeCameraEditor>();
			return freeCamera && freeCamera->IsActiveCameraForFrame();
		};
	// Game ビューには HDR の PostRT ではなく、トーンマップ済み LDR プレビューを表示する。
	editorHooks.setGameViewTexture = [](Texture* texture, uint32_t width, uint32_t height)
		{
			if (auto gameScreen = ImGuiManager::Instance().GetEditor<GameScreen>())
				gameScreen->SetViewTexture(texture, width, height);
		};
	editorHooks.setGameViewTexture(&m_renderer.GetEditorPreviewTexture(), m_width, m_height);
	m_renderer.SetEditorHooks(std::move(editorHooks));


	// Effekseer管理（DX12）
	EffekseerManagerDX12::Instance().Init(
		(int)m_renderer.GetInternalWidth(),
		(int)m_renderer.GetInternalHeight(),
		FrameRenderer::kSceneColorFormat,
		DXGI_FORMAT_D32_FLOAT);

	m_renderer.ApplyStartupQuality();

	// 設定画面で保存した設定を読み込み、起動時の描画設定の上に重ねる。
	InitUserSettings();

	// Persist all graphics PSOs created during cold startup before Visual Studio can terminate the process.
	// This makes Stop Debugging -> F5 reuse the D3D12 pipeline library on the next process.
	FlushGraphicsPipelineStateDiskCache();

	return true;
}




















// =====================================================================
// 設定画面（UserSettings）の反映
// =====================================================================
void Application::InitUserSettings()
{
	uint32_t caps = UserSettings::Cap_FrameGeneration;
#if !(defined(PROJECT1_RELEASE_DIRECT_DEBUG_LIKE) && PROJECT1_RELEASE_DIRECT_DEBUG_LIKE)
	// Release direct-run は起動安定性のため重いポスト処理と DXR を使わない構成にしている。
	caps |= UserSettings::Cap_AdvancedEffects;
	if (DxrReflection::InstanceRef().IsSupported())
		caps |= UserSettings::Cap_RayTracing;
#endif
	UserSettings::SetCapabilities(caps);

	m_userSettingsDefaultUseFSR3 = m_renderer.IsFsr3Enabled();
	m_userSettingsFileLoaded = UserSettings::Load();

	// ベンチマークは自分で描画設定を切り替えるので、保存された設定を重ねない。
	// （PROJECT1_BENCH=load は演出確認用なので、保存された設定をそのまま使う）
	wchar_t bench[16] = {};
	wchar_t useSettings[8] = {};
	const bool benchUsesSettings = GetEnvironmentVariableW(L"PROJECT1_BENCH_USE_SETTINGS", useSettings, 8) > 0 && useSettings[0] != L'0';
	if (!benchUsesSettings && GetEnvironmentVariableW(L"PROJECT1_BENCH", bench, 16) > 0 && std::wstring(bench) != L"load")
	{
		m_appliedUserSettingsSerial = UserSettings::Serial();
		Debug::Logger::Instance().Info("UserSettings", "Benchmark mode: saved user settings are not applied.");
		return;
	}
	ApplyUserSettings(true);
}

void Application::ApplyUserSettings(bool startup)
{
	const uint64_t serial = UserSettings::Serial();
	if (!startup && serial == m_appliedUserSettingsSerial)
		return;

	const bool first = m_appliedUserSettingsSerial == 0;
	static UserSettings::Data s_applied{};
	const UserSettings::Data d = UserSettings::Get();
	const UserSettings::Data& prev = s_applied;
	m_appliedUserSettingsSerial = serial;

	// ---- 画面 ----
	// 保存ファイルが無い最初の起動では、今までのウィンドウ・フレームレートのまま始める。
	const bool applyDisplay = !startup || m_userSettingsFileLoaded;
	if (applyDisplay && (first || d.windowMode != prev.windowMode || d.windowWidth != prev.windowWidth || d.windowHeight != prev.windowHeight))
	{
		if (d.windowMode == UserSettings::WindowMode_Fullscreen)
		{
			RuntimeDisplaySettings::RequestWindowSize(0, 0, true);
		}
		else
		{
			const UserSettings::WindowSize size = UserSettings::ResolveWindowSize(d);
			RuntimeDisplaySettings::RequestWindowSize(size.width, size.height, false);
		}
	}
	if (applyDisplay && (first || d.frameRateLimit != prev.frameRateLimit || d.vsync != prev.vsync))
	{
		FramePacingMode mode = FramePacingMode::Fixed60;
		if (d.vsync)
		{
			mode = FramePacingMode::VSync;
		}
		else
		{
			switch (d.frameRateLimit)
			{
			case UserSettings::FrameRate_30:        mode = FramePacingMode::Fixed30; break;
			case UserSettings::FrameRate_120:       mode = FramePacingMode::Fixed120; break;
			case UserSettings::FrameRate_144:       mode = FramePacingMode::Fixed144; break;
			case UserSettings::FrameRate_Unlimited: mode = FramePacingMode::Unlimited; break;
			case UserSettings::FrameRate_60:
			default:                                mode = FramePacingMode::Fixed60; break;
			}
		}
		m_framePacingMode = mode;
		m_appliedFrameLimiterTargetFps = -1.0;
	}

	// ---- グラフィック ----
	m_renderer.ApplyUserGraphicsSettings(d, prev, first, m_userSettingsDefaultUseFSR3);

	s_applied = d;
	if (!first)
	{
		Debug::Logger::Instance().Info("UserSettings",
			"Applied: windowMode=%d size=%ux%u fps=%d vsync=%d bright=%.2f upscale=%d fg=%d shadow=%d ao=%d gi=%d fog=%d rt=%d",
			d.windowMode, d.windowWidth, d.windowHeight, d.frameRateLimit, d.vsync ? 1 : 0, d.brightness, d.upscaling, d.frameGeneration ? 1 : 0,
			d.shadowQuality, d.ambientOcclusion ? 1 : 0, d.indirectLighting ? 1 : 0, d.volumetricFog ? 1 : 0,
			d.rayTracedReflections ? 1 : 0);
	}
}

RenderSettingsWindow::Host Application::MakeRenderSettingsHost()
{
	RenderSettingsWindow::Host host{};
	host.hwnd = m_hWnd;
	host.width = m_width;
	host.height = m_height;
	host.windowFullScreen = m_windowFullScreen;
	host.pendingWindowSizeChange = m_pendingWindowSizeChange;
	host.pendingWindowWidth = m_pendingWindowWidth;
	host.pendingWindowHeight = m_pendingWindowHeight;
	host.pendingWindowFullScreen = m_pendingWindowFullScreen;
	host.framePacingMode = &m_framePacingMode;
	host.dxgiFrameLatencyPreset = &m_dxgiFrameLatencyPreset;
	host.lastCpuFrameProfile = &m_lastCpuFrameProfile;
	host.cpuScopeProfilerFrames = &m_cpuScopeProfilerFrames;
	return host;
}
