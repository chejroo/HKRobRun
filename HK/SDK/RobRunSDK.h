#pragma once
#include <cstdint>

// ============================================================
// ROB RUN - installed build observed 2026-12-04 (Steam build 27148287),
// re-derived 2026-12-18 from a HyperSDK dump of build 27506826 (Cinemachine 3.1).
//
// Canonical memory reference for the supported build. Every offset in this
// header is tied to the PE fingerprint below. If the game updates, re-verify
// the fingerprint first, then run tools/sdk/fetch_dump.py + check_offsets.py
// against a dump of the new binary (see tools/sdk/README.md).
//
// Sections marked "live" were read successfully from the running build.
// Sections marked "metadata" are declaration-derived and are only used behind
// defensive validation (pointer/class/field checks and finite-value checks).
//
// Members the dump still lists are pinned to the dump. Members it no longer
// lists but that stay in the header are either renamed (identical shape, see
// the alias table in tools/sdk/check_offsets.py) or marked "kept" - mostly
// native Unity layout the dump does not describe. `check_offsets.py` must
// report GONE=0 / MOVED=0 before a release.
// ============================================================

namespace rr {

// Build identification for the 2026-12-18 game patch. That patch moved
// Cinemachine to 3.1 (CameraState moved into CinemachineBrain+0x90) and shifted
// the whole IL2CPP TypeInfo table into the 0x74xxxxxx range. The TypeInfo block
// below was re-derived from the 27506826 dump; ClassTable::Slot and the
// AccessorRva block are still stale by design (both are advisory only, every
// consumer validates by name and falls back to a scan).
inline constexpr const char* kBuild = "2026-12-18 (post-patch, Cinemachine 3.1, dump-verified, ClassTable/AccessorRva stale)";
inline constexpr std::uint32_t kPeTimestamp = 0x6B25229Du;         // measured 2026-12-18
inline constexpr std::uint32_t kPeSizeOfImage = 0x081F1000u;       // measured 2026-12-18
inline constexpr const char* kGameAssemblySha256 =
    "4d66edc6f5ac561e3ed59f345a90b6daacd34bc3715090a60bbec31b1525f910"; // measured 2026-12-18
inline constexpr std::uint32_t kUnityPlayerPeTimestamp = 0x6AF4D650u;   // unchanged (UnityPlayer not patched)
inline constexpr std::uint32_t kUnityPlayerPeSizeOfImage = 0x02470000u; // unchanged (UnityPlayer not patched)
inline constexpr const wchar_t* kProcess = L"ROB RUN.exe";
inline constexpr const wchar_t* kModule = L"GameAssembly.dll";
inline constexpr const wchar_t* kUnityModule = L"UnityPlayer.dll";

// ------------------------------------------------------------------
// Module-relative metadata slots
// ------------------------------------------------------------------
namespace ClassTable {
// STALE since 2026-12-18: GameAssembly RVAs shifted with the patch. The
// resolver validates this candidate and scans the accessor signature when it
// no longer yields a printable class table, so a stale value only costs one
// scan per session.
inline constexpr std::uintptr_t Slot = 0x86BAEE0;
// Not consumed by the overlay. Retained from the previous build and not
// re-verified; the resolver above is the only metadata slot in use.
inline constexpr std::uintptr_t MetadataHeaderSlot = 0x8625550;
}

// Loaded class indices are capture-specific. They are useful as a fast path,
// but every resolved pointer must still be validated by class identity.
// STALE since 2026-12-18 (TypeDef indices move with every insertion into the
// metadata); a wrong index fails the name validation and drops to the by-name
// resolver, it does not mis-identify a class.
namespace ClassIndex {
inline constexpr int BattleCharacterModel       = 4321;
inline constexpr int CharacterTransformModel    = 3437;
inline constexpr int BattleEntitiesModel        = 5520;
inline constexpr int BattleEntitiesUpdater      = 5527;
inline constexpr int BattleModel                = 5530;
inline constexpr int BattleCameraModel          = 7894;
inline constexpr int PlayerEntityModel           = 8698;
inline constexpr int BattleCharacterEntityModel = 9043;
inline constexpr int GameGame                   = 29416;
inline constexpr int GameGameModel              = 29417;
inline constexpr int CinemachineBrain           = 29602;
inline constexpr int CinemachineCore            = 29699;
}

// ------------------------------------------------------------------
// Il2Cpp object / class / field metadata (live verified)
// ------------------------------------------------------------------
namespace Object {
inline constexpr std::uintptr_t klass         = 0x00; // Il2CppClass*
inline constexpr std::uintptr_t monitor       = 0x08;
inline constexpr std::uintptr_t m_CachedPtr   = 0x10; // UnityEngine.Object -> native
}

namespace Klass {
inline constexpr std::uintptr_t name_ptr      = 0x10; // char*
inline constexpr std::uintptr_t namespace_ptr = 0x18; // char*
inline constexpr std::uintptr_t parent        = 0x58; // Il2CppClass*
inline constexpr std::uintptr_t fields        = 0x80; // FieldInfo*
inline constexpr std::uintptr_t static_fields = 0xB8;
inline constexpr std::uintptr_t instance_size = 0xF8; // uint32
inline constexpr std::uintptr_t flags         = 0x118; // uint32
inline constexpr std::uintptr_t field_count   = 0x124; // uint16
}

namespace FieldInfo {
inline constexpr std::uintptr_t stride         = 0x20;
inline constexpr std::uintptr_t name           = 0x00; // char*
inline constexpr std::uintptr_t type           = 0x08; // Il2CppType*
inline constexpr std::uintptr_t parent         = 0x10; // Il2CppClass*
inline constexpr std::uintptr_t offset         = 0x18; // int32
}

namespace Il2CppType {
inline constexpr std::uintptr_t code = 0x0A; // type-code byte
inline constexpr std::uint8_t CodeBoolean        = 0x02;
inline constexpr std::uint8_t CodeInt32          = 0x08;
inline constexpr std::uint8_t CodeUInt32         = 0x09;
inline constexpr std::uint8_t CodeInt64          = 0x0A;
inline constexpr std::uint8_t CodeUInt64         = 0x0B;
inline constexpr std::uint8_t CodeSingle         = 0x0C;
inline constexpr std::uint8_t CodeValueType      = 0x11;
inline constexpr std::uint8_t CodeClass          = 0x12;
inline constexpr std::uint8_t CodeGenericInstance = 0x15;
inline constexpr std::uint8_t CodeObject         = 0x1C;
}

// ------------------------------------------------------------------
// Managed collections (live verified)
// ------------------------------------------------------------------
namespace Il2CppString {
inline constexpr std::uintptr_t length = 0x10; // int32 UTF-16 code units
inline constexpr std::uintptr_t chars  = 0x14; // UTF-16 data, not a char*
}

namespace Array {
inline constexpr std::uintptr_t max_length = 0x18; // uint64 length
inline constexpr std::uintptr_t vector     = 0x20; // element data
inline constexpr std::uintptr_t stride     = 0x08; // reference array stride
}

namespace List {
inline constexpr std::uintptr_t items = 0x10; // backing array pointer
inline constexpr std::uintptr_t count = 0x18; // int32 count
}

namespace Dict {
inline constexpr std::uintptr_t entries    = 0x18; // entries array pointer
inline constexpr std::uintptr_t count      = 0x20; // int32 count incl. removed
inline constexpr std::uintptr_t freeList   = 0x24;
inline constexpr std::uintptr_t freeCount  = 0x28;
inline constexpr std::uintptr_t version    = 0x2C;

// Dictionary<int, reference>: hash, next, key, pad, value.
inline constexpr std::uintptr_t entry_stride = 0x18;
inline constexpr std::uintptr_t entry_hash   = 0x00;
inline constexpr std::uintptr_t entry_next   = 0x04;
inline constexpr std::uintptr_t entry_key    = 0x08;
inline constexpr std::uintptr_t entry_value  = 0x10;

// Dictionary<reference, reference>: hash, next, key(8), value(8).
inline constexpr std::uintptr_t ref_entry_key   = 0x08;
inline constexpr std::uintptr_t ref_entry_value = 0x10;

// Allocated entry predicate used by this runtime: next >= -1.
inline constexpr std::int32_t entry_allocated_min = -1;
}

// ------------------------------------------------------------------
// Game and entity roots (live verified)
// ------------------------------------------------------------------
namespace Game {
inline constexpr std::uintptr_t ActiveUpdaters = 0x20; // List<reference>
// 2026-12-18: _screensUpdater was inserted between ActiveUpdaters and
// BuiltInModel, so every later root moved by +0x8. _screensUpdater is a
// validated fast path only - FindScreensUpdater still walks ActiveUpdaters
// when the field does not yield a ScreensUpdater instance.
inline constexpr std::uintptr_t ScreensUpdater = 0xD0;
inline constexpr std::uintptr_t BuiltInModel   = 0xD8; // shifted with the insertion
inline constexpr std::uintptr_t GameModel      = 0xE0; // was 0xD8
inline constexpr std::uintptr_t PaymentsProcessor = 0xE8; // shifted with the insertion
}

namespace GameModel {
inline constexpr std::uintptr_t BattleModel = 0x10;
// 2026-12-18: RegionUserBanModel was inserted at StartGameModel, so every
// member declared from there down shifted by +0x8.
inline constexpr std::uintptr_t GlobalModel = 0x030; // was 0x30
}

namespace GlobalModel {
inline constexpr std::uintptr_t RealmInfoModel = 0x258;
// 2026-12-18: +0x8 for the same insertion.
inline constexpr std::uintptr_t EosGlobalModel = 0x3A8; // was 0x3A0
}

namespace RealmInfoModel {
inline constexpr std::uintptr_t Data = 0x10; // RealmInfoData
}

namespace RealmInfoData {
inline constexpr std::uintptr_t OwnedSettlements = 0x28; // RealmOwnedSettlementsData
}

namespace RealmOwnedSettlementsData {
inline constexpr std::uintptr_t Items = 0x40; // Dictionary<SectorDescription, SectorOwnedSettlementsData>
}

namespace SectorOwnedSettlementsData {
inline constexpr std::uintptr_t Items = 0x40; // Dictionary<SettlementDescription, OwnedSettlementData>
}

namespace OwnedSettlementData {
inline constexpr std::uintptr_t SettlementName = 0x28; // SettlementNameData (StringData)
}

namespace RegionUserBattleRoomModel {
inline constexpr std::uintptr_t BattleMode = 0x20; // IPrimitiveData<BattleModeDescription>
inline constexpr std::uintptr_t Sector = 0x38; // IPrimitiveData<SectorDescription>
inline constexpr std::uintptr_t Settlement = 0x40; // IPrimitiveData<SettlementDescription>
}

namespace BattleModel {
inline constexpr std::uintptr_t BattleRoomModel          = 0x10;
inline constexpr std::uintptr_t BattleCharacterModel     = 0x20;
inline constexpr std::uintptr_t Time                     = 0x38; // TimeModel
inline constexpr std::uintptr_t PlayerRotationInput      = 0x40;
inline constexpr std::uintptr_t EntityModelDict          = 0x50;
inline constexpr std::uintptr_t BattleEntitiesModel      = 0x90;
inline constexpr std::uintptr_t PlayerEntityModel        = 0xD0;
inline constexpr std::uintptr_t BattleCameraModel        = 0x358;

inline constexpr std::uintptr_t WorldEntitiesModel       = 0x518;
inline constexpr std::uintptr_t WorldEntitiesModelAlt    = 0x60;

inline constexpr std::uintptr_t CharacterSlotsModel = 0x248;
inline constexpr std::uintptr_t CharacterSlotsModelLegacy = 0x4D0;
inline constexpr std::uintptr_t InventoryDialogModel       = 0x178;
inline constexpr std::uintptr_t ProlongedInteractionDialog = 0x188;
inline constexpr std::uintptr_t CoinsModel                 = 0x4A8;
inline constexpr std::uintptr_t CryptoCoinsModel           = 0x4B0;
inline constexpr std::uintptr_t DelayedUseAction           = 0x610;
inline constexpr std::uintptr_t BattleSettings             = 0x98;
inline constexpr std::uintptr_t MapDialogModel             = 0x1D8;
inline constexpr std::uintptr_t MapConfigModel             = 0x1E8;
inline constexpr std::uintptr_t ClanBattleTeamsCacheModel  = 0x400;
inline constexpr std::uintptr_t PartyMemberAccessModel     = 0x448;
inline constexpr std::uintptr_t SoundMarkersModel          = 0x5D0;
inline constexpr std::uintptr_t ContentCache               = 0x5D8;
}

namespace TimeModel {
inline constexpr std::uintptr_t ServerTickPeriod = 0x10;
inline constexpr std::uintptr_t ServerStartTs   = 0x50;
inline constexpr std::uintptr_t ServerNow       = 0x58; // SetNow
}

namespace SetNow {
inline constexpr std::uintptr_t Time = 0x10;
}

namespace BattleModeDescription {
inline constexpr std::uintptr_t CargoRemoveDelay = 0x28;
}

namespace LootConfig {
inline constexpr std::uintptr_t CharacterLootRemoveDelay = 0x18;
}

namespace PartyMemberAccessModel {
inline constexpr std::uintptr_t Parties = 0x18; // Parties*
}

namespace Parties {
inline constexpr std::uintptr_t PartiesById     = 0x10; // Dictionary<string, PartyModel>
inline constexpr std::uintptr_t PartiesByEntity = 0x18; // Dictionary<int, PartyModel>
}

namespace PartyModel {
inline constexpr std::uintptr_t Entities        = 0x10; // HashSet<int>
inline constexpr std::uintptr_t MemberPublicIds = 0x18; // HashSet<long>
inline constexpr std::uintptr_t Id              = 0x20; // string
inline constexpr std::uintptr_t Data            = 0x28; // BattlePartyData*
}

namespace HashSet {
inline constexpr std::uintptr_t slots           = 0x18; // Slot<T>[]
inline constexpr std::uintptr_t count           = 0x20; // int32
inline constexpr std::uintptr_t lastIndex       = 0x24; // int32
inline constexpr std::uintptr_t slot_hashCode   = 0x00; // int32 (< 0 means empty/free)
inline constexpr std::uintptr_t slot_next       = 0x04; // int32
inline constexpr std::uintptr_t slot_value      = 0x08; // T
inline constexpr std::uintptr_t slot_stride_i32 = 0x0C; // 12 bytes for Slot<int>
inline constexpr std::uintptr_t slot_stride_i64 = 0x10; // 16 bytes for Slot<long>
}

namespace ScreenModel {
inline constexpr std::uintptr_t ScreenState = 0x10; // int32: 0=Closed, 1=Opened
inline constexpr std::uintptr_t Intention   = 0x14; // int32: 0=None, 1=Open, 2=Close
}

namespace MapConfigModel {
inline constexpr std::uintptr_t MapDialogModel = 0x10;
inline constexpr std::uintptr_t FullScreen     = 0x18; // MapConfigVariance*
inline constexpr std::uintptr_t Minimap        = 0x20; // MapConfigVariance*
inline constexpr std::uintptr_t MapModel       = 0x28; // MapModel*
}

namespace MapConfigVariance {
inline constexpr std::uintptr_t Position        = 0x10; // Vector2 (world X, Z)
inline constexpr std::uintptr_t Rotation        = 0x18; // float
inline constexpr std::uintptr_t CameraSize      = 0x1C; // float (ortho half-height)
inline constexpr std::uintptr_t ResizeContainer = 0x20; // RectTransform*
}

namespace MapModel {
inline constexpr std::uintptr_t NormalizedZoom = 0x18; // float (0..1)
}

namespace BattleSettingsDescription {
inline constexpr std::uintptr_t Id    = 0x10;
}

namespace PlayerRotationInputModel {
inline constexpr std::uintptr_t Yaw          = 0x10;
inline constexpr std::uintptr_t Pitch        = 0x14;
inline constexpr std::uintptr_t RotationQuat = 0x1C;
}

namespace BattleEntitiesModel {
inline constexpr std::uintptr_t EntityDict             = 0x50; // Dictionary<int, entity>
inline constexpr std::uintptr_t WorldEntitiesModel     = 0x60; // new offset set
inline constexpr std::uintptr_t CharacterSlotsRoot     = 0x80; // legacy fallback
inline constexpr std::uintptr_t Location               = 0x98; // LocationDescription
inline constexpr std::uintptr_t Sector                 = 0xA0; // SectorDescription
inline constexpr std::uintptr_t LocalPlayerEntityModel = 0xD0;
inline constexpr std::uintptr_t Player                 = 0xD0; // new offset set alias
}

namespace CharacterSlotsRoot {
inline constexpr std::uintptr_t SlotDict = 0x18; // Dictionary<int, slot>
}

namespace CharacterSlotsModel {
inline constexpr std::uintptr_t SlotDict = 0x18; // new offset set
inline constexpr std::uintptr_t SlotDictLegacy = 0x10;
}

namespace BattleCharacterSlotModel {
inline constexpr std::uintptr_t _data       = 0x10;
inline constexpr std::uintptr_t Description = 0x18;
inline constexpr std::uintptr_t Nickname    = 0x20; // Il2CppString* directly
}

// Direct slot-model nickname above stays put; the wrapper on the replicated
// public data moved because MeleeAttackSurfaceHit was dropped from the class.
namespace BattleCharacterPublicData {
inline constexpr std::uintptr_t Nickname    = 0x48; // was 0x50, Il2CppString* wrapper
}

namespace BattleCharacterSlotData {
inline constexpr std::uintptr_t EntityId = 0x20;
inline constexpr std::uintptr_t PublicId = 0x28;
inline constexpr std::uintptr_t ClanTag  = 0x30; // wrapper; string at +0x18
inline constexpr std::uintptr_t EOSProductUserId = 0x38; // wrapper
inline constexpr std::uintptr_t wrapper_value = 0x18;
}

namespace PlayerEntityModel {
inline constexpr std::uintptr_t EntityId             = 0x10; // int32 local id
inline constexpr std::uintptr_t Client               = 0x18; // new offset set
inline constexpr std::uintptr_t Server               = 0x20; // new offset set
inline constexpr std::uintptr_t BattleCharacterModel = 0x20; // server-side character
inline constexpr std::uintptr_t PublicId             = 0x28; // int64
}

namespace BattleCharacterEntityModel {
inline constexpr std::uintptr_t Slots          = 0x18; // array
inline constexpr std::uintptr_t ClientModel    = 0x20; // new offset set
inline constexpr std::uintptr_t ServerModel    = 0x28; // new offset set
inline constexpr std::uintptr_t SimulatedModel = 0x30; // legacy path
inline constexpr std::uintptr_t BattleCharacterModel = 0x20; // alias for ClientModel
}

namespace BattleCharacterModel {
inline constexpr std::uintptr_t PrivateModel            = 0x10;
inline constexpr std::uintptr_t Id                      = 0x38;
inline constexpr std::uintptr_t Data                    = 0x40;
inline constexpr std::uintptr_t Config                  = 0x48;
inline constexpr std::uintptr_t BodyIdModel             = 0x50;
inline constexpr std::uintptr_t CharacterTransformModel = 0x58;
inline constexpr std::uintptr_t ReplicatedTransform     = 0x60;
inline constexpr std::uintptr_t LastPosition            = 0x68;
inline constexpr std::uintptr_t LookDirection           = 0x70;
inline constexpr std::uintptr_t ReplicatedLookDirection = 0x78;
inline constexpr std::uintptr_t LookDirectionInput      = 0xB0;
inline constexpr std::uintptr_t Velocity                = 0xB8;
inline constexpr std::uintptr_t IsDeadWrapper           = 0xF0;
inline constexpr std::uintptr_t HitBoxAccess            = 0x120;
inline constexpr std::uintptr_t HitBoxId                = 0x128;
inline constexpr std::uintptr_t SkeletonAnimation       = 0x130;
inline constexpr std::uintptr_t Skeleton                = 0x138;
inline constexpr std::uintptr_t Animator                = 0x140;
inline constexpr std::uintptr_t IsSprinting             = 0x148;
inline constexpr std::uintptr_t Weapon                  = 0x150;
inline constexpr std::uintptr_t WeaponReload            = 0x158;
inline constexpr std::uintptr_t Crouch                  = 0x160;
inline constexpr std::uintptr_t ItemInHands             = 0x170;
inline constexpr std::uintptr_t CharacterSpeed          = 0x180;
inline constexpr std::uintptr_t HasArmor                = 0x1B8;
inline constexpr std::uintptr_t NicknameModel           = 0x1C0; // IPrimitiveModel<string>
inline constexpr std::uintptr_t WeaponClickTickIndex    = 0x1C8;
inline constexpr std::uintptr_t InVehicle               = 0x1D0;
inline constexpr std::uintptr_t InVehicleModel          = InVehicle;
inline constexpr std::uintptr_t State                   = 0x1E8;
inline constexpr std::uintptr_t StateModel              = State;
inline constexpr std::uintptr_t BattleStanceModel       = 0x1F8;
inline constexpr std::uintptr_t IsBackgroundReload      = 0x208;
inline constexpr std::uintptr_t PlayerRole              = 0x210;
inline constexpr std::uintptr_t ChangeRoleTickIndex     = 0x220;
inline constexpr std::uintptr_t Pbm                     = 0x260;
inline constexpr std::uintptr_t PlayerBattleModel       = Pbm;
inline constexpr std::uintptr_t BecomeRobberModel       = 0x268;
inline constexpr std::uintptr_t RobberInventoryCost     = 0x270;
inline constexpr std::uintptr_t RobberInventoryCostModel = RobberInventoryCost;
inline constexpr std::uintptr_t CenterPosition          = 0x298;
inline constexpr std::uintptr_t Knockout                = 0x2A0;
inline constexpr std::uintptr_t Revival                 = 0x2A8;
inline constexpr std::uintptr_t RoleTimeModel            = 0x2B8;
inline constexpr std::uintptr_t Knockdown               = 0x2D8;
inline constexpr std::uintptr_t KnockdownLeaveState     = 0x2E0;
inline constexpr std::uintptr_t CapsuleColliderParams   = 0x320;
inline constexpr std::uintptr_t ProlongedInteraction    = 0x348;
inline constexpr std::uintptr_t TimeFalling             = 0x350;
}

namespace CharacterTransformModel {
inline constexpr std::uintptr_t Position = 0x10; // V3 + pitch/yaw/roll (radians)
inline constexpr std::uintptr_t X        = 0x10; // new offset set
inline constexpr std::uintptr_t Y        = 0x14; // new offset set
inline constexpr std::uintptr_t Z        = 0x18; // new offset set
inline constexpr std::uintptr_t Pitch    = 0x1C; // new offset set
inline constexpr std::uintptr_t Yaw      = 0x20; // new offset set
}

namespace BattleCharacterPrivateModel {
inline constexpr std::uintptr_t HealthModelAlt = 0x38;
inline constexpr std::uintptr_t Inventory      = 0x150;
inline constexpr std::uintptr_t HealthModel    = 0x1B0;
inline constexpr std::uintptr_t Aiming         = 0x1F0;
inline constexpr std::uintptr_t EquipSlots     = 0x158;
inline constexpr std::uintptr_t InitArmorModel = 0x168;
inline constexpr std::uintptr_t Pockets        = 0x170;
inline constexpr std::uintptr_t SprintModel    = 0x1D8;
inline constexpr std::uintptr_t CheatSprintEnabled          = 0x238;
inline constexpr std::uintptr_t CheatReduceIncomeDamage     = 0x240;
inline constexpr std::uintptr_t CheatReduceIncomeDetention  = 0x250;
inline constexpr std::uintptr_t InventoryUseItem            = 0x260;
inline constexpr std::uintptr_t InteractModel               = 0x288;
inline constexpr std::uintptr_t MoveSpeedModel              = 0x2C8;
inline constexpr std::uintptr_t Stamina                     = 0x2E8;

}

namespace HealthModel {
inline constexpr std::uintptr_t Health    = 0x10; // primitive wrapper
inline constexpr std::uintptr_t IsDead    = 0x18; // primitive wrapper
inline constexpr std::uintptr_t MaxAmount = 0x20; // int32
inline constexpr std::uintptr_t CriticalHealth = 0x24; // int32
}

// ------------------------------------------------------------------
// New offset set: character data, knockout and player-client fields
// ------------------------------------------------------------------
namespace BattleData {
inline constexpr std::uintptr_t Common = 0x20; // BattleCharacterModel+0x40 -> +0x20
}

namespace CommonModel {
inline constexpr std::uintptr_t Role = 0x20;
inline constexpr std::uintptr_t Position = 0x28;
inline constexpr std::uintptr_t LookDirection = 0x30;
inline constexpr std::uintptr_t IsFiring = 0x68;
inline constexpr std::uintptr_t IsSprinting = 0x88;
inline constexpr std::uintptr_t ReloadState = 0x90;
inline constexpr std::uintptr_t IsBackgroundReload = 0xA0;
inline constexpr std::uintptr_t IsCrouching = 0xA8;
inline constexpr std::uintptr_t IsDead = 0xE0;
inline constexpr std::uintptr_t VehicleEntityId = 0xF0;
}

// Kept: the abstract base types below were folded into their users, the offset
// itself is unchanged and only ever read behind a class check.
namespace ReferenceData {
inline constexpr std::uintptr_t Value = 0x18;
}

namespace BecomeRobberModel {
inline constexpr std::uintptr_t _ts                       = 0x10; // IPrimitiveData<long>
inline constexpr std::uintptr_t _mutuallyExclusiveProcess = 0x18;
}

namespace ChangeRoleTickIndexModel {
inline constexpr std::uintptr_t Value                     = 0x10; // long
}

namespace Description {
inline constexpr std::uintptr_t Name = 0x10;
}

namespace WeaponModel {
inline constexpr std::uintptr_t ItemInHands = 0x10;
}

namespace KnockoutModel {
inline constexpr std::uintptr_t Phase            = 0x18;
inline constexpr std::uintptr_t PhaseDescription = 0x18;
inline constexpr std::uintptr_t DescriptionId    = 0x10;
inline constexpr std::uintptr_t EndTs            = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsSurrendered    = 0x70;
inline constexpr std::uintptr_t IsHandcuffing    = 0x71;
inline constexpr std::uintptr_t IsHandcuffed     = 0x72;
}

namespace PlayerClient {
inline constexpr std::uintptr_t InventoryProgressItem   = 0x1B8;
inline constexpr std::uintptr_t InventoryIntention      = 0x1C0;
inline constexpr std::uintptr_t CameraModel             = 0x228; // PlayerCameraModel*
inline constexpr std::uintptr_t AccelerationWeightSpeed = 0x268;
inline constexpr std::uintptr_t AutoLootAfterBreak      = 0x2B0;
inline constexpr std::uintptr_t Recoil                  = 0x2B8;
inline constexpr std::uintptr_t FakeSpread              = 0x2C0;
}

// Kept: native/Unity-side layout, not described by the GameAssembly dump.
namespace AimAssist {
inline constexpr std::uintptr_t IsActive   = 0x10;
inline constexpr std::uintptr_t HasTarget  = 0x12;
inline constexpr std::uintptr_t Correction = 0x28;
inline constexpr std::uintptr_t BlockTimer = 0x34;
}

namespace CharacterClientModel {
inline constexpr std::uintptr_t FireModel = 0xB8;
}

namespace CharacterFireModel {
inline constexpr std::uintptr_t IsFiring   = 0x10;
inline constexpr std::uintptr_t HasShot    = 0x11;
inline constexpr std::uintptr_t ShotIndex  = 0x14;
inline constexpr std::uintptr_t ShotTime   = 0x18;
}

namespace RecoilModel {
inline constexpr std::uintptr_t OffsetVec = 0x10; // Vector2 (8 bytes)
}

namespace FakeSpreadModel {
inline constexpr std::uintptr_t Spread = 0x10;
inline constexpr std::uintptr_t Air    = 0x14;
inline constexpr std::uintptr_t Move   = 0x18;
}

namespace LookDirectionModel {
inline constexpr std::uintptr_t Value = 0x10;
inline constexpr std::uintptr_t Yaw   = 0x1C;
inline constexpr std::uintptr_t Pitch = 0x20;
}

namespace LookDirectionInput {
inline constexpr std::uintptr_t X        = 0x10;
inline constexpr std::uintptr_t Y        = 0x14;
inline constexpr std::uintptr_t Contains = 0x18;
}

namespace ReplicatedTransformModel {
inline constexpr std::uintptr_t PositionPrimitive    = 0x10;
inline constexpr std::uintptr_t OrientationPrimitive = 0x18;
}

namespace SkeletonConfig {
inline constexpr std::uintptr_t BonesCount     = 0x10;
inline constexpr std::uintptr_t BoneDataSize   = 0x14;
inline constexpr std::uintptr_t LocalPosOriOff = 0x18;
inline constexpr std::uintptr_t ModelOriOff    = 0x1C;
inline constexpr std::uintptr_t LengthOff      = 0x20;
inline constexpr std::uintptr_t HierarchyData  = 0x28;
inline constexpr std::uintptr_t RootIndex      = 0x34;
inline constexpr std::uintptr_t NeckIndex      = 0x44;
inline constexpr std::uintptr_t Head1Index     = 0x48;
}

namespace SkeletonModel {
inline constexpr std::uintptr_t Description = 0x10;
inline constexpr std::uintptr_t BonesData   = 0x18;
}

inline constexpr std::uint32_t BattlePlayerCapacity = 320;

// ------------------------------------------------------------------
// Active view updater (live verified)
// ------------------------------------------------------------------
namespace BattleEntitiesUpdater {
inline constexpr std::uintptr_t _battleScreenContent        = 0x68;  // BattleScreenContent
inline constexpr std::uintptr_t _battleModel                = 0x70;
inline constexpr std::uintptr_t _globalModel                = 0x78;  // GlobalModel
inline constexpr std::uintptr_t _entitiesModelsUpdaters     = 0x30;  // Dictionary<int, IUpdater>
inline constexpr std::uintptr_t _entitiesViewsUpdaters      = 0x38;  // Dictionary<int, IUpdater>
inline constexpr std::uintptr_t _mixingCameraBlendUpdater   = 0x100; // MixingCameraBlendUpdater
inline constexpr std::uintptr_t _characterEntityViews       = 0x110; // Dictionary<int, view>
}

namespace BattleUpdater {
inline constexpr std::uintptr_t CinematicUpdater              = 0x1E0;
inline constexpr std::uintptr_t _clanBattleLootObjectUpdater = 0x3F0;
inline constexpr std::uintptr_t _isBattleInputDisabled       = 0x3F8;
}

namespace BattleCinematicUpdater {
inline constexpr std::uintptr_t BattleModel = 0x10;
inline constexpr std::uintptr_t LocationNameUpdater = 0x50;
}

namespace LocationNameUpdater {
inline constexpr std::uintptr_t View = 0x030;
inline constexpr std::uintptr_t Showed = 0x078;
}

namespace LocationNameView {
inline constexpr std::uintptr_t Name = 0x30; // TextLabel<string>
}

// Kept: instantiated only as generic TextLabel<T1>/Box<T1>; the dump does not
// expose the closed generic members.
namespace TextLabelT {
inline constexpr std::uintptr_t Argument = 0x18; // ILocalizationArgument<string>
}

namespace LocalizationBoxT {
inline constexpr std::uintptr_t Value = 0x10;
}

namespace BattleScreenContent {
inline constexpr std::uintptr_t RevealViewDescriptions      = 0x548; // was 0x540, InventoryRevealViewDescriptions
inline constexpr std::uintptr_t Scene                       = 0x028; // was 0x578
}

// StartGameScreenUpdater._battleUpdaters dropped from 0xB8 to 0xA0 (the battle
// updater list lost its two preceding members). Not consumed by the reader yet;
// pinned so the next consumer does not start from a stale number.
namespace StartGameScreenUpdater {
inline constexpr std::uintptr_t _battleUpdaters = 0xA0; // was 0xB8, List<IUpdater>
}

// Updater list chain:
//   list  = Q(game + 0x20)
//   array = Q(list + 0x10); count = I32(list + 0x18)
//   a = Q(array + 0x20 + i*8)
//   b = Q(a + 0x50); c = Q(b + 0x18); updater = Q(c + 0x90)
namespace UpdaterChain {
inline constexpr std::uintptr_t a_step = 0x50;
inline constexpr std::uintptr_t b_step = 0x18;
inline constexpr std::uintptr_t c_step = 0x90;
}

// ------------------------------------------------------------------
// Character visual rig (live verified)
// ------------------------------------------------------------------
namespace BattleCharacterEntityView {
inline constexpr std::uintptr_t NativeObject = 0x10; // native Unity object
inline constexpr std::uintptr_t MovementView = 0x20;
inline constexpr std::uintptr_t AnimationView = 0x28;
inline constexpr std::uintptr_t WithWeaponView = 0x30;
inline constexpr std::uintptr_t HeadPosition = 0xE8;
}

namespace AnimationView {
inline constexpr std::uintptr_t HeadView  = 0x28;
inline constexpr std::uintptr_t TorsoView = 0x30;
}

// Kept: skeleton view sub-objects are plain Unity views; only the container
// (CharacterAnimationView / CharacterWeaponView) is a dump class.
namespace HeadView {
inline constexpr std::uintptr_t Neck  = 0x20;
inline constexpr std::uintptr_t Head  = 0x28;
inline constexpr std::uintptr_t Top   = 0x30; // optional, present in some views
}

namespace TorsoView {
inline constexpr std::uintptr_t Root       = 0x20; // at the feet, not the pelvis
inline constexpr std::uintptr_t LowerSpine = 0x28;
inline constexpr std::uintptr_t UpperSpine = 0x30;
}

namespace WithWeaponView {
inline constexpr std::uintptr_t LeftArm  = 0x58;
inline constexpr std::uintptr_t RightArm = 0x60;
inline constexpr std::uintptr_t LeftLeg  = 0x68;
inline constexpr std::uintptr_t RightLeg = 0x70;
}

namespace LimbIK {
inline constexpr std::uintptr_t Bones = 0x40; // Transform[]; arms/legs are 3 elements
}

namespace PoseIKView {
inline constexpr std::uintptr_t Bones   = 0x30;
inline constexpr std::uintptr_t BoneSet = 0x50; // Dictionary<string, Transform>
}

// ------------------------------------------------------------------
// Native Unity Transform (live verified)
// ------------------------------------------------------------------
// Kept: native Unity Transform layout, verified live, absent from the dump.
namespace UnityTransform {
inline constexpr std::uintptr_t native     = 0x10; // managed -> native
inline constexpr std::uintptr_t hierarchy  = 0x28; // native -> hierarchy
inline constexpr std::uintptr_t index      = 0x30; // uint32
inline constexpr std::uintptr_t matrices   = 0x18; // hierarchy -> LocalTRS[]
inline constexpr std::uintptr_t parents    = 0x20; // hierarchy -> int32[]
inline constexpr std::uintptr_t pointers   = 0x30; // hierarchy -> Transform*[]
inline constexpr std::uintptr_t count      = 0x38; // int32
inline constexpr std::uintptr_t trs_stride = 0x30;
}

namespace LocalTRS {
inline constexpr std::uintptr_t translation = 0x00; // float4, xyz used
inline constexpr std::uintptr_t rotation    = 0x10; // quaternion xyzw
inline constexpr std::uintptr_t scale       = 0x20; // float4, xyz used
}

// UnityPlayer get_position icall and traced native implementation.
namespace UnityPlayerRva {
inline constexpr std::uintptr_t GameObjectManager       = 0x02277BB8;
inline constexpr std::uintptr_t get_position_icall = 0x000CCA20;
inline constexpr std::uintptr_t native_impl_a      = 0x006684F0;
inline constexpr std::uintptr_t native_impl_b      = 0x00059AF0;
}

// ------------------------------------------------------------------
// Camera (live verified)
// ------------------------------------------------------------------
namespace BattleCameraModelOffsets {
inline constexpr std::uintptr_t Position    = 0x10; // V3
inline constexpr std::uintptr_t Orientation = 0x1C; // quaternion xyzw
inline constexpr std::uintptr_t LookQuat    = 0x2C; // quaternion xyzw
inline constexpr std::uintptr_t Forward     = 0x3C; // V3
inline constexpr std::uintptr_t Right       = 0x48; // V3
inline constexpr std::uintptr_t Up          = 0x54; // V3
inline constexpr std::uintptr_t Distance    = 0x60; // float
inline constexpr std::uintptr_t BlockEnd    = 0x60; // new offset set: end of camera block
inline constexpr float DefaultFovDeg        = 60.0f;
}

// Kept: Cinemachine lives in the Unity package, only the il2cpp types
// (CinemachineBrain/CinemachineCore) appear in the dump. BrainActiveCameraPrev no
// longer exists in CM3 - the FOV path now reads BrainCameraState 0x90 and falls
// through to the lens when the state is invalid.
namespace Cinemachine {
// Cinemachine 3.1 (2026-12-18 patch): Brain.m_CameraState moved from 0xB0 to
// 0x90 and is now an inline CameraState struct as published by the package.
inline constexpr std::uintptr_t CoreInstance          = 0x08;
inline constexpr std::uintptr_t BrainList             = 0x10; // List<CinemachineBrain>
inline constexpr std::uintptr_t BrainActiveCameraPrev = 0xA0; // Brain.mActiveCameraPreviousFrame
inline constexpr std::uintptr_t BrainCameraState      = 0x90; // Brain.m_CameraState (was 0xB0)
inline constexpr std::uintptr_t BrainFov              = BrainCameraState + 0x00; // Lens.FieldOfView
inline constexpr std::uintptr_t BrainStateLensFov     = BrainFov;               // new offset set alias
}

namespace CameraState {
// Layout of the inline Cinemachine.CameraState at CinemachineBrain+0x90.
inline constexpr std::uintptr_t LensFieldOfView       = 0x00; // float, Lens.FieldOfView
inline constexpr std::uintptr_t LensDutch             = 0x10; // float, Lens.Dutch
inline constexpr std::uintptr_t RawPosition           = 0x70; // Vector3
inline constexpr std::uintptr_t RawOrientation        = 0x7C; // Quaternion
inline constexpr std::uintptr_t PositionCorrection    = 0xA0; // Vector3
inline constexpr std::uintptr_t OrientationCorrection = 0xAC; // Quaternion
}

namespace Fov {
inline constexpr std::uintptr_t BrainActiveCamera = 0xA0;  // Brain.mActiveCameraPreviousFrame
inline constexpr std::uintptr_t VcamLensFov       = 0xB8;  // VirtualCamera.m_Lens.FieldOfView
inline constexpr std::uintptr_t MixCameras        = 0xA8;  // MixingCamera._cameras List
inline constexpr std::uintptr_t MixupMixer        = 0x10;  // MixingCameraBlendUpdater._mixingCamera
inline constexpr std::uintptr_t BeuMixup          = 0x100; // BattleEntitiesUpdater._mixingCameraBlendUpdater
inline constexpr std::uintptr_t BeuUpdaters       = 0x30;  // BattleEntitiesUpdater._entitiesModelsUpdaters dict
inline constexpr std::uintptr_t BeuViewUpdaters   = 0x38;  // BattleEntitiesUpdater._entitiesViewsUpdaters dict
inline constexpr std::uintptr_t AimBrain          = 0x48;  // BattleAimTargetUpdater._cinemachineBrain
}

// ------------------------------------------------------------------
// Local inventory (live verified)
// ------------------------------------------------------------------
namespace CharacterInventoryModel {
inline constexpr std::uintptr_t CellsSize  = 0x10; // InventoryCellsSizeDescription*
inline constexpr std::uintptr_t Slots      = 0x18; // IInventorySlotsModel*
inline constexpr std::uintptr_t Backpack   = 0x20; // EquipSlotModel*
inline constexpr std::uintptr_t BaseLines  = 0x28; // int32
}

namespace InventoryCellsSizeDescription {
inline constexpr std::uintptr_t Columns       = 0x20; // int32
inline constexpr std::uintptr_t MaximumLines  = 0x24; // int32
}

namespace InventorySlotsModel {
inline constexpr std::uintptr_t Models = 0x10; // inherited _models, Dictionary<desc, slot>
}

namespace InventorySlotDescription {
inline constexpr std::uintptr_t Id    = 0x10; // managed string
inline constexpr std::uintptr_t Index = 0x18; // int32
}

namespace InventorySlotModel {
inline constexpr std::uintptr_t Item  = 0x18; // ItemModel*
inline constexpr std::uintptr_t Stack = 0x20; // StackModel*
}

namespace InventoryItemModel {
inline constexpr std::uintptr_t Data = 0x10; // InventorySlotData*
}

namespace InventoryStackModel {
inline constexpr std::uintptr_t Data = 0x10; // InventorySlotData*
}

namespace InventorySlotData {
inline constexpr std::uintptr_t Value = 0x18; // inherited packed uint32
}

namespace PrimitiveData {
inline constexpr std::uintptr_t ModelData = 0x10; // new offset set: primitive model -> data
inline constexpr std::uintptr_t value = 0x18; // verified inflated wrapper
}

// Packed InventorySlot: durability bits 0..3, payload 4..18, item 19..31.
namespace PackedSlot {
inline constexpr std::uint32_t DurabilityBits = 4;
inline constexpr std::uint32_t PayloadBits    = 15;
inline constexpr std::uint32_t ItemBits       = 13;
inline constexpr std::uint32_t DurabilityMask = 0xF;
inline constexpr std::uint32_t PayloadMask    = 0x7FFF;
inline constexpr std::uint32_t ItemMask       = 0x1FFF;
inline constexpr std::uint32_t DurabilityShift = 0;
inline constexpr std::uint32_t PayloadShift    = 4;
inline constexpr std::uint32_t ItemShift       = 19;
}

namespace InventoryRva {
inline constexpr std::uintptr_t SlotItemGetter      = 0x048D1CB0;
inline constexpr std::uintptr_t StackValueGetter    = 0x048D1130;
}

// ------------------------------------------------------------------
// Item catalog and cash (live verified, except rarity mapping)
// ------------------------------------------------------------------
namespace InventoryItemDescription {
inline constexpr std::uintptr_t Id          = 0x10; // inherited string Id
inline constexpr std::uintptr_t Index       = 0x18; // int32
inline constexpr std::uintptr_t EnumItemIndex = 0x18; // new offset set alias
inline constexpr std::uintptr_t CellWidth   = 0x24; // int32
inline constexpr std::uintptr_t CellHeight  = 0x024; // int32
inline constexpr std::uintptr_t StackSize   = 0x2C; // int32
inline constexpr std::uintptr_t Rarity      = 0x30; // inline int32 (metadata)
inline constexpr std::uintptr_t IsStackable = 0x34; // bool
inline constexpr std::uintptr_t InventoryLines = 0x58; // int32
}

namespace InventoryItemDescriptions {
inline constexpr std::uintptr_t StaticItemEnum = 0x00;
inline constexpr std::uintptr_t StaticCash1    = 0xA0;
// InventorySlot::get_Item indexes the live enum through GameModels' first
// static field (References), then through the enum's backing List.
// 2026-12-18: References.InventoryItemDescriptions moved 0x658 -> 0x670.
inline constexpr std::uintptr_t ReferencesItemEnum = 0x670;
inline constexpr std::uintptr_t EnumItemsList      = 0x10;
}

// Rarity names are declared, but numeric constants are not established.
namespace Rarity {
inline constexpr int NoRare = 0;
inline constexpr int Common = 1;
inline constexpr int Uncommon = 2;
inline constexpr int Rare = 3;
inline constexpr int Epic = 4;
inline constexpr int Legendary = 5;
inline constexpr int Exotic = 6;
}

// ------------------------------------------------------------------
// Held item / vehicle (metadata)
// ------------------------------------------------------------------
namespace ItemInHandsModel {
inline constexpr std::uintptr_t Current = 0x10; // IInventoryItemModel*
}

namespace EquipItemModel {
inline constexpr std::uintptr_t Data = 0x10; // wrapper holding item-definition ref
}

namespace InVehicleModel {
inline constexpr std::uintptr_t EntityId    = 0x10; // wrapper
inline constexpr std::uintptr_t SeatSlot    = 0x18; // wrapper
inline constexpr std::uintptr_t VehicleType = 0x20; // wrapper
}

namespace VehicleSeatData {
inline constexpr std::uintptr_t Occupied = 0x20; // wrapper
inline constexpr std::uintptr_t EntityId = 0x28; // wrapper
}

// 2026-12-18 dump re-derivation. The class was not merely shifted: every
// dictionary was re-declared in declaration order (size now 0x8F0), so the old
// values do not map one-to-one onto the new ones. Names kept from the old block
// were matched by name, never by offset.
namespace WorldEntitiesModel {
inline constexpr std::uintptr_t NotSpawnedBattleCharacters = 0x010;
inline constexpr std::uintptr_t BattleCharacters           = 0x018;
inline constexpr std::uintptr_t Containers                 = 0x020;
inline constexpr std::uintptr_t AccessEntities             = 0x028;
inline constexpr std::uintptr_t SecurityAlarms             = 0x030;
inline constexpr std::uintptr_t Loots                      = 0x038;
inline constexpr std::uintptr_t LootsInstance              = 0x038; // alias of Loots
inline constexpr std::uintptr_t VehicleLoots               = 0x040;
inline constexpr std::uintptr_t VehicleLootsInstance       = 0x040; // alias
inline constexpr std::uintptr_t Doors                      = 0x048;
inline constexpr std::uintptr_t Vehicles                   = 0x058;
inline constexpr std::uintptr_t Cars                       = 0x060;
inline constexpr std::uintptr_t Helicopters                = 0x068;
inline constexpr std::uintptr_t UnlockEntities             = 0x080;
inline constexpr std::uintptr_t BreachEntities             = 0x088;
inline constexpr std::uintptr_t MetalDetectors             = 0x090;
inline constexpr std::uintptr_t StaticLootObjects          = 0x098;
inline constexpr std::uintptr_t RandomLootObjects          = 0x0A0;
inline constexpr std::uintptr_t InteractEntities           = 0x0A8;
inline constexpr std::uintptr_t LootNodes                  = 0x0B0;
inline constexpr std::uintptr_t SecurityPanels             = 0x0B8;
inline constexpr std::uintptr_t VehicleTrunks              = 0x0C0;
inline constexpr std::uintptr_t Cargos                     = 0x0C8;
inline constexpr std::uintptr_t CargosInstance             = 0x0C8; // plain Dictionary<int, CargoModel>
inline constexpr std::uintptr_t CollectionTables           = 0x0D8; // _collections
inline constexpr std::uintptr_t CargoOpenWorkbenches       = 0x0E0;
inline constexpr std::uintptr_t CargoExchangeWorkbenches   = 0x0F0;
inline constexpr std::uintptr_t BuildingCargos             = 0x100; // ReadOnly.Dictionary<int, IBuildingCargoModel> - the one that actually yields cargo
inline constexpr std::uintptr_t SafeDoors                  = 0x110;
inline constexpr std::uintptr_t SafeDoorsRO                = 0x110; // alias of SafeDoors
inline constexpr std::uintptr_t Storages                   = 0x128; // _storages
inline constexpr std::uintptr_t StorageBoxes               = 0x128; // the storage dictionary
inline constexpr std::uintptr_t PlotContainers             = 0x140;
inline constexpr std::uintptr_t Shelvings                  = 0x148;
inline constexpr std::uintptr_t MoneyWorkbenches           = 0x158;
inline constexpr std::uintptr_t Buildings                  = 0x190;
inline constexpr std::uintptr_t Grenades                   = 0x1A0;
inline constexpr std::uintptr_t CargoInventorySlots        = 0x1A8;
inline constexpr std::uintptr_t SettlementCash             = 0x1C8;
inline constexpr std::uintptr_t PlotVehicles               = 0x1D0;
inline constexpr std::uintptr_t PlotCars                   = 0x1D8;
inline constexpr std::uintptr_t PlotHelicopters            = 0x1E0;
inline constexpr std::uintptr_t PlotVehicleTrunks          = 0x1E8;
inline constexpr std::uintptr_t PlotBuilderSlots           = 0x1F8;
inline constexpr std::uintptr_t CarGarages                 = 0x200;
inline constexpr std::uintptr_t HelicopterGarages          = 0x208;
inline constexpr std::uintptr_t LocationDoors              = 0x210;
inline constexpr std::uintptr_t BuilderDoors               = 0x218;
inline constexpr std::uintptr_t FurnitureLoots             = 0x220;
inline constexpr std::uintptr_t BuildingLoots              = 0x238;
inline constexpr std::uintptr_t WindowBlindsModel          = 0x250;
inline constexpr std::uintptr_t CumulativeChargersModel    = 0x258;
inline constexpr std::uintptr_t LocationEventCargoSpawnPoints = 0x260;
inline constexpr std::uintptr_t CashLootNodes              = 0x268;
inline constexpr std::uintptr_t PointsOfInterest           = 0x270;
inline constexpr std::uintptr_t DefenseBlockPublicModels   = 0x278;
inline constexpr std::uintptr_t DefenseBlockPrivateModels  = 0x280;
inline constexpr std::uintptr_t WaterZones                 = 0x288;
inline constexpr std::uintptr_t FirstAidCabinetModels      = 0x290;
inline constexpr std::uintptr_t HoldingCells               = 0x298;
inline constexpr std::uintptr_t Buyers                     = 0x2A0;
inline constexpr std::uintptr_t CopEquipBoxes              = 0x2B0;
inline constexpr std::uintptr_t CopRewardBoxes             = 0x2B8;
inline constexpr std::uintptr_t CargoProductionWorkbenches = 0x2C0;
inline constexpr std::uintptr_t CargoProductionWorkbenchResultCargoSlots = 0x2C8;
inline constexpr std::uintptr_t CargoChargeWorkbenches     = 0x2D0;
inline constexpr std::uintptr_t CryptoWorkbenchesPublic    = 0x2D8;
inline constexpr std::uintptr_t CryptoWorkbenchesRO        = 0x2D8; // alias
inline constexpr std::uintptr_t ArchitectTables            = 0x2E8;
inline constexpr std::uintptr_t PlotLoots                  = 0x2F0;
inline constexpr std::uintptr_t PersonalRepositories       = 0x790;
inline constexpr std::uintptr_t PoliceBadgeRepositories    = 0x798;
inline constexpr std::uintptr_t LootableObjectGroups       = 0x310;
inline constexpr std::uintptr_t Bots                       = 0x318;
inline constexpr std::uintptr_t AlarmLocationDescription   = 0x320;
inline constexpr std::uintptr_t LocationContainers         = 0x328;
inline constexpr std::uintptr_t BreakableColliderModels    = 0x338;
inline constexpr std::uintptr_t CargoBuildings             = 0x360;
inline constexpr std::uintptr_t SecurityAlarmBuildings     = 0x370;
inline constexpr std::uintptr_t LocationBuildings          = 0x378;
inline constexpr std::uintptr_t SlotPlotModels             = 0x380;
inline constexpr std::uintptr_t PlotSlotByEntity           = 0x388;
inline constexpr std::uintptr_t NpcDescriptions            = 0x3D0;
inline constexpr std::uintptr_t CargoSellers               = 0x3F0;
inline constexpr std::uintptr_t PlanningBoardDescriptions  = 0x3F8;
inline constexpr std::uintptr_t OutbuildingByPlotCar       = 0x400;
inline constexpr std::uintptr_t ShelvingByCargoInventorySlot = 0x450;
inline constexpr std::uintptr_t DefenseBlockPublicModelsByEntity = 0x458;
inline constexpr std::uintptr_t BarterTraders              = 0x460;
inline constexpr std::uintptr_t CharacterLaunderers        = 0x468;
inline constexpr std::uintptr_t CashWithdrawal             = 0x470;
inline constexpr std::uintptr_t BankManagers               = 0x478;
inline constexpr std::uintptr_t CargoProductionWorkbenchByResultCargoSlot = 0x480;
inline constexpr std::uintptr_t RouletteModels             = 0x488;
inline constexpr std::uintptr_t LocationSecurityAlarms     = 0x7C0;
}

namespace DefenseBlockPublicModel {
inline constexpr std::uintptr_t DescriptionModel = 0x10;
inline constexpr std::uintptr_t RaidLockTs       = 0x18; // IPrimitiveModel<long>
inline constexpr std::uintptr_t IsRaided         = 0x20; // IPrimitiveModel<bool>
}

// ------------------------------------------------------------------
// Plot / house models
// ------------------------------------------------------------------
namespace PlotModel {
inline constexpr std::uintptr_t _data              = 0x10;
inline constexpr std::uintptr_t Id                 = 0x18;
inline constexpr std::uintptr_t PlotSlotDescription = 0x20;
inline constexpr std::uintptr_t PlotDescription    = 0x28;
inline constexpr std::uintptr_t MainBuilding       = 0x58;
inline constexpr std::uintptr_t CompoundWall       = 0x68;
inline constexpr std::uintptr_t OutbuildingSlots  = 0x70; // Dictionary<OutbuildingSlotDescription, IPrimitiveModel<OutbuildingDescription>>
inline constexpr std::uintptr_t Outbuildings       = 0x78; // Dictionary<OutbuildingSlotDescription, OutbuildingModel>
}

namespace PlotDescription {
inline constexpr std::uintptr_t Position    = 0x10; // inline Vector3
inline constexpr std::uintptr_t Orientation = 0x1C; // inline Quaternion
}

namespace PlotData {
inline constexpr std::uintptr_t OwnerPublicId     = 0x28;
inline constexpr std::uintptr_t MainBuildingSlot  = 0x40;
inline constexpr std::uintptr_t CompoundWallSlot  = 0x48;
inline constexpr std::uintptr_t OutbuildingSlots  = 0x50;
inline constexpr std::uintptr_t MainBuilding      = 0x58;
inline constexpr std::uintptr_t Outbuildings      = 0x60;
inline constexpr std::uintptr_t CompoundWall      = 0x68;
}

namespace SettlementPlotCommonPartData {
inline constexpr std::uintptr_t SpotIndex       = 0x20;
inline constexpr std::uintptr_t IsLocked        = 0x28;
inline constexpr std::uintptr_t OwnerPublicId   = 0x38;
inline constexpr std::uintptr_t OwnerNickname   = 0x40; // wrapper string
inline constexpr std::uintptr_t OwnerClanId     = 0x48;
inline constexpr std::uintptr_t OwnerClanName   = 0x50; // wrapper string
inline constexpr std::uintptr_t OwnerClanTag    = 0x58; // wrapper string
}

namespace PlotSlotModel {
inline constexpr std::uintptr_t MainBuildingSlot   = 0x10;
inline constexpr std::uintptr_t CompoundWallSlot   = 0x18;
inline constexpr std::uintptr_t OutbuildingSlots   = 0x20;
inline constexpr std::uintptr_t _commonPartData    = 0x30;
inline constexpr std::uintptr_t _clientPartData    = 0x38;
inline constexpr std::uintptr_t PlotSlotDescription = 0x40;
}

namespace PlotEntityModel {
inline constexpr std::uintptr_t ServerModel         = 0x18; // PlotModel
inline constexpr std::uintptr_t PlotSlotModel       = 0x20;
}

namespace MainBuildingModel {
inline constexpr std::uintptr_t DescriptionModel         = 0x10;
inline constexpr std::uintptr_t StorageSlots             = 0x38;
inline constexpr std::uintptr_t Storages                 = 0x40;
inline constexpr std::uintptr_t ShelvingSlots            = 0x48;
inline constexpr std::uintptr_t Shelvings                = 0x50;
inline constexpr std::uintptr_t CarGarage                = 0x58; // PlotCarGarageModel
inline constexpr std::uintptr_t MoneyWorkbench           = 0x60;
inline constexpr std::uintptr_t Doors                    = 0x80; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel  = 0xA8;
inline constexpr std::uintptr_t CargoOpenWorkbenches     = 0xC0;
inline constexpr std::uintptr_t CargoExchangeWorkbenches = 0xC8;
inline constexpr std::uintptr_t LaunderingCableModel     = 0xD0;
}

namespace OutbuildingModel {
inline constexpr std::uintptr_t DescriptionModel         = 0x10;
inline constexpr std::uintptr_t CarGarage                = 0x38; // PlotCarGarageModel
inline constexpr std::uintptr_t StorageSlots             = 0x48;
inline constexpr std::uintptr_t Storages                 = 0x50;
inline constexpr std::uintptr_t ShelvingSlots            = 0x58;
inline constexpr std::uintptr_t Shelvings                = 0x60;
inline constexpr std::uintptr_t Doors                    = 0x80; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel  = 0x98;
inline constexpr std::uintptr_t CargoOpenWorkbenches     = 0xB0;
inline constexpr std::uintptr_t CargoExchangeWorkbenches = 0xB8;
inline constexpr std::uintptr_t CryptoWorkbenchModels    = 0xC0;
inline constexpr std::uintptr_t CargoProductionWorkbenches = 0xC8;
inline constexpr std::uintptr_t CargoChargeWorkbenches   = 0xD0;
}

namespace PlotCarGarageModel {
inline constexpr std::uintptr_t Cars = 0x10; // Dictionary<PlotCarSlotDescription, IPlotCarModel>
inline constexpr std::uintptr_t DescriptionModel = 0x18; // DescriptionModel<LocationGarageDescription<PlotCarSlotDescription>>
}

namespace PlotCarModel {
inline constexpr std::uintptr_t Data = 0x10; // PlotCarData
}

namespace PlotCarData {
inline constexpr std::uintptr_t IsVehicleSpawned = 0x20; // IPrimitiveData<bool>
inline constexpr std::uintptr_t Description = 0x28; // IPrimitiveData<CarDescription>
}

namespace CargoChargeWorkbenchesModel {
inline constexpr std::uintptr_t Models = 0x010; // Dictionary<slot description, CargoChargeWorkbenchModel>
}

namespace CargoChargeWorkbenchModel {
inline constexpr std::uintptr_t LocationDescription = 0x20;
inline constexpr std::uintptr_t CargoInventory = 0x40;
}

namespace CargoProductionWorkbenchModel {
inline constexpr std::uintptr_t LocationDescription = 0x20;
inline constexpr std::uintptr_t ResultCargoSlots = 0x60;
}

// Shared layout of LocationCargoChargeWorkbenchDescription and
// LocationCargoProductionWorkbenchDescription.
namespace LocationCargoWorkbench {
inline constexpr std::uintptr_t EntityIds = 0x18;
inline constexpr std::uintptr_t Position = 0x20;
inline constexpr std::uintptr_t ModelEntityId = 0x10; // in the EntityIds object
}

namespace CargoInventoryModel {
inline constexpr std::uintptr_t Slots = 0x10; // Dictionary<CargoInventorySlotDescription, CargoInventorySlotModel>
}

namespace CargoInventorySlotModel {
inline constexpr std::uintptr_t CargoData = 0x10;
}

namespace CargoData {
inline constexpr std::uintptr_t Description = 0x20; // IPrimitiveData<CargoDescription>
}

namespace CargoProductionWorkbenchResultCargoSlotModel {
inline constexpr std::uintptr_t Cargo = 0x18; // IPrimitiveModel<CargoDescription>
}

namespace CompoundWallModel {
inline constexpr std::uintptr_t DescriptionModel        = 0x10;
inline constexpr std::uintptr_t Doors                   = 0x28; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel = 0x068;
}

namespace DescriptionModelT {
inline constexpr std::uintptr_t Value = 0x10; // T* (the description ref)
}

namespace IdentifiedBase {
inline constexpr std::uintptr_t Id    = 0x10; // System.String
inline constexpr std::uintptr_t Index = 0x18; // int32
}

namespace DoorModelOffset {
inline constexpr std::uintptr_t State = 0x30; // DoorStateModel
}

namespace BuilderDoorModel {
inline constexpr std::uintptr_t DescriptionModel = 0x20; // DescriptionModel<LocationBuilderDoorDescription>
inline constexpr std::uintptr_t DoorModel = 0x28;
}

namespace DoorStateModelOffset {
inline constexpr std::uintptr_t _state = 0x10; // IPrimitiveData<DoorStateDescription>
}

namespace ContainerModel {
inline constexpr std::uintptr_t Id          = 0x10;
inline constexpr std::uintptr_t Description = 0x18; // LocationContainerDescription*
inline constexpr std::uintptr_t Position    = 0x28; // PositionModel*; xyz at +0x10
inline constexpr std::uintptr_t IsEmpty     = 0x38; // bool primitive wrapper
}

namespace LootModel {
inline constexpr std::uintptr_t Id        = 0x10;
inline constexpr std::uintptr_t Transform = 0x20; // TransformModel*
}

namespace TransformModel {
inline constexpr std::uintptr_t X = 0x10; // scalar position wrapper/float
inline constexpr std::uintptr_t Y = 0x18;
inline constexpr std::uintptr_t Z = 0x20;
inline constexpr std::uintptr_t Rx = 0x28; // rotation wrapper/float
inline constexpr std::uintptr_t Ry = 0x30;
inline constexpr std::uintptr_t Rz = 0x38;
}

namespace StaticLootObjectModel {
inline constexpr std::uintptr_t Description = 0x18; // V3 position at +0x30
}

namespace StaticLootObjectDescription {
inline constexpr std::uintptr_t LootItemFunc = 0x28; // Func<LootObjectItemDescription> delegate
}

namespace RandomLootObjectModel {
inline constexpr std::uintptr_t Item        = 0x18; // IPrimitiveData<LootObjectItemDescription>
inline constexpr std::uintptr_t Description = 0x20; // V3 position at +0x24
}

// LootObjectItemDescription (EnumItem) -> Func<InventoryItemDescription> at 0x20.
// Following it is what yields the tiered item id ("starh_m2") and its rarity.
namespace LootObjectItemDescriptionModel {
inline constexpr std::uintptr_t ItemDescriptionFunc = 0x20;
}

namespace LocationLootNodeDescriptionModel {
inline constexpr std::uintptr_t LootNodeDescriptionFunc = 0x28; // Func<LootNodeDescription>
inline constexpr std::uintptr_t Position                = 0x38;
}

namespace LocationContainerDescriptionModel {
inline constexpr std::uintptr_t ContainerDescriptionFunc = 0x28; // Func<ContainerDescription>
inline constexpr std::uintptr_t Position                 = 0x30;
}

namespace VehicleModel {
inline constexpr std::uintptr_t Transform      = 0x28;
inline constexpr std::uintptr_t CharacterOwner = 0x40; // VehicleOwnerModel*
inline constexpr std::uintptr_t OwnerRole      = 0x50; // IPrimitiveModel<PlayerRoleDescription>
inline constexpr std::uintptr_t Description    = 0x118;
}

namespace VehicleOwnerModel {
inline constexpr std::uintptr_t OwnerPublicId = 0x10; // IPrimitiveData<long>
inline constexpr std::uintptr_t EmptyPublicId = 0x18; // long sentinel
}

namespace VehicleTransformModel {
inline constexpr std::uintptr_t Position = 0x10; // primitive<Vector3> wrapper
}

namespace CarModel {
inline constexpr std::uintptr_t CharacterOwner = 0x30; // VehicleOwnerModel*
inline constexpr std::uintptr_t OwnerRole      = 0x48; // IPrimitiveModel<PlayerRoleDescription>
inline constexpr std::uintptr_t ControlOwner   = 0x50; // CarControlOwnerModel* (+0x18 = Driver)
inline constexpr std::uintptr_t Transform      = 0xC0;
inline constexpr std::uintptr_t Description    = 0x78;
}

namespace HelicopterModel {
inline constexpr std::uintptr_t Transform   = 0x70;
inline constexpr std::uintptr_t Description = 0x48;
}

namespace GrenadeModel {
inline constexpr std::uintptr_t Description = 0x18;
inline constexpr std::uintptr_t Transform   = 0x30; // GrenadeTransformModel*
inline constexpr std::uintptr_t RemoveTs    = 0x68; // IPrimitiveModel<long>
}

namespace GrenadeTransformModel {
inline constexpr std::uintptr_t Position = 0x18; // inline V3
}

namespace GrenadeEntityModel {
inline constexpr std::uintptr_t ServerModel = 0x18; // GrenadeModel
inline constexpr std::uintptr_t ClientModel = 0x20; // GrenadeClientModel
}

namespace GrenadeClientModel {
inline constexpr std::uintptr_t Position = 0x20; // SetMovementModel
}

// ------------------------------------------------------------------
// Extra world / valuable models (new metadata dump)
// Positions are inline Vector3 fields inside the description model.
// ------------------------------------------------------------------
namespace LootNodeModel {
inline constexpr std::uintptr_t Description         = 0x10;
inline constexpr std::uintptr_t DescriptionPosition = 0x018;
}

namespace SafeDoorModel {
inline constexpr std::uintptr_t _isUnlocked         = 0x10; // IPrimitiveData<bool>
inline constexpr std::uintptr_t _unlockEndTs        = 0x18; // IPrimitiveData<long>
inline constexpr std::uintptr_t Description         = 0x28;
inline constexpr std::uintptr_t DescriptionPosition = 0x020;
inline constexpr std::uintptr_t ShouldSwitchState   = 0x30; // bool
}

namespace StorageBoxModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x20;
inline constexpr std::uintptr_t DescriptionPosition = 0x028;
}

