# Changelog

## 2026-12-18 (aim: crosshair circled the target)

Three defects in the hardware aim path, all of them plain to read in the code:

- **`Aim Deadzone` was dead weight.** `AimController` hardcoded
  `settings.deadzonePixels = 0.5f`, so the `DeadzonePx` value in the config (and
  its menu slider) never applied and the loop had no stop distance to settle in.
  It now honours `cfg.DeadzonePx` (0.3 px floor, 8 px ceiling, 0.5 px when the
  slider sits at its 0 default).
- **Serial devices were fed a 1 kHz stream.** `intervalMs` came from
  `cfg.ABCurvesRenderer ? 1 : 6` and `DeviceSession` woke every 1 ms, but the
  Makcu outbox coalesces movement (`MakcuQueue.h`, last command wins) while the
  planner books dropped steps as sent. The interval now has a 3 ms floor on
  Makcu / Kmbox USB and `abFastWake` is off for them.
- **The ABCurves renderer could emit more than the tick planned**, which flipped
  the error sign and closed an orbit. Output is clamped to 125 % of the planned
  step.

New `[Aim] dx= dy= tgt= bone= vp= dev= kind= dz= gain=` trace every 200 ms via
`VeoxDiag` makes the failure measurable in a release build instead of guessed.

## 2026-12-18 (radar "IN MENU" fix)

### Local-player chain and reachability of the failure
The web radar's IN MENU badge is driven purely by `local.valid`, which depends on
the local-position read, so a dead link there reads as "player is in the menu".
Two real defects were found and fixed without a live session:

- **`CommonModel` was read one hop too shallow.** `BattleCharacterModel::Data`
  is a `BattleCharacterData` *composite*: the character data hangs off
  `BattleData::Common` (`+0x20`), and only that `BattleCharacterCommonData`
  carries the `Role`/`Position`/`LookDirection`/`IsFiring`/… `IPrimitiveData`
  wrappers. The local chain read `Data + CommonModel::LookDirection`, i.e. the
  `PublicData` field, so the local look direction (and the aim yaw derived from
  it) was fed a `BattleCharacterPublicData` object.
- **`BattleCharacterModel::Transform` (`+0x58`) is typed `ITransformModel`**, so
  the instance can be either the inline-float `CharacterTransformModel`
  (X `0x10` … Roll `0x24`) or a `TransformModel` with one `IPrimitiveData`
  wrapper per component (`_x` `0x10`, `_rx` `0x28`, …). The read assumed the
  inline layout only. It now tries the wrapper form through the versioned
  primitive read first and falls back to the inline block, accepting the value
  only when the position comes out finite. Pitch/yaw are taken from the wrapper
  (`TransformModel::Rx`/`Ry`) in the wrapper case. Added
  `CharacterTransformModel::Pitch` and `TransformModel::Rx/Ry/Rz`.

### Diagnostics that survive Release
`DLOG` compiles to `((void)0)` outside `_DEBUG`, so a Release run of the overlay
wrote an almost empty `hk-diag.log` — an offline card was indistinguishable from
a reader bug. Now logged through `VeoxDiag` (throttled):

- `attach: DMA open failed (card missing, busy or driver not bound)` vs
  `attach: DMA ok, process <name> not running` vs
  `attach: waiting for process / DMA (Init failed; libraries <state>)` — one line
  per 15 s, so the attach stage is provable from the log.
- `[LocalChain] player=… id=… character=… transform=… ok=… pos=(…)` every 2 s:
  shows exactly which link of the local chain is dead.
- `Location: '<old>' -> '<new>'` now uses `VeoxDiag` as well.
- New `Memory::RuntimeReady()` reports whether `vmm.dll` / `leechcore.dll` /
  `FTD3XX.dll` are mapped.

## 2026-12-18 (dump-verified revision)

