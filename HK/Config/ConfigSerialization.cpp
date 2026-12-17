#include "pch.h"
#include "json.hpp"
using json = nlohmann::json;

#include "ConfigInstance.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <shared_mutex>

namespace {

void WriteColour(json& section, const std::string& name, const D2D1::ColorF& colour)
{
	section[name][LIT("r")] = colour.r;
	section[name][LIT("g")] = colour.g;
	section[name][LIT("b")] = colour.b;
	section[name][LIT("a")] = colour.a;
}

void ReadColourStrict(const json& root, const std::string& configName, const std::string& name, D2D1::ColorF& colour)
{
	if (root.contains(configName) && root[configName].contains(name)) {
		const auto& c = root[configName][name];
		colour.r = c.value(LIT("r"), colour.r);
		colour.g = c.value(LIT("g"), colour.g);
		colour.b = c.value(LIT("b"), colour.b);
		colour.a = c.value(LIT("a"), colour.a);
	}
}

void ReadBool(const json& root, const std::string& configName, const std::string& name, bool& value)
{
	if (root.contains(configName) && root[configName].contains(name))
		value = root[configName].value(name, value);
}

// ---------------------------------------------------------------------------
// WindowPlacement & CrosshairConfig
// ---------------------------------------------------------------------------

json SerializeWindowPlacement(const WindowPlacement& w)
{
	json j;
	j[LIT("Saved")] = w.Saved;
	j[LIT("X")] = w.X;
	j[LIT("Y")] = w.Y;
	j[LIT("Width")] = w.Width;
	j[LIT("Height")] = w.Height;
	return j;
}

void DeserializeWindowPlacement(WindowPlacement& w, const json& j)
{
	if (!j.is_object())
		return;
	if (j.contains(LIT("Saved"))) w.Saved = j[LIT("Saved")];
	if (j.contains(LIT("X"))) w.X = j[LIT("X")];
	if (j.contains(LIT("Y"))) w.Y = j[LIT("Y")];
	if (j.contains(LIT("Width"))) w.Width = j[LIT("Width")];
	if (j.contains(LIT("Height"))) w.Height = j[LIT("Height")];
}

json SerializeCrosshair(const CrosshairConfig& c)
{
	return {
		{ LIT("Enabled"), c.Enabled },
		{ LIT("Shape"), c.Shape },
		{ LIT("Size"), c.Size },
		{ LIT("Thickness"), c.Thickness },
		{ LIT("Gap"), c.Gap },
		{ LIT("CenterDot"), c.CenterDot },
		{ LIT("CenterDotSize"), c.CenterDotSize },
		{ LIT("Outline"), c.Outline },
		{ LIT("Colour"), {
			{ LIT("r"), c.Colour.r }, { LIT("g"), c.Colour.g },
			{ LIT("b"), c.Colour.b }, { LIT("a"), c.Colour.a }
		} }
	};
}

void DeserializeCrosshair(CrosshairConfig& c, const json& settings)
{
	c = {};
	if (!settings.is_object())
		return;

	auto readBool = [](const json& object, const char* key, bool fallback) {
		const auto item = object.find(key);
		return item != object.end() && item->is_boolean() ? item->get<bool>() : fallback;
	};
	auto readNumber = [](const json& object, const char* key, double fallback, double minimum, double maximum) {
		const auto item = object.find(key);
		if (item == object.end() || !item->is_number())
			return fallback;
		const double value = item->get<double>();
		return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
	};

	c.Enabled = readBool(settings, LIT("Enabled"), c.Enabled);
	const auto shape = settings.find(LIT("Shape"));
	if (shape != settings.end() && shape->is_number_integer()) {
		const auto value = shape->get<std::uint64_t>();
		if (value <= CrosshairConfig::Circle)
			c.Shape = static_cast<int>(value);
	}
	c.Size = static_cast<int>(readNumber(settings, LIT("Size"), c.Size, CrosshairConfig::MinSize, CrosshairConfig::MaxSize));
	c.Thickness = static_cast<int>(readNumber(settings, LIT("Thickness"), c.Thickness, CrosshairConfig::MinThickness, CrosshairConfig::MaxThickness));
	c.Gap = static_cast<int>(readNumber(settings, LIT("Gap"), c.Gap, 0, CrosshairConfig::MaxGap));
	c.CenterDot = readBool(settings, LIT("CenterDot"), c.CenterDot);
	c.CenterDotSize = static_cast<int>(readNumber(settings, LIT("CenterDotSize"), c.CenterDotSize, CrosshairConfig::MinDotSize, CrosshairConfig::MaxDotSize));
	c.Outline = readBool(settings, LIT("Outline"), c.Outline);
	const auto colour = settings.find(LIT("Colour"));
	if (colour != settings.end() && colour->is_object()) {
		c.Colour.r = static_cast<float>(readNumber(*colour, LIT("r"), c.Colour.r, 0, 1));
		c.Colour.g = static_cast<float>(readNumber(*colour, LIT("g"), c.Colour.g, 0, 1));
		c.Colour.b = static_cast<float>(readNumber(*colour, LIT("b"), c.Colour.b, 0, 1));
		c.Colour.a = static_cast<float>(readNumber(*colour, LIT("a"), c.Colour.a, 0, 1));
	}
}

// ---------------------------------------------------------------------------
// WeaponProfile
// ---------------------------------------------------------------------------

json SerializeWeaponProfile(const WeaponProfile& p)
{
	json j;
	j[LIT("Enabled")] = p.Enabled;
	j[LIT("TargetBone")] = p.TargetBone;
	j[LIT("FovOverride")] = p.FovOverride;
	j[LIT("SmoothnessOverride")] = p.SmoothnessOverride;
	j[LIT("SmoothAlgorithmOverride")] = p.SmoothAlgorithmOverride;
	j[LIT("TriggerBindingOverride")] = p.TriggerBindingOverride;
	j[LIT("TriggerEnabled")] = p.TriggerEnabled;
	j[LIT("TriggerMinDelayMs")] = p.TriggerMinDelayMs;
	j[LIT("TriggerMaxDelayMs")] = p.TriggerMaxDelayMs;
	j[LIT("TriggerHitboxScale")] = p.TriggerHitboxScale;
	j[LIT("TriggerMaxDistance")] = p.TriggerMaxDistance;
	return j;
}

void DeserializeWeaponProfile(WeaponProfile& p, const json& j)
{
	if (!j.is_object()) return;
	p.Enabled = j.value(LIT("Enabled"), p.Enabled);
	p.TargetBone = j.value(LIT("TargetBone"), p.TargetBone);
	p.FovOverride = j.value(LIT("FovOverride"), p.FovOverride);
	p.SmoothnessOverride = j.value(LIT("SmoothnessOverride"), p.SmoothnessOverride);
	p.SmoothAlgorithmOverride = j.value(LIT("SmoothAlgorithmOverride"), p.SmoothAlgorithmOverride);
	p.TriggerBindingOverride = Hotkey::Read(j, LIT("TriggerBindingOverride"), LIT("TriggerKeyOverride"),
		Hotkey::LegacyAim, Hotkey::Inherit, Hotkey::AimInputs | Hotkey::AllowAlways | Hotkey::AllowInherit);
	p.TriggerEnabled = j.value(LIT("TriggerEnabled"), p.TriggerEnabled);
	p.TriggerMinDelayMs = j.value(LIT("TriggerMinDelayMs"), p.TriggerMinDelayMs);
	p.TriggerMaxDelayMs = j.value(LIT("TriggerMaxDelayMs"), p.TriggerMaxDelayMs);
	p.TriggerHitboxScale = j.value(LIT("TriggerHitboxScale"), p.TriggerHitboxScale);
	p.TriggerMaxDistance = j.value(LIT("TriggerMaxDistance"), p.TriggerMaxDistance);
}

// ---------------------------------------------------------------------------
// PlayerConfig
// ---------------------------------------------------------------------------

json SerializePlayer(const PlayerConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("EspEnabled")] = c.EspEnabled;
	s[LIT("ShowPlayerName")] = c.ShowPlayerName;
	s[LIT("ShowClanTag")] = c.ShowClanTag;
	s[LIT("ShowOffscreenDistance")] = c.ShowOffscreenDistance;
	s[LIT("ShowVisibilityTags")] = c.ShowVisibilityTags;
	s[LIT("ShowAimingTag")] = c.ShowAimingTag;
	s[LIT("ShowKnockedDownTag")] = c.ShowKnockedDownTag;
	s[LIT("ShowKnockedOutTag")] = c.ShowKnockedOutTag;
	s[LIT("ShowSurrenderedTag")] = c.ShowSurrenderedTag;
	s[LIT("ShowHandcuffedTag")] = c.ShowHandcuffedTag;
	s[LIT("ShowInVehicleTag")] = c.ShowInVehicleTag;
	s[LIT("ShowCrouchingTag")] = c.ShowCrouchingTag;
	s[LIT("ShowSprintingTag")] = c.ShowSprintingTag;
	s[LIT("BoxEsp")] = c.BoxEsp;
	s[LIT("Distance")] = c.Distance;
	s[LIT("MaxDistance")] = c.MaxDistance;
	s[LIT("FontSize")] = c.FontSize;
	s[LIT("PrimaryWeapon")] = c.PrimaryWeapon;
	s[LIT("SecondaryWeapon")] = c.SecondaryWeapon;
	WriteColour(s, LIT("TextColour"), c.TextColour);
	s[LIT("VisCheck")] = c.VisCheck;
	WriteColour(s, LIT("VisibleColour"), c.VisibleColour);
	WriteColour(s, LIT("HiddenColour"), c.HiddenColour);
	s[LIT("WallCheck")] = c.WallCheck;
	s[LIT("BvhPath")] = c.BvhPath;
	s[LIT("ShowBvh")] = c.ShowBvh;
	s[LIT("BvhDrawDist")] = c.BvhDrawDist;
	s[LIT("IgnoreBvhSurfaceBinding")] = c.IgnoreBvhSurfaceBinding;
	s[LIT("NativeEspCameraV2")] = c.NativeEspCamera;
	s[LIT("WeaponEsp")] = c.WeaponEsp;
	s[LIT("LookingAtYou")] = c.LookingAtYou;
	s[LIT("LookingAlert")] = c.LookingAlert;
	s[LIT("ShowRole")] = c.ShowRole;
	s[LIT("ExpRoleColors")] = c.ExpRoleColors;
	s[LIT("ExpMoneyHud")] = c.ExpMoneyHud;
	s[LIT("ShowLootyBayElapsed")] = c.ShowLootyBayElapsed;
	s[LIT("ShowLootyBayRemaining")] = c.ShowLootyBayRemaining;
	s[LIT("ShowFiring")] = c.ShowFiring;
	s[LIT("ShowReloading")] = c.ShowReloading;
	s[LIT("ShowArmor")] = c.ShowArmor;
	s[LIT("ShowArmorValue")] = c.ShowArmorValue;
	s[LIT("ShowStamina")] = c.ShowStamina;
	s[LIT("SpectatorAlert")] = c.SpectatorAlert;
	s[LIT("ShowWeaponSprite")] = c.WeaponSprite;
	s[LIT("NameByRole")] = c.NameByRole;
	s[LIT("EspByRole")] = c.EspByRole;
	WriteColour(s, LIT("CriminalColour"), c.CriminalColour);
	WriteColour(s, LIT("PoliceColour"), c.PoliceColour);
	WriteColour(s, LIT("CivilianColour"), c.CivilianColour);
	WriteColour(s, LIT("HubberColour"), c.HubberColour);
	WriteColour(s, LIT("NameColour"), c.NameColour);
	WriteColour(s, LIT("DistanceColour"), c.DistanceColour);
	WriteColour(s, LIT("WeaponColour"), c.WeaponColour);
	WriteColour(s, LIT("RoleColour"), c.RoleColour);
	WriteColour(s, LIT("LookingColour"), c.LookingColour);
	WriteColour(s, LIT("StateColour"), c.StateColour);
	WriteColour(s, LIT("BoxColour"), c.BoxColour);
	WriteColour(s, LIT("FiringColour"), c.FiringColour);
	WriteColour(s, LIT("ReloadColour"), c.ReloadColour);
	WriteColour(s, LIT("ArmorColour"), c.ArmorColour);
	WriteColour(s, LIT("StaminaColour"), c.StaminaColour);
	s[LIT("PoseSmoothing")] = c.PoseSmoothing;
	s[LIT("PoseSmoothAlpha")] = c.PoseSmoothAlpha;
	s[LIT("Chams")] = c.Chams;
	WriteColour(s, LIT("ChamsColour"), c.ChamsColour);
	s[LIT("ChamsAlpha")] = c.ChamsAlpha;
	s[LIT("ChamsVisCheck")] = c.ChamsVisCheck;
	WriteColour(s, LIT("ChamsVisibleColour"), c.ChamsVisibleColour);
	WriteColour(s, LIT("ChamsHiddenColour"), c.ChamsHiddenColour);
	s[LIT("ChamsOutline")] = c.ChamsOutline;
	WriteColour(s, LIT("ChamsOutlineColour"), c.ChamsOutlineColour);
	s[LIT("ChamsScale")] = c.ChamsScale;
	s[LIT("Skeleton")] = c.Skeleton;
	s[LIT("SkeletonThickness")] = c.SkeletonThickness;
	s[LIT("SkeletonBoneVisCheck")] = c.SkeletonBoneVisCheck;
	s[LIT("HeadCircle")] = c.HeadCircle;
	s[LIT("HiddenAlpha")] = c.HiddenAlpha;
	s[LIT("VisMaxDistance")] = c.VisMaxDistance;
	s[LIT("VisRayCount")] = c.VisRayCount;
	s[LIT("CarCabinSolid")] = c.CarCabinSolid;
	s[LIT("StatusRing")] = c.StatusRing;
	WriteColour(s, LIT("StatusRingColour"), c.StatusRingColour);
	s[LIT("Snaplines")] = c.Snaplines;
	s[LIT("SnaplineOrigin")] = c.SnaplineOrigin;
	WriteColour(s, LIT("SnaplineColour"), c.SnaplineColour);
	s[LIT("AimLines")] = c.AimLines;
	s[LIT("AimLinesCriminals")] = c.AimLinesCriminals;
	s[LIT("AimLinesPolice")] = c.AimLinesPolice;
	s[LIT("AimLinesCivilians")] = c.AimLinesCivilians;
	s[LIT("AimLineLength")] = c.AimLineLength;
	s[LIT("OffscreenArrows")] = c.OffscreenArrows;
	s[LIT("OffscreenRadius")] = c.OffscreenRadius;
	WriteColour(s, LIT("OffscreenColour"), c.OffscreenColour);
	s[LIT("HideTeammates")] = c.HideTeammates;
	s[LIT("TeammateBox")] = c.TeammateBox;
	WriteColour(s, LIT("TeammateBoxColour"), c.TeammateBoxColour);
	s[LIT("TeammateSkeleton")] = c.TeammateSkeleton;
	WriteColour(s, LIT("TeammateSkeletonColour"), c.TeammateSkeletonColour);
	WriteColour(s, LIT("TeammateColour"), c.TeammateColour);
	{
		std::lock_guard<std::mutex> lock(PlayerConfig::TeamMutex());
		json idArr = json::array();
		for (auto id : c.ManualTeammates) idArr.push_back(std::to_string(id));
		s[LIT("ManualTeammates")] = idArr;
		json nameArr = json::array();
		for (const auto& nm : c.ManualTeammateNames) nameArr.push_back(nm);
		s[LIT("ManualTeammateNames")] = nameArr;
	}
	s[LIT("HeadDot")] = c.HeadDot;
	s[LIT("HeadDotRadius")] = c.HeadDotRadius;
	WriteColour(s, LIT("HeadDotColour"), c.HeadDotColour);
	return j;
}

