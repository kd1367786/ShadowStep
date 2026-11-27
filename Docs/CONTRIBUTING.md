# Contributing

## コーディング規約

### 文字コード

* ソースコード、シェーダー、プロジェクトファイルは UTF-8 BOM なしで統一します。
* 日本語コメントは文字化けしないよう、Shift-JIS と UTF-8 を混在させないでください。
* 改行コードは LF、インデントはタブ (幅 4) で統一します (`.editorconfig` 参照)。HotReload のソース生成器も LF・タブで出力するため、それに合わせています。

### ファイル配置

基底 (エンジン)・エディタ・ゲームを、プロジェクトとフォルダで分けます。

| 区分 | 置き場所 | 内容 |
| --- | --- | --- |
| 基底 | `EngineCore/Scr/Framework` | 描画・物理・ECS・Scene・入力・音・HotReload など、ゲームに依存しない機能。描画パイプラインと描画設定 (`Graphics/Renderer/FrameRenderer`)、時刻と天候 (`Environment/EnvironmentController`) もここ。`Application` には依存しない |
| エディタ | `EngineCore/Scr/Editor` | ImGui のエディタ (Inspector / ObjectTree / NodeGraph / AssetBrowser / HotReload UI / 描画設定 `RenderSettings` など) |
| アプリ | `Scr/Application` (Project1) | ウィンドウ・フレームループ・ユーザー設定 (`Application`)、エントリポイント (`WinMain`)、自動計測 (`Benchmark/AppBenchmark`)、Play 中の確認用キー (`Debug/GameplayDebugHotkeys`)。エディタ UI は置かない |
| ゲーム設定 | `Scr/ProjectConfig` (Project1) | シーン一覧 (`ProjectSceneIds.inl`)・既定シーン・ウィンドウ名・既定スカイ・プラグイン名 (`ProjectSettings.h`)。EngineCore はゲーム固有の値をここから読む |
| 汎用 ECS | `HotReloadSamplePlugin/Scr/Common` | 他のゲームでも使える Component / System (Render / Physics / Camera / UI 部品 / NodeGraph ノードなど) |
| ゲーム | `HotReloadSamplePlugin/Scr/Game` | このゲーム固有の Component / System / Scene / シェーダー。機能ごと (Player / Enemy / Gimmick / Stage ...) にまとめる |
| ゲーム側エディタ | `HotReloadSamplePlugin/Scr/Editor` | ゲーム用のエディタ専用 Component / System |

* Component と System は種類別 (Component / System) ではなく、機能別フォルダにまとめて置きます。
* 共通 PCH (`Pch.h`) の本体は `EngineCore/Scr/EngineCore/Pch.h`。Project1 とプラグインはそれを取り込む。
* エンジン側のクラスはアプリ側 (`Application`) を参照しない。アプリはエンジンの公開メソッドだけを使い、エディタ UI へはウィンドウ状態を `RenderSettingsWindow::Host` で渡す。
* Visual Studio のフィルター構成は、実際のフォルダー構成と同じ階層にします。
* 1 つのクラスを `.inl` や `_Xxx.cpp` に分けて実装を散らさず、責務ごとにクラス (`.h` / `.cpp`) を分けます。

### コメント

* コメントは日本語で書きます。
* 「何をしているか」よりも、「なぜその処理が必要か」を優先して書きます。
* 一時的な検証コードやデバッグコードには、残す理由をコメントしてください。

### 命名

* メンバー変数には `m_` を付けます。
* ポインターであることを強調したいメンバー変数には `p_` を付けます。
* 定数化できる値は `constexpr` にし、意味のある名前を付けます。
* マジックナンバーを直接処理内に埋め込まないでください。

### include

* `.cpp` は対応する `.h` を最初に include します。ただし EngineCore 側で PCH を使う `.cpp` は `Pch.h` を先頭にします。
* 使っていない include は追加しないでください。
* `Pch.h` (`EngineCore/Scr/EngineCore/Pch.h` と `Framework/Framework.h`、プラグインは `framework.h` も) に直接書かれているヘッダーは、`.cpp` で再度 include しないでください。ヘッダー (`.h`) は単体で読めるよう、必要なものを自分で include して構いません。
* PCH のファイル名は全プロジェクトで `Pch.h` / `Pch.cpp` に揃えます。
* プロジェクト内のファイルは、次の書き方で include します (同じファイルを複数の書き方で指さないため)。
  * EngineCore のファイル: `EngineCore/Scr` からの相対パス (例: `"Framework/Core/Logger.h"`, `"Editor/ImGuiManager.h"`)
  * プラグインのファイル: `HotReloadSamplePlugin` からの相対パス (例: `"Scr/Common/Render/cmp_ModelRenderer.h"`)
  * Project1 のファイル: `Scr` からの相対パス (例: `"Application/Application.h"`)
  * 例外: ゲーム固有の設定 `Scr/ProjectConfig/` は EngineCore・プラグインからも読むので、どのプロジェクトからもソリューション直下からの相対パスで書く (例: `"Scr/ProjectConfig/ProjectSettings.h"`)。
  * 同じフォルダーのファイルだけはファイル名のみでも構いません。
* シェーダー (`.hlsl` / `.hlsli`) の include は C++ と検索パスが異なるため、上の規則の対象外です。既存の相対パスのままにします。
* ログ出力は `Framework/Core/Logger.h` の `Debug::Logger` を使います。Framework から `Editor/` を include しないでください。

### NodeGraph のパラメータ方針

* 新しいノード専用の設定値は、原則として `NodeGraphNode` に直接メンバーを追加せず、`NodeGraphNode::params` に保存します。
* 既存ノードの互換フィールドはすぐに消さず、古い JSON を読めるように残します。
* 新規ノードを追加するときは、`functionKey` と `params` を組み合わせ、実行処理・Inspector 表示・保存値の責務をノード側に寄せます。

### Component ヘッダーの分割方針

* Component の `.h` には、データ定義、最低限の public API、軽い補助関数だけを残します。
* `ExposeToEditor`、`SaveData`、`LoadData`、重い ImGui 編集補助は `.cpp` 側へ移します。
* 今後新しい Component を追加するときは、最初から Editor / Serialization / Node 用の処理をヘッダーに溜め込まないでください。
