#pragma once
#include "LootFilterConfig.h"
#include "RobRunReader.h"
#include <array>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace HouseInfo {

inline const char* WorkbenchName(RobRunWorld::WorkbenchKind kind)
{
	switch (kind) {
	case RobRunWorld::WorkbenchKind::GrowthTable: return "Growth Table";
	case RobRunWorld::WorkbenchKind::LabFreezer: return "Lab Freezer";
	case RobRunWorld::WorkbenchKind::ChemicalReactor: return "Chemical Reactor";
	case RobRunWorld::WorkbenchKind::CargoOpen: return "Cargo Workbench";
	case RobRunWorld::WorkbenchKind::CargoExchange: return "Contraband Workbench";
	}
	return "Workbench";
}

struct ItemLine {
	std::string text;
	std::optional<LootFilter::Rarity> rarity;
};

inline std::string CargoName(const std::string& id, const LootFilterConfig& filter)
{
	const auto* def = filter.FindItemForEntity(RobRunWorld::Kind::Cargo, id);
	return def && (id == def->id || id == def->labelMatch) ? def->displayName : id;
}

inline void AppendCargoLevel(std::string& text, std::string_view id)
{
	static constexpr std::string_view alcoholGrade = "cargo_alcohol_grade_";
	static constexpr std::string_view prefixes[] = {
		"bush_growing_", "bush_mature_", "soft_crystal_", "hard_crystal_", alcoholGrade
	};
	for (const auto prefix : prefixes) {
		if (id.size() == prefix.size() + 1 && id.starts_with(prefix) &&
			id.back() >= '1' && id.back() <= '3') {
			text += prefix == alcoholGrade ? " (Grade " : " (Level ";
			text += id.back();
			text += ')';
			return;
		}
	}
}

inline ItemLine WithRarity(std::string text, int gameRarity)
{
	const auto rarity = LootRarityFromGame(gameRarity, LootFilter::Rarity::COUNT);
	if (rarity == LootFilter::Rarity::COUNT) return {std::move(text), std::nullopt};
	text += " [";
	text += LootFilter::RarityNames[static_cast<std::size_t>(rarity)];
	text += ']';
	return {std::move(text), rarity};
}

inline ItemLine WorkbenchCargoLine(const RobRunWorld::WorkbenchCargo& item, const LootFilterConfig& filter)
{
	std::string text = std::to_string(item.count) + "x " + CargoName(item.id, filter);
	AppendCargoLevel(text, item.id);
	return WithRarity(std::move(text), item.rarity);
}

inline std::string Duration(std::uint64_t deadline, std::uint64_t now)
{
	if (deadline <= now) return {};
	const auto seconds = (deadline - now + 999) / 1000;
	const auto minutes = seconds / 60;
	if (minutes >= 60)
		return std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
	if (minutes)
		return std::to_string(minutes) + "m " + std::to_string(seconds % 60) + "s";
	return std::to_string(seconds) + "s";
}

inline std::string FurnitureName(const RobRunWorld::FurnitureSlot& slot, const LootFilterConfig& filter)
{
	if (slot.itemId.empty()) return "Occupied (type unavailable)";
	// Installed descriptions use a separate enum for storage and shelving.
	static constexpr std::array storageAliases{
		"small", "medium", "big", "opened_small", "opened_medium", "opened_big"
	};
	static constexpr std::array shelfAliases{
		"small", "medium", "big", "closed_small", "closed_medium", "closed_big"
	};
	const auto& aliases = slot.shelving ? shelfAliases : storageAliases;
	const auto match = std::find(aliases.begin(), aliases.end(), slot.itemId);
	const auto catalogId = match == aliases.end() ? slot.itemId :
		std::string(slot.shelving ? "shelving_" : "storage_") + std::to_string(match - aliases.begin() + 1);
	const auto* def = filter.FindItemForEntity(RobRunWorld::Kind::Loot, catalogId);
	if (def && (catalogId == def->id || catalogId == def->labelMatch))
		return def->displayName;
	return "Occupied (type unavailable)";
}

inline std::string FurnitureLine(const RobRunWorld::FurnitureSlot& slot, const LootFilterConfig& filter)
{
	const auto item = !slot.occupancyAvailable ? std::string("Slot unavailable") :
		slot.occupied ? FurnitureName(slot, filter) : std::string("Empty slot");
	return slot.key + " - " + item;
}

inline std::string FurnitureSummary(const RobRunWorld::BuildingInfo& building, const LootFilterConfig& filter)
{
	std::map<std::string, int> counts;
	for (const auto& slot : building.furniture) {
		if (slot.occupied)
			++counts[FurnitureName(slot, filter)];
		else if (slot.occupancyAvailable && !slot.occupied)
			++counts["empty"];
	}
	std::string result;
	for (const auto& [name, count] : counts) {
		if (!result.empty()) result += "  /  ";
		result += std::to_string(count) + "x " + name;
	}
	return result;
}

inline std::vector<std::string> GarageLines(const RobRunWorld::BuildingInfo& building,
	const LootFilterConfig& filter)
{
	using RobRunWorld::GarageSlotState;
	if (!building.carGarage) return {};
	const auto& garage = *building.carGarage;
	if (!garage.slotsAvailable) return { "Car garage - Status unavailable" };
	if (garage.slots.empty()) return { "Car garage - Empty" };

	std::vector<std::string> lines;
	lines.reserve(garage.slots.size());
	for (const auto& slot : garage.slots) {
		const char* status = "Status unavailable";
		switch (slot.state) {
		case GarageSlotState::Empty: status = "Empty"; break;
		case GarageSlotState::Parked: status = "Parked in garage"; break;
		case GarageSlotState::Spawned: status = "Spawned"; break;
		case GarageSlotState::Unavailable: break;
		}
		auto line = "Garage slot " + std::to_string(slot.number) + " - " + status;
		if (!slot.carId.empty()) {
			const auto* item = filter.FindItemForEntity(RobRunWorld::Kind::Car, slot.carId);
			const bool exact = item && (slot.carId == item->id || slot.carId == item->labelMatch);
			line += " (" + std::string(exact ? item->displayName : slot.carId.c_str()) + ")";
		}
		lines.push_back(std::move(line));
	}
	return lines;
}

