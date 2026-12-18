#include "pch.h"
#include "WorldEntities.h"
#include "../Config/LootFilterData.h"
#include "../Config/ConfigInstance.h"
#include "Diag.h"
#include "RobRunSDK.h"
#include "RobRunMemory.h"
#include "Il2Cpp.h"
#include "Inventory.h"
#include "Memory.h"
#include "DebugLog.h"
#include <array>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <unordered_set>


// Trunk/table inventory walks stay off the hot path: the slot layout is still
// unpinned and each slot costs a DMA read on every world refresh.
inline constexpr bool kReadInventories = false;

namespace RobRunWorld {

static bool ReadPrimitiveReference(std::uintptr_t wrapper, std::uintptr_t& value);
static std::uintptr_t ReadStaticObject(const char* className, std::uintptr_t classSlot);

namespace {
void ResetLiveItemCache();
void ResetDynamicFieldCaches();
}

void Init(std::uintptr_t gameAssemblyBase)
{
    Il2Cpp::Init(gameAssemblyBase);
    ResetLiveItemCache();
    ResetDynamicFieldCaches();
}

static bool IsPaintingId(std::string_view id)
{
    return id.starts_with("original_picture_") || id.starts_with("trash_picture_") ||
        id.starts_with("picture_tube_") || id.starts_with("picture_fake_");
}

const char* KindName(Kind kind)
{
    switch (kind) {
    case Kind::Container:       return "Container";
    case Kind::Loot:            return "Loot";
    case Kind::StaticLoot:      return "Static Loot";
    case Kind::RandomLoot:      return "Loot";
    case Kind::Vehicle:         return "Vehicle";
    case Kind::Car:             return "Car";
    case Kind::Helicopter:      return "Helicopter";
    case Kind::Grenade:         return "Grenade";
    case Kind::LootNode:        return "Loot Node";
    case Kind::SafeDoor:        return "Safe";
    case Kind::StorageBox:      return "Storage Box";
    case Kind::Shelving:        return "Shelving";
    case Kind::CollectionTable: return "Collection Table";
    case Kind::PlotContainer:   return "Plot Container";
    case Kind::DroppedBag:      return "Dropped Bag";
    case Kind::VehicleLoot:     return "Vehicle Loot";
    case Kind::Cargo:           return "Cargo";
    case Kind::CargoBush:       return "Bush";
    case Kind::CargoCrystal:    return "Crystal";
    case Kind::CargoDrug:       return "Drug";
    case Kind::CargoCash:       return "Cash Cargo";
    case Kind::CargoExchange:   return "Exchange";
    case Kind::CargoBox:        return "Cargo Box";
    case Kind::CargoGoods:      return "Goods";
    case Kind::PlotLoot:        return "Plot Loot";
    case Kind::FurnitureLoot:   return "Furniture Loot";
    case Kind::BuildingLoot:    return "Building Loot";
    case Kind::CashLootNode:           return "Cash Node";
    case Kind::SettlementCash:         return "Settlement Cash";
    case Kind::MoneyWorkbench:         return "Money Workbench";
    case Kind::SecurityAlarm:          return "Security Alarm";
    case Kind::LocationSecurityAlarm:  return "Security Alarm";
    case Kind::SecurityPanel:          return "Alarm Panel";
    case Kind::MetalDetector:          return "Metal Detector";
    case Kind::FirstAidCabinet:        return "First Aid";
    case Kind::CryptoWorkbench:        return "Crypto Bench";
    case Kind::VehicleTrunk:           return "Vehicle Trunk";
    case Kind::DrugWorkbench:          return "Drug Lab";
    case Kind::DefenseBlock:           return "Defense Block";
    }
    return "World";
}

const char* KeyDoorStatusText(KeyDoorStatus status)
{
    switch (status) {
    case KeyDoorStatus::Locked:   return "Locked";
    case KeyDoorStatus::Unlocked: return "Unlocked";
    default:                     return "Unknown";
    }
}

void State::CarryKeyDoorHistory(const State& previous)
{
    if (!previous.valid || previous.worldPtr != worldPtr)
        return;

    for (const auto& old : previous.keyDoors) {
        if (old.lastSeenMs == 0)
            continue;

        auto current = std::find_if(keyDoors.begin(), keyDoors.end(),
            [&old](const KeyDoor& door) { return door.entityId == old.entityId; });
        if (current == keyDoors.end()) {
            auto lastSeen = old;
            lastSeen.status = KeyDoorStatus::Unknown;
            lastSeen.present = false;
            lastSeen.lockStateReplicated = false;
            keyDoors.push_back(lastSeen);
        } else if (current->lastSeenMs == 0 && std::string_view(current->name) == old.name) {
            current->lastSeenMs = old.lastSeenMs;
            current->lastSeenStatus = old.lastSeenStatus;
        }
    }
}

void State::StabilizeDespawnTimers(const State& previous)
{
    if (!previous.valid || previous.worldPtr != worldPtr) return;

    const auto key = [](const Entity& entity) {
        const auto id = static_cast<std::uint32_t>(entity.id);
        return (static_cast<std::uint64_t>(id) << 32) | static_cast<std::uint32_t>(entity.kind);
    };
    std::unordered_map<std::uint64_t, DespawnTimer> lastTimers;
    for (const auto& entity : previous.entities) {
        if (entity.despawn.gameDeadlineMs)
            lastTimers.emplace(key(entity), entity.despawn);
    }
    if (lastTimers.empty()) return;

    for (auto& entity : entities) {
        auto& timer = entity.despawn;
        if (!timer.gameDeadlineMs) continue;
        const auto last = lastTimers.find(key(entity));
        if (last != lastTimers.end() && last->second.gameDeadlineMs == timer.gameDeadlineMs) {
            // Clock samples can shift the projected deadline between scans.
            // Only a change to the game's deadline starts a longer countdown.
            timer.localDeadlineMs = std::min(timer.localDeadlineMs, last->second.localDeadlineMs);
        }
    }
}

// Cargo labels are raw item ids ("bush_mature_1", "cargo_hard_crystal_2"), so
// the match is case-insensitive. Keep the needles specific: "box" would
// otherwise catch unrelated ids.
Kind ClassifyCargo(const std::string& name)
{
    std::string low = name;
    for (char& c : low)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low.find("bush") != std::string::npos || low.find("datura") != std::string::npos)
        return Kind::CargoBush;
    if (low.find("crystal") != std::string::npos)
        return Kind::CargoCrystal;
    if (low.find("drug") != std::string::npos || low.find("reagent") != std::string::npos)
        return Kind::CargoDrug;
    if (low.find("cash") != std::string::npos || low.find("gold") != std::string::npos)
        return Kind::CargoCash;
    if (low.find("exchange") != std::string::npos)
        return Kind::CargoExchange;
    if (low.find("box") != std::string::npos || low.find("case") != std::string::npos ||
        low.find("military") != std::string::npos)
        return Kind::CargoBox;
    if (low.find("electronic") != std::string::npos || low.find("food") != std::string::npos ||
        low.find("material") != std::string::npos || low.find("medical") != std::string::npos)
        return Kind::CargoGoods;
    return Kind::Cargo;
}

namespace {

bool ValidPosition(const Vector3& position)
{
    return RobRunMemory::Finite(position) &&
        std::fabs(position.x) < 1.0e6f &&
        std::fabs(position.y) < 1.0e6f &&
        std::fabs(position.z) < 1.0e6f;
}

std::uintptr_t ReferenceFieldOffset(std::uintptr_t klass, const char* name)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(klass, name, field) || field.offset < 0x10)
        return 0;
    if (field.typeCode != rr::Il2CppType::CodeClass &&
        field.typeCode != rr::Il2CppType::CodeGenericInstance &&
        field.typeCode != rr::Il2CppType::CodeObject)
        return 0;
    return static_cast<std::uintptr_t>(field.offset);
}

std::uintptr_t ReadModelReference(std::uintptr_t model, std::uintptr_t klass, const char* name)
{
    const auto offset = ReferenceFieldOffset(klass, name);
    return offset ? RobRunMemory::ReadPtr(model + offset) : 0;
}

bool ReadModelFloat(std::uintptr_t model, std::uintptr_t klass, const char* name, float& out)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(klass, name, field) || field.offset < 0x10)
        return false;
    const auto address = model + static_cast<std::uintptr_t>(field.offset);
    if (field.typeCode == rr::Il2CppType::CodeSingle)
        return RobRunMemory::ReadBytes(address, &out, sizeof(out));
    if (field.typeCode == rr::Il2CppType::CodeClass ||
        field.typeCode == rr::Il2CppType::CodeGenericInstance)
        return Il2Cpp::ReadPrimitiveFloat(RobRunMemory::ReadPtr(address), out);
    return false;
}

bool ReadModelPosition(std::uintptr_t model, const char* x, const char* y, const char* z, Vector3& out)
{
    const auto klass = Il2Cpp::ClassOf(model);
    return ReadModelFloat(model, klass, x, out.x) &&
        ReadModelFloat(model, klass, y, out.y) &&
        ReadModelFloat(model, klass, z, out.z) &&
        ValidPosition(out) && !out.IsZero();
}

bool ReadVehiclePosition(std::uintptr_t transform, Vector3& out)
{
    out = Vector3{};
    if (transform <= 0x10000) return false;

    const std::uintptr_t wrapper = RobRunMemory::ReadPtr(
        transform + rr::VehicleTransformModel::Position);
    if (Il2Cpp::ReadPrimitiveVector3(wrapper, out) && ValidPosition(out))
        return true;

    // Fallback: inline Vector3 at the same offset.
    if (RobRunMemory::ReadVector3(transform + rr::VehicleTransformModel::Position, out) &&
        ValidPosition(out)) {
        return true;
    }
    return false;
}

struct RotFieldCache {
    std::uintptr_t offset = 0;
    std::uint8_t typeCode = 0;
    int kind = 0; // 0=none, 1=quat, 2=eulerV3, 3=floatYaw
    std::uintptr_t wrapValOff = 0;
    std::uintptr_t wrapDataOff = 0;
};

static std::unordered_map<std::uintptr_t, RotFieldCache> g_rotFieldCache;
static std::uintptr_t g_grenadeFlyPhysOff = 0;
static std::uintptr_t g_grenadeIsSleepOff = 0;

void ResetDynamicFieldCaches()
{
    g_rotFieldCache.clear();
    g_grenadeFlyPhysOff = 0;
    g_grenadeIsSleepOff = 0;
}

bool ReadVehicleYaw(std::uintptr_t transform, float& yawDegOut)
{
    yawDegOut = 0.f;
    if (transform <= 0x10000) return false;

    const std::uintptr_t klass = Il2Cpp::ClassOf(transform);
    if (klass <= 0x10000) return false;

    auto it = g_rotFieldCache.find(klass);
    if (it == g_rotFieldCache.end()) {
        RotFieldCache entry{};
        Il2Cpp::Field f{};
        static const char* const kQuatNames[] = {
            "<Rotation>k__BackingField", "Rotation", "_rotation", "rotation"
        };
        static const char* const kEulerNames[] = {
            "<EulerAngles>k__BackingField", "EulerAngles", "_eulerAngles",
            "<Orientation>k__BackingField", "Orientation"
        };
        static const char* const kYawNames[] = {
            "<Yaw>k__BackingField", "Yaw", "_yaw", "<Angle>k__BackingField"
        };
        auto probe = [&](const char* const* names, std::size_t n, int kind) {
            for (std::size_t i = 0; i < n; ++i) {
                if (Il2Cpp::FindField(klass, names[i], f) && f.offset >= 0x10 && f.offset < 0x200) {
                    entry.offset = static_cast<std::uintptr_t>(f.offset);
                    entry.typeCode = f.typeCode;
                    entry.kind = kind;
                    return true;
                }
            }
            return false;
        };
        if (!probe(kQuatNames, std::size(kQuatNames), 1) &&
            !probe(kEulerNames, std::size(kEulerNames), 2)) {
            probe(kYawNames, std::size(kYawNames), 3);
        }
        it = g_rotFieldCache.emplace(klass, entry).first;
    }

    RotFieldCache& cache = it->second;
    if (cache.kind == 0 || !cache.offset) return false;

    const bool isRef = (cache.typeCode == rr::Il2CppType::CodeClass ||
                        cache.typeCode == rr::Il2CppType::CodeGenericInstance ||
                        cache.typeCode == rr::Il2CppType::CodeObject);

    auto readQuatAt = [](std::uintptr_t addr, float& outYaw) -> bool {
        float q[4]{};
        if (!RobRunMemory::ReadBytes(addr, q, sizeof(q))) return false;
        const float n2 = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
        if (!std::isfinite(n2) || n2 < 0.85f || n2 > 1.15f) return false;
        // Unity left-handed Y-up quaternion -> forward (sin yaw, _, cos yaw)
        const float fx = 2.f * (q[0] * q[2] + q[3] * q[1]);
        const float fz = 1.f - 2.f * (q[0] * q[0] + q[1] * q[1]);
        if (!std::isfinite(fx) || !std::isfinite(fz) || (fx*fx + fz*fz) < 1e-6f) return false;
        outYaw = std::atan2(fx, fz) * (180.f / 3.14159265f);
        return std::isfinite(outYaw);
    };

    if (cache.kind == 1) {
        if (!isRef) return readQuatAt(transform + cache.offset, yawDegOut);
        std::uintptr_t wrap = RobRunMemory::ReadPtr(transform + cache.offset);
        if (wrap <= 0x10000) return false;
        if (!cache.wrapValOff) {
            const auto wk = Il2Cpp::ClassOf(wrap);
            Il2Cpp::Field df{};
            if (Il2Cpp::FindField(wk, "_data", df) && df.offset >= 0x10 && df.offset < 0x80)
                cache.wrapDataOff = static_cast<std::uintptr_t>(df.offset);
            const std::uintptr_t inner = cache.wrapDataOff ? RobRunMemory::ReadPtr(wrap + cache.wrapDataOff) : wrap;
            const auto ik = Il2Cpp::ClassOf(inner);
            static const char* const kValNames[] = { "<Value>k__BackingField", "_value", "value", "m_value" };
            for (const char* vn : kValNames) {
                Il2Cpp::Field vf{};
                if (Il2Cpp::FindField(ik, vn, vf) && vf.offset >= 0x10 && vf.offset < 0x80) {
                    cache.wrapValOff = static_cast<std::uintptr_t>(vf.offset);
                    break;
                }
            }
            if (!cache.wrapValOff) cache.wrapValOff = 0x10;
        }
        if (cache.wrapDataOff) {
            wrap = RobRunMemory::ReadPtr(wrap + cache.wrapDataOff);
            if (wrap <= 0x10000) return false;
        }
        return readQuatAt(wrap + cache.wrapValOff, yawDegOut);
    }

    if (cache.kind == 2) {
        Vector3 e{};
        bool ok = isRef
            ? Il2Cpp::ReadPrimitiveVector3(RobRunMemory::ReadPtr(transform + cache.offset), e)
            : RobRunMemory::ReadVector3(transform + cache.offset, e);
        if (!ok || !std::isfinite(e.y)) return false;
        yawDegOut = e.y;
        return true;
    }

    if (cache.kind == 3) {
        float y = 0.f;
        bool ok = isRef
            ? Il2Cpp::ReadPrimitiveFloat(RobRunMemory::ReadPtr(transform + cache.offset), y)
            : RobRunMemory::ReadBytes(transform + cache.offset, &y, sizeof(y));
        if (!ok || !std::isfinite(y)) return false;
        yawDegOut = y;
        return true;
    }

    return false;
}

using PositionReader = std::function<bool(std::uintptr_t model, Vector3& out)>;

// Inline Vector3 stored directly on the model.
bool ReadInlineField(std::uintptr_t model, std::uintptr_t offset, Vector3& out)
{
    out = Vector3{};
    if (model <= 0x10000) return false;
    if (!RobRunMemory::ReadVector3(model + offset, out)) return false;
    return ValidPosition(out) &&
        (out.x != 0.f || out.y != 0.f || out.z != 0.f);
}

bool ReadPositionModel(std::uintptr_t model, Vector3& out)
{
    const auto name = Il2Cpp::ClassNameOf(model);
    if (name == "PositionModel" || name == "InteractPositionModel")
        return ReadInlineField(model, 0x10, out);
    if (name == "TransformModel" || name == "SetPositionModel") {
        // Both models store references to three scalar coordinates here.
        std::array<std::uintptr_t, 3> coordinates{};
        return RobRunMemory::ReadBytes(model + rr::TransformModel::X, coordinates.data(), sizeof(coordinates)) &&
            Il2Cpp::ReadPrimitiveFloat(coordinates[0], out.x) &&
            Il2Cpp::ReadPrimitiveFloat(coordinates[1], out.y) &&
            Il2Cpp::ReadPrimitiveFloat(coordinates[2], out.z) &&
            ValidPosition(out) && !out.IsZero();
    }
    return ReadModelPosition(model, "_x", "_y", "_z", out) ||
        ReadModelPosition(model, "<X>k__BackingField", "<Y>k__BackingField", "<Z>k__BackingField", out);
}

bool ReadDropClientPosition(std::uintptr_t entity, Vector3& out)
{
    const auto client = RobRunMemory::ReadPtr(entity + rr::DropEntityModel::ClientModel);
    if (client <= 0x10000) return false;
    const auto state = RobRunMemory::ReadPtr(client + rr::DropClientModel::DataState);
    if (state <= 0x10000 || RobRunMemory::ReadUInt8(state + rr::EntityDataStateModel::HasDataForDraw) != 1)
        return false;
    const auto movement = RobRunMemory::ReadPtr(client + rr::DropClientModel::Position);
    return ReadInlineField(movement, rr::SetMovementModel::Position, out);
}

void ReadCargoValueAndRarity(std::uintptr_t description, Entity& entity)
{
    if (description <= 0x10000) return;

    const int exchange = RobRunMemory::ReadInt32(description + rr::CargoDescriptionModel::ExchangeCoinsReward);
    const int arrest = RobRunMemory::ReadInt32(description + rr::CargoDescriptionModel::ArrestCoinsReward);
    const int value = exchange > 0 ? exchange : arrest;
    if (value > 0) {
        entity.value = value;
        entity.hasValue = true;
    }
    const int rarity = RobRunMemory::ReadInt32(description + rr::CargoDescriptionModel::Rare);
    if (rarity > 0 && rarity <= 6) entity.rarity = rarity;
}

std::string ReadIdentifiedId(std::uintptr_t obj)
{
    if (obj <= 0x10000) return {};
    const std::uintptr_t strObj = RobRunMemory::ReadPtr(obj + rr::IdentifiedBase::Id);
    if (strObj <= 0x10000) return {};
    std::wstring wide;
    if (!RobRunMemory::ReadString(strObj, wide, 128)) return {};
    return RobRunMemory::WideToUtf8(wide);
}

// A plain identifier: printable, not a bare number. Numeric "labels" mean the
// wrong field was read, so they are rejected rather than shown on screen.
bool LooksLikeId(const std::string& s)
{
    if (s.empty() || s.size() > 64) return false;
    bool hasAlpha = false;
    for (unsigned char c : s) {
        if (c < 0x20 || c > 0x7E) return false;
        if ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') hasAlpha = true;
    }
    return hasAlpha;
}

// Func<T> held at obj+offset. Il2CppDelegate layout: +0x10 method_ptr (code),
// +0x18 invoke_impl, +0x20 target (the closure that holds the captured value).
// Reading +0x10 yields code bytes, which is why the old version returned the
// same number for every item.
std::uintptr_t ReadFuncTarget(std::uintptr_t obj, std::uintptr_t funcOffset)
{
    if (obj <= 0x10000) return 0;
    const std::uintptr_t fn = RobRunMemory::ReadPtr(obj + funcOffset);
    if (fn <= 0x10000) return 0;
    const std::uintptr_t target = RobRunMemory::ReadPtr(fn + 0x20);
    if (target <= 0x10000) return 0;
    return RobRunMemory::ReadPtr(target + 0x10);
}

// LootObjectItemDescription -> InventoryItemDescription. The tiered item id
// ("starh_m2") and the rarity live there; the loot-object id ("star_h_m_2")
// only names the generic pickup. The closure keeps its captured value at 0x10
// on most delegates and 0x18 on others, so both are tried and the first that
// reads back a plausible identifier wins.
std::uintptr_t ReadFuncIdentifiedTarget(std::uintptr_t obj, std::uintptr_t funcOffset)
{
    if (obj <= 0x10000) return 0;
    const std::uintptr_t fn = RobRunMemory::ReadPtr(obj + funcOffset);
    if (fn <= 0x10000) return 0;
    const std::uintptr_t target = RobRunMemory::ReadPtr(fn + 0x20);
    if (target <= 0x10000) return 0;

    std::uintptr_t first = 0;
    for (const std::uintptr_t valueOffset : { (std::uintptr_t)0x10, (std::uintptr_t)0x18 }) {
        const std::uintptr_t value = RobRunMemory::ReadPtr(target + valueOffset);
        if (value <= 0x10000) continue;
        if (!first) first = value;
        if (LooksLikeId(ReadIdentifiedId(value))) return value;
    }
    return first;
}


