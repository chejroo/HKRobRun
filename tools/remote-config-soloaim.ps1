# Tworzy profil 'soloaim' (aim + web radar) z kopii default.json, pod Rob Run.
# Uzycie: .\remote-config-soloaim.ps1 [-RemoteHost merli@192.168.0.97]
# Uruchom przy zamknietej grze/aplikacji, potem wczytaj profil 'soloaim' w GUI.
param([string]$RemoteHost = 'merli@192.168.0.97')

$inner = @'
$ErrorActionPreference = 'Stop'   # brak/nieznany klucz = glosny blad, nie cicha zmiana
$dir = "$env:LOCALAPPDATA\HK\rr"
$src = Join-Path $dir 'default.json'
$dst = Join-Path $dir 'soloaim.json'
if (-not (Test-Path $src)) { "BRAK: $src"; exit 1 }
$cfg = Get-Content $src -Raw | ConvertFrom-Json

# Klucze dodane po powstaniu default.json nie istnieja w starszym pliku -
# dopisz je zamiast wywalac sie na ustawieniu wlasciwosci.
function Set-CfgKey($obj, $name, $value) {
  if ($obj.PSObject.Properties.Name -contains $name) { $obj.$name = $value }
  else { $obj | Add-Member -NotePropertyName $name -NotePropertyValue $value }
}

# --- Aimbot (ogolne) ---
$cfg.Aim.Enabled = $true
$cfg.Aim.AimType = 1                       # Hardware Aim (Makcu); Memory Aim = 0 + MemWriteMaster
$cfg.Aim.NearestBone = $false              # stala kosc zamiast flipowania z crosshair
$cfg.Aim.NearestBoneMask = 1               # tylko przy NearestBone=$true: bit glowy
$cfg.Aim.TargetBone = 2                    # Mostek najpierw; eskalacja po 3 trafieniach -> glowa
$cfg.Aim.DynamicBoneFallback = $false      # z Chest to no-op bez BVH; eskalacja i tak schodzi z zaslonietej glowy
$cfg.Aim.BoneEscalation = $true            # po 3 trafieniach w tulow reszta starcia -> glowa
$cfg.Aim.BoneEscalationHits = 3
$cfg.Aim.BoneEscalationWindowMs = 1800     # seria 3 trafien w 1,8 s; przerwa zeruje licznik
Set-CfgKey $cfg.Aim 'AvoidCover' $true     # zaslonieta kosc -> widoczna czesc (glowa pierwsza), powrot po odslonieciu
Set-CfgKey $cfg.Aim 'CoverPromoteDelayMs' 120
$cfg.Aim.BoneSwitchDelay = 250             # nieaktywne dla Bone 2/5; dziala przy Nearest/Auto
$cfg.Aim.TargetPriority = 0                # Crosshair FOV
$cfg.Aim.Smoothness = 12                   # response ~28 ms; 18 gubilo bliskie walki
$cfg.Aim.SmoothAlgorithm = 0               # EMA: najkrotsza droga, bez bocznego luku
$cfg.Aim.BezierBend = 0.35
$cfg.Aim.BezierSpeed = 1.0
$cfg.Aim.ABCurvesRenderer = $true          # 1 kHz tekstura pakietow (Makcu wyrabia)
$cfg.Aim.ABCurvesScale = 1.0               # dziala tylko przy SmoothAlgorithm=3
$cfg.Aim.ABCurvesSeed = 0                  # 0 = losowy seed na cel
$cfg.Aim.HardwareGain = 1.2                # kompensacja niskiej czulosci; 1.0-1.3 bezpieczne
$cfg.Aim.Fov = 24                          # ciasny stozek; @1080p/vfov60 to ~199 px promienia
$cfg.Aim.DynamicFov = $false
$cfg.Aim.AimBinding = 0xA4                 # LAlt
$cfg.Aim.SecondaryAimBinding = 0           # Off
$cfg.Aim.HeadOverrideBinding = 0x02        # RMB = wymus glowe
$cfg.Aim.MaxDistance = 200                 # Rob Run: dlugie strzaly rzadkie, 200 m odcina szum
$cfg.Aim.VisibleBonesOnly = $true          # animator/cull + BVH (AvoidCover); zasloniete kosci odpadaja
$cfg.Aim.ShowFov = $true                   # okrag = realny stozek z tej samej macierzy co ESP
$cfg.Aim.ShowDebug = $false                # HUD debug tylko na czas strojenia
$cfg.Aim.SkipKnocked = $true
$cfg.Aim.ExpIgnoreCivilian = $true         # solo: cywile to szum, policja/kryminalni targetowani
$cfg.Aim.ExpIgnoreTeammates = $true        # tylko czlonkowie party
$cfg.Aim.ExpIgnorePolice = $false
$cfg.Aim.ExpIgnoreCriminal = $false