namespace ShelvingModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x18;
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
}

namespace LocationFurnitureDescription {
inline constexpr std::uintptr_t Description = 0x18; // StorageDescription or ShelvingDescription
}

namespace CollectionTableModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x10;
inline constexpr std::uintptr_t DescValue           = 0x10; // LocationCollectionTableDescription
inline constexpr std::uintptr_t Position            = 0x20; // Vector3
inline constexpr std::uintptr_t Orientation         = 0x028; // Vector3
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
inline constexpr std::uintptr_t RewardModel         = 0x30;
}

namespace PlotContainerModel {
inline constexpr std::uintptr_t Description         = 0x10;
inline constexpr std::uintptr_t DescriptionPosition = 0x50;
}

namespace CashLootNodeModel {
inline constexpr std::uintptr_t CashAmountData      = 0x10; // CashAmountData -> +0x18 _value
inline constexpr std::uintptr_t Description         = 0x18; // LocationCashLootNodeDescription
inline constexpr std::uintptr_t DescriptionPosition = 0x018;
inline constexpr std::uintptr_t Position            = 0x010;
}

namespace SettlementCashModel {
inline constexpr std::uintptr_t Data                = 0x10; // SettlementCashPublicData
inline constexpr std::uintptr_t Description         = 0x18; // LocationSettlementCashDescription
inline constexpr std::uintptr_t DescriptionPosition = 0x1C;
inline constexpr std::uintptr_t EntityId            = 0x10; // int32
inline constexpr std::uintptr_t TaxEntityId         = 0x14; // int32
inline constexpr std::uintptr_t ConquestEntityId    = 0x18; // int32
inline constexpr std::uintptr_t CashPoint           = 0x1C; // Vector3
inline constexpr std::uintptr_t TaxPoint            = 0x28; // Vector3
inline constexpr std::uintptr_t ConquestPoint       = 0x34; // Vector3
}

