param($dll,$arc)
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class G2 {
  [DllImport("kernel32", CharSet=CharSet.Unicode)] public static extern IntPtr LoadLibraryW(string p);
  [DllImport("UNGCA32.DLL", CharSet=CharSet.Ansi)] public static extern bool UnGCACheckArchive(string f, int mode);
}
"@
[void][G2]::LoadLibraryW($dll)
foreach($m in 0,1,2,4,8,0x10,0x11){ "CheckArchive mode 0x{0:X2} => {1}" -f $m, [G2]::UnGCACheckArchive($arc,$m) }
