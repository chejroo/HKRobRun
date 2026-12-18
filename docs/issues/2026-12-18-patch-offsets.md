# 2026-12-18 patch offset check

**Status: dump-verified.** The report-only stage is closed. A HyperSDK dump of
the patched binary (upload `mxt3atnz-463396`, build `27506826`, metadata v39,
`exe_sha256` / `exe_size` identical to the installed `GameAssembly.dll`) was
pulled with `tools/sdk/fetch_dump.py` and every consumed constant was compared
by `tools/sdk/check_offsets.py`. Current state: `GONE=0 MOVED=0 AMBIGUOUS=0
NO-CLASS=0` for both the consumed and the `--all` scope.

The dump also *disproved* four report-derived values (`GameModel::GlobalModel`,
`GlobalModel::RealmInfoModel`, `ScreensUpdater::DisposeModels`, the removed
`CinemachineBrain` prev-camera slot) and showed `WorldEntitiesModel` as a full
re-declaration instead of a shift - all corrected below.

## Source

The patch report named the shape (Cinemachine 3.1, TypeInfo band move,
`_screensUpdater` insertion, `RegionUserBanModel`, `Nickname` -0x8,
`_plotKinematicObjectsControllerIds`) and is confirmed by the dump. Structural
points:

- Cinemachine was bumped to 3.1: `CinemachineBrain.m_CameraState` is now an
  inline struct at `+0x90` (was the `<CurrentCameraState>` property at `+0xB0`)
  and the struct layout follows the package (`Lens.FieldOfView` at `+0x00`,
  `Lens.Dutch` at `+0x10`, `RawPosition` at `+0x70`, `RawOrientation` at
  `+0x7C`, `PositionCorrection` at `+0xA0`, `OrientationCorrection` at
  `+0xAC`). Reading `+0xB0` would now read `PositionCorrection` bytes as a FOV.
- The whole IL2CPP TypeInfo table in `GameAssembly.dll` moved into the
  `0x74xxxxxx` range. `UnityPlayer.dll` is unchanged (Dec 2 build), so the GOM
  and reflector RVAs did not move.
- `Game.GameModel` `0xD8` -> `0xE0` with a new `_screensUpdater` at `0xD0`.
- `GameModel` gained `RegionUserBanModel`; everything declared from
  `StartGameModel` down shifted `+0x8`.
- `BattleCharacterPublicData.Nickname` `0x50` -> `0x48` (`MeleeAttackSurfaceHit`
  removed).
- `WorldEntitiesModel` gained `_plotKinematicObjectsControllerIds` / `Keys`;
  later dictionaries shifted `+0x10`.
- `RobberInventoryCostModel` lost `CharacterInventory` / `VehicleInventory` and
  split them into `CharacterInventoryCash` / `CharacterInventoryItems` and
  `VehicleInventoryCash` / `VehicleInventoryItems`.

## Applied

