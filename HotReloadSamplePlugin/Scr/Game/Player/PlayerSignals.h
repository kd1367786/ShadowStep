#pragma once

// cmp_Player が発火するノードグラフ用プログラムイベント。
// ハンドルはヘッダで定義し、自動登録は PlayerSignals.cpp で一度だけ行う。

#include "Framework/NodeGraph/NodeGraphSignalRegistry.h"

namespace PlayerSignals
{
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle playerStateWait{ "Player.State.Wait.Enter", "Waitに入った", "Player State", "cmp_Playerの行動ステートがWaitへ切り替わった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle playerStateWalk{ "Player.State.Walk.Enter", "Walkに入った", "Player State", "cmp_Playerの行動ステートがWalkへ切り替わった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle playerStateJump{ "Player.State.Jump.Enter", "Jumpに入った", "Player State", "cmp_Playerの行動ステートがJumpへ切り替わった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	// Jump（空中）から地面へ戻った瞬間。着地の光・衝撃波を NodeGraph から出すために使う。
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle playerLand{ "Player.State.Land.Enter", "着地した", "Player State", "cmp_Playerの行動ステートがJump（空中）から地面のステートへ戻った瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle GameOver{ "Player State.Over.Enter", "ゲームオーバー", "Player State", "ゲームオーバー時に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle GameClear{ "Player State.Clear.Enter", "ゲームクリア", "Player State", "ゲームクリア時に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle PlayerSafeZoneEnter{ "Player.SafeZone.Enter", "セーフゾーンに入った", "Player Lighting Zone", "Shadow Zoneなどのセーフ判定が有効になった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle PlayerDangerZoneEnter{ "Player.DangerZone.Enter", "デンジャーゾーンに入った", "Player Lighting Zone", "Game Lightの光が届き、デンジャー判定が有効になった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
	inline constexpr ::Debug::NodeGraph::ProgramSignalHandle PlayerLightingZoneExit{ "Player.LightingZone.Exit", "ライトゾーンから出た", "Player Lighting Zone", "セーフ／デンジャーの明示Zone判定が無くなった瞬間に発火します。", "cmp_Player", __FILE__, __LINE__ };
}
