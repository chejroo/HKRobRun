#pragma once
#include "pch.h"
#include "../Input/Hotkey.h"
#include <algorithm>
#include <cctype>
#include <mutex>
#include <set>
class PlayerConfig
{
	std::string ConfigName;

public:
	PlayerConfig(const std::string& name)
	{
		ConfigName = name;
	}
	const std::string& GetConfigName() const { return ConfigName; }

	bool EspEnabled = true;
	bool ShowPlayerName = true;
	bool ShowClanTag = true;
	bool ShowOffscreenDistance = true;
	bool ShowVisibilityTags = true;
	bool ShowAimingTag = true;
	bool ShowKnockedDownTag = true;
	bool ShowKnockedOutTag = true;
	bool ShowSurrenderedTag = true;
	bool ShowHandcuffedTag = true;
	bool ShowInVehicleTag = true;
	bool ShowCrouchingTag = true;
	bool ShowSprintingTag = true;

	bool BoxEsp = true;
	bool Distance = true;
	int MaxDistance = 1000;
	bool PrimaryWeapon = true;
	bool SecondaryWeapon = true;
	D2D1::ColorF TextColour = Colour(255, 255, 255);
	int FontSize = 11;
	// Camera occlusion pass over the city colliders: each bone is ray-cast
	// from the camera, so only geometry blocks it. Without the BVH the reader
	// falls back to the animator/cull state (see the menu note).
	bool VisCheck = false;
	D2D1::ColorF VisibleColour = Colour(255, 50, 50);  // unoccluded from camera
	D2D1::ColorF HiddenColour = Colour(255, 255, 255); // occluded / culled
	bool WallCheck = false;
	std::string BvhPath = "city_colliders.bvh";
	bool ShowBvh = false;
	int BvhDrawDist = 100;
	int IgnoreBvhSurfaceBinding = VK_F7;
	// Project the ESP with the Unity render camera instead of the managed
	// BattleCameraModel block. When enabled, this uses the hardware-synchronized
	// native matrices to eliminate mouse-turn projection jitter.
	bool NativeEspCamera = true;
	bool WeaponEsp = true;
	bool LookingAtYou = true;
	bool LookingAlert = true;
	bool ShowRole = true;
	// Colour the role tag per role instead of using RoleColour.
	bool ExpRoleColors = true;
	// Compact overlay with coin/crypto balances and bag value, fed by the
	// inventory worker.
	bool ExpMoneyHud = true;
	bool ShowLootyBayElapsed = true;
	bool ShowLootyBayRemaining = true;
	bool ShowFiring = true;
	bool ShowReloading = true;
	bool ShowArmor = true;
	bool ShowArmorValue = true;
	bool ShowStamina = true;
	bool SpectatorAlert = true;
	bool WeaponSprite = true;
	bool HideTeammates = false;
	bool TeammateBox = true;
	D2D1::ColorF TeammateBoxColour = Colour(0, 255, 80);
	bool TeammateSkeleton = true;
	D2D1::ColorF TeammateSkeletonColour = Colour(0, 255, 80);
	D2D1::ColorF TeammateColour = Colour(0, 255, 80);

	// Manually marked teammates (persisted by publicId and/or nickname; entityId
	// fallback for players whose publicId has not resolved yet).
	// Always access through the thread-safe helpers below.
	std::set<std::uint64_t> ManualTeammates;
	std::set<std::int32_t> ManualTeammateEntities;
	std::vector<std::string> ManualTeammateNames;

	static std::mutex& TeamMutex()
	{
		static std::mutex m;
		return m;
	}