### Offsets now derived from a HyperSDK dump, not from the forum report
- **New tooling:** `tools/sdk/fetch_dump.py` pulls the dump parts of the patched build (upload `mxt3atnz`, build `27506826`) into a gitignored cache and refuses anything whose `exe_sha256` / `pe_timestamp` / `pe_size` / metadata version does not match the pins in `RobRunSDK.h`. `tools/sdk/check_offsets.py` compares header against dump and reports `OK`/`MOVED`/`GONE`, with `--apply`, `--suggest` and `--emit`; both scopes are at `GONE=0 MOVED=0`.
- **Four report values were wrong and are corrected:** `GameModel::GlobalModel` is `0x30` (report said `0x38`), `GlobalModel::RealmInfoModel` is `0x258`, `ScreensUpdater::DisposeModels` is `0x30` (`0x20` broke the loot preview), and `CinemachineBrain`'s old `+0xA0` prev-camera slot no longer exists in CM3 (kept as a fallback constant only).
- **`WorldEntitiesModel` re-derived in full:** the class was re-declared in declaration order (size `0x8F0`), the old `0x4xx` block does not map. All ~40 consumed collections are re-pinned from the dump (`Containers 0x20`, `Loots 0x38`, `BuildingCargos 0x100`, `BarterTraders 0x460`, `SecurityAlarmBuildings 0x370`, `LocationSecurityAlarms 0x7C0`), plus the new members (`DefenseBlockPrivateModels`, `WaterZones`, `LootableObjectGroups`, `CargoProductionWorkbenchResultCargoSlots`, …).
- **Whole `TypeInfo` table re-pinned** from the dump (`0x74xxxxxx` band), including `Game`, `BattleModel`, `BattleEntitiesUpdater`, `BattleCameraModel`, `BattleCharacterModel`, `CinemachineCore`. `ClassTable::Slot` and `AccessorRva` remain stale by design (advisory, self-healing) and are documented as such.
- **~130 renamed fields** (patch renames, identical shape) are carried by an explicit alias table so the header keeps its stable names: e.g. `BattleCharacterModel::NicknameModel` → `Nickname`, `BattleModel::CharacterSlotsModelLegacy` → `BattleCharacterSlotsModel`, `CommonModel` → `BattleCharacterCommonData`, `InventoryItemDescriptions`/`DescriptionModel<T>`/`Il2Cpp` wrappers realigned.
- **New types present in the dump** (not consumed yet, recorded for the Base Defense work): `DefenseModuleDamageZoneDescription`, `CompoundWallDefenseModuleDamageZoneUpdater`, `RaidLockConfig`, `RaidLockBuffUpdater`, `CharacterDamageZonesModel`.
- **Build:** Release green; `HK.exe` starts, initialsises, registers its hotkey and renders its first frame. Live smoke test (attach/FOV/ESP/bag) still needs one session with the DMA cable attached.

## 2026-12-18

### Offsets: Cinemachine 3.1 patch (reported, not yet measured)
- **Cinemachine 3.1 re-pin:** `CinemachineBrain.m_CameraState` is an inline `CameraState` at `+0x90` (was the property at `+0xB0`); `BrainFov` now reads `CameraState + 0x00` (`Lens.FieldOfView`) and the rest of the struct (`Dutch` `+0x10`, `RawPosition` `+0x70`, `RawOrientation` `+0x7C`, corrections `+0xA0`/`+0xAC`) is exposed as `rr::CameraState`. Reading the old `+0xB0` would have fed `PositionCorrection` into the projection as a FOV.
- **Root shift:** `Game.GameModel` `0xD8` -> `0xE0` with a new `_screensUpdater` at `0xD0` (`BuiltInModel`/`PaymentsProcessor` follow at `0xD8`/`0xE8`), `GameModel.GlobalModel` `0x30` -> `0x38` and `GlobalModel.EosGlobalModel` `0x3A0` -> `0x3A8` for the inserted `RegionUserBanModel`. `FindScreensUpdater` uses the new field as a validated fast path and keeps the active-updater walk as fallback.
- **Cost model split:** `RobberInventoryCostModel` lost its two container aggregates; `Inventory::ReadBag` reads the new five-int block from `CharacterEquip` and re-derives inventory/vehicle totals as `cash + items`, so the bag value keeps its meaning.
- **Other re-pins:** `BattleCharacterPublicData.Nickname` `0x50` -> `0x48`, `BattleScreenContent.RevealViewDescriptions` `0x540` -> `0x548` and `Scene` `0x578` -> `0x580`, `StartGameScreenUpdater._battleUpdaters` `0xB8` -> `0xA0`, `References.InventoryItemDescriptions` `0x658` -> `0x670`. `ReadMoneyRules` also accepts the renamed `Models.References.EnvironmentPreset` class.
- **TypeInfo:** the whole table moved into `0x74xxxxxx`; only `GameModel` (`0x74B1C68`) and `WorldEntitiesModel` (`0x74D4688`) are re-pinned. Every other slot, `ClassTable::Slot`, `ClassIndex` and `AccessorRva` are marked STALE - all of them are name-validated or self-healing, so they cost resolution speed only.
- **PE fingerprint measured (2026-12-18):** GameAssembly `0x6B25229D` / `0x081F1000`, SHA-256 `4d66edc6…25f910`; UnityPlayer is byte-identical to the Dec 2 build (`0x6AF4D650` / `0x02470000`). The pins are updated, so the pure-read gate no longer trips on build identity and the write path (memory aim, recoil assist) is usable again — with `MemWriteMaster` on.