void DeserializePlayer(PlayerConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	const json empty = json::object();
	const auto& settings = j.contains(name) ? j[name] : empty;
	c.EspEnabled = settings.value(LIT("EspEnabled"), true);
	c.AimLines = settings.value(LIT("AimLines"), false);
	c.AimLinesCriminals = settings.value(LIT("AimLinesCriminals"), true);
	c.AimLinesPolice = settings.value(LIT("AimLinesPolice"), true);
	c.AimLinesCivilians = settings.value(LIT("AimLinesCivilians"), true);
	const auto aimLineLength = settings.find(LIT("AimLineLength"));
	c.AimLineLength = aimLineLength != settings.end() && aimLineLength->is_number()
		? static_cast<int>(std::clamp(aimLineLength->get<double>(),
			double(PlayerConfig::MinAimLineLength), double(PlayerConfig::MaxAimLineLength)))
		: PlayerConfig::DefaultAimLineLength;
	c.ShowPlayerName = settings.value(LIT("ShowPlayerName"), true);
	c.ShowClanTag = settings.value(LIT("ShowClanTag"), true);
	c.ShowOffscreenDistance = settings.value(LIT("ShowOffscreenDistance"), true);
	c.ShowVisibilityTags = settings.value(LIT("ShowVisibilityTags"), true);
	c.ShowAimingTag = settings.value(LIT("ShowAimingTag"), true);
	c.ShowKnockedDownTag = settings.value(LIT("ShowKnockedDownTag"), true);
	c.ShowKnockedOutTag = settings.value(LIT("ShowKnockedOutTag"), true);
	c.ShowSurrenderedTag = settings.value(LIT("ShowSurrenderedTag"), true);
	c.ShowHandcuffedTag = settings.value(LIT("ShowHandcuffedTag"), true);
	c.ShowInVehicleTag = settings.value(LIT("ShowInVehicleTag"), true);
	c.ShowCrouchingTag = settings.value(LIT("ShowCrouchingTag"), true);
	c.ShowSprintingTag = settings.value(LIT("ShowSprintingTag"), true);
	c.WeaponEsp = settings.value(LIT("WeaponEsp"), true);
	c.WeaponSprite = settings.value(LIT("ShowWeaponSprite"),
		c.WeaponEsp && settings.value(LIT("WeaponSprite"), true));
	if (!j.contains(name))
		return;
	const auto& s = j[name];
	c.BoxEsp = s.value(LIT("BoxEsp"), c.BoxEsp);
	c.Distance = s.value(LIT("Distance"), c.Distance);
	c.PrimaryWeapon = s.value(LIT("PrimaryWeapon"), c.PrimaryWeapon);
	c.SecondaryWeapon = s.value(LIT("SecondaryWeapon"), c.SecondaryWeapon);
	c.FontSize = s.value(LIT("FontSize"), c.FontSize);
	c.MaxDistance = s.value(LIT("MaxDistance"), c.MaxDistance);
	ReadColourStrict(j, name, LIT("TextColour"), c.TextColour);
	c.VisCheck = s.value(LIT("VisCheck"), c.VisCheck);
	ReadColourStrict(j, name, LIT("VisibleColour"), c.VisibleColour);
	ReadColourStrict(j, name, LIT("HiddenColour"), c.HiddenColour);
	c.WallCheck = s.value(LIT("WallCheck"), c.WallCheck);
	c.BvhPath = s.value(LIT("BvhPath"), c.BvhPath);
	c.ShowBvh = s.value(LIT("ShowBvh"), c.ShowBvh);
	c.BvhDrawDist = s.value(LIT("BvhDrawDist"), c.BvhDrawDist);
	c.IgnoreBvhSurfaceBinding = Hotkey::Read(s, LIT("IgnoreBvhSurfaceBinding"),
		LIT("IgnoreBvhSurfaceKey"), Hotkey::LegacyUtility, VK_F7, Hotkey::AllowOff);
	c.NativeEspCamera = s.value(LIT("NativeEspCameraV2"), c.NativeEspCamera);
	c.LookingAtYou = s.value(LIT("LookingAtYou"), c.LookingAtYou);
	c.LookingAlert = s.value(LIT("LookingAlert"), c.LookingAlert);
	c.ShowRole = s.value(LIT("ShowRole"), c.ShowRole);
	c.ExpRoleColors = s.value(LIT("ExpRoleColors"), c.ExpRoleColors);
	c.ExpMoneyHud = s.value(LIT("ExpMoneyHud"), c.ExpMoneyHud);
	c.ShowLootyBayElapsed = s.value(LIT("ShowLootyBayElapsed"), true);
	c.ShowLootyBayRemaining = s.value(LIT("ShowLootyBayRemaining"), true);
	c.ShowFiring = s.value(LIT("ShowFiring"), c.ShowFiring);
	c.ShowReloading = s.value(LIT("ShowReloading"), c.ShowReloading);
	c.ShowArmor = s.value(LIT("ShowArmor"), c.ShowArmor);
	c.ShowArmorValue = s.value(LIT("ShowArmorValue"), c.ShowArmorValue);
	c.ShowStamina = s.value(LIT("ShowStamina"), c.ShowStamina);
	c.SpectatorAlert = s.value(LIT("SpectatorAlert"), c.SpectatorAlert);
	c.NameByRole = s.value(LIT("NameByRole"), c.NameByRole);
	c.EspByRole = s.value(LIT("EspByRole"), false);
	ReadColourStrict(j, name, LIT("CriminalColour"), c.CriminalColour);
	ReadColourStrict(j, name, LIT("PoliceColour"), c.PoliceColour);
	ReadColourStrict(j, name, LIT("CivilianColour"), c.CivilianColour);
	ReadColourStrict(j, name, LIT("HubberColour"), c.HubberColour);
	ReadColourStrict(j, name, LIT("NameColour"), c.NameColour);
	ReadColourStrict(j, name, LIT("DistanceColour"), c.DistanceColour);
	ReadColourStrict(j, name, LIT("WeaponColour"), c.WeaponColour);
	ReadColourStrict(j, name, LIT("RoleColour"), c.RoleColour);
	ReadColourStrict(j, name, LIT("LookingColour"), c.LookingColour);
	ReadColourStrict(j, name, LIT("StateColour"), c.StateColour);
	ReadColourStrict(j, name, LIT("BoxColour"), c.BoxColour);
	ReadColourStrict(j, name, LIT("FiringColour"), c.FiringColour);
	ReadColourStrict(j, name, LIT("ReloadColour"), c.ReloadColour);
	ReadColourStrict(j, name, LIT("ArmorColour"), c.ArmorColour);
	ReadColourStrict(j, name, LIT("StaminaColour"), c.StaminaColour);
	c.PoseSmoothing = s.value(LIT("PoseSmoothing"), c.PoseSmoothing);
	c.PoseSmoothAlpha = s.value(LIT("PoseSmoothAlpha"), c.PoseSmoothAlpha);
	c.Chams = s.value(LIT("Chams"), c.Chams);
	ReadColourStrict(j, name, LIT("ChamsColour"), c.ChamsColour);
	c.ChamsAlpha = s.value(LIT("ChamsAlpha"), c.ChamsAlpha);
	c.ChamsVisCheck = s.value(LIT("ChamsVisCheck"), c.ChamsVisCheck);
	ReadColourStrict(j, name, LIT("ChamsVisibleColour"), c.ChamsVisibleColour);
	ReadColourStrict(j, name, LIT("ChamsHiddenColour"), c.ChamsHiddenColour);
	c.ChamsOutline = s.value(LIT("ChamsOutline"), c.ChamsOutline);
	ReadColourStrict(j, name, LIT("ChamsOutlineColour"), c.ChamsOutlineColour);
	c.ChamsScale = s.value(LIT("ChamsScale"), c.ChamsScale);
	c.Skeleton = s.value(LIT("Skeleton"), c.Skeleton);
	c.SkeletonThickness = s.value(LIT("SkeletonThickness"), c.SkeletonThickness);
	c.SkeletonBoneVisCheck = s.value(LIT("SkeletonBoneVisCheck"), true);
	c.HeadCircle = s.value(LIT("HeadCircle"), c.HeadCircle);
	c.HiddenAlpha = s.value(LIT("HiddenAlpha"), c.HiddenAlpha);
	c.VisMaxDistance = s.value(LIT("VisMaxDistance"), c.VisMaxDistance);
	c.VisRayCount = s.value(LIT("VisRayCount"), c.VisRayCount);
	c.CarCabinSolid = s.value(LIT("CarCabinSolid"), c.CarCabinSolid);
	c.StatusRing = s.value(LIT("StatusRing"), c.StatusRing);
	ReadColourStrict(j, name, LIT("StatusRingColour"), c.StatusRingColour);
	c.Snaplines = s.value(LIT("Snaplines"), c.Snaplines);
	c.SnaplineOrigin = s.value(LIT("SnaplineOrigin"), c.SnaplineOrigin);
	ReadColourStrict(j, name, LIT("SnaplineColour"), c.SnaplineColour);
	c.OffscreenArrows = s.value(LIT("OffscreenArrows"), c.OffscreenArrows);
	c.OffscreenRadius = s.value(LIT("OffscreenRadius"), c.OffscreenRadius);
	ReadColourStrict(j, name, LIT("OffscreenColour"), c.OffscreenColour);
	c.HideTeammates = s.value(LIT("HideTeammates"), c.HideTeammates);
	c.TeammateBox = s.value(LIT("TeammateBox"), c.TeammateBox);
	ReadColourStrict(j, name, LIT("TeammateBoxColour"), c.TeammateBoxColour);
	c.TeammateSkeleton = s.value(LIT("TeammateSkeleton"), c.TeammateSkeleton);
	ReadColourStrict(j, name, LIT("TeammateSkeletonColour"), c.TeammateSkeletonColour);
	ReadColourStrict(j, name, LIT("TeammateColour"), c.TeammateColour);
	if (s.contains(LIT("ManualTeammates")) && s[LIT("ManualTeammates")].is_array()) {
		std::set<std::uint64_t> parsed;
		for (const auto& v : s[LIT("ManualTeammates")]) {
			try {
				if (v.is_string()) parsed.insert(std::stoull(v.get<std::string>()));
				else if (v.is_number_unsigned()) parsed.insert(v.get<std::uint64_t>());
			} catch (...) {}
		}
		std::lock_guard<std::mutex> lock(PlayerConfig::TeamMutex());
		c.ManualTeammates = std::move(parsed);
	}
	if (s.contains(LIT("ManualTeammateNames")) && s[LIT("ManualTeammateNames")].is_array()) {
		std::vector<std::string> parsedNames;
		for (const auto& v : s[LIT("ManualTeammateNames")]) {
			if (v.is_string()) {
				const std::string nm = v.get<std::string>();
				if (!nm.empty()) parsedNames.push_back(nm);
			}
		}
		std::lock_guard<std::mutex> lock(PlayerConfig::TeamMutex());
		c.ManualTeammateNames = std::move(parsedNames);
	}
	c.HeadDot = s.value(LIT("HeadDot"), c.HeadDot);
	c.HeadDotRadius = s.value(LIT("HeadDotRadius"), c.HeadDotRadius);
	ReadColourStrict(j, name, LIT("HeadDotColour"), c.HeadDotColour);
}

