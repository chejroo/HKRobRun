#pragma once
#include "pch.h"
#include "../Input/Hotkey.h"

class WorldConfig
{
	std::string ConfigName;

public:
	WorldConfig(const std::string& name)
	{
		ConfigName = name;
	}
	const std::string& GetConfigName() const { return ConfigName; }

	bool Enabled = true;
	bool Containers = true;
	bool Loot = true;
	bool Vehicles = true;
	bool Grenades = true;
	bool GrenadePrediction = false;
	bool LegacyContainers = true;
	bool LegacyLoot = true;
	bool LegacyCargo = true;
	bool LegacyValuables = true;
	bool ShowEmpty = true;
	bool ShowDistance = true;
	int MaxDistance = 600;
	int FontSize = 10;
	int MinValueFilter = 0;

	bool InstantLoot = false;
	int InstantLootBinding = Hotkey::Off;  // TASK 1: manual trigger for instant loot
	bool InstantUnlock = false;
	bool UnrevealedLootLabels = false;
	bool GoldKeyDoors = false;
	bool PurpleKeyDoors = false;

	// Per-collection toggles for the new metadata dump. The group flags above
	// stay as master switches: turning "Containers" off hides every container
	// subtype regardless of the individual checkbox.
	bool LootNodes = true;
	bool SafeDoors = true;
	bool StorageBoxes = true;
	bool Shelvings = true;
	bool CollectionTables = true;
	bool PlotContainers = true;
	bool DroppedBags = true;
	bool VehicleLoots = true;
	bool Cargos = true;
	bool CargoBushes = true;
	bool CargoCrystals = true;
	bool CargoDrugs = true;
	bool CargoCash = true;
	bool CargoExchange = true;
	bool CargoBoxes = true;
	bool CargoGoods = true;
	bool PlotLoots = true;
	bool FurnitureLoots = true;
	bool BuildingLoots = true;
	bool CashLootNodes = true;
	bool SettlementCash = true;
	bool MoneyWorkbenches = true;
	bool SecurityAlarms = true;
	bool FirstAidCabinets = true;
	bool CryptoWorkbenches = true;
	bool VehicleTrunks = true;
	bool DrugWorkbenches = true;
	bool Weed = true;
	bool DefenseBlocks = true;
	bool HouseEsp = true;
	bool HouseAutoExport = false;
	bool ShowWorkbenchLabels = true;
	bool ShowWorkbenchContents = true;
	bool ShowGrowRoomPlantLevels = false;
	bool ShowShelfContents3D = false;
	int HouseMaxDistance = 300;

	D2D1::ColorF ContainerColour = Colour(255, 190, 80);
	D2D1::ColorF LootColour = Colour(120, 255, 140);
	D2D1::ColorF VehicleColour = Colour(120, 190, 255);
	D2D1::ColorF GrenadeColour = Colour(255, 90, 90);
	D2D1::ColorF ValuableColour = Colour(255, 215, 0);
	D2D1::ColorF LootNodeColour = Colour(255, 190, 80);
	D2D1::ColorF SafeDoorColour = Colour(255, 215, 0);
	D2D1::ColorF StorageBoxColour = Colour(255, 170, 60);
	D2D1::ColorF ShelvingColour = Colour(255, 150, 90);
	D2D1::ColorF CollectionTableColour = Colour(255, 200, 120);
	D2D1::ColorF PlotContainerColour = Colour(255, 160, 60);

	D2D1::ColorF DroppedBagColour = Colour(120, 255, 140);
	D2D1::ColorF VehicleLootColour = Colour(120, 255, 140);
	D2D1::ColorF CargoColour = Colour(255, 230, 120);
	D2D1::ColorF CargoBushColour = Colour(100, 200, 80);
	D2D1::ColorF CargoCrystalColour = Colour(160, 120, 255);
	D2D1::ColorF CargoDrugColour = Colour(255, 100, 160);
	D2D1::ColorF CargoCashColour = Colour(255, 215, 0);
	D2D1::ColorF CargoExchangeColour = Colour(80, 200, 220);
	D2D1::ColorF CargoBoxColour = Colour(200, 160, 100);
	D2D1::ColorF CargoGoodsColour = Colour(180, 220, 140);
	D2D1::ColorF PlotLootColour = Colour(120, 255, 140);
	D2D1::ColorF FurnitureLootColour = Colour(160, 255, 180);
	D2D1::ColorF BuildingLootColour = Colour(160, 255, 180);

	D2D1::ColorF CashLootNodeColour = Colour(255, 215, 0);
	D2D1::ColorF SettlementCashColour = Colour(255, 225, 80);
	D2D1::ColorF MoneyWorkbenchColour = Colour(255, 200, 0);
	D2D1::ColorF SecurityAlarmColour = Colour(255, 75, 75);
	D2D1::ColorF FirstAidColour = Colour(100, 220, 255);
	D2D1::ColorF CryptoWorkbenchColour = Colour(255, 170, 0);
	D2D1::ColorF VehicleTrunkColour = Colour(140, 180, 255);
	D2D1::ColorF DrugWorkbenchColour = Colour(0, 220, 100);
	D2D1::ColorF DefenseBlockColour = Colour(255, 80, 80);
};
