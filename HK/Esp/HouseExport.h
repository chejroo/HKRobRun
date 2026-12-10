#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace RobRunWorld { struct PlotState; }
namespace RobRunReader { struct Snapshot; }

namespace HouseExport {

struct Status {
    std::string map;
    std::size_t houseCount = 0;
    bool previousMap = false;
    bool pending = false;
    std::string result;
};

struct Area {
    std::string hex;
    std::string id;
    std::string name;
    std::string sector;
};

void Start();
void Stop();
void SetAutoExport(bool enabled);
void SetGrowRoomPlantLevels(bool enabled);
Status GetStatus();
void ExportNow();
bool OpenExportFolder();

// Only call these for verified map lifecycle changes. The reader's session
// generation also changes when objects such as cameras are rebuilt.
bool TrackBattle(std::uintptr_t battle);
void SetScanSource(std::uintptr_t battle, std::uintptr_t entities, std::string_view location, Area area);
void Detach();
std::uint64_t ScanToken(std::uintptr_t battle, std::uintptr_t entities);
void Remember(std::uint64_t token, const RobRunWorld::PlotState& live,
    const RobRunReader::Snapshot* snapshot, std::uint64_t now);

} // namespace HouseExport