// ---------------------------------------------------------------------------
// OverlayConfig
// ---------------------------------------------------------------------------

json SerializeOverlay(const OverlayConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("MonitorIndex")] = c.MonitorIndex;
	s[LIT("FPSEnabled")] = c.FPSEnabled;
	s[LIT("StatusPanel")] = c.StatusPanel;
	s[LIT("Crosshair")] = SerializeCrosshair(c.Crosshair);
	s[LIT("FrameCap")] = c.FrameCap;
	s[LIT("Transparent")] = c.Transparent;
	s[LIT("HighContrastMenu")] = c.HighContrastMenu;
	s[LIT("ClickThroughWhenClosed")] = c.ClickThroughWhenClosed;
	s[LIT("AlwaysOnTop")] = c.AlwaysOnTop;
	s[LIT("BackdropVisible")] = c.BackdropVisible;
	s[LIT("BackdropFullscreen")] = c.BackdropFullscreen;
	s[LIT("BackdropCustomRes")] = c.BackdropCustomRes;
	s[LIT("BackdropWidth")] = c.BackdropWidth;
	s[LIT("BackdropHeight")] = c.BackdropHeight;
	s[LIT("BattleMode")] = c.BattleMode;
	s[LIT("BattleModeBinding")] = c.BattleModeBinding;
	s[LIT("BattleModeBehavior")] = c.BattleModeBehavior;
	s[LIT("BattleModeKeepWorldEsp")] = c.BattleModeKeepWorldEsp;
	s[LIT("BattleModeKeepHouseInfo")] = c.BattleModeKeepHouseInfo;
	s[LIT("BattleModeKeepMinimap")] = c.BattleModeKeepMinimap;
	s[LIT("BattleModeKeepFullMap")] = c.BattleModeKeepFullMap;
	s[LIT("BattleModeKeepMoneyHud")] = c.BattleModeKeepMoneyHud;
	s[LIT("BattleModeKeepLootyBayTimer")] = c.BattleModeKeepLootyBayTimer;
	s[LIT("BattleModeKeepVehicles")] = c.BattleModeKeepVehicles;
	s[LIT("BattleModeKeepDroppedBags")] = c.BattleModeKeepDroppedBags;
	s[LIT("BattleModeKeepGoldKeyDoors")] = c.BattleModeKeepGoldKeyDoors;
	s[LIT("BattleModeKeepPurpleKeyDoors")] = c.BattleModeKeepPurpleKeyDoors;
	s[LIT("MenuBinding")] = c.MenuBinding;
	s[LIT("TransparencyBinding")] = c.TransparencyBinding;
	s[LIT("ExitBinding")] = c.ExitBinding;
	s[LIT("PanicMode")] = c.PanicMode;
	s[LIT("PanicBinding")] = c.PanicBinding;
	s[LIT("ReattachBinding")] = c.ReattachBinding;
	// MemWriteMaster is deliberately NOT serialized: the write gate always
	// boots OFF and must be raised manually per session (TASK 1).
	s[LIT("WriteAuditLogCsv")] = c.WriteAuditLogCsv;
	s[LIT("DmaReadPacingN")] = c.DmaReadPacingN;
	s[LIT("DmaReadPacingUs")] = c.DmaReadPacingUs;
	s[LIT("DmaReadPacingJitterPct")] = c.DmaReadPacingJitterPct;
	s[LIT("WindowTitleSuffix")] = c.WindowTitleSuffix;
	s[LIT("CustomCameraDistance")] = c.CustomCameraDistance;
	s[LIT("CameraDistance")] = c.CameraDistance;
	s[LIT("FovChanger")] = c.FovChanger;
	s[LIT("DebugConsole")] = c.DebugConsole;
	s[LIT("CameraFov")] = c.CameraFov;
	s[LIT("FontName")] = c.FontName;
	s[LIT("MenuWindow")] = SerializeWindowPlacement(c.MenuWindow);
	s[LIT("RadarWindow")] = SerializeWindowPlacement(c.RadarWindow);
	s[LIT("AlertWindow")] = SerializeWindowPlacement(c.AlertWindow);
	s[LIT("StatusPanelWindow")] = SerializeWindowPlacement(c.StatusPanelWindow);
	s[LIT("FullMapRoleCounterWindow")] = SerializeWindowPlacement(c.FullMapRoleCounterWindow);
	s[LIT("MinimapRoleCounterWindow")] = SerializeWindowPlacement(c.MinimapRoleCounterWindow);
	s[LIT("LootyBayTimerWindow")] = SerializeWindowPlacement(c.LootyBayTimerWindow);
	WriteColour(s, LIT("BackgroundColour"), c.BackgroundColour);
	WriteColour(s, LIT("AccentColour"), c.AccentColour);
	return j;
}

