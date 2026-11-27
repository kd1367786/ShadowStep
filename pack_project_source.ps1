# このスクリプトは、指定したソースフォルダとファイルを一時フォルダへコピーし、ZIPにまとめる。
# ※元の EngineCore / HotReloadSamplePlugin / Scr 内のファイルは削除しない。
# ※Remove-Item が削除するのは、一時フォルダと、同じ名前の既存ZIP（存在した場合）のみ。
# $ErrorActionPreference : PowerShellコマンドでエラーが起きたときの基本動作を指定する変数
# "Stop" : 対応するエラーが発生したら処理を止め、外側の catch へ移る
$ErrorActionPreference = "Stop"

# ============================================================
# Pack Project Source
# EngineCore / HotReloadSamplePlugin / Scr と
# Docs/CONTRIBUTING.md を 1つの zip にまとめます。
# この ps1 と bat は、EngineCore などがあるプロジェクト直下に置いて実行してください。
# ============================================================

# 出力zip名の先頭
$zipPrefix = "ProjectSourcePack"

# @(...) : 複数の値をまとめる配列（リスト）を作る記法
# これらのフォルダを、元の階層構造を保ってZIPに入れる。
# zipに入れるフォルダ
$targetDirs = @(
    "EngineCore",
    "HotReloadSamplePlugin",
    "Scr"
)

# zipに入れる単体ファイル
# Docs全体ではなく、CONTRIBUTINGだけを追加します。
# パスの \ はWindowsでフォルダの区切りを表す。
$targetFiles = @(
    "Docs\CONTRIBUTING.md"
)

# true にすると x64 / obj / bin などのビルド生成物も含めます。
$includeBuildOutput = $false

# true にすると *.user / *.suo などのユーザー固有ファイルも含めます。
$includeUserFiles = $false

# ビルド生成物として除外するフォルダ名
# -contains : 配列の中に指定した名前があるかを判定するときに使う。
$buildDirNames = @(
    ".vs",
    "x64",
    "obj",
    "bin",
    ".HotReloadTrash"
)

# ユーザー固有・一時ファイルとして除外する拡張子/名前
# *（アスタリスク）: 任意の文字列に一致するワイルドカード
# 例：*.log は Debug.log や Application.log に一致する。
$userFilePatterns = @(
    "*.user",
    "*.suo",
    "*.VC.db",
    "*.opendb",
    "*.pdb",
    "*.ilk",
    "*.log",
    "*.tlog",
    "*.lastbuildstate"
)

# ファイル名が指定したパターンのどれかに一致するか調べる関数
# function : 関数の定義
# この関数の戻り値：一致するパターンが1つでもあれば $true、なければ $false
function Test-FilePatternMatch {
    # param : 引数の定義
    param(
        # ファイル名
        [string]$FileName,
        # 比較するパターン
        [string[]]$Patterns
    )

    # foreach : 繰り返し
    # $p : $Patterns 配列から現在取り出した1つのパターン
    # 例：$Patterns = @("*.log", "*.pdb") なら、$p に順番に2つの文字列が入る。
    foreach ($p in $Patterns) {
        # -like : ワイルドカードを使用し文字列を比較
        if ($FileName -like $p) {
            # return : 戻り値を返し、この関数の処理を終了する。
            # 1つでも一致すれば、その後のパターンは調べる必要がない。
            return $true
        }
    }
    # 最後まで一致しなかったので $false を返す。
    return $false
}

