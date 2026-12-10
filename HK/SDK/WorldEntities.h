#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "../Misc/Vector.h"

namespace RobRunMemory { struct DictEntry; }

namespace RobRunWorld {

enum class Kind {
    Container,
    Loot,
    StaticLoot,
    RandomLoot,
    Vehicle,
    Car,
    Helicopter,
    Grenade,
    LootNode,
    SafeDoor,
    StorageBox,
    Shelving,
    CollectionTable,
    PlotContainer,
    DroppedBag,
    VehicleLoot,
    Cargo,
    CargoBush,
    CargoCrystal,
    CargoDrug,
    CargoCash,
    CargoExchange,
    CargoBox,
    CargoGoods,
    PlotLoot,
    FurnitureLoot,
    BuildingLoot,
    CashLootNode,
    SettlementCash,
    MoneyWorkbench,
    SecurityAlarm,
    LocationSecurityAlarm,
    SecurityPanel,
    MetalDetector,
    FirstAidCabinet,
    CryptoWorkbench,
    VehicleTrunk,
    DrugWorkbench,
    DefenseBlock
};

struct DespawnTimer {
    std::int64_t gameDeadlineMs = 0;
    std::uint64_t localDeadlineMs = 0; // GetTickCount64 deadline
};

struct Entity {
    int id = 0;
    Kind kind = Kind::Container;
    Vector3 position{};
    bool hasEmptyFlag = false;
    bool empty = false;
    std::string label;
    int cashAmount = 0;
    bool hasCashAmount = false;
        bool inVehicle = false;     // contents of a vehicle trunk
        bool inTable = false;       // contents of a container or grow table
    int dirtyCash = 0;
    int cleanCash = 0;
    int value = 0;              // game-native value (cargo coin reward), 0 if none
    bool hasValue = false;
    int rarity = -1;            // RarityItem enum from the description: 0 none, 1..6 tiers
    float yaw = 0.f;
    bool hasYaw = false;
    bool isActiveSmoke = false;
    DespawnTimer despawn;
};

enum class KeyDoorGroup { Gold, Purple };
enum class KeyDoorStatus { Unknown, Locked, Unlocked };

struct KeyDoorVisibility {
    bool gold = false;
    bool purple = false;

    bool Shows(KeyDoorGroup group) const { return group == KeyDoorGroup::Gold ? gold : purple; }
};

struct KeyDoor {
    int entityId;
    Vector3 position;
    const char* name;
    KeyDoorGroup group;
    KeyDoorStatus status;
    std::uint64_t lastSeenMs = 0;
    KeyDoorStatus lastSeenStatus = KeyDoorStatus::Unknown;
    bool present = true;
    bool lockStateReplicated = false;
};

struct State {
    bool valid = false;
    std::vector<Entity> entities;
    std::vector<KeyDoor> keyDoors;
    std::uint64_t keyDoorsReadMs = 0;
    int containers = 0;
    int loots = 0;
    int vehicles = 0;
    int grenades = 0;
    int valuables = 0;
    int alarms = 0;
    int workbenches = 0;
    int firstAid = 0;
    int drugWorkbenches = 0;
    int defenseBlocks = 0;
    std::uintptr_t worldPtr = 0;

    void CarryKeyDoorHistory(const State& previous);
    void StabilizeDespawnTimers(const State& previous);

    KeyDoorStatus KeyDoorStatusAt(const KeyDoor& door, std::uint64_t nowMs) const
    {
        constexpr std::uint64_t maxAgeMs = 2000;
        return nowMs >= keyDoorsReadMs && nowMs - keyDoorsReadMs < maxAgeMs
            ? door.status : KeyDoorStatus::Unknown;
    }