void DeserializeOverlay(OverlayConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	const auto settings = j.find(name);
	const json defaults = json::object();
	const auto& s = settings == j.end() ? defaults : *settings;
	const auto crosshair = s.find(LIT("Crosshair"));
	DeserializeCrosshair(c.Crosshair, crosshair == s.end() ? defaults : *crosshair);
	c.BattleModeKeepWorldEsp = s.value(LIT("BattleModeKeepWorldEsp"), false);
	c.BattleModeKeepHouseInfo = s.value(LIT("BattleModeKeepHouseInfo"), false);
	c.BattleModeKeepMinimap = s.value(LIT("BattleModeKeepMinimap"), false);
	c.BattleModeKeepFullMap = s.value(LIT("BattleModeKeepFullMap"), false);
	c.BattleModeKeepMoneyHud = s.value(LIT("BattleModeKeepMoneyHud"), false);
	c.BattleModeKeepLootyBayTimer = s.value(LIT("BattleModeKeepLootyBayTimer"), false);
	c.LootyBayTimerWindow = {};
	if (s.contains(LIT("LootyBayTimerWindow")))
		DeserializeWindowPlacement(c.LootyBayTimerWindow, s[LIT("LootyBayTimerWindow")]);
	c.BattleModeKeepVehicles = s.value(LIT("BattleModeKeepVehicles"), false);
	c.BattleModeKeepDroppedBags = s.value(LIT("BattleModeKeepDroppedBags"), false);
	c.BattleModeKeepGoldKeyDoors = s.value(LIT("BattleModeKeepGoldKeyDoors"), false);
	c.BattleModeKeepPurpleKeyDoors = s.value(LIT("BattleModeKeepPurpleKeyDoors"), false);
	if (settings == j.end())
		return;
	c.MonitorIndex = s.value(LIT("MonitorIndex"), c.MonitorIndex);
	c.FPSEnabled = s.value(LIT("FPSEnabled"), c.FPSEnabled);
	c.StatusPanel = s.value(LIT("StatusPanel"), c.StatusPanel);
	c.FrameCap = s.value(LIT("FrameCap"), c.FrameCap);
	c.Transparent = s.value(LIT("Transparent"), c.Transparent);
	c.HighContrastMenu = s.value(LIT("HighContrastMenu"), c.HighContrastMenu);
	c.ClickThroughWhenClosed = s.value(LIT("ClickThroughWhenClosed"), c.ClickThroughWhenClosed);
	c.AlwaysOnTop = s.value(LIT("AlwaysOnTop"), c.AlwaysOnTop);
	c.BackdropVisible = s.value(LIT("BackdropVisible"), c.BackdropVisible);
	c.BackdropFullscreen = s.value(LIT("BackdropFullscreen"), c.BackdropFullscreen);
	c.BackdropCustomRes = s.value(LIT("BackdropCustomRes"), c.BackdropCustomRes);
	c.BackdropWidth = s.value(LIT("BackdropWidth"), c.BackdropWidth);
	c.BackdropHeight = s.value(LIT("BackdropHeight"), c.BackdropHeight);
	c.BattleMode = s.value(LIT("BattleMode"), c.BattleMode);
	c.BattleModeBinding = Hotkey::Read(s, LIT("BattleModeBinding"), LIT("BattleModeKey"), Hotkey::LegacyAim, VK_RBUTTON, Hotkey::AimInputs | Hotkey::AllowOff);
	c.BattleModeBehavior = s.value(LIT("BattleModeBehavior"), c.BattleModeBehavior);
	c.MenuBinding = Hotkey::Read(s, LIT("MenuBinding"), LIT("MenuKey"), Hotkey::LegacyMenu, VK_INSERT, 0);
	c.TransparencyBinding = Hotkey::Read(s, LIT("TransparencyBinding"), LIT("TransparencyKey"), Hotkey::LegacyUtility, VK_F10, Hotkey::AllowOff);
	c.ExitBinding = Hotkey::Read(s, LIT("ExitBinding"), LIT("ExitKey"), Hotkey::LegacyUtility, VK_END, Hotkey::AllowOff);
	c.PanicMode = s.value(LIT("PanicMode"), c.PanicMode);
	c.PanicBinding = Hotkey::Read(s, LIT("PanicBinding"), LIT("PanicKey"), Hotkey::LegacyPanic, Hotkey::Off, Hotkey::AllowOff);
	c.ReattachBinding = Hotkey::Read(s, LIT("ReattachBinding"), LIT("ReattachKey"), Hotkey::LegacyUtility, Hotkey::Off, Hotkey::AllowOff);
	// MemWriteMaster always deserializes to false (non-persistent master gate).
	c.MemWriteMaster = false;
	c.WriteAuditLogCsv = s.value(LIT("WriteAuditLogCsv"), c.WriteAuditLogCsv);
	c.DmaReadPacingN = s.value(LIT("DmaReadPacingN"), c.DmaReadPacingN);
	c.DmaReadPacingUs = s.value(LIT("DmaReadPacingUs"), c.DmaReadPacingUs);
	c.DmaReadPacingJitterPct = std::clamp(
		s.value(LIT("DmaReadPacingJitterPct"), c.DmaReadPacingJitterPct), 0, 50);
	{
		// EAC-07: stored suffixes come from the menu, but hand-edited configs
		// could carry spaces or junk that would break the window class name.
		const std::string raw = s.value(LIT("WindowTitleSuffix"), c.WindowTitleSuffix);
		std::string clean;
		for (char ch : raw)
		{
			if (((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') ||
				(ch >= 'A' && ch <= 'Z')) && clean.size() < 16)
				clean += ch;
		}
		c.WindowTitleSuffix = clean;
	}
	c.CustomCameraDistance = s.value(LIT("CustomCameraDistance"), c.CustomCameraDistance);
	c.CameraDistance = s.value(LIT("CameraDistance"), c.CameraDistance);
	c.FovChanger = s.value(LIT("FovChanger"), c.FovChanger);
	if (s.contains(LIT("fov_on"))) c.FovChanger = s.value(LIT("fov_on"), c.FovChanger);
	c.DebugConsole = s.value(LIT("DebugConsole"), c.DebugConsole);
	c.CameraFov = s.value(LIT("CameraFov"), c.CameraFov);
	if (s.contains(LIT("fov_value"))) c.CameraFov = s.value(LIT("fov_value"), c.CameraFov);
	c.FontName = s.value(LIT("FontName"), c.FontName);
	if (s.contains(LIT("MenuWindow")))
		DeserializeWindowPlacement(c.MenuWindow, s[LIT("MenuWindow")]);
	if (s.contains(LIT("RadarWindow")))
		DeserializeWindowPlacement(c.RadarWindow, s[LIT("RadarWindow")]);
	if (s.contains(LIT("AlertWindow")))
		DeserializeWindowPlacement(c.AlertWindow, s[LIT("AlertWindow")]);
	c.StatusPanelWindow = {};
	c.FullMapRoleCounterWindow = {};
	c.MinimapRoleCounterWindow = {};
	if (s.contains(LIT("StatusPanelWindow")))
		DeserializeWindowPlacement(c.StatusPanelWindow, s[LIT("StatusPanelWindow")]);
	if (s.contains(LIT("FullMapRoleCounterWindow")))
		DeserializeWindowPlacement(c.FullMapRoleCounterWindow, s[LIT("FullMapRoleCounterWindow")]);
	if (s.contains(LIT("MinimapRoleCounterWindow")))
		DeserializeWindowPlacement(c.MinimapRoleCounterWindow, s[LIT("MinimapRoleCounterWindow")]);
	ReadColourStrict(j, name, LIT("BackgroundColour"), c.BackgroundColour);
	ReadColourStrict(j, name, LIT("AccentColour"), c.AccentColour);
}

// ---------------------------------------------------------------------------
// WorldConfig
// ---------------------------------------------------------------------------

json SerializeWorld(const WorldConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("Enabled")] = c.Enabled;
	s[LIT("LegacyContainers")] = c.LegacyContainers;
	s[LIT("LegacyLoot")] = c.LegacyLoot;
	s[LIT("LegacyCargo")] = c.LegacyCargo;
	s[LIT("LegacyValuables")] = c.LegacyValuables;
	s[LIT("ShowWorkbenchLabels")] = c.ShowWorkbenchLabels;
	s[LIT("ShowWorkbenchContents")] = c.ShowWorkbenchContents;
	s[LIT("ShowGrowRoomPlantLevels")] = c.ShowGrowRoomPlantLevels;
	s[LIT("ShowShelfContents3D")] = c.ShowShelfContents3D;
	s[LIT("Containers")] = c.Containers;
	s[LIT("Loot")] = c.Loot;
	s[LIT("Vehicles")] = c.Vehicles;
	s[LIT("Grenades")] = c.Grenades;
	s[LIT("GrenadePrediction")] = c.GrenadePrediction;
	s[LIT("ShowEmpty")] = c.ShowEmpty;
	s[LIT("ShowDistance")] = c.ShowDistance;
	s[LIT("MaxDistance")] = c.MaxDistance;
	s[LIT("FontSize")] = c.FontSize;
	s[LIT("MinValueFilter")] = c.MinValueFilter;
	s[LIT("InstantLoot")] = c.InstantLoot;
	s[LIT("InstantLootBinding")] = c.InstantLootBinding;
	s[LIT("UnrevealedLootLabels")] = c.UnrevealedLootLabels;
	s[LIT("GoldKeyDoors")] = c.GoldKeyDoors;
	s[LIT("PurpleKeyDoors")] = c.PurpleKeyDoors;
	s[LIT("InstantUnlock")] = c.InstantUnlock;
	s[LIT("LootNodes")] = c.LootNodes;
	s[LIT("SafeDoors")] = c.SafeDoors;
	s[LIT("StorageBoxes")] = c.StorageBoxes;
	s[LIT("Shelvings")] = c.Shelvings;
	s[LIT("CollectionTables")] = c.CollectionTables;
	s[LIT("PlotContainers")] = c.PlotContainers;
	s[LIT("DroppedBags")] = c.DroppedBags;
	s[LIT("VehicleLoots")] = c.VehicleLoots;
	s[LIT("Cargos")] = c.Cargos;
	s[LIT("CargoBushes")] = c.CargoBushes;
	s[LIT("CargoCrystals")] = c.CargoCrystals;
	s[LIT("CargoDrugs")] = c.CargoDrugs;
	s[LIT("CargoCash")] = c.CargoCash;
	s[LIT("CargoExchange")] = c.CargoExchange;
	s[LIT("CargoBoxes")] = c.CargoBoxes;
	s[LIT("CargoGoods")] = c.CargoGoods;
	s[LIT("PlotLoots")] = c.PlotLoots;
	s[LIT("FurnitureLoots")] = c.FurnitureLoots;
	s[LIT("BuildingLoots")] = c.BuildingLoots;
	s[LIT("CashLootNodes")] = c.CashLootNodes;
	s[LIT("SettlementCash")] = c.SettlementCash;
	s[LIT("MoneyWorkbenches")] = c.MoneyWorkbenches;
	s[LIT("SecurityAlarms")] = c.SecurityAlarms;
	s[LIT("FirstAidCabinets")] = c.FirstAidCabinets;
	s[LIT("CryptoWorkbenches")] = c.CryptoWorkbenches;
	s[LIT("VehicleTrunks")] = c.VehicleTrunks;
	s[LIT("DrugWorkbenches")] = c.DrugWorkbenches;
	s[LIT("Weed")] = c.Weed;
	s[LIT("DefenseBlocks")] = c.DefenseBlocks;
	s[LIT("HouseEsp")] = c.HouseEsp;
	s[LIT("HouseAutoExport")] = c.HouseAutoExport;
	s[LIT("HouseMaxDistance")] = c.HouseMaxDistance;

	WriteColour(s, LIT("ContainerColour"), c.ContainerColour);
	WriteColour(s, LIT("LootColour"), c.LootColour);
	WriteColour(s, LIT("VehicleColour"), c.VehicleColour);
	WriteColour(s, LIT("GrenadeColour"), c.GrenadeColour);
	WriteColour(s, LIT("ValuableColour"), c.ValuableColour);
	WriteColour(s, LIT("LootNodeColour"), c.LootNodeColour);
	WriteColour(s, LIT("SafeDoorColour"), c.SafeDoorColour);
	WriteColour(s, LIT("StorageBoxColour"), c.StorageBoxColour);
	WriteColour(s, LIT("ShelvingColour"), c.ShelvingColour);
	WriteColour(s, LIT("CollectionTableColour"), c.CollectionTableColour);
	WriteColour(s, LIT("PlotContainerColour"), c.PlotContainerColour);
	WriteColour(s, LIT("DroppedBagColour"), c.DroppedBagColour);
	WriteColour(s, LIT("VehicleLootColour"), c.VehicleLootColour);
	WriteColour(s, LIT("CargoColour"), c.CargoColour);
	WriteColour(s, LIT("CargoBushColour"), c.CargoBushColour);
	WriteColour(s, LIT("CargoCrystalColour"), c.CargoCrystalColour);
	WriteColour(s, LIT("CargoDrugColour"), c.CargoDrugColour);
	WriteColour(s, LIT("CargoCashColour"), c.CargoCashColour);
	WriteColour(s, LIT("CargoExchangeColour"), c.CargoExchangeColour);
	WriteColour(s, LIT("CargoBoxColour"), c.CargoBoxColour);
	WriteColour(s, LIT("CargoGoodsColour"), c.CargoGoodsColour);
	WriteColour(s, LIT("PlotLootColour"), c.PlotLootColour);
	WriteColour(s, LIT("FurnitureLootColour"), c.FurnitureLootColour);
	WriteColour(s, LIT("BuildingLootColour"), c.BuildingLootColour);
	WriteColour(s, LIT("CashLootNodeColour"), c.CashLootNodeColour);
	WriteColour(s, LIT("SettlementCashColour"), c.SettlementCashColour);
	WriteColour(s, LIT("MoneyWorkbenchColour"), c.MoneyWorkbenchColour);
	WriteColour(s, LIT("SecurityAlarmColour"), c.SecurityAlarmColour);
	WriteColour(s, LIT("FirstAidColour"), c.FirstAidColour);
	WriteColour(s, LIT("CryptoWorkbenchColour"), c.CryptoWorkbenchColour);
	WriteColour(s, LIT("VehicleTrunkColour"), c.VehicleTrunkColour);
	WriteColour(s, LIT("DrugWorkbenchColour"), c.DrugWorkbenchColour);
	WriteColour(s, LIT("DefenseBlockColour"), c.DefenseBlockColour);
	return j;
}