namespace SettlementCashPublicData {
inline constexpr std::uintptr_t TaxCashAmount       = 0x28; // IntData -> +0x18 _value
inline constexpr std::uintptr_t CashAmount          = 0x50; // IntData -> +0x18 _value
}

namespace MoneyWorkbenchModel {
inline constexpr std::uintptr_t Data                = 0x10; // MoneyWorkbenchData
inline constexpr std::uintptr_t DescriptionModel    = 0x20; // DescriptionModel<LocationMoneyWorkbenchDescription>
inline constexpr std::uintptr_t DescValue           = 0x10; // LocationMoneyWorkbenchDescription
inline constexpr std::uintptr_t Position            = 0x20; // Vector3
inline constexpr std::uintptr_t Orientation         = 0x028; // Vector3
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
}

namespace MoneyWorkbenchData {
inline constexpr std::uintptr_t DirtyAmount         = 0x20; // CashAmountData -> +0x18 _value
inline constexpr std::uintptr_t CleanAmount         = 0x28; // CashAmountData -> +0x18 _value
}

namespace CashAmountData {
inline constexpr std::uintptr_t Value               = 0x18; // int32
}

namespace VehicleLootModel {
inline constexpr std::uintptr_t Id               = 0x10;
inline constexpr std::uintptr_t SpawnTickIndex   = 0x18;
inline constexpr std::uintptr_t Transform        = 0x20;
inline constexpr std::uintptr_t InteractPosition = 0x28;
inline constexpr std::uintptr_t HasCargo         = 0x38; // IPrimitiveModel<bool>
inline constexpr std::int64_t RemoveDelayMs      = 300'000; // VehicleLootDescription.LootRemoveDelay
}