    KeyDoorStatus KeyDoorMapStatusAt(const KeyDoor& door, std::uint64_t nowMs) const
    {
        return door.lockStateReplicated ? KeyDoorStatusAt(door, nowMs) : KeyDoorStatus::Unknown;
    }
};

const char* KeyDoorStatusText(KeyDoorStatus status);

struct GrenadeSample {
    int id = 0;
    std::uintptr_t model = 0;
    std::uintptr_t transform = 0;
    std::uintptr_t description = 0;
    Vector3 position{};
    float effectRadius = 0.f;
    std::optional<Vector3> contact;
    bool settled = false;
};

struct GrenadeContactLayout {
    std::uintptr_t flyPhysics = 0;
    std::uintptr_t isSleeping = 0;
    std::uintptr_t clientCollision = 0;
    std::uintptr_t hasCollision = 0;
    std::uintptr_t collisionPoint = 0;
};

std::uintptr_t FindWorldEntities(std::uintptr_t battleModel, std::uintptr_t battleEntities);
bool ReadGrenadeSamples(std::uintptr_t world, const std::vector<RobRunMemory::DictEntry>& entities,
    GrenadeContactLayout& layout, std::vector<GrenadeSample>& out, std::size_t& discovered);
float ReadGrenadeEffectRadius(std::uintptr_t description);

enum class WorkbenchKind { GrowthTable, LabFreezer, ChemicalReactor, CargoOpen, CargoExchange };

struct WorkbenchCargo {
    std::string id;
    int rarity = 0;
    int count = 0;
};

struct ObservedCargoSlot {
    std::string key;
    std::optional<WorkbenchCargo> item;
};

struct PlantProgress {
    int slot = -1;
    std::string slotKey;
    std::string id;
    int points = -1;
    int target = 0;
    bool ready = false;
    int rarity = 0;
};

struct WorkbenchInfo {
    WorkbenchKind kind = WorkbenchKind::GrowthTable;
    std::string slotKey;
    int entityId = -1;
    Vector3 position{};
    bool hasPosition = false;
    bool contentsAvailable = false;
    std::vector<WorkbenchCargo> cargo;
    std::vector<ObservedCargoSlot> observedSlots;
    std::uint64_t readyAtMs = 0; // Local monotonic deadline
    std::uint64_t timerObservedAtMs = 0;
    int outputsLeft = -1;
    int processingCount = 0;
    std::vector<PlantProgress> plants;
};

struct FurnitureSlot {
    std::string key;
    std::string slotKey;
    std::string itemId;
    bool shelving = false;
    bool occupancyAvailable = false;
    bool occupied = false;
    int entityId = -1;
    Vector3 position{};
    bool hasPosition = false;
    bool contentsAvailable = false;
    std::vector<WorkbenchCargo> cargo;
    std::vector<ObservedCargoSlot> observedSlots;
};

struct MoneyTableInfo {
    int entityId = -1;
    Vector3 position{};
    bool hasPosition = false;
    int dirty = -1;
    int clean = -1;
    bool activityAvailable = false;
    bool active = false;
    bool countersAvailable = false;
    std::vector<std::string> counters;
    std::uint64_t readyAtMs = 0;
    std::uint64_t timerObservedAtMs = 0;
    bool timerLastSeen = false;
};

enum class GarageSlotState { Unavailable, Empty, Parked, Spawned };

struct GarageSlot {
    int number = 0;
    GarageSlotState state = GarageSlotState::Unavailable;
    std::string carId;
};

struct CarGarageInfo {
    bool slotsAvailable = false;
    std::vector<GarageSlot> slots;
};

// House / plot info shared by the popup and the 3D overlay.
struct BuildingInfo {
    std::string name;
    std::string slotKey;
    bool hasDefense = false;
    bool defenseAvailable = false;
    bool doorsAvailable = false;
    bool moneyTableAvailable = false;
    bool isRaided = false;
    std::int64_t raidLockTs = 0;
    int doorCount = 0;
    int doorsOpen = 0;
    bool isWorkbenchRoom = false;
    bool workbenchesUnavailable = false;
    std::vector<WorkbenchInfo> workbenches;
    bool furnitureUnavailable = false;
    std::vector<FurnitureSlot> furniture;
    std::optional<MoneyTableInfo> moneyTable;
    std::optional<CarGarageInfo> carGarage;
};

struct PlotInfo {
    int plotId = 0;
    Vector3 position{};
    std::optional<std::uint64_t> ownerPublicId;
    std::string ownerName;
    std::string ownerClan;
    std::string ownerClanTag;
    int slotIndex = -1;
    bool workbenchesScanned = false;
    bool workbenchesUnavailable = false;
    std::uint64_t observedAtMs = 0;
    bool lastSeen = false;
    bool mainBuildingAvailable = false;
    bool compoundWallAvailable = false;
    bool outbuildingsAvailable = false;
    BuildingInfo mainBuilding;
    BuildingInfo compoundWall;
    std::vector<BuildingInfo> outbuildings;
};

struct PlotState {
    bool valid = false;
    std::vector<PlotInfo> plots;
    void Remember(const PlotState& live, std::uint64_t nowMs);
};

struct ProbeField {
    std::string name;
    std::int32_t offset = 0;
    std::uint8_t typeCode = 0;
    std::int64_t rawValue = 0;
};

struct ProbeResult {
    std::string dictName;
    std::string className;
    std::uintptr_t ptr = 0;
    std::vector<ProbeField> fields;
};

std::vector<ProbeResult> ProbeMoneyModels(std::uintptr_t worldPtr);

void Init(std::uintptr_t gameAssemblyBase);

struct InventoryItemValue {
    int sellPrice = -1; // unknown, or zero for a verified zero price
    bool stackable = false;
    bool cash = false;
    int durability = 0;
    int loadedAmmoPrice = 0;
};

// Uses the same catalog as world loot. Called on the world/inventory worker.
bool FindInventoryItemValue(int itemIndex, InventoryItemValue& value);

// Reads WorldEntitiesModel. The dump places it at BattleModel+0x510;
// BattleEntitiesModel+0x60 and BattleModel+0x60 are validated fallbacks.
bool Read(std::uintptr_t battleModel, std::uintptr_t battleEntities, State& out, bool readKeyDoors,
    std::uintptr_t battleUpdater);

const char* KindName(Kind kind);

bool ReadPlots(std::uintptr_t battleEntities, const Vector3& localPosition, PlotState& out,
    int webWorkbenchRange, std::int64_t battleNowMs, std::uintptr_t battleUpdater, std::uintptr_t battleModel);

} // namespace RobRunWorld
