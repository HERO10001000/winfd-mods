param([string]$DllDir, [string]$Archive, [string]$OutDir, [string]$Extract)
$ErrorActionPreference = 'Stop'
"Process is 64-bit: $([Environment]::Is64BitProcess)"
$src = @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class G {
  [DllImport("kernel32", SetLastError=true, CharSet=CharSet.Unicode)] public static extern IntPtr LoadLibraryW(string p);
  [DllImport("UNGCA32.DLL")] public static extern ushort UnGCAGetVersion();
  [DllImport("UNGCA32.DLL", CharSet=CharSet.Ansi)] public static extern bool UnGCACheckArchive(string f, int mode);
  [DllImport("UNGCA32.DLL", CharSet=CharSet.Ansi)] public static extern IntPtr UnGCAOpenArchive(IntPtr hwnd, string f, uint mode);
  [DllImport("UNGCA32.DLL")] public static extern int UnGCACloseArchive(IntPtr h);
  [DllImport("UNGCA32.DLL", CharSet=CharSet.Ansi)] public static extern int UnGCAFindFirst(IntPtr h, string wild, byte[] info);
  [DllImport("UNGCA32.DLL")] public static extern int UnGCAFindNext(IntPtr h, byte[] info);
  [DllImport("UNGCA32.DLL")] public static extern int UnGCAGetFileCount(byte[] f);
  [DllImport("UNGCA32.DLL")] public static extern int UnGCA(IntPtr hwnd, byte[] cmd, byte[] output, uint size);
}
"@
Add-Type -TypeDefinition $src
$h = [G]::LoadLibraryW((Join-Path $DllDir 'UNGCA32.DLL'))
if ($h -eq [IntPtr]::Zero) { throw "LoadLibrary failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
$sj = [Text.Encoding]::GetEncoding(932)
function Z([string]$s) { $sj.GetBytes($s + "`0") }
"GetVersion   : $([G]::UnGCAGetVersion())"
$arcA = $sj.GetString($sj.GetBytes($Archive))
"CheckArchive : $([G]::UnGCACheckArchive($arcA, 1))"
"GetFileCount : $([G]::UnGCAGetFileCount((Z $Archive)))"
$harc = [G]::UnGCAOpenArchive([IntPtr]::Zero, $arcA, 0)
"OpenArchive  : $harc"
$info = New-Object byte[] 600
$r = [G]::UnGCAFindFirst($harc, '*', $info)
while ($r -eq 0) {
  $size = [BitConverter]::ToUInt32($info, 0)
  $e = 26; while ($info[$e] -ne 0) { $e++ }
  $name = $sj.GetString($info, 26, $e - 26)
  "  entry: {0,-40} {1,8} bytes" -f $name, $size
  $r = [G]::UnGCAFindNext($harc, $info)
}
"FindNext end : $r"
[void][G]::UnGCACloseArchive($harc)
$out = New-Object byte[] 4096
$cmd = "e `"$Archive`" `"$OutDir\`" `"$Extract`""
$ret = [G]::UnGCA([IntPtr]::Zero, (Z $cmd), $out, 4096)
"UnGCA($cmd) => $ret"
Get-ChildItem -Recurse $OutDir | ForEach-Object { "  extracted: $($_.FullName)  $($_.Length)" }
