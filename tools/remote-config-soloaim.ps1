# Tworzy profil 'soloaim' z kopii default.json: wlaczony TYLKO aimbot + radar
# (minimapa, mapa, web radar z warstwa krzakow), reszta modulow wylaczona.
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
$cfg.Aim.SmoothAlgorithm = 3               # ABCurves: krzywa z generatora + 1 kHz pakiety HID
$cfg.Aim.BezierBend = 0.35                 # nieuzywane przy ABCurves (tylko Linear/Bezier)
$cfg.Aim.BezierSpeed = 1.1                 # "Curve Speed": 1.0 = 1:1, 1.3 = zwawiej, 0.25 = slodko
$cfg.Aim.ABCurvesRenderer = $true          # 1 kHz renderer pakietow; bez niego krzywa traci mikropauzy
$cfg.Aim.ABCurvesScale = 1.0               # "ABCurves Scale" 0.25-4.0: 1.0 na start, wyzej gdy flick za maly
$cfg.Aim.ABCurvesSeed = 0                  # 0 = losowy seed na cel (ta sama krzywa nie wraca)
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
$cfg.Radar.Enabled = $true                 # minimapa + mapa
$cfg.Radar.ShowMap = $true
$cfg.Radar.InGameMinimap = $true
$cfg.Radar.InGameFullMap = $true
$cfg.Radar.AutoMapSelect = $true
$cfg.Radar.RotateWithCamera = $true
$cfg.Radar.ShowPlayers = $true
$cfg.Radar.ShowPlayerNames = $true
$cfg.Radar.ShowPlayerDistances = $true
$cfg.Radar.ShowInGameMapPlayerHeading = $true
$cfg.Radar.InGameMapPlayers = $true
$cfg.Radar.Hide3DEspOnFullMap = $true
$cfg.Radar.WebRadarEnabled = $true
$cfg.Radar.WebRadarAllowLan = $true       # wymusza haslo (web-radar-access.json)
$cfg.Radar.WebRadarPort = 8888
Set-CfgKey $cfg.Radar 'BushMode' $true      # warstwa krzakow na radarze/mapie/web radarze

# Radar bez reszty zawartosci: przy wyloczonym world/loot ESP troby graczy maja
# zostac same, a krzaki rysuje wlasna warstwa BushMode (niezalezna od ShowLoot).
$cfg.Radar.ShowLoot = $false
$cfg.Radar.ShowLootNames = $false
$cfg.Radar.ShowValuables = $false
$cfg.Radar.ShowContainers = $false
$cfg.Radar.ShowDroppedBags = $false
$cfg.Radar.ShowVehicles = $false
$cfg.Radar.InGameMapCargo = $false
$cfg.Radar.InGameMapDroppedBags = $false
$cfg.Radar.InGameMapValuables = $false
$cfg.Radar.InGameMapVehicles = $false
$cfg.Radar.RoleCounters = $false
$cfg.Radar.RoleCountersOnMinimap = $false
$cfg.Radar.RoleCountersOnFullMap = $false
$cfg.Radar.RoleCountersOnWebRadar = $false

# --- Tylko aim + radar: wszystko inne OFF ---
# Profil ma dawac wylacznie aimbot i radar. ESP graczy, world ESP, loot, skin
# i skroty zapisu sa wylaczone, zeby ekran zostal czysty, a odczyt nie ciagnal
# danych z nieuzywanych modulow.
$cfg.Player.EspEnabled = $false
$cfg.Player.Skeleton = $false
$cfg.Player.SkeletonBoneVisCheck = $false
$cfg.Player.BoxEsp = $false
$cfg.Player.Chams = $false
$cfg.Player.ChamsOutline = $false
$cfg.Player.ChamsVisCheck = $false
$cfg.Player.HeadCircle = $false
$cfg.Player.HeadDot = $false
$cfg.Player.AimLines = $false
$cfg.Player.AimLinesCivilians = $false
$cfg.Player.AimLinesCriminals = $false
$cfg.Player.AimLinesPolice = $false
$cfg.Player.OffscreenArrows = $false
$cfg.Player.Snaplines = $false
$cfg.Player.SpectatorAlert = $false
$cfg.Player.StatusRing = $false
$cfg.Player.TeammateBox = $false
$cfg.Player.TeammateSkeleton = $false
$cfg.Player.VisCheck = $false
$cfg.Player.WallCheck = $false
$cfg.Player.WeaponEsp = $false
$cfg.Player.ShowWeaponSprite = $false
$cfg.Player.ShowBvh = $false
$cfg.Player.ExpMoneyHud = $false
$cfg.Player.LookingAlert = $false
$cfg.Player.CarCabinSolid = $true          # czesc modelu zaslon dla aimu, zostaje