// Is this id one the loot catalog knows as an item? Loot-object ids and item
// ids both look like identifiers, so the catalog is what tells them apart.
bool IsKnownItemId(const std::string& id)
{
    static std::unordered_set<std::string> s_ids;
    if (s_ids.empty()) {
        for (const auto& def : LootFilter::kItemCatalog) {
            if (!def.labelMatch[0]) continue;
            std::string key(def.labelMatch);
            std::transform(key.begin(), key.end(), key.begin(),
                [](unsigned char c) { return (char)std::tolower(c); });
            s_ids.insert(std::move(key));
        }
    }
    if (id.empty()) return false;
    std::string key(id);
    std::transform(key.begin(), key.end(), key.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    return s_ids.count(key) > 0;
}

// InventoryItemDescription's base-price delegate captures the raw item price
// at +0x18. Ammo definitions carry their own base price and sell multiplier.
bool ReadFuncInt(std::uintptr_t obj, std::uintptr_t funcOffset, int& out)
{
    if (obj <= 0x10000) return false;
    const std::uintptr_t fn = RobRunMemory::ReadPtr(obj + funcOffset);
    if (fn <= 0x10000) return false;
    const std::uintptr_t target = RobRunMemory::ReadPtr(fn + 0x20);   // delegate target, not method_ptr
    if (!Il2Cpp::IsClass(target, "<>c__DisplayClass327_0")) return false;
    int value = 0;
    if (!RobRunMemory::ReadBytes(target + 0x18, &value, sizeof(value)) ||
        value < 0 || value >= 100000000)
        return false;
    out = value;
    return true;
}

std::uintptr_t ResolveDescriptionDelegate(std::uintptr_t func, const char* directClosure,
    const char* captureName);

std::uintptr_t ReadPriceReference(std::uintptr_t object, std::uintptr_t offset,
    const char* capture, const char* className)
{
    const auto fn = RobRunMemory::ReadPtr(object + offset);
    if (fn <= 0x10000) return 0;
    const auto target = RobRunMemory::ReadPtr(fn + 0x20);
    if (Il2Cpp::IsClass(target, className)) return target;

    const auto captured = ResolveDescriptionDelegate(fn, "<>c__DisplayClass3_0", capture);
    if (Il2Cpp::IsClass(captured, className)) return captured;
    const auto first = RobRunMemory::ReadPtr(target + 0x10);
    return Il2Cpp::IsClass(first, className) ? first : 0;
}

bool ApplySellModifier(std::uintptr_t description, std::uintptr_t offset, int basePrice,
    int& sellPrice)
{
    if (basePrice == 0) {
        sellPrice = 0;
        return true;
    }
    const auto modifier = ReadPriceReference(description, offset, "sellPriceModifier",
        "InventoryItemSellPriceModifier");
    float factor = 0.f;
    if (!modifier ||
        !RobRunMemory::ReadBytes(modifier + rr::InventoryItemSellPriceModifierModel::Modifier,
            &factor, sizeof(factor)) || !std::isfinite(factor) || factor < 0.f || factor > 10.f)
        return false;

    // The game multiplies as float and rounds halfway values to the even integer.
    sellPrice = static_cast<int>(std::nearbyint(static_cast<float>(basePrice) * factor));
    return true;
}

bool ReadAmmoPrice(std::uintptr_t ammo, int& basePrice, int& sellPrice)
{
    return ammo && RobRunMemory::ReadBytes(ammo + rr::AmmoDescription::BasePrice,
        &basePrice, sizeof(basePrice)) && basePrice >= 0 && basePrice < 100000000 &&
        ApplySellModifier(ammo, rr::AmmoDescription::SellPriceModifierFunc, basePrice, sellPrice);
}

bool ReadItemPrices(std::uintptr_t itemDesc, int& basePrice, int& sellPrice)
{
    basePrice = 0;
    sellPrice = 0;
    if (itemDesc <= 0x10000) return false;
    const auto ammo = ReadPriceReference(itemDesc, rr::InventoryItemDescriptionModel::AmmoFunc,
        "ammo", "AmmoDescription");
    if (ammo) {
        if (ReadAmmoPrice(ammo, basePrice, sellPrice)) return true;
        basePrice = 0;
        return false;
    }
    return ReadFuncInt(itemDesc, rr::InventoryItemDescriptionModel::BasePriceFunc, basePrice) &&
        ApplySellModifier(itemDesc, rr::InventoryItemDescriptionModel::SellPriceModifierFunc,
            basePrice, sellPrice);
}

struct LiveItemInfo {
    int basePrice = 0;
    int sellPrice = 0;
    int rarity = 0;
};

static std::unordered_map<std::string, LiveItemInfo> g_liveItems;
static std::unordered_map<int, InventoryItemValue> g_inventoryItemValues;
static std::uint64_t g_livePricesLastTryMs = 0;

void ResetLiveItemCache()
{
    g_liveItems.clear();
    g_inventoryItemValues.clear();
    g_livePricesLastTryMs = 0;
}

void EnsureLiveItemPrices()
{
    if (!g_inventoryItemValues.empty()) return;
    const std::uint64_t now = GetTickCount64();
    if (g_livePricesLastTryMs != 0 && (now - g_livePricesLastTryMs) < 5000) return;
    g_livePricesLastTryMs = now;

    std::vector<std::uintptr_t> definitions;
    if (!RobRunInventory::ReadItemDescriptions(definitions)) return;

    std::unordered_map<std::string, LiveItemInfo> loaded;
    std::unordered_map<int, InventoryItemValue> inventoryValues;
    loaded.reserve(definitions.size());
    inventoryValues.reserve(definitions.size());
    std::size_t priced = 0;
    for (std::size_t index = 0; index < definitions.size(); ++index) {
        // InventorySlot::get_Item uses the list position, including holes.
        const auto itemDesc = definitions[index];
        if (itemDesc <= 0x10000) continue;
        std::string id = ReadIdentifiedId(itemDesc);
        if (id.empty()) continue;
        std::transform(id.begin(), id.end(), id.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        int basePrice = 0, sellPrice = 0;
        const bool haveLivePrice = ReadItemPrices(itemDesc, basePrice, sellPrice);
        const int rarity = RobRunMemory::ReadInt32(
            itemDesc + rr::InventoryItemDescriptionModel::Rarity);
        const bool cash = id == "cash_1";
        std::uint8_t stackable = 0;
        if (cash) {
            inventoryValues[static_cast<int>(index)] = { 0, true, true };
            ++priced;
        } else if (RobRunMemory::ReadBytes(itemDesc + rr::InventoryItemDescription::IsStackable,
                       &stackable, sizeof(stackable))) {
            int bagPrice = haveLivePrice ? sellPrice : -1;
            if (!haveLivePrice) {
                const auto it = std::find_if(LootFilter::kItemCatalog.begin(), LootFilter::kItemCatalog.end(),
                    [&id](const auto& def) { return def.kind == Kind::Loot && def.id == id; });
                if (it != LootFilter::kItemCatalog.end() && it->price > 0)
                    bagPrice = static_cast<int>(it->price);
            }
            InventoryItemValue value{ bagPrice, stackable != 0, false };
            std::uint8_t hasDurability = 0;
            if (RobRunMemory::ReadBytes(itemDesc + rr::InventoryItemDescriptionModel::HasDurability,
                    &hasDurability, sizeof(hasDurability)) && hasDurability) {
                if (!RobRunMemory::ReadBytes(itemDesc + rr::InventoryItemDescriptionModel::Durability,
                        &value.durability, sizeof(value.durability)) || value.durability <= 0)
                    value.sellPrice = -1;
            }
            const auto weapon = ReadPriceReference(itemDesc,
                rr::InventoryItemDescriptionModel::WeaponFunc, "weapon", "WeaponDescription");
            if (weapon) {
                const auto rounds = ReadPriceReference(weapon, rr::WeaponDescription::AmmoFunc,
                    "ammo", "AmmoDescription");
                int baseAmmo = 0;
                if (!ReadAmmoPrice(rounds, baseAmmo, value.loadedAmmoPrice))
                    value.loadedAmmoPrice = -1;
            }
            inventoryValues[static_cast<int>(index)] = value;
            if (bagPrice >= 0) ++priced;
        }
        if (basePrice > 0 || sellPrice > 0 || (rarity > 0 && rarity <= 6)) {
            loaded[id] = { basePrice, sellPrice, (rarity > 0 && rarity <= 6) ? rarity : 0 };
        }
    }
    if (priced)
        VeoxDiag("[Bag prices] definitions=%zu indexed=%zu priced=%zu",
            definitions.size(), inventoryValues.size(), priced);
    g_inventoryItemValues = std::move(inventoryValues);
    if (!loaded.empty())
        g_liveItems = std::move(loaded);
}

bool LookupLiveItemInfo(const std::string& label, LiveItemInfo& outInfo)
{
    if (label.empty() || g_liveItems.empty()) return false;
    std::string key = label;
    std::transform(key.begin(), key.end(), key.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto it = g_liveItems.find(key);
    if (it != g_liveItems.end()) {
        outInfo = it->second;
        return true;
    }
    return false;
}

// Resolve a typed description delegate without executing it in the game.
// Handles both named captures in direct closures and indexed registry
// closures (<>c__DisplayClass5_0`1 capturing Enum<T> at +0x10 and index at +0x18).
std::uintptr_t ResolveDescriptionDelegate(std::uintptr_t func, const char* directClosure,
    const char* captureName)
{
    if (!Il2Cpp::IsClass(func, "Func`1")) return 0;

    constexpr std::uintptr_t delegateTarget = 0x20;
    const auto target = RobRunMemory::ReadPtr(func + delegateTarget);
    const std::string targetClass = Il2Cpp::ClassNameOf(target);

    if (targetClass == directClosure)
        return ReadModelReference(target, Il2Cpp::ClassOf(target), captureName);
    if (targetClass != "<>c__DisplayClass5_0`1") return 0;

    constexpr std::uintptr_t capturedEnum = 0x10;
    constexpr std::uintptr_t capturedIndex = 0x18;
    constexpr std::uintptr_t enumItems = 0x10;
    const auto registry = RobRunMemory::ReadPtr(target + capturedEnum);
    if (!Il2Cpp::IsClass(registry, "Enum`1")) return 0;
    const auto list = RobRunMemory::ReadPtr(registry + enumItems);
    if (!Il2Cpp::IsClass(list, "List`1")) return 0;

    std::int32_t index = -1;
    std::int32_t count = 0;
    if (!RobRunMemory::ReadBytes(target + capturedIndex, &index, sizeof(index)) ||
        !RobRunMemory::ReadBytes(list + rr::List::count, &count, sizeof(count)) ||
        index < 0 || index >= count)
        return 0;

    const auto array = RobRunMemory::ReadPtr(list + rr::List::items);
    std::uint64_t length = 0;
    if (array <= 0x10000 ||
        !RobRunMemory::ReadBytes(array + rr::Array::max_length, &length, sizeof(length)) ||
        static_cast<std::uint64_t>(count) > length)
        return 0;

    return RobRunMemory::ReadPtr(array + rr::Array::vector +
        static_cast<std::uintptr_t>(index) * rr::Array::stride);
}

std::uintptr_t ResolveInventoryItemDescription(std::uintptr_t lootObjectItem)
{
    if (lootObjectItem <= 0x10000) return 0;
    if (Il2Cpp::IsClass(lootObjectItem, "LootObjectItemDescription")) {
        const auto func = RobRunMemory::ReadPtr(
            lootObjectItem + rr::LootObjectItemDescriptionModel::ItemDescriptionFunc);
        const auto item = ResolveDescriptionDelegate(func, "<>c__DisplayClass3_0", "itemDescription");
        if (Il2Cpp::IsClassOrDerived(item, "InventoryItemDescription"))
            return item;
    }
    return ReadFuncTarget(lootObjectItem,
        rr::LootObjectItemDescriptionModel::ItemDescriptionFunc);
}

// Deeper variant: a LootObjectItemDescription reaches its InventoryItemDescription
// through ItemDescriptionFunc, but on some wrappers the description sits one
// level down instead. Try the func, then each slot, validating against a real
// identifier so a wrong hop can never be mistaken for a hit.
std::uintptr_t ResolveItemDescriptionDeep(std::uintptr_t lootObjectItem)
{
    if (lootObjectItem <= 0x10000) return 0;

    const std::uintptr_t direct = ReadFuncIdentifiedTarget(
        lootObjectItem, rr::LootObjectItemDescriptionModel::ItemDescriptionFunc);
    if (direct > 0x10000 && LooksLikeId(ReadIdentifiedId(direct)))
        return direct;

    for (const std::uintptr_t off : { (std::uintptr_t)0x10, (std::uintptr_t)0x18,
                                      (std::uintptr_t)0x20, (std::uintptr_t)0x28 }) {
        const std::uintptr_t value = RobRunMemory::ReadPtr(lootObjectItem + off);
        if (value <= 0x10000) continue;
        if (LooksLikeId(ReadIdentifiedId(value))) return value;

        const std::uintptr_t nested = ReadFuncIdentifiedTarget(value,
            rr::LootObjectItemDescriptionModel::ItemDescriptionFunc);
        if (nested > 0x10000 && LooksLikeId(ReadIdentifiedId(nested))) return nested;
    }
    return 0;
}

// One-shot pointer walk. Generic wrappers (IPrimitiveData<T>, Func<T>) report
// 0x0 field offsets in the dump, so the only honest way to learn a hop is to
// print the words and the strings they point at, once, from a live session.
std::string ShortString(std::uintptr_t obj)
{
    if (obj <= 0x10000) return {};
    std::wstring wide;
    if (!RobRunMemory::ReadString(obj, wide, 32)) return {};
    std::string s = RobRunMemory::WideToUtf8(wide);
    for (char& c : s)
        if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) c = '?';
    return s;
}

void ProbeWords(const char* tag, std::uintptr_t base, int count)
{
    if (!kProbes) return;   // instrumentation only; silent unless asked for
    if (base <= 0x10000) { VeoxDiag("%s: base=null", tag); return; }
    std::string line;
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t v = RobRunMemory::ReadPtr(base + i * 8);
        const std::string s = ShortString(v);
        char buf[128];
        if (!s.empty())
            snprintf(buf, sizeof(buf), " +%02X=%llX('%s')", i * 8, (unsigned long long)v, s.c_str());
        else
            snprintf(buf, sizeof(buf), " +%02X=%llX", i * 8, (unsigned long long)v);
        line += buf;
    }
    VeoxDiag("%s:%s", tag, line.c_str());
}

// Inline Vector3 stored on the model's description object.
bool ReadDescriptionPosition(std::uintptr_t model, std::uintptr_t descriptionOffset,
    std::uintptr_t positionOffset, Vector3& out)
{
    out = Vector3{};
    if (model <= 0x10000) return false;
    const std::uintptr_t description = RobRunMemory::ReadPtr(model + descriptionOffset);
    if (description <= 0x10000) return false;
    if (!RobRunMemory::ReadVector3(description + positionOffset, out)) return false;
    return ValidPosition(out) &&
        (out.x != 0.f || out.y != 0.f || out.z != 0.f);
}

// Cheap structural probe. Used to avoid mistaking a real Dictionary's buckets
// array for a wrapper object when a stable snapshot fails transiently.
bool HasDictionaryHeader(std::uintptr_t dictionary)
{
    if (dictionary <= 0x10000) return false;
    const std::uintptr_t entries = RobRunMemory::ReadPtr(dictionary + rr::Dict::entries);
    const std::int32_t count = RobRunMemory::ReadInt32(dictionary + rr::Dict::count);
    return entries > 0x10000 && count >= 0 && count <= 65536;
}

// Resolve a world collection field to a Dictionary. Most models expose the
// dictionary directly, but a few wrap it in a reference object; try the direct
// field first and then the common wrapper slots.
bool ReadCollection(std::uintptr_t world, std::uintptr_t offset,
    std::vector<RobRunMemory::DictEntry>& out, std::int32_t freshMaxCount = 0)
{
    out.clear();
    if (world <= 0x10000) return false;

    auto readPtr = [freshMaxCount](std::uintptr_t address) {
        if (freshMaxCount == 0) return RobRunMemory::ReadPtr(address);
        std::uintptr_t pointer = 0;
        return RobRunMemory::ReadBytesFresh(address, &pointer, sizeof(pointer)) ? pointer : 0;
    };
    auto readDict = [&out, freshMaxCount](std::uintptr_t pointer) {
        return freshMaxCount > 0 ? RobRunMemory::ReadDictIntFresh(pointer, out, freshMaxCount)
            : RobRunMemory::ReadDictInt(pointer, out, false);
    };
    const std::uintptr_t field = readPtr(world + offset);
    if (field <= 0x10000) return false;

    if (readDict(field)) return true;
    if (HasDictionaryHeader(field)) return false;

    const std::uintptr_t inner = readPtr(field + 0x10);
    if (inner > 0x10000 && inner != field && readDict(inner))
        return true;

    const std::uintptr_t inner18 = readPtr(field + 0x18);
    if (inner18 > 0x10000 && inner18 != field && inner18 != inner && readDict(inner18))
        return true;

    return false;
}

KeyDoorStatus ReadKeyDoorStatus(std::uintptr_t door)
{
    std::uintptr_t data = 0;
    std::uintptr_t state = 0;
    if (!RobRunMemory::ReadBytesFresh(door + rr::LocationDoorModel::UnlockState,
            &data, sizeof(data)) || data <= 0x10000)
        return KeyDoorStatus::Unknown;

    // The live door can expose ReferenceData through a replicated PrimitiveModel.
    const bool wrapped = Il2Cpp::IsClass(data, "PrimitiveModel`1");
    if (wrapped && (!RobRunMemory::ReadBytesFresh(data + rr::PrimitiveData::ModelData,
            &data, sizeof(data)) || data <= 0x10000))
        return KeyDoorStatus::Unknown;

    auto valueOffset = wrapped ? rr::PrimitiveData::value : rr::LocationDoorModel::UnlockStateValue;
    Il2Cpp::Field valueField;
    if (Il2Cpp::FindField(Il2Cpp::ClassOf(data), "_value", valueField) &&
        valueField.offset >= 0x10 && valueField.offset < 0x1000)
        valueOffset = static_cast<std::uintptr_t>(valueField.offset);
    if (!RobRunMemory::ReadBytesFresh(data + valueOffset, &state, sizeof(state)))
        return KeyDoorStatus::Unknown;

    const auto id = ReadIdentifiedId(state);
    if (id == "locked") return KeyDoorStatus::Locked;
    if (id == "unlocked") return KeyDoorStatus::Unlocked;
    return KeyDoorStatus::Unknown;
}

std::vector<RobRunMemory::DictEntry> ReadActiveReplicationEntries(
    std::uintptr_t battleUpdater, std::uintptr_t battleModel)
{
    const auto ref = [](std::uintptr_t object, const char* field) {
        return ReadModelReference(object, Il2Cpp::ClassOf(object), field);
    };
    if (!Il2Cpp::IsClass(battleUpdater, "BattleUpdater") ||
        ref(battleUpdater, "_battleModel") != battleModel)
        return {};

    const auto dataUpdater = ref(battleUpdater, "_battleDataModelUpdater");
    const auto applyUpdater = ref(dataUpdater, "_applyDataUpdater");
    const auto serializer = ref(applyUpdater, "_battleEntitiesSerializer");
    if (!Il2Cpp::IsClass(serializer, "ReadBattleEntitiesSerializer"))
        return {};

    // The serializer removes this entry on leave. Entity models can retain their old values.
    const auto registry = ref(serializer, "_entityReplicationDescriptions");
    std::vector<RobRunMemory::DictEntry> entries;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (RobRunMemory::ReadDictIntFresh(registry, entries, 65536))
            break;
    }
    return entries;
}

void ReadKeyDoors(std::uintptr_t world, std::uintptr_t battleUpdater, std::uintptr_t battleModel, State& out)
{
    using enum KeyDoorGroup;
    struct Definition {
        std::string_view itemId;
        const char* name;
        KeyDoorGroup group;
    };
    static constexpr Definition doors[] = {
        { "room_key_13", "Strip Club VIP Room", Gold },
        { "vip_key_1", "Grand Hotel Warehouse", Gold },
        { "vip_key_2", "Police Station Locked Room", Gold },
        { "vip_key_3", "Cottage 03 Basement", Gold },
        { "vip_key_4", "Police Station Armory", Gold },
        { "vip_key_5", "Bank Gold Vault", Gold },
        { "vip_key_6", "Art Gallery Vault", Gold },
        { "room_key_1", "Sunny Beach Gun Shop", Purple },
        { "room_key_2", "Sunny Beach Equipment Store", Purple },
        { "room_key_3", "Downtown Gun Shop", Purple },
        { "room_key_4", "Downtown Equipment Store", Purple },
        { "room_key_5", "Downtown Gas Station Left Room", Purple },
        { "room_key_6", "Downtown Gas Station Right Room", Purple },
        { "room_key_7", "Cottage 05 Locked Room", Purple },
        { "room_key_8", "Downtown Pharmacy", Purple },
        { "room_key_9", "Sunny Beach Pharmacy", Purple },
        { "room_key_10", "Downtown Convenience Store", Purple },
        { "room_key_11", "Sunny Beach Convenience Store", Purple },
        { "room_key_12", "Sunny Beach Hotel 02", Purple },
    };

    std::vector<RobRunMemory::DictEntry> entries;
    if (!ReadCollection(world, rr::WorldEntitiesModel::LocationDoors, entries, 4096))
        return;

    const auto replicated = ReadActiveReplicationEntries(battleUpdater, battleModel);
    out.keyDoorsReadMs = GetTickCount64();
    out.keyDoors.reserve(std::size(doors));
    for (const auto& entry : entries) {
        if (!Il2Cpp::IsClass(entry.value, "LocationDoorModel"))
            continue;
        const auto description = RobRunMemory::ReadPtr(entry.value + rr::LocationDoorModel::Description);
        const auto descriptionClass = Il2Cpp::ClassOf(description);
        const auto requirement = ReadModelReference(description, descriptionClass,
            "<RequirementItemFunc>k__BackingField");
        const auto item = ResolveDescriptionDelegate(requirement,
            "<>c__DisplayClass50_0", "requirementItem");
        const auto itemId = ReadIdentifiedId(item);
        if (itemId.empty())
            continue;

        const auto* match = std::find_if(std::begin(doors), std::end(doors),
            [&itemId](const Definition& door) { return door.itemId == itemId; });
        if (match == std::end(doors))
            continue;

        Vector3 position{};
        Il2Cpp::Field worldPosition;
        if (!Il2Cpp::FindField(descriptionClass, "<WorldPosition>k__BackingField", worldPosition) ||
            worldPosition.offset < 0x10 || worldPosition.typeCode != rr::Il2CppType::CodeValueType ||
            !ReadInlineField(description, worldPosition.offset, position)) {
            const auto inner = RobRunMemory::ReadPtr(entry.value + rr::LocationDoorModel::InnerDoorModel);
            const auto positionModel = inner > 0x10000
                ? RobRunMemory::ReadPtr(inner + rr::DoorModel::Position) : 0;
            if (!ReadInlineField(positionModel, 0x10, position))
                continue;
        }

        const auto status = ReadKeyDoorStatus(entry.value);
        const bool active = std::any_of(replicated.begin(), replicated.end(),
            [&entry](const auto& entity) { return entity.key == entry.key; });
        const auto lastSeenStatus = active ? status : KeyDoorStatus::Unknown;
        const auto lastSeenMs = lastSeenStatus == KeyDoorStatus::Unknown ? 0 : out.keyDoorsReadMs;
        out.keyDoors.push_back({ entry.key, position, match->name, match->group, status,
            lastSeenMs, lastSeenStatus, true, active });
        if constexpr (kProbes)
            VeoxDiag("key door: item=%s entity=%d position=(%.2f, %.2f, %.2f) status=%s",
                itemId.c_str(), entry.key, position.x, position.y, position.z, KeyDoorStatusText(status));
    }
}