# --- Tuning / humanizacja ---
$cfg.Aim.ReactionDelayMs = 120             # band 60-190 ms (sufit liczony od wartosci)
$cfg.Aim.ReactionSigmaMs = 28
$cfg.Aim.MaxAngularVelocity = 600          # cap deg/s; S3: sufit flickow ~600
$cfg.Aim.HandJitter = $true                # S4: szum zawsze, takze na stojaku
$cfg.Aim.HandJitterAmplitudePx = 0.8
$cfg.Aim.HumanizeOffsetCm = 0.45           # S5/S14: nigdy idealnie w punkt
$cfg.Aim.DeadzonePx = 0.7                  # UWAGA: tylko Memory Aim (hardware ma 0.5 px na sztywno)
$cfg.Aim.SoftEntry = $true                 # UWAGA: tylko Memory Aim
$cfg.Aim.Prediction = $true                # lead na strafing
$cfg.Aim.HardLock = $true                  # nie gub celu poza stozkiem
$cfg.Aim.TargetSwitchDelay = 150           # S13: dwell, ale krotszy niz 200 ms - sumuje sie z reaction delay
$cfg.Aim.KeepLockAfterVehicleExit = $true
$cfg.Aim.ResponseMs = 0                    # 0 = response z Smoothness

# --- Auto-fire (domyslnie OFF; MB5, zeby nie dublowac LAlt) ---
$cfg.Aim.TriggerEnabled = $false
$cfg.Aim.TriggerBinding = 0x06             # Mouse 5
$cfg.Aim.TriggerBone = 4                   # Any
$cfg.Aim.TriggerMinDelayMs = 25
$cfg.Aim.TriggerMaxDelayMs = 70
$cfg.Aim.TriggerVisibleOnly = $true
$cfg.Aim.TriggerMaxDistance = 200

# --- Czysty odczyt (secure) ---
$cfg.Aim.MemoryWrite = $false
$cfg.Aim.CursorFallback = $true
$cfg.Aim.NoRecoil = $false
$cfg.Aim.NoSpread = $false
$cfg.Aim.DynamicRecoilCompensation = $false
$cfg.Aim.HideCrosshair = $false

# --- Overlay / safety ---
# MemWriteMaster nie jest zapisywany w JSON (startuje OFF w kazdej sesji) - nie ustawiac.
$cfg.Overlay.PanicBinding = 0x7B           # F12
$cfg.Overlay.PanicMode = $false
$cfg.Overlay.WriteAuditLogCsv = $true

# --- Radar / Web Radar (telefon) ---
$cfg.Radar.WebRadarEnabled = $true
$cfg.Radar.WebRadarAllowLan = $true       # wymusza haslo (web-radar-access.json)
$cfg.Radar.WebRadarPort = 8888
Set-CfgKey $cfg.Radar 'BushMode' $true      # warstwa krzakow na radarze/mapie/web radarze

# --- Preflight ---
if ($cfg.Aim.AimType -eq 1) {
  if (-not $cfg.Aim.DeviceIndex) { "UWAGA: AimType=1 a DeviceIndex=0 - aim nic nie zrobi" }
  elseif (-not $cfg.Aim.ComPort -and -not $cfg.Aim.IpAddr) { "UWAGA: brak ComPort/IpAddr - urzadzenie nie wstanie" }
}
$running = Get-Process HK,VeoxDMA -ErrorAction SilentlyContinue
if ($running) { "UWAGA: aplikacja dziala (" + (($running.Name | Sort-Object -Unique) -join ',') + ") - wczytaj profil w GUI" }

# --- Backup + zapis ---
if (Test-Path $dst) { Copy-Item -LiteralPath $dst -Destination ($dst + '.bak') -Force }
$out = $cfg | ConvertTo-Json -Depth 20
[System.IO.File]::WriteAllText($dst, $out)
if (-not (Test-Path $dst)) { "BRAK po zapisie: $dst"; exit 1 }

# --- Weryfikacja prawdziwych kluczy ---
$c = Get-Content $dst -Raw | ConvertFrom-Json
"OK: $dst ($((Get-Item $dst).Length) bytes, backup: soloaim.json.bak)"
'AimType={0} Bone={1} Fallback={2} Pred={3} Jitter={4} Amp={5} React={6} Fov={7} Key=0x{8:X} Head=0x{9:X} Panic=0x{10:X} Esc={11}/{12}ms Cover={13}/{14}ms' -f `
  $c.Aim.AimType, $c.Aim.TargetBone, $c.Aim.DynamicBoneFallback, $c.Aim.Prediction, $c.Aim.HandJitter, `
  $c.Aim.HandJitterAmplitudePx, $c.Aim.ReactionDelayMs, $c.Aim.Fov, $c.Aim.AimBinding, `
  $c.Aim.HeadOverrideBinding, $c.Overlay.PanicBinding, $c.Aim.BoneEscalation, $c.Aim.BoneEscalationWindowMs, `
  $c.Aim.AvoidCover, $c.Aim.CoverPromoteDelayMs
'@.Trim()

$b64 = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($inner))
ssh -o BatchMode=yes -o ConnectTimeout=10 $RemoteHost "powershell -NoProfile -EncodedCommand $b64"
