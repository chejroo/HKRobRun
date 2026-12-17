HK - external DMA overlay for ROB RUN.



# HK - RobRun

High-performance, multi-threaded external DMA instrumentation suite for `ROB RUN.exe` (Unity IL2CPP x64).

---

## Architecture Overview

HK employs a decoupled, multi-worker threading pipeline designed to eliminate hardware transfer latency from rendering and aim calculation paths:

```
┌────────────────────────────────────────────────────────┐
│                   Target Process (DMA)                 │
└───────┬────────────────────────┬───────────────────────┘
        │                        │               │
        ▼                        ▼               ▼
┌──────────────────┐  ┌──────────────────┐  ┌──────────────────┐
│  g_workerThread  │  │g_worldWorkerThread│  │g_aimWorkerThread │
│ (Player / Poses) │  │(World/Inventory) │  │(Targeting/Recoil)│
│  Rate: 50–60 Hz  │  │   Rate: 2–5 Hz   │  │  Rate: 250–1k Hz │
└────────┬─────────┘  └────────┬─────────┘  └────────┬─────────┘
         │                     │                     │
         └──────────┬──────────┘                     │
                    ▼                                │
      ┌───────────────────────────┐                  │
      │ Lock-Free Snapshot Buffer │                  │
      │ (std::shared_ptr<const>)  │                  │
      └─────────────┬─────────────┘                  │
                    │                                │
                    ▼                                ▼
      ┌───────────────────────────┐    ┌───────────────────────────┐
      │  D3D11 / ImGui Overlay    │    │ Memory / KMBox Controller │
      │   Frame Rate: 144+ FPS    │    │  Microsecond Precision    │
      └───────────────────────────┘    └───────────────────────────┘
```

1. **Player Pose Worker (`g_workerThread`, 50–60 Hz)**:
   - Resolves live `BattleEntitiesModel` entries and extracts bone hierarchies via native `TransformHierarchy` arrays.
   - Scatter-reads character positions and full skeletal matrix buffers in unified hardware transactions.
   - Publishes immutable `Snapshot` instances to eliminate read contention.
   - Adaptive smoothing bypass for moving entities eliminates trailing skeleton lag while preserving jitter suppression on stationary models.

2. **World & Inventory Worker (`g_worldWorkerThread`, 2–5 Hz)**:
   - Traverses complex IL2CPP dictionaries across `WorldEntitiesModel` (loot, containers, workbenches, vehicles, alarms) and local inventory slots asynchronously.
   - Decoupled from player tracking to prevent heavy dictionary scans from causing frame-time spikes.

3. **High-Frequency Aim Worker (`g_aimWorkerThread`, 250–1k Hz)**:
   - Dedicated 1 ms processing loop with 4 ms aim ticks executing hardware camera synchronization, target tracking, and dynamic recoil/spread compensation.
   - Instant interaction module for zero-delay container looting and item usage.

4. **Overlay Render Thread (144+ FPS)**:
   - Pure GPU projection consuming published snapshots. Zero DMA transactions occur on the render thread.

---

## Key Features

### 1. Player ESP & Skeletal Projection
- **Native Hierarchy Extraction**: Navigates Unity `TransformHierarchy` arrays to dynamically construct 3D bone links rather than assuming fixed joint counts.
- **Occlusion-Aware Color Cues**: Vis-checked bone segments dynamically switch between visible and occluded colors via real-time BVH raycasting.
- **Dynamic Bounding Boxes**: Tight AABB corner boxes calculated from projected bone extents with fallback to character root bounds.
- **Per-Bone Visibility Control**: Toggle individual bone groups (head, spine, arms, legs) on or off for a cleaner ESP display.
- **Configurable Role Colors**: Assign distinct colors to each player role (Robber, Criminal, Cop, SWAT, Hostage, etc.) for instant visual identification.
- **Player Name Resolution**: Dual-path nickname reader — reads from character slot data with automatic fallback to replicated `BattleCharacterModel` primitives when server-side names are not populated on slots.
- **Comprehensive Vitals & State Indicators**:
  - Armor presence and numerical durability values.
  - Stamina meter percentages.
  - Active animation flags: firing, sprinting, crouching, reloading (with descriptive phase text), knocked down, knocked out, surrendered, and handcuffed.
  - Target orientation indicator ("Looking at you" warning).
  - Spectator / observer count alerts with on-screen notification banners.
- **Weapon Icons**: Procedurally rendered weapon silhouettes and active loadout names.

### 2. World ESP & Table Traversal
- **Money Workbenches**: Full two-level description resolution with real-time extraction of clean cash, dirty cash, and combined total stack values.
- **Collection Tables**: Deep reward model inspection displaying collectable cash sums.
- **Containers & Safe Doors**: Containers with live empty vs. loot status indicators, safe doors, storage boxes, shelvings, and plot containers.
- **Cash & Valuables**: Settlement cash points, cash loot nodes, crypto workbenches, and loose currency.
- **Loot Nodes**: Searchable loot containers throughout the map.
- **Vehicles & Heavy Equipment**: Cars, helicopters, vehicle loot, and vehicle trunks.
- **Security & Medical**: Security alarms, location alarms, and first aid cabinets.
- **Points of Interest & Cargo**: Dropped loot bags, cargo drops, and map markers.
- **Instant Looting**: Background write acceleration that instantly completes `ProlongedInteractionDialog` progress and collapses `DelayedUseAction` interaction delays.

