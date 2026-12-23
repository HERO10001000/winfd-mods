# wfdu (WinFD Unicode filename bridge) build script
# Requires Python with the "ziglang" package (pip install ziglang), e.g. in a venv:
#   python -m venv C:\temp\wfdu-venv; C:\temp\wfdu-venv\Scripts\python -m pip install ziglang
param(
    [Parameter(Mandatory)] [string]$Python,          # python.exe that has ziglang installed
    [string]$OutDir
)
$ErrorActionPreference = 'Stop'
if (-not $OutDir) { $OutDir = Join-Path $PSScriptRoot 'build' }
$src = Join-Path $PSScriptRoot 'src'
$tst = Join-Path $PSScriptRoot 'test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
function Zig([string[]]$a) { & $Python -m ziglang cc -target x86-windows-gnu @a; if ($LASTEXITCODE) { throw "zig failed: $a" } }
Zig @('-O2', '-shared', '-o', "$OutDir\version.dll", "$src\wfdu.c", "$src\version.def", '-lshell32', '-luser32', '-lgdi32', '-s')
Zig @('-O1', '-o', "$OutDir\test.exe", "$tst\test.c", '-lversion', '-lshell32')
Zig @('-O1', '-o', "$OutDir\test_arc.exe", "$tst\test_arc.c", '-lversion')
Zig @('-O1', '-o', "$OutDir\test_free.exe", "$tst\test_free.c", '-lversion')
Zig @('-O1', '-o', "$OutDir\render_cmp.exe", "$tst\render_cmp.c", '-lversion', '-lgdi32')
Zig @('-O1', '-o', "$OutDir\test_wfdtool.exe", "$tst\test_wfdtool.c", '-lversion', '-lole32', '-lshell32', '-luuid')
Zig @('-O1', '-o', "$OutDir\test_clip.exe", "$tst\test_clip.c", '-lversion', '-lshell32', '-luser32')
Zig @('-O1', '-o', "$OutDir\test_prop.exe", "$tst\test_prop.c", '-lversion', '-lole32', '-luser32')
Zig @('-O1', '-o', "$OutDir\test_mci.exe", "$tst\test_mci.c", '-lversion', '-lwinmm')
Zig @('-O1', '-o', "$OutDir\test_long.exe", "$tst\test_long.c", '-lversion')
Zig @('-O1', '-o', "$OutDir\test_codefix.exe", "$tst\test_codefix.c", '-luser32', '-Wl,--image-base=0x10000000')
Get-ChildItem $OutDir -Filter *.pdb | Remove-Item
Get-ChildItem $OutDir -Filter *.lib | Remove-Item
Get-ChildItem $OutDir | ForEach-Object { '{0,-14} {1,8}  {2}' -f $_.Name, $_.Length, (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower() }
