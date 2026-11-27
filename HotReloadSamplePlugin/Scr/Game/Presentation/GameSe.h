#pragma once

#include "Framework/Core/ExceptionDiagnostics.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <unordered_map>

#include "Framework/Audio/MyAudio.h"
#include "Framework/Runtime/UserSettings.h"

// ゲーム中の効果音（プレイヤー・ギミック）を1回鳴らす窓口。
//
// 音は Asset/Sound/SE/make_game_se.py が合成している。音を差し替える時は、同じパスへ WAV を置けばよい。
// メニュー・時間操作の音と違い、時間操作の音程変化（巻き戻し・停止）をそのまま受ける。世界の中の音なので。
namespace GameSe
{
	namespace Path
	{
		inline constexpr const char* Jump = "Asset/Sound/SE/Player/jump.wav";
		inline constexpr const char* Land = "Asset/Sound/SE/Player/land.wav";
		inline constexpr const char* SunBurn = "Asset/Sound/SE/Player/sun_burn.wav";
		inline constexpr const char* GameOver = "Asset/Sound/SE/Player/gameover.wav";
		inline constexpr const char* Appear = "Asset/Sound/SE/Player/appear.wav";
		inline constexpr const char* KeyPickup = "Asset/Sound/SE/Gimmick/key_pickup.wav";
		inline constexpr const char* Unlock = "Asset/Sound/SE/Gimmick/unlock.wav";
		inline constexpr const char* DeviceOn = "Asset/Sound/SE/Gimmick/device_on.wav";
		inline constexpr const char* DeviceOff = "Asset/Sound/SE/Gimmick/device_off.wav";
		inline constexpr const char* Checkpoint = "Asset/Sound/SE/Gimmick/checkpoint.wav";
		inline constexpr const char* StoneMove = "Asset/Sound/SE/Gimmick/stone_move.wav";
		inline constexpr const char* TreeGrow = "Asset/Sound/SE/Gimmick/tree_grow.wav";
		inline constexpr const char* CoffinOpen = "Asset/Sound/SE/棺/棺が開く.wav";
		inline constexpr const char* CoffinClose = "Asset/Sound/SE/棺/棺が閉まる.wav";
		inline constexpr const char* TimeDenied = "Asset/Sound/SE/時間操作/time_denied.wav";
		inline constexpr const char* TimeGaugeEmpty = "Asset/Sound/SE/時間操作/time_gauge_empty.wav";
		inline constexpr const char* TimeGaugeFull = "Asset/Sound/SE/時間操作/time_gauge_full.wav";
		inline constexpr const char* PauseOpen = "Asset/Sound/SE/UI/pause_open.wav";
		inline constexpr const char* PauseClose = "Asset/Sound/SE/UI/pause_close.wav";
	}

	// 同じ音を短い間に何度も重ねない（同じフレームに複数のギミックが同時に起動した時など）。
	inline bool PassesCooldown(std::string_view path, float cooldownSeconds)
	{
		if (cooldownSeconds <= 0.0f) return true;
		static std::unordered_map<std::string_view, std::chrono::steady_clock::time_point> s_last;
		const auto now = std::chrono::steady_clock::now();
		auto it = s_last.find(path);
		if (it != s_last.end() &&
			std::chrono::duration<float>(now - it->second).count() < cooldownSeconds)
			return false;
		s_last[path] = now;
		return true;
	}

	// category 4 = 効果音（設定画面の音量）。
	// exemptFromTimeMix: 時間操作の音程変化を受けない（ゴール演出のように、ゲームの時間を止めて見せる場面の音）。
	inline void Play(const char* path, float volume = 1.0f, float cooldownSeconds = 0.05f, bool exemptFromTimeMix = false)
	{
		if (!path || !*path || volume <= 0.0f) return;
		if (!PassesCooldown(path, cooldownSeconds)) return;
		try
		{
			if (auto instance = MyAudio::Instance().Play(path, false))
			{
				if (exemptFromTimeMix) instance->SetTimeMixExempt(true);
				instance->SetVolume(std::clamp(volume, 0.0f, 2.0f) * UserSettings::AudioCategoryScale(4));
			}
		}
		catch (...)
		{
			static std::atomic_flag s_exceptionReported = ATOMIC_FLAG_INIT;
			Debug::LogCaughtExceptionOnceNoThrow(s_exceptionReported, "GameSe", "効果音の読み込み・再生（失敗時はスキップ）");
		}
	}
}