| Item | Old | New |
| --- | --- | --- |
| `Cinemachine::BrainCameraState` | `0xB0` (as FOV) | `0x90` + `CameraState` block |
| `Cinemachine::BrainActiveCameraPrev` | `0xA0` | gone in CM3, kept (unused) |
| `Game::GameModel` | `0xD8` | `0xE0` |
| `Game::ScreensUpdater` | - | `0xD0` (validated fast path) |
| `Game::BuiltInModel` / `PaymentsProcessor` | `0xD0` / `0xE0` | `0xD8` / `0xE8` (dump) |
| `GameModel::GlobalModel` | `0x38` | `0x30` (dump; the report's +0x8 was wrong) |
| `GlobalModel::RealmInfoModel` | `0x260` | `0x258` |
| `GlobalModel::EosGlobalModel` | `0x3A0` | `0x3A8` |
| `BattleCharacterPublicData::Nickname` | `0x50` | `0x48` |
| `BattleScreenContent::RevealViewDescriptions` | `0x540` | `0x548` |
| `BattleScreenContent::Scene` | `0x578` | `0x580` |
| `StartGameScreenUpdater::_battleUpdaters` | `0xB8` | `0xA0` |
| `ScreensUpdater::DisposeModels` | `0x20` | `0x30` (broke the loot preview) |
| `RobberInventoryCostModel` | 7 members, two aggregates | 5 members, cash/items split |
| all 30 `TypeInfo` entries | `0x81/0x82xxxxxx` | dump `0x74xxxxxx` |
| `WorldEntitiesModel` | 50 stale members | re-derived from the dump (`0x8F0`, e.g. `BarterTraders 0x460`, `SecurityAlarmBuildings 0x370`) |

`Inventory::ReadBag` now reads the five contiguous cost ints from
`CharacterEquip` and re-derives the removed container aggregates as
`cash + items`, so the bag value keeps its old meaning. `FindScreensUpdater`
tries the new `Game::_screensUpdater` field first and falls back to the
active-updater walk. `ReadMoneyRules` tries the renamed
`Models.References.EnvironmentPreset` class through the by-name resolver after
the stale TypeInfo slot fails.

## Closed

1. **PE fingerprint** - measured on 2026-12-18 with
   `tools/fingerprint/read_build_fingerprint.ps1 -GameDir "D:\GRY\Steam\steamapps\common\Rob Run"`:
   GameAssembly `0x6B25229D` / `0x081F1000`, SHA-256
   `4d66edc6f5ac561e3ed59f345a90b6daacd34bc3715090a60bbec31b1525f910`.
   `UnityPlayer.dll` is byte-identical to the Dec 2 build (`0x6AF4D650` /
   `0x02470000`). The pins are in `RobRunSDK.h` and `fetch_dump.py` re-checks
   them on every fetch, so a foreign dump cannot be applied silently.
2. **TypeInfo table** - all entries re-derived from the dump.
3. **`WorldEntitiesModel`** - re-derived in full from the dump (see above).
4. **Renames** - ~130 fields the patch renamed without changing shape are
   carried by the `ALIASES` table in `tools/sdk/check_offsets.py`, so the header
   keeps its stable names and the checker still proves the offsets.
5. **Kept without a dump successor** - native Unity layout
   (`UnityTransform`, `LocalTRS`, `Cinemachine`/`Fov` statics, view bones,
   `AimAssist`) and a handful of unconsumed wrappers; all annotated in the
   header and listed in `KEPT`.

## Still open

1. **`ClassTable::Slot`, `AccessorRva`, `ClassIndex`.** Still stale and marked
   as such. The dump has no loaded-class-table slot and no exported `il2cpp_*`
   API, so neither can be derived from it. All three are advisory: the slot
   self-heals through the AOB scan, the accessor block drives nothing, and a
   wrong TypeDef index fails the name check.
2. **Live smoke test on the patched build.** Not yet run: the DMA cable was not
   attached when this revision was built. `Build\Release\HK\HK.exe` starts,
   initialises, registers its hotkey and renders its first frame
   (`hk-diag.log`), which covers the fingerprint gate and window setup; attach,
   FOV, ESP depth and bag value still need one session with the game running.
3. **`UnityPlayer.dll`.** Unchanged, so the GOM / reflector RVAs stay at the
   Dec 2 values; no action.

## Removed by the patch (no local consumer)

`AnalyticsWindows`, `DevToDev.*`, `Options.DevToDevToken`, Cinemachine 2.x,
`Kefir.Common.ReactCore`, `MessagePackDLL`, `Mono.Data.Sqlite`,
`System.Transactions`, `Tripolygon.UModelerX.Runtime`, `ZstdNet`, the
`*SellItemMessage` classes, `MeleeAttackSurfaceHit` /
`MeleeAttackModel._surfaceHit`, `BattleSettingsDescriptions.TestSettlementShooter`,
`ContainerTypeDescriptions.Cashbox`, `BarterTraderDescriptions.City`,
`LocationEventCargoSpawnPointDescription.CargoDescriptionFunc` and the old
`RouletteBarter*` updaters. None of them are referenced by this tree; the local
`LocationStaticCargoDescriptionModel::CargoDescriptionFunc` is a different
class and stays at `0x30`.

## New types (not consumed yet)

`CharacterDamageZonesModel`, `DefenseModuleDamageZoneDescription`,
`CompoundWallDefenseModuleDamageZoneUpdater`, `RaidLockConfig`,
`RaidLockBuffUpdater`, `RegionUserBanModel`, `RegionUserBanCheckUpdater`,
`CharacterMeleeHitModel` / `MeleeHitResolver`,
`SelectedWeaponModel.FirstPersonOpticsScale`, `MixedPaymentDialogRules`,
`ItemSplitTooltip*`, `CheatUnlockAllSkinsMessage`. The GUPS obfuscator
attributes only cover the new assemblies; the class and field names this header
relies on are still readable.

## Follow-up: web radar reports IN MENU in-match

`WebRadarHtml.h` computes `inMatch` from `data.local.valid` alone, and that flag
is published from `localPosition.IsZero()` — so everything that breaks the
local-position read surfaces as "player is in the menu" with an empty location.

Re-verified against the same dump without a live session:

- `BattleEntitiesModel.<Player>` `0xD0` (`PlayerEntityModel`),
  `PlayerEntityModel.<Id>` `0x10` (base `EntityModel`) and
  `PlayerEntityModel.<ServerModel>` `0x20` (`BattleCharacterModel`) all match the
  dump — the hops themselves were never the problem.
- `BattleCharacterModel.<Transform>` `0x58` is typed **`ITransformModel`, not
  `CharacterTransformModel`**. Both shapes exist in the dump: the inline-float
  `CharacterTransformModel` (X `0x10`, Y `0x14`, Z `0x18`, Pitch `0x1C`, Yaw
  `0x20`, Roll `0x24`) and `TransformModel` with an `IPrimitiveData` wrapper per
  component (`_x` `0x10`, `_y` `0x18`, `_z` `0x20`, `_rx` `0x28`). The read now
  tries the wrapper form first and falls back to the inline block, both gated on
  a finite position.
- `BattleCharacterModel.<Data>` `0x40` is a `BattleCharacterData` composite
  (`<CommonData>` `0x20`, `<PrivateData>` `0x28`, `<PublicData>` `0x30`).
  `ReadCommonState` already dereferences `<CommonData>`; the local look-direction
  chain did not and read `PublicData` instead. Fixed to go through
  `BattleData::Common`.
- `Identified.<Id>` `0x10` confirms `BattleSettingsDescription::Id` (inherited) —
  the map label path is intact.

Also: `DLOG` is a no-op in Release, so the previous Release smoke left an empty
`hk-diag.log`. Attach stages (`Memory::Init` failures, `AttachGame` waits) and a
2 s `[LocalChain]` probe now go through `VeoxDiag`, which is what the next live
session has to be judged on.