// Structural probe for a collection field. The field can hold the dictionary
// directly or wrap it in a reference object, so the common wrapper slots are
// tried without copying the dictionary contents.
bool CollectionLooksValid(std::uintptr_t world, std::uintptr_t offset)
{
    if (world <= 0x10000) return false;
    const std::uintptr_t field = RobRunMemory::ReadPtr(world + offset);
    if (field <= 0x10000) return false;

    if (RobRunMemory::LooksLikeDictionary(field)) return true;

    const std::uintptr_t inner = RobRunMemory::ReadPtr(field + 0x10);
    if (inner > 0x10000 && inner != field &&
        RobRunMemory::LooksLikeDictionary(inner))
        return true;

    const std::uintptr_t inner18 = RobRunMemory::ReadPtr(field + 0x18);
    return inner18 > 0x10000 && inner18 != field && inner18 != inner &&
        RobRunMemory::LooksLikeDictionary(inner18);
}

bool WorldLooksValid(std::uintptr_t world)
{
    if (world <= 0x10000) return false;

    // Probe collections that exist in every loaded scene. A wrong base pointer
    // normally fails the dictionary structure checks. BattleCharacters is
    // included because a fresh match may have no loot or vehicles yet.
    return CollectionLooksValid(world, rr::WorldEntitiesModel::BattleCharacters) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::Containers) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::Loots) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::Vehicles) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::Cars) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::SafeDoors) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::LootNodes) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::CashLootNodes) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::SettlementCash) ||
        CollectionLooksValid(world, rr::WorldEntitiesModel::SettlementCash);
}


// Loot objects stay in the world dictionary after being picked up; the model
// flips _isTaken (ILootObjectModel, IPrimitiveData<bool> at 0x10) instead of
// disappearing. Without this check the ESP keeps drawing loot that is gone.
// Two ids refer to the same thing once separators and case are folded
// ("alcohol_9" == "Alcohol_9" == "alcohol9").
bool LenientEquals(const std::string& a, const std::string& b)
{
    auto fold = [](const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s)
            if (std::isalnum(c)) out.push_back((char)std::tolower(c));
        return out;
    };
    return !a.empty() && !b.empty() && fold(a) == fold(b);
}

bool IsLootTaken(std::uintptr_t model)
{
    if (!ConfigInstance.LootFilter.FilterTakenLoot) return false;
    if (model <= 0x10000) return false;
    const std::uintptr_t wrapper = RobRunMemory::ReadPtr(model + 0x10);
    if (wrapper <= 0x10000) return false;
    // Guard the hop: a bool must come from a boolean primitive, otherwise a
    // misplaced pointer could report every object as already looted.
    const std::string className = Il2Cpp::ClassNameOfClass(Il2Cpp::ClassOf(wrapper));
    if (className.find("Bool") == std::string::npos &&
        className.find("bool") == std::string::npos)
        return false;
    bool taken = false;
    if (Il2Cpp::ReadPrimitiveBool(wrapper, taken)) return taken;
    return false;
}

bool IsStaticBuildingCargoTaken(std::uintptr_t model)
{
    if (!ConfigInstance.LootFilter.FilterTakenLoot) return false;
    const auto klass = Il2Cpp::ClassOf(model);
    if (Il2Cpp::ClassNameOfClass(klass) != "BuildingStaticCargoModel") return false;

    // The placement and its cargo description outlive the bag itself.
    Il2Cpp::Field field{};
    if (!Il2Cpp::FindField(klass, "_isTaken", field) || field.offset < 0x10 || field.offset >= 0x1000)
        return false;
    const auto address = model + static_cast<std::uintptr_t>(field.offset);
    if (field.typeCode == rr::Il2CppType::CodeBoolean) {
        std::uint8_t taken = 0;
        return RobRunMemory::ReadBytes(address, &taken, sizeof(taken)) && taken == 1;
    }
    if (field.typeCode != rr::Il2CppType::CodeClass && field.typeCode != rr::Il2CppType::CodeGenericInstance)
        return false;

    bool taken = false;
    return Il2Cpp::ReadPrimitiveBool(RobRunMemory::ReadPtr(address), taken) && taken;
}


// ---------------------------------------------------------------- inventories
// A trunk or a grow table stores its contents as a slot grid:
//   IInventoryModel (0x18) -> InventorySlotsModel (ReadOnlyDictionaryModel)
//     -> _models (0x10) : Dictionary<InventorySlotDescription, IInventorySlotModel>
// Every slot model holds a reference to an item description somewhere, but the
// concrete slot class differs per container, so instead of hardcoding one offset
// each slot's first pointers are checked and the first that yields a known item
// id wins. Validation is the guard: a wrong hop cannot pass it.
void EnumerateInventoryItems(std::uintptr_t inventory, std::size_t maxItems,
    const std::function<void(const std::string&, std::uintptr_t)>& emit)
{
    if (inventory <= 0x10000) return;
    const std::uintptr_t slots = RobRunMemory::ReadPtr(inventory + 0x18);
    if (slots <= 0x10000) return;
    const std::uintptr_t dictionary = RobRunMemory::ReadPtr(slots + 0x10);
    if (dictionary <= 0x10000) return;

    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!RobRunMemory::ReadDictRef(dictionary, entries, false)) return;

    std::size_t emitted = 0;
    for (const auto& entry : entries) {
        if (entry.value <= 0x10000) continue;
        for (std::uintptr_t off = 0x10; off <= 0x60; off += 8) {
            const std::uintptr_t candidate = RobRunMemory::ReadPtr(entry.value + off);
            if (candidate <= 0x10000) continue;
            const std::string id = ReadIdentifiedId(candidate);
            if (!IsKnownItemId(id)) continue;
            emit(id, candidate);
            if (++emitted >= maxItems) return;
            break;
        }
    }
}

// Vehicle trunks: world + 0xC0 -> VehicleTrunkModel.Inventory (0x20).
void AddVehicleTrunkContents(std::uintptr_t world, std::vector<Entity>& items)
{
    std::vector<RobRunMemory::DictEntry> trunks;
    if (!ReadCollection(world, rr::WorldEntitiesModel::VehicleTrunks, trunks)) return;

    for (const auto& trunk : trunks) {
        if (trunk.value <= 0x10000) continue;
        Vector3 position{};
        const std::uintptr_t inventory = RobRunMemory::ReadPtr(trunk.value + 0x20);
        if (inventory <= 0x10000) continue;

        EnumerateInventoryItems(inventory, 24, [&](const std::string& id, std::uintptr_t) {
            Entity entity{};
            entity.id = trunk.key;
            entity.kind = Kind::Loot;
            entity.label = id;
            entity.inVehicle = true;
            items.push_back(std::move(entity));
        });
    }
}

// Plot containers / grow tables: world + 0x138 -> inventory model.
void AddPlotContainerContents(std::uintptr_t world, std::vector<Entity>& items)
{
    std::vector<RobRunMemory::DictEntry> containers;
    if (!ReadCollection(world, rr::WorldEntitiesModel::PlotContainers, containers)) return;

    for (const auto& entry : containers) {
        if (entry.value <= 0x10000) continue;
        std::uintptr_t inventory = RobRunMemory::ReadPtr(entry.value + 0x18);
        if (inventory <= 0x10000) inventory = entry.value;   // some models *are* the inventory

        EnumerateInventoryItems(inventory, 16, [&](const std::string& id, std::uintptr_t) {
            Entity entity{};
            entity.id = entry.key;
            entity.kind = Kind::Loot;
            entity.label = id;
            entity.inTable = true;
            items.push_back(std::move(entity));
        });
    }
}

struct DespawnClock {
    std::int64_t now = 0;
    std::int64_t start = 0;
    std::int32_t tickPeriod = 0;
    std::uint64_t observedAt = 0;

    static constexpr std::int64_t maxLifetime = 30LL * 24 * 60 * 60 * 1000;

    DespawnTimer Deadline(std::int64_t end) const
    {
        if (!now || end < 1'000'000'000'000 || end - now > maxLifetime) return {};
        const auto remaining = std::max<std::int64_t>(0, end - now);
        // Keep the game deadline even at expiry so a stale sample can't revive it.
        return {end, observedAt + static_cast<std::uint64_t>(remaining)};
    }

    DespawnTimer FromRemoval(std::uintptr_t model, std::uintptr_t removeOffset) const
    {
        return now ? Deadline(ReadRemovalTimestamp(model, removeOffset)) : DespawnTimer{};
    }

    static std::int64_t ReadRemovalTimestamp(std::uintptr_t model, std::uintptr_t offset)
    {
        std::int64_t end = 0;
        return Il2Cpp::ReadPrimitiveInt64(RobRunMemory::ReadPtr(model + offset), end) ? end : 0;
    }

    DespawnTimer FromSpawn(std::uintptr_t model, std::uintptr_t spawnOffset,
        std::int64_t lifetime) const
    {
        if (!tickPeriod || lifetime <= 0 || lifetime > maxLifetime) return {};
        std::int32_t tick = -1;
        if (!Il2Cpp::ReadPrimitiveInt(RobRunMemory::ReadPtr(model + spawnOffset), tick) ||
            tick < 0 || tick > (now - start) / tickPeriod)
            return {};
        // The in-game timer uses TimeModel.GetTickStartTs(spawnTickIndex) + lifetime.
        return Deadline(start + static_cast<std::int64_t>(tick) * tickPeriod + lifetime);
    }
};

DespawnClock ReadDespawnClock(std::uintptr_t battle)
{
    DespawnClock clock;
    const auto time = RobRunMemory::ReadPtr(battle + rr::BattleModel::Time);
    if (!Il2Cpp::IsClass(time, "TimeModel")) return clock;
    const auto serverNow = RobRunMemory::ReadPtr(time + rr::TimeModel::ServerNow);
    if (!Il2Cpp::IsClass(serverNow, "SetNow")) return clock;
    std::int64_t now = 0;
    const auto readStartedAt = GetTickCount64();
    if (!RobRunMemory::ReadBytesFresh(serverNow + rr::SetNow::Time, &now, sizeof(now)))
        return clock;
    const auto readFinishedAt = GetTickCount64();
    // Require a plausible Unix timestamp from the battle clock.
    if (now < 1'000'000'000'000 || now > 9'999'999'999'999) return clock;
    clock.now = now;
    clock.observedAt = readStartedAt + (readFinishedAt - readStartedAt) / 2;
    const auto period = RobRunMemory::ReadInt32(time + rr::TimeModel::ServerTickPeriod);
    const auto start = RobRunMemory::ReadInt64(time + rr::TimeModel::ServerStartTs);
    if (period > 0 && period <= 1000 && start >= 1'000'000'000'000 && start <= now) {
        clock.start = start;
        clock.tickPeriod = period;
    }
    return clock;
}

std::int64_t ReadBagRemoveDelay()
{
    const auto references = ReadStaticObject("GameModels", rr::TypeInfo::GameModels);
    const auto klass = Il2Cpp::ClassOf(references);
    if (Il2Cpp::ClassNameOfClass(klass) != "References") return 0;
    const auto config = ReadModelReference(references, klass, "<LootConfig>k__BackingField");
    return Il2Cpp::IsClass(config, "LootConfig")
        ? RobRunMemory::ReadInt64(config + rr::LootConfig::CharacterLootRemoveDelay) : 0;
}

std::int64_t ReadCargoRemoveDelay(std::uintptr_t battle)
{
    const auto room = RobRunMemory::ReadPtr(battle + rr::BattleModel::BattleRoomModel);
    if (!Il2Cpp::IsClass(room, "RegionUserBattleRoomModel")) return 0;
    std::uintptr_t mode = 0;
    if (!ReadPrimitiveReference(RobRunMemory::ReadPtr(room + rr::RegionUserBattleRoomModel::BattleMode), mode) ||
        !Il2Cpp::IsClass(mode, "BattleModeDescription"))
        return 0;
    return RobRunMemory::ReadInt64(mode + rr::BattleModeDescription::CargoRemoveDelay);
}

bool ReadDropCollection(std::uintptr_t world, std::uintptr_t directOffset,
    std::uintptr_t viewOffset, std::vector<RobRunMemory::DictEntry>& entries)
{
    const bool direct = ReadCollection(world, directOffset, entries);
    if (direct && !entries.empty()) return true;
    return ReadCollection(world, viewOffset, entries) || direct;
}

void AddDroppedBags(std::uintptr_t world, const DespawnClock& clock, State& out)
{
    std::vector<RobRunMemory::DictEntry> entries;
    const bool read = ReadDropCollection(world, rr::WorldEntitiesModel::LootsInstance,
        rr::WorldEntitiesModel::Loots, entries);
    const auto lifetime = clock.tickPeriod && !entries.empty() ? ReadBagRemoveDelay() : 0;

    const auto start = out.entities.size();
    std::size_t interactionPositions = 0;
    if (read) {
        for (const auto& entry : entries) {
            if (out.entities.size() >= 4096) break;
            const auto klass = Il2Cpp::ClassOf(entry.value);
            if (!klass) continue;

            Vector3 position{};
            const auto transform = ReadModelReference(entry.value, klass, "<Transform>k__BackingField");
            if (!ReadModelPosition(transform, "_x", "_y", "_z", position)) {
                const auto interact = ReadModelReference(entry.value, klass, "<InteractPositionModel>k__BackingField");
                if (!ReadModelPosition(interact, "<X>k__BackingField", "<Y>k__BackingField", "<Z>k__BackingField", position))
                    continue;
                if constexpr (kProbes) ++interactionPositions;
            }

            Entity entity{};
            entity.id = entry.key;
            entity.kind = Kind::DroppedBag;
            entity.position = position;
            entity.label = KindName(entity.kind);
            if (lifetime > 0) {
                const auto spawnOffset = ReferenceFieldOffset(klass, "<SpawnTickIndex>k__BackingField");
                if (spawnOffset)
                    entity.despawn = clock.FromSpawn(entry.value, spawnOffset, lifetime);
            }
            const auto role = ReadModelReference(entry.value, klass, "<Role>k__BackingField");
            if (role > 0x10000) {
                const auto roleName = ReadIdentifiedId(RobRunMemory::ReadPtr(role + 0x18));
                if (!roleName.empty())
                    entity.label = roleName.find("Police") != std::string::npos ? "Cop Bag" : "Robber Bag";
            }
            out.entities.push_back(std::move(entity));
            ++out.loots;
        }
    }

    if constexpr (kProbes) {
        static ULONGLONG lastLog = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - lastLog > 5000) {
            lastLog = now;
            VeoxDiag("dropped bags: collectionRead=%d entries=%zu placed=%zu interactionPositions=%zu",
                read ? 1 : 0, entries.size(), out.entities.size() - start, interactionPositions);
        }
    }
}

struct CargoDropLayout {
    Kind kind;
    const char* clientEntityClass;
    const char* serverModelClass;
    std::uintptr_t serverId;
    std::uintptr_t transform;
    std::uintptr_t interactPosition;
    std::uintptr_t spawnTick;
    std::uintptr_t worldCollection;
    std::uintptr_t worldView;
    std::int64_t lifetime;
};

void AddCargoDrops(std::uintptr_t world, std::uintptr_t battle, std::uintptr_t battleEntities,
    const DespawnClock& clock, State& out)
{
    const CargoDropLayout layouts[] = {
        { Kind::Cargo, "CargoEntityModel", "CargoModel", rr::CargoModel::Id,
            rr::CargoModel::Transform, rr::CargoModel::InteractPosition, rr::CargoModel::SpawnTickIndex,
            rr::WorldEntitiesModel::CargosInstance, rr::WorldEntitiesModel::Cargos,
            clock.tickPeriod ? ReadCargoRemoveDelay(battle) : 0 },
        { Kind::VehicleLoot, "VehicleLootEntityModel", "VehicleLootModel", rr::VehicleLootModel::Id,
            rr::VehicleLootModel::Transform, rr::VehicleLootModel::InteractPosition, rr::VehicleLootModel::SpawnTickIndex,
            rr::WorldEntitiesModel::VehicleLootsInstance, rr::WorldEntitiesModel::VehicleLoots,
            rr::VehicleLootModel::RemoveDelayMs },
    };

    std::unordered_set<std::int32_t> placed;
    const auto add = [&](const CargoDropLayout& layout, std::int32_t id,
        std::uintptr_t server, std::uintptr_t clientEntity) {
        if (out.entities.size() >= 4096 || placed.contains(id) ||
            !Il2Cpp::IsClass(server, layout.serverModelClass))
            return;
        std::int32_t serverId = 0;
        if (!RobRunMemory::ReadBytes(server + layout.serverId, &serverId, sizeof(serverId)) || serverId != id)
            return;

        Entity entity{};
        if (!(clientEntity && ReadDropClientPosition(clientEntity, entity.position)) &&
            !ReadPositionModel(RobRunMemory::ReadPtr(server + layout.transform), entity.position) &&
            !ReadPositionModel(RobRunMemory::ReadPtr(server + layout.interactPosition), entity.position))
            return;

        entity.id = id;
        entity.kind = layout.kind;
        entity.label = KindName(entity.kind);
        entity.despawn = clock.FromSpawn(server, layout.spawnTick, layout.lifetime);
        if (entity.kind == Kind::Cargo) {
            const auto description = RobRunMemory::ReadPtr(server + rr::CargoModel::Description);
            auto label = ReadIdentifiedId(description);
            if (!label.empty()) entity.label = std::move(label);
            ReadCargoValueAndRarity(description, entity);
            // Revive the by-name split (bush / crystal / drug / cash / ...) so the
            // per-kind colours, toggles and the radar Bush Mode have a category to
            // work with instead of one flat "Cargo".
            entity.kind = ClassifyCargo(entity.label);
        } else {
            const auto cargo = RobRunMemory::ReadPtr(server + rr::VehicleLootModel::HasCargo);
            bool hasCargo = false;
            if (Il2Cpp::ReadPrimitiveBool(cargo, hasCargo) && hasCargo)
                entity.label = "Vehicle Loot [C]";
        }
        placed.insert(id);
        out.entities.push_back(std::move(entity));
        ++out.loots;
    };

    // The battle dictionary can report a drop before the world collection does.
    // Batch the object headers since most battle entities are unrelated.
    std::vector<RobRunMemory::DictEntry> entries;
    if (battleEntities > 0x10000 &&
        ReadCollection(battleEntities, rr::BattleEntitiesModel::EntityDict, entries) && !entries.empty()) {
        std::vector<std::uintptr_t> classes(entries.size());
        {
            Memory::ScopedScatter sc(TargetProcess, /*cached=*/true);
            if (sc) {
                for (std::size_t i = 0; i < entries.size(); ++i) {
                    if (entries[i].value > 0x10000)
                        TargetProcess.AddScatterReadRequest(sc, entries[i].value + rr::Object::klass,
                            &classes[i], sizeof(classes[i]));
                }
                TargetProcess.ExecuteScatterReadCached(sc);
            }
        }

        std::unordered_map<std::uintptr_t, const CargoDropLayout*> layoutsByClass;
        for (std::size_t i = 0; i < entries.size() && out.entities.size() < 4096; ++i) {
            const auto& entry = entries[i];
            const auto klass = classes[i];
            if (!klass) continue;
            auto [match, inserted] = layoutsByClass.try_emplace(klass, nullptr);
            if (inserted) {
                const auto className = Il2Cpp::ClassNameOfClass(klass);
                for (const auto& layout : layouts) {
                    if (className == layout.clientEntityClass) {
                        match->second = &layout;
                        break;
                    }
                }
            }
            if (!match->second) continue;
            std::int32_t entityId = 0;
            if (!RobRunMemory::ReadBytes(entry.value + rr::DropEntityModel::Id, &entityId, sizeof(entityId)) ||
                entityId != entry.key)
                continue;
            const auto server = RobRunMemory::ReadPtr(entry.value + rr::DropEntityModel::ServerModel);
            add(*match->second, entry.key, server, entry.value);
        }
    }

    const auto clientPlaced = placed.size();
    for (const auto& layout : layouts) {
        if (!ReadDropCollection(world, layout.worldCollection, layout.worldView, entries)) continue;
        for (const auto& entry : entries) {
            if (out.entities.size() >= 4096) break;
            add(layout, entry.key, entry.value, 0);
        }
    }

    if constexpr (kProbes) {
        static std::uint64_t lastLog = 0;
        const auto now = GetTickCount64();
        if (now - lastLog > 5000) {
            lastLog = now;
            VeoxDiag("cargo drops: battle=%zu additionalWorld=%zu", clientPlaced, placed.size() - clientPlaced);
        }
    }
}

bool IsLootKind(Kind kind)
{
    return kind == Kind::StaticLoot || kind == Kind::RandomLoot || kind == Kind::Loot;
}

void AddDictionary(std::uintptr_t world, std::uintptr_t dictionaryOffset, Kind kind,
    const PositionReader& readPosition, State& out, int& kindCounter)
{
    std::vector<RobRunMemory::DictEntry> entries;
    if (!ReadCollection(world, dictionaryOffset, entries)) return;

    for (const auto& entry : entries) {
        const std::uintptr_t model = entry.value;
        if (model <= 0x10000) continue;
        if (IsLootKind(kind) && IsLootTaken(model)) continue;

        Vector3 position{};
        if (!readPosition(model, position) || !ValidPosition(position)) continue;

        Entity entity{};
        entity.id = entry.key;
        entity.kind = kind;
        entity.position = position;
        entity.label = KindName(kind);
        out.entities.push_back(std::move(entity));
        ++kindCounter;

        if (out.entities.size() >= 4096) return;
    }
}

// High-speed scatter reader for description-based world collections.
// Reduces hundreds of individual DMA round trips down to two batched transactions.
void AddDictionaryDescriptionScatter(std::uintptr_t world, std::uintptr_t dictionaryOffset, Kind kind,
    std::uintptr_t descriptionOffset, std::uintptr_t positionOffset, State& out, int& kindCounter)
{
    std::vector<RobRunMemory::DictEntry> entries;
    if (!ReadCollection(world, dictionaryOffset, entries) || entries.empty()) return;

    struct ItemWork {
        std::int32_t id = 0;
        std::uintptr_t model = 0;
        std::uintptr_t desc = 0;
        Vector3 position{};
    };
    std::vector<ItemWork> work;
    work.reserve(entries.size());
    const bool lootKindA = IsLootKind(kind);
    for (const auto& e : entries) {
        if (e.value <= 0x10000) continue;
        if (lootKindA && IsLootTaken(e.value)) continue;
        work.push_back({ e.key, e.value, 0, {} });
    }
    if (work.empty()) return;
    // Phase 1: scatter read description pointers
    Memory::ScopedScatter sc1(TargetProcess, /*cached=*/true);
    if (sc1) {
        for (auto& item : work) {
            TargetProcess.AddScatterReadRequest(sc1, item.model + descriptionOffset, &item.desc, sizeof(std::uintptr_t));
        }
        TargetProcess.ExecuteScatterReadCached(sc1);
    }

    // Phase 2: scatter read positions from valid description pointers
    std::vector<std::size_t> validDesc;
    validDesc.reserve(work.size());
    for (std::size_t i = 0; i < work.size(); ++i) {
        if (work[i].desc > 0x10000)
            validDesc.push_back(i);
    }

    if (!validDesc.empty()) {
        Memory::ScopedScatter sc2(TargetProcess, /*cached=*/true);
        if (sc2) {
            for (auto idx : validDesc) {
                TargetProcess.AddScatterReadRequest(sc2, work[idx].desc + positionOffset, &work[idx].position, sizeof(Vector3));
            }
            TargetProcess.ExecuteScatterReadCached(sc2);
        }
    }

    for (auto idx : validDesc) {
        const auto& item = work[idx];
        if (ValidPosition(item.position) && (item.position.x != 0.f || item.position.y != 0.f || item.position.z != 0.f)) {
            Entity entity{};
            entity.id = item.id;
            entity.kind = kind;
            entity.position = item.position;
            if (kind != Kind::RandomLoot) {
                std::string name = ReadIdentifiedId(item.desc);
                entity.label = LooksLikeId(name) ? std::move(name) : KindName(kind);
            }
            out.entities.push_back(std::move(entity));
            ++kindCounter;
            if (out.entities.size() >= 4096) break;
        }
    }
}