namespace CargoModel {
inline constexpr std::uintptr_t Id               = 0x18;
inline constexpr std::uintptr_t SpawnTickIndex   = 0x20;
inline constexpr std::uintptr_t Description      = 0x28; // CargoDescription (EnumItem -> Identified)
inline constexpr std::uintptr_t Transform        = 0x30; // TransformModel with scalar coordinate wrappers
inline constexpr std::uintptr_t InteractPosition = 0x38;
}

// CargoEntityModel and VehicleLootEntityModel share these fields.
namespace DropEntityModel {
inline constexpr std::uintptr_t Id          = 0x10;
inline constexpr std::uintptr_t ServerModel = 0x18;
inline constexpr std::uintptr_t ClientModel = 0x20;
}

namespace DropClientModel {
inline constexpr std::uintptr_t DataState = 0x10;
inline constexpr std::uintptr_t Position = 0x20; // SetMovementModel
}

namespace EntityDataStateModel {
inline constexpr std::uintptr_t HasDataForDraw = 0x10;
}

namespace SetMovementModel {
inline constexpr std::uintptr_t Position = 0x10; // inline XYZ floats
}

// CargoDescription is an EnumItem (id string at IdentifiedBase::Id) that also
// carries the game's own coin values for that cargo type.
namespace BuildingCargoModel {
inline constexpr std::uintptr_t Description = 0x18; // LocationStaticCargoDescription / LocationRandomCargoDescription
}

