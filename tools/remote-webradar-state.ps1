# Wypisuje zywy stan web radara (mapa, bounds, pozycja lokalna) z drugiego kompa.
# Bounds musza zgadzac sie z aktualnie pokazywana mapa - inaczej znaczniki (w tym
# Twoja wlasna strzalka) sa przesuniete wzgledem obrazka.
$inner = @'
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Security
$j = Get-Content "$env:LOCALAPPDATA\HK\rr\web-radar-access.json" -Raw | ConvertFrom-Json
$plain = [Text.Encoding]::UTF8.GetString([System.Security.Cryptography.ProtectedData]::Unprotect(
    [Convert]::FromBase64String($j.passwordProtected), $null, 'CurrentUser'))
$base = 'http://127.0.0.1:8888'
$session = New-Object Microsoft.PowerShell.Commands.WebRequestSession
$null = Invoke-WebRequest -Uri "$base/r/$([uri]::EscapeDataString($plain))/" -WebSession $session -MaximumRedirection 3
$s = Invoke-RestMethod -Uri "$base/api/state" -WebSession $session -TimeoutSec 8
'mapName    : ' + $s.mapName
'autoMap    : ' + $s.autoMap
'locationId : ' + $s.locationId
'bounds     : ' + $s.bounds.minX + ' .. ' + $s.bounds.maxX + ' / ' + $s.bounds.minZ + ' .. ' + $s.bounds.maxZ
'local      : ' + ($s.local | ConvertTo-Json -Compress)
'players    : ' + @($s.players).Count
if ($s.local -and $s.local.valid) {
    $img = Invoke-WebRequest -Uri "$base$($s.mapUrl)" -WebSession $session -TimeoutSec 20
    $ms = New-Object System.IO.MemoryStream(,$img.Content)
    $bmp = [System.Drawing.Image]::FromStream($ms)
    $nx = ($s.local.x - $s.bounds.minX) / ($s.bounds.maxX - $s.bounds.minX)
    $nz = ($s.bounds.maxZ - $s.local.z) / ($s.bounds.maxZ - $s.bounds.minZ)
    'mapImage   : ' + $bmp.Width + 'x' + $bmp.Height
    'arrow px   : ' + [math]::Round($nx * $bmp.Width, 1) + ',' + [math]::Round($nz * $bmp.Height, 1)
    $bmp.Dispose(); $ms.Dispose()
}
'@.Trim()
$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes merli@192.168.0.97 "powershell -NoProfile -EncodedCommand $b64"