inline std::string CounterSummary(const RobRunWorld::MoneyTableInfo& table)
{
	if (table.counters.empty()) return table.countersAvailable ? "No banknote counters" : "Counters unavailable";
	std::string result = "Banknote counters  ";
	for (auto it = table.counters.begin(); it != table.counters.end();) {
		const auto end = std::find_if(it, table.counters.end(), [&](const auto& id) { return id != *it; });
		const auto version = it->find_last_of('_');
		if (it != table.counters.begin()) result += " / ";
		result += std::to_string(end - it) + "x ";
		result += version == std::string::npos ? *it : "v" + it->substr(version + 1);
		it = end;
	}
	if (!table.countersAvailable) result += " / some unavailable";
	return result;
}

inline std::uint64_t MoneyStatusValidUntil(const RobRunWorld::MoneyTableInfo& table)
{
	constexpr std::uint64_t freshnessMs = 3000;
	return table.activityAvailable && table.timerObservedAtMs ? table.timerObservedAtMs + freshnessMs : 0;
}

inline std::string MoneyStatus(const RobRunWorld::MoneyTableInfo& table, std::uint64_t now)
{
	if (now >= MoneyStatusValidUntil(table)) return "ETA unavailable";
	if (table.dirty == 0) return "No dirty cash";
	if (!table.active) return "Paused";
	const auto duration = Duration(table.readyAtMs, now);
	return duration.empty() ? "ETA unavailable" : "ETA " + duration;
}

inline std::string MoneyAmounts(const RobRunWorld::MoneyTableInfo& table)
{
	const auto amount = [](int value) { return value < 0 ? std::string("unavailable") : "$" + FormatCash(value); };
	return "Clean " + amount(table.clean) + "  /  Dirty " + amount(table.dirty);
}

inline std::string WorkbenchProgress(const RobRunWorld::WorkbenchInfo& bench, std::uint64_t now)
{
	const auto duration = Duration(bench.readyAtMs, now);
	return duration.empty() ? std::string{} : "Next output in " + duration;
}

inline ItemLine PlantLine(const RobRunWorld::PlantProgress& plant, const LootFilterConfig& filter,
	bool showLevel = false)
{
	std::string label = plant.slot >= 0 ? "Slot " + std::to_string(plant.slot + 1) + " - " : std::string{};
	label += CargoName(plant.id, filter);
	if (showLevel) AppendCargoLevel(label, plant.id);
	auto line = WithRarity(std::move(label), plant.rarity);
	line.text += plant.ready ? " - Ready" : " - Growing";
	if (!plant.ready && plant.points >= 0 && plant.target > 0)
		line.text += " " + std::to_string(100LL * plant.points / plant.target) + "%";
	return line;
}

inline std::string LastSeenLabel(const RobRunWorld::PlotInfo& plot, std::uint64_t now)
{
	if (!plot.lastSeen) return {};
	const auto age = now > plot.observedAtMs ? (now - plot.observedAtMs) / 1000 : 0;
	if (age < 60) return "Last seen " + std::to_string(age) + "s ago";
	if (age < 3600) return "Last seen " + std::to_string(age / 60) + "m ago";
	return "Last seen " + std::to_string(age / 3600) + "h ago";
}

inline std::string OwnerLabel(const RobRunWorld::PlotInfo& plot, const std::vector<RobRunReader::EntityData>& players)
{
	if (!plot.ownerPublicId) return "Owner status unavailable";
	if (*plot.ownerPublicId == 0) return "No owner";
	if (!plot.ownerName.empty()) return plot.ownerName;
	for (const auto& player : players)
		if (player.publicId == *plot.ownerPublicId && !player.nicknameUtf8.empty())
			return player.nicknameUtf8;
	return "Occupied (owner name unavailable)";
}

inline std::string BuildingLine(const RobRunWorld::BuildingInfo& b)
{
	if (b.name.empty()) return {};
	std::string line = b.name;
	if (b.hasDefense && b.isRaided) line += "  RAIDED";
	if (b.doorCount > 0)
		line += "  doors:" + std::to_string(b.doorsOpen) + "/" + std::to_string(b.doorCount);
	return line;
}

struct DefenseSummary {
	bool raided = false;
	bool raidLocked = false;
	int doorCount = 0;
	int doorsOpen = 0;
};

inline DefenseSummary SummarizeDefense(const RobRunWorld::PlotInfo& plot)
{
	DefenseSummary summary;
	summary.raidLocked = plot.mainBuilding.hasDefense && plot.mainBuilding.raidLockTs > 0;
	const auto accumulate = [&](const RobRunWorld::BuildingInfo& building) {
		if (building.hasDefense) summary.raided |= building.isRaided;
		summary.doorCount += building.doorCount;
		summary.doorsOpen += building.doorsOpen;
	};
	accumulate(plot.mainBuilding);
	accumulate(plot.compoundWall);
	for (const auto& building : plot.outbuildings) accumulate(building);
	return summary;
}

} // namespace HouseInfo