namespace LocationStaticCargoDescriptionModel {
inline constexpr std::uintptr_t Position            = 0x24; // inline Vector3
inline constexpr std::uintptr_t CargoDescriptionFunc = 0x30; // Func<CargoDescription>
}

namespace CargoDescriptionModel {
inline constexpr std::uintptr_t Rare                 = 0x20; // RarityItem (int enum)
inline constexpr std::uintptr_t ArrestCoinsReward    = 0x30; // int32
inline constexpr std::uintptr_t ExchangeCoinsReward  = 0x34; // int32
}

// RarityItem: 0 none, 1 Common, 2 Uncommon, 3 Rare, 4 Epic, 5 Legendary, 6 Exotic.
namespace InventoryItemDescriptionModel {
inline constexpr std::uintptr_t WeaponFunc            = 0x50;
inline constexpr std::uintptr_t AmmoFunc              = 0x68;
inline constexpr std::uintptr_t Rarity               = 0x30; // RarityItem (int enum)
inline constexpr std::uintptr_t BasePriceFunc        = 0x78; // Func<int>
inline constexpr std::uintptr_t SellPriceModifierFunc = 0x80; // Func<InventoryItemSellPriceModifier>
inline constexpr std::uintptr_t SellPriceFunc        = 0x88; // Func<int> - the price the game pays
inline constexpr std::uintptr_t Durability            = 0x90;
inline constexpr std::uintptr_t HasDurability         = 0x94;
}