$cfg.World.Enabled = $false
$cfg.World.Loot = $false
$cfg.World.LootNodes = $false
$cfg.World.CashLootNodes = $false
$cfg.World.Containers = $false
$cfg.World.Cargos = $false
$cfg.World.CargoBoxes = $false
$cfg.World.CargoBushes = $false
$cfg.World.CargoCash = $false
$cfg.World.CargoCrystals = $false
$cfg.World.CargoDrugs = $false
$cfg.World.CargoExchange = $false
$cfg.World.CargoGoods = $false
$cfg.World.LegacyCargo = $false
$cfg.World.LegacyContainers = $false
$cfg.World.LegacyLoot = $false
$cfg.World.LegacyValuables = $false
$cfg.World.DroppedBags = $false
$cfg.World.Vehicles = $false
$cfg.World.VehicleLoots = $false
$cfg.World.VehicleTrunks = $false
$cfg.World.Grenades = $false
$cfg.World.GrenadePrediction = $false
$cfg.World.HouseEsp = $false
$cfg.World.HouseAutoExport = $false
$cfg.World.StorageBoxes = $false
$cfg.World.Shelvings = $false
$cfg.World.CollectionTables = $false
$cfg.World.CryptoWorkbenches = $false
$cfg.World.DrugWorkbenches = $false
$cfg.World.MoneyWorkbenches = $false
$cfg.World.DefenseBlocks = $false
$cfg.World.FirstAidCabinets = $false
$cfg.World.FurnitureLoots = $false
$cfg.World.BuildingLoots = $false
$cfg.World.PlotLoots = $false
$cfg.World.PlotContainers = $false
$cfg.World.SafeDoors = $false
$cfg.World.PurpleKeyDoors = $false
$cfg.World.GoldKeyDoors = $false
$cfg.World.SecurityAlarms = $false
$cfg.World.SettlementCash = $false
$cfg.World.Weed = $false
$cfg.World.InstantLoot = $false
$cfg.World.InstantUnlock = $false
$cfg.World.ShowDistance = $false
$cfg.World.ShowEmpty = $false
$cfg.World.UnrevealedLootLabels = $false
$cfg.World.ShowShelfContents3D = $false
$cfg.World.ShowWorkbenchContents = $false
$cfg.World.ShowWorkbenchLabels = $false
$cfg.World.ShowGrowRoomPlantLevels = $false

$cfg.LootFilter.Enabled = $false           # filtr lootu nic nie robi bez world ESP
$cfg.LootFilter.FilterByMinPrice = $false
$cfg.LootFilter.FilterTakenLoot = $false
$cfg.LootFilter.HideEmpty = $false
$cfg.LootFilter.HighValuePulse = $false
$cfg.LootFilter.ShowOnMap = $false
$cfg.LootFilter.ShowOnMinimap = $false

$cfg.Skin.Enabled = $false
$cfg.Overlay.BattleMode = $false