void AddTimedPlacedLoot(std::uintptr_t world, std::uintptr_t dictionaryOffset, Kind kind,
    const char* modelClass, std::uintptr_t positionOffset, std::uintptr_t timerOffset,
    const DespawnClock& clock, State& out)
{
    std::vector<RobRunMemory::DictEntry> entries;
    if (!ReadCollection(world, dictionaryOffset, entries)) return;
    for (const auto& entry : entries) {
        if (out.entities.size() >= 4096) break;
        if (!Il2Cpp::IsClass(entry.value, modelClass)) continue;
        Entity entity{};
        if (kind == Kind::FurnitureLoot) {
            entity.despawn = clock.FromSpawn(entry.value, timerOffset, rr::FurnitureLootModel::LifetimeMs);
        } else {
            const auto end = DespawnClock::ReadRemovalTimestamp(entry.value, timerOffset);
            if (kind == Kind::BuildingLoot && end == rr::BuildingLootModel::InactiveRemoveTs) continue;
            entity.despawn = clock.Deadline(end);
        }
        const auto position = RobRunMemory::ReadPtr(entry.value + positionOffset);
        if (!ReadPositionModel(position, entity.position)) continue;
        entity.id = entry.key;
        entity.kind = kind;
        entity.label = KindName(kind);
        out.entities.push_back(std::move(entity));
        ++out.loots;
    }
}

} // namespace

bool FindInventoryItemValue(int itemIndex, InventoryItemValue& value)
{
    EnsureLiveItemPrices();
    const auto it = g_inventoryItemValues.find(itemIndex);
    if (it == g_inventoryItemValues.end()) return false;
    value = it->second;
    return true;
}

std::uintptr_t FindWorldEntities(std::uintptr_t battleModel, std::uintptr_t battleEntities)
{
    if (battleModel <= 0x10000) return 0;

    // Dump path: BattleModel+0x510 -> WorldEntitiesModel.
    std::uintptr_t world = 0;
    {
        const std::uintptr_t candidate = RobRunMemory::ReadPtr(
            battleModel + rr::BattleModel::WorldEntitiesModel);
        if (WorldLooksValid(candidate))
            world = candidate;
    }

    // Older sessions expose the same model at BattleEntitiesModel+0x60.
    if (!world && battleEntities > 0x10000) {
        const std::uintptr_t candidate = RobRunMemory::ReadPtr(
            battleEntities + rr::BattleEntitiesModel::WorldEntitiesModel);
        if (WorldLooksValid(candidate))
            world = candidate;
    }

    // Older BattleModel slot.
    if (!world) {
        const std::uintptr_t candidate = RobRunMemory::ReadPtr(
            battleModel + rr::BattleModel::WorldEntitiesModelAlt);
        if (WorldLooksValid(candidate))
            world = candidate;
    }
    return world;
}

static std::uintptr_t GrenadeFieldOffset(std::uintptr_t object, const char* name, std::uint8_t type)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(object), name, field) ||
        field.offset < 0x10 || field.offset >= 0x400 || field.typeCode != type) return 0;
    return static_cast<std::uintptr_t>(field.offset);
}

static void ReadGrenadeContact(std::uintptr_t client, GrenadeContactLayout& layout, GrenadeSample& sample)
{
    if (!layout.flyPhysics)
        layout.flyPhysics = GrenadeFieldOffset(sample.model, "<FlyPhysics>k__BackingField", rr::Il2CppType::CodeClass);
    if (layout.flyPhysics) {
        const auto physics = RobRunMemory::ReadPtr(sample.model + layout.flyPhysics);
        if (physics > 0x10000) {
            if (!layout.isSleeping)
                layout.isSleeping = GrenadeFieldOffset(physics, "_isSleeping", rr::Il2CppType::CodeBoolean);
            std::uint8_t sleeping = 0;
            sample.settled = layout.isSleeping &&
                RobRunMemory::ReadBytesFresh(physics + layout.isSleeping, &sleeping, sizeof(sleeping)) && sleeping == 1;
        }
    }

    if (client <= 0x10000 || sample.settled) return;
    if (!layout.clientCollision)
        layout.clientCollision = GrenadeFieldOffset(client, "<CollisionPoint>k__BackingField", rr::Il2CppType::CodeClass);
    if (!layout.clientCollision) return;
    const auto collision = RobRunMemory::ReadPtr(client + layout.clientCollision);
    if (collision <= 0x10000) return;
    if (!layout.hasCollision)
        layout.hasCollision = GrenadeFieldOffset(collision, "HasCollision", rr::Il2CppType::CodeBoolean);
    if (!layout.collisionPoint)
        layout.collisionPoint = GrenadeFieldOffset(collision, "CollisionPoint", 0x11); // Inline value type
    std::uint8_t hasCollision = 0;
    Vector3 position{};
    if (layout.hasCollision && layout.collisionPoint &&
        RobRunMemory::ReadBytesFresh(collision + layout.hasCollision, &hasCollision, sizeof(hasCollision)) &&
        hasCollision == 1 &&
        RobRunMemory::ReadBytesFresh(collision + layout.collisionPoint, &position, sizeof(position)) &&
        ValidPosition(position) && !position.IsZero()) sample.contact = position;
}

bool ReadGrenadeSamples(std::uintptr_t world, const std::vector<RobRunMemory::DictEntry>& entities,
    GrenadeContactLayout& layout, std::vector<GrenadeSample>& out, std::size_t& discovered)
{
    out.clear();
    discovered = 0;
    std::vector<RobRunMemory::DictEntry> entries;
    if (!ReadCollection(world, rr::WorldEntitiesModel::Grenades, entries, 512)) return false;
    discovered = entries.size();
    if (entries.empty()) return true;

    struct ReadWork {
        GrenadeSample sample;
        std::uintptr_t client = 0;
        std::uintptr_t positionAddress = 0;
        DWORD bytesRead = 0;
        DWORD descriptionBytes = 0;
    };
    constexpr std::size_t maxSamples = 32;
    std::vector<ReadWork> work;
    work.reserve(std::min(entries.size(), maxSamples));
    auto validPointer = [](std::uintptr_t value) {
        return value > 0x10000 && value < 0x7FFFFFFFFFFF;
    };
    for (auto entry = entries.rbegin(); entry != entries.rend() && work.size() < maxSamples; ++entry) {
        if (!validPointer(entry->value)) continue;

        std::uintptr_t source = 0;
        std::uintptr_t client = 0;
        std::uintptr_t offset = rr::GrenadeTransformModel::Position;
        const auto entity = std::find_if(entities.begin(), entities.end(), [&](const auto& item) {
            return item.key == entry->key && validPointer(item.value);
        });
        // Replication can leave the server transform at zero while the game
        // draws the grenade from the client movement model.
        if (entity != entities.end() &&
            RobRunMemory::ReadPtr(entity->value + rr::GrenadeEntityModel::ServerModel) == entry->value) {
            client = RobRunMemory::ReadPtr(entity->value + rr::GrenadeEntityModel::ClientModel);
            if (validPointer(client)) {
                const auto movement = RobRunMemory::ReadPtr(client + rr::GrenadeClientModel::Position);
                if (validPointer(movement) && Il2Cpp::IsClass(movement, "SetMovementModel")) {
                    source = movement;
                    offset = rr::SetMovementModel::Position;
                }
            }
        }
        if (!source) source = RobRunMemory::ReadPtr(entry->value + rr::GrenadeModel::Transform);
        if (!validPointer(source)) continue;

        auto& item = work.emplace_back();
        item.client = client;
        auto& sample = item.sample;
        sample.id = entry->key;
        sample.model = entry->value;
        sample.transform = source;
        item.positionAddress = source + offset;
    }
    if (work.empty()) return true;

    Memory::ScopedScatter scatter(TargetProcess);
    if (!scatter) return false;
    for (auto& item : work) {
        VMMDLL_Scatter_PrepareEx(scatter, item.positionAddress, sizeof(item.sample.position),
            reinterpret_cast<PBYTE>(&item.sample.position), &item.bytesRead);
        VMMDLL_Scatter_PrepareEx(scatter, item.sample.model + rr::GrenadeModel::Description,
            sizeof(item.sample.description), reinterpret_cast<PBYTE>(&item.sample.description), &item.descriptionBytes);
    }
    if (!TargetProcess.ExecuteReadScatter(scatter)) return false;

    for (auto& item : work) {
        auto& sample = item.sample;
        if (item.descriptionBytes != sizeof(sample.description) || !validPointer(sample.description))
            sample.description = 0;
        if (item.bytesRead == sizeof(sample.position) && ValidPosition(sample.position) && !sample.position.IsZero()) {
            ReadGrenadeContact(item.client, layout, sample);
            out.push_back(sample);
        }
    }
    return true;
}

static float ReadGrenadeRadiusField(std::uintptr_t object, const char* fieldName)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(object), fieldName, field) ||
        field.offset < 0x10 || field.offset >= 0x400) return 0.f;
    const auto address = object + static_cast<std::uintptr_t>(field.offset);
    float radius = 0.f;
    switch (field.typeCode) {
    case 0x08: // Int32
        radius = static_cast<float>(RobRunMemory::ReadInt32(address));
        break;
    case 0x09: // UInt32
        radius = static_cast<float>(RobRunMemory::ReadUInt32(address));
        break;
    case 0x0C: // Single
        radius = RobRunMemory::ReadFloat(address);
        break;
    case 0x0D: { // Double
        double value = 0.0;
        if (RobRunMemory::ReadBytes(address, &value, sizeof(value))) radius = static_cast<float>(value);
        break;
    }
    case rr::Il2CppType::CodeClass:
    case rr::Il2CppType::CodeGenericInstance:
        Il2Cpp::ReadPrimitiveFloat(RobRunMemory::ReadPtr(address), radius);
        break;
    default:
        break;
    }
    return std::isfinite(radius) && radius >= 0.1f && radius <= 100.f ? radius : 0.f;
}

float ReadGrenadeEffectRadius(std::uintptr_t description)
{
    const float specialEffect = ReadGrenadeRadiusField(description, "<SpecialEffectsRadius>k__BackingField");
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(description), "<InstantDamage>k__BackingField", field) ||
        field.offset < 0x10 || field.offset >= 0x400 ||
        (field.typeCode != rr::Il2CppType::CodeClass && field.typeCode != rr::Il2CppType::CodeObject))
        return specialEffect;

    const auto instantDamage = RobRunMemory::ReadPtr(description + static_cast<std::uintptr_t>(field.offset));
    const float damageRange = ReadGrenadeRadiusField(instantDamage, "<MaxDamageDistance>k__BackingField");
    return std::max(damageRange, specialEffect);
}

