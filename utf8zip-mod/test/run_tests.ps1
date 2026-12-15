# Build version.dll + zip tests into test\run and run them (the live WinFD folder is not touched).
param(
    [Parameter(Mandatory)] [string]$Python,      # python.exe that has ziglang installed
    [string]$WinFD = 'C:\app\WinFD627',          # folder with LMZIP32.DLL and UNGCA32.DLL
    [string]$SevenZipDll                         # 32-bit 7-zip32.dll (ungarbled); default: ..\original
)
$ErrorActionPreference = 'Stop'
$t = $PSScriptRoot
$run = Join-Path $t 'run'
$src = Join-Path $WinFD 'unicode-mod\src'
function Zig([string[]]$a) { & $Python -m ziglang cc -target x86-windows-gnu @a; if ($LASTEXITCODE) { throw "zig failed: $a" } }

& $Python -I (Join-Path $t 'make_zips.py'); if ($LASTEXITCODE) { throw 'make_zips failed' }
if (Test-Path $run) { Remove-Item -Recurse -Force $run }
New-Item -ItemType Directory -Force "$run\w", "$run\dd" | Out-Null
Zig @('-O2', '-shared', '-o', "$run\version.dll", "$src\wfdu.c", "$src\version.def", '-lshell32', '-luser32', '-lgdi32', '-s')
Zig @('-O1', '-o', "$run\test_zip.exe", "$t\test_zip.c", '-lversion')
Zig @('-O1', '-o', "$run\dd\test_dlldir.exe", "$t\test_dlldir.c", '-lversion')
Zig @('-O1', '-o', "$run\list_zip.exe", "$t\list_zip.c", '-lversion', '-lshell32')
Get-ChildItem $run -Recurse -Include *.pdb, *.lib | Remove-Item

Copy-Item "$WinFD\LMZIP32.DLL", "$WinFD\UNGCA32.DLL" $run
# unredirected copies (other file names) to compare the -v listing text with
Copy-Item "$WinFD\LMZIP32.DLL" "$run\LMZIP32o.DLL"
if (Test-Path "$t\UNZIP32_542.DLL") {     # UNZIP32.DLL 5.42 (not in the repository; optional)
    Copy-Item "$t\UNZIP32_542.DLL" "$run\UNZIP32.DLL"
    Copy-Item "$t\UNZIP32_542.DLL" "$run\UNZIP32o.DLL"
}
$ung = $SevenZipDll
if (-not $ung) {
    $ung = Join-Path $t '..\original\x\7-zip32.dll'
    $zip = Join-Path $t '..\original\7z2604001_ungarbled.zip'
    if (-not (Test-Path $ung) -and (Test-Path $zip)) { Expand-Archive $zip (Join-Path $t '..\original\x') -Force }
}
$haveUng = $ung -and (Test-Path $ung)
Copy-Item "$t\z\*.zip" "$run\w"
$r1 = 0
if ($haveUng) {
    Copy-Item $ung $run
    Write-Host '== test_zip (engine: 7-zip32.dll ungarbled)'
    & "$run\test_zip.exe" "$run\w"; $r1 = $LASTEXITCODE

    Write-Host '== SetDefaultDllDirectories guard'
    Copy-Item "$run\version.dll", $ung "$run\dd"
    Copy-Item "$WinFD\UNGCA32.DLL" "$run\dd\probe.dll"
    & "$run\dd\test_dlldir.exe" "$t\z\flag.zip"
    Remove-Item "$run\7-zip32.dll"
    Remove-Item "$run\w" -Recurse; New-Item -ItemType Directory "$run\w" | Out-Null; Copy-Item "$t\z\*.zip" "$run\w"
} else {
    Write-Host '(7-zip32.dll ungarbled not found: skipped its tests. Pass -SevenZipDll to run them.)'
}

Write-Host '== test_zip (engine: UNGCA32.DLL only)'
& "$run\test_zip.exe" "$run\w"; $r2 = $LASTEXITCODE
if ($haveUng) { Copy-Item $ung $run }    # leave test\run complete for compare.py
if ($r1 -or $r2) { throw 'zip tests failed' }
Write-Host 'ALL PASSED'