void DeserializeWorld(WorldConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	const json empty = json::object();
	const auto& settings = j.contains(name) ? j[name] : empty;
	c.HouseAutoExport = settings.value(LIT("HouseAutoExport"), false);
	c.LegacyContainers = settings.value(LIT("LegacyContainers"), true);
	c.LegacyLoot = settings.value(LIT("LegacyLoot"), true);
	c.LegacyCargo = settings.value(LIT("LegacyCargo"), true);
	c.LegacyValuables = settings.value(LIT("LegacyValuables"), true);
	c.ShowWorkbenchLabels = settings.value(LIT("ShowWorkbenchLabels"), true);
	c.ShowWorkbenchContents = settings.value(LIT("ShowWorkbenchContents"), true);
	c.ShowGrowRoomPlantLevels = settings.value(LIT("ShowGrowRoomPlantLevels"), false);
	c.ShowShelfContents3D = settings.value(LIT("ShowShelfContents3D"), false);
	c.GoldKeyDoors = settings.value(LIT("GoldKeyDoors"), false);
	c.PurpleKeyDoors = settings.value(LIT("PurpleKeyDoors"), false);
	c.Containers = settings.value(LIT("Containers"), true);
	c.Loot = settings.value(LIT("Loot"), true);
	c.Grenades = settings.value(LIT("Grenades"), true);
	c.Cargos = settings.value(LIT("Cargos"), true);
	c.LootNodes = settings.value(LIT("LootNodes"), true);
	c.SafeDoors = settings.value(LIT("SafeDoors"), true);
	c.StorageBoxes = settings.value(LIT("StorageBoxes"), true);
	c.Shelvings = settings.value(LIT("Shelvings"), true);
	c.CollectionTables = settings.value(LIT("CollectionTables"), true);
	c.PlotContainers = settings.value(LIT("PlotContainers"), true);
	c.VehicleTrunks = settings.value(LIT("VehicleTrunks"), true);
	c.DroppedBags = settings.value(LIT("DroppedBags"), true);
	c.VehicleLoots = settings.value(LIT("VehicleLoots"), true);
	c.PlotLoots = settings.value(LIT("PlotLoots"), true);
	c.FurnitureLoots = settings.value(LIT("FurnitureLoots"), true);
	c.BuildingLoots = settings.value(LIT("BuildingLoots"), true);
	c.CargoBushes = settings.value(LIT("CargoBushes"), true);
	c.CargoCrystals = settings.value(LIT("CargoCrystals"), true);
	c.CargoDrugs = settings.value(LIT("CargoDrugs"), true);
	c.CargoCash = settings.value(LIT("CargoCash"), true);
	c.CargoExchange = settings.value(LIT("CargoExchange"), true);
	c.CargoBoxes = settings.value(LIT("CargoBoxes"), true);
	c.CargoGoods = settings.value(LIT("CargoGoods"), true);
	c.CashLootNodes = settings.value(LIT("CashLootNodes"), true);
	c.SettlementCash = settings.value(LIT("SettlementCash"), true);
	c.MoneyWorkbenches = settings.value(LIT("MoneyWorkbenches"), true);
	c.CryptoWorkbenches = settings.value(LIT("CryptoWorkbenches"), true);

	if (!settings.contains(LIT("LegacyContainers")) && c.Containers) {
		c.LootNodes = true;
		c.SafeDoors = true;
		c.StorageBoxes = true;
		c.Shelvings = true;
		c.CollectionTables = true;
		c.PlotContainers = true;
		c.VehicleTrunks = true;
	}
	const bool oldLoot = !settings.contains(LIT("LegacyLoot")) && c.Loot;
	const bool hasLegacyCargo = settings.contains(LIT("LegacyCargo"));
	if (oldLoot) {
		c.DroppedBags = true;
		c.VehicleLoots = true;
		c.PlotLoots = true;
		c.FurnitureLoots = true;
		c.BuildingLoots = true;
	}
	if (!hasLegacyCargo && (oldLoot || c.Cargos)) {
		c.Cargos = true;
		c.CargoBushes = true;
		c.CargoCrystals = true;
		c.CargoDrugs = true;
		c.CargoCash = true;
		c.CargoExchange = true;
		c.CargoBoxes = true;
		c.CargoGoods = true;
	}
	if (!settings.contains(LIT("LegacyValuables")) && settings.value(LIT("Valuables"), true)) {
		c.CashLootNodes = true;
		c.SettlementCash = true;
		c.MoneyWorkbenches = true;
		c.CryptoWorkbenches = true;
	}

	if (!j.contains(name))
		return;
	const auto& s = j[name];
	c.Enabled = s.value(LIT("Enabled"), c.Enabled);
	c.Vehicles = s.value(LIT("Vehicles"), c.Vehicles);
	c.GrenadePrediction = s.value(LIT("GrenadePrediction"), false);
	c.ShowEmpty = s.value(LIT("ShowEmpty"), c.ShowEmpty);
	c.ShowDistance = s.value(LIT("ShowDistance"), c.ShowDistance);
	c.MaxDistance = s.value(LIT("MaxDistance"), c.MaxDistance);
	c.FontSize = s.value(LIT("FontSize"), c.FontSize);
	c.MinValueFilter = s.value(LIT("MinValueFilter"), c.MinValueFilter);
	c.InstantLoot = s.value(LIT("InstantLoot"), c.InstantLoot);
	c.InstantLootBinding = Hotkey::Read(s, LIT("InstantLootBinding"), LIT("InstantLootKey"), Hotkey::LegacyUtility, Hotkey::Off, Hotkey::AllowOff);
	c.UnrevealedLootLabels = s.value(LIT("UnrevealedLootLabels"), false);
	c.InstantUnlock = s.value(LIT("InstantUnlock"), c.InstantUnlock);

	ReadBool(j, name, LIT("SecurityAlarms"), c.SecurityAlarms);
	ReadBool(j, name, LIT("FirstAidCabinets"), c.FirstAidCabinets);
	ReadBool(j, name, LIT("DrugWorkbenches"), c.DrugWorkbenches);
	ReadBool(j, name, LIT("Weed"), c.Weed);
	ReadBool(j, name, LIT("DefenseBlocks"), c.DefenseBlocks);
	ReadBool(j, name, LIT("HouseEsp"), c.HouseEsp);
	c.HouseMaxDistance = s.value(LIT("HouseMaxDistance"), c.HouseMaxDistance);

	ReadColourStrict(j, name, LIT("ContainerColour"), c.ContainerColour);
	ReadColourStrict(j, name, LIT("LootColour"), c.LootColour);
	ReadColourStrict(j, name, LIT("VehicleColour"), c.VehicleColour);
	ReadColourStrict(j, name, LIT("GrenadeColour"), c.GrenadeColour);
	ReadColourStrict(j, name, LIT("ValuableColour"), c.ValuableColour);
	ReadColourStrict(j, name, LIT("LootNodeColour"), c.LootNodeColour);
	ReadColourStrict(j, name, LIT("SafeDoorColour"), c.SafeDoorColour);
	ReadColourStrict(j, name, LIT("StorageBoxColour"), c.StorageBoxColour);
	ReadColourStrict(j, name, LIT("ShelvingColour"), c.ShelvingColour);
	ReadColourStrict(j, name, LIT("CollectionTableColour"), c.CollectionTableColour);
	ReadColourStrict(j, name, LIT("PlotContainerColour"), c.PlotContainerColour);
	ReadColourStrict(j, name, LIT("DroppedBagColour"), c.DroppedBagColour);
	ReadColourStrict(j, name, LIT("VehicleLootColour"), c.VehicleLootColour);
	ReadColourStrict(j, name, LIT("CargoColour"), c.CargoColour);
	ReadColourStrict(j, name, LIT("CargoBushColour"), c.CargoBushColour);
	ReadColourStrict(j, name, LIT("CargoCrystalColour"), c.CargoCrystalColour);
	ReadColourStrict(j, name, LIT("CargoDrugColour"), c.CargoDrugColour);
	ReadColourStrict(j, name, LIT("CargoCashColour"), c.CargoCashColour);
	ReadColourStrict(j, name, LIT("CargoExchangeColour"), c.CargoExchangeColour);
	ReadColourStrict(j, name, LIT("CargoBoxColour"), c.CargoBoxColour);
	ReadColourStrict(j, name, LIT("CargoGoodsColour"), c.CargoGoodsColour);
	ReadColourStrict(j, name, LIT("PlotLootColour"), c.PlotLootColour);
	ReadColourStrict(j, name, LIT("FurnitureLootColour"), c.FurnitureLootColour);
	ReadColourStrict(j, name, LIT("BuildingLootColour"), c.BuildingLootColour);
	ReadColourStrict(j, name, LIT("CashLootNodeColour"), c.CashLootNodeColour);
	ReadColourStrict(j, name, LIT("SettlementCashColour"), c.SettlementCashColour);
	ReadColourStrict(j, name, LIT("MoneyWorkbenchColour"), c.MoneyWorkbenchColour);
	ReadColourStrict(j, name, LIT("SecurityAlarmColour"), c.SecurityAlarmColour);
	ReadColourStrict(j, name, LIT("FirstAidColour"), c.FirstAidColour);
	ReadColourStrict(j, name, LIT("CryptoWorkbenchColour"), c.CryptoWorkbenchColour);
	ReadColourStrict(j, name, LIT("VehicleTrunkColour"), c.VehicleTrunkColour);
	ReadColourStrict(j, name, LIT("DrugWorkbenchColour"), c.DrugWorkbenchColour);
	ReadColourStrict(j, name, LIT("DefenseBlockColour"), c.DefenseBlockColour);
}

// ---------------------------------------------------------------------------
// AimConfig
// ---------------------------------------------------------------------------

json SerializeAim(const AimConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("Enabled")] = c.Enabled;
	s[LIT("AimType")] = c.AimType;
	s[LIT("TargetBone")] = c.TargetBone;
	s[LIT("NearestBone")] = c.NearestBone;
	s[LIT("NearestBoneMask")] = c.NearestBoneMask;
	s[LIT("BoneSwitchDelay")] = c.BoneSwitchDelay;
	s[LIT("TargetPriority")] = c.TargetPriority;
	s[LIT("DynamicBoneFallback")] = c.DynamicBoneFallback;
	s[LIT("BoneEscalation")] = c.BoneEscalation;
	s[LIT("BoneEscalationHits")] = c.BoneEscalationHits;
	s[LIT("BoneEscalationWindowMs")] = c.BoneEscalationWindowMs;
	s[LIT("AvoidCover")] = c.AvoidCover;
	s[LIT("CoverPromoteDelayMs")] = c.CoverPromoteDelayMs;
	s[LIT("Smoothness")] = c.Smoothness;
	s[LIT("SmoothAlgorithm")] = c.SmoothAlgorithm;
	s[LIT("BezierBend")] = c.BezierBend;
	s[LIT("BezierSpeed")] = c.BezierSpeed;
	s[LIT("ABCurvesRenderer")] = c.ABCurvesRenderer;
	s[LIT("ABCurvesScale")] = c.ABCurvesScale;
	s[LIT("ABCurvesSeed")] = c.ABCurvesSeed;
	s[LIT("HardwareGain")] = c.HardwareGain;
	s[LIT("Fov")] = c.Fov;
	s[LIT("DynamicFov")] = c.DynamicFov;
	s[LIT("MinDynamicFov")] = c.MinDynamicFov;
	s[LIT("AimBinding")] = c.AimBinding;
	s[LIT("SecondaryAimBinding")] = c.SecondaryAimBinding;
	s[LIT("HeadOverrideBinding")] = c.HeadOverrideBinding;
	s[LIT("MaxDistance")] = c.MaxDistance;
	s[LIT("ShowFov")] = c.ShowFov;
	s[LIT("FovCircleThicknessPx")] = c.FovCircleThicknessPx;
	s[LIT("FovCircleColour")] = {
		{ LIT("r"), c.FovCircleColour.r }, { LIT("g"), c.FovCircleColour.g },
		{ LIT("b"), c.FovCircleColour.b }, { LIT("a"), c.FovCircleColour.a }
	};
	s[LIT("ShowDebug")] = c.ShowDebug;
	s[LIT("VisibleBonesOnly")] = c.VisibleBonesOnly;
	s[LIT("ControllerEnabled")] = c.ControllerEnabled;
	s[LIT("ControllerSlot")] = c.ControllerSlot;
	s[LIT("ControllerSecondaryEnable")] = c.ControllerSecondaryEnable;
	s[LIT("ControllerAimBinding")] = c.ControllerAimBinding;
	s[LIT("ControllerTriggerThreshold")] = c.ControllerTriggerThreshold;
	s[LIT("ControllerStickDeadzone")] = c.ControllerStickDeadzone;
	s[LIT("ControllerRequireStick")] = c.ControllerRequireStick;
	s[LIT("ControllerStickScale")] = c.ControllerStickScale;
	s[LIT("TriggerEnabled")] = c.TriggerEnabled;
	s[LIT("TriggerBinding")] = c.TriggerBinding;
	s[LIT("TriggerBone")] = c.TriggerBone;
	s[LIT("TriggerMinDelayMs")] = c.TriggerMinDelayMs;
	s[LIT("TriggerMaxDelayMs")] = c.TriggerMaxDelayMs;
	s[LIT("TriggerBurstMs")] = c.TriggerBurstMs;
	s[LIT("TriggerCooldownMs")] = c.TriggerCooldownMs;
	s[LIT("TriggerHitboxScale")] = c.TriggerHitboxScale;
	s[LIT("TriggerMaxDistance")] = c.TriggerMaxDistance;
	s[LIT("TriggerVisibleOnly")] = c.TriggerVisibleOnly;
	s[LIT("WeaponProfilesEnabled")] = c.WeaponProfilesEnabled;
	{
		json profArr = json::array();
		for (int i = 0; i < AimConfig::kWeaponProfileCount; ++i)
			profArr.push_back(SerializeWeaponProfile(c.WeaponProfiles[i]));
		s[LIT("WeaponProfiles")] = profArr;
	}
	s[LIT("MemoryWrite")] = c.MemoryWrite;
	s[LIT("CursorFallback")] = c.CursorFallback;
	s[LIT("ResponseMs")] = c.ResponseMs;
	s[LIT("Prediction")] = c.Prediction;
	s[LIT("HardLock")] = c.HardLock;
	s[LIT("KeepLockAfterVehicleExit")] = c.KeepLockAfterVehicleExit;
	s[LIT("TargetSwitchDelay")] = c.TargetSwitchDelay;
	s[LIT("DeadzonePx")] = c.DeadzonePx;
	s[LIT("HumanizeOffsetCm")] = c.HumanizeOffsetCm;
	s[LIT("SoftEntry")] = c.SoftEntry;
	s[LIT("ReactionDelayMs")] = c.ReactionDelayMs;
	s[LIT("ReactionSigmaMs")] = c.ReactionSigmaMs;
	s[LIT("MaxAngularVelocity")] = c.MaxAngularVelocity;
	s[LIT("WriteIntervalJitterPct")] = c.WriteIntervalJitterPct;
	s[LIT("MinWriteDeltaDeg")] = c.MinWriteDeltaDeg;
	s[LIT("SpreadWriteIntervalMs")] = c.SpreadWriteIntervalMs;
	s[LIT("HandJitter")] = c.HandJitter;
	s[LIT("HandJitterAmplitudePx")] = c.HandJitterAmplitudePx;
	s[LIT("NoRecoil")] = c.NoRecoil;
	s[LIT("NoSpread")] = c.NoSpread;
	s[LIT("DynamicRecoilCompensation")] = c.DynamicRecoilCompensation;
	s[LIT("RecoilStrength")] = c.RecoilStrength;
	s[LIT("ExpIgnorePolice")] = c.ExpIgnorePolice;
	s[LIT("ExpIgnoreCriminal")] = c.ExpIgnoreCriminal;
	s[LIT("ExpIgnoreCivilian")] = c.ExpIgnoreCivilian;
	s[LIT("ExpIgnoreTeammates")] = c.ExpIgnoreTeammates;
	s[LIT("SkipKnocked")] = c.SkipKnocked;
	s[LIT("HideCrosshair")] = c.HideCrosshair;
	{
		std::lock_guard<std::mutex> lock(AimConfig::TrustedMutex());
		json arr = json::array();
		for (auto id : c.TrustedPlayers) arr.push_back(std::to_string(id));
		s[LIT("TrustedPlayers")] = arr;
	}
	s[LIT("DeviceIndex")] = c.DeviceIndex;
	s[LIT("ComPort")] = c.ComPort;
	s[LIT("IpAddr")] = c.IpAddr;
	s[LIT("NetPort")] = c.NetPort;
	s[LIT("MacId")] = c.MacId;
	s[LIT("BaudIndex")] = c.BaudIndex;
	s[LIT("ManualPort")] = c.ManualPort;
	s[LIT("FerrumController")] = c.FerrumController;
	return j;
}

