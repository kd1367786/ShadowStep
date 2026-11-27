$ErrorActionPreference = "Stop"

# ============================================================
# Scene / Stage JSON integrity checker
#
# Data 配下の Scene JSON について、次を一度に確認します。
#
#   1. JSON として構文が正しいか
#   2. UTF-8 として壊れていないか（文字化け / 制御文字 / 不正サロゲート）
#   3. nlohmann::json が受け付けない数値リテラル（NaN / Infinity）が無いか
#   4. Terrain の base64 ペイロードとサンプル数が一致しているか
#      （ここがずれるとローダーが黙って地形データを捨てます）
#   5. 参照しているアセットが実在するか
#   6. .scene.bin / .json.meta のキャッシュが JSON と一致しているか
#   7. エンジンが書く compact JSON 以外の形（外部エディタでの整形）になっていないか
#
# この ps1 と bat は、Data フォルダがあるプロジェクト直下に置いて実行してください。
# ============================================================

$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $projectRoot

$scanDirs = @("Data\Scene", "Data\Stage", "Data\World", "Data\SceneTransition")

# cmp_TerrainRenderer.cpp と同じ上限値。ここを変えたら合わせてください。
$kMaxResolution        = 257
$kMaxSerializedSamples = $kMaxResolution * $kMaxResolution
$kMaxCells             = ($kMaxResolution - 1) * ($kMaxResolution - 1)
$kWeightBytesPerCell   = 8   # cellLayerWeights[0] のサイズ（uint8 x 8 レイヤー）

$problems = 0
$missingAll = @{}

function Add-Problem($msg) {
    $script:problems++
    Write-Host ("    [NG] " + $msg) -ForegroundColor Red
}

function Get-TerrainNodes($node, $path, $acc) {
    if ($null -eq $node) { return }
    if ($node -is [System.Object[]]) {
        for ($i = 0; $i -lt $node.Count; $i++) { Get-TerrainNodes $node[$i] "$path[$i]" $acc }
        return
    }
    if ($node -is [PSCustomObject]) {
        $tp = $node.PSObject.Properties['type']
        $dt = $node.PSObject.Properties['data']
        if ($tp -and $dt -and $tp.Value -like '*Terrain*') {
            [void]$acc.Add([PSCustomObject]@{ Path = $path; Data = $dt.Value })
        }
        foreach ($p in $node.PSObject.Properties) { Get-TerrainNodes $p.Value ("$path." + $p.Name) $acc }
    }
}

$files = @()
foreach ($d in $scanDirs) {
    if (Test-Path $d) { $files += Get-ChildItem -Path $d -Filter "*.json" -File }
}

Write-Host ""
Write-Host "=== Scene JSON integrity check ===" -ForegroundColor Cyan
Write-Host ("root: " + $projectRoot)
Write-Host ("files: " + $files.Count)
Write-Host ""

