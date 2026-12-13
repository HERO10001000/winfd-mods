param($dll,$arc,$out)
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class G3 {
  [DllImport("kernel32", CharSet=CharSet.Unicode)] public static extern IntPtr LoadLibraryW(string p);
  [DllImport("UNGCA32.DLL")] public static extern int UnGCA(IntPtr hwnd, byte[] cmd, byte[] output, uint size);
}
"@
[void][G3]::LoadLibraryW($dll)
$sj=[Text.Encoding]::GetEncoding(932)
foreach($i in 1,2){
  $cmd = "x -aoa `"$arc`" `"$out\`" `"sub\日本語ファイル.txt`""
  $o = New-Object byte[] 4096
  "run $i ret=" + [G3]::UnGCA([IntPtr]::Zero, $sj.GetBytes($cmd+"`0"), $o, 4096)
}
Get-ChildItem -Recurse $out | % { "  " + $_.FullName.Substring($out.Length) + "  " + $_.Length }