### 3. BVH Hardware-Accelerated Line-of-Sight
- **Surface Area Heuristic (SAH) BVH**: Loads binary bounding volume hierarchies (`city_colliders.bvh`) containing tens of thousands of scene triangles.
- **Depth-Optimized DFS Traversal**: 128-node stack traversal supporting deep collider hierarchies without heap allocations.
- **Near-Plane Lens Clipping Rejection**: Near-plane guard prevents camera lens grazing from triggering false-positive whole-screen occlusion.
- **Per-Bone Verification**: Target validation checks head, neck, chest, and pelvis individually before dropping targets behind cover.

### 4. Targeting & Recoil Compensation
- **Memory & Hardware Aim Support**: Direct memory angle manipulation or hardware cursor emulation via KMBox (B+ Pro / Net).
- **Dynamic Recoil & Spread Neutralization**: Continuously writes recoil pitch/yaw offsets to zero in sync with weapon firing cycles.
- **Auto Full-Body Bone Selection**: Automatically cascades through all candidate target bones when upper bones become occluded, with configurable bone priority.
- **Party Member Filtering**: Resolves player account public IDs and party models to exempt teammates from targeting regardless of in-game role assignments.
- **Ignore Teammates Toggle**: Reliable party membership detection that correctly filters out party members from aim targeting.