bool Read(std::uintptr_t battleModel, std::uintptr_t battleEntities, State& out, bool readKeyDoors,
    std::uintptr_t battleUpdater)
{
    out = State{};
    if (battleModel <= 0x10000) return false;
    const std::uintptr_t world = FindWorldEntities(battleModel, battleEntities);
    if (world <= 0x10000) {
        static int failCount = 0;
        if ((++failCount % 50) == 1)
            DLOG("WorldRead: no valid world ptr (bm=0x%llx be=0x%llx) fails=%d",
                 (unsigned long long)battleModel, (unsigned long long)battleEntities, failCount);
        return false;
    }

    out.worldPtr = world;
    out.valid = true;
    const auto despawnClock = ReadDespawnClock(battleModel);

    // Read vehicles FIRST so they are never truncated by the 4096-entity cap
    // on dense maps with thousands of loot/container objects.
    AddDictionary(world, rr::WorldEntitiesModel::Cars, Kind::Car,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t transform = RobRunMemory::ReadPtr(
                model + rr::CarModel::Transform);
            return ReadVehiclePosition(transform, position);
        }, out, out.vehicles);

    AddDictionary(world, rr::WorldEntitiesModel::Helicopters, Kind::Helicopter,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t transform = RobRunMemory::ReadPtr(
                model + rr::HelicopterModel::Transform);
            return ReadVehiclePosition(transform, position);
        }, out, out.vehicles);

    // Vehicles describe themselves by model id ("fukurou_spark_9", ...) on the
    // description object. That id is what the loot filter matches an icon on,
    // so replace the generic "Car"/"Helicopter" label with it.
    {
        std::unordered_map<std::int32_t, std::size_t> idx;
        for (std::size_t i = 0; i < out.entities.size(); ++i) {
            const auto k = out.entities[i].kind;
            if (k == Kind::Car || k == Kind::Helicopter)
                idx[out.entities[i].id] = i;
        }
        auto labelVehicles = [&](std::uintptr_t dictOffset, std::uintptr_t descriptionOffset, std::uintptr_t transformOffset) {
            std::vector<RobRunMemory::DictEntry> entries;
            if (!ReadCollection(world, dictOffset, entries)) return;
            for (const auto& e : entries) {
                auto it = idx.find(e.key);
                if (it == idx.end() || e.value <= 0x10000) continue;
                const std::uintptr_t desc = RobRunMemory::ReadPtr(e.value + descriptionOffset);
                std::string id = ReadIdentifiedId(desc);
                if (!id.empty())
                    out.entities[it->second].label = std::move(id);
                const std::uintptr_t tf = RobRunMemory::ReadPtr(e.value + transformOffset);
                float yaw = 0.f;
                if (ReadVehicleYaw(tf, yaw)) {
                    out.entities[it->second].yaw = yaw;
                    out.entities[it->second].hasYaw = true;
                }
            }
        };
        labelVehicles(rr::WorldEntitiesModel::Cars, rr::CarModel::Description, rr::CarModel::Transform);
        labelVehicles(rr::WorldEntitiesModel::Helicopters, rr::HelicopterModel::Description, rr::HelicopterModel::Transform);
    }

    // Also pick up any generic VehicleModel entries not already listed in Cars/Helicopters.
    {
        std::unordered_set<int> seenVehIds;
        seenVehIds.reserve(out.entities.size());
        for (const auto& e : out.entities) seenVehIds.insert(e.id);
        std::vector<RobRunMemory::DictEntry> vehEntries;
        if (ReadCollection(world, rr::WorldEntitiesModel::Vehicles, vehEntries)) {
            for (const auto& entry : vehEntries) {
                if (entry.value <= 0x10000 || seenVehIds.count(entry.key)) continue;
                const std::uintptr_t transform = RobRunMemory::ReadPtr(
                    entry.value + rr::VehicleModel::Transform);
                Vector3 position{};
                if (!ReadVehiclePosition(transform, position)) continue;
                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::Vehicle;
                entity.position = position;
                float yaw = 0.f;
                if (ReadVehicleYaw(transform, yaw)) {
                    entity.yaw = yaw;
                    entity.hasYaw = true;
                }
                entity.label = KindName(Kind::Vehicle);
                out.entities.push_back(std::move(entity));
                seenVehIds.insert(entry.key);
                ++out.vehicles;
            }
        }
    }

    const std::size_t containerStart = out.entities.size();
    AddDictionary(world, rr::WorldEntitiesModel::Containers, Kind::Container,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t positionModel = RobRunMemory::ReadPtr(
                model + rr::ContainerModel::Position);
            if (RobRunMemory::ReadVector3(positionModel + 0x10, position))
                return true;
            const std::uintptr_t description = RobRunMemory::ReadPtr(
                model + rr::ContainerModel::Description);
            return RobRunMemory::ReadVector3(description + 0x30, position);
        }, out, out.containers);

    // Container empty flag is read after the position pass so the ESP can
    // label searched containers without re-walking the dictionary.
    std::vector<RobRunMemory::DictEntry> containerEntries;
    if (ReadCollection(world, rr::WorldEntitiesModel::Containers, containerEntries)) {
        std::unordered_map<std::int32_t, std::size_t> containerIndex;
        for (std::size_t i = containerStart; i < out.entities.size(); ++i)
            containerIndex[out.entities[i].id] = i;

        for (const auto& entry : containerEntries) {
            const auto it = containerIndex.find(entry.key);
            if (it == containerIndex.end()) continue;
            const std::uintptr_t wrapper = RobRunMemory::ReadPtr(
                entry.value + rr::ContainerModel::IsEmpty);
            bool empty = false;
            if (wrapper > 0x10000 && Il2Cpp::ReadPrimitiveBool(wrapper, empty)) {
                auto& entity = out.entities[it->second];
                entity.hasEmptyFlag = true;
                entity.empty = empty;
            }

            // Container type lives behind LocationContainerDescription.ContainerDescriptionFunc;
            // the description object itself carries only an entity id.
            const std::uintptr_t desc = RobRunMemory::ReadPtr(
                entry.value + rr::ContainerModel::Description);
            const std::uintptr_t containerDesc = ReadFuncIdentifiedTarget(
                desc, rr::LocationContainerDescriptionModel::ContainerDescriptionFunc);
            const std::string id = ReadIdentifiedId(containerDesc);
            if (LooksLikeId(id))
                out.entities[it->second].label = id;
        }
    }

    AddDroppedBags(world, despawnClock, out);
    AddCargoDrops(world, battleModel, battleEntities, despawnClock, out);

    EnsureLiveItemPrices();

    const std::size_t staticLootStart = out.entities.size();
    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::StaticLootObjects, Kind::StaticLoot,
        rr::StaticLootObjectModel::Description, 0x30, out, out.loots);

    const std::size_t randomLootStart = out.entities.size();
    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::RandomLootObjects, Kind::RandomLoot,
        rr::RandomLootObjectModel::Description, 0x24, out, out.loots);

    // Enrich static loot labels with item names
    // desc → delegate (Func) → target (closure) → item desc → Identified.Id
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::StaticLootObjects, entries)) {
            std::unordered_map<std::int32_t, std::size_t> idx;
            for (std::size_t i = staticLootStart; i < randomLootStart; ++i)
                idx[out.entities[i].id] = i;
            for (const auto& e : entries) {
                auto it = idx.find(e.key);
                if (it == idx.end()) continue;
                const std::uintptr_t desc = RobRunMemory::ReadPtr(
                    e.value + rr::StaticLootObjectModel::Description);
                if (desc <= 0x10000) continue;
                const std::uintptr_t func = RobRunMemory::ReadPtr(
                    desc + rr::StaticLootObjectDescription::LootItemFunc);
                if (func <= 0x10000) continue;
                const std::uintptr_t selectedLoot = ResolveDescriptionDelegate(
                    func, "<>c__DisplayClass35_0", "lootObjectItemDescription");
                const std::string selectedId = Il2Cpp::IsClass(selectedLoot, "LootObjectItemDescription")
                    ? ReadIdentifiedId(selectedLoot) : std::string{};
                const std::uintptr_t target = RobRunMemory::ReadPtr(func + 0x20);
                const std::uintptr_t lootObjectItem = selectedId.empty() && target > 0x10000
                    ? RobRunMemory::ReadPtr(target + 0x10) : selectedLoot;
                if (lootObjectItem <= 0x10000) continue;

                const std::string lootId = ReadIdentifiedId(lootObjectItem);
                if (IsPaintingId(lootId)) {
                    auto& entity = out.entities[it->second];
                    entity.label = lootId;
                    const std::uintptr_t invDesc = ResolveInventoryItemDescription(lootObjectItem);
                    if (invDesc > 0x10000) {
                        const int r = RobRunMemory::ReadInt32(
                            invDesc + rr::InventoryItemDescriptionModel::Rarity);
                        if (r > 0 && r <= 6)
                            entity.rarity = r;
                        int basePrice = 0, sellPrice = 0;
                        if (ReadItemPrices(invDesc, basePrice, sellPrice) && sellPrice > 0) {
                            entity.value = sellPrice;
                            entity.hasValue = true;
                        }
                    }
                    continue;
                }

                // Second hop: the loot object names the pickup, the inventory
                // item behind it names the actual tiered item.
                std::uintptr_t invDesc = ResolveItemDescriptionDeep(lootObjectItem);
                int basePrice = 0, sellPrice = 0;
                if (!ReadItemPrices(invDesc, basePrice, sellPrice)) {
                    // The id-validated hop can miss; a description that yields
                    // real prices is equally proof it is the item description.
                    const std::uintptr_t candidate = ReadFuncTarget(
                        lootObjectItem, rr::LootObjectItemDescriptionModel::ItemDescriptionFunc);
                    int candBase = 0, candSell = 0;
                    if (candidate > 0x10000 && ReadItemPrices(candidate, candBase, candSell)) {
                        invDesc = candidate;
                        basePrice = candBase;
                        sellPrice = candSell;
                    }
                }
                // The object actually sitting in the world is the authority on
                // what it is; the item description behind it only supplies tier
                // and rarity. Preferring the description first is what labelled
                // an Eclipse bottle as a Golden Jaguar - one id apart.
                std::string name = ReadIdentifiedId(lootObjectItem);
                if (!IsKnownItemId(name)) {
                    const std::string descId = ReadIdentifiedId(invDesc);
                    if (IsKnownItemId(descId)) name = descId;
                    else if (!LooksLikeId(name)) name = descId;
                }
                if (LooksLikeId(name))
                    out.entities[it->second].label = std::move(name);

                if (invDesc > 0x10000) {
                    const std::string descId = ReadIdentifiedId(invDesc);
                    const std::string shownId = out.entities[it->second].label;
                    if (LenientEquals(descId, shownId)) {
                        const int rarity = RobRunMemory::ReadInt32(
                            invDesc + rr::InventoryItemDescriptionModel::Rarity);
                        if (rarity > 0 && rarity <= 6)
                            out.entities[it->second].rarity = rarity;
                    }
                }

                if (sellPrice > 0) {
                    out.entities[it->second].value = sellPrice;
                    out.entities[it->second].hasValue = true;
                }
                LiveItemInfo regInfo{};
                if (LookupLiveItemInfo(out.entities[it->second].label, regInfo)) {
                    if (!out.entities[it->second].hasValue && regInfo.sellPrice > 0) {
                        out.entities[it->second].value = regInfo.sellPrice;
                        out.entities[it->second].hasValue = true;
                    }
                    if (out.entities[it->second].rarity == 0 && regInfo.rarity > 0)
                        out.entities[it->second].rarity = regInfo.rarity;
                }

                // One sample, so the shipped sell price can be compared with the
                // database's number without guessing which one is the buy price.
                static bool s_loggedPrices = !kProbes;
                if (!s_loggedPrices && (sellPrice > 0 || basePrice > 0)) {
                    s_loggedPrices = true;
                    VeoxDiag("price probe: id='%s' base=%d sell=%d",
                        ReadIdentifiedId(invDesc).c_str(), basePrice, sellPrice);
                }
            }
        }
    }

    // The selected loot description comes from _item.Value on the model.
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::RandomLootObjects, entries)) {
            std::unordered_map<std::int32_t, std::size_t> idx;
            for (std::size_t i = randomLootStart; i < out.entities.size(); ++i)
                idx[out.entities[i].id] = i;
            for (const auto& e : entries) {
                auto it = idx.find(e.key);
                if (it == idx.end()) continue;

                auto& entity = out.entities[it->second];
                const std::uintptr_t wrapper = RobRunMemory::ReadPtr(
                    e.value + rr::RandomLootObjectModel::Item);
                const std::uintptr_t klass = Il2Cpp::ClassOf(wrapper);
                const std::string wrapperClass = Il2Cpp::ClassNameOfClass(klass);
                const bool verifiedLayout = wrapperClass == "ReferenceData`1" &&
                    Il2Cpp::NamespaceOfClass(klass) == "Framework.Replication.Data.Primitive";

                std::uintptr_t value = 0;
                const bool valueRead = verifiedLayout && RobRunMemory::ReadBytes(
                    wrapper + rr::ReferenceData::Value, &value, sizeof(value));
                if (valueRead && Il2Cpp::IsClass(value, "LootObjectItemDescription")) {
                    const std::string lootId = ReadIdentifiedId(value);
                    std::uintptr_t invDesc = ResolveInventoryItemDescription(value);
                    const std::string invId = invDesc > 0x10000 ? ReadIdentifiedId(invDesc) : std::string{};
                    if (IsKnownItemId(invId))
                        entity.label = invId;
                    else if (LooksLikeId(lootId))
                        entity.label = lootId;
                    else if (LooksLikeId(invId))
                        entity.label = invId;

                    bool priced = false;
                    if (invDesc > 0x10000) {
                        int basePrice = 0, sellPrice = 0;
                        if (ReadItemPrices(invDesc, basePrice, sellPrice) && sellPrice > 0) {
                            entity.value = sellPrice;
                            entity.hasValue = true;
                            priced = true;
                        }
                        const int r = RobRunMemory::ReadInt32(
                            invDesc + rr::InventoryItemDescriptionModel::Rarity);
                        if (r > 0 && r <= 6)
                            entity.rarity = r;
                    }
                    LiveItemInfo regInfo{};
                    if (LookupLiveItemInfo(entity.label, regInfo)) {
                        if (!priced && regInfo.sellPrice > 0) {
                            entity.value = regInfo.sellPrice;
                            entity.hasValue = true;
                        }
                        if (entity.rarity == 0 && regInfo.rarity > 0)
                            entity.rarity = regInfo.rarity;
                    }
                }

                if constexpr (kProbes) {
                    static bool s_probedRandom = false;
                    if (!s_probedRandom) {
                        s_probedRandom = true;
                        VeoxDiag("probeRandom: placement=%d model=%llX wrapper=%llX class=%s valueRead=%d id='%s'",
                            e.key, (unsigned long long)e.value, (unsigned long long)wrapper,
                            wrapperClass.c_str(), valueRead, entity.label.c_str());
                        ProbeWords("  random.item", wrapper, 4);
                    }
                }
            }
        }
    }

    const std::size_t grenadeStart = out.entities.size();
    AddDictionary(world, rr::WorldEntitiesModel::Grenades, Kind::Grenade,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t transform = RobRunMemory::ReadPtr(
                model + rr::GrenadeModel::Transform);
            return RobRunMemory::ReadVector3(
                transform + rr::GrenadeTransformModel::Position, position);
        }, out, out.grenades);

    // Tag smoke grenades (only settled smoke clouds should occlude vischeck,
    // never frag/flash grenades or un-detonated throws in mid-flight).
    if (out.entities.size() > grenadeStart) {
        std::vector<RobRunMemory::DictEntry> gEntries;
        if (ReadCollection(world, rr::WorldEntitiesModel::Grenades, gEntries, 256)) {
            std::unordered_map<int, std::size_t> gIdx;
            for (std::size_t i = grenadeStart; i < out.entities.size(); ++i)
                gIdx[out.entities[i].id] = i;
            for (const auto& e : gEntries) {
                auto it = gIdx.find(e.key);
                if (it == gIdx.end() || e.value <= 0x10000) continue;
                if (Il2Cpp::IsClass(e.value, "GrenadeModel"))
                    out.entities[it->second].despawn =
                        despawnClock.FromRemoval(e.value, rr::GrenadeModel::RemoveTs);
                const std::uintptr_t desc = RobRunMemory::ReadPtr(e.value + rr::GrenadeModel::Description);
                std::string id = ReadIdentifiedId(desc);
                if (!id.empty()) {
                    std::string lower = id;
                    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    out.entities[it->second].label = std::move(id);
                    if (lower.find("smoke") != std::string::npos) {
                        if (!g_grenadeFlyPhysOff)
                            g_grenadeFlyPhysOff = GrenadeFieldOffset(e.value, "<FlyPhysics>k__BackingField", rr::Il2CppType::CodeClass);
                        bool settled = false;
                        if (g_grenadeFlyPhysOff) {
                            const auto phys = RobRunMemory::ReadPtr(e.value + g_grenadeFlyPhysOff);
                            if (phys > 0x10000) {
                                if (!g_grenadeIsSleepOff)
                                    g_grenadeIsSleepOff = GrenadeFieldOffset(phys, "_isSleeping", rr::Il2CppType::CodeBoolean);
                                std::uint8_t sleeping = 0;
                                settled = g_grenadeIsSleepOff &&
                                    RobRunMemory::ReadBytes(phys + g_grenadeIsSleepOff, &sleeping, sizeof(sleeping)) &&
                                    sleeping == 1;
                            }
                        }
                        out.entities[it->second].isActiveSmoke = settled;
                    }
                }
            }
        }
    }

    // --- New dump: containers, storage and safes (scatter-accelerated) -
    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::LootNodes, Kind::LootNode,
        rr::LootNodeModel::Description, rr::LootNodeModel::DescriptionPosition, out, out.containers);

    // Loot node type lives behind LocationLootNodeDescription.LootNodeDescriptionFunc;
    // the description object itself only holds an entity id, not a name.
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::LootNodes, entries)) {
            std::unordered_map<std::int32_t, std::size_t> idx;
            for (std::size_t i = 0; i < out.entities.size(); ++i)
                if (out.entities[i].kind == Kind::LootNode)
                    idx[out.entities[i].id] = i;
            for (const auto& e : entries) {
                auto it = idx.find(e.key);
                if (it == idx.end() || e.value <= 0x10000) continue;
                const std::uintptr_t desc = RobRunMemory::ReadPtr(
                    e.value + rr::LootNodeModel::Description);
                const std::uintptr_t nodeDesc = ReadFuncIdentifiedTarget(
                    desc, rr::LocationLootNodeDescriptionModel::LootNodeDescriptionFunc);
                const std::string id = ReadIdentifiedId(nodeDesc);
                if (LooksLikeId(id))
                    out.entities[it->second].label = id;
            }
        }
    }

    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::SafeDoors, Kind::SafeDoor,
        rr::SafeDoorModel::Description, rr::SafeDoorModel::DescriptionPosition, out, out.containers);

    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::StorageBoxes, Kind::StorageBox,
        rr::StorageBoxModel::DescriptionModel, rr::StorageBoxModel::DescriptionPosition, out, out.containers);

    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::Shelvings, Kind::Shelving,
        rr::ShelvingModel::DescriptionModel, rr::ShelvingModel::DescriptionPosition, out, out.containers);

    // CollectionTables
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::CollectionTables, entries)) {
            for (const auto& entry : entries) {
                const std::uintptr_t model = entry.value;
                if (model <= 0x10000) continue;

                const std::uintptr_t descModel = RobRunMemory::ReadPtr(
                    model + rr::CollectionTableModel::DescriptionModel);
                const std::uintptr_t locDesc = descModel > 0x10000
                    ? RobRunMemory::ReadPtr(descModel + rr::CollectionTableModel::DescValue) : 0;
                if (locDesc <= 0x10000) continue;

                Vector3 position{};
                if (!RobRunMemory::ReadVector3(locDesc + rr::CollectionTableModel::Position, position) ||
                    !ValidPosition(position))
                    continue;

                const float yaw = RobRunMemory::ReadFloat(
                    locDesc + rr::CollectionTableModel::Orientation + 0x04);
                const bool hasYaw = std::isfinite(yaw) && yaw != 0.f;

                int cash = 0;
                const std::uintptr_t rewardModel = RobRunMemory::ReadPtr(
                    model + rr::CollectionTableModel::RewardModel);
                if (rewardModel > 0x10000) {
                    const std::uintptr_t rewardData = RobRunMemory::ReadPtr(rewardModel + 0x10);
                    if (rewardData > 0x10000) {
                        for (std::uintptr_t off : { (std::uintptr_t)0x18, (std::uintptr_t)0x20 }) {
                            const std::uintptr_t cashData = RobRunMemory::ReadPtr(rewardData + off);
                            if (cashData > 0x10000) {
                                int val = RobRunMemory::ReadInt32(cashData + rr::CashAmountData::Value);
                                if (val > 0 && val < 100000000) { cash = val; break; }
                            }
                        }
                    }
                }

                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::CollectionTable;
                entity.position = position;
                entity.cashAmount = cash;
                entity.hasCashAmount = (cash > 0);
                entity.yaw = yaw;
                entity.hasYaw = hasYaw;
                entity.label = "Collection Table";
                out.entities.push_back(std::move(entity));
                ++out.containers;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    AddDictionaryDescriptionScatter(world, rr::WorldEntitiesModel::PlotContainers, Kind::PlotContainer,
        rr::PlotContainerModel::Description, rr::PlotContainerModel::DescriptionPosition, out, out.containers);

    // Contents of vehicle trunks and plot containers/tables, so an item can be
    // shown in place instead of only when it is lying on the ground.
    if (ConfigInstance.LootFilter.ReadVehicleInventories) {
        AddVehicleTrunkContents(world, out.entities);
        AddPlotContainerContents(world, out.entities);
    }
    // Trunk and table contents carry no position of their own: they belong to the
    // vehicle or container whose dictionary id they share.
    for (auto& entry : out.entities) {
        if (!entry.inVehicle && !entry.inTable) continue;
        for (const auto& parent : out.entities) {
            if (parent.id != entry.id) continue;
            if (entry.inVehicle && parent.kind != Kind::Car && parent.kind != Kind::Helicopter) continue;
            if (entry.inTable && parent.kind != Kind::Container && parent.kind != Kind::PlotContainer) continue;
            entry.position = parent.position;
            break;
        }
    }


    // Static and random building cargo share the description position layout.
    // The static description also holds the cargo type delegate.
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::BuildingCargos, entries)) {
            for (const auto& e : entries) {
                const std::uintptr_t model = e.value;
                if (model <= 0x10000 || IsStaticBuildingCargoTaken(model)) continue;

                const std::uintptr_t desc = RobRunMemory::ReadPtr(
                    model + rr::BuildingCargoModel::Description);
                if (desc <= 0x10000) continue;

                static bool s_probedBuildingCargo = !kProbes;
                if (!s_probedBuildingCargo) {
                    s_probedBuildingCargo = true;
                    if (kProbes) VeoxDiag("probeBuildingCargo: model=%llX desc=%llX",
                        (unsigned long long)model, (unsigned long long)desc);
                    ProbeWords("  bc.model", model, 6);
                    ProbeWords("  bc.desc", desc, 10);
                    const std::uintptr_t fn = RobRunMemory::ReadPtr(
                        desc + rr::LocationStaticCargoDescriptionModel::CargoDescriptionFunc);
                    VeoxDiag("  bc.func0x30=%llX", (unsigned long long)fn);
                    if (fn > 0x10000) {
                        const std::uintptr_t target = RobRunMemory::ReadPtr(fn + 0x20);   // delegate target, not method_ptr
                        ProbeWords("  bc.funcTarget", target, 4);
                    }
                    ProbeWords("  bc.data0x10", RobRunMemory::ReadPtr(model + 0x10), 8);
                }

                Vector3 position{};
                if (!RobRunMemory::ReadVector3(
                        desc + rr::LocationStaticCargoDescriptionModel::Position, position) ||
                    !ValidPosition(position) ||
                    (position.x == 0.f && position.y == 0.f && position.z == 0.f))
                    continue;

                Entity entity{};
                entity.id = e.key;
                entity.kind = Kind::Cargo;
                entity.position = position;

                const std::uintptr_t cargoDesc = ReadFuncIdentifiedTarget(
                    desc, rr::LocationStaticCargoDescriptionModel::CargoDescriptionFunc);
                std::uintptr_t typeDesc = cargoDesc;
                std::string id = ReadIdentifiedId(cargoDesc);

                // Random cargo keeps its type in RandomCargoData (a
                // ReferenceData<CargoDescription>) at model+0x10 rather than
                // behind the description func. Probe the reference slots and
                // accept the first that reads back a real identifier.
                if (!LooksLikeId(id)) {
                    const std::uintptr_t data = RobRunMemory::ReadPtr(model + 0x10);
                    if (data > 0x10000) {
                        for (const std::uintptr_t off : { (std::uintptr_t)0x10, (std::uintptr_t)0x18,
                                                          (std::uintptr_t)0x20, (std::uintptr_t)0x28 }) {
                            const std::uintptr_t candidate = RobRunMemory::ReadPtr(data + off);
                            const std::string candidateId = ReadIdentifiedId(candidate);
                            if (LooksLikeId(candidateId)) { id = candidateId; typeDesc = candidate; break; }
                        }
                    }
                }
                entity.label = LooksLikeId(id) ? id : KindName(Kind::Cargo);
                entity.kind = ClassifyCargo(entity.label);

                ReadCargoValueAndRarity(typeDesc, entity);

                out.entities.push_back(std::move(entity));
                ++out.loots;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    AddTimedPlacedLoot(world, rr::WorldEntitiesModel::PlotLoots, Kind::PlotLoot, "PlotLootModel",
        rr::PlotLootModel::Position, rr::PlotLootModel::RemoveTs, despawnClock, out);
    AddTimedPlacedLoot(world, rr::WorldEntitiesModel::FurnitureLoots, Kind::FurnitureLoot, "FurnitureLootModel",
        rr::FurnitureLootModel::Position, rr::FurnitureLootModel::SpawnTickIndex, despawnClock, out);
    AddTimedPlacedLoot(world, rr::WorldEntitiesModel::BuildingLoots, Kind::BuildingLoot, "BuildingLootModel",
        rr::BuildingLootModel::Position, rr::BuildingLootModel::RemoveTs, despawnClock, out);

    // --- Valuables with cash amounts ------------------------------------
    // CashLootNodes
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::CashLootNodes, entries)) {
            for (const auto& entry : entries) {
                const std::uintptr_t model = entry.value;
                if (model <= 0x10000) continue;

                Vector3 position{};
                if (!ReadDescriptionPosition(model, rr::CashLootNodeModel::Description,
                    rr::CashLootNodeModel::DescriptionPosition, position))
                    continue;

                int cashAmount = 0;
                bool hasCash = false;
                const std::uintptr_t cashData = RobRunMemory::ReadPtr(
                    model + rr::CashLootNodeModel::CashAmountData);
                if (cashData > 0x10000) {
                    cashAmount = RobRunMemory::ReadInt32(cashData + rr::CashAmountData::Value);
                    hasCash = true;
                }

                const std::uintptr_t desc = RobRunMemory::ReadPtr(
                    model + rr::CashLootNodeModel::Description);
                std::string name = ReadIdentifiedId(desc);

                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::CashLootNode;
                entity.position = position;
                entity.cashAmount = cashAmount;
                entity.hasCashAmount = hasCash;
                entity.label = LooksLikeId(name) ? std::move(name) : std::string("Cash Node");
                out.entities.push_back(std::move(entity));
                ++out.valuables;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    // SettlementCash — splits into cash/tax/conquest sub-entities
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::SettlementCash, entries)) {
            for (const auto& entry : entries) {
                const std::uintptr_t model = entry.value;
                if (model <= 0x10000) continue;

                const std::uintptr_t desc = RobRunMemory::ReadPtr(
                    model + rr::SettlementCashModel::Description);
                if (desc <= 0x10000) continue;

                const std::int32_t cashId = RobRunMemory::ReadInt32(desc + rr::SettlementCashModel::EntityId);
                const std::int32_t taxId = RobRunMemory::ReadInt32(desc + rr::SettlementCashModel::TaxEntityId);

                const std::uintptr_t data = RobRunMemory::ReadPtr(
                    model + rr::SettlementCashModel::Data);

                Vector3 position{};
                std::string label;
                int cashAmount = 0;
                bool hasCash = false;

                if (entry.key == cashId) {
                    if (!RobRunMemory::ReadVector3(desc + rr::SettlementCashModel::CashPoint, position) ||
                        !ValidPosition(position))
                        continue;
                    label = "Settlement Cash";
                    if (data > 0x10000) {
                        const std::uintptr_t amountObj = RobRunMemory::ReadPtr(
                            data + rr::SettlementCashPublicData::CashAmount);
                        if (amountObj > 0x10000) {
                            cashAmount = RobRunMemory::ReadInt32(amountObj + rr::CashAmountData::Value);
                            hasCash = true;
                        }
                    }
                } else if (entry.key == taxId) {
                    if (!RobRunMemory::ReadVector3(desc + rr::SettlementCashModel::TaxPoint, position) ||
                        !ValidPosition(position))
                        continue;
                    label = "Settlement Tax";
                    if (data > 0x10000) {
                        const std::uintptr_t amountObj = RobRunMemory::ReadPtr(
                            data + rr::SettlementCashPublicData::TaxCashAmount);
                        if (amountObj > 0x10000) {
                            cashAmount = RobRunMemory::ReadInt32(amountObj + rr::CashAmountData::Value);
                            hasCash = true;
                        }
                    }
                } else {
                    if (!ReadDescriptionPosition(model, rr::SettlementCashModel::Description,
                        rr::SettlementCashModel::DescriptionPosition, position))
                        continue;
                    label = "Settlement Cash";
                }

                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::SettlementCash;
                entity.position = position;
                entity.cashAmount = cashAmount;
                entity.hasCashAmount = hasCash;
                entity.label = std::move(label);
                out.entities.push_back(std::move(entity));
                ++out.valuables;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    // MoneyWorkbenches
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::MoneyWorkbenches, entries)) {
            for (const auto& entry : entries) {
                const std::uintptr_t model = entry.value;
                if (model <= 0x10000) continue;

                const std::uintptr_t descModel = RobRunMemory::ReadPtr(
                    model + rr::MoneyWorkbenchModel::DescriptionModel);
                const std::uintptr_t locDesc = descModel > 0x10000
                    ? RobRunMemory::ReadPtr(descModel + rr::MoneyWorkbenchModel::DescValue) : 0;
                if (locDesc <= 0x10000) continue;

                Vector3 position{};
                if (!RobRunMemory::ReadVector3(locDesc + rr::MoneyWorkbenchModel::Position, position) ||
                    !ValidPosition(position))
                    continue;

                const float yaw = RobRunMemory::ReadFloat(
                    locDesc + rr::MoneyWorkbenchModel::Orientation + 0x04);
                const bool hasYaw = std::isfinite(yaw) && yaw != 0.f;

                int dirtyCash = 0;
                int cleanCash = 0;
                const std::uintptr_t data = RobRunMemory::ReadPtr(
                    model + rr::MoneyWorkbenchModel::Data);
                if (data > 0x10000) {
                    const std::uintptr_t cleanObj = RobRunMemory::ReadPtr(
                        data + rr::MoneyWorkbenchData::CleanAmount);
                    const std::uintptr_t dirtyObj = RobRunMemory::ReadPtr(
                        data + rr::MoneyWorkbenchData::DirtyAmount);
                    if (cleanObj > 0x10000)
                        cleanCash = RobRunMemory::ReadInt32(cleanObj + rr::CashAmountData::Value);
                    if (dirtyObj > 0x10000)
                        dirtyCash = RobRunMemory::ReadInt32(dirtyObj + rr::CashAmountData::Value);
                }

                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::MoneyWorkbench;
                entity.position = position;
                entity.cashAmount = cleanCash + dirtyCash;
                entity.cleanCash = cleanCash;
                entity.dirtyCash = dirtyCash;
                entity.hasCashAmount = (entity.cashAmount > 0 || cleanCash > 0 || dirtyCash > 0);
                entity.yaw = yaw;
                entity.hasYaw = hasYaw;
                entity.label = "Money Table";
                out.entities.push_back(std::move(entity));
                ++out.valuables;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    // --- Security, First Aid, Crypto & Trunks -------------------------
    AddDictionary(world, rr::WorldEntitiesModel::SecurityAlarms, Kind::SecurityAlarm,
        [](std::uintptr_t model, Vector3& position) {
            return ReadDescriptionPosition(model, 0x28, 0x30, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position) ||
                   ReadInlineField(model, 0x10, position);
        }, out, out.alarms);

    AddDictionary(world, rr::WorldEntitiesModel::LocationSecurityAlarms, Kind::LocationSecurityAlarm,
        [](std::uintptr_t model, Vector3& position) {
            return ReadDescriptionPosition(model, 0x28, 0x30, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position) ||
                   ReadInlineField(model, 0x10, position);
        }, out, out.alarms);

    AddDictionary(world, rr::WorldEntitiesModel::SecurityPanels, Kind::SecurityPanel,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t desc = RobRunMemory::ReadPtr(model + 0x18);
            if (desc > 0x10000)
                return RobRunMemory::ReadBytes(desc + 0x30, &position, sizeof(Vector3));
            return false;
        }, out, out.alarms);

    AddDictionary(world, rr::WorldEntitiesModel::MetalDetectors, Kind::MetalDetector,
        [](std::uintptr_t model, Vector3& position) {
            const std::uintptr_t desc = RobRunMemory::ReadPtr(model + 0x20);
            if (desc > 0x10000)
                return RobRunMemory::ReadBytes(desc + 0x30, &position, sizeof(Vector3));
            return false;
        }, out, out.alarms);

    AddDictionary(world, rr::WorldEntitiesModel::FirstAidCabinetModels, Kind::FirstAidCabinet,
        [](std::uintptr_t model, Vector3& position) {
            return ReadInlineField(model, 0x10, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position);
        }, out, out.firstAid);

    AddDictionary(world, rr::WorldEntitiesModel::CryptoWorkbenchesPublic, Kind::CryptoWorkbench,
        [](std::uintptr_t model, Vector3& position) {
            return ReadInlineField(model, 0x10, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position);
        }, out, out.workbenches);

    AddDictionary(world, rr::WorldEntitiesModel::VehicleTrunks, Kind::VehicleTrunk,
        [](std::uintptr_t model, Vector3& position) {
            return ReadInlineField(model, 0x10, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position);
        }, out, out.containers);

    AddDictionary(world, rr::WorldEntitiesModel::CargoChargeWorkbenches, Kind::DrugWorkbench,
        [](std::uintptr_t model, Vector3& position) {
            return ReadInlineField(model, 0x10, position) ||
                   ReadDescriptionPosition(model, 0x18, 0x10, position);
        }, out, out.drugWorkbenches);

    // --- Defense blocks (fuses) -------------------------------------------
    {
        std::vector<RobRunMemory::DictEntry> entries;
        if (ReadCollection(world, rr::WorldEntitiesModel::DefenseBlockPublicModels, entries)) {
            for (const auto& entry : entries) {
                const std::uintptr_t model = entry.value;
                if (!Il2Cpp::IsClass(model, "DefenseBlockPublicModel")) continue;

                // DescriptionModel<LocationDefenseBlockDescription> wrapper at +0x10
                const std::uintptr_t descWrapper = RobRunMemory::ReadPtr(
                    model + rr::DefenseBlockPublicModel::DescriptionModel);
                if (descWrapper <= 0x10000) continue;

                // DescriptionModel.Value at +0x10 (first field after IL2CPP header)
                const std::uintptr_t desc = RobRunMemory::ReadPtr(descWrapper + 0x10);
                if (desc <= 0x10000) continue;

                // LocationDefenseBlockDescription.Position at +0x28
                Vector3 position{};
                if (!RobRunMemory::ReadVector3(desc + 0x28, position) ||
                    !ValidPosition(position) ||
                    (position.x == 0.f && position.y == 0.f && position.z == 0.f))
                    continue;

                bool isRaided = false;
                const std::uintptr_t raidedWrapper = RobRunMemory::ReadPtr(
                    model + rr::DefenseBlockPublicModel::IsRaided);
                if (raidedWrapper > 0x10000)
                    Il2Cpp::ReadPrimitiveBool(raidedWrapper, isRaided);

                Entity entity{};
                entity.id = entry.key;
                entity.kind = Kind::DefenseBlock;
                entity.position = position;
                entity.label = isRaided ? "Fuse [raided]" : "Fuse";
                out.entities.push_back(std::move(entity));
                ++out.defenseBlocks;
                if (out.entities.size() >= 4096) break;
            }
        }
    }

    static int readCount = 0;
    if ((++readCount % 50) == 1)
        DLOG("WorldRead #%d: world=0x%llx entities=%zu (cont=%d loot=%d veh=%d gren=%d)",
             readCount, (unsigned long long)world, out.entities.size(),
             out.containers, out.loots, out.vehicles, out.grenades);

    if (readKeyDoors)
        ReadKeyDoors(world, battleUpdater, battleModel, out);
    return out.valid;
}

