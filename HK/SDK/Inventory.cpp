#include "pch.h"
#include "Inventory.h"
#include "RobRunSDK.h"
#include "RobRunMemory.h"
#include "Il2Cpp.h"
#include "Memory.h"
#include "Misc/Diag.h"
#include "WorldEntities.h"
#include <algorithm>
#include <limits>

namespace RobRunInventory {

void Init(std::uintptr_t gameAssemblyBase)
{
    Il2Cpp::Init(gameAssemblyBase);
}

DecodedSlot DecodeSlot(std::uint32_t raw)
{
    DecodedSlot decoded{};
    decoded.raw = raw;
    decoded.durability = static_cast<int>(raw & rr::PackedSlot::DurabilityMask);
    decoded.payload = static_cast<int>((raw >> rr::PackedSlot::PayloadShift) & rr::PackedSlot::PayloadMask);
    decoded.encodedItem = static_cast<int>((raw >> rr::PackedSlot::ItemShift) & rr::PackedSlot::ItemMask);
    decoded.empty = decoded.encodedItem == 0;
    decoded.itemIndex = decoded.empty ? -1 : decoded.encodedItem - 1;
    return decoded;
}

namespace {

struct BagReadStats {
    const char* stage = "local character missing";
    std::size_t slots = 0;
    std::size_t dataObjects = 0;
    std::size_t sampled = 0;
    std::size_t occupied = 0;
    std::size_t unpriced = 0;
    const char* cost = "not reached";