# 指定したファイルの中身を不要なものを除外しながら別の場所へコピー
# 再帰処理 : サブフォルダを見つけたら、同じ関数を再び呼んで中身を調べる。
# 例：EngineCore/Renderer/Shader のように何階層あってもコピーできる。
function Copy-DirectoryFiltered {
    param(
        # コピー元フォルダ
        [string]$SourceDir,
        # コピー先フォルダ
        [string]$DestDir
    )

    # New-Item : 新しい項目を作る
    # -ItemType Directory : フォルダを作る
    # -Force : 既存フォルダがあっても処理
    # -Path $DestDir : 作成する場所
    # | Out-Null : 通常の出力を捨てる
    # まずコピー先フォルダを用意する（再帰呼び出しのたびにその階層のフォルダを作る）。
    New-Item -ItemType Directory -Force -Path $DestDir | Out-Null

    # Get-ChildItem : 指定されたフォルダの直下にあるファイルやフォルダを取得する
    # -LiteralPath : * や [ ] が含まれても、パスをワイルドカード扱いせずそのまま読む。
    # -Force : 隠しファイル・隠しフォルダも取得対象にする。
    # |（パイプ）: 左側の取得結果を右側のコマンドへ渡す。
    # ForEach-Object : 渡されたファイル・フォルダを1つずつ処理する。
    # $_ : ForEach-Object が現在処理しているファイル/フォルダの情報。
    Get-ChildItem -LiteralPath $SourceDir -Force | ForEach-Object {
        # FullName : コピー元の絶対パス（例：C:\Game\EngineCore\Renderer）
        $src = $_.FullName
        # Name : ファイル/フォルダ名だけ（例：Renderer）。
        # Join-Path : コピー先フォルダのパスと名前をつなげる。
        # 例：C:\Temp\EngineCore + Renderer → C:\Temp\EngineCore\Renderer
        $dst = Join-Path $DestDir $_.Name

        # PSIsContainer : 今の項目がフォルダなどのコンテナーなら $true、通常のファイルなら $false。
        if ($_.PSIsContainer) {
            # -not : true/falseを反転する。 -and : 両方の条件が true のときだけ true。
            # -contains : $buildDirNames に現在のフォルダ名が含まれているか調べる。
            # 「ビルド生成物を含めない」かつ「除外するフォルダ名」であればスキップする。
            if (-not $includeBuildOutput -and ($buildDirNames -contains $_.Name)) {
                # Write-Host : スキップしたフォルダのパスを画面に表示する。
                Write-Host "Skip dir : $src"
                # この return は今回の ForEach-Object の処理ブロックから抜ける。
                # 他のファイル/フォルダの処理は続行する。
                return
            }

            # 除外されなかったフォルダの内部を、同じ関数で再帰的にコピーする。
            # $src : 今見つかったサブフォルダ、$dst : そのコピー先。
            Copy-DirectoryFiltered -SourceDir $src -DestDir $dst
        }
        # フォルダではなかった場合（ファイルの処理）
        else {
            # $includeUserFiles が $false の場合だけ、ファイル名の除外パターンを調べる。
            # Test-FilePatternMatch : 直前に定義した、ファイル名の一致判定関数。
            # 例：Debug.log が *.log に一致したらコピーしない。
            if (-not $includeUserFiles -and (Test-FilePatternMatch -FileName $_.Name -Patterns $userFilePatterns)) {
                # 除外するファイルを表示する。
                Write-Host "Skip file: $src"
                # このファイルの処理だけを抜け、次の項目へ進む。
                return
            }

            # Copy-Item : ファイルをコピーする。
            # -LiteralPath $src : コピー元、-Destination $dst : コピー先。
            # -Force : コピー先に同名ファイルがあっても上書きできるようにする。
            Copy-Item -LiteralPath $src -Destination $dst -Force
        }
    }
# ここまでが Copy-DirectoryFiltered 関数。
}

# ============================================================
# 単体の指定ファイルを、除外条件を確認してコピーする関数
# フォルダ全体ではなく Docs\CONTRIBUTING.md など1ファイルを対象にする。
# ============================================================
function Copy-TargetFileFiltered {
    # param : 関数に渡す引数の定義
    param(
        # コピー元ファイルのフルパス（例：C:\Game\Docs\CONTRIBUTING.md）
        [string]$SourceFile,
        # コピー先ファイルのフルパス（例：C:\Temp\Pack\Docs\CONTRIBUTING.md）
        [string]$DestFile
    )

    # Split-Path -Leaf : パスから末尾のファイル名だけを取得する。
    # 例：C:\Game\Docs\CONTRIBUTING.md → CONTRIBUTING.md
    $fileName = Split-Path -Leaf $SourceFile
    # -not : 否定、-and : 2条件が両方成立したとき真。
    # 除外設定が有効で、ファイル名が *.user などの除外パターンに一致したらコピーしない。
    if (-not $includeUserFiles -and (Test-FilePatternMatch -FileName $fileName -Patterns $userFilePatterns)) {
        # スキップしたファイルを画面に表示する。
        Write-Host "Skip file: $SourceFile"
        # コピーせずにこの関数を終了する。
        return
    }

    # Split-Path -Parent : コピー先パスから親フォルダの部分だけを取得する。
    # 例：C:\Temp\Pack\Docs\CONTRIBUTING.md → C:\Temp\Pack\Docs
    $destParent = Split-Path -Parent $DestFile
    # Test-Path : 指定したパスが存在するか調べる。
    # -not (...) : 親フォルダが「存在しない」場合に条件が成立する。
    if (-not (Test-Path -LiteralPath $destParent)) {
        # コピー先の親フォルダがなければ作る。
        # -ItemType Directory : フォルダ、-Force : 既存でも処理可能。
        # | Out-Null : New-Item の通常の出力を表示しない。
        New-Item -ItemType Directory -Force -Path $destParent | Out-Null
    }

    # Copy-Item : コピー元の1ファイルを、指定したコピー先へ複製する。
    # -Force : 同じ名前のファイルがすでにあれば上書きする。
    Copy-Item -LiteralPath $SourceFile -Destination $DestFile -Force
}