// --- Plot / house reader --------------------------------------------------

static std::string ReadBuildingName(std::uintptr_t descModelPtr)
{
    if (descModelPtr <= 0x10000) return {};
    const std::uintptr_t descValue = RobRunMemory::ReadPtr(descModelPtr + rr::DescriptionModelT::Value);
    if (descValue <= 0x10000) return {};
    const std::uintptr_t strObj = RobRunMemory::ReadPtr(descValue + rr::IdentifiedBase::Id);
    if (strObj <= 0x10000) return {};
    std::wstring wide;
    if (!RobRunMemory::ReadString(strObj, wide, 128)) return {};
    return RobRunMemory::WideToUtf8(wide);
}

static bool ReadPlotReference(std::uintptr_t object, std::uintptr_t offset, std::uintptr_t& value,
    bool fresh = false);

static void ReadDefenseBlock(std::uintptr_t building, std::uintptr_t offset, BuildingInfo& info)
{
    std::uintptr_t defPtr = 0;
    if (!ReadPlotReference(building, offset, defPtr)) return;
    if (!defPtr) {
        info.defenseAvailable = true;
        return;
    }
    info.hasDefense = true;
    if (!Il2Cpp::IsClass(defPtr, "DefenseBlockPublicModel")) return;
    const std::uintptr_t raidedW = RobRunMemory::ReadPtr(defPtr + rr::DefenseBlockPublicModel::IsRaided);
    const std::uintptr_t lockW = RobRunMemory::ReadPtr(defPtr + rr::DefenseBlockPublicModel::RaidLockTs);
    const bool raidOk = Il2Cpp::ReadPrimitiveBool(raidedW, info.isRaided);
    const bool lockOk = Il2Cpp::ReadPrimitiveInt64(lockW, info.raidLockTs);
    info.defenseAvailable = raidOk && lockOk;
}

static bool ReadPlotReference(std::uintptr_t object, std::uintptr_t offset,
    std::uintptr_t& value, bool fresh)
{
    if (object <= 0x10000) return false;
    const auto read = fresh ? RobRunMemory::ReadBytesFresh : RobRunMemory::ReadBytes;
    return read(object + offset, &value, sizeof(value)) && (value == 0 || value > 0x10000);
}

// Replicated and local models can wrap a managed reference differently.
static bool ReadPrimitiveReference(std::uintptr_t wrapper, std::uintptr_t& value)
{
    std::string name = Il2Cpp::ClassNameOf(wrapper);
    if (name.starts_with("PrimitiveModel")) {
        if (!ReadPlotReference(wrapper, rr::PrimitiveData::ModelData, wrapper)) return false;
        name = Il2Cpp::ClassNameOf(wrapper);
    }
    if (name.starts_with("ReferenceData") || name.starts_with("NullablePrimitiveData"))
        return ReadPlotReference(wrapper, rr::PrimitiveData::value, value);
    if (name.starts_with("NoReplicationPrimitiveModel") || name.starts_with("DescriptionModel"))
        return ReadPlotReference(wrapper, rr::DescriptionModelT::Value, value);
    return false;
}

static bool ReadPlotReferenceDictionary(std::uintptr_t collection,
    std::vector<RobRunMemory::RefDictEntry>& entries, bool keepNullValues = false)
{
    const auto klass = Il2Cpp::ClassOf(collection);
    std::string name = Il2Cpp::ClassNameOfClass(klass);
    // IL2CPP reports the nested ReadOnly.Dictionary class by its short name.
    const bool readOnly = name.starts_with("ReadOnlyDictionary") ||
        (name == "Dictionary`2" && Il2Cpp::NamespaceOfClass(klass) != "System.Collections.Generic");
    if (readOnly) {
        collection = RobRunMemory::ReadPtr(collection + 0x10); // _dictionary
        name = Il2Cpp::ClassNameOf(collection);
    }
    if (name.starts_with("Dictionary") && RobRunMemory::ReadDictRef(collection, entries, true, keepNullValues))
        return true;

    // A dictionary that has never held an entry can have no backing array.
    std::uintptr_t backing = 0;
    std::int32_t count = -1;
    return name.starts_with("Dictionary") &&
        ReadPlotReference(collection, rr::Dict::entries, backing) && backing == 0 &&
        RobRunMemory::ReadBytes(collection + rr::Dict::count, &count, sizeof(count)) && count == 0;
}

static bool ReadPlacedDescription(std::uintptr_t model, std::uintptr_t offset,
    const char* type, std::uintptr_t& location)
{
    std::uintptr_t wrapper = 0;
    return ReadPlotReference(model, offset, wrapper) &&
        ReadPlotReference(wrapper, rr::DescriptionModelT::Value, location) &&
        (!location || Il2Cpp::IsClassOrDerived(location, type));
}

static void ReadDoors(std::uintptr_t building, std::uintptr_t offset, BuildingInfo& info)
{
    std::uintptr_t dictionary = 0;
    std::vector<RobRunMemory::RefDictEntry> doors;
    if (!ReadPlotReference(building, offset, dictionary) ||
        (dictionary && !ReadPlotReferenceDictionary(dictionary, doors))) return;

    info.doorsAvailable = true;
    for (const auto& door : doors) {
        if (!door.value) continue;
        std::uintptr_t location = 0;
        if (!Il2Cpp::IsClass(door.value, "BuilderDoorModel") ||
            !ReadPlacedDescription(door.value, rr::BuilderDoorModel::DescriptionModel,
                "LocationBuilderDoorDescription", location)) {
            info.doorsAvailable = false;
            continue;
        }
        if (!location) continue;

        ++info.doorCount;
        std::uintptr_t model = 0, stateModel = 0, state = 0, description = 0;
        int index = -1;
        if (!ReadPlotReference(door.value, rr::BuilderDoorModel::DoorModel, model) ||
            !ReadPlotReference(model, rr::DoorModelOffset::State, stateModel) ||
            !ReadPlotReference(stateModel, rr::DoorStateModelOffset::_state, state) ||
            !ReadPrimitiveReference(state, description) ||
            !Il2Cpp::IsClass(description, "DoorStateDescription") ||
            !RobRunMemory::ReadBytes(description + rr::IdentifiedBase::Index, &index, sizeof(index)) ||
            index < 0 || index > 2) {
            info.doorsAvailable = false;
            continue;
        }
        // DoorStateDescription registers opened_forward, opened_backward and closed in this order.
        if (index < 2) ++info.doorsOpen;
    }
}

static bool ReadHouseReference(std::uintptr_t object, const char* name, std::uintptr_t& value,
    bool fresh = false)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(object), name, field) || field.offset < 0x10) return false;
    constexpr std::uint8_t arrayType = 0x1D;
    if (field.typeCode != rr::Il2CppType::CodeClass &&
        field.typeCode != rr::Il2CppType::CodeGenericInstance &&
        field.typeCode != rr::Il2CppType::CodeObject && field.typeCode != arrayType) return false;
    return ReadPlotReference(object, field.offset, value, fresh);
}

static bool ReadHouseDescription(std::uintptr_t object, const char* name, std::uintptr_t& value)
{
    std::uintptr_t field = 0;
    if (!ReadHouseReference(object, name, field)) return false;
    value = field;
    if (!field) return true;
    const auto type = Il2Cpp::ClassNameOf(field);
    if (type.starts_with("PrimitiveModel") || type.starts_with("ReferenceData") ||
        type.starts_with("NullablePrimitiveData") || type.starts_with("NoReplicationPrimitiveModel") ||
        type.starts_with("DescriptionModel"))
        return ReadPrimitiveReference(field, value);
    return !type.empty();
}

static bool ReadHousePosition(std::uintptr_t location, Vector3& position)
{
    Il2Cpp::Field field;
    return Il2Cpp::FindField(Il2Cpp::ClassOf(location), "<Position>k__BackingField", field) &&
        field.offset >= 0x10 && field.typeCode == rr::Il2CppType::CodeValueType &&
        ReadInlineField(location, field.offset, position) && !position.IsZero();
}

static bool ReadHouseInt(std::uintptr_t object, const char* name, int& value)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(object), name, field) || field.offset < 0x10) return false;
    if (field.typeCode == rr::Il2CppType::CodeInt32)
        return RobRunMemory::ReadBytes(object + field.offset, &value, sizeof(value));
    std::uintptr_t wrapper = 0;
    return ReadHouseReference(object, name, wrapper) && Il2Cpp::ReadPrimitiveInt(wrapper, value);
}

static bool ReadHouseTimestamp(std::uintptr_t object, const char* name, std::int64_t& value)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(Il2Cpp::ClassOf(object), name, field) || field.offset < 0x10) return false;
    if (field.typeCode == rr::Il2CppType::CodeInt64)
        return RobRunMemory::ReadBytes(object + field.offset, &value, sizeof(value));
    std::uintptr_t wrapper = 0;
    return ReadHouseReference(object, name, wrapper) && Il2Cpp::ReadPrimitiveInt64(wrapper, value);
}

static std::uint64_t HouseDeadline(std::int64_t end, std::int64_t battleNowMs)
{
    constexpr std::int64_t maxDurationMs = 30LL * 24 * 60 * 60 * 1000;
    if (battleNowMs <= 0 || end <= battleNowMs || end - battleNowMs > maxDurationMs) return 0;
    return GetTickCount64() + static_cast<std::uint64_t>(end - battleNowMs);
}

static bool ReadWorkbenchSlot(std::uintptr_t slot, bool reactor, std::uintptr_t& description,
    std::uintptr_t* cargoData = nullptr)
{
    if (!slot) {
        description = 0;
        return true;
    }
    std::uintptr_t wrapper = 0;
    if (reactor) {
        return ReadPlotReference(slot, rr::CargoProductionWorkbenchResultCargoSlotModel::Cargo, wrapper) &&
            ReadPrimitiveReference(wrapper, description);
    }

    std::uintptr_t data = 0;
    if (!ReadPlotReference(slot, rr::CargoInventorySlotModel::CargoData, data)) return false;
    if (cargoData) *cargoData = data;
    if (!data) {
        description = 0;
        return true;
    }
    return ReadPlotReference(data, rr::CargoData::Description, wrapper) &&
        ReadPrimitiveReference(wrapper, description);
}

static std::string ReadHouseSlotKey(std::uintptr_t key)
{
    const auto id = ReadIdentifiedId(key);
    if (LooksLikeId(id)) return id;
    int index = -1;
    return key > 0x10000 && RobRunMemory::ReadBytes(key + rr::IdentifiedBase::Index, &index, sizeof(index)) && index >= 0
        ? "#" + std::to_string(index) : std::string{};
}

static bool ReadObservedCargoSlot(const RobRunMemory::RefDictEntry& entry,
    std::uintptr_t description, std::vector<ObservedCargoSlot>& slots)
{
    ObservedCargoSlot slot;
    slot.key = ReadHouseSlotKey(entry.key);
    if (description) {
        if (!Il2Cpp::IsClassOrDerived(description, "CargoDescription")) return false;
        std::string id = ReadIdentifiedId(description);
        if (!LooksLikeId(id)) return false;
        const int rarity = RobRunMemory::ReadInt32(description + rr::CargoDescriptionModel::Rare);
        slot.item = WorkbenchCargo{std::move(id), rarity >= 1 && rarity <= 6 ? rarity : 0, 1};
    }
    slots.push_back(std::move(slot));
    return true;
}

static void AggregateCargo(const std::vector<ObservedCargoSlot>& slots, std::vector<WorkbenchCargo>& cargo)
{
    cargo.clear();
    for (const auto& slot : slots) {
        if (!slot.item) continue;
        const auto& item = *slot.item;
        const auto found = std::find_if(cargo.begin(), cargo.end(),
            [&](const auto& current) { return current.id == item.id && current.rarity == item.rarity; });
        if (found == cargo.end())
            cargo.push_back(item);
        else
            ++found->count;
    }
    std::sort(cargo.begin(), cargo.end(), [](const WorkbenchCargo& a, const WorkbenchCargo& b) {
        return a.id == b.id ? a.rarity < b.rarity : a.id < b.id;
    });
}

static bool ReadShelfCargo(std::uintptr_t model, FurnitureSlot& slot)
{
    std::uintptr_t inventory = 0;
    if (!ReadHouseReference(model, "<CargoInventoryModel>k__BackingField", inventory)) return false;
    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!ReadPlotReferenceDictionary(RobRunMemory::ReadPtr(inventory + rr::CargoInventoryModel::Slots), entries, true))
        return false;
    bool complete = true;
    for (const auto& entry : entries) {
        std::uintptr_t description = 0;
        if (!ReadWorkbenchSlot(entry.value, false, description) ||
            !ReadObservedCargoSlot(entry, description, slot.observedSlots))
            complete = false;
    }
    AggregateCargo(slot.observedSlots, slot.cargo);
    return complete;
}

static std::string ReadFurnitureTypeId(std::uintptr_t description, bool shelving)
{
    auto id = ReadIdentifiedId(description);
    if (LooksLikeId(id)) return id;

    const auto registry = RobRunMemory::ReadPtr(Il2Cpp::Base() +
        (shelving ? rr::TypeInfo::ShelvingDescriptions : rr::TypeInfo::StorageDescriptions));
    if (Il2Cpp::ClassNameOfClass(registry) != (shelving ? "ShelvingDescriptions" : "StorageDescriptions"))
        return {};
    const auto statics = Il2Cpp::StaticFields(registry);
    // After the enum object, both registries hold the six items in catalog order.
    std::array<std::uintptr_t, 6> types{};
    if (!statics || !RobRunMemory::ReadBytes(statics + sizeof(std::uintptr_t), types.data(), sizeof(types)))
        return {};
    const auto match = std::find(types.begin(), types.end(), description);
    if (match == types.end()) return {};
    return std::string(shelving ? "shelving_" : "storage_") + std::to_string(match - types.begin() + 1);
}

static void ReadFurniture(std::uintptr_t building, std::uintptr_t allowedOffset,
    std::uintptr_t installedOffset, bool shelving, BuildingInfo& room)
{
    std::uintptr_t allowedDictionary = 0, installedDictionary = 0;
    std::vector<RobRunMemory::RefDictEntry> slots, installed;
    const bool haveSlots = ReadPlotReference(building, allowedOffset, allowedDictionary) &&
        ReadPlotReferenceDictionary(allowedDictionary, slots, true);
    const bool haveInstalled = ReadPlotReference(building, installedOffset, installedDictionary) &&
        ReadPlotReferenceDictionary(installedDictionary, installed, true);
    room.furnitureUnavailable |= !haveSlots || !haveInstalled;
    const char* modelClass = shelving ? "ShelvingModel" : "StorageBoxModel";
    const char* descriptionClass = shelving ? "ShelvingDescription" : "StorageDescription";
    const char* locationClass = shelving ? "LocationShelvingDescription" : "LocationStorageDescription";
    const auto descriptionModelOffset = shelving ? rr::ShelvingModel::DescriptionModel
        : rr::StorageBoxModel::DescriptionModel;

    for (const auto& entry : installed) {
        if (std::none_of(slots.begin(), slots.end(), [&](const auto& slot) { return slot.key == entry.key; }))
            slots.push_back({ entry.hash, entry.next, entry.key, 0 });
    }
    std::vector<std::pair<int, RobRunMemory::RefDictEntry>> ordered;
    ordered.reserve(slots.size());
    for (const auto& slot : slots)
        ordered.emplace_back(RobRunMemory::ReadInt32(slot.key + rr::IdentifiedBase::Index), slot);
    std::stable_sort(ordered.begin(), ordered.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    int number = 0;
    for (const auto& [index, entry] : ordered) {
        if (++number > 64) {
            room.furnitureUnavailable = true;
            break;
        }
        FurnitureSlot slot{};
        slot.shelving = shelving;
        slot.slotKey = ReadHouseSlotKey(entry.key);
        slot.key = std::string(shelving ? "Shelf slot " : "Storage slot ") + std::to_string(number);
        const auto match = std::find_if(installed.begin(), installed.end(),
            [&](const auto& item) { return item.key == entry.key; });
        const auto model = match == installed.end() ? 0 : match->value;
        // The room has a model for each slot. Its location is populated only for placed furniture.
        std::uintptr_t location = 0;
        const bool placementRead = Il2Cpp::IsClassOrDerived(model, modelClass) &&
            ReadPlacedDescription(model, descriptionModelOffset, locationClass, location);
        const bool placed = placementRead && location;
        std::uintptr_t description = 0;
        const bool descriptionRead = entry.value && ReadPrimitiveReference(entry.value, description);
        const bool descriptionInstalled = descriptionRead && Il2Cpp::IsClassOrDerived(description, descriptionClass);
        slot.occupied = placed || descriptionInstalled;
        const bool emptyObserved = (placementRead && !location) ||
            (!model && (haveInstalled || (descriptionRead && !description)));
        slot.occupancyAvailable = slot.occupied || emptyObserved;
        if (placed) {
            std::uintptr_t modelDescription = 0;
            if (ReadPlotReference(location, rr::LocationFurnitureDescription::Description, modelDescription) &&
                Il2Cpp::IsClassOrDerived(modelDescription, descriptionClass))
                slot.itemId = ReadFurnitureTypeId(modelDescription, shelving);
            slot.hasPosition = ReadHousePosition(location, slot.position);
            ReadHouseInt(location, "<EntityId>k__BackingField", slot.entityId);
            if (shelving) slot.contentsAvailable = ReadShelfCargo(model, slot);
        }
        if (descriptionInstalled && slot.itemId.empty())
            slot.itemId = ReadFurnitureTypeId(description, shelving);
        room.furniture.push_back(std::move(slot));
    }
}

static int ReadPlantTarget(std::string_view id, bool growingBush)
{
    const auto prefix = growingBush ? std::string_view("bush_growing_") : std::string_view("soft_crystal_");
    if (!id.starts_with(prefix) || id.size() != prefix.size() + 1 || id.back() < '1' || id.back() > '3')
        return 0;
    const auto klass = RobRunMemory::ReadPtr(Il2Cpp::Base() + rr::TypeInfo::CumulativeCargoDescriptions);
    if (Il2Cpp::ClassNameOfClass(klass) != "CumulativeCargoDescriptions") return 0;
    const auto statics = Il2Cpp::StaticFields(klass);
    // Registry order verified in the shipped constructor: enum, bush 1–3, crystal 1–3.
    const int index = (growingBush ? 1 : 4) + id.back() - '1';
    const auto description = RobRunMemory::ReadPtr(statics + sizeof(std::uintptr_t) * index);
    int points = 0;
    return Il2Cpp::IsClass(description, "CumulativeCargoDescription") &&
        ReadHouseInt(description, "<MaxPointsAmount>k__BackingField", points) && points > 0
        ? points : 0;
}

static void ReadPlantProgress(const RobRunMemory::RefDictEntry& entry,
    std::uintptr_t cargoData, WorkbenchInfo& bench)
{
    const auto& observed = bench.observedSlots.back();
    if (!observed.item) return;
    const bool bush = bench.kind == WorkbenchKind::GrowthTable;
    const auto& id = observed.item->id;
    const bool growing = id.starts_with(bush ? "bush_growing_" : "soft_crystal_");
    const bool ready = id.starts_with(bush ? "bush_mature_" : "hard_crystal_");
    if (!growing && !ready) return;
    PlantProgress plant;
    RobRunMemory::ReadBytes(entry.key + rr::IdentifiedBase::Index, &plant.slot, sizeof(plant.slot));
    plant.slotKey = observed.key;
    plant.id = id;
    plant.ready = ready;
    plant.rarity = observed.item->rarity;
    if (growing) {
        ++bench.processingCount;
        plant.target = ReadPlantTarget(plant.id, bush);
        ReadHouseInt(cargoData, "<CumulativePoints>k__BackingField", plant.points);
        if (plant.target > 0 && plant.points >= plant.target) {
            plant.ready = true;
            --bench.processingCount;
        }
    }
    bench.plants.push_back(std::move(plant));
}

static void ReadWorkbenchContents(std::uintptr_t model, WorkbenchInfo& workbench)
{
    const bool reactor = workbench.kind == WorkbenchKind::ChemicalReactor;
    std::uintptr_t slots = 0;
    if (reactor) {
        slots = RobRunMemory::ReadPtr(model + rr::CargoProductionWorkbenchModel::ResultCargoSlots);
    } else {
        const auto inventory = RobRunMemory::ReadPtr(model + rr::CargoChargeWorkbenchModel::CargoInventory);
        if (inventory > 0x10000)
            slots = RobRunMemory::ReadPtr(inventory + rr::CargoInventoryModel::Slots);
    }

    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!ReadPlotReferenceDictionary(slots, entries, true)) return;
    workbench.contentsAvailable = true;
    for (const auto& entry : entries) {
        std::uintptr_t description = 0, cargoData = 0;
        if (!ReadWorkbenchSlot(entry.value, reactor, description, &cargoData) ||
            !ReadObservedCargoSlot(entry, description, workbench.observedSlots)) {
            workbench.contentsAvailable = false;
            continue;
        }
        if (!reactor) ReadPlantProgress(entry, cargoData, workbench);
    }
    AggregateCargo(workbench.observedSlots, workbench.cargo);
    std::stable_sort(workbench.plants.begin(), workbench.plants.end(),
        [](const auto& a, const auto& b) { return a.slot < b.slot; });
}

