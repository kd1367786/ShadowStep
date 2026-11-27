# 依存方向チェック。見つかれば一覧を出して終了コード 1 を返す。
#
#   [1] Common(汎用) → Game(ゲーム固有) の逆方向依存
#       HotReloadSamplePlugin/Scr/Common 配下に
#         - Scr/Game/ の #include
#         - 代表的なゲーム固有型・名前空間の直接参照（コメント行は除く）
#       が無いこと。
#
#   [2] Runtime(Common / Game) → Editor の直接依存
#       HotReloadSamplePlugin/Scr/Common と Scr/Game 配下に
#         - Editor/... または Scr/Editor/... の #include
#         - エディタのクラス/名前空間（ImGuiManager, GameScreen, EditorSelection 等）の直接参照
#       が無いこと。エディタの状態・機能は Framework/Runtime/EditorRuntimeState.h と
#       Framework/Runtime/EditorBridge.h 経由で使う。
#
#   [3] EngineCore(汎用エンジン) にゲーム固有の知識が無いこと
#       EngineCore/Scr 配下に、プラグインの #include、ゲームのシーン名・型名・ゲーム名・
#       ゲーム専用ファイル名が無いこと（コメント行も検査する）。
#       ゲーム固有の値は Scr/ProjectConfig/（シーン一覧・既定シーン・ウィンドウ名・既定スカイ）へ置く。
#
# 使い方: powershell -ExecutionPolicy Bypass -File check_dependency_direction.ps1

$ErrorActionPreference = 'Stop'
$pluginScr = Join-Path $PSScriptRoot 'HotReloadSamplePlugin\Scr'

# ゲーム固有の型・名前空間（新しく Game 側に固有型を足したらここへ追記する）。
$gameSymbols = @(
    'cmp_Player\b', 'cmp_PlayerCamera', 'cmp_StageViewCamera', 'cmp_Goal\b', 'GoalCelebration',
    'StageProgress::', 'StageClearNodes', 'GameFeelRuntime', 'PresentationRuntime', 'cmp_TimeController',
    # ゲーム固有の名前・データ配置（汎用名へ置き換え済み。混入したら検出する）
    '"StageStart"', 'StageStartKind', 'IsStageSceneJsonPath', '"Data/Stage', 'World1_Clear', 'GameRecord\.csv',
    '(?<!")driveFromPlayer(?!")', '(?<!")playerStartLook(?!")', 'PointFogGate', 'runtimeUnlockStage'
)

# エディタのクラス/名前空間。
$editorSymbols = @(
    '\bImGuiManager\b', '\bGameScreen\b', '\bEditorSelection::', '\bEditorUndoRedo', '\bFreeCameraEditor\b',
    '\bEditorTextureHitTest::', '\bEditorManager\b'
)

# EngineCore に入ってはいけないゲーム固有の語（コメントも含めて検査する）。
$engineGameWords = @(
    'HotReloadSamplePlugin', 'Scr/Game/', 'Scr/Common/',
    'scn_Title\b', 'scn_StageSelect', 'scn_Game\b', 'scn_Setting\b', 'scn_Direction\b', 'scn_Stage[0-9]',
    'cmp_Player', 'PlayerCamera', 'StageViewCamera', 'TimeController', 'sys_TimeControl', 'sys_Player',
    'TimeManipulation', 'DebugPlayer', 'DebugAutopilot', 'ShadowAction', 'Shadow Action', 'StageClock',
    'Shadow Step', 'qwantani', 'GameRecord\.csv', 'PlayerProgress', 'TreeTimeLog',
    'StageSelect', 'Stage[0-9]-[0-9]', 'World[0-9](?![0-9]*D)', '時間操作', '成長する木', '消滅ゲージ', '兵士'
)

# 既知の保留項目（ファイル名, 行に含まれる文字列）。理由を必ず書く。解消したら削除する。
$knownExceptions = @(
    # 例: ,@('ファイル名.cpp', '行に含まれる文字列')
)

function Test-KnownException([string]$fileName, [string]$line) {
    foreach ($e in $knownExceptions) {
        if ($fileName -eq $e[0] -and $line.Contains($e[1])) { return $true }
    }
    return $false
}