void DeserializeAim(AimConfig& c, const json& j)
{
	c.NearestBone = false;
	c.NearestBoneMask = Skeleton::kDefaultAimBones;
	c.BoneSwitchDelay = 100;
	c.DynamicFov = false;
	c.MinDynamicFov = 5;
	c.FovCircleThicknessPx = AimConfig::DefaultFovCircleThicknessPx;
	c.FovCircleColour = AimConfig::DefaultFovCircleColour;
	c.HeadOverrideBinding = VK_LSHIFT;
	c.KeepLockAfterVehicleExit = true;
	const std::string& name = c.GetConfigName();
	if (!j.contains(name))
		return;
	const auto& aim = j[name];
	c.Enabled = aim.value(LIT("Enabled"), c.Enabled);
	c.AimType = aim.value(LIT("AimType"), c.AimType);
	c.TargetBone = aim.value(LIT("TargetBone"), c.TargetBone);
	c.NearestBone = aim.value(LIT("NearestBone"), c.NearestBone);
	const auto bones = aim.value(LIT("NearestBoneMask"), c.NearestBoneMask) & Skeleton::kAllAimBones;
	if (bones != 0) c.NearestBoneMask = bones;
	c.BoneSwitchDelay = std::clamp(aim.value(LIT("BoneSwitchDelay"), c.BoneSwitchDelay), 0, 1000);
	c.TargetPriority = aim.value(LIT("TargetPriority"), c.TargetPriority);
	c.DynamicBoneFallback = aim.value(LIT("DynamicBoneFallback"), c.DynamicBoneFallback);
	c.BoneEscalation = aim.value(LIT("BoneEscalation"), c.BoneEscalation);
	c.BoneEscalationHits = std::clamp(
		aim.value(LIT("BoneEscalationHits"), c.BoneEscalationHits), 1, 5);
	c.BoneEscalationWindowMs = std::clamp(
		aim.value(LIT("BoneEscalationWindowMs"), c.BoneEscalationWindowMs), 200, 3000);
	c.AvoidCover = aim.value(LIT("AvoidCover"), c.AvoidCover);
	c.CoverPromoteDelayMs = std::clamp(
		aim.value(LIT("CoverPromoteDelayMs"), c.CoverPromoteDelayMs), 0, 1000);
	c.Smoothness = aim.value(LIT("Smoothness"), c.Smoothness);
	c.SmoothAlgorithm = aim.value(LIT("SmoothAlgorithm"), c.SmoothAlgorithm);
	c.BezierBend = aim.value(LIT("BezierBend"), c.BezierBend);
	c.BezierSpeed = aim.value(LIT("BezierSpeed"), c.BezierSpeed);
	c.ABCurvesRenderer = aim.value(LIT("ABCurvesRenderer"), c.ABCurvesRenderer);
	c.ABCurvesScale = aim.value(LIT("ABCurvesScale"), c.ABCurvesScale);
	c.ABCurvesSeed = aim.value(LIT("ABCurvesSeed"), c.ABCurvesSeed);
	c.HardwareGain = aim.value(LIT("HardwareGain"), c.HardwareGain);
	c.Fov = aim.value(LIT("Fov"), c.Fov);
	c.DynamicFov = aim.value(LIT("DynamicFov"), c.DynamicFov);
	c.MinDynamicFov = std::clamp(aim.value(LIT("MinDynamicFov"), 5), 1, 180);
	c.AimBinding = Hotkey::Read(aim, LIT("AimBinding"), LIT("AimKey"),
		Hotkey::LegacyAim, VK_RBUTTON, Hotkey::AimInputs | Hotkey::AllowAlways);
	c.SecondaryAimBinding = Hotkey::Read(aim, LIT("SecondaryAimBinding"), LIT("SecondaryAimKey"),
		Hotkey::LegacyAim, Hotkey::Off, Hotkey::AimInputs | Hotkey::AllowAlways | Hotkey::AllowOff);
	c.HeadOverrideBinding = Hotkey::Read(aim, LIT("HeadOverrideBinding"), LIT("HeadOverrideKey"),
		Hotkey::LegacyAim, VK_LSHIFT, Hotkey::AimInputs | Hotkey::AllowOff);
	c.MaxDistance = aim.value(LIT("MaxDistance"), c.MaxDistance);
	c.ShowFov = aim.value(LIT("ShowFov"), c.ShowFov);
	c.FovCircleThicknessPx = std::clamp(aim.value(LIT("FovCircleThicknessPx"), c.FovCircleThicknessPx),
		AimConfig::MinFovCircleThicknessPx, AimConfig::MaxFovCircleThicknessPx);
	const auto fovColour = aim.find(LIT("FovCircleColour"));
	if (fovColour != aim.end() && fovColour->is_object()) {
		c.FovCircleColour.r = fovColour->value(LIT("r"), c.FovCircleColour.r);
		c.FovCircleColour.g = fovColour->value(LIT("g"), c.FovCircleColour.g);
		c.FovCircleColour.b = fovColour->value(LIT("b"), c.FovCircleColour.b);
		c.FovCircleColour.a = fovColour->value(LIT("a"), c.FovCircleColour.a);
	}
	c.ShowDebug = aim.value(LIT("ShowDebug"), c.ShowDebug);
	c.VisibleBonesOnly = aim.value(LIT("VisibleBonesOnly"), c.VisibleBonesOnly);
	c.ControllerEnabled = aim.value(LIT("ControllerEnabled"), c.ControllerEnabled);
	c.ControllerSlot = aim.value(LIT("ControllerSlot"), c.ControllerSlot);
	c.ControllerSecondaryEnable = aim.value(LIT("ControllerSecondaryEnable"), c.ControllerSecondaryEnable);
	c.ControllerAimBinding = Hotkey::Read(aim, LIT("ControllerAimBinding"), LIT("ControllerAimKey"),
		Hotkey::LegacyAim, CTL_VK_LT, Hotkey::AimInputs | Hotkey::AllowAlways);
	c.ControllerTriggerThreshold = aim.value(LIT("ControllerTriggerThreshold"), c.ControllerTriggerThreshold);
	c.ControllerStickDeadzone = aim.value(LIT("ControllerStickDeadzone"), c.ControllerStickDeadzone);
	c.ControllerRequireStick = aim.value(LIT("ControllerRequireStick"), c.ControllerRequireStick);
	c.ControllerStickScale = aim.value(LIT("ControllerStickScale"), c.ControllerStickScale);
	c.TriggerEnabled = aim.value(LIT("TriggerEnabled"), c.TriggerEnabled);
	c.TriggerBinding = Hotkey::Read(aim, LIT("TriggerBinding"), LIT("TriggerKey"),
		Hotkey::LegacyAim, VK_LMENU, Hotkey::AimInputs | Hotkey::AllowAlways);
	c.TriggerBone = aim.value(LIT("TriggerBone"), c.TriggerBone);
	c.TriggerMinDelayMs = aim.value(LIT("TriggerMinDelayMs"), c.TriggerMinDelayMs);
	c.TriggerMaxDelayMs = aim.value(LIT("TriggerMaxDelayMs"), c.TriggerMaxDelayMs);
	c.TriggerBurstMs = aim.value(LIT("TriggerBurstMs"), c.TriggerBurstMs);
	c.TriggerCooldownMs = aim.value(LIT("TriggerCooldownMs"), c.TriggerCooldownMs);
	c.TriggerHitboxScale = aim.value(LIT("TriggerHitboxScale"), c.TriggerHitboxScale);
	c.TriggerMaxDistance = aim.value(LIT("TriggerMaxDistance"), c.TriggerMaxDistance);
	c.TriggerVisibleOnly = aim.value(LIT("TriggerVisibleOnly"), c.TriggerVisibleOnly);
	c.WeaponProfilesEnabled = aim.value(LIT("WeaponProfilesEnabled"), c.WeaponProfilesEnabled);
	if (aim.contains(LIT("WeaponProfiles")) && aim[LIT("WeaponProfiles")].is_array()) {
		const auto& arr = aim[LIT("WeaponProfiles")];
		const std::size_t n = (std::min)(arr.size(), static_cast<std::size_t>(AimConfig::kWeaponProfileCount));
		for (std::size_t i = 0; i < n; ++i)
			DeserializeWeaponProfile(c.WeaponProfiles[i], arr[i]);
	}
	c.MemoryWrite = aim.value(LIT("MemoryWrite"), c.MemoryWrite);
	c.CursorFallback = aim.value(LIT("CursorFallback"), c.CursorFallback);
	c.ResponseMs = aim.value(LIT("ResponseMs"), c.ResponseMs);
	c.Prediction = aim.value(LIT("Prediction"), c.Prediction);
	c.HardLock = aim.value(LIT("HardLock"), c.HardLock);
	c.KeepLockAfterVehicleExit = aim.value(LIT("KeepLockAfterVehicleExit"), c.KeepLockAfterVehicleExit);
	c.TargetSwitchDelay = std::clamp(aim.value(LIT("TargetSwitchDelay"), c.TargetSwitchDelay), 0, 1000);
	c.DeadzonePx = aim.value(LIT("DeadzonePx"), c.DeadzonePx);
	c.HumanizeOffsetCm = aim.value(LIT("HumanizeOffsetCm"), c.HumanizeOffsetCm);
	c.SoftEntry = aim.value(LIT("SoftEntry"), c.SoftEntry);
	c.ReactionDelayMs = aim.value(LIT("ReactionDelayMs"), c.ReactionDelayMs);
	c.ReactionSigmaMs = aim.value(LIT("ReactionSigmaMs"), c.ReactionSigmaMs);
	c.MaxAngularVelocity = aim.value(LIT("MaxAngularVelocity"), c.MaxAngularVelocity);
	c.WriteIntervalJitterPct = std::clamp(
		aim.value(LIT("WriteIntervalJitterPct"), c.WriteIntervalJitterPct), 0.f, 50.f);
	c.MinWriteDeltaDeg = std::clamp(
		aim.value(LIT("MinWriteDeltaDeg"), c.MinWriteDeltaDeg), 0.f, 0.5f);
	c.SpreadWriteIntervalMs = std::clamp(
		aim.value(LIT("SpreadWriteIntervalMs"), c.SpreadWriteIntervalMs), 0.f, 200.f);
	c.HandJitter = aim.value(LIT("HandJitter"), c.HandJitter);
	c.HandJitterAmplitudePx = aim.value(LIT("HandJitterAmplitudePx"), c.HandJitterAmplitudePx);
	c.NoRecoil = aim.value(LIT("NoRecoil"), c.NoRecoil);
	c.NoSpread = aim.value(LIT("NoSpread"), c.NoSpread);
	c.DynamicRecoilCompensation = aim.value(LIT("DynamicRecoilCompensation"), c.DynamicRecoilCompensation);
	c.RecoilStrength = aim.value(LIT("RecoilStrength"), c.RecoilStrength);
	c.ExpIgnorePolice = aim.value(LIT("ExpIgnorePolice"), c.ExpIgnorePolice);
	c.ExpIgnoreCriminal = aim.value(LIT("ExpIgnoreCriminal"), c.ExpIgnoreCriminal);
	c.ExpIgnoreCivilian = aim.value(LIT("ExpIgnoreCivilian"), c.ExpIgnoreCivilian);
	c.ExpIgnoreTeammates = aim.value(LIT("ExpIgnoreTeammates"), c.ExpIgnoreTeammates);
	c.SkipKnocked = aim.value(LIT("SkipKnocked"), c.SkipKnocked);
	c.HideCrosshair = aim.value(LIT("HideCrosshair"), c.HideCrosshair);
	if (aim.contains(LIT("TrustedPlayers")) && aim[LIT("TrustedPlayers")].is_array()) {
		std::set<std::uint64_t> parsed;
		for (const auto& v : aim[LIT("TrustedPlayers")]) {
			try {
				if (v.is_string()) parsed.insert(std::stoull(v.get<std::string>()));
				else if (v.is_number_unsigned()) parsed.insert(v.get<std::uint64_t>());
			} catch (...) {}
		}
		std::lock_guard<std::mutex> lock(AimConfig::TrustedMutex());
		c.TrustedPlayers = std::move(parsed);
	}
	c.DeviceIndex = aim.value(LIT("DeviceIndex"), c.DeviceIndex);
	c.ComPort = aim.value(LIT("ComPort"), c.ComPort);
	c.IpAddr = aim.value(LIT("IpAddr"), c.IpAddr);
	c.NetPort = aim.value(LIT("NetPort"), c.NetPort);
	c.MacId = aim.value(LIT("MacId"), c.MacId);
	c.BaudIndex = aim.value(LIT("BaudIndex"), c.BaudIndex);
	c.ManualPort = aim.value(LIT("ManualPort"), c.ManualPort);
	c.FerrumController = aim.value(LIT("FerrumController"), c.FerrumController);
}

