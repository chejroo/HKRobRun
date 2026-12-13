# Minimalizacja profilu 'soloaim' pod Rob Run: zostaje aim + mala mapa/radar + web radar,
# wylaczone jest ESP/loot/world/skin. Wymaga wczesniejszego remote-config-soloaim.ps1.
# Uzycie: .\remote-config-soloaim-minimal.ps1 [-RemoteHost merli@192.168.0.97]
param([string]$RemoteHost = 'merli@192.168.0.97')

$inner = @'
$ErrorActionPreference = 'Stop'   # brak/nieznany klucz = glosny blad, nie cicha zmiana
$dir = "$env:LOCALAPPDATA\HK\rr"
$path = Join-Path $dir 'soloaim.json'
if (-not (Test-Path $path)) { "BRAK: $path - uruchom najpierw remote-config-soloaim.ps1"; exit 1 }
$cfg = Get-Content $path -Raw | ConvertFrom-Json

# --- Overlay: cisza, ale chrome zostaje (przezroczystosc, topmost, click-through) ---
# MemWriteMaster nie jest zapisywany w JSON (startuje OFF) - nie ustawiac.
$o = $cfg.Overlay
foreach ($p in $o.PSObject.Properties.Name) {
  if ($o.$p -is [bool]) { $o.$p = $false }
}
$o.Transparent = $true             # inaczej pelny czarny ekran nad gra
$o.AlwaysOnTop = $true             # inaczej overlay chowa sie pod gra
$o.ClickThroughWhenClosed = $true  # inaczej po restarcie overlay zabiera mysz
$o.WriteAuditLogCsv = $true        # gotowe, gdy kiedys wlaczysz zapisy
$o.DebugConsole = $false
$o.PanicMode = $false
$o.PanicBinding = 0x7B             # F12 zostaje

# --- Player (ESP): wszystko OFF ---
$p = $cfg.Player
foreach ($prop in $p.PSObject.Properties) {
  if ($prop.Value -is [bool]) { $p.($prop.Name) = $false }
}
$p.NativeEspCameraV2 = $true       # gdy wlaczysz ESP pozniej: stabilna kamera
$p.HideTeammates = $true           # party nie zasmieca mapy/radaru
$p.ShowOffscreenDistance = $false

# --- World: wszystko OFF ---
$w = $cfg.World
foreach ($prop in $w.PSObject.Properties) {
  if ($prop.Value -is [bool]) { $w.($prop.Name) = $false }
}
$w.SecurityAlarms = $false
$w.HouseAutoExport = $false

# --- LootFilter / Skin: wszystko OFF ---
$l = $cfg.LootFilter
foreach ($prop in $l.PSObject.Properties) {
  if ($prop.Value -is [bool]) { $l.($prop.Name) = $false }
}
$s = $cfg.Skin
foreach ($prop in $s.PSObject.Properties) {
  if ($prop.Value -is [bool]) { $s.($prop.Name) = $false }
}

# --- Radar: mala mapa na DMA PC + mini-mapa w grze + web radar do telefonu ---
$r = $cfg.Radar
foreach ($prop in $r.PSObject.Properties) {
  if ($prop.Value -is [bool]) { $r.($prop.Name) = $false }
}
$r.Enabled = $true                 # radar na overlayu (orientacja)
$r.ShowMap = $true                 # z tlem mapy
$r.ShowPlayers = $true             # tylko gracze
$r.ShowPlayerNames = $true
$r.ShowPlayerDistances = $false    # mniej tekstu
$r.ShowVehicles = $false
$r.PopoutWindow = $false           # bez osobnego okna (mniej bałaganu)
$r.RotateWithCamera = $false
$r.AutoMapSelect = $true
$r.RoleCounters = $false
$r.RoleCountersOnWebRadar = $true
$r.InGameMinimap = $true           # minimapa w grze (Rob Run)
$r.InGameFullMap = $true           # M: pelna mapa
$r.InGameMapPlayers = $true
$r.ShowInGameMapPlayerHeading = $true
$r.WebRadarEnabled = $true
$r.WebRadarAllowLan = $true        # telefon; wymusza haslo
$r.WebRadarPort = 8888
$r.WebRadarFollowPlayer = $true
$r.WebRadarRotateWithPlayer = $false

# --- Aim: profil aim juz ustawiony; dopieszczenie pod produkcje ---
$a = $cfg.Aim
$a.ShowFov = $true                 # okrag zostaje (pomaga ocenic kat)
$a.ShowDebug = $false              # HUD debug OFF w produkcji
$a.MemoryWrite = $false            # czysty odczyt
$a.NoRecoil = $false
$a.NoSpread = $false
$a.DynamicRecoilCompensation = $false
$a.TriggerEnabled = $false         # MB5 (0x06) czeka, gdy zechcesz auto-fire

# --- Preflight + backup + zapis ---
$running = Get-Process HK,VeoxDMA -ErrorAction SilentlyContinue
if ($running) { "UWAGA: aplikacja dziala (" + (($running.Name | Sort-Object -Unique) -join ',') + ") - wczytaj profil w GUI" }
Copy-Item -LiteralPath $path -Destination ($path + '.minbak') -Force
$out = $cfg | ConvertTo-Json -Depth 20
[System.IO.File]::WriteAllText($path, $out)

# --- Weryfikacja ---
$c = Get-Content $path -Raw | ConvertFrom-Json
"OK zminimalizowano: $path"
'Debug={0} Trigger={1} NoRecoil={2} Esp={3} Radar={4} Map={5} WebRadar={6} Lan={7} Transparent={8} ClickThrough={9} Panic=0x{10:X}' -f `
  $c.Aim.ShowDebug, $c.Aim.TriggerEnabled, $c.Aim.NoRecoil, $c.Player.EspEnabled, $c.Radar.Enabled, `
  $c.Radar.ShowMap, $c.Radar.WebRadarEnabled, $c.Radar.WebRadarAllowLan, $c.Overlay.Transparent, `
  $c.Overlay.ClickThroughWhenClosed, $c.Overlay.PanicBinding
'@.Trim()

$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes -o ConnectTimeout=10 $RemoteHost "powershell -NoProfile -EncodedCommand $b64"