### 5. Radar, Web Radar & UI
- **Multi-Map Radar**: Top-down radar supporting 6 calibrated map layouts (Looty Bay, Hangar, Lenny's Motel, Prison, Settlement, Settlement 2) with auto-scaling and orientation alignment.
- **Web Radar**: Browser-accessible live radar with authentication, served over a local web server for second-screen or mobile viewing. LAN access (`Web Radar Allow LAN`) binds `0.0.0.0` and forces the URL password. The `192.168.x.x` link only works inside the same network, and `localhost` only on the machine running the overlay — for a viewer on the internet forward TCP 8888 to the DMA PC (public IP required, CGNAT blocks it) or use a tunnel/VPN such as Tailscale or Cloudflare Tunnel. `tools/remote-webradar-link.ps1` prints the password link with the detected LAN address; the app always shows `localhost`, so swap the host by hand for remote viewers. The URL password is persisted (SHA-256 hash + DPAPI blob + base64 fallback) and survives restarts, and `/r/<password>` works with or without the trailing slash.
- **Bush Mode**: Dedicated radar/map layer for the growable herb bushes. `Radar ▸ Bush Mode` draws every bush (dashboard and web radar) regardless of the loot/container toggles, the item filter or the rarity limits, tags the ready ones `Mature Bush` with a ring, and labels dropped harvest bags separately, so a collecting run can be routed in one look.
- **Modular JSON Configs**: Independent serialization and hot-reloading for Player, World, Aim, Radar, Overlay, Loot Filter, and Skin settings.
- **DirectX 11 ImGui Interface**: Clean, dark-themed menu with customizable hotkeys, color pickers, and live performance metrics.
- **Loot Filter System**: Categorized loot filtering with per-item toggle support and icon sprites.

### 6. Hardening & Reliability
- **Thread-Safe Debug Info**: RAII-based debug info publishing prevents torn reads across threads.
- **Atomic Camera Cache**: Fresh camera reads for angle solving avoid stale data from render snapshots.
- **Config Path Traversal Guard**: Sanitized config file names prevent directory traversal attacks.
- **Atomic Config Saves**: Write-tmp-then-rename pattern prevents config corruption on crash.
- **Windowed Signature Scanning**: Chunked memory scans with bounded read windows prevent oversized allocations.
- **Session Generation Tracking**: Monotonic counter detects root object changes and triggers clean re-initialization.
- **Map Transition Safety**: Try/catch wrapping on worker threads prevents crashes during scene transitions.

---

## Directory Structure

```
HK/
├── Aim/                 # Targeting engine, recoil compensation, KMBox drivers
├── Config/              # Configuration schemas (Aim, Player, Radar, World, Overlay, LootFilter, Skin)
├── Esp/                 # D3D11 visual renderers (PlayerEsp, WorldEsp, Radar, WebRadar, WeaponSprites)
├── ImGUI/               # ImGui backend and rendering primitives
├── Include/             # LeechCore, VMMDLL, and FPGA headers
├── Input/               # KMBox B+ Pro, KMBox Net, and AB Curves hardware interfaces
├── Lib/                 # Precompiled FPGA / LeechCore / VMM libraries
├── Memory/              # Core DMA engine, physical memory scatter/gather APIs
├── Misc/                # Math utilities, Vector2, Vector3, Matrix4x4, diagnostics
├── Overlay/             # Win32 transparent click-through window, D3D11 swapchain
├── SDK/                 # ROB RUN IL2CPP schemas, camera matrices, BVH collision, readers
│   ├── CollisionBVH.h       # SAH BVH tree parser & ray-triangle intersection
│   ├── Il2Cpp.h             # IL2CPP runtime type & metadata traversal
│   ├── RobRunCamera.h/cpp   # View-projection construction & FOV math
│   ├── RobRunMemory.h/cpp   # DMA read/write primitives & dictionary parsers
│   ├── RobRunReader.h/cpp   # Master worker thread, snapshot publisher, camera sync
│   ├── RobRunSDK.h          # Verified IL2CPP class offsets & struct definitions
│   ├── WorldEntities.h/cpp  # World loot, table traversal, container parsing
│   ├── KillHistory.cpp      # Kill feed tracking
│   ├── Inventory.cpp        # Inventory slot reading
│   └── SkeletonExtractor.h/cpp # Bone hierarchy extraction & pose smoothing
└── UI/                  # VeoxMenu interactive settings interface, embedded fonts
OrbitResources/         # Resource-only DLL carrying the loot filter icon set
tools/
└── loot/               # Loot catalog and icon generators (see tools/loot/README.md)
```

---

## Build Instructions

### Prerequisites
- Windows 10 / 11 (x64)
- Visual Studio 2022 or 2025 (Community, Professional, or Enterprise)
- C++20 Standard Support (`/std:c++20`)
- MSVC v143 or v145 Platform Toolset

### Building via Visual Studio / MSBuild
Run from the Developer Command Prompt:

```powershell
# Build Release x64 with MSVC v145 toolset
MSBuild.exe HK.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /m
```

The compiled binary will be placed in:
`Build/Release/HK/HK.exe`

### Runtime Dependencies
Ensure the following files reside in the working directory next to `HK.exe`:
- `vmm.dll` & `leechcore.dll` (PCILeech DMA libraries)
- `FTD3XX.dll` (FTDI SuperSpeed USB driver)
- `OrbitResources.dll` (Loot filter icons, committed in `Lib/`; the build copies it next to the exe. To regenerate it see [Updating OrbitResources.dll](tools/loot/README.md#updating-orbitresourcesdll))
- `city_colliders.bvh` (Map collider geometry for line-of-sight verification)
- `maps/` (Radar minimap textures: `looty_bay.png`, `hangar.png`, etc.)

### Capture an ESP stall

Close any running instance and launch the Release x64 build from its runtime directory in PowerShell.

```powershell
$env:VEOX_PERF = '1'
$env:VEOX_PERF_TRACE = '1'
try {
    Start-Process -FilePath .\HK.exe -WorkingDirectory (Get-Location).Path
} finally {
    Remove-Item Env:VEOX_PERF, Env:VEOX_PERF_TRACE
}
```

Each launch warms up for 15 seconds and records one 60-second window. Keep the overlay open until
`[PerfCapture] end` appears in `veox-diag.log` beside the executable. Note the game map,
roughly how long after launch the pause happened, and whether player markers, world labels,
or the whole overlay paused. For a smooth comparison, use the same build, map, frame cap,
and ESP settings. The profiler is off by default.

From the repository, analyze the captured log with PowerShell.

```powershell
$report = .\tools\perf\Analyze-PerfTrace.ps1 -Path 'C:\path\to\veox-diag.log' -Stream player
$report | Select-Object File, Capture, Stream, Gaps, DroppedEvents, WatchdogRefreshes
$report.Metrics | Format-Table
$report.LongestGaps | Format-Table
$report.Overlaps | Select-Object -First 10 | Format-Table
$report.Context | Format-Table
```

The analyzer supports `player`, `camera`, `world`, and `overlay` streams. It reports
elapsed time from capture start, renderer frame cap and present mode, and changes in the projection source.
It warns when a capture is incomplete or dropped events. World updates normally run less frequently.
Their timeline shows gaps of at least one second, while the summary measures all intervals.

If sharing a capture, extract the timing lines to a separate file.

```powershell
Select-String -LiteralPath .\veox-diag.log -Pattern '\[PerfCapture\]|\[PerfTrace\]' |
    ForEach-Object { $_.Line } | Set-Content .\veox-perf-share.log
```

---

## Reference Documentation
- [docs/ROBRUN_MEMORY.md](docs/ROBRUN_MEMORY.md): In-depth memory offset map, IL2CPP object layouts, and class inspection records.
- [docs/AIM.md](docs/AIM.md): Target prioritization math, coordinate projection, and recoil compensation internals.
- [docs/PROJECTION_LATENCY.md](docs/PROJECTION_LATENCY.md): Comprehensive projection timing, latency budget, and synchronization analysis.

---

## Credits
- [PCILeech](https://github.com/ufrisk/pcileech)
- [MemProcFS](https://github.com/ufrisk/MemProcFS)
- [IL2CPP Dumper](https://github.com/Perfare/Il2CppDumper)
- [ImGui](https://github.com/ocornut/imgui)
