#pragma once
#include <array>
#include <string_view>

namespace RobRunReader {

enum class PlayerRole { Unknown, Settler, Citizen, Robber, Cop, ClanBattleMember, Prisoner, Hubber, Count };

inline constexpr std::array<std::string_view, static_cast<unsigned>(PlayerRole::Count)> PlayerRoleLabels{
    "Unknown", "Settler", "Citizen", "Robber", "Cop", "Clan Battle Member", "Prisoner", "Hubber"
};

inline constexpr PlayerRole RoleIdentity(int id, std::string_view name)
{
    for (unsigned i = 1; i < PlayerRoleLabels.size(); ++i)
        if (PlayerRoleLabels[i] == name) return static_cast<PlayerRole>(i);
    if (id == 1257638368) return PlayerRole::Robber;
    if (id == 6) return PlayerRole::Hubber;
    return PlayerRole::Unknown;
}

inline constexpr std::string_view PlayerRoleName(PlayerRole role)
{
    return PlayerRoleLabels[static_cast<unsigned>(role)];
}

inline constexpr PlayerRole RegisteredRole(std::string_view id)
{
    if (id == "settler") return PlayerRole::Settler;
    if (id == "citizen") return PlayerRole::Citizen;
    if (id == "robber") return PlayerRole::Robber;
    if (id == "cop") return PlayerRole::Cop;
    if (id == "clanbattlemember") return PlayerRole::ClanBattleMember;
    if (id == "prisoner") return PlayerRole::Prisoner;
    if (id == "hubber") return PlayerRole::Hubber;
    return PlayerRole::Unknown;
}

} // namespace RobRunReader