foreach ($f in $files) {
    $rel = $f.FullName.Substring($projectRoot.Length + 1)
    Write-Host ("--- " + $rel) -ForegroundColor Yellow

    $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
    $text  = [System.IO.File]::ReadAllText($f.FullName)

    # --- 1. JSON 構文 ---
    $json = $null
    try { $json = ConvertFrom-Json $text -ErrorAction Stop }
    catch { Add-Problem ("JSON parse failed: " + $_.Exception.Message); continue }

    # --- 2. UTF-8 の健全性 ---
    $fffd = ([regex]::Matches($text, [string][char]0xFFFD)).Count
    if ($fffd -gt 0) { Add-Problem "U+FFFD (replacement char) x$fffd -- 文字化けしています" }

    $ctrl = 0
    foreach ($ch in $text.ToCharArray()) {
        $c = [int]$ch
        if ($c -lt 0x20 -and $c -ne 0x09 -and $c -ne 0x0A -and $c -ne 0x0D) { $ctrl++ }
    }
    if ($ctrl -gt 0) { Add-Problem "raw control chars x$ctrl -- JSON 文字列内に生の制御文字があります" }

    $lone = 0
    for ($i = 0; $i -lt $text.Length; $i++) {
        $c = [int]$text[$i]
        if ($c -ge 0xD800 -and $c -le 0xDBFF) {
            if (($i + 1) -ge $text.Length -or [int]$text[$i+1] -lt 0xDC00 -or [int]$text[$i+1] -gt 0xDFFF) { $lone++ } else { $i++ }
        } elseif ($c -ge 0xDC00 -and $c -le 0xDFFF) { $lone++ }
    }
    if ($lone -gt 0) { Add-Problem "lone surrogate x$lone -- 不正な UTF-16 が混ざっています" }

    # --- 3. nlohmann が拒否する数値リテラル ---
    $bad = [regex]::Matches($text, '(?<![A-Za-z_"])(NaN|Infinity|-Infinity|1\.#INF|1\.#QNAN|-1\.#IND)(?![A-Za-z_"])')
    if ($bad.Count -gt 0) {
        Add-Problem ("non-standard number literal x" + $bad.Count + " (" + (($bad | ForEach-Object { $_.Value } | Sort-Object -Unique) -join ", ") + ") -- nlohmann::json は例外を投げます")
    }

    # --- 7. エンジンは compact JSON を書く。整形されていたら外部エディタが触っている ---
    $lf = 0
    foreach ($x in $bytes) { if ($x -eq 10) { $lf++ } }
    if ($lf -gt 4) {
        Write-Host ("    [!!] pretty-printed (LF=" + $lf + ") -- エンジンは compact で書きます。外部エディタで保存された可能性があります") -ForegroundColor Magenta
    }

    # --- 4. Terrain ペイロード ---
    $terrains = New-Object System.Collections.ArrayList
    Get-TerrainNodes $json "root" $terrains
    foreach ($t in $terrains) {
        $d = $t.Data
        if ($d.terrainDataEncoding -ne "base64-binary-v1") { continue }

        $expH = [Math]::Min([int]$d.heightSampleCount, $kMaxSerializedSamples)
        $expW = [Math]::Min([int]$d.weightCellCount, $kMaxCells)

        $resProduct = [int]$d.resolutionX * [int]$d.resolutionZ
        if ([int]$d.heightSampleCount -ne $resProduct) {
            Add-Problem ("terrain: heightSampleCount=" + $d.heightSampleCount + " but resolutionX*Z=" + $resProduct)
        }

        if ($d.heightDataBase64) {
            try { $hb = [Convert]::FromBase64String($d.heightDataBase64) } catch { $hb = $null }
            if ($null -eq $hb) { Add-Problem "terrain: heightDataBase64 decode failed" }
            elseif ($hb.Length -ne $expH * 4) {
                Add-Problem ("terrain: heightDataBase64 = " + $hb.Length + " bytes, expected " + ($expH * 4) + " -- ローダーはこのデータを捨てて平坦な地形になります")
            }
        }
        if ($d.weightDataBase64) {
            try { $wb = [Convert]::FromBase64String($d.weightDataBase64) } catch { $wb = $null }
            if ($null -eq $wb) { Add-Problem "terrain: weightDataBase64 decode failed" }
            elseif ($wb.Length -ne $expW * $kWeightBytesPerCell) {
                Add-Problem ("terrain: weightDataBase64 = " + $wb.Length + " bytes, expected " + ($expW * $kWeightBytesPerCell) + " -- ローダーはこのデータを捨てます")
            }
        }
    }

    # --- 5. 参照アセットの実在確認 ---
    $rx = [regex]'"((?:Asset|Data)[^"\\]*(?:\\\\[^"\\]*)*\.[A-Za-z0-9]{2,5})"'
    $refs = @{}
    foreach ($m in $rx.Matches($text)) {
        $p = $m.Groups[1].Value -replace '\\\\', '\'
        if (-not $refs.ContainsKey($p)) { $refs[$p] = 0 }
        $refs[$p]++
    }
    $miss = @()
    foreach ($k in $refs.Keys) {
        if (-not (Test-Path (Join-Path $projectRoot ($k -replace '/','\')))) {
            $miss += $k
            if (-not $missingAll.ContainsKey($k)) { $missingAll[$k] = New-Object System.Collections.ArrayList }
            [void]$missingAll[$k].Add($rel)
        }
    }
    if ($miss.Count -gt 0) {
        Write-Host ("    [!!] missing assets: " + $miss.Count + " / " + $refs.Count) -ForegroundColor Magenta
        $miss | Sort-Object | ForEach-Object { Write-Host ("         " + $_) }
    }

    # --- 6. コンパイル済みキャッシュの整合 ---
    $metaPath = $f.FullName + ".meta"
    if (Test-Path $metaPath) {
        $meta = ConvertFrom-Json ([System.IO.File]::ReadAllText($metaPath))
        $actualBytes = $f.Length
        $actualStamp = $f.LastWriteTimeUtc.ToFileTimeUtc()
        if ($meta.assetMeta -and $meta.assetMeta.caches) {
            foreach ($p in $meta.assetMeta.caches.PSObject.Properties) {
                $c = $p.Value
                $binPath = Join-Path $projectRoot ($c.path -replace '/','\')
                if (-not (Test-Path $binPath)) {
                    Write-Host ("    [!!] cache '" + $p.Name + "': .bin missing -> " + $c.path) -ForegroundColor Magenta
                }
                elseif ([int64]$c.sourceBytes -ne [int64]$actualBytes -or [int64]$c.sourceWriteStamp -ne [int64]$actualStamp) {
                    Write-Host ("    [!!] cache '" + $p.Name + "': STALE (JSON が更新されています。次回ロード時に再生成されます)") -ForegroundColor Magenta
                }
            }
        }
    }
}

Write-Host ""
Write-Host "=== missing assets, grouped ===" -ForegroundColor Cyan
if ($missingAll.Count -eq 0) {
    Write-Host "  none"
} else {
    foreach ($k in ($missingAll.Keys | Sort-Object)) {
        Write-Host ("  " + $k) -ForegroundColor Magenta
        Write-Host ("      used by: " + (($missingAll[$k] | Sort-Object -Unique) -join ", "))
    }
}

Write-Host ""
if ($problems -eq 0) {
    Write-Host "=== JSON itself: OK (no parse / encoding / terrain payload errors) ===" -ForegroundColor Green
} else {
    Write-Host ("=== " + $problems + " hard problem(s) found ===") -ForegroundColor Red
}
Write-Host ""