// ---------------------------------------------------------------------------
// RadarConfig
// ---------------------------------------------------------------------------

json SerializeRadar(const RadarConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("Enabled")] = c.Enabled;
	s[LIT("Size")] = c.Size;
	s[LIT("Zoom")] = c.Zoom;
	s[LIT("Opacity")] = c.Opacity;
	s[LIT("ShowPlayers")] = c.ShowPlayers;
	s[LIT("ShowVehicles")] = c.ShowVehicles;
	s[LIT("ShowLoot")] = c.ShowLoot;
	s[LIT("ShowContainers")] = c.ShowContainers;
	s[LIT("ShowDroppedBags")] = c.ShowDroppedBags;
	s[LIT("ShowValuables")] = c.ShowValuables;
	s[LIT("BushMode")] = c.BushMode;
	s[LIT("MinLootValue")] = c.MinLootValue;
	s[LIT("ShowLootNames")] = c.ShowLootNames;
	s[LIT("ShowFilteredLootNames")] = c.ShowFilteredLootNames;
	s[LIT("ShowPlayerNames")] = c.ShowPlayerNames;
	s[LIT("ShowPlayerDistances")] = c.ShowPlayerDistances;
	s[LIT("RotateWithCamera")] = c.RotateWithCamera;
	s[LIT("ShowMap")] = c.ShowMap;
	s[LIT("PopoutWindow")] = c.PopoutWindow;
	s[LIT("PopoutX")] = c.PopoutX;
	s[LIT("PopoutY")] = c.PopoutY;
	s[LIT("PopoutW")] = c.PopoutW;
	s[LIT("PopoutH")] = c.PopoutH;
	s[LIT("WebRadarEnabled")] = c.WebRadarEnabled;
	s[LIT("WebRadarPort")] = c.WebRadarPort;
	s[LIT("WebRadarAllowLan")] = c.WebRadarAllowLan;
	s[LIT("AutoMapSelect")] = c.AutoMapSelect;
	s[LIT("WebRadarRotateWithPlayer")] = c.WebRadarRotateWithPlayer;
	s[LIT("WebRadarFollowPlayer")] = c.WebRadarFollowPlayer;
	s[LIT("WorldMinX")] = c.WorldMinX;
	s[LIT("WorldMaxX")] = c.WorldMaxX;
	s[LIT("WorldMinZ")] = c.WorldMinZ;
	s[LIT("WorldMaxZ")] = c.WorldMaxZ;
	s[LIT("SelectedMap")] = c.SelectedMap;
	s[LIT("InGameMinimap")] = c.InGameMinimap;
	s[LIT("InGameFullMap")] = c.InGameFullMap;
	s[LIT("Hide3DEspOnFullMap")] = c.Hide3DEspOnFullMap;
	s[LIT("InGameMapPlayers")] = c.InGameMapPlayers;
	s[LIT("InGameMapVehicles")] = c.InGameMapVehicles;
	s[LIT("ShowInGameMapPlayerHeading")] = c.ShowInGameMapPlayerHeading;
	s[LIT("InGameMapPlayerNames")] = c.InGameMapPlayerNames;
	s[LIT("InGameMapDroppedBags")] = c.InGameMapDroppedBags;
	s[LIT("InGameMapValuables")] = c.InGameMapValuables;
	s[LIT("InGameMapCargo")] = c.InGameMapCargo;
	s[LIT("InGameMapMinRarity")] = c.InGameMapMinRarity;
	s[LIT("InGameMapCargoMinRarity")] = c.InGameMapCargoMinRarity;
	s[LIT("InGameMapScale")] = c.InGameMapScale;
	s[LIT("RoleCounters")] = c.RoleCounters;
	s[LIT("RoleCountersOnFullMap")] = c.RoleCountersOnFullMap;
	s[LIT("RoleCountersOnMinimap")] = c.RoleCountersOnMinimap;
	s[LIT("RoleCountersOnWebRadar")] = c.RoleCountersOnWebRadar;
	s[LIT("RoleCounterScope")] = c.RoleCounterScope;
	WriteColour(s, LIT("RoleCounterPoliceColour"), c.RoleCounterPoliceColour);
	WriteColour(s, LIT("RoleCounterCivilianColour"), c.RoleCounterCivilianColour);
	WriteColour(s, LIT("RoleCounterCriminalColour"), c.RoleCounterCriminalColour);
	WriteColour(s, LIT("MapCriminalColour"), c.MapCriminalColour);
	WriteColour(s, LIT("MapPoliceColour"), c.MapPoliceColour);
	WriteColour(s, LIT("MapCivilianColour"), c.MapCivilianColour);
	WriteColour(s, LIT("MapPoliceCarColour"), c.MapPoliceCarColour);
	return j;
}

void DeserializeRadar(RadarConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	const json empty = json::object();
	const auto& s = j.contains(name) ? j[name] : empty;
	c.ShowContainers = s.value(LIT("ShowContainers"), true);
	c.ShowDroppedBags = s.value(LIT("ShowDroppedBags"), true);
	c.ShowValuables = s.value(LIT("ShowValuables"), true);
	c.BushMode = s.value(LIT("BushMode"), c.BushMode);
	c.ShowLootNames = s.value(LIT("ShowLootNames"), true);
	c.ShowFilteredLootNames = s.value(LIT("ShowFilteredLootNames"), true);
	c.ShowPlayerNames = s.value(LIT("ShowPlayerNames"), true);
	c.ShowMap = s.value(LIT("ShowMap"), true);
	c.ShowInGameMapPlayerHeading = s.value(LIT("ShowInGameMapPlayerHeading"), true);
	if (!j.contains(name))
		return;
	c.Enabled = s.value(LIT("Enabled"), c.Enabled);
	c.Size = s.value(LIT("Size"), c.Size);
	c.Zoom = s.value(LIT("Zoom"), c.Zoom);
	c.Opacity = s.value(LIT("Opacity"), c.Opacity);
	c.ShowPlayers = s.value(LIT("ShowPlayers"), c.ShowPlayers);
	c.ShowVehicles = s.value(LIT("ShowVehicles"), c.ShowVehicles);
	c.ShowLoot = s.value(LIT("ShowLoot"), c.ShowLoot);
	c.MinLootValue = s.value(LIT("MinLootValue"), c.MinLootValue);
	c.ShowPlayerDistances = s.value(LIT("ShowPlayerDistances"), c.ShowPlayerDistances);
	c.RotateWithCamera = s.value(LIT("RotateWithCamera"), c.RotateWithCamera);
	c.PopoutWindow = s.value(LIT("PopoutWindow"), c.PopoutWindow);
	c.PopoutX = s.value(LIT("PopoutX"), c.PopoutX);
	c.PopoutY = s.value(LIT("PopoutY"), c.PopoutY);
	c.PopoutW = s.value(LIT("PopoutW"), c.PopoutW);
	c.PopoutH = s.value(LIT("PopoutH"), c.PopoutH);
	c.WebRadarEnabled = s.value(LIT("WebRadarEnabled"), c.WebRadarEnabled);
	c.WebRadarPort = s.value(LIT("WebRadarPort"), c.WebRadarPort);
	c.WebRadarAllowLan = s.value(LIT("WebRadarAllowLan"), c.WebRadarAllowLan);
	c.AutoMapSelect = s.value(LIT("AutoMapSelect"), c.AutoMapSelect);
	c.WebRadarRotateWithPlayer = s.value(LIT("WebRadarRotateWithPlayer"), c.WebRadarRotateWithPlayer);
	c.WebRadarFollowPlayer = s.value(LIT("WebRadarFollowPlayer"), c.WebRadarFollowPlayer);
	c.WorldMinX = s.value(LIT("WorldMinX"), c.WorldMinX);
	c.WorldMaxX = s.value(LIT("WorldMaxX"), c.WorldMaxX);
	c.WorldMinZ = s.value(LIT("WorldMinZ"), c.WorldMinZ);
	c.WorldMaxZ = s.value(LIT("WorldMaxZ"), c.WorldMaxZ);
	c.SelectedMap = s.value(LIT("SelectedMap"), c.SelectedMap);
	c.InGameMinimap = s.value(LIT("InGameMinimap"), c.InGameMinimap);
	c.InGameFullMap = s.value(LIT("InGameFullMap"), c.InGameFullMap);
	c.Hide3DEspOnFullMap = s.value(LIT("Hide3DEspOnFullMap"), c.Hide3DEspOnFullMap);
	c.InGameMapPlayers = s.value(LIT("InGameMapPlayers"), c.InGameMapPlayers);
	c.InGameMapVehicles = s.value(LIT("InGameMapVehicles"), c.InGameMapVehicles);
	c.InGameMapPlayerNames = s.value(LIT("InGameMapPlayerNames"), c.InGameMapPlayerNames);
	c.InGameMapDroppedBags = s.value(LIT("InGameMapDroppedBags"), c.InGameMapDroppedBags);
	c.InGameMapValuables = s.value(LIT("InGameMapValuables"), c.InGameMapValuables);
	c.InGameMapCargo = s.value(LIT("InGameMapCargo"), c.InGameMapCargo);
	c.InGameMapMinRarity = s.value(LIT("InGameMapMinRarity"), c.InGameMapMinRarity);
	c.InGameMapCargoMinRarity = s.value(LIT("InGameMapCargoMinRarity"), c.InGameMapCargoMinRarity);
	c.InGameMapScale = s.value(LIT("InGameMapScale"), c.InGameMapScale);
	c.RoleCounters = s.value(LIT("RoleCounters"), c.RoleCounters);
	c.RoleCountersOnFullMap = s.value(LIT("RoleCountersOnFullMap"), c.RoleCountersOnFullMap);
	c.RoleCountersOnMinimap = s.value(LIT("RoleCountersOnMinimap"), c.RoleCountersOnMinimap);
	c.RoleCountersOnWebRadar = s.value(LIT("RoleCountersOnWebRadar"), c.RoleCountersOnWebRadar);
	c.RoleCounterScope = s.value(LIT("RoleCounterScope"), c.RoleCounterScope);
	ReadColourStrict(j, name, LIT("RoleCounterPoliceColour"), c.RoleCounterPoliceColour);
	ReadColourStrict(j, name, LIT("RoleCounterCivilianColour"), c.RoleCounterCivilianColour);
	ReadColourStrict(j, name, LIT("RoleCounterCriminalColour"), c.RoleCounterCriminalColour);
	ReadColourStrict(j, name, LIT("MapCriminalColour"), c.MapCriminalColour);
	ReadColourStrict(j, name, LIT("MapPoliceColour"), c.MapPoliceColour);
	ReadColourStrict(j, name, LIT("MapCivilianColour"), c.MapCivilianColour);
	ReadColourStrict(j, name, LIT("MapPoliceCarColour"), c.MapPoliceCarColour);
}

// ---------------------------------------------------------------------------
// LootFilterConfig
// ---------------------------------------------------------------------------

json SerializeLootFilter(const LootFilterConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	auto& s = j[name];
	s[LIT("Enabled")] = c.Enabled;
	s[LIT("ShowOnMap")] = c.ShowOnMap;
	s[LIT("ShowOnMinimap")] = c.ShowOnMinimap;
	s[LIT("HideEmpty")] = c.HideEmpty;
	s[LIT("BaseDotSize")] = c.BaseDotSize;
	s[LIT("FontSize")] = c.FontSize;
	s[LIT("IconSize")] = c.IconSize;
	s[LIT("GlobalMaxDistance")] = c.GlobalMaxDistance;
	s[LIT("SortMode")] = c.SortMode;
	s[LIT("PriceMode")] = c.PriceMode;
	s[LIT("AuthorityLevel")] = c.AuthorityLevel;
	s[LIT("FilterTakenLoot")] = c.FilterTakenLoot;
	s[LIT("ReadVehicleInventories")] = c.ReadVehicleInventories;
	s[LIT("FilterByMinPrice")] = c.FilterByMinPrice;
	s[LIT("MinPrice")] = c.MinPrice;
	s[LIT("HighValueThreshold")] = c.HighValueThreshold;
	s[LIT("MidValueThreshold")] = c.MidValueThreshold;
	s[LIT("HighValuePulse")] = c.HighValuePulse;
	WriteColour(s, LIT("HighValueColour"), c.HighValueColour);
	WriteColour(s, LIT("MidValueColour"), c.MidValueColour);
	WriteColour(s, LIT("StandardColour"), c.StandardColour);

	auto& items = s[LIT("Items")];
	for (const auto& [id, item] : c.Items) {
		auto& entry = items[id];
		entry[LIT("v")] = item.visible;
		entry[LIT("f")] = static_cast<int>(item.flags);
		entry[LIT("d")] = item.maxDistance;
		entry[LIT("useGlobalDistance")] = item.useGlobalDistance;
		if (!item.customName.empty()) entry[LIT("customName")] = item.customName;
		entry[LIT("r")] = item.color.r;
		entry[LIT("g")] = item.color.g;
		entry[LIT("b")] = item.color.b;
		entry[LIT("a")] = item.color.a;
	}

	auto& sizing = s[LIT("Sizing")];
	for (std::size_t i = 0; i < c.Sizing.size(); ++i) {
		auto& entry = sizing[i];
		entry[LIT("i")] = c.Sizing[i].IconSize;
		entry[LIT("f")] = c.Sizing[i].FontSize;
		entry[LIT("d")] = c.Sizing[i].DotSize;
		entry[LIT("m")] = c.Sizing[i].MaxDistance;
	}
	return j;
}

