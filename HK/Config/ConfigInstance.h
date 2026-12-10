#pragma once
#include "Pch.h"
#include "PlayerConfig.h"
#include "OverlayConfig.h"
#include "WorldConfig.h"
#include "AimConfig.h"
#include "RadarConfig.h"
#include "LootFilterConfig.h"
#include "SkinConfig.h"
#include <cassert>
#include <shared_mutex>

class ConfigInstances
{
public:
	mutable std::shared_mutex ConfigMutex;

	PlayerConfig Player = PlayerConfig(LIT("Player"));
	OverlayConfig Overlay = OverlayConfig(LIT("Overlay"));
	WorldConfig World = WorldConfig(LIT("World"));
	AimConfig Aim = AimConfig(LIT("Aim"));
	RadarConfig Radar = RadarConfig(LIT("Radar"));
	LootFilterConfig LootFilter = LootFilterConfig(LIT("LootFilter"));
	SkinConfig Skin = SkinConfig(LIT("Skin"));

	static_assert(
		std::string_view("Player") != std::string_view("Overlay") &&
		std::string_view("Player") != std::string_view("World") &&
		std::string_view("Player") != std::string_view("Aim") &&
		std::string_view("Player") != std::string_view("Radar") &&
		std::string_view("Player") != std::string_view("LootFilter") &&
		std::string_view("Overlay") != std::string_view("World") &&
		std::string_view("Overlay") != std::string_view("Aim") &&
		std::string_view("Overlay") != std::string_view("Radar") &&
		std::string_view("Overlay") != std::string_view("LootFilter") &&
		std::string_view("World") != std::string_view("Aim") &&
		std::string_view("World") != std::string_view("Radar") &&
		std::string_view("World") != std::string_view("LootFilter") &&
		std::string_view("Aim") != std::string_view("Radar") &&
		std::string_view("Aim") != std::string_view("LootFilter") &&
		std::string_view("Aim") != std::string_view("Skin") &&
		std::string_view("Radar") != std::string_view("LootFilter") &&
		std::string_view("Radar") != std::string_view("Skin") &&
		std::string_view("LootFilter") != std::string_view("Skin"),
		"Config section names must be unique — merge_patch silently overwrites on collision");

	void DisableAllMemWriteFeatures()
	{
		Aim.MemoryWrite = false;
		Aim.NoRecoil = false;
		Aim.NoSpread = false;
		Aim.DynamicRecoilCompensation = false;
		Aim.HideCrosshair = false;
		Overlay.CustomCameraDistance = false;
		Overlay.FovChanger = false;
		World.InstantLoot = false;
		World.InstantUnlock = false;
		Skin.Enabled = false;
	}

	std::string SerializeToJsonString(int indent = 2);
	void DeserializeFromJsonString(const std::string& text);
};
inline ConfigInstances ConfigInstance;
