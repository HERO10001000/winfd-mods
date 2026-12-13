param([string]$Path)
$b = [IO.File]::ReadAllBytes($Path)
$pe = [BitConverter]::ToInt32($b, 0x3C)
$machine = [BitConverter]::ToUInt16($b, $pe + 4)
$nsec = [BitConverter]::ToUInt16($b, $pe + 6)
$optSize = [BitConverter]::ToUInt16($b, $pe + 20)
$opt = $pe + 24
$magic = [BitConverter]::ToUInt16($b, $opt)
$ddOff = if ($magic -eq 0x20b) { $opt + 112 } else { $opt + 96 }
$expRva = [BitConverter]::ToUInt32($b, $ddOff)
$secTab = $opt + $optSize
$secs = for ($i = 0; $i -lt $nsec; $i++) {
    $s = $secTab + 40 * $i
    [pscustomobject]@{
        Name = [Text.Encoding]::ASCII.GetString($b, $s, 8).TrimEnd([char]0)
        VSize = [BitConverter]::ToUInt32($b, $s + 8)
        VA = [BitConverter]::ToUInt32($b, $s + 12)
        RawSize = [BitConverter]::ToUInt32($b, $s + 16)
        Raw = [BitConverter]::ToUInt32($b, $s + 20)
    }
}
function Rva2Off([uint32]$rva) {
    foreach ($s in $secs) {
        if ($rva -ge $s.VA -and $rva -lt $s.VA + [Math]::Max($s.VSize, $s.RawSize)) { return [int]($rva - $s.VA + $s.Raw) }
    }
    throw "RVA 0x{0:X} not in any section" -f $rva
}
function Read-CStr([int]$off) {
    $e = $off; while ($b[$e] -ne 0) { $e++ }
    [Text.Encoding]::ASCII.GetString($b, $off, $e - $off)
}
"Machine: 0x{0:X4}  Magic: 0x{1:X}" -f $machine, $magic
$secs | ForEach-Object { "Section {0,-8} VA=0x{1:X} Raw=0x{2:X} RawSize=0x{3:X}" -f $_.Name, $_.VA, $_.Raw, $_.RawSize }
$e = Rva2Off $expRva
"DLL name: " + (Read-CStr (Rva2Off ([BitConverter]::ToUInt32($b, $e + 12))))
$nNames = [BitConverter]::ToUInt32($b, $e + 24)
$namesOff = Rva2Off ([BitConverter]::ToUInt32($b, $e + 32))
"Exports by name: $nNames"
for ($i = 0; $i -lt $nNames; $i++) {
    $nrva = [BitConverter]::ToUInt32($b, $namesOff + 4 * $i)
    $no = Rva2Off $nrva
    "{0,3}  file+0x{1:X6}  {2}" -f $i, $no, (Read-CStr $no)
}