static void ReadRoomWorkbenches(std::uintptr_t dictionary, WorkbenchKind kind, BuildingInfo& room,
    std::int64_t battleNowMs)
{
    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!ReadPlotReferenceDictionary(dictionary, entries)) {
        room.workbenchesUnavailable = true;
        return;
    }

    const bool reactor = kind == WorkbenchKind::ChemicalReactor;
    // The room owns the permitted station slots. Catalog item IDs can differ
    // from the descriptions attached to installed workbench models.
    const char* expectedClass = reactor ? "CargoProductionWorkbenchModel" : "CargoChargeWorkbenchModel";
    for (const auto& entry : entries) {
        const auto model = entry.value;
        if (!Il2Cpp::IsClass(model, expectedClass)) {
            room.workbenchesUnavailable = true;
            continue;
        }

        WorkbenchInfo workbench{};
        workbench.timerObservedAtMs = GetTickCount64();
        workbench.kind = kind;
        workbench.slotKey = ReadHouseSlotKey(entry.key);
        const auto locationOffset = reactor ? rr::CargoProductionWorkbenchModel::LocationDescription :
            rr::CargoChargeWorkbenchModel::LocationDescription;
        const auto location = RobRunMemory::ReadPtr(model + locationOffset);
        workbench.hasPosition = ReadInlineField(location, rr::LocationCargoWorkbench::Position,
            workbench.position);
        if (location > 0x10000) {
            const auto ids = RobRunMemory::ReadPtr(location + rr::LocationCargoWorkbench::EntityIds);
            int entityId = -1;
            if (ids > 0x10000 && RobRunMemory::ReadBytes(ids + rr::LocationCargoWorkbench::ModelEntityId,
                    &entityId, sizeof(entityId)))
                workbench.entityId = entityId;
        }

        ReadWorkbenchContents(model, workbench);
        if (reactor) {
            std::int64_t end = 0;
            if (ReadHouseTimestamp(model, "<EndTs>k__BackingField", end))
                workbench.readyAtMs = HouseDeadline(end, battleNowMs);
            int outputs = 0;
            if (ReadHouseInt(model, "<ResultCountLeft>k__BackingField", outputs) && outputs >= 0)
                workbench.outputsLeft = outputs;
        }
        room.workbenches.push_back(std::move(workbench));
    }
}

static void ReadCargoWorkbenches(std::uintptr_t building, const char* field, WorkbenchKind kind,
    BuildingInfo& room, std::int64_t battleNowMs)
{
    std::uintptr_t benches = 0;
    if (!ReadHouseReference(building, field, benches)) {
        room.workbenchesUnavailable = true;
        return;
    }
    if (!benches) return;
    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!ReadPlotReferenceDictionary(benches, entries)) {
        std::uintptr_t dictionary = 0;
        const bool readPublic = ReadHouseReference(benches, "<Models>k__BackingField", dictionary) &&
            ReadPlotReferenceDictionary(dictionary, entries);
        if (!readPublic && (!ReadHouseReference(benches, "_models", dictionary) ||
            !ReadPlotReferenceDictionary(dictionary, entries))) {
            room.workbenchesUnavailable = true;
            return;
        }
    }
    const bool opening = kind == WorkbenchKind::CargoOpen;
    const char* expectedClass = opening ? "CargoOpenWorkbenchModel" : "CargoExchangeWorkbenchModel";
    const char* locationField = opening ? "<LocationCargoOpenWorkbenchDescription>k__BackingField" :
        "<LocationCargoExchangeWorkbenchDescription>k__BackingField";
    for (const auto& entry : entries) {
        if (!Il2Cpp::IsClass(entry.value, expectedClass)) {
            room.workbenchesUnavailable = true;
            continue;
        }
        WorkbenchInfo workbench{};
        workbench.timerObservedAtMs = GetTickCount64();
        workbench.kind = kind;
        workbench.slotKey = ReadHouseSlotKey(entry.key);
        std::uintptr_t location = 0, ids = 0, slots = 0;
        if (ReadHouseReference(entry.value, locationField, location)) {
            workbench.hasPosition = ReadHousePosition(location, workbench.position);
            if (ReadHouseReference(location, "<EntityIds>k__BackingField", ids) && ids)
                ReadHouseInt(ids, "<ModelEntityId>k__BackingField", workbench.entityId);
        }
        std::vector<RobRunMemory::RefDictEntry> slotEntries;
        if (ReadHouseReference(entry.value, "<Slots>k__BackingField", slots) &&
            ReadPlotReferenceDictionary(slots, slotEntries, true)) {
            workbench.contentsAvailable = true;
            for (const auto& slot : slotEntries) {
                std::uintptr_t data = 0, description = 0;
                const auto expectedSlot = opening ? "CargoOpenWorkbenchSlotModel" : "CargoExchangeWorkbenchSlotModel";
                const auto expectedData = opening ? "CargoOpenWorkbenchSlotPublicData" : "CargoExchangeWorkbenchSlotData";
                if (!slot.value) {
                    ReadObservedCargoSlot(slot, 0, workbench.observedSlots);
                    continue;
                }
                if (!Il2Cpp::IsClass(slot.value, expectedSlot) ||
                    !ReadPlotReference(slot.value, 0x10, data) || !Il2Cpp::IsClassOrDerived(data, expectedData)) {
                    workbench.contentsAvailable = false;
                    continue;
                }
                std::int64_t end = 0;
                if (ReadHouseTimestamp(data, "<EndTs>k__BackingField", end)) {
                    const auto deadline = HouseDeadline(end, battleNowMs);
                    if (deadline) {
                        ++workbench.processingCount;
                        if (!workbench.readyAtMs || deadline < workbench.readyAtMs)
                            workbench.readyAtMs = deadline;
                    }
                }
                // Both slot getters read the reference wrapper at +0x20.
                // A null wrapper is unavailable, a decoded null value is empty.
                std::uintptr_t cargo = 0;
                if (!ReadPlotReference(data, 0x20, cargo) ||
                    !ReadPrimitiveReference(cargo, description) ||
                    !ReadObservedCargoSlot(slot, description, workbench.observedSlots)) {
                    workbench.contentsAvailable = false;
                }
            }
            AggregateCargo(workbench.observedSlots, workbench.cargo);
        }
        room.workbenches.push_back(std::move(workbench));
    }
}

static void ReadRoom(std::uintptr_t outbuilding, std::uintptr_t slotValue, BuildingInfo& room,
    std::int64_t battleNowMs)
{
    std::uintptr_t description = 0;
    if (!ReadPrimitiveReference(slotValue, description) ||
        !Il2Cpp::IsClass(description, "OutbuildingDescription")) return;

    const std::string id = ReadIdentifiedId(description);
    const bool growRoom = id == "narco_farm_1";
    if (!growRoom && id != "meth_lab_1") return;

    room.name = growRoom ? "Grow Room" : "Chemical Laboratory";
    room.isWorkbenchRoom = true;
    const auto chargeModel = RobRunMemory::ReadPtr(outbuilding + rr::OutbuildingModel::CargoChargeWorkbenches);
    const auto charge = chargeModel > 0x10000 ?
        RobRunMemory::ReadPtr(chargeModel + rr::CargoChargeWorkbenchesModel::Models) : 0;
    ReadRoomWorkbenches(charge, growRoom ? WorkbenchKind::GrowthTable : WorkbenchKind::LabFreezer,
        room, battleNowMs);
    if (!growRoom) {
        const auto production = RobRunMemory::ReadPtr(outbuilding + rr::OutbuildingModel::CargoProductionWorkbenches);
        ReadRoomWorkbenches(production, WorkbenchKind::ChemicalReactor, room, battleNowMs);
    }
}

static bool ReadMoneyCounters(std::uintptr_t model, MoneyTableInfo& table, float& modifier)
{
    std::uintptr_t upgrades = 0, slots = 0;
    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!ReadHouseReference(model, "<UpgradesModel>k__BackingField", upgrades) ||
        !ReadHouseReference(upgrades, "<SpeedupSlots>k__BackingField", slots) ||
        !ReadPlotReferenceDictionary(slots, entries, true)) return false;
    bool complete = true;
    for (const auto& entry : entries) {
        std::uintptr_t description = 0;
        if (entry.value && !ReadPrimitiveReference(entry.value, description)) {
            complete = false;
            continue;
        }
        if (!description) continue;
        const std::string id = ReadIdentifiedId(description);
        if (!Il2Cpp::IsClass(description, "MoneyWorkbenchSpeedupUpgradeDescription") || !LooksLikeId(id)) {
            complete = false;
            continue;
        }
        table.counters.push_back(id);
        float speedup = 0.f;
        if (ReadModelFloat(description, Il2Cpp::ClassOf(description),
                "<DirtyCashPerPeriodModifier>k__BackingField", speedup) &&
            std::isfinite(speedup) && speedup >= 0.f && speedup <= 10.f)
            modifier += speedup;
        else
            complete = false;
    }
    std::sort(table.counters.begin(), table.counters.end());
    return complete;
}

struct MoneyRules {
    int base = 0;
    int cablePenalty = 0;
    int vipBonus = 0;
    bool vipBonusAvailable = false;
    std::int64_t period = 0;
    std::vector<std::pair<int, int>> balanceBonuses;
};

static std::uintptr_t ReadStaticObject(const char* className, std::uintptr_t classSlot)
{
    const auto klass = RobRunMemory::ReadPtr(Il2Cpp::Base() + classSlot);
    if (Il2Cpp::ClassNameOfClass(klass) != className) return 0;
    const auto fields = Il2Cpp::StaticFields(klass);
    return fields ? RobRunMemory::ReadPtr(fields) : 0;
}

// 2026-12-18 moved the environment presets class to
// Models.References.EnvironmentPreset. The pinned TypeInfo slot is stale, so the
// by-name resolver is tried for both the new and the legacy name before the
// caller gives up on the money rules.
static std::uintptr_t ReadStaticObjectByName(const char* className)
{
    const auto klass = Il2Cpp::FindClassByName(className);
    if (!klass) return 0;
    const auto fields = Il2Cpp::StaticFields(klass);
    return fields ? RobRunMemory::ReadPtr(fields) : 0;
}

static bool ReadMoneyRules(MoneyRules& rules)
{
    auto presets = ReadStaticObject("EnvironmentPresetsDescription", rr::TypeInfo::EnvironmentPresets);
    if (!presets) presets = ReadStaticObjectByName("EnvironmentPreset");
    if (!presets) presets = ReadStaticObjectByName("EnvironmentPresetsDescription");
    const auto references = ReadStaticObject("GameModels", rr::TypeInfo::GameModels);
    if (!presets || !Il2Cpp::IsClass(references, "References")) return false;
    std::uintptr_t environment = 0, preset = 0, config = 0, bonuses = 0;
    if (!ReadHouseReference(presets, "_currentPreset", environment) ||
        !ReadHouseReference(environment, "<MoneyWorkbenchLaundering>k__BackingField", preset) ||
        !ReadHouseInt(preset, "<DirtyCashPerPeriodBase>k__BackingField", rules.base) ||
        !ReadHouseTimestamp(preset, "<Period>k__BackingField", rules.period) ||
        rules.base <= 0 || rules.period <= 0 || rules.period > 60 * 60 * 1000 ||
        !ReadHouseReference(references, "<MoneyWorkbenchBonusConfig>k__BackingField", config) ||
        !Il2Cpp::IsClass(config, "MoneyWorkbenchBonusConfig") ||
        !ReadHouseInt(config, "<BrokenCablePenaltyPercent>k__BackingField", rules.cablePenalty) ||
        rules.cablePenalty < 0 || rules.cablePenalty > 100 ||
        !ReadHouseReference(config, "<BonusPerAmount>k__BackingField", bonuses) || !bonuses)
        return false;

    std::uint64_t size = 0;
    std::array<std::uintptr_t, 32> entries{};
    if (!RobRunMemory::ReadBytes(bonuses + rr::Array::max_length, &size, sizeof(size)) ||
        size > entries.size() ||
        (size && !RobRunMemory::ReadBytes(bonuses + rr::Array::vector, entries.data(), size * sizeof(entries[0]))))
        return false;
    int previous = -1;
    for (std::size_t i = 0; i < size; ++i) {
        int amount = 0, bonus = 0;
        if (!Il2Cpp::IsClass(entries[i], "MoneyWorkbenchBonusEntry") ||
            !ReadHouseInt(entries[i], "<Amount>k__BackingField", amount) || amount <= previous ||
            !ReadHouseInt(entries[i], "<Bonus>k__BackingField", bonus) || bonus < 0 || bonus > 10000)
            return false;
        rules.balanceBonuses.emplace_back(amount, bonus);
        previous = amount;
    }
    std::uintptr_t vipConfig = 0;
    rules.vipBonusAvailable = ReadHouseReference(references, "<VipConfig>k__BackingField", vipConfig) &&
        Il2Cpp::IsClass(vipConfig, "VipConfig") &&
        ReadHouseInt(vipConfig, "<LaunderingSpeedBonusPercent>k__BackingField", rules.vipBonus) &&
        rules.vipBonus >= 0 && rules.vipBonus <= 10000;
    return true;
}

static std::optional<std::int64_t> LaunderTicks(std::int64_t& dirty, const MoneyRules& rules,
    int modifier, std::int64_t tickLimit)
{
    std::int64_t ticks = 0;
    while (dirty > 0 && ticks < tickLimit) {
        const auto tier = std::upper_bound(rules.balanceBonuses.begin(), rules.balanceBonuses.end(), dirty,
            [](std::int64_t amount, const auto& bonus) { return amount < bonus.first; });
        const auto [threshold, bonus] = tier == rules.balanceBonuses.begin() ?
            std::pair{0, 0} : *std::prev(tier);
        const std::int64_t perTick = static_cast<std::int64_t>(rules.base) * (100LL + modifier + bonus) / 100;
        if (perTick <= 0) return std::nullopt;
        const std::int64_t tierTicks = threshold ? (dirty - threshold) / perTick + 1 :
            (dirty + perTick - 1) / perTick;
        const std::int64_t count = std::min(tierTicks, tickLimit - ticks);
        dirty = std::max<std::int64_t>(0, dirty - count * perTick);
        ticks += count;
    }
    return ticks;
}

static std::optional<std::int64_t> LaunderingRemainingMs(const MoneyRules& rules, int dirtyCash,
    int modifier, std::int64_t lastTick, std::int64_t vipEnd, std::int64_t now)
{
    std::int64_t dirty = dirtyCash;
    const auto elapsedMs = now - lastTick;
    const auto elapsedTicks = elapsedMs / rules.period;
    const auto elapsedVipTicks = vipEnd > lastTick ? (std::min(now, vipEnd) - lastTick) / rules.period : 0;
    const auto forecastVipTicks = vipEnd > now ? (vipEnd - now) / rules.period : 0;
    if ((elapsedVipTicks || forecastVipTicks) && !rules.vipBonusAvailable) return std::nullopt;

    // Project the replicated balance through the last complete tick.
    if (elapsedVipTicks && !LaunderTicks(dirty, rules, modifier + rules.vipBonus, elapsedVipTicks))
        return std::nullopt;
    if (!LaunderTicks(dirty, rules, modifier, elapsedTicks - elapsedVipTicks))
        return std::nullopt;
    if (!dirty) return 0;

    // The game forecasts VIP ticks from the current clock, then subtracts
    // the elapsed fraction of the current tick from the total duration.
    const auto boosted = LaunderTicks(dirty, rules, modifier + rules.vipBonus, forecastVipTicks);
    const auto remaining = LaunderTicks(dirty, rules, modifier, INT32_MAX);
    if (!boosted || !remaining || dirty) return std::nullopt;
    return (*boosted + *remaining) * rules.period - elapsedMs % rules.period;
}

static std::uint64_t ReadMoneyDeadline(const MoneyRules& rules, std::uintptr_t plot, int dirtyCash,
    float counterModifier, bool cableBroken, std::int64_t lastTick, std::int64_t now,
    std::uint64_t observedAtMs)
{
    std::uintptr_t clan = 0, clanData = 0, vip = 0;
    float clanModifier = 0.f;
    std::int64_t vipEnd = 0;
    if (!ReadHouseReference(plot, "<ClanBonus>k__BackingField", clan) ||
        !ReadHouseReference(plot, "<Vip>k__BackingField", vip) ||
        (clan && !ReadHouseReference(clan, "_data", clanData)) ||
        (vip && !ReadHouseTimestamp(vip, "_endTs", vipEnd)))
        return 0;
    if (clanData && (!ReadModelFloat(clanData, Il2Cpp::ClassOf(clanData),
            "<LaunderingDirtyCashPerPeriodModifier>k__BackingField", clanModifier) ||
        !std::isfinite(clanModifier) || std::abs(clanModifier) > 10.f))
        return 0;
    const int modifier = static_cast<int>(std::nearbyint((counterModifier + clanModifier) * 100.f)) -
        (cableBroken ? rules.cablePenalty : 0);
    const auto remaining = LaunderingRemainingMs(rules, dirtyCash, modifier, lastTick, vipEnd, now);
    constexpr std::int64_t maxDurationMs = 30LL * 24 * 60 * 60 * 1000;
    // A projection reaching zero cannot confirm completion while the replicated balance is positive.
    if (!remaining || *remaining <= 0 || *remaining > maxDurationMs) return 0;
    return observedAtMs + static_cast<std::uint64_t>(*remaining);
}

template <typename T>
static bool ReadMoneyPrimitive(std::uintptr_t model, const char* field, const char* dataClass, T& value)
{
    std::uintptr_t data = 0;
    return ReadHouseReference(model, field, data, true) && Il2Cpp::IsClassOrDerived(data, dataClass) &&
        RobRunMemory::ReadBytesFresh(data + rr::PrimitiveData::value, &value, sizeof(value));
}

static void ReadMoneyTable(std::uintptr_t building, std::uintptr_t plot, BuildingInfo& room,
    bool replicated, std::int64_t battleNowMs, const MoneyRules* rules)
{
    std::uintptr_t model = 0;
    if (replicated) {
        std::uintptr_t liveBuilding = 0;
        replicated = ReadPlotReference(plot, rr::PlotModel::MainBuilding, liveBuilding, true) && liveBuilding == building;
    }
    room.moneyTableAvailable = ReadPlotReference(building, rr::MainBuildingModel::MoneyWorkbench, model, replicated) &&
        (!model || Il2Cpp::IsClass(model, "MoneyWorkbenchModel"));
    if (!room.moneyTableAvailable || !model) return;
    auto& table = room.moneyTable.emplace();
    std::uintptr_t location = 0, ids = 0;
    if (ReadHouseDescription(model, "<DescriptionModel>k__BackingField", location) && location) {
        table.hasPosition = ReadHousePosition(location, table.position);
        if (ReadHouseReference(location, "<EntityIds>k__BackingField", ids))
            ReadHouseInt(ids, "<ModelEntityId>k__BackingField", table.entityId);
    }
    std::uintptr_t data = 0;
    if (!ReadHouseReference(model, "_data", data, replicated)) return;
    ReadHouseInt(data, "<CleanAmount>k__BackingField", table.clean);
    float counterModifier = 0.f;
    table.countersAvailable = ReadMoneyCounters(model, table, counterModifier);

    if (!replicated) {
        ReadHouseInt(data, "<DirtyAmount>k__BackingField", table.dirty);
        return;
    }

    int dirty = 0;
    std::int64_t lastTick = 0;
    std::uint8_t active = 0;
    const bool haveDirty = ReadMoneyPrimitive(data, "<DirtyAmount>k__BackingField", "CashAmountData", dirty) && dirty >= 0;
    const bool haveLastTick = ReadMoneyPrimitive(data, "<LastTickTs>k__BackingField", "TimestampData", lastTick);
    if (!haveDirty) return;
    table.dirty = dirty;
    if (!ReadMoneyPrimitive(data, "<IsLaunderingActive>k__BackingField", "BoolData", active) || active > 1)
        return;
    table.activityAvailable = true;
    table.active = active != 0;
    table.timerObservedAtMs = GetTickCount64();

    std::uint8_t cableBroken = 0;
    if (!rules || table.dirty <= 0 || !table.active || !table.countersAvailable ||
        !haveLastTick || lastTick <= 0 || lastTick > battleNowMs ||
        !ReadMoneyPrimitive(model, "_isLaunderingCableBroken", "BoolData", cableBroken) || cableBroken > 1)
        return;
    table.readyAtMs = ReadMoneyDeadline(*rules, plot, table.dirty, counterModifier,
        cableBroken != 0, lastTick, battleNowMs, table.timerObservedAtMs);
}

