# Read the 2026-12-10 build fingerprints from the INSTALLED GAME FILES and
# print them formatted for copy-paste into VeoxDMA/SDK/RobRunSDK.h.
#
# Run this ON THE GAMING PC (the machine with ROB RUN installed):
#   powershell -ExecutionPolicy Bypass -File tools\fingerprint\read_build_fingerprint.ps1 [-GameDir "<steamapps\common\Rob Run>"]
#
# Extracted per file (GameAssembly.dll and UnityPlayer.dll):
#   - PE TimeDateStamp  (dos e_lfanew @0x3C -> PE+8, little-endian uint32)
#   - PE SizeOfImage    (OptionalHeader +0x38 for PE32+, little-endian uint32)
#   - SHA-256 of the file
# Nothing is written back automatically; paste the values as a follow-up
# commit so the kPe*/k*Sha256 constants stop being stale.

param(
    # Install root containing ROB RUN.exe. Auto-detected from the usual
    # Steam library locations when omitted.
    [string]$GameDir = ""
)

$ErrorActionPreference = "Stop"

function Get-PeFingerprint {
    param([Parameter(Mandatory)][string]$Path)

    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 0x200) { throw "$Path is too small to be a PE image" }

    # DOS header: MZ + e_lfanew at 0x3C
    if ($bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) { throw "${Path}: missing MZ signature" }
    $peOff = [BitConverter]::ToUInt32($bytes, 0x3C)
    if (($peOff + 0x108) -gt $bytes.Length) { throw "${Path}: PE header out of bounds" }

    # PE signature "PE\0\0", COFF header at peOff+4, TimeDateStamp at peOff+8
    if ($bytes[$peOff] -ne 0x50 -or $bytes[$peOff + 1] -ne 0x45) { throw "${Path}: missing PE signature" }
    $timeStamp = [BitConverter]::ToUInt32($bytes, $peOff + 8)

    # Optional header magic: 0x20B = PE32+
    $optOff = $peOff + 24
    $magic = [BitConverter]::ToUInt16($bytes, $optOff)
    if ($magic -ne 0x20B) { throw "${Path}: expected PE32+ optional header, got 0x{0:X4}" -f $magic }
    $sizeOfImage = [BitConverter]::ToUInt32($bytes, $optOff + 0x38)

    $sha256 = [System.BitConverter]::ToString(
        [System.Security.Cryptography.SHA256]::Create().ComputeHash($bytes)
    ).Replace("-", "").ToLowerInvariant()

    [pscustomobject]@{
        TimeStamp   = "0x{0:X8}" -f $timeStamp
        SizeOfImage = "0x{0:X8}" -f $sizeOfImage
        Sha256      = $sha256
    }
}

if (-not $GameDir) {
    $candidates = @(
        (Join-Path $env:ProgramFiles "Steam\steamapps\common\Rob Run"),
        "C:\Program Files (x86)\Steam\steamapps\common\Rob Run",
        "D:\Steam\steamapps\common\Rob Run",
        "D:\SteamLibrary\steamapps\common\Rob Run",
        "E:\SteamLibrary\steamapps\common\Rob Run"
    )
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "GameAssembly.dll")) { $GameDir = $c; break }
    }
}
if (-not $GameDir -or -not (Test-Path (Join-Path $GameDir "GameAssembly.dll"))) {
    throw "Could not locate GameAssembly.dll. Pass -GameDir '<install folder>'."
}

$ga  = Get-PeFingerprint (Join-Path $GameDir "GameAssembly.dll")
$up  = Get-PeFingerprint (Join-Path $GameDir "UnityPlayer.dll")

Write-Host ""
Write-Host "== Measured $(Get-Date -Format 'yyyy-MM-dd HH:mm') in $GameDir =="
Write-Host ""
Write-Host "# --- paste into VeoxDMA/SDK/RobRunSDK.h (replaces the STALE pins) ---"
Write-Host ("inline constexpr std::uint32_t kPeTimestamp = {0}u;" -f $ga.TimeStamp)
Write-Host ("inline constexpr std::uint32_t kPeSizeOfImage = {0}u;" -f $ga.SizeOfImage)
Write-Host ('inline constexpr const char* kGameAssemblySha256 =')
Write-Host ('    "' + $ga.Sha256 + '";')
Write-Host ("inline constexpr std::uint32_t kUnityPlayerPeTimestamp = {0}u;" -f $up.TimeStamp)
Write-Host ("inline constexpr std::uint32_t kUnityPlayerPeSizeOfImage = {0}u;" -f $up.SizeOfImage)
Write-Host "# --------------------------------------------------------------"
Write-Host ""
Write-Host "GameAssembly : $($ga.TimeStamp)  SizeOfImage $($ga.SizeOfImage)"
Write-Host "UnityPlayer  : $($up.TimeStamp)  SizeOfImage $($up.SizeOfImage)"