### Aim: stable lock with several enemies in the cone
- **Fixed the aim thrashing between two neighbours (no shots landing):** three causes.

1. The cover-promotion timer was a single global slot keyed by entity, so evaluating target B overwrote target A's timer; with two enemies each tick reset the other's clock, neither ever reached `Cover Promote Delay` and both kept being rejected as "no eligible bone" — the lock bounced back and forth. The timers are now per entity (8-slot table, no allocation) and are cleared when the target clears cover or the lock drops.
2. Target scoring was a bare argmin over crosshair distance, so pixel-level jitter and the humanize offset were enough to swap the chosen target the instant `Target Switch Delay` expired. The engaged target now carries a score bonus (0.65, i.e. a newcomer must be 35 % better) before it takes the lock.
3. Every re-selection paid the full randomized hand-off delay (60-190 ms with `stopAiming`), so with a fast swap rate the crosshair was in a hold nearly all the time. A re-selection inside 700 ms of engagement now uses a third of the delay (floor 40 ms).

### Aim: ABCurves no longer orbits the target
- **Fixed the circling crosshair after the ABCurves default:** the planner keeps its own velocity while the residual error is refreshed from a frame-lagged observation, so the emitted step flew past the bone, the sign flipped and the next tick drove it back. Every emitter (device scheduler, cursor fallback, memory write path) now clamps the step per axis to what is still left to travel, and the device path drops the stream once the residual sits inside the deadzone.
- `ABCurvesScale` is documented as a sensitivity mapping, not a speed knob; the clamp keeps a mis-scaled value from turning into an orbit.
- The same snapshot was extracted into `github.com/chejroo/aimbotti` with documented invariants and a roadmap, so the aim path can be improved outside this repo.


- The `soloaim` profile (and the active `default`) now uses `SmoothAlgorithm=ABCurves` with the `ABCurves Packet Renderer` on (1 kHz HID bursts), `ABCurves Scale` 1.0, `Curve Speed` 1.1 and a random seed per target — the author's guide configuration, which produces natural mouse motion instead of a plain interpolation.
- The profile script warns when `abcurves_continuous.bin` is missing next to the application, since the planner then silently falls back to Bezier.
- `tools/remote-config-soloaim.ps1` ships its payload as a temp file over `scp`; the profile outgrew the command-line limit for `-EncodedCommand`.

## 2026-12-17

### Radar: Bush Mode
- New `Radar ▸ Bush Mode`: growable bushes get their own layer on the 2D radar, the desktop full map and the web radar, with a dedicated green, a `Mature Bush` tag plus ring for ready plants and a separate `Harvest Bag` label for dropped harvests. The layer ignores the container/loot toggles, the loot filter and the rarity sliders so a collecting route stays readable.
- `ClassifyCargo` was dead code, so every cargo object stayed `Kind::Cargo`. It is applied again on both cargo paths (world drops and static cargo) and now matches the lowercase item ids case-insensitively; bushes, crystals, drugs, cash, exchange, boxes and goods finally reach their own kind, colour and toggle. The six bush catalogue rows moved to `Kind::CargoBush`.

### Aim: cover-aware bone promotion
- New `Aim ▸ Avoid Cover` toggle (fixed-bone modes, off by default): an occluded target bone switches to the exposed anchor nearest the crosshair instead of shooting the bodywork, and returns as soon as it clears. Promotion is hysteretic (`Cover Promote Delay`, default 120 ms) and only when the BVH is active; the aim HUD prints the chosen bone and reason.
- New `RobRunReader::IsShotOccluded`: the same occlusion query traced from a lowered weapon line (0.22 m down, 0.35 m along the view) instead of the eye. A bone counts as shootable only when both rays are clear — the eye ray used to fly over a car door while the bullet bit the metal.
- Vehicle occlusion model fixed: hood and trunk sections are solid up to the roof plate, the roof plate spans the whole cabin bay, and the occupant exemption now requires the ray to have travelled inside the hull. A player standing next to a parked car no longer makes the car transparent.
- `DynamicBoneFallback` no longer forces the chest at low health when the head is the only shootable part; `Nearest Bone`, `Auto`, `Closest`, the aim-preview target and auto-fire visibility now use the same two-ray gate.
- `tools/remote-config-soloaim.ps1` ships `AvoidCover` + `VisibleBonesOnly` on and prints both in its verification line.
- The `soloaim` profile is now strictly aim-and-radar: player ESP, world ESP, the loot filter, the skin changer, grenade prediction and every instant/unlock shortcut are forced off, the radar keeps only players (names/distances) plus Bush Mode, and the script prints a cohesion check (`SPOJNE` / `ROZJAZD`) listing any module that would leak back on.