namespace AmmoDescription {
inline constexpr std::uintptr_t BasePrice             = 0x20;
inline constexpr std::uintptr_t SellPriceModifierFunc = 0x28;
}

namespace WeaponDescription {
inline constexpr std::uintptr_t AmmoFunc              = 0x98;
}

namespace InventoryItemSellPriceModifierModel {
inline constexpr std::uintptr_t Modifier = 0x20; // float
}

namespace PlotLootModel {
inline constexpr std::uintptr_t Position = 0x18; // SetPositionModel
inline constexpr std::uintptr_t RemoveTs = 0x20;
}

namespace FurnitureLootModel {
inline constexpr std::uintptr_t Position       = 0x18; // SetPositionModel
inline constexpr std::uintptr_t SpawnTickIndex = 0x28;
inline constexpr std::int64_t LifetimeMs       = 120'000; // FurnitureLootDescription.Lifetime
}

namespace BuildingLootModel {
inline constexpr std::uintptr_t Position = 0x18; // IPositionModel
inline constexpr std::uintptr_t RemoveTs = 0x30;
inline constexpr std::int64_t InactiveRemoveTs = 1'767'225'600'000; // ReplicationUtil.MinTs
}

// ------------------------------------------------------------------
// ------------------------------------------------------------------
// Verified player state, inventory, currency & experimental writes
// ------------------------------------------------------------------
namespace WeaponReloadModel {
inline constexpr std::uintptr_t State = 0x10; // ReferenceData -> +0x18 non-null when reloading
inline constexpr std::uintptr_t EndTs = 0x18; // TimestampData (+0x18 i64)
}