    ~BagReadStats()
    {
        char line[200]{};
        std::snprintf(line, sizeof(line),
            "%s, slots=%zu data=%zu read=%zu occupied=%zu unpriced=%zu cost=%s",
            stage, slots, dataObjects, sampled, occupied, unpriced, cost);
        static thread_local std::string previous;
        if (previous != line) {
            previous = line;
            VeoxDiag("[Bag value] %s", line);
        }
    }
};

std::uintptr_t ReadFieldPtr(std::uintptr_t object, const char* fieldName,
    std::uintptr_t fallbackOffset)
{
    if (!object) return 0;
    const std::uintptr_t klass = Il2Cpp::ClassOf(object);
    Il2Cpp::Field field{};
    if (klass && Il2Cpp::FindField(klass, fieldName, field, true) &&
        field.offset > 0 && field.offset < 0x1000) {
        return RobRunMemory::ReadPtr(object + static_cast<std::uintptr_t>(field.offset));
    }
    return fallbackOffset ? RobRunMemory::ReadPtr(object + fallbackOffset) : 0;
}

std::uintptr_t PackedValueAddress(std::uintptr_t dataObject)
{
    return Il2Cpp::IsClass(dataObject, "InventorySlotData")
        ? dataObject + rr::InventorySlotData::Value : 0;
}

bool ReadInventorySlots(std::uintptr_t slotsModel, std::vector<RobRunMemory::RefDictEntry>& entries)
{
    constexpr int maxGridSlots = 64 * 256;
    const auto resolved = ReadFieldPtr(slotsModel, "_models", 0);
    if (resolved && RobRunMemory::ReadDictRefFresh(resolved, entries, maxGridSlots, true))
        return true;

    std::uintptr_t native = 0;
    return RobRunMemory::ReadBytesFresh(slotsModel + rr::InventorySlotsModel::Models,
               &native, sizeof(native)) && native && native != resolved &&
        RobRunMemory::ReadDictRefFresh(native, entries, maxGridSlots, true);
}

bool ReadDefinition(std::uintptr_t definition, ItemDefinition& out)
{
    out = ItemDefinition{};
    if (definition <= 0x10000) return false;

    const std::uintptr_t idString = RobRunMemory::ReadPtr(definition + rr::InventoryItemDescription::Id);
    RobRunMemory::ReadString(idString, out.id);

    out.index = RobRunMemory::ReadInt32(definition + rr::InventoryItemDescription::Index);
    out.stackSize = RobRunMemory::ReadInt32(definition + rr::InventoryItemDescription::StackSize);
    out.rarity = RobRunMemory::ReadInt32(definition + rr::InventoryItemDescription::Rarity);
    out.inventoryLines = RobRunMemory::ReadInt32(definition + rr::InventoryItemDescription::InventoryLines);
    out.stackable = RobRunMemory::ReadUInt32(definition + rr::InventoryItemDescription::IsStackable) != 0;

    return out.index >= 0 || !out.id.empty();
}

bool ReadCoinsData(std::uintptr_t coinsByDataModel, std::int32_t& coins)
{
    if (coinsByDataModel <= 0x10000) return false;
    const std::uintptr_t dataObj = RobRunMemory::ReadPtr(
        coinsByDataModel + rr::CoinsByDataModel::Data);
    std::int32_t value = 0;
    if (dataObj <= 0x10000 ||
        !RobRunMemory::ReadBytes(dataObj + rr::CoinsByDataModel::Value, &value, sizeof(value)))
        return false;
    coins = value;
    return true;
}

void ApplyBagValues(State& out, bool completeGrid, bool allItemsPriced,
    std::int64_t cash, std::int64_t items, bool hasItems)
{
    // Only a complete grid can establish a zero. Preserve a reported game
    // value when some slots or prices could not be read.
    const bool complete = completeGrid && allItemsPriced;
    if (!complete && (out.bagValuesValid || cash + items == 0))
        return;

    constexpr std::int64_t maxValue = std::numeric_limits<std::int32_t>::max();
    out.inventoryTotalValue = static_cast<std::int32_t>(std::min(cash + items, maxValue));
    out.inventoryCashValue = static_cast<std::int32_t>(std::min(cash, maxValue));
    out.inventoryItemsValue = static_cast<std::int32_t>(std::min(items, maxValue));
    out.bagValuesValid = true;
    out.bagValuesEstimated = hasItems;
    out.bagValuesPartial = !complete;
}

std::int64_t ItemSlotValue(const DecodedSlot& slot, const RobRunWorld::InventoryItemValue& item)
{
    std::int64_t price = item.sellPrice;
    if (item.durability > 0) {
        const int remaining = std::max(0, item.durability - slot.durability);
        price = price * remaining / item.durability;
    }
    const int count = item.stackable ? slot.payload : 1;
    const std::int64_t ammo = item.loadedAmmoPrice > 0
        ? static_cast<std::int64_t>(item.loadedAmmoPrice) * slot.payload : 0;
    return price * count + ammo;
}

std::wstring ReadItemIdFromModel(std::uintptr_t itemModel)
{
    std::wstring out;
    if (itemModel <= 0x10000) return out;
    const std::uintptr_t data = ReadFieldPtr(itemModel, "_data", rr::InventoryItemModel::Data);
    if (data <= 0x10000) return out;
    std::uintptr_t def = ReadFieldPtr(data, "_value", rr::ReferenceData::Value);
    if (def <= 0x10000)
        def = RobRunMemory::ReadPtr(data + rr::ReferenceData::Value);
    if (def > 0x10000) {
        RobRunMemory::ReadString(
            RobRunMemory::ReadPtr(def + rr::InventoryItemDescription::Id), out);
    }
    return out;
}

std::uintptr_t ReadBackpackDefinition(std::uintptr_t inventory)
{
    const std::uintptr_t equip = RobRunMemory::ReadPtr(inventory + rr::CharacterInventoryModel::Backpack);
    if (equip <= 0x10000) return 0;

    // EquipSlotModel -> ItemModel -> _data -> definition pointer. The exact
    // field names differ between inflated generic wrappers, so try the common
    // paths and validate the result as an InventoryItemDescription.
    const std::uintptr_t candidates[] = {
        RobRunMemory::ReadPtr(equip + 0x10),
        equip,
        RobRunMemory::ReadPtr(equip + 0x18)
    };

    for (std::uintptr_t item : candidates) {
        if (item <= 0x10000) continue;
        const std::uintptr_t data = ReadFieldPtr(item, "_data", rr::InventoryItemModel::Data);
        if (data <= 0x10000) continue;
        const std::uintptr_t definition = ReadFieldPtr(data, "_value", 0);
        if (definition <= 0x10000) continue;
        if (Il2Cpp::IsClass(definition, "InventoryItemDescription"))
            return definition;
        // Some inflated wrappers store the definition inline at +0x18.
        const std::uintptr_t inlineDefinition = RobRunMemory::ReadPtr(data + rr::InventorySlotData::Value);
        if (inlineDefinition > 0x10000 &&
            Il2Cpp::IsClass(inlineDefinition, "InventoryItemDescription")) {
            return inlineDefinition;
        }
    }
    return 0;
}

} // namespace

bool Read(std::uintptr_t battleModel, std::uintptr_t localCharacterModel,
    State& out, bool readCatalog)
{
    BagReadStats bagStats;
    out = State{};
    if (battleModel > 0x10000) {
        out.coinsValid = ReadCoinsData(
            RobRunMemory::ReadPtr(battleModel + rr::BattleModel::CoinsModel), out.coins);
        ReadCoinsData(RobRunMemory::ReadPtr(battleModel + rr::BattleModel::CryptoCoinsModel),
            out.cryptoCoins);
    }

    if (localCharacterModel <= 0x10000) return false;

    bagStats.stage = "private model missing";
    const std::uintptr_t privateModel = RobRunMemory::ReadPtr(
        localCharacterModel + rr::BattleCharacterModel::PrivateModel);
    if (privateModel <= 0x10000) return false;

    bagStats.stage = "inventory model missing";
    const std::uintptr_t inventory = RobRunMemory::ReadPtr(
        privateModel + rr::BattleCharacterPrivateModel::Inventory);
    if (inventory <= 0x10000) return false;

    out.valid = true;

    const std::uintptr_t cells = RobRunMemory::ReadPtr(
        inventory + rr::CharacterInventoryModel::CellsSize);
    if (cells > 0x10000) {
        out.columns = RobRunMemory::ReadInt32(cells + rr::InventoryCellsSizeDescription::Columns);
        out.maxLines = RobRunMemory::ReadInt32(cells + rr::InventoryCellsSizeDescription::MaximumLines);
    }
    out.baseLines = RobRunMemory::ReadInt32(inventory + rr::CharacterInventoryModel::BaseLines);

    const std::uintptr_t backpack = ReadBackpackDefinition(inventory);
    if (backpack > 0x10000)
        out.backpackLines = RobRunMemory::ReadInt32(backpack + rr::InventoryItemDescription::InventoryLines);

    if (out.columns < 0 || out.columns > 64) out.columns = 0;
    if (out.maxLines < 0 || out.maxLines > 256) out.maxLines = 0;
    if (out.baseLines < 0 || out.baseLines > 256) out.baseLines = 0;
    if (out.backpackLines < 0 || out.backpackLines > 256) out.backpackLines = 0;

    out.activeLines = out.baseLines + out.backpackLines;
    if (out.maxLines > 0) out.activeLines = std::min(out.activeLines, out.maxLines);

    const std::uintptr_t slotsModel = RobRunMemory::ReadPtr(
        inventory + rr::CharacterInventoryModel::Slots);
    bool completeGrid = false;
    bool allItemsPriced = true;
    std::int64_t bagCash = 0;
    std::int64_t bagItems = 0;
    bool hasBagItems = false;
    bagStats.stage = "slots model missing";
    if (slotsModel > 0x10000) {
        bagStats.stage = "slot dictionary unreadable or empty";
        std::vector<RobRunMemory::RefDictEntry> entries;
        if (ReadInventorySlots(slotsModel, entries) && !entries.empty()) {
            bagStats.stage = "slot dictionary read";
            bagStats.slots = entries.size();
            struct SlotSample {
                Slot slot;
                std::uintptr_t packedAddress = 0;
                std::uint32_t packed = 0;
                DWORD bytesRead = 0;
            };
            std::vector<SlotSample> samples;
            samples.reserve(entries.size());
            Memory::ScopedScatter scatter(TargetProcess);
            completeGrid = true;
            for (const auto& entry : entries) {
                const std::uintptr_t description = entry.key;
                const std::uintptr_t slotModel = entry.value;
                if (description <= 0x10000 || slotModel <= 0x10000) {
                    completeGrid = false;
                    continue;
                }

                SlotSample& sample = samples.emplace_back();
                Slot& slot = sample.slot;
                RobRunMemory::ReadString(
                    RobRunMemory::ReadPtr(description + rr::InventorySlotDescription::Id), slot.id);
                slot.index = RobRunMemory::ReadInt32(description + rr::InventorySlotDescription::Index);

                const std::uintptr_t item = RobRunMemory::ReadPtr(
                    slotModel + rr::InventorySlotModel::Item);
                const std::uintptr_t stack = RobRunMemory::ReadPtr(
                    slotModel + rr::InventorySlotModel::Stack);

                sample.packedAddress = PackedValueAddress(
                    ReadFieldPtr(item, "_data", rr::InventoryItemModel::Data));
                if (!sample.packedAddress)
                    sample.packedAddress = PackedValueAddress(
                        ReadFieldPtr(stack, "_data", rr::InventoryStackModel::Data));

                if (sample.packedAddress) ++bagStats.dataObjects;
                if (scatter.handle && sample.packedAddress)
                    TargetProcess.PrepareScatterRead(scatter.handle, sample.packedAddress, sizeof(sample.packed),
                        &sample.packed, &sample.bytesRead);
            }
            if (scatter.handle && !samples.empty())
                TargetProcess.ExecuteScatterRead(scatter.handle);

            out.slots.reserve(samples.size());
            for (auto& sample : samples) {
                const bool packedRead = sample.bytesRead == sizeof(sample.packed) ||
                    (sample.packedAddress && RobRunMemory::ReadBytesFresh(
                        sample.packedAddress, &sample.packed, sizeof(sample.packed)));
                if (!packedRead)
                    completeGrid = false;
                else
                    ++bagStats.sampled;
                const DecodedSlot decoded = DecodeSlot(packedRead ? sample.packed : 0);
                Slot& slot = sample.slot;
                slot.empty = decoded.empty;
                slot.durability = decoded.durability;
                slot.itemIndex = decoded.itemIndex;
                slot.quantity = decoded.empty ? 0 : (decoded.payload > 0 ? decoded.payload : 1);

                if (packedRead && !decoded.empty) {
                    ++bagStats.occupied;
                    RobRunWorld::InventoryItemValue value{};
                    if (!RobRunWorld::FindInventoryItemValue(decoded.itemIndex, value)) {
                        allItemsPriced = false;
                        ++bagStats.unpriced;
                    } else if (value.cash) {
                        bagCash += decoded.payload;
                    } else if (value.sellPrice < 0) {
                        allItemsPriced = false;
                        ++bagStats.unpriced;
                    } else {
                        hasBagItems = true;
                        bagItems += ItemSlotValue(decoded, value);
                        if (value.loadedAmmoPrice < 0 && decoded.payload > 0) {
                            allItemsPriced = false;
                            ++bagStats.unpriced;
                        }
                    }
                }

                out.slots.push_back(std::move(slot));
            }
        }
    }

    static std::vector<ItemDefinition> s_cachedCatalog;
    if (readCatalog && s_cachedCatalog.empty())
        ReadCatalog(s_cachedCatalog);

    std::uintptr_t costModel = 0;
    std::int32_t costs[5]{};
    bagStats.cost = "unreadable";
    if (RobRunMemory::ReadBytesFresh(localCharacterModel + rr::BattleCharacterModel::RobberInventoryCost,
            &costModel, sizeof(costModel)) &&
        Il2Cpp::IsClass(costModel, "RobberInventoryCostModel") &&
        RobRunMemory::ReadBytesFresh(costModel + rr::RobberInventoryCostModel::CharacterEquip,
            costs, sizeof(costs))) {
        // 2026-12-18 layout is five contiguous int32 starting at CharacterEquip:
        // equip, character cash, character items, vehicle cash, vehicle items.
        // The per-container aggregates were removed by the patch and are summed
        // here so the bag value keeps its previous meaning.
        const std::int32_t characterCash = costs[1];
        const std::int32_t characterItems = costs[2];
        out.equipValue = costs[0];
        out.inventoryCashValue = characterCash;
        out.inventoryItemsValue = characterItems;
        out.inventoryTotalValue = characterCash + characterItems;
        out.vehicleTotalValue = costs[3] + costs[4];
        out.bagValuesValid = costs[0] >= 0 && characterCash >= 0 && characterItems >= 0 &&
            (costs[0] > 0 || characterCash > 0 || characterItems > 0);
        bagStats.cost = out.bagValuesValid ? "populated" : "zero or invalid";
    }

    ApplyBagValues(out, completeGrid, allItemsPriced, bagCash, bagItems, hasBagItems);

    const std::uintptr_t armorModel = RobRunMemory::ReadPtr(
        privateModel + rr::BattleCharacterPrivateModel::InitArmorModel);
    if (armorModel > 0x10000) {
        bool hasArmor = false;
        Il2Cpp::ReadPrimitiveBool(RobRunMemory::ReadPtr(armorModel + rr::InitArmorModel::HasArmor), hasArmor);
        out.hasArmor = hasArmor;
        const std::uintptr_t amtObj = RobRunMemory::ReadPtr(armorModel + rr::InitArmorModel::Amount);
        if (amtObj > 0x10000)
            out.armorAmount = RobRunMemory::ReadInt32(amtObj + 0x18);
    }
    const std::uintptr_t staminaModel = RobRunMemory::ReadPtr(
        privateModel + rr::BattleCharacterPrivateModel::Stamina);
    if (staminaModel > 0x10000) {
        const std::uintptr_t amtObj = RobRunMemory::ReadPtr(staminaModel + rr::StaminaModel::Amount);
        if (amtObj > 0x10000)
            out.staminaAmount = RobRunMemory::ReadInt32(amtObj + 0x18);
    }

    const std::uintptr_t equipModel = RobRunMemory::ReadPtr(
        privateModel + rr::BattleCharacterPrivateModel::EquipSlots);
    if (equipModel > 0x10000) {
        const std::uintptr_t dict = RobRunMemory::ReadPtr(equipModel + rr::EquipSlotsModel::Models);
        std::vector<RobRunMemory::RefDictEntry> entries;
        if (RobRunMemory::ReadDictRef(dict, entries, false)) {
            for (const auto& entry : entries) {
                if (entry.key <= 0x10000 || entry.value <= 0x10000) continue;
                EquipEntry eq{};
                std::wstring slotW;
                RobRunMemory::ReadString(
                    RobRunMemory::ReadPtr(entry.key + rr::EquipSlotsModel::SlotDescriptionId), slotW);
                eq.slot = RobRunMemory::WideToUtf8(slotW);
                eq.itemId = ReadItemIdFromModel(RobRunMemory::ReadPtr(entry.value + rr::EquipSlotsModel::ItemModel));
                const std::uintptr_t durModel = RobRunMemory::ReadPtr(entry.value + rr::EquipSlotsModel::DurabilityModel);
                if (durModel > 0x10000) {
                    const std::uintptr_t durData = RobRunMemory::ReadPtr(durModel + 0x10);
                    if (durData > 0x10000)
                        eq.durability = RobRunMemory::ReadInt32(durData + 0x18);
                }
                if (!eq.slot.empty() || !eq.itemId.empty())
                    out.equipSlots.push_back(std::move(eq));
            }
        }
    }

    const std::uintptr_t pocketsModel = RobRunMemory::ReadPtr(
        privateModel + rr::BattleCharacterPrivateModel::Pockets);
    if (pocketsModel > 0x10000) {
        const std::uintptr_t slotsWrapper = RobRunMemory::ReadPtr(pocketsModel + rr::PocketsModel::Slots);
        const std::uintptr_t dict = slotsWrapper > 0x10000
            ? RobRunMemory::ReadPtr(slotsWrapper + rr::PocketsModel::Models)
            : 0;
        std::vector<RobRunMemory::RefDictEntry> entries;
        if (RobRunMemory::ReadDictRef(dict, entries, false)) {
            for (const auto& entry : entries) {
                if (entry.key <= 0x10000 || entry.value <= 0x10000) continue;
                PocketEntry pk{};
                std::wstring slotW;
                RobRunMemory::ReadString(
                    RobRunMemory::ReadPtr(entry.key + rr::EquipSlotsModel::SlotDescriptionId), slotW);
                pk.slot = RobRunMemory::WideToUtf8(slotW);
                pk.itemId = ReadItemIdFromModel(RobRunMemory::ReadPtr(entry.value + rr::PocketsModel::ItemModel));
                const std::uintptr_t stModel = RobRunMemory::ReadPtr(entry.value + rr::PocketsModel::StackModel);
                if (stModel > 0x10000) {
                    const std::uintptr_t stData = RobRunMemory::ReadPtr(stModel + 0x10);
                    if (stData > 0x10000)
                        pk.stack = RobRunMemory::ReadInt32(stData + 0x18);
                }
                if (!pk.itemId.empty() || pk.stack > 0)
                    out.pockets.push_back(std::move(pk));
            }
        }
    }

    if (!s_cachedCatalog.empty())
        out.catalog = s_cachedCatalog;

    if (readCatalog)
        ReadCatalog(out.catalog);

    return true;
}

bool ReadItemDescriptions(std::vector<std::uintptr_t>& out)
{
    out.clear();

    const auto readEnum = [&out](std::uintptr_t itemEnum) {
        if (!Il2Cpp::IsClassOrDerived(itemEnum, "ReadOnlyEnum`1"))
            return false;
        const auto list = ReadFieldPtr(itemEnum, "_items", rr::InventoryItemDescriptions::EnumItemsList);
        return Il2Cpp::IsClass(list, "List`1") &&
            RobRunMemory::ReadListFresh(list, out, rr::PackedSlot::ItemMask) && !out.empty();
    };

    const auto gameModels = RobRunMemory::ReadPtr(Il2Cpp::Base() + rr::TypeInfo::GameModels);
    if (Il2Cpp::ClassNameOfClass(gameModels) == "GameModels") {
        const auto references = RobRunMemory::ReadPtr(Il2Cpp::StaticFields(gameModels));
        if (Il2Cpp::IsClass(references, "References") &&
            readEnum(RobRunMemory::ReadPtr(references + rr::InventoryItemDescriptions::ReferencesItemEnum)))
            return true;
    }

    const auto descriptionClass = Il2Cpp::FindClassByName("InventoryItemDescriptions");
    const auto statics = Il2Cpp::StaticFields(descriptionClass);
    return statics && readEnum(RobRunMemory::ReadPtr(statics + rr::InventoryItemDescriptions::StaticItemEnum));
}

bool ReadCatalog(std::vector<ItemDefinition>& out)
{
    out.clear();
    std::vector<std::uintptr_t> definitions;
    if (!ReadItemDescriptions(definitions)) return false;

    out.reserve(definitions.size());
    for (std::size_t index = 0; index < definitions.size(); ++index) {
        ItemDefinition item{};
        if (ReadDefinition(definitions[index], item) && !item.id.empty()) {
            item.index = static_cast<int>(index);
            out.push_back(std::move(item));
        }
    }
    return !out.empty();
}

} // namespace RobRunInventory
