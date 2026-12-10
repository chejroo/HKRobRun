# HK - ROB RUN

External DMA overlay and instrumentation suite for `ROB RUN.exe` (Unity IL2CPP x64).

## Requirements

- Windows 10/11 x64
- DMA hardware supported by MemProcFS (FTDI FT601 / FPGA)
- Visual Studio 2022 / 2026 with the **Desktop development with C++** workload (C++20, MSVC `v145` or `v143` toolset)
- Runtime libraries beside `HK.exe`:
  - `vmm.dll`
  - `leechcore.dll`
  - `FTD3XX.dll`
  - `OrbitResources.dll` (staged automatically by the build from `Lib/`)
  - `medius_capi.dll` (only if the Medius input transport is used)
  - `city_colliders.bvh` (for BVH line-of-sight checks)
  - `maps/` (radar minimap PNGs, staged automatically by the build)

Get `vmm.dll`, `leechcore.dll` and the other MemProcFS files from the
[MemProcFS releases](https://github.com/ufrisk/MemProcFS/releases). Get the
FTDI library from the
[FTD3XX package](https://ftdichip.com/wp-content/uploads/2024/01/FTD3XXLibrary_v1.3.0.9.zip)
(`FTD3XXLibrary/x64/DLL`).

## Build

Open `HK.sln` and build `Debug|x64` or `Release|x64`, or run `publish.ps1` to build and stage a drop-in folder:

```powershell
MSBuild HK.sln /p:Configuration=Release /p:Platform=x64 /m
```

If only MSVC `v143` is installed, override the toolset at build time:

```powershell
MSBuild HK.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /m
```

The output binary is `Build\<Configuration>\HK\HK.exe`.

## Run

1. Put `HK.exe` in a folder that also contains `vmm.dll`,
   `leechcore.dll`, `FTD3XX.dll`, `OrbitResources.dll`, `city_colliders.bvh`,
   and `maps/` (or use the folder produced by `publish.ps1 -NoZip`).
2. Start `ROB RUN.exe`.
3. Run `HK.exe`.

The overlay attaches to `ROB RUN.exe` automatically and retries while the game
is not running. If a required DLL is missing, it shows an error dialog instead
of failing silently.

## Controls

| Key | Action |
| --- | --- |
| `Insert` | Toggle the menu |
| `F10` | Toggle transparency |
| `End` | Exit |

## Notes

- All DMA reads run on dedicated worker threads (player/pose, world/inventory, and high-frequency camera). The render thread only draws the latest published snapshot so slow DMA passes never stall the overlay.
- Offsets are pinned to a specific game build. See [docs/ROBRUN_MEMORY.md](docs/ROBRUN_MEMORY.md) and `HK/SDK/RobRunSDK.h`.
- Memory-write features are gated behind the **MemWriteMaster** toggle and remain disabled by default.
- User profiles and web-radar settings are stored under `%LOCALAPPDATA%\HK\rr`.
