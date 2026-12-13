# Recreate the build / investigation environment for the WinFD mods.
#   powershell -NoProfile -ExecutionPolicy Bypass -File D:\CLAUDE\WinFD\setup-env.ps1
# Needs Python 3 on PATH. Creates C:\temp\wfdu-venv with:
#   ziglang  - C compiler (zig cc, target x86-windows-gnu) for version.dll and the tests
#   capstone - disassembler used by 7z-mod\tools\dis.py
param([string]$Venv = 'C:\temp\wfdu-venv')
$ErrorActionPreference = 'Stop'
if (-not (Test-Path "$Venv\Scripts\python.exe")) { python -m venv $Venv; if ($LASTEXITCODE) { throw 'venv failed' } }
& "$Venv\Scripts\python.exe" -m pip install -q ziglang capstone
if ($LASTEXITCODE) { throw 'pip install failed' }
& "$Venv\Scripts\python.exe" -m ziglang version
Write-Host "OK: use -Python $Venv\Scripts\python.exe with unicode-mod\build.ps1 and utf8zip-mod\test\run_tests.ps1"