	static std::string NormalizeTeamName(const std::string& s)
	{
		size_t start = 0;
		while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
		size_t end = s.size();
		while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
		std::string out;
		out.reserve(end - start);
		for (size_t i = start; i < end; ++i)
			out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(s[i]))));
		return out;
	}

	bool IsManualTeammate(std::int32_t entityId, std::uint64_t publicId, const std::string& nicknameUtf8 = {}) const
	{
		std::lock_guard<std::mutex> lock(TeamMutex());
		if (publicId != 0 && ManualTeammates.count(publicId) > 0)
			return true;
		if (entityId > 0 && ManualTeammateEntities.count(entityId) > 0)
			return true;
		if (!nicknameUtf8.empty() && !ManualTeammateNames.empty()) {
			const std::string norm = NormalizeTeamName(nicknameUtf8);
			if (!norm.empty()) {
				for (const auto& entry : ManualTeammateNames) {
					if (NormalizeTeamName(entry) == norm)
						return true;
				}
			}
		}
		return false;
	}

	void SetManualTeammate(std::int32_t entityId, std::uint64_t publicId, bool marked)
	{
		std::lock_guard<std::mutex> lock(TeamMutex());
		if (marked) {
			if (publicId != 0) ManualTeammates.insert(publicId);
			else if (entityId > 0) ManualTeammateEntities.insert(entityId);
		} else {
			if (publicId != 0) ManualTeammates.erase(publicId);
			if (entityId > 0) ManualTeammateEntities.erase(entityId);
		}
	}

	bool AddManualTeammateName(const std::string& rawName)
	{
		const std::string norm = NormalizeTeamName(rawName);
		if (norm.empty()) return false;
		// Preserve trimmed display text
		size_t start = 0;
		while (start < rawName.size() && std::isspace(static_cast<unsigned char>(rawName[start]))) ++start;
		size_t end = rawName.size();
		while (end > start && std::isspace(static_cast<unsigned char>(rawName[end - 1]))) --end;
		const std::string trimmed = rawName.substr(start, end - start);

		std::lock_guard<std::mutex> lock(TeamMutex());
		for (const auto& entry : ManualTeammateNames) {
			if (NormalizeTeamName(entry) == norm)
				return false;
		}
		ManualTeammateNames.push_back(trimmed);
		return true;
	}

	void RemoveManualTeammateName(const std::string& rawName)
	{
		const std::string norm = NormalizeTeamName(rawName);
		std::lock_guard<std::mutex> lock(TeamMutex());
		ManualTeammateNames.erase(
			std::remove_if(ManualTeammateNames.begin(), ManualTeammateNames.end(),
				[&](const std::string& e) { return NormalizeTeamName(e) == norm; }),
			ManualTeammateNames.end());
	}

	std::vector<std::string> GetManualTeammateNames() const
	{
		std::lock_guard<std::mutex> lock(TeamMutex());
		return ManualTeammateNames;
	}

	void ClearManualTeammates()
	{
		std::lock_guard<std::mutex> lock(TeamMutex());
		ManualTeammates.clear();
		ManualTeammateEntities.clear();
		ManualTeammateNames.clear();
	}

	int ManualTeammateCount() const
	{
		std::lock_guard<std::mutex> lock(TeamMutex());
		return static_cast<int>(ManualTeammates.size() + ManualTeammateEntities.size() + ManualTeammateNames.size());
	}

	float HiddenAlpha = 0.35f;
	float VisMaxDistance = 150.0f;
	int VisRayCount = 8;
	bool CarCabinSolid = false;
	bool StatusRing = true;

	bool NameByRole = true;
	bool EspByRole = false;
	D2D1::ColorF CriminalColour = Colour(255, 85, 85);
	D2D1::ColorF PoliceColour = Colour(80, 175, 255);
	D2D1::ColorF CivilianColour = Colour(100, 235, 130);
	D2D1::ColorF HubberColour = Colour(150, 175, 225);
	D2D1::ColorF NameColour = Colour(255, 255, 255);
	D2D1::ColorF DistanceColour = Colour(200, 200, 200);
	D2D1::ColorF WeaponColour = Colour(255, 200, 50);
	D2D1::ColorF RoleColour = Colour(50, 200, 255);
	D2D1::ColorF LookingColour = Colour(255, 50, 50);
	D2D1::ColorF StateColour = Colour(255, 180, 0);
	D2D1::ColorF BoxColour = Colour(255, 255, 255);
	D2D1::ColorF FiringColour = Colour(255, 80, 80);
	D2D1::ColorF ReloadColour = Colour(255, 200, 50);
	D2D1::ColorF ArmorColour = Colour(100, 180, 255);
	D2D1::ColorF StaminaColour = Colour(60, 220, 100);
	D2D1::ColorF StatusRingColour = Colour(0, 255, 128);

	// Worker-side pose smoothing. The reader blends every new pose sample into
	// the previous one before publishing, so the overlay draws the smoothed
	// points directly. PoseSmoothAlpha is the weight of the new sample: 1 keeps
	// the pose raw, lower values damp jitter from partial or stale reads.
	bool PoseSmoothing = true;
	float PoseSmoothAlpha = 0.4f;

	// Character 3D Capsule Chams (100% read-only DMA overlay silhouette)
	bool Chams = false;
	D2D1::ColorF ChamsColour = Colour(140, 90, 255);
	float ChamsAlpha = 0.45f;
	bool ChamsVisCheck = true;
	D2D1::ColorF ChamsVisibleColour = Colour(255, 65, 65);
	D2D1::ColorF ChamsHiddenColour = Colour(120, 80, 255);
	bool ChamsOutline = false;
	D2D1::ColorF ChamsOutlineColour = Colour(200, 180, 255);
	float ChamsScale = 1.0f;
	bool Skeleton = true;
	bool SkeletonBoneVisCheck = true;
	float SkeletonThickness = 2.0f;
	bool HeadCircle = true;

	// Target Tracers / Snaplines
	bool Snaplines = false;
	int SnaplineOrigin = 0; // 0 = Bottom Center, 1 = Screen Center, 2 = Top Center
	D2D1::ColorF SnaplineColour = Colour(255, 255, 255);

	static constexpr int MinAimLineLength = 1;
	static constexpr int MaxAimLineLength = 25;
	static constexpr int DefaultAimLineLength = 5;
	bool AimLines = false;
	bool AimLinesCriminals = true;
	bool AimLinesPolice = true;
	bool AimLinesCivilians = true;
	int AimLineLength = DefaultAimLineLength;

	// Off-Screen Directional Indicator Arrows
	bool OffscreenArrows = false;
	float OffscreenRadius = 350.f;
	D2D1::ColorF OffscreenColour = Colour(255, 70, 70);

	// Head Hitbox Dot
	bool HeadDot = false;
	float HeadDotRadius = 3.5f;
	D2D1::ColorF HeadDotColour = Colour(255, 50, 50);
};