# --- Preflight ---
if ($cfg.Aim.SmoothAlgorithm -eq 3) {
  $abcCandidates = @(
    (Join-Path $env:USERPROFILE 'OneDrive\Pulpit\HK\abcurves_continuous.bin'),
    (Join-Path (Get-Location).Path 'abcurves_continuous.bin')
  )
  if (-not ($abcCandidates | Where-Object { Test-Path $_ })) {
    "UWAGA: SmoothAlgorithm=3, a nie widze abcurves_continuous.bin obok aplikacji - planner zejdzie na Bezier"
  }
}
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
'AimType={0} Bone={1} Fallback={2} Pred={3} Jitter={4} Amp={5} React={6} Fov={7} Key=0x{8:X} Head=0x{9:X} Panic=0x{10:X} Esc={11}/{12}ms Cover={13}/{14}ms Smooth={15} ABC={16}x{17}/seed{18} renderer={19}' -f `
  $c.Aim.AimType, $c.Aim.TargetBone, $c.Aim.DynamicBoneFallback, $c.Aim.Prediction, $c.Aim.HandJitter, `
  $c.Aim.HandJitterAmplitudePx, $c.Aim.ReactionDelayMs, $c.Aim.Fov, $c.Aim.AimBinding, `
  $c.Aim.HeadOverrideBinding, $c.Overlay.PanicBinding, $c.Aim.BoneEscalation, $c.Aim.BoneEscalationWindowMs, `
  $c.Aim.AvoidCover, $c.Aim.CoverPromoteDelayMs, $c.Aim.SmoothAlgorithm, $c.Aim.ABCurvesScale, `
  $c.Aim.BezierSpeed, $c.Aim.ABCurvesSeed, $c.Aim.ABCurvesRenderer
'Tryb: aim={0} radar={1} bush={2} webradar={3} | playerEsp={4} worldEsp={5} lootFilter={6} skin={7}' -f `
  $c.Aim.Enabled, $c.Radar.Enabled, $c.Radar.BushMode, $c.Radar.WebRadarEnabled, `
  $c.Player.EspEnabled, $c.World.Enabled, $c.LootFilter.Enabled, $c.Skin.Enabled

$leaks = @()
if ($c.Player.EspEnabled) { $leaks += 'Player.EspEnabled' }
if ($c.Player.Skeleton -or $c.Player.BoxEsp -or $c.Player.Chams -or $c.Player.Snaplines) { $leaks += 'player esp detale' }
if ($c.World.Enabled -or $c.World.Loot -or $c.World.Containers) { $leaks += 'world esp' }
if ($c.LootFilter.Enabled) { $leaks += 'LootFilter.Enabled' }
if ($c.Skin.Enabled) { $leaks += 'Skin.Enabled' }
if (-not $c.Aim.Enabled) { $leaks += 'Aim wylaczony!' }
if (-not $c.Radar.Enabled) { $leaks += 'Radar wylaczony!' }
if ($leaks.Count) { "ROZJAZD: " + ($leaks -join ', ') } else { "SPOJNE: tylko aim + radar" }
'@.Trim()

$tmpName = 'soloaim-' + [guid]::NewGuid().ToString('n') + '.ps1'
$tmpLocal = Join-Path $env:TEMP $tmpName
$remoteUser = ($RemoteHost -split '@')[0]
$tmpRemote = 'C:/Users/' + $remoteUser + '/AppData/Local/Temp/' + $tmpName
Set-Content -LiteralPath $tmpLocal -Value $inner -Encoding UTF8

# Plik zamiast -EncodedCommand: payload przekracza limit dlugosci linii polecen.
scp -o BatchMode=yes -o ConnectTimeout=10 $tmpLocal ($RemoteHost + ':' + $tmpRemote)
if ($LASTEXITCODE -ne 0) { "scp nieudane ($LASTEXITCODE)"; exit 1 }
ssh -o BatchMode=yes -o ConnectTimeout=10 $RemoteHost ("powershell -NoProfile -ExecutionPolicy Bypass -File " + $tmpRemote)
ssh -o BatchMode=yes -o ConnectTimeout=10 $RemoteHost ("cmd /c del /q " + ($tmpRemote -replace '/', '\'))
Remove-Item -LiteralPath $tmpLocal -Force