## 2026-12-12

### Radar bounds / web-radar projection
- **Fixed the local player arrow (and every other marker) drifting away from its real position on the 2D radar, the popout full map and the web radar:** the published world bounds could keep pointing at a previously played map. `LoadSelectedMap()` returned early when the requested image was already active (skipping `CalibrateBoundsForMap()`), `Init()` only calibrated with Auto Map Select enabled, and loading a profile replaced the saved bounds without reloading the image — so e.g. Settlement bounds were projected onto the Shooter City picture (~70 m offset on every marker). Bounds are now re-calibrated whenever a map is loaded *or re-selected*, on startup regardless of Auto Map Select, and a profile load re-applies the profile's own map (`Esp/Radar.cpp`, `UI/VeoxMenu.cpp`).
- Added `tools/bvh_bounds_overlay.py` (renders BVH collision edges on a map PNG using explicit bounds to verify calibration) and `tools/remote-webradar-state.ps1` (dumps live map/bounds/arrow position from the remote box).

### Web-radar access stability
- **Fixed the web-radar URL password rotating on every restart** (every shared link answered `401`): `Base64Decode()` passed `CRYPT_STRING_NOCRLF` to `CryptStringToBinaryA`, which is an *encoding* flag and makes the call fail with `ERROR_INVALID_DATA`, so the stored DPAPI blob always decoded to nothing and the loader generated fresh credentials on each start (`Esp/WebRadar.cpp`).
- The access record now also keeps a base64 `passwordPlain` fallback; a DPAPI blob that cannot be decrypted (e.g. the overlay was started from an SSH session, where the logon credential history holds no password) falls back to it and the SHA-256 comparison still rejects a tampered file. A missing blob is no longer fatal and is re-protected on the next start in a healthy session.
- `/r/<password>` without the trailing slash now authorizes and redirects instead of answering `401` (chat clients and manual pastes drop the slash).

## 2026-12-11

### Web Radar connection-churn fix (phone & desktop reliability)
- **Fixed random silent request drops (~20%):** Web Radar clients keyed client teardown by the raw `SOCKET` descriptor, so a finishing worker could `closesocket()` a descriptor Windows had already recycled for the next accepted connection — killing the fresh request instantly with an empty reply (browsers showed "site can't be reached" / `ERR_EMPTY_RESPONSE`). Connections are now tracked via a refcounted `ClientConn` ticket (`shared_ptr`) and teardown verifies map ownership before closing, so a stale worker can never close a recycled descriptor (`HK/Esp/WebRadar.cpp`).
- **No more blank replies on rejection:** credential failures now answer `401 Unauthorized`, worker spawn exhaustion answers `503`, and unexpected handler faults answer `500` instead of closing the socket without data. Rejects are logged to `hk-diag.log` (`[WebRadar] reject: invalid/expired web-radar credentials`) for easier phone-setup triage.
- Verified on the deployment box: hash-authenticated `/r/<password>/` redirects plus SSE/JSON routes now survive sustained 20–40 request churn from loopback and the LAN interface.

## 2026-12-02

### Visibility, Skeleton & Occlusion
- **Smooth per-bone visibility transitions:** Added temporal colour fading and feathered cover-edge split blending along partially occluded limbs in the player overlay renderer, keyed by stable bone-pair segment IDs (`Skeleton::BoneSegment::id`) so limb drop-outs or reorders never smear visibility across bones.
- **Improved bone visibility sampling:** Upgraded `SampleBoneVisibilityCached()` to 3-step binary edge refinement and added `visibleFraction` tracking per segment.
- **Accurate vehicle & smoke occlusion:**
  - Added live vehicle yaw extraction (`ReadVehicleYaw()`) across cars, helicopters, and generic vehicles with a per-class field cache reset cleanly on reattach.
  - Fixed world-to-local vehicle OBB yaw rotation sign in `CollisionBVH` and used conservative symmetric bounds when yaw is unavailable so angled vehicles do not cast phantom occlusion walls.
  - Restricted grenade smoke occlusion to settled smoke clouds (`isActiveSmoke`) rather than mid-flight or non-smoke grenades.
  - Added `BvhStatus::active` gating so targeting and auto-fire visibility checks only apply on maps matching the loaded BVH geometry, and respected ignored surfaces consistently across `IsOccluded()` and `IsCameraOccluded()`.
