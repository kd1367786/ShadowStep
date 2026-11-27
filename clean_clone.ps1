$ErrorActionPreference = "Stop"


try {
    # Split-Path -Parent : ファイル名を除いた親フォルダーのパスを取得する MyCommand.Pathで取得したパスのこのスクリプトの階層を消す
    # $MyInvocation.MyCommand.Path : このスクリプト実行中のファイルパスを取得
    $root = Split-Path -Parent $MyInvocation.MyCommand.Path
    # Set-Location : 現在の作業フォルダーを変更するコマンド
    Set-Location $root

    # 消すフォルダ
    $targets = @(
        ".vs",
        "AssetCache",
        "project1",
        "x64",
        "obj",
        "packages",
        "EngineCore\obj",
        "HotReloadSamplePlugin\x64",
        "HotReloadSamplePlugin\obj"
    )

    # 特定のファイルを消す処理

    # foreach : 複数のデータを一つづつ取り出し同じ処理を繰り返す
    # $t：現在処理しているフォルダー名を入れる変数
    # in：配列から順番に取り出すことを表す
    foreach ($t in $targets) {
        # Join-Path : 二つのパスを結合する
        $full = Join-Path $root $t
        # Test-Path : そのパスが存在するかどうか
        # -LiteralPath : 指定されたパスをそのまま扱う
        if (Test-Path -LiteralPath $full) {
            # Write-Host : 文字列を画面に表示する
            Write-Host "Delete: $full"
            # Remove-Item : ファイル、フォルダを消す処理
            # -Recurse : 指定したフォルダーの内部にあるファイルやサブフォルダーも、再帰的に処理する
            # -Force : 通常の操作では扱いにくい隠しファイルや読み取り専用ファイルなども、強制的に処理対象にする
            Remove-Item -LiteralPath $full -Recurse -Force
        }
        else {
            # Write-Host : 文字列を画面に表示する
            Write-Host "Skip : $full"
        }
    }
    

    # 特定の拡張子のものを消す処理

    # Get-ChildItem : 指定したフォルダー内にあるファイルやサブフォルダーを取得するコマンド
    # -Path $root : 検索開始フォルダ
    # -Recurse : サブフォルダの内部まで検索
    # -Force : 隠しファイルも検索対象に含める
    # -Filter *.user	名前が .user で終わるものを検索
    # -File	フォルダーを除外してファイルだけ取得
    Get-ChildItem -Path $root -Recurse -Force -Filter *.user -File |
        # ForEach-Object : パイプラインから渡されたデータを1つずつ処理する
        ForEach-Object {
            # Write-Host : 文字列を画面に表示する
            Write-Host "Delete: $($_.FullName)"
            # ファイルを消す
            Remove-Item -LiteralPath $_.FullName -Force
        }

    Write-Host ""
    Write-Host "Done."
}
catch {
    Write-Host ""
    Write-Host "Error:"
    Write-Host $_
}

# Read-Host : 文字を表示しエンターキーを押すまで処理を停止させる
Read-Host "Press Enter to close"