#pragma once
#include "pch.h"

class RadarConfig
{
	std::string ConfigName;

public:
	RadarConfig(const std::string& name)
	{
		ConfigName = name;
	}
	const std::string& GetConfigName() const { return ConfigName; }

	bool Enabled = true;
	float Size = 300.f;
	float Zoom = 1.f;
	float Opacity = 0.5f;
	bool ShowPlayers = true;
	bool ShowVehicles = false;
	bool ShowLoot = false;
	bool ShowContainers = true;
	bool ShowDroppedBags = true;
	bool ShowValuables = true;
	// Bush Mode: growable / harvestable bushes get their own radar layer - a
	// dedicated colour, a "Mature Bush" tag for ready plants and a draw path
	// that ignores the container/loot toggles and the per-item filter, so a
	// collecting run can plan a route over them.
	bool BushMode = false;
	int MinLootValue = 0;
	bool ShowLootNames = true;
	bool ShowFilteredLootNames = true;
	bool ShowPlayerNames = true;
	bool ShowPlayerDistances = true;
	bool RotateWithCamera = false;
	bool ShowMap = true;

	// Pop-out standalone OS window
	bool PopoutWindow = true;
	int PopoutX = 80;
	int PopoutY = 80;
	int PopoutW = 650;
	int PopoutH = 650;

	// Web Radar (Localhost browser popout)
	bool WebRadarEnabled = true;
	int WebRadarPort = 8888;
	bool WebRadarAllowLan = false; // TASK 6: bind 0.0.0.0 instead of 127.0.0.1 (password forced)
	bool AutoMapSelect = true;
	bool WebRadarRotateWithPlayer = false;
	bool WebRadarFollowPlayer = true;

	float WorldMinX = -1232.33f;
	float WorldMaxX = 1131.41f;
	float WorldMinZ = -460.78f;
	float WorldMaxZ = 914.29f;

	std::string SelectedMap = "shooter_city.png";

	// In-game minimap & fullscreen ('M') map overlay
	bool InGameMinimap = true;
	bool InGameFullMap = true;
	bool Hide3DEspOnFullMap = true;
	bool InGameMapPlayers = true;
	bool InGameMapVehicles = true;
	bool ShowInGameMapPlayerHeading = true;
	bool InGameMapPlayerNames = false;
	bool InGameMapDroppedBags = false;
	bool InGameMapValuables = false;
	bool InGameMapCargo = false;
	int InGameMapMinRarity = 3;      // 0=All, 1=Uncommon+, 2=Rare+, 3=Epic+, 4=Legendary+, 5=Mythical
	int InGameMapCargoMinRarity = 1; // 0=All, 1=Uncommon+, 2=Rare+, 3=Epic+, 4=Legendary+, 5=Mythical
	float InGameMapScale = 1.0f;

	// Live role counters (Police / Civilian / Criminal)
	bool RoleCounters = true;
	bool RoleCountersOnFullMap = true;
	bool RoleCountersOnMinimap = false;
	bool RoleCountersOnWebRadar = true;
	int RoleCounterScope = 0; // 0 = Full Map, 1 = In 300m Radius
	D2D1::ColorF RoleCounterPoliceColour = Colour(74, 144, 226);     // #4A90E2
	D2D1::ColorF RoleCounterCivilianColour = Colour(216, 216, 216); // #D8D8D8
	D2D1::ColorF RoleCounterCriminalColour = Colour(224, 74, 74);   // #E04A4A

	// Map marker colors (In-Game Map & Web Radar)
	D2D1::ColorF MapCriminalColour = Colour(255, 68, 68);
	D2D1::ColorF MapPoliceColour = Colour(55, 145, 255);
	D2D1::ColorF MapCivilianColour = Colour(175, 182, 192);
	D2D1::ColorF MapPoliceCarColour = Colour(55, 145, 255);
};