namespace KnockdownModel {
inline constexpr std::uintptr_t EndTs           = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsKnockedForward = 0x18; // BoolData (+0x18 u8)
}

namespace KnockdownLeaveStateModel {
inline constexpr std::uintptr_t IsActive = 0x10; // bool (plain stored field)
}

namespace CoinsByDataModel {
inline constexpr std::uintptr_t Data  = 0x10; // IntData (+0x18 i32)
inline constexpr std::uintptr_t Value = 0x010;
}

namespace RobberInventoryCostModel {
// 2026-12-18: CharacterInventory and VehicleInventory were split into
// Cash/Items; the two aggregate members are gone and the block is now five
// contiguous int32 starting at +0x10 (see Inventory.cpp).
inline constexpr std::uintptr_t CharacterEquip           = 0x10;
inline constexpr std::uintptr_t CharacterInventoryCash   = 0x14;
inline constexpr std::uintptr_t CharacterInventoryItems  = 0x18;
inline constexpr std::uintptr_t VehicleInventoryCash     = 0x1C;
inline constexpr std::uintptr_t VehicleInventoryItems    = 0x20;
}

namespace EquipSlotsModel {
inline constexpr std::uintptr_t Models            = 0x10; // Dictionary<EquipSlotDescription, EquipSlotModel>
inline constexpr std::uintptr_t SlotDescriptionId = 0x10;
inline constexpr std::uintptr_t ItemModel         = 0x18;
inline constexpr std::uintptr_t DurabilityModel   = 0x20;
}

namespace PocketsModel {
inline constexpr std::uintptr_t Slots      = 0x20; // -> +0x10 Dictionary<PocketSlotDescription, PocketSlotModel>
inline constexpr std::uintptr_t Models     = 0x10;
inline constexpr std::uintptr_t ItemModel  = 0x18;
inline constexpr std::uintptr_t StackModel = 0x20;
}

namespace InitArmorModel {
inline constexpr std::uintptr_t HasArmor = 0x10; // BoolData (+0x18)
inline constexpr std::uintptr_t Amount   = 0x18; // IntData (+0x18)
}

namespace StaminaModel {
inline constexpr std::uintptr_t Amount            = 0x18; // IntData (+0x18)
inline constexpr std::uintptr_t DecreaseDirection = 0x20; // BoolData (+0x18)
inline constexpr std::uintptr_t Config            = 0x28; // BattleCharacterStaminaConfig
inline constexpr std::uintptr_t ConfigWaste       = 0x10; // float
inline constexpr std::uintptr_t ConfigRecovery    = 0x028; // float
}

namespace BattleCharacterConfig {
inline constexpr std::uintptr_t SprintCooldownTime        = 0x70; // float
inline constexpr std::uintptr_t MaxSprintAngleDot         = 0x78; // float
inline constexpr std::uintptr_t EmptyHandsCharacterSpeed  = 0x90;
inline constexpr std::uintptr_t CargoCharacterSpeed       = 0x98;
}

namespace SprintModel {
inline constexpr std::uintptr_t TransitionTime = 0x28; // float
inline constexpr std::uintptr_t CooldownTime   = 0x30; // float
}

namespace CrouchModel {
inline constexpr std::uintptr_t TransitionTime = 0x20; // float
}

namespace InventoryProgressItemModel {
inline constexpr std::uintptr_t Progress    = 0x10; // float
inline constexpr std::uintptr_t ReloadEndTs = 0x18; // i64
}

namespace InventoryIntentionModel {
inline constexpr std::uintptr_t Now    = 0x010; // SetNow -> +0x10 i64 _time (ms)
inline constexpr std::uintptr_t TimeMs = 0x10;
}

namespace ProlongedInteractionDialogModel {
inline constexpr std::uintptr_t Progress = 0x18; // float
}

namespace ProlongedInteractionModel {
inline constexpr std::uintptr_t EntityId = 0x10; // IPrimitiveData<int> (_value at +0x18)
inline constexpr std::uintptr_t EndTs    = 0x18; // IPrimitiveData<long> / TimestampData (_value at +0x18)
inline constexpr std::uintptr_t DataValue = 0x18; // BasePrimitiveData<T>._value
}

namespace DelayedUseActionModel {
inline constexpr std::uintptr_t StartTs = 0x18; // float
inline constexpr std::uintptr_t Action  = 0x20; // System.Action*
inline constexpr std::uintptr_t EndTs   = 0x28; // float
}

namespace AutoLootAfterBreakModel {
inline constexpr std::uintptr_t AutoLootEntityId = 0x10; // int
inline constexpr std::uintptr_t AutoLootEndTs    = 0x28; // float
}

namespace InventoryDialogModel {
inline constexpr std::uintptr_t CurrentInventoryModel = 0x18;
}

namespace CurrentInventoryModel {
inline constexpr std::uintptr_t Type                 = 0x10; // InventoryDialogType (int32)
inline constexpr std::uintptr_t RevealContainerModel = 0x18; // IRevealContainerModel
}

namespace ScreensUpdater {
inline constexpr std::uintptr_t ScreensModel  = 0x18;
inline constexpr std::uintptr_t DisposeModels = 0x030; // Dictionary<IScreenModel, ValueTuple<IUpdater, IDisposable>>
inline constexpr std::uintptr_t EntryStride   = 0x20; // hash(4), next(4), key(8), updater(8), disposable(8)
inline constexpr std::uintptr_t EntryKey      = 0x08;
inline constexpr std::uintptr_t EntryUpdater  = 0x10;
}

namespace ScreensModel {
inline constexpr std::uintptr_t Stack = 0x10; // List<IScreenModel>
}

namespace BattleScreensUpdater {
inline constexpr std::uintptr_t BattleModel = 0x20;
inline constexpr std::uintptr_t Updaters    = 0x28; // List<IUpdater>
}

namespace LootDialogUpdaters {
// InventoryContainerDialogUpdater and its external inventory updaters.
inline constexpr std::uintptr_t Updaters = 0x20; // List<IUpdater>
inline constexpr std::uintptr_t ContainerBattleModel = 0x028;
}

namespace InventoryCellsRevealUpdater {
inline constexpr std::uintptr_t Updaters             = 0x20; // List<IUpdater>
inline constexpr std::uintptr_t RevealContainerModel = 0x28; // IRevealContainerModel
inline constexpr std::uintptr_t ViewDescriptions     = 0x30; // InventoryRevealViewDescriptions
inline constexpr std::uintptr_t IsActive             = 0x40; // bool
}

namespace InventoryCellsRevealSlotUpdater {
inline constexpr std::uintptr_t Model                      = 0x20; // IRevealContainerModel
inline constexpr std::uintptr_t ViewDescriptions           = 0x28; // InventoryRevealViewDescriptions
inline constexpr std::uintptr_t InventoryView              = 0x30; // ScrolledCellsUiView
inline constexpr std::uintptr_t SlotIndex                   = 0x58; // int32
inline constexpr std::uintptr_t Content                     = 0x70; // IDisposableContent<InventoryCellsRevealView>
inline constexpr std::uintptr_t CurrentItem                 = 0x78; // InventoryItemDescription
inline constexpr std::uintptr_t State                      = 0x80; // int32: 0=Close, 1=Scan, 2=Preview, 3=Open
inline constexpr std::uintptr_t ScanDuration               = 0x84; // float
inline constexpr std::uintptr_t ShineDurationHasValue      = 0x88; // bool (Nullable<float>.hasValue)
inline constexpr std::uintptr_t ShineDurationValue         = 0x088; // float (Nullable<float>.value)
inline constexpr std::uintptr_t IconRevealDurationHasValue = 0x90; // bool (Nullable<float>.hasValue)
inline constexpr std::uintptr_t IconRevealDurationValue    = 0x090; // float (Nullable<float>.value)
inline constexpr std::uintptr_t ScanEndTime                = 0x98; // float
inline constexpr std::uintptr_t ShineEndTime               = 0x9C; // float
inline constexpr std::uintptr_t IconRevealEndTime          = 0xA0; // float
}

namespace InventoryCellsRevealView {
inline constexpr std::uintptr_t PooledContentValue = 0x18; // closed generic wrapper
inline constexpr std::uintptr_t RectTransform      = 0x20;
}

namespace ScrolledCellsUiView {
inline constexpr std::uintptr_t ScrollRect = 0x20;
inline constexpr std::uintptr_t ScrollToSlotViewport = 0x28;
}