# ============================================================
# ここからがメイン処理（実際に実行される部分）
# ============================================================
# $null : 「値がない」ことを表す。
# 後で作る一時フォルダのパスを入れるため、最初は空にしておく。
$tempRoot = $null

# try : 途中でエラーが起きる可能性のある処理をまとめる。
# エラー発生時は最後の catch に移動し、必要な後片付けを行う。
try {
    # $MyInvocation.MyCommand.Path : 実行中のこの .ps1 自身のフルパス。
    # Split-Path -Parent : ファイル名を除き、スクリプトがあるフォルダを取得する。
    # 例：C:\Game\pack_project_source.ps1 → C:\Game
    $root = Split-Path -Parent $MyInvocation.MyCommand.Path
    # Set-Location : 現在の作業フォルダをスクリプトの場所に変更する。
    Set-Location $root

    # @() : 空の配列を作る。ここには「見つからなかった対象フォルダ名」を入れる。
    $missingDirs = @()
    # foreach : $targetDirs のフォルダ名を1つずつ $t に取り出す。
    foreach ($t in $targetDirs) {
        # Join-Path : プロジェクトのルートパスとフォルダ名を結合する。
        $full = Join-Path $root $t
        # Test-Path -LiteralPath : 指定のパスが存在するかを調べる。
        # -PathType Container : 「フォルダ」として存在しているか確認する。
        # -not (...) : フォルダが見つからなければ true。
        if (-not (Test-Path -LiteralPath $full -PathType Container)) {
            # += : 配列に要素を追加する（見つからなかったフォルダ名を記録）。
            $missingDirs += $t
        }
    }

    # 同じ要領で「見つからなかった単体ファイル名」を記録する空配列を作る。
    $missingFiles = @()
    # $targetFiles の各ファイルについて存在チェックする。
    foreach ($t in $targetFiles) {
        # コピー元となるファイルのフルパスを作成する。
        $full = Join-Path $root $t
        # -PathType Leaf : 「ファイル」として存在しているか確認する。
        # 存在しなければ $missingFiles に追加する。
        if (-not (Test-Path -LiteralPath $full -PathType Leaf)) {
            # このファイルがなかったことを記録する。
            $missingFiles += $t
        }
    }

    # .Count : 配列の要素数、-gt : より大きい、-or : どちらかの条件が成立すれば true。
    # フォルダかファイルのどちらかに不足があれば、圧縮を開始せずエラーとして止める。
    if (($missingDirs.Count -gt 0) -or ($missingFiles.Count -gt 0)) {
        # Write-Host "" : 空行を表示してメッセージを読みやすくする。
        Write-Host ""

        # 不足しているフォルダが1つ以上ある場合。
        if ($missingDirs.Count -gt 0) {
            # 見つからなかったフォルダの一覧を表示する見出し。
            Write-Host "Missing target folder(s):"
            # 記録した不足フォルダ名を1つずつ取り出す。
            foreach ($m in $missingDirs) {
                # $m : 現在表示中の不足フォルダ名。
                Write-Host "  - $m"
            }
            Write-Host ""
        }

        # 不足している単体ファイルが1つ以上ある場合。
        if ($missingFiles.Count -gt 0) {
            Write-Host "Missing target file(s):"
            # 不足している単体ファイルを1つずつ表示する。
            foreach ($m in $missingFiles) {
                Write-Host "  - $m"
            }
            Write-Host ""
        }

        # ファイルの配置場所について案内を表示する。
        Write-Host "Put this ps1/bat in the same folder as EngineCore / HotReloadSamplePlugin / Scr / Docs."
        # throw : 明示的にエラーを発生させ、後ろの catch へ処理を移す。
        throw "Required target not found."
    }

    # Get-Date : 現在の日時を取得する。
    # -Format "yyyyMMdd_HHmmss" : 例：2026年11月9日 09:41:00 → 20261109_094100
    $stamp = Get-Date -Format "yyyyMMdd_HHmmss"
    # -f : 文字列の書式指定。{0} に $zipPrefix、{1} に $stamp が入る。
    # Join-Path : プロジェクト直下に作成するZIPファイルのフルパスを作る。
    # 例：C:\Game\ProjectSourcePack_20261109_094100.zip
    $zipPath = Join-Path $root ("{0}_{1}.zip" -f $zipPrefix, $stamp)
    # $env:TEMP : Windowsの一時フォルダを表す環境変数。
    # [Guid]::NewGuid() : ほぼ重複しない一意のIDを新規作成する。
    # .ToString("N") : ハイフンを含まない32桁の文字列形式にする。
    # 同時に実行しても一時フォルダ名が衝突しにくいようにしている。
    $tempRoot = Join-Path $env:TEMP ("PackProjectSource_{0}" -f ([Guid]::NewGuid().ToString("N")))

    # 通常はGUIDが一意なので存在しないが、万一同名の一時フォルダが存在した場合の確認。
    if (Test-Path -LiteralPath $tempRoot) {
        # Remove-Item : 既存の一時フォルダを削除する。
        # -Recurse : サブフォルダも含む、-Force : 隠しファイル等も処理対象にする。
        # ※$tempRoot が対象。元のソースフォルダを削除する処理ではない。
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
    # 新しい一時フォルダを作成する（ここへ除外済みファイルを集める）。
    New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null

    # 実行時にプロジェクトのルート位置と、ZIPの出力先を画面に表示する。
    Write-Host "Root : $root"
    Write-Host "Output: $zipPath"
    Write-Host ""

    # 設定した対象フォルダを1つずつコピーする。
    foreach ($t in $targetDirs) {
        # $src : 元のプロジェクト内にあるフォルダのパス。
        $src = Join-Path $root $t
        # $dst : 一時フォルダ内に作るコピー先パス。
        $dst = Join-Path $tempRoot $t
        # 何をコピー中か画面に表示する。
        Write-Host "Copy dir : $src"
        # 上で定義した関数を呼び出し、不要なフォルダやファイルを除外しながらコピー。
        Copy-DirectoryFiltered -SourceDir $src -DestDir $dst
    }

    # 設定した単体ファイルも、一時フォルダの同じ相対位置へコピーする。
    foreach ($t in $targetFiles) {
        # 元のファイルのフルパス。
        $src = Join-Path $root $t
        # 一時フォルダ内でのコピー先フルパス。
        $dst = Join-Path $tempRoot $t
        Write-Host "Copy file: $src"
        # 単体ファイル用の関数で除外チェックとコピーを実行する。
        Copy-TargetFileFiltered -SourceFile $src -DestFile $dst
    }

    # すべてのコピーが終わったので、次は一時フォルダをZIPへ圧縮する。
    Write-Host ""
    Write-Host "Compressing..."

    # 同じ名前のZIPファイルが既に存在するか確認する。
    # ファイル名は秒単位なので、同じ秒に実行した場合などに一致する可能性がある。
    if (Test-Path -LiteralPath $zipPath) {
        # 古いZIPを削除する。対象は $zipPath のみ。
        Remove-Item -LiteralPath $zipPath -Force
    }

    # Compress-Archive : 指定したファイル・フォルダをZIP形式に圧縮する。
    # -Path (Join-Path $tempRoot "*") : 一時フォルダの「中身」をすべて圧縮対象にする。
    # -DestinationPath $zipPath : ZIPファイルの保存先を指定する。
    # -Force : ZIPが既にある場合でも上書きできるようにする。
    # 注意：Compress-Archive は隠し属性を持つ項目をZIPに含めない場合がある。
    Compress-Archive -Path (Join-Path $tempRoot "*") -DestinationPath $zipPath -Force

    # ZIPができたので、作業用の一時フォルダだけを削除する。
    # コピー元のファイル・フォルダは削除しない。
    Remove-Item -LiteralPath $tempRoot -Recurse -Force

    # 正常終了したことと、作成したZIPの保存先を画面に表示する。
    Write-Host ""
    Write-Host "Done."
    Write-Host "Created: $zipPath"
}
# catch : try 内でエラーが発生した場合に実行される。
catch {
    Write-Host ""
    Write-Host "Error:"
    # $_ : catch 内では「現在発生しているエラー」の情報を表す。
    # ForEach-Object の $_（現在のファイル）とは意味が異なる。
    Write-Host $_

    # -and : 2つの条件が両方 true なら処理する。
    # $tempRoot にパスが入っており、フォルダがまだ残っている場合だけ削除を試みる。
    if ($tempRoot -and (Test-Path -LiteralPath $tempRoot)) {
        # エラー処理中にさらに削除エラーが出る可能性があるため、内側でも try/catch を使う。
        try {
            # 圧縮失敗などで残った一時フォルダを削除する。
            Remove-Item -LiteralPath $tempRoot -Recurse -Force
        }
            # 後片付け自体に失敗した場合はここへ来る。
            # 空の catch なので削除エラーは表示しない（元のエラー表示を優先）。
        catch {
        }
    }
}

# Read-Host : 入力待ちコマンド。
# 表示されたメッセージを確認できるよう、Enterキーが押されるまで画面を閉じない。
Read-Host "Press Enter to close"
