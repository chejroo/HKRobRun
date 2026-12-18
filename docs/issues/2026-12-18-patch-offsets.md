# 2026-12-18 patch offset check

## Source

A public patch report (forum post) covered the 2026-12-18 `ROB RUN` build. The
report is the only input for this revision - no local dump, no running process,
no measured PE fingerprint. Everything below is therefore *reported*, not
verified, except where an offset matches the previous build unchanged.

Key structural points:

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
| `Game::GameModel` | `0xD8` | `0xE0` |
| `Game::ScreensUpdater` | - | `0xD0` (validated fast path) |
| `Game::BuiltInModel` / `PaymentsProcessor` | `0xD0` / `0xE0` | `0xD8` / `0xE8` (shifted, inferred) |
| `GameModel::GlobalModel` | `0x30` | `0x38` |
| `GlobalModel::EosGlobalModel` | `0x3A0` | `0x3A8` |
| `BattleCharacterPublicData::Nickname` | `0x50` | `0x48` |
| `BattleScreenContent::RevealViewDescriptions` | `0x540` | `0x548` |
| `BattleScreenContent::Scene` | `0x578` | `0x580` |
| `StartGameScreenUpdater::_battleUpdaters` | `0xB8` | `0xA0` |
| `InventoryItemDescriptions::ReferencesItemEnum` | `0x658` | `0x670` |
| `RobberInventoryCostModel` | 7 members, two aggregates | 5 members, cash/items split |
| `TypeInfo::GameModel` | `0x81D55D0` | `0x74B1C68` |
| `TypeInfo::WorldEntitiesModel` | `0x822A7D8` | `0x74D4688` |
| `WorldEntitiesModel::RouletteModels` / `SecurityAlarmBuildings` | - | `0x488` / `0x7F8` |

`Inventory::ReadBag` now reads the five contiguous cost ints from
`CharacterEquip` and re-derives the removed container aggregates as
`cash + items`, so the bag value keeps its old meaning. `FindScreensUpdater`
tries the new `Game::_screensUpdater` field first and falls back to the
active-updater walk. `ReadMoneyRules` tries the renamed
`Models.References.EnvironmentPreset` class through the by-name resolver after
the stale TypeInfo slot fails.

## Still open

1. **~~PE fingerprint~~ — done.** Measured on 2026-12-18 with
   `tools/fingerprint/read_build_fingerprint.ps1 -GameDir "D:\GRY\Steam\steamapps\common\Rob Run"`:
   GameAssembly `0x6B25229D` / `0x081F1000`, SHA-256
   `4d66edc6f5ac561e3ed59f345a90b6daacd34bc3715090a60bbec31b1525f910`.
   `UnityPlayer.dll` is byte-identical to the Dec 2 build (`0x6AF4D650` /
   `0x02470000`), which confirms the report. The pins are in `RobRunSDK.h` and
   the pure-read gate no longer trips on build identity.
2. **TypeInfo table.** Only the two reported entries were re-pinned. Every other
   `TypeInfo` constant is stale and still points into the old `0x82xxxxxx` band.
   All consumers validate by class name and fall back to `FindClassByName` /
   the AOB class-table scan, so this degrades resolution instead of breaking
   it - but it should be refreshed from one `script.json` pass.
3. **`WorldEntitiesModel` ordering.** The report's `_barterTraders` /
   `_rouletteModels` sit *before* `containers` (`0x460`/`0x488`), while this
   header's `BarterTraders` is at `0x8A8` - the two numberings do not line up.
   The additions were therefore pinned from the report verbatim and the existing
   tail (none of it consumed) was left as-is pending a fresh dump. Consumed
   entries (`SecurityAlarms` `0x5E0`, `LocationSecurityAlarms` `0x7B0`) are
   below the insertion point and were not touched.
4. **`ClassTable::Slot`, `AccessorRva`, `ClassIndex`.** Marked stale in the
   header. The class-table slot self-heals through the signature scan, the
   accessor block is advisory only, and a wrong TypeDef index fails the name
   check - none of them can mis-identify a class.
5. **`UnityPlayer.dll`.** Unchanged per the report, so the GOM / reflector RVAs
   are still the Dec 2 values; no action.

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
