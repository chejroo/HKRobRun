# Generates a neutral 16x16 32bpp placeholder icon (dark slate square with a
# lighter border) as HK/UI/app_icon.ico. One-shot tool, run at packaging time.

$out = 'D:/appken/HKRobRun/HK/UI/app_icon.ico'

$w = 16; $h = 16
$xor = New-Object byte[] ($w * $h * 4)
for ($y = 0; $y -lt $h; $y++) {
    for ($x = 0; $x -lt $w; $x++) {
        $border = ($x -eq 0 -or $y -eq 0 -or $x -eq ($w-1) -or $y -eq ($h-1))
        $bg = $border
        $i = (($h - 1 - $y) * $w + $x) * 4   # bottom-up rows
        if ($border) {
            $xor[$i+0] = 0xB0; $xor[$i+1] = 0x8E; $xor[$i+2] = 0x5C; $xor[$i+3] = 0xFF
        } else {
            $xor[$i+0] = 0x50; $xor[$i+1] = 0x50; $xor[$i+2] = 0x50; $xor[$i+3] = 0xFF
        }
    }
}
$andMask = New-Object byte[] ($h * 4)   # 16 px wide -> 4 bytes per row, opaque

$biSizeImage = $w * $h * 4 + $andMask.Length
$bmi = New-Object byte[] 40
[BitConverter]::GetBytes(40).CopyTo($bmi, 0)
[BitConverter]::GetBytes([int]$w).CopyTo($bmi, 4)
[BitConverter]::GetBytes([int]($h * 2)).CopyTo($bmi, 8)
[BitConverter]::GetBytes([int16]1).CopyTo($bmi, 12)
[BitConverter]::GetBytes([int16]32).CopyTo($bmi, 14)
[BitConverter]::GetBytes([int]$biSizeImage).CopyTo($bmi, 20)

$imgLen = 40 + $xor.Length + $andMask.Length
$ico = New-Object byte[] (22 + $imgLen)
# ICONDIR
$ico[0] = 0; $ico[1] = 0; $ico[2] = 1; $ico[3] = 0; $ico[4] = 1; $ico[5] = 0
# ICONDIRENTRY
$ico[6] = $w; $ico[7] = $h; $ico[8] = 0; $ico[9] = 0
[BitConverter]::GetBytes([int16]1).CopyTo($ico, 10)
[BitConverter]::GetBytes([int16]32).CopyTo($ico, 12)
[BitConverter]::GetBytes([int]$imgLen).CopyTo($ico, 14)
[BitConverter]::GetBytes([int]22).CopyTo($ico, 18)

$bmi.CopyTo($ico, 22)
$xor.CopyTo($ico, 62)
$andMask.CopyTo($ico, 62 + $xor.Length)

[System.IO.File]::WriteAllBytes($out, $ico)
Write-Output ("wrote {0} ({1} bytes)" -f $out, $ico.Length)