- **Higher rig stability & faster rebuilds:** Increased per-pass skeleton rebuild budget (`1 -> 3`), preserved intact skeletons during brief view-dictionary misses (with a 2.5 s timeout instead of blinking out), refined crown/head anchor heights, and tightened standing/crouch/vehicle fallback bone heights in `AimController`.

### Stability & Thread Safety
- **Eliminated worker data races:**
  - Converted `g_writeBlockedUntil` in `AimController` and `Memory::vHandle` in `Memory` to `std::atomic`.
  - Replaced the non-atomic concurrent struct copy on `g_nativeCamBuf` in `RobRunReader` with mutex-guarded camera snapshots.
  - Added `ConfigInstances::ConfigMutex` (`std::shared_mutex`) around config serialization and reload.
- **Full worker SEH fault coverage:** Exposed `VeoxInstallSeTranslator()` and installed it on all background threads (reader, world, camera, targeting, recoil, and web radar) so access violations log cleanly instead of terminating the process.
- **Deferred runtime DLL loading:** Moved `vmm.dll` / `leechcore.dll` / `FTD3XX.dll` loading out of static initialization into `Memory::LoadRuntime()` called from `WinMain` after console and crash handlers are active.
- **Reattach cache hygiene:** Moved vehicle rotation and grenade physics field caches to file-scope state cleared in `RobRunWorld::Init()`.
- **Persistent diagnostics log:** Kept `veox-diag.log` open on a cached handle with `fflush()` under `g_diagMutex` instead of reopening and closing the file on every log call.

### Performance & Web Radar
- **Zero-copy dynamic occluders:** Switched `g_dynOccluders` to `std::shared_ptr<const CollisionBVH::DynamicOccluders>`, removing per-ray mutex-locked `std::vector` heap copies from `IsOccluded()` and `IsCameraOccluded()`.
- **AABB-pruned BVH queries:** Replaced linear node and triangle scans in `CollisionBVH::CollectCoplanarSurface()` and Web Radar `/api/bvh` with AABB-pruned tree DFS (`CollisionBVH::QueryBox()`).
- **Non-blocking Web Radar HTTP & hardened auth:**
  - Moved HTTP request handling off the accept loop into bounded worker threads (`max 16`) so slow clients cannot stall other requests or SSE streams.
  - Added `HttpOnly; SameSite=Strict` `veox_sid` session cookies on `/r/<password>/` (redirecting to `/` to keep passwords out of the URL bar while retaining `/r/<password>/...` compatibility) and disabled wildcard `Access-Control-Allow-Origin: *` when password auth is enabled.

### Build, Storage & Packaging
- **Faster builds & smaller object files:**
  - Moved all config JSON serialization out of `Config/*.h` headers into `Config/ConfigSerialization.cpp` and removed the 932 KB `json.hpp` from `Pch.h` (reducing `.obj` sizes by 66–81%: `Backdrop.obj` 8.45 MB -> 1.62 MB, `ConfigFile.obj` 8.80 MB -> 2.00 MB, `FovChanger.obj` 8.98 MB -> 2.19 MB, `AimController.obj` 10.24 MB -> 3.45 MB).
  - Replaced the 3.87 MB `UI/font.h` header with embedded Win32 `RCDATA` TTF resources (`UI/VeoxFonts.rc` + `UI/fonts/*.ttf`, 639 KB compiled resource).
- **Clean compiler output:** Suppressed third-party `C4200` spam from `vmmdll.h` / `leechcore.h`, fixed Release `LOG(...)` macro expansion, and resolved format/narrowing warnings across `Memory.cpp`, `Vector.cpp`, and `RobRunReader.cpp`.
- **Standardized profile storage:** Moved user configs from `C:\VeoxDMA\RobRun` to `%LOCALAPPDATA%\VeoxDMA\RobRun` (matching Web Radar and history storage) with automatic one-time non-destructive copy of legacy `.json` profiles.
- **Project & repo cleanup:** Removed stale `Win32` solution/project configs, unified Debug/Release output name to `VeoxDMA.exe`, fixed `_CONSOLE` -> `_WINDOWS` define, updated `Instructions.md` and `.gitignore`, and removed ~162 MB of untracked release archives and stale logs from the repository root.
