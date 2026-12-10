#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace LootyBay {

inline constexpr std::int64_t VisitLimitMs = 40 * 60 * 1000;

enum class Location { Unknown, Outside, City };

inline Location ClassifyLocation(std::string_view areaId, std::string_view battleId)
{
    const auto normalize = [](std::string_view id) {
        std::string result;
        for (unsigned char c : id) {
            if (std::isalnum(c)) result += static_cast<char>(std::tolower(c));
        }
        return result;
    };
    const auto isCity = [](std::string_view id) {
        return id == "city" || id == "lootybay" || id == "lootiebay" ||
            id == "shootercity" || id == "cityshooter" ||
            id == "cityshootersolo" || id == "cityshooterparty";
    };
    const auto battle = normalize(battleId);
    const auto area = normalize(areaId);
    if (battle.starts_with("cityclan") || battle.starts_with("clanbattle")) return Location::Outside;
    if (!area.empty()) return isCity(area) ? Location::City : Location::Outside;
    if (!battle.empty()) return isCity(battle) ? Location::City : Location::Outside;
    return Location::Unknown;
}

struct DeadlineSample {
    std::int64_t serverDeadlineMs;
    std::int64_t remainingMs;
    std::uint64_t sampledAtMs;

    std::int64_t RemainingAt(std::uint64_t now) const
    {
        return remainingMs - static_cast<std::int64_t>(now - std::min(now, sampledAtMs));
    }
};

struct Readout {
    unsigned elapsedSeconds;
    std::optional<unsigned> remainingSeconds;
    bool estimated;
};

struct Visit {
    std::uint64_t firstSeenMs;
    bool witnessedEntry;
    std::optional<DeadlineSample> deadline;

    Readout At(std::uint64_t now) const
    {
        const auto observedMs = static_cast<std::int64_t>(now - std::min(now, firstSeenMs));
        const auto remainingMs = deadline ? deadline->RemainingAt(now) : VisitLimitMs - observedMs;
        const auto elapsedSeconds = static_cast<unsigned>(std::max<std::int64_t>(VisitLimitMs - remainingMs, 0) / 1000);
        if (!deadline && !witnessedEntry) return {elapsedSeconds, std::nullopt, false};
        return {elapsedSeconds, static_cast<unsigned>((std::clamp<std::int64_t>(remainingMs, 0, VisitLimitMs) + 999) / 1000),
            !deadline};
    }
};

// Owned by the snapshot worker. Root pairs prevent a stale timing sample from
// being published while the next location is loading.
class Tracker {
public:
    void Leave()
    {
        visit.reset();
        sawOutside = true;
    }

    void Observe(Location location, std::uintptr_t battle, std::uintptr_t entities, std::uint64_t now)
    {
        if (location == Location::Outside) {
            Leave();
        } else if (location == Location::City && !Current(battle, entities)) {
            visit = Visit{now, sawOutside, std::nullopt};
            visitBattle = battle;
            visitEntities = entities;
            sawOutside = false;
        }
    }

    const Visit* Current(std::uintptr_t battle, std::uintptr_t entities) const
    {
        return visit && visitBattle == battle && visitEntities == entities ? &*visit : nullptr;
    }

    void SyncDeadline(std::int64_t deadlineMs, std::int64_t serverNowMs, std::uint64_t now)
    {
        constexpr std::int64_t minUnixTimeMs = 1'000'000'000'000;
        constexpr std::int64_t maxUnixTimeMs = 9'999'999'999'999;
        if (!visit || serverNowMs < minUnixTimeMs || serverNowMs > maxUnixTimeMs ||
            deadlineMs < minUnixTimeMs || deadlineMs > maxUnixTimeMs) return;
        auto remainingMs = deadlineMs - serverNowMs;
        if (remainingMs < -VisitLimitMs || remainingMs > VisitLimitMs + 5'000) return;

        // A delayed copy of the same game clock sample must never add time.
        if (visit->deadline && visit->deadline->serverDeadlineMs == deadlineMs)
            remainingMs = std::min(remainingMs, visit->deadline->RemainingAt(now));
        visit->deadline = DeadlineSample{deadlineMs, remainingMs, now};
    }

private:
    std::optional<Visit> visit;
    std::uintptr_t visitBattle = 0;
    std::uintptr_t visitEntities = 0;
    bool sawOutside = false;
};

} // namespace LootyBay