static GarageSlot ReadGarageSlot(int number, std::uintptr_t model)
{
    GarageSlot slot{};
    slot.number = number;
    if (!model) {
        slot.state = GarageSlotState::Empty;
        return slot;
    }
    if (!Il2Cpp::IsClassOrDerived(model, "PlotCarModel")) return slot;

    std::uintptr_t data = 0, reference = 0, description = 0;
    if (!ReadPlotReference(model, rr::PlotCarModel::Data, data) ||
        !Il2Cpp::IsClassOrDerived(data, "PlotCarData") ||
        !ReadPlotReference(data, rr::PlotCarData::Description, reference) ||
        !ReadPrimitiveReference(reference, description) ||
        (description && !Il2Cpp::IsClassOrDerived(description, "CarDescription"))) return slot;

    std::uintptr_t flag = 0;
    bool spawned = false;
    const bool haveSpawned = ReadPlotReference(data, rr::PlotCarData::IsVehicleSpawned, flag) &&
        Il2Cpp::IsClass(flag, "BoolData") && Il2Cpp::ReadPrimitiveBool(flag, spawned);
    std::uintptr_t confirmed = 0;
    if (!ReadPrimitiveReference(reference, confirmed) || confirmed != description) return slot;

    if (!description) {
        if (haveSpawned && !spawned) slot.state = GarageSlotState::Empty;
        return slot;
    }
    slot.carId = ReadIdentifiedId(description);
    if (!LooksLikeId(slot.carId)) slot.carId.clear();
    if (haveSpawned) slot.state = spawned ? GarageSlotState::Spawned : GarageSlotState::Parked;
    return slot;
}

static void ReadCarGarage(std::uintptr_t building, std::uintptr_t offset, BuildingInfo& room)
{
    std::uintptr_t garage = 0;
    if (!ReadPlotReference(building, offset, garage)) {
        room.carGarage.emplace();
        return;
    }
    if (!garage) return;

    auto& info = room.carGarage.emplace();
    std::uintptr_t dictionary = 0;
    std::vector<RobRunMemory::RefDictEntry> entries;
    if (!Il2Cpp::IsClass(garage, "PlotCarGarageModel") ||
        !ReadPlotReference(garage, rr::PlotCarGarageModel::Cars, dictionary) ||
        !ReadPlotReferenceDictionary(dictionary, entries, true) || entries.size() > 2) return;

    if (entries.empty()) {
        // Buildings without an installed car garage can still have a garage model.
        std::uintptr_t wrapper = 0, location = 0;
        if (!ReadPlotReference(garage, rr::PlotCarGarageModel::DescriptionModel, wrapper) ||
            !ReadPrimitiveReference(wrapper, location)) return;
        if (!location) {
            room.carGarage.reset();
            return;
        }
        if (!Il2Cpp::IsClass(location, "LocationGarageDescription`1")) return;
    }

    for (const auto& entry : entries) {
        int index = -1;
        if (!Il2Cpp::IsClass(entry.key, "PlotCarSlotDescription") ||
            !RobRunMemory::ReadBytes(entry.key + rr::IdentifiedBase::Index, &index, sizeof(index)) ||
            index < 0 || index > 1 ||
            std::any_of(info.slots.begin(), info.slots.end(),
                [index](const auto& slot) { return slot.number == index + 1; })) {
            info.slots.clear();
            return;
        }
        info.slots.push_back(ReadGarageSlot(index + 1, entry.value));
    }
    std::sort(info.slots.begin(), info.slots.end(),
        [](const auto& a, const auto& b) { return a.number < b.number; });
    info.slotsAvailable = true;
}

static void ReadBuildingFurniture(std::uintptr_t building, bool main, BuildingInfo& room)
{
    ReadFurniture(building, main ? rr::MainBuildingModel::StorageSlots : rr::OutbuildingModel::StorageSlots,
        main ? rr::MainBuildingModel::Storages : rr::OutbuildingModel::Storages, false, room);
    ReadFurniture(building, main ? rr::MainBuildingModel::ShelvingSlots : rr::OutbuildingModel::ShelvingSlots,
        main ? rr::MainBuildingModel::Shelvings : rr::OutbuildingModel::Shelvings, true, room);
}

static std::optional<std::uint64_t> ReadPlotOwnerId(std::uintptr_t data, std::uintptr_t offset)
{
    std::uintptr_t wrapper = 0;
    std::int64_t id = -1;
    if (!ReadPlotReference(data, offset, wrapper) ||
        !Il2Cpp::ReadPrimitiveInt64(wrapper, id) || id < 0) return std::nullopt;
    return static_cast<std::uint64_t>(id);
}

static void ReadPlotOwner(std::uintptr_t model, std::uintptr_t slot, PlotInfo& plot)
{
    if (Il2Cpp::IsClass(slot, "PlotSlotModel")) {
        const auto common = RobRunMemory::ReadPtr(slot + rr::PlotSlotModel::_commonPartData);
        if (Il2Cpp::IsClass(common, "SettlementPlotCommonPartData")) {
            plot.ownerPublicId = ReadPlotOwnerId(common, rr::SettlementPlotCommonPartData::OwnerPublicId);
            if (plot.ownerPublicId) {
                if (*plot.ownerPublicId > 0) {
                    const auto nickname = RobRunMemory::ReadPtr(common + rr::SettlementPlotCommonPartData::OwnerNickname);
                    std::wstring name;
                    if (RobRunMemory::ReadWrapperString(nickname, name)) {
                        const auto confirmed = ReadPlotOwnerId(common, rr::SettlementPlotCommonPartData::OwnerPublicId);
                        if (confirmed == plot.ownerPublicId)
                            plot.ownerName = RobRunMemory::WideToUtf8(name);
                        else
                            plot.ownerPublicId = confirmed;
                    }
                }
                return;
            }
        }
    }
    const auto plotData = RobRunMemory::ReadPtr(model + rr::PlotModel::_data);
    plot.ownerPublicId = ReadPlotOwnerId(plotData, rr::PlotData::OwnerPublicId);
}

bool ReadPlots(std::uintptr_t battleEntities, const Vector3& localPosition, PlotState& out,
    int webWorkbenchRange, std::int64_t battleNowMs, std::uintptr_t battleUpdater, std::uintptr_t battleModel)
{
    out = PlotState{};
    if (battleEntities <= 0x10000) return false;

    // BattleEntitiesModel + 0x58 → _plotsModels: Dictionary<int, PlotModel>
    const std::uintptr_t plotsDict = RobRunMemory::ReadPtr(battleEntities + 0x58);
    if (plotsDict <= 0x10000) return false;

    std::vector<RobRunMemory::DictEntry> plotEntries;
    if (!RobRunMemory::ReadDictInt(plotsDict, plotEntries, false))
        return false;

    std::unordered_map<std::uintptr_t, std::uintptr_t> settlementSlots;
    std::uintptr_t settlement = 0, slots = 0;
    std::vector<RobRunMemory::RefDictEntry> slotEntries;
    if (!plotEntries.empty() &&
        ReadHouseReference(battleEntities, "_settlementModel", settlement) &&
        Il2Cpp::IsClass(settlement, "SettlementModel") &&
        ReadHouseReference(settlement, "<Slots>k__BackingField", slots) &&
        ReadPlotReferenceDictionary(slots, slotEntries)) {
        for (const auto& slot : slotEntries)
            settlementSlots.emplace(slot.key, slot.value);
    }

    const auto& config = ConfigInstance.World;
    const int desktopRange = config.Enabled && config.HouseEsp ? config.HouseMaxDistance : 0;
    const int globalRange = ConfigInstance.LootFilter.GlobalMaxDistance;
    int houseRange = std::max(desktopRange, webWorkbenchRange);
    if (globalRange > 0)
        houseRange = std::min(houseRange, globalRange);
    const bool canReadWorkbenches = houseRange > 0 && ValidPosition(localPosition) && !localPosition.IsZero();
    MoneyRules moneyRules;
    bool checkedMoneyRules = false, haveMoneyRules = false;
    std::vector<RobRunMemory::DictEntry> replicated;
    for (const auto& pe : plotEntries) {
        const std::uintptr_t pm = pe.value;
        if (pm <= 0x10000) continue;

        PlotInfo plot{};
        plot.plotId = pe.key;

        // Position: PlotModel + 0x28 → PlotDescription → Position (inline V3 at +0x10)
        const std::uintptr_t plotDesc = RobRunMemory::ReadPtr(pm + rr::PlotModel::PlotDescription);
        if (plotDesc <= 0x10000) continue;
        if (!RobRunMemory::ReadVector3(plotDesc + rr::PlotDescription::Position, plot.position))
            continue;
        if (!ValidPosition(plot.position)) continue;
        plot.workbenchesScanned = canReadWorkbenches &&
            Distance(localPosition, plot.position) <= static_cast<float>(houseRange);

        // Slot index: PlotSlotDescription at PM + 0x20 → Index at +0x18
        const std::uintptr_t slotDesc = RobRunMemory::ReadPtr(pm + rr::PlotModel::PlotSlotDescription);
        if (slotDesc > 0x10000)
            plot.slotIndex = RobRunMemory::ReadInt32(slotDesc + rr::IdentifiedBase::Index);

        const auto settlementSlot = settlementSlots.find(slotDesc);
        ReadPlotOwner(pm, settlementSlot == settlementSlots.end() ? 0 : settlementSlot->second, plot);

        // --- Main building ---
        std::uintptr_t mainBld = 0;
        plot.mainBuildingAvailable = ReadPlotReference(pm, rr::PlotModel::MainBuilding, mainBld);
        if (mainBld > 0x10000) {
            plot.mainBuilding.name = ReadBuildingName(
                RobRunMemory::ReadPtr(mainBld + rr::MainBuildingModel::DescriptionModel));
            if (plot.mainBuilding.name.empty()) plot.mainBuilding.name = "House";

            ReadDefenseBlock(mainBld, rr::MainBuildingModel::DefenseBlockPublicModel, plot.mainBuilding);

            ReadDoors(mainBld, rr::MainBuildingModel::Doors, plot.mainBuilding);
            if (plot.workbenchesScanned) {
                ReadBuildingFurniture(mainBld, true, plot.mainBuilding);
                ReadCarGarage(mainBld, rr::MainBuildingModel::CarGarage, plot.mainBuilding);
                if (!checkedMoneyRules) {
                    replicated = ReadActiveReplicationEntries(battleUpdater, battleModel);
                    haveMoneyRules = battleNowMs > 0 && !replicated.empty() && ReadMoneyRules(moneyRules);
                    checkedMoneyRules = true;
                }
                const bool plotReplicated = std::any_of(replicated.begin(), replicated.end(),
                    [&](const auto& entry) { return entry.key == plot.plotId; });
                ReadMoneyTable(mainBld, pm, plot.mainBuilding, plotReplicated, battleNowMs,
                    haveMoneyRules ? &moneyRules : nullptr);
                ReadCargoWorkbenches(mainBld, "<CargoOpenWorkbenchesModel>k__BackingField",
                    WorkbenchKind::CargoOpen, plot.mainBuilding, battleNowMs);
                ReadCargoWorkbenches(mainBld, "<CargoExchangeWorkbenchesModel>k__BackingField",
                    WorkbenchKind::CargoExchange, plot.mainBuilding, battleNowMs);
            }
        }

        // --- Compound wall ---
        std::uintptr_t wallBld = 0;
        plot.compoundWallAvailable = ReadPlotReference(pm, rr::PlotModel::CompoundWall, wallBld);
        if (wallBld > 0x10000) {
            plot.compoundWall.name = ReadBuildingName(
                RobRunMemory::ReadPtr(wallBld + rr::CompoundWallModel::DescriptionModel));
            if (plot.compoundWall.name.empty()) plot.compoundWall.name = "Wall";

            ReadDefenseBlock(wallBld, rr::CompoundWallModel::DefenseBlockPublicModel, plot.compoundWall);

            ReadDoors(wallBld, rr::CompoundWallModel::Doors, plot.compoundWall);
        }

        // --- Outbuildings ---
        std::uintptr_t outDict = 0;
        plot.outbuildingsAvailable = ReadPlotReference(pm, rr::PlotModel::Outbuildings, outDict);
        if (outDict > 0x10000) {
            std::vector<RobRunMemory::RefDictEntry> outEntries;
            const bool readOutbuildings = ReadPlotReferenceDictionary(outDict, outEntries);
            plot.outbuildingsAvailable = readOutbuildings;
            if (!readOutbuildings && plot.workbenchesScanned)
                plot.workbenchesUnavailable = true;
            if (readOutbuildings && !outEntries.empty()) {
                std::vector<RobRunMemory::RefDictEntry> roomSlots;
                if (plot.workbenchesScanned) {
                    const auto slots = RobRunMemory::ReadPtr(pm + rr::PlotModel::OutbuildingSlots);
                    plot.workbenchesUnavailable = !ReadPlotReferenceDictionary(slots, roomSlots);
                }
                for (const auto& oe : outEntries) {
                    if (oe.value <= 0x10000) continue;
                    BuildingInfo ob{};
                    ob.slotKey = ReadHouseSlotKey(oe.key);
                    ob.name = ReadBuildingName(
                        RobRunMemory::ReadPtr(oe.value + rr::OutbuildingModel::DescriptionModel));
                    if (ob.name.empty()) ob.name = "Outbuilding";

                    ReadDefenseBlock(oe.value, rr::OutbuildingModel::DefenseBlockPublicModel, ob);
                    ReadDoors(oe.value, rr::OutbuildingModel::Doors, ob);

                    const auto slot = std::find_if(roomSlots.cbegin(), roomSlots.cend(),
                        [&](const auto& entry) { return entry.key == oe.key; });
                    if (slot != roomSlots.cend()) ReadRoom(oe.value, slot->value, ob, battleNowMs);
                    if (plot.workbenchesScanned) {
                        ReadBuildingFurniture(oe.value, false, ob);
                        ReadCarGarage(oe.value, rr::OutbuildingModel::CarGarage, ob);
                        ReadCargoWorkbenches(oe.value, "<CargoOpenWorkbenchesModel>k__BackingField",
                            WorkbenchKind::CargoOpen, ob, battleNowMs);
                        ReadCargoWorkbenches(oe.value, "<CargoExchangeWorkbenchesModel>k__BackingField",
                            WorkbenchKind::CargoExchange, ob, battleNowMs);
                    }

                    plot.outbuildings.push_back(std::move(ob));
                    if (plot.outbuildings.size() >= 16) break;
                }
            }
        }

        out.plots.push_back(std::move(plot));
        if (out.plots.size() >= 256) break;
    }

    out.valid = !out.plots.empty();
    return true;
}

static bool RememberCargo(std::vector<ObservedCargoSlot>& live, const std::vector<ObservedCargoSlot>& previous,
    std::vector<WorkbenchCargo>& cargo)
{
    if (std::any_of(live.begin(), live.end(), [](const auto& slot) { return slot.key.empty(); })) return false;
    bool restored = false;
    for (const auto& slot : previous) {
        if (slot.key.empty() || !slot.item) continue;
        if (std::any_of(live.begin(), live.end(), [&](const auto& current) { return current.key == slot.key; }))
            continue;
        live.push_back(slot);
        restored = true;
    }
    if (restored) AggregateCargo(live, cargo);
    return restored;
}

static bool RememberBuilding(BuildingInfo& live, const BuildingInfo& previous)
{
    if (live.name.empty() || previous.name.empty() || live.name != previous.name) return false;
    bool restored = false;
    if (!live.defenseAvailable && previous.defenseAvailable) {
        live.defenseAvailable = true;
        live.hasDefense = previous.hasDefense;
        live.isRaided = previous.isRaided;
        live.raidLockTs = previous.raidLockTs;
        restored = true;
    }
    if (!live.doorsAvailable && previous.doorsAvailable) {
        live.doorsAvailable = true;
        live.doorCount = previous.doorCount;
        live.doorsOpen = previous.doorsOpen;
        restored = true;
    }
    if (!live.moneyTableAvailable && previous.moneyTable) {
        live.moneyTable = previous.moneyTable;
        restored = true;
    } else if (live.moneyTable && previous.moneyTable) {
        auto& table = *live.moneyTable;
        const auto& old = *previous.moneyTable;
        if (table.clean < 0 && old.clean >= 0) { table.clean = old.clean; restored = true; }
        if (table.dirty < 0 && old.dirty >= 0) {
            table.dirty = old.dirty;
            restored = true;
        }
        if (!table.countersAvailable && old.countersAvailable) {
            table.counters = old.counters;
            table.countersAvailable = true;
            restored = true;
        }
    }
    for (const auto& old : previous.furniture) {
        const auto slot = std::find_if(live.furniture.begin(), live.furniture.end(),
            [&](const auto& current) {
                return current.shelving == old.shelving && !old.slotKey.empty() && current.slotKey == old.slotKey;
            });
        if (slot == live.furniture.end()) {
            if (live.furnitureUnavailable && old.occupancyAvailable) {
                live.furniture.push_back(old);
                restored = true;
            }
        } else if (!slot->occupancyAvailable && old.occupancyAvailable) {
            *slot = old;
            restored = true;
        } else if (slot->occupied && old.occupied) {
            if (slot->itemId.empty() && !old.itemId.empty()) {
                slot->itemId = old.itemId;
                restored = true;
            }
            if (slot->itemId == old.itemId && !slot->contentsAvailable)
                restored |= RememberCargo(slot->observedSlots, old.observedSlots, slot->cargo);
        }
    }
    for (const auto& old : previous.workbenches) {
        const auto bench = std::find_if(live.workbenches.begin(), live.workbenches.end(), [&](const auto& current) {
            if (current.kind != old.kind) return false;
            if (current.entityId >= 0 && old.entityId >= 0) return current.entityId == old.entityId;
            if (!old.slotKey.empty() && !current.slotKey.empty()) return old.slotKey == current.slotKey;
            return current.hasPosition && old.hasPosition && Distance(current.position, old.position) < 0.15f;
        });
        if (bench == live.workbenches.end()) {
            if (live.workbenchesUnavailable) {
                live.workbenches.push_back(old);
                restored = true;
            }
        } else if (!bench->contentsAvailable) {
            for (const auto& plant : old.plants) {
                if (plant.slotKey.empty() || std::any_of(bench->observedSlots.begin(), bench->observedSlots.end(),
                    [&](const auto& slot) { return slot.key.empty() || slot.key == plant.slotKey; }))
                    continue;
                bench->plants.push_back(plant);
                restored = true;
            }
            restored |= RememberCargo(bench->observedSlots, old.observedSlots, bench->cargo);
        }
    }
    return restored;
}

void PlotState::Remember(const PlotState& live, std::uint64_t nowMs)
{
    for (auto& plot : plots) {
        plot.lastSeen = true;
        if (plot.mainBuilding.moneyTable) {
            auto& table = *plot.mainBuilding.moneyTable;
            table.activityAvailable = false;
            table.active = false;
            table.readyAtMs = 0;
            table.timerObservedAtMs = 0;
            table.timerLastSeen = true;
        }
    }
    for (const auto& current : live.plots) {
        if (!current.workbenchesScanned) continue;
        const auto found = std::find_if(plots.begin(), plots.end(),
            [&](const auto& cached) { return cached.plotId == current.plotId; });
        PlotInfo updated = current;
        updated.observedAtMs = nowMs;
        if (found == plots.end()) {
            if (plots.size() < 256) plots.push_back(std::move(updated));
            continue;
        }
        const auto& previous = *found;
        const bool replaced = (updated.ownerPublicId && updated.ownerPublicId != previous.ownerPublicId) ||
            updated.slotIndex != previous.slotIndex ||
            Distance(updated.position, previous.position) > 5.f;
        if (!replaced) {
            if (!updated.ownerPublicId && previous.ownerPublicId) {
                updated.ownerPublicId = previous.ownerPublicId;
                updated.lastSeen = true;
            }
            if (updated.ownerPublicId == previous.ownerPublicId && updated.ownerName.empty() && !previous.ownerName.empty()) {
                updated.ownerName = previous.ownerName;
                updated.lastSeen = true;
            }
            if (!updated.mainBuildingAvailable && !previous.mainBuilding.name.empty()) {
                updated.mainBuilding = previous.mainBuilding;
                updated.lastSeen = true;
            } else {
                updated.lastSeen |= RememberBuilding(updated.mainBuilding, previous.mainBuilding);
            }
            if (!updated.compoundWallAvailable && !previous.compoundWall.name.empty()) {
                updated.compoundWall = previous.compoundWall;
                updated.lastSeen = true;
            } else {
                updated.lastSeen |= RememberBuilding(updated.compoundWall, previous.compoundWall);
            }
            for (const auto& old : previous.outbuildings) {
                const auto room = std::find_if(updated.outbuildings.begin(), updated.outbuildings.end(),
                    [&](const auto& building) { return !old.slotKey.empty() && old.slotKey == building.slotKey; });
                if (room != updated.outbuildings.end()) {
                    if (room->name == "Outbuilding" && old.isWorkbenchRoom) room->name = old.name;
                    updated.lastSeen |= RememberBuilding(*room, old);
                } else if (!updated.outbuildingsAvailable) {
                    updated.outbuildings.push_back(old);
                    updated.lastSeen = true;
                }
            }
            if (updated.lastSeen) updated.observedAtMs = previous.observedAtMs;
        }
        *found = std::move(updated);
    }
    valid = !plots.empty();
}

std::vector<ProbeResult> ProbeMoneyModels(std::uintptr_t worldPtr)
{
    std::vector<ProbeResult> results;
    if (worldPtr <= 0x10000) return results;

    struct { std::uintptr_t offset; const char* name; } dicts[] = {
        { rr::WorldEntitiesModel::CashLootNodes,    "CashLootNode" },
        { rr::WorldEntitiesModel::SettlementCash,   "SettlementCash" },
        { rr::WorldEntitiesModel::MoneyWorkbenches, "MoneyWorkbench" },
        { rr::WorldEntitiesModel::CollectionTables, "CollectionTable" },
    };

    for (auto& d : dicts) {
        std::vector<RobRunMemory::DictEntry> entries;
        if (!ReadCollection(worldPtr, d.offset, entries) || entries.empty())
            continue;

        const std::uintptr_t model = entries[0].value;
        if (model <= 0x10000) continue;

        ProbeResult r;
        r.dictName = d.name;
        r.ptr = model;

        const std::uintptr_t klass = Il2Cpp::ClassOf(model);
        if (klass > 0x10000) {
            auto info = Il2Cpp::GetClassInfo(klass);
            r.className = info.ns.empty() ? info.name : info.ns + "::" + info.name;

            for (const auto& field : Il2Cpp::Fields(klass)) {
                ProbeField pf;
                pf.name = field.name;
                pf.offset = field.offset;
                pf.typeCode = field.typeCode;
                pf.rawValue = 0;
                RobRunMemory::ReadBytes(model + field.offset, &pf.rawValue, 8);
                r.fields.push_back(std::move(pf));
            }
        }
        results.push_back(std::move(r));
    }
    return results;
}

} // namespace RobRunWorld