void DeserializeLootFilter(LootFilterConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	if (!j.contains(name))
		return;
	const auto& s = j[name];
	c.Enabled = s.value(LIT("Enabled"), c.Enabled);
	c.ShowOnMap = s.value(LIT("ShowOnMap"), c.ShowOnMap);
	c.ShowOnMinimap = s.value(LIT("ShowOnMinimap"), c.ShowOnMinimap);
	c.HideEmpty = s.value(LIT("HideEmpty"), c.HideEmpty);
	c.BaseDotSize = s.value(LIT("BaseDotSize"), c.BaseDotSize);
	c.FontSize = s.value(LIT("FontSize"), c.FontSize);
	c.IconSize = s.value(LIT("IconSize"), c.IconSize);
	c.GlobalMaxDistance = s.value(LIT("GlobalMaxDistance"), c.GlobalMaxDistance);
	c.SortMode = s.value(LIT("SortMode"), c.SortMode);
	c.PriceMode = s.value(LIT("PriceMode"), c.PriceMode);
	c.AuthorityLevel = s.value(LIT("AuthorityLevel"), c.AuthorityLevel);
	c.FilterTakenLoot = s.value(LIT("FilterTakenLoot"), c.FilterTakenLoot);
	c.ReadVehicleInventories = s.value(LIT("ReadVehicleInventories"), c.ReadVehicleInventories);
	c.FilterByMinPrice = s.value(LIT("FilterByMinPrice"), c.FilterByMinPrice);
	c.MinPrice = s.value(LIT("MinPrice"), c.MinPrice);
	c.HighValueThreshold = s.value(LIT("HighValueThreshold"), c.HighValueThreshold);
	c.MidValueThreshold = s.value(LIT("MidValueThreshold"), c.MidValueThreshold);
	c.HighValuePulse = s.value(LIT("HighValuePulse"), c.HighValuePulse);

	ReadColourStrict(j, name, LIT("HighValueColour"), c.HighValueColour);
	ReadColourStrict(j, name, LIT("MidValueColour"), c.MidValueColour);
	ReadColourStrict(j, name, LIT("StandardColour"), c.StandardColour);

	c.InitDefaults();

	if (s.contains(LIT("Sizing"))) {
		const auto& sizing = s[LIT("Sizing")];
		for (std::size_t i = 0; i < c.Sizing.size() && i < sizing.size(); ++i) {
			const auto& entry = sizing[i];
			if (!entry.is_object()) continue;
			c.Sizing[i].IconSize = entry.value(LIT("i"), c.Sizing[i].IconSize);
			c.Sizing[i].FontSize = entry.value(LIT("f"), c.Sizing[i].FontSize);
			c.Sizing[i].DotSize  = entry.value(LIT("d"), c.Sizing[i].DotSize);
			c.Sizing[i].MaxDistance = entry.value(LIT("m"), c.Sizing[i].MaxDistance);
		}
	}

	if (s.contains(LIT("Items"))) {
		const auto& items = s[LIT("Items")];
		for (auto it = items.begin(); it != items.end(); ++it) {
			const auto& key = it.key();
			const auto& val = it.value();
			auto& item = c.Items[key];
			item.visible = val.value(LIT("v"), item.visible);
			if (val.contains(LIT("f")))
				item.flags = (std::uint8_t)val.value(LIT("f"), (int)item.flags);
			else if (val.contains(LIT("s"))) {
				switch (val.value(LIT("s"), 0)) {
				case 0: item.flags = LootFilter::RenderIcon; break;
				case 1: item.flags = LootFilter::RenderName; break;
				default: item.flags = LootFilter::RenderIcon | LootFilter::RenderName; break;
				}
			}
			item.maxDistance = val.value(LIT("d"), item.maxDistance);
			item.useGlobalDistance = val.value(LIT("useGlobalDistance"), item.maxDistance <= 0);
			item.customName = val.value(LIT("customName"), std::string{});
			constexpr std::string_view paintingPrefix = "original_picture_";
			if (key.starts_with(paintingPrefix) &&
				item.customName == "Painting " + key.substr(paintingPrefix.size()))
				item.customName.clear();
			item.color.r = val.value(LIT("r"), item.color.r);
			item.color.g = val.value(LIT("g"), item.color.g);
			item.color.b = val.value(LIT("b"), item.color.b);
			item.color.a = val.value(LIT("a"), item.color.a);
		}
	}
}

// ---------------------------------------------------------------------------
// SkinConfig
// ---------------------------------------------------------------------------

json SerializeSkin(const SkinConfig& c)
{
	json j;
	const std::string& name = c.GetConfigName();
	j[name][LIT("Enabled")] = c.Enabled;
	for (int i = 0; i < SkinConfig::kSlots; ++i) {
		j[name][std::string("Male") + SkinConfig::kSlotKeys[i]] = c.Male[i];
		j[name][std::string("Female") + SkinConfig::kSlotKeys[i]] = c.Female[i];
	}
	json weapons = json::object();
	for (const auto& [item, skin] : c.WeaponSkins)
		if (!skin.empty()) weapons[item] = skin;
	j[name][LIT("WeaponSkins")] = weapons;
	return j;
}

void DeserializeSkin(SkinConfig& c, const json& j)
{
	const std::string& name = c.GetConfigName();
	if (!j.contains(name))
		return;
	c.Enabled = j[name].value(LIT("Enabled"), c.Enabled);
	for (int i = 0; i < SkinConfig::kSlots; ++i) {
		c.Male[i] = j[name].value(std::string("Male") + SkinConfig::kSlotKeys[i], c.Male[i]);
		c.Female[i] = j[name].value(std::string("Female") + SkinConfig::kSlotKeys[i], c.Female[i]);
	}
	c.WeaponSkins.clear();
	if (j[name].contains(LIT("WeaponSkins")) && j[name][LIT("WeaponSkins")].is_object())
		for (const auto& [item, skin] : j[name][LIT("WeaponSkins")].items())
			if (skin.is_string()) c.WeaponSkins[item] = skin.get<std::string>();
}

} // namespace

std::string LootFilterConfig::ExportCode() const
{
	json out;
	out["version"] = 1;
	auto& items = out["items"];
	for (const auto& [id, item] : Items) {
		auto& entry = items[id];
		entry["v"] = item.visible;
		entry["f"] = static_cast<int>(item.flags);
		entry["d"] = item.maxDistance;
		entry["useGlobalDistance"] = item.useGlobalDistance;
		entry["r"] = item.color.r;
		entry["g"] = item.color.g;
		entry["b"] = item.color.b;
		entry["a"] = item.color.a;
	}
	std::string raw = out.dump(-1);
	std::string encoded;
	encoded.reserve(raw.size());
	for (char c : raw)
		encoded.push_back(c ^ 0x5A);
	static const char* kAlphabet =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string b64;
	b64.reserve((encoded.size() + 2) / 3 * 4);
	std::size_t i = 0;
	while (i < encoded.size()) {
		std::uint32_t a = static_cast<std::uint8_t>(encoded[i++]);
		std::uint32_t b = i < encoded.size() ? static_cast<std::uint8_t>(encoded[i++]) : 0;
		std::uint32_t c = i < encoded.size() ? static_cast<std::uint8_t>(encoded[i++]) : 0;
		std::uint32_t triple = (a << 16) | (b << 8) | c;
		b64.push_back(kAlphabet[(triple >> 18) & 0x3F]);
		b64.push_back(kAlphabet[(triple >> 12) & 0x3F]);
		b64.push_back(i > encoded.size() + 1 ? '=' : kAlphabet[(triple >> 6) & 0x3F]);
		b64.push_back(i > encoded.size()     ? '=' : kAlphabet[triple & 0x3F]);
	}
	return b64;
}

bool LootFilterConfig::ImportCode(const std::string& code)
{
	auto decodeChar = [](char c) -> int {
		if (c >= 'A' && c <= 'Z') return c - 'A';
		if (c >= 'a' && c <= 'z') return c - 'a' + 26;
		if (c >= '0' && c <= '9') return c - '0' + 52;
		if (c == '+') return 62;
		if (c == '/') return 63;
		return -1;
	};
	std::string decoded;
	decoded.reserve(code.size() * 3 / 4);
	for (std::size_t i = 0; i < code.size(); i += 4) {
		int a = i     < code.size() ? decodeChar(code[i])     : 0;
		int b = i + 1 < code.size() ? decodeChar(code[i + 1]) : 0;
		int c = i + 2 < code.size() ? decodeChar(code[i + 2]) : 0;
		int d = i + 3 < code.size() ? decodeChar(code[i + 3]) : 0;
		if (a < 0 || b < 0) return false;
		std::uint32_t triple = (a << 18) | (b << 12) |
			(c >= 0 ? c << 6 : 0) | (d >= 0 ? d : 0);
		decoded.push_back(static_cast<char>((triple >> 16) & 0xFF));
		if (i + 2 < code.size() && code[i + 2] != '=')
			decoded.push_back(static_cast<char>((triple >> 8) & 0xFF));
		if (i + 3 < code.size() && code[i + 3] != '=')
			decoded.push_back(static_cast<char>(triple & 0xFF));
	}
	for (char& c : decoded)
		c ^= 0x5A;
	try {
		auto in = json::parse(decoded);
		if (!in.contains("items")) return true;
		const auto& items = in["items"];
		for (auto it = items.begin(); it != items.end(); ++it) {
			const auto& key = it.key();
			const auto& val = it.value();
			auto& item = Items[key];
			item.visible = val.value("v", item.visible);
			if (val.contains("f"))
				item.flags = (std::uint8_t)val.value("f", (int)item.flags);
			else if (val.contains("s")) {
				switch (val.value("s", 0)) {
				case 0: item.flags = LootFilter::RenderIcon; break;
				case 1: item.flags = LootFilter::RenderName; break;
				default: item.flags = LootFilter::RenderIcon | LootFilter::RenderName; break;
				}
			}
			item.maxDistance = val.value("d", item.maxDistance);
			item.useGlobalDistance = val.value("useGlobalDistance",
				val.contains("d") ? item.maxDistance <= 0 : item.useGlobalDistance);
			item.color.r = val.value("r", item.color.r);
			item.color.g = val.value("g", item.color.g);
			item.color.b = val.value("b", item.color.b);
			item.color.a = val.value("a", item.color.a);
		}
		return true;
	} catch (...) {
		return false;
	}
}

std::string ConfigInstances::SerializeToJsonString(int indent)
{
	std::unique_lock<std::shared_mutex> lock(ConfigMutex);
	if (!Overlay.MemWriteMaster)
		DisableAllMemWriteFeatures();
	json jsoned;
	jsoned.merge_patch(SerializePlayer(Player));
	jsoned.merge_patch(SerializeOverlay(Overlay));
	jsoned.merge_patch(SerializeWorld(World));
	jsoned.merge_patch(SerializeAim(Aim));
	jsoned.merge_patch(SerializeRadar(Radar));
	jsoned.merge_patch(SerializeLootFilter(LootFilter));
	jsoned.merge_patch(SerializeSkin(Skin));
	return jsoned.dump(indent);
}

void ConfigInstances::DeserializeFromJsonString(const std::string& text)
{
	const json jsoned = json::parse(text);
	std::unique_lock<std::shared_mutex> lock(ConfigMutex);
	DeserializePlayer(Player, jsoned);
	DeserializeOverlay(Overlay, jsoned);
	DeserializeWorld(World, jsoned);
	DeserializeAim(Aim, jsoned);
	DeserializeRadar(Radar, jsoned);
	DeserializeLootFilter(LootFilter, jsoned);
	DeserializeSkin(Skin, jsoned);
	if (!Overlay.MemWriteMaster)
		DisableAllMemWriteFeatures();
}
