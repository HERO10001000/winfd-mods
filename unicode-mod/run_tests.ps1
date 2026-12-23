# Run all version.dll tests in a scratch folder (the live WinFD folder is not touched).
#   powershell -NoProfile -ExecutionPolicy Bypass -File run_tests.ps1 [-WinFD <folder with WfdTool.dll, WfdTlex.dll, UNGCA32.DLL>]
# Build first with build.ps1. test_clip uses (and then clears) the clipboard; test_prop opens and closes properties windows.
param([string]$WinFD = 'C:\app\WinFD627')
$ErrorActionPreference = 'Stop'
$b = Join-Path $PSScriptRoot 'build'
$w = Join-Path $PSScriptRoot 'test-run'
if (Test-Path $w) { Remove-Item -Recurse -Force $w }
New-Item -ItemType Directory $w | Out-Null
Copy-Item "$b\*.exe", "$b\version.dll" $w
foreach ($f in 'WfdTool.dll', 'WfdTlex.dll', 'UNGCA32.DLL') {
    if (Test-Path "$WinFD\$f") { Copy-Item "$WinFD\$f" $w } else { Write-Host "($f not found in $WinFD; its tests are skipped)" }
}
$fail = 0
function T([string]$name, [string[]]$a) {
    Write-Host "== $name"
    $out = & "$w\$name" @a 2>&1
    $out | Where-Object { $_ -match 'RESULT|FAIL|PASS' } | ForEach-Object { Write-Host "   $_" }
    if ($LASTEXITCODE) { $script:fail++ }
}
Push-Location $w
try {
    New-Item -ItemType Directory "$w\t1", "$w\t2" | Out-Null
    T 'test.exe' @("$w\t1")
    if (Test-Path "$w\UNGCA32.DLL") {
        $src = Join-Path $PSScriptRoot '..\testdata\unicodeテスト\🎁書庫.7z'
        if (-not (Test-Path -LiteralPath $src)) { $src = Join-Path $WinFD 'unicodeテスト\🎁書庫.7z' }
        Copy-Item -LiteralPath $src "$w\t2\"
        T 'test_arc.exe' @("$w\UNGCA32.DLL", "$w\t2")
    }
    T 'test_free.exe' @()
    T 'render_cmp.exe' @()
    T 'test_clip.exe' @("$w\t3")
    T 'test_mci.exe' @()
    T 'test_long.exe' @()
    if (Test-Path "$WinFD\WinFD.exe") { T 'test_codefix.exe' @("$WinFD\WinFD.exe") }
    if (Test-Path "$w\WfdTool.dll") {
        T 'test_wfdtool.exe' @("$w\t4")
        T 'test_prop.exe' @("$w\t5")
    }
} finally { Pop-Location }
Remove-Item -Recurse -Force $w
if ($fail) { throw "$fail test program(s) failed" }
Write-Host 'ALL PASSED'
