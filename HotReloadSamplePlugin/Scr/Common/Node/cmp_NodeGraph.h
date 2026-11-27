#pragma once

#include <imgui.h>

#include "Framework/ECS/ECSWorld.h"
#include "Framework/ECS/ECSComponentFactory.h"
#include "Framework/ECS/ECSComponentEditorRegistry.h"
#include "Framework/NodeGraph/NodeGraphTypes.h"
#include "Framework/HotReload/HotReloadPluginAPI.h"

namespace ECS
{
struct cmp_NodeGraph final : public ECS::IComponent
{
	Debug::NodeGraph::NodeGraphData graph;

	void ExposeToEditor() override;

	void SaveData(Json& json) const override;

	void LoadData(const Json& json) override;
};
} // namespace ECS

// 旧コード向けの型名。保存データ・HotReload登録キーは変更しません。
using cmp_NodeGraph = ECS::cmp_NodeGraph;

void Register_cmp_NodeGraph(HotReload::HostContext& host, HotReload::SceneContext& scene);
