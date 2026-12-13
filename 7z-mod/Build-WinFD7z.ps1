<#
  WinFD 1.05b (build 627 p5 で検証) に 7z 閲覧機能を追加する改造スクリプト
  書き換え位置はバイト列で検索するので、該当箇所が変わっていなければ新しいパッチ版にも適用できる
  (GCA 用の枠を 7z 用に転用し、7-ZIP32.DLL を UNGCA32.DLL として読み込ませる)

  使い方 (64bit/32bit どちらの PowerShell でも可):
    powershell -NoProfile -ExecutionPolicy Bypass -File Build-WinFD7z.ps1 `
        -WinFDExe  C:\app\WinFD627\WinFD.exe `
        -SevenZipDll .\7-zip32.dll `
        -OutDir    C:\app\WinFD627\7z-out

  出力: <OutDir>\WinFD_7z.exe と <OutDir>\UNGCA32.DLL
  入力ファイルは変更しない。出力先に同名ファイルがあれば中止する。
#>
param(
    [Parameter(Mandatory)] [string]$WinFDExe,
    [Parameter(Mandatory)] [string]$SevenZipDll,
    [Parameter(Mandatory)] [string]$OutDir
)
$ErrorActionPreference = 'Stop'

$EXE_SRC_SHA = '56fe73591c4de25dc597ea28715ec3f41b4f4272f332c7ae3e5a8c7fd0743de4'  # WinFD 627 p5
$EXE_OUT_SHA = 'e07d3b76b57348bb6273ffc0a6ec72948f69623dd5e0befb00062f291f0c1fbb'
$DLL_SRC_SHA = 'a82d2b10960f9ebaf5b9d56e2f495c72c22f5de542740d585ab14cb0b291999c'  # 7-zip32.dll 9.22.00.02 (2018/10/15 差し替え版)
$DLL_OUT_SHA = 'e1aca94c5b613c5722061e38468a182bc7ac9ba71dbcebaea638a158eedc0d72'

function Sha([byte[]]$x) { $h = [Security.Cryptography.SHA256]::Create(); ([BitConverter]::ToString($h.ComputeHash($x))).Replace('-', '').ToLower() }
function Put([byte[]]$buf, [int]$off, [byte[]]$old, [byte[]]$new) {
    if ($old.Length -ne $new.Length) { throw ("length mismatch at 0x{0:X}" -f $off) }
    for ($i = 0; $i -lt $old.Length; $i++) {
        if ($buf[$off + $i] -ne $old[$i]) { throw ("precondition failed at 0x{0:X}" -f ($off + $i)) }
    }
    [Array]::Copy($new, 0, $buf, $off, $new.Length)
}
function S([string]$s, [int]$len) { $r = New-Object byte[] $len; $x = [Text.Encoding]::ASCII.GetBytes($s); [Array]::Copy($x, $r, $x.Length); ,$r }
function Write-New([string]$path, [byte[]]$data) {
    $f = [IO.File]::Open($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
    try { $f.Write($data, 0, $data.Length) } finally { $f.Dispose() }
}

if (-not (Test-Path -LiteralPath $OutDir)) { New-Item -ItemType Directory -Path $OutDir | Out-Null }
$outExe = Join-Path $OutDir 'WinFD_7z.exe'
$outDll = Join-Path $OutDir 'UNGCA32.DLL'
foreach ($p in $outExe, $outDll) { if (Test-Path -LiteralPath $p) { throw "出力先に既にファイルがあります: $p" } }

# ================= EXE =================
# 書き換え位置は固定オフセットではなくバイト列で探す。
# どのパターンも「ちょうど 1 か所」見つからなければ中止する (新しいパッチで該当箇所が変わった場合の安全策)。
function Find-Unique([byte[]]$buf, [byte[]]$pat, [string]$what) {
    $hits = New-Object System.Collections.Generic.List[int]
    $first = $pat[0]; $last = $buf.Length - $pat.Length
    for ($i = [Array]::IndexOf($buf, $first); $i -ge 0 -and $i -le $last; $i = [Array]::IndexOf($buf, $first, $i + 1)) {
        $ok = $true
        for ($k = 1; $k -lt $pat.Length; $k++) { if ($buf[$i + $k] -ne $pat[$k]) { $ok = $false; break } }
        if ($ok) { $hits.Add($i); if ($hits.Count -gt 1) { break } }
    }
    if ($hits.Count -ne 1) {
        throw "$what が $(if ($hits.Count) { '複数' } else { '見つかりません' })。この版には自動適用できません (既に改造済みの exe でないかも確認)。README.md の「別の版に適用する場合」を参照。"
    }
    "  {0,-34} 0x{1:X6}" -f $what, $hits[0] | Write-Host
    return $hits[0]
}
function Join-Bytes([byte[][]]$parts) { $l = New-Object System.Collections.Generic.List[byte]; foreach ($p in $parts) { $l.AddRange($p) }; ,$l.ToArray() }

[byte[]]$exe = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $WinFDExe))
$h = Sha $exe
$knownExe = ($h -eq $EXE_SRC_SHA)
if ($knownExe) { Write-Host "WinFD.exe: 検証済みの版 (627 p5)" }
else { Write-Warning "WinFD.exe が検証済みの版 (627 p5) と異なります (sha256=$h)。パターン検索で適用を試みます。必ず動作確認してください。" }
$pe = [BitConverter]::ToInt32($exe, 0x3C)
if ([BitConverter]::ToUInt16($exe, $pe + 4) -ne 0x14C) { throw 'WinFD.exe が 32bit の PE ではありません' }

# 1) 書庫テーブルの GCA 枠: 'UNGCA32' 9 / 'UnGCA' 9 / 'GCA' 4 / 'GCA' (表示用)
$tbl = Find-Unique $exe (Join-Bytes @((S 'UNGCA32' 9), (S 'UnGCA' 9), (S 'GCA' 4), (S 'GCA' 4))) '書庫テーブル GCA 枠'
Put $exe ($tbl + 18) (S 'GCA' 4) (S '7Z' 4)      # 照合用拡張子
Put $exe ($tbl + 22) (S 'GCA' 4) (S '7Z' 4)      # 表示用拡張子
# 2) GCA の時だけ CheckArchive にモード 0x10 を渡す処理: cmp si,0x100 / jne +5 / mov edi,0x10
$chk = Find-Unique $exe ([byte[]](0x66, 0x81, 0xFE, 0x00, 0x01, 0x75, 0x05, 0xBF, 0x10, 0x00, 0x00, 0x00)) 'CheckArchive モード 0x10'
Put $exe ($chk + 7) ([byte[]](0xBF, 0x10, 0, 0, 0)) ([byte[]](0xBF, 0, 0, 0, 0))
# 3) GCA 用展開スイッチ文字列 (連続した 44 バイト)
$sw = Find-Unique $exe (Join-Bytes @((S ' -p ' 8), (S ' -xx1' 8), (S ' -xx0' 8), (S ' -yx1' 8), (S ' -yx0' 8), (S 'ex' 4))) 'GCA 展開スイッチ文字列'
Put $exe ($sw + 0)  (S ' -p ' 4)  (S ' -p' 4)     # パスワード書式
Put $exe ($sw + 8)  (S ' -xx1' 8) (S '' 8)        # GCA 固有スイッチ削除
Put $exe ($sw + 16) (S ' -xx0' 8) (S '' 8)        # GCA 固有スイッチ削除
Put $exe ($sw + 24) (S ' -yx1' 8) (S '' 8)        # 上書きしない指定時: 7-zip の確認に任せる
Put $exe ($sw + 32) (S ' -yx0' 8) (S ' -aoa' 8)   # 上書き指定時: 全て上書き
Put $exe ($sw + 40) (S 'ex' 4)    (S 'x' 4)       # コマンド (パス付き展開)
if ($knownExe -and (Sha $exe) -ne $EXE_OUT_SHA) { throw 'EXE の出力ハッシュが想定と一致しません' }


# ================= DLL =================
[byte[]]$d = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $SevenZipDll))
$dh = Sha $d
$knownDll = ($dh -eq $DLL_SRC_SHA)
if (-not $knownDll) { Write-Warning "7-zip32.dll が検証済みの版と異なります (sha256=$dh)。汎用処理で関数名を書き換えます。" }
$pe = [BitConverter]::ToInt32($d, 0x3C)
if ([BitConverter]::ToUInt16($d, $pe + 4) -ne 0x14C) { throw '7-zip32.dll が 32bit 版ではありません' }
$opt = $pe + 24
$secTab = $opt + [BitConverter]::ToUInt16($d, $pe + 20)
$nsec = [BitConverter]::ToUInt16($d, $pe + 6)
$secs = for ($i = 0; $i -lt $nsec; $i++) {
    $o = $secTab + 40 * $i
    @{ VA = [BitConverter]::ToUInt32($d, $o + 12); VS = [BitConverter]::ToUInt32($d, $o + 8); Raw = [BitConverter]::ToUInt32($d, $o + 20); RS = [BitConverter]::ToUInt32($d, $o + 16) }
}
function R2O([uint32]$r) { foreach ($x in $secs) { if ($r -ge $x.VA -and $r -lt $x.VA + [Math]::Max($x.VS, $x.RS)) { return [int]($r - $x.VA + $x.Raw) } }; throw 'bad rva' }
$A = [Text.Encoding]::ASCII
$e = R2O ([BitConverter]::ToUInt32($d, $opt + 96))
$modOff = R2O ([BitConverter]::ToUInt32($d, $e + 12))
Put $d $modOff ($A.GetBytes('7-zip32.dll')) ($A.GetBytes('UNGCA32.dll'))
$n = [BitConverter]::ToUInt32($d, $e + 24)
$names = R2O ([BitConverter]::ToUInt32($d, $e + 32))
$renamed = New-Object 'System.Collections.Generic.List[string]'
for ($i = 0; $i -lt $n; $i++) {
    $o = R2O ([BitConverter]::ToUInt32($d, $names + 4 * $i))
    $end = $o; while ($d[$end] -ne 0) { $end++ }
    $old = $A.GetString($d, $o, $end - $o)
    if (-not $old.StartsWith('SevenZip')) { throw "想定外のエクスポート名: $old" }
    $new = 'UnGCA' + $old.Substring(8)
    $nb = New-Object byte[] ($old.Length); [Array]::Copy($A.GetBytes($new), $nb, $new.Length)
    Put $d $o ($A.GetBytes($old)) $nb
    $renamed.Add($new)
}
$sorted = $renamed.ToArray(); [Array]::Sort($sorted, [StringComparer]::Ordinal)
if (-not [Linq.Enumerable]::SequenceEqual([string[]]$renamed.ToArray(), [string[]]$sorted)) { throw 'エクスポート名の並び順が崩れました' }
if ($knownDll -and (Sha $d) -ne $DLL_OUT_SHA) { throw 'DLL の出力ハッシュが想定と一致しません' }

Write-New $outExe $exe
Write-New $outDll $d
"作成: $outExe  sha256=$(Sha $exe)"
"作成: $outDll  sha256=$(Sha $d)  (関数名 $($renamed.Count) 個を UnGCA* に変更)"
"WinFD_7z.exe と UNGCA32.DLL を WinFD のフォルダに置いて使用してください。"