function Get-SourceFiles([string]$dir) {
    Get-ChildItem -Path $dir -Recurse -Include *.h, *.hpp, *.cpp, *.inl
}

# $check: 1 行のコード（コメント除去済み）を受け取り、違反ならラベル文字列を返すスクリプトブロック。
function Invoke-Check($files, [scriptblock]$check) {
    $found = New-Object System.Collections.Generic.List[string]
    foreach ($file in $files) {
        $lineNo = 0
        foreach ($line in [System.IO.File]::ReadAllLines($file.FullName)) {
            $lineNo++
            $trimmed = $line.Trim()
            if ($trimmed.StartsWith('//')) { continue }
            $code = ($line -split '//', 2)[0]
            if (Test-KnownException $file.Name $code) { continue }
            $label = & $check $code
            if ($label) { $found.Add("$($file.FullName):$lineNo  [$label]  $trimmed") }
        }
    }
    return ,$found
}

$commonFiles = @(Get-SourceFiles (Join-Path $pluginScr 'Common'))
$runtimeFiles = $commonFiles + @(Get-SourceFiles (Join-Path $pluginScr 'Game'))

$commonToGame = Invoke-Check $commonFiles {
    param($code)
    if ($code -match '#\s*include\s*[<"]Scr/Game/') { return 'include' }
    foreach ($symbol in $gameSymbols) { if ($code -cmatch $symbol) { return "symbol:$symbol" } }
    return $null
}

$runtimeToEditor = Invoke-Check $runtimeFiles {
    param($code)
    if ($code -match '#\s*include\s*[<"](Scr/)?Editor/') { return 'include' }
    if ($code -match '^\s*#\s*include') { return $null }
    foreach ($symbol in $editorSymbols) { if ($code -cmatch $symbol) { return "symbol:$symbol" } }
    return $null
}

# [3] はコメントも対象にするため、Invoke-Check ではなく行全体で検査する。
$engineFiles = @(Get-SourceFiles (Join-Path $PSScriptRoot 'EngineCore\Scr'))
$engineGame = New-Object System.Collections.Generic.List[string]
foreach ($file in $engineFiles) {
    $lineNo = 0
    foreach ($line in [System.IO.File]::ReadAllLines($file.FullName)) {
        $lineNo++
        if (Test-KnownException $file.Name $line) { continue }
        foreach ($word in $engineGameWords) {
            if ($line -cmatch $word) { $engineGame.Add("$($file.FullName):$lineNo  [word:$word]  $($line.Trim())"); break }
        }
    }
}

$failed = $false
if ($commonToGame.Count -gt 0) {
    Write-Host "[1] Common -> Game の逆方向依存が $($commonToGame.Count) 件あります:" -ForegroundColor Red
    $commonToGame | ForEach-Object { Write-Host "  $_" }
    $failed = $true
} else {
    Write-Host "[1] OK: Common -> Game の逆方向依存はありません（$($commonFiles.Count) ファイル検査）。" -ForegroundColor Green
}

if ($runtimeToEditor.Count -gt 0) {
    Write-Host "[2] Runtime(Common/Game) -> Editor の直接依存が $($runtimeToEditor.Count) 件あります:" -ForegroundColor Red
    $runtimeToEditor | ForEach-Object { Write-Host "  $_" }
    $failed = $true
} else {
    Write-Host "[2] OK: Runtime(Common/Game) -> Editor の直接依存はありません（$($runtimeFiles.Count) ファイル検査）。" -ForegroundColor Green
}

if ($engineGame.Count -gt 0) {
    Write-Host "[3] EngineCore にゲーム固有の語が $($engineGame.Count) 件あります:" -ForegroundColor Red
    $engineGame | ForEach-Object { Write-Host "  $_" }
    $failed = $true
} else {
    Write-Host "[3] OK: EngineCore にゲーム固有の語はありません（$($engineFiles.Count) ファイル検査）。" -ForegroundColor Green
}

if ($failed) { exit 1 }
exit 0