namespace UiScrollRect {
inline constexpr std::uintptr_t Viewport = 0x40;
}

namespace InventoryRevealViewDescriptions {
// Inherits ScriptableObject (m_CachedPtr at +0x10); _list is at +0x18.
inline constexpr std::uintptr_t List               = 0x18; // List<Pair> _list
inline constexpr std::uintptr_t TimeToOneCellBorder = 0x58; // float on InventoryRevealViewDescriptions
inline constexpr std::uintptr_t Stride             = 0x18; // sizeof(Pair): _id(0x0), Rarity(0x8), Description(0x10)
inline constexpr std::uintptr_t PairDesc           = 0x020; // Pair -> RevealViewDescription*
inline constexpr std::uintptr_t ShineView          = 0x040; // inline RevealShineFxSettings on RevealViewDescription
inline constexpr std::uintptr_t ShineDuration      = 0x058; // RevealShineFxSettings.Duration (desc + 0x40)
inline constexpr std::uintptr_t IconView           = 0x048; // inline IconRevealFxSettings on RevealViewDescription
inline constexpr std::uintptr_t IconDuration       = 0x058; // IconRevealFxSettings.Duration (desc + 0x68)
}

namespace RadiusInteractEntityModel {
inline constexpr std::uintptr_t PositionModel = 0x10; // XYZ at +0x10..+0x18
}

namespace SecurityAlarmModel {
inline constexpr std::uintptr_t AlarmTs      = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsAlarm      = 0x18; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t IsHacked     = 0x20; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t Description  = 0x28;
inline constexpr std::uintptr_t DescEntityId = 0x028; // LocationSecurityAlarmDescription
}

namespace SecurityPanelModel {
inline constexpr std::uintptr_t IsHacked    = 0x10; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t Description = 0x18; // LocationPanelDescription
inline constexpr std::uintptr_t DescPos     = 0x018; // Vector3
}

// Kept: workbench/trader description holders are plain classes the dump no
// longer names; nothing consumed them, they stay for read fallbacks.
namespace WorkbenchWorldModels {
inline constexpr std::uintptr_t CryptoIsActive          = 0x20; // Primitive<bool>
inline constexpr std::uintptr_t CryptoDescription       = 0x30;
inline constexpr std::uintptr_t CargoOpenDescription    = 0x18; // InteractPoint at +0x38
inline constexpr std::uintptr_t CargoOpenInteractPoint  = 0x38;
inline constexpr std::uintptr_t ArchitectDescription    = 0x10; // Position at +0x14
inline constexpr std::uintptr_t ArchitectDescPos        = 0x14;
}

namespace TraderDescriptions {
inline constexpr std::uintptr_t CargoSellerPos       = 0x28; // LocationCargoSellerDescription
inline constexpr std::uintptr_t BarterTraderPos      = 0x30; // LocationBarterTraderDescription
inline constexpr std::uintptr_t BuyerDescription     = 0x18; // BuyerModel -> Desc -> +0x2C
inline constexpr std::uintptr_t BuyerDescPos         = 0x2C;
inline constexpr std::uintptr_t LaundererInteract    = 0x24; // LocationCharacterLaunderingDescription
inline constexpr std::uintptr_t CashWithdrawalPoint  = 0x1C; // LocationCashWithdrawalDescription
inline constexpr std::uintptr_t BankManagerPoint     = 0x18; // LocationBankManagerDescription
}

namespace AccessEntityModel {
inline constexpr std::uintptr_t InteractPositionModel = 0x20; // XYZ at +0x10
inline constexpr std::uintptr_t PositionModel         = 0x28; // XYZ at +0x10
inline constexpr std::uintptr_t AccessStateModel      = 0x30;
inline constexpr std::uintptr_t AccessGranted         = 0x18; // BoolData (+0x18 u8)
}

namespace DoorModel {
inline constexpr std::uintptr_t State               = 0x30; // DoorStateModel -> 0x10 RefData -> 0x18 Desc -> 0x10 Id
inline constexpr std::uintptr_t Position            = 0x38; // PositionModel (XYZ +0x10)
inline constexpr std::uintptr_t OpenCloseRequest    = 0x48;
inline constexpr std::uintptr_t StateChangeCooldown = 0x58; // +0x10 TimestampData (+0x18 i64)
}

namespace LocationDoorModel {
inline constexpr std::uintptr_t UnlockState     = 0x28; // PrimitiveModel or direct ReferenceData
inline constexpr std::uintptr_t UnlockStateValue = 0x028; // direct ReferenceData fallback
inline constexpr std::uintptr_t Description     = 0x30; // LocationDoorDescription
inline constexpr std::uintptr_t DescWorldPos    = 0x30; // Vector3
inline constexpr std::uintptr_t InnerDoorModel  = 0x38;
}

// Kept: timed-entity and delayed-use wrappers were folded away; the offsets are
// unchanged and only read behind class checks.
namespace TimedEntityModels {
inline constexpr std::uintptr_t UnlockTime = 0x18; // UnlockEntityModel (i64 ms)
inline constexpr std::uintptr_t CastTime   = 0x18; // BreachEntityModel (i64 ms)
}

// Spawn message declarations (metadata only; no live invocation path)
// ------------------------------------------------------------------
namespace SetInventoryItemCheatMessage {
inline constexpr std::uintptr_t Rva = 0x42AD660;
inline constexpr std::uintptr_t SlotSource      = 0x20;
inline constexpr std::uintptr_t InventorySlot   = 0x28;
inline constexpr std::uintptr_t EquipSlot       = 0x30;
inline constexpr std::uintptr_t PocketSlot      = 0x38;
inline constexpr std::uintptr_t Item            = 0x40;
inline constexpr std::uintptr_t Count           = 0x48;
inline constexpr std::uintptr_t Ammo            = 0x50;
inline constexpr std::uintptr_t Durability      = 0x58;
inline constexpr std::uintptr_t CumulativePoints = 0x60;
inline constexpr std::uintptr_t EntityId        = 0x68;
}

namespace CheatFillExternalInventoryMessage {
inline constexpr std::uintptr_t Rva  = 0x4297F80;
inline constexpr std::uintptr_t Item = 0x28;
}

namespace CheatAddCoinsMessage {
inline constexpr std::uintptr_t Rva    = 0x4269790;
inline constexpr std::uintptr_t Amount = 0x20;
}

// ------------------------------------------------------------------
// Read consistency / session recovery
// ------------------------------------------------------------------
namespace Read {
inline constexpr std::uint64_t ScatterFlags = 0x121;

inline constexpr std::uint64_t RefreshTlbPartial    = 0x2001000400000000ull;
inline constexpr std::uint64_t RefreshTlbFull       = 0x2001080000000000ull;
inline constexpr std::uint64_t RefreshMemory        = 0x2001100000000000ull;
inline constexpr std::uint64_t RefreshSpecificProcess = 0x2002000300000000ull;

inline constexpr std::uint32_t PartialRefreshIntervalMs = 250;
inline constexpr std::uint32_t RecoveryRefreshMinMs     = 500;
inline constexpr std::uint32_t SceneRetryStartMs        = 100;
inline constexpr std::uint32_t SceneRetryMaxMs          = 1000;
inline constexpr std::uint32_t PersistentFailureMs      = 5000;
inline constexpr std::uint32_t ReconnectRetryMs         = 2000;
}

// ------------------------------------------------------------------
// Verified accessor RVAs. These are useful for fingerprint checks; the
// overlay reads memory directly and does not call into the game.
// STALE since 2026-12-18 (GameAssembly shifted). Only VerifyAccessors() consumes
// them and its result is advisory, so a stale block cannot break a read path.
// ------------------------------------------------------------------
namespace AccessorRva {
inline constexpr std::uintptr_t LoadedClassTable = 0x6E7360;
inline constexpr std::uintptr_t FieldsIterator  = 0x72BEE0;
inline constexpr std::uintptr_t MethodsIterator = 0x72CAE9;
inline constexpr std::uintptr_t ClassName       = 0x6460;
inline constexpr std::uintptr_t ClassNamespace  = 0x6470;
inline constexpr std::uintptr_t StaticFields    = 0x2110;
inline constexpr std::uintptr_t InstanceSize    = 0x72C5A0;
inline constexpr std::uintptr_t ClassFlags      = 0x6F9590;
inline constexpr std::uintptr_t FieldOffset     = 0x6DD930;
inline constexpr std::uintptr_t FieldType       = 0x2B8210;
inline constexpr std::uintptr_t MethodToken     = 0x3ABE0;
inline constexpr std::uintptr_t MethodParamCount = 0x6E6BB0;
inline constexpr std::uintptr_t MethodReturnType = 0xCA60;
inline constexpr std::uintptr_t TypeCode        = 0x73E360;
}

// TypeInfo pointer RVAs, dump-derived from build 27506826 (upload mxt3atnz).
// Runtime class identity checks guard their use. BattleModel and related
// entries remain fallbacks for sessions where the Game root has not been
// located yet.
//
// 2026-12-18: the whole table moved into the 0x74xxxxxx range; every value below
// is pinned to the dump, so a re-pin of the binary means re-running
// tools/sdk/fetch_dump.py + check_offsets.py --all.
inline constexpr const char* kDumpProvenance =
    "HyperSDK rob-run upload mxt3atnz-463396, build 27506826, metadata v39, sha 4d66edc6";
namespace TypeInfo {
inline constexpr std::uintptr_t UnityCamera                = 0x74949F0;
inline constexpr std::uintptr_t BattleModel                = 0x745E278;
inline constexpr std::uintptr_t BattleEntitiesModel        = 0x745AB40;
inline constexpr std::uintptr_t BattleEntitiesUpdater      = 0x745AFA0;
inline constexpr std::uintptr_t BattleCharacterEntityModel = 0x74548F0;
inline constexpr std::uintptr_t PlayerEntityModel          = 0x744B220;
inline constexpr std::uintptr_t BattleCameraModel          = 0x74522E0;
inline constexpr std::uintptr_t ClientCharacterSlotsModel  = 0x7508550;
inline constexpr std::uintptr_t GlobalModel                = 0x74B8748;
inline constexpr std::uintptr_t WorldEntitiesModel         = 0x74D4688;
inline constexpr std::uintptr_t BattleCharacterModel       = 0x7455A90;
inline constexpr std::uintptr_t GameModel                  = 0x74B1C68;
inline constexpr std::uintptr_t GameModels                 = 0x74B1DE8;
inline constexpr std::uintptr_t Game                      = 0x74B0D90;
inline constexpr std::uintptr_t CinemachineCore            = 0x74EBFF0;
inline constexpr std::uintptr_t EnvironmentPresetsDescription = 0x7489268; // class is now Models.References.EnvironmentPreset
inline constexpr std::uintptr_t EnvironmentPresets         = EnvironmentPresetsDescription;
inline constexpr std::uintptr_t BattleDistancesConfigs    = 0x745A858;
inline constexpr std::uintptr_t InventorySlot              = 0x744FF28;
inline constexpr std::uintptr_t CumulativeCargoDescriptions = 0x743A758;
inline constexpr std::uintptr_t StorageDescriptions         = 0x74344F8;
inline constexpr std::uintptr_t ShelvingDescriptions         = 0x74FD0B8;
inline constexpr std::uintptr_t BlindedEffect              = 0x7471BE8;
}

// ------------------------------------------------------------------
// 2026-12-10 patch: engine-render entry points (recorded for reference,
// NOT consumed by code - the overlay installs no render hooks; grep for
// these RVAs in CameraFinder.*/RobRunCamera.* finds no consumer).
//   Camera.Render (GameAssembly RVA)      = 0x6237880
//   endContextRendering field offset      = +0x28
// ------------------------------------------------------------------

} // namespace rr
