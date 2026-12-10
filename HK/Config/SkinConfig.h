#pragma once
#include "pch.h"
#include <map>

// Cosmetic skin changer settings (see SDK/SkinChanger.h). Items are stored by
// the game's id string, per slot and separately for male and female
// characters, and applied automatically in every match while Enabled is on.
// An empty id keeps the real item.
class SkinConfig
{
    std::string ConfigName;

public:
    // Must match SkinChanger::kSlotCount and its slot order.
    static constexpr int kSlots = 4;
    static constexpr const char* kSlotKeys[kSlots] = { "Outfit", "Mask", "Bag", "Keychain" };

    SkinConfig(const std::string& name) { ConfigName = name; }
    const std::string& GetConfigName() const { return ConfigName; }

    bool Enabled = false;
    std::string Male[kSlots];
    std::string Female[kSlots];
    // Weapon type (skin id prefix, e.g. "rc_556") -> chosen skin id.
    std::map<std::string, std::string> WeaponSkins;
};
