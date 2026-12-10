#include "pch.h"
#include "HouseExport.h"
#include "HouseInfo.h"
#include <ShlObj.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <thread>

#pragma comment(lib, "shell32.lib")

namespace HouseExport {
namespace {

struct MapCache {
    std::string location;
    Area area;
    std::shared_ptr<const RobRunWorld::PlotState> plots;
};

using Clock = std::chrono::system_clock;

struct Request {
    MapCache map;
    Clock::time_point time;
    std::uint64_t tick = 0;
    std::uint64_t sequence = 0;
    bool previousMap = false;
    bool showPlantLevels = false;
};

std::mutex stateMutex;
std::condition_variable requestsReady;
std::atomic<bool> autoExport{false};
std::atomic<bool> growRoomPlantLevels{false};
std::uintptr_t activeBattle = 0;
std::uintptr_t scanEntities = 0;
std::uint64_t mapToken = 0;
MapCache currentMap;
MapCache lastMap;
std::deque<Request> requests;
std::uint64_t nextSequence = 0;
std::thread writer;
bool stopping = true;
bool writing = false;
std::string lastResult;

std::string MapName(const MapCache& map)
{
    return map.location.empty() ? "Unknown map" : map.location;
}

std::string DisplayHex(const std::string& id)
{
    std::uint32_t index = 0;
    const auto end = id.data() + id.size();
    const auto parsed = std::from_chars(id.data(), end, index);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return "Unavailable";
    return std::to_string(static_cast<std::uint64_t>(index) + 1);
}

void QueueExport(const MapCache& map, bool previousMap)
{
    if (stopping) return;
    requests.push_back({map, Clock::now(), GetTickCount64(), ++nextSequence, previousMap,
        growRoomPlantLevels.load(std::memory_order_relaxed)});
    requestsReady.notify_one();
}

void CloseMap(bool allowAutoExport)
{
    ++mapToken;
    scanEntities = 0;
    if (currentMap.plots) {
        lastMap = std::move(currentMap);
        if (allowAutoExport && autoExport.load(std::memory_order_relaxed))
            QueueExport(lastMap, true);
    }
    currentMap = {};
}

std::string UtcTime(Clock::time_point time, const char* format)
{
    const auto seconds = Clock::to_time_t(time);
    std::tm utc{};
    gmtime_s(&utc, &seconds);
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::put_time(&utc, format);
    return text.str();
}

std::string FileMapName(const MapCache& map)
{
    std::string safe = map.location.substr(0, 64);
    for (char& c : safe) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            continue;
        c = '_';
    }
    return safe.empty() ? "unknown-map" : safe;
}

void WriteBuilding(std::ostream& out, const RobRunWorld::BuildingInfo& building,
    const LootFilterConfig& catalog, std::uint64_t observedAt, bool showPlantLevels, bool hasMoneyTableState = false)
{
    const auto label = HouseInfo::BuildingLine(building);
    if (label.empty()) return;
    out << "  " << label << '\n';
    const auto writeCargo = [&](const std::vector<RobRunWorld::WorkbenchCargo>& items, bool available) {
        for (const auto& item : items)
            out << "      " << HouseInfo::WorkbenchCargoLine(item, catalog).text << '\n';
        if (!available)
            out << (items.empty() ? "      Contents unavailable\n" : "      Some contents unavailable\n");
        else if (items.empty())
            out << "      Empty\n";
    };

    if (!building.doorsAvailable) out << "    Door state unavailable\n";
    for (const auto& line : HouseInfo::GarageLines(building, catalog))
        out << "    " << line << '\n';
    if (hasMoneyTableState && !building.moneyTableAvailable) out << "    Money table state unavailable\n";
    if (building.moneyTable) {
        const auto& table = *building.moneyTable;
        const auto time = table.timerObservedAtMs ? table.timerObservedAtMs : observedAt;
        out << "    Money Table | " << HouseInfo::MoneyStatus(table, time) << '\n'
            << "      " << HouseInfo::MoneyAmounts(table) << '\n'
            << "      " << HouseInfo::CounterSummary(table) << '\n';
    }
    for (const auto& bench : building.workbenches) {
        out << "    " << HouseInfo::WorkbenchName(bench.kind) << '\n';
        const auto time = bench.timerObservedAtMs ? bench.timerObservedAtMs : observedAt;
        const auto progress = HouseInfo::WorkbenchProgress(bench, time);
        if (!progress.empty()) out << "      " << progress << '\n';
        if (bench.processingCount > 0) out << "      " << bench.processingCount << " in progress\n";
        if (bench.outputsLeft >= 0) out << "      " << bench.outputsLeft << " outputs remaining\n";
        const bool showLevel = showPlantLevels || bench.kind == RobRunWorld::WorkbenchKind::LabFreezer;
        for (const auto& plant : bench.plants)
            out << "      " << HouseInfo::PlantLine(plant, catalog, showLevel).text << '\n';
        if (!bench.cargo.empty() || !bench.contentsAvailable || !bench.processingCount)
            writeCargo(bench.cargo, bench.contentsAvailable);
    }
    if (building.workbenchesUnavailable) out << "    Some workbench details unavailable\n";
    for (const auto& slot : building.furniture) {
        out << "    " << HouseInfo::FurnitureLine(slot, catalog) << '\n';
        if (slot.shelving && slot.occupied) writeCargo(slot.cargo, slot.contentsAvailable);
    }
    if (building.furnitureUnavailable) out << "    Some furniture slots unavailable\n";
}

void WriteReport(std::ostream& out, const Request& request, const LootFilterConfig& catalog)
{
    const auto& plots = request.map.plots->plots;
    out.imbue(std::locale::classic());
    out << "House Info\nMap: " << MapName(request.map)
        << "\nHex: " << DisplayHex(request.map.area.hex)
        << "\nArea: " << (!request.map.area.name.empty() ? request.map.area.name :
            !request.map.area.id.empty() && request.map.area.id != request.map.location ?
                request.map.area.id : "Unavailable")
        << "\nExported: " << UtcTime(request.time, "%Y-%m-%d %H:%M:%SZ")
        << "\nCached houses: " << plots.size() << "\nTimers reflect the time of observation.\n";
    out << std::fixed << std::setprecision(2);
    for (const auto& plot : plots) {
        out << "\nSlot " << plot.slotIndex << " | " << HouseInfo::OwnerLabel(plot, {})
            << " | Plot " << plot.plotId << '\n'
            << "  Position (x, y, z): " << plot.position.x << ", " << plot.position.y << ", "
            << plot.position.z << '\n';
        if (plot.observedAtMs) {
            const auto age = request.tick - std::min(request.tick, plot.observedAtMs);
            out << "  Last seen: " << UtcTime(request.time - std::chrono::milliseconds(age),
                "%Y-%m-%d %H:%M:%SZ");
            if (request.previousMap || plot.lastSeen) out << " (cached)";
            out << '\n';
        }
        const auto defense = HouseInfo::SummarizeDefense(plot);
        out << "  " << (defense.raided ? "Raided" : "Not raided")
            << " / Doors " << defense.doorsOpen << '/' << defense.doorCount << " open\n";
        if (defense.raidLocked) out << "  Raid locked\n";
        if (!plot.mainBuildingAvailable) out << "  Main building state unavailable\n";
        if (!plot.compoundWallAvailable) out << "  Compound wall state unavailable\n";
        if (!plot.outbuildingsAvailable) out << "  Outbuilding state unavailable\n";
        WriteBuilding(out, plot.mainBuilding, catalog, plot.observedAtMs, request.showPlantLevels, true);
        WriteBuilding(out, plot.compoundWall, catalog, plot.observedAtMs, request.showPlantLevels);
        for (const auto& room : plot.outbuildings)
            WriteBuilding(out, room, catalog, plot.observedAtMs, request.showPlantLevels);
        if (plot.workbenchesUnavailable) out << "  Some room details unavailable\n";
    }
}

std::filesystem::path ExportDirectory()
{
    wchar_t localAppData[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData)))
        return {};
    return std::filesystem::path(localAppData) / L"HK" / L"rr" / L"HouseExports";
}

std::string SaveReport(const Request& request, const LootFilterConfig& catalog)
{
    const auto directory = ExportDirectory();
    if (directory.empty())
        return "House export failed. Local AppData is unavailable.";

    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return "House export failed. Could not create the HouseExports folder. " + error.message();

    const auto filename = UtcTime(request.time, "%Y%m%dT%H%M%SZ") + "-" + FileMapName(request.map) + "-"
        + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(request.sequence) + ".txt";
    const auto path = directory / filename;
    auto temporary = path;
    temporary += L".tmp";

    // Format first so a formatting failure cannot leave a temporary file.
    std::ostringstream report;
    WriteReport(report, request, catalog);
    const auto contents = std::move(report).str();
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) return "House export failed. Could not open a temporary file in HouseExports.";
    output << contents;
    output.close();
    if (output && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
        const auto utf8 = path.u8string();
        return "Saved " + std::string(utf8.begin(), utf8.end());
    }
    std::filesystem::remove(temporary, error);
    return "House export failed. Could not finish writing the report in HouseExports.";
}

void WriteRequests()
{
    LootFilterConfig catalog("HouseExport");
    std::unique_lock lock(stateMutex);
    for (;;) {
        requestsReady.wait(lock, [] { return stopping || !requests.empty(); });
        if (requests.empty()) return;
        auto request = std::move(requests.front());
        requests.pop_front();
        writing = true;
        lock.unlock();

        std::string result;
        try {
            result = SaveReport(request, catalog);
        } catch (const std::exception& error) {
            result = std::string("House export failed. ") + error.what();
        }

        lock.lock();
        lastResult = std::move(result);
        writing = false;
    }
}

} // namespace

void Start()
{
    std::lock_guard lock(stateMutex);
    if (writer.joinable()) return;
    stopping = false;
    writer = std::thread(WriteRequests);
}

void Stop()
{
    {
        std::lock_guard lock(stateMutex);
        stopping = true;
    }
    requestsReady.notify_one();
    if (writer.joinable()) writer.join();
}

void SetAutoExport(bool enabled)
{
    autoExport.store(enabled, std::memory_order_relaxed);
}

void SetGrowRoomPlantLevels(bool enabled)
{
    growRoomPlantLevels.store(enabled, std::memory_order_relaxed);
}

Status GetStatus()
{
    std::lock_guard lock(stateMutex);
    const bool previous = !currentMap.plots && static_cast<bool>(lastMap.plots);
    const auto& map = previous ? lastMap : currentMap;
    return {MapName(map), map.plots ? map.plots->plots.size() : 0, previous,
        writing || !requests.empty(), lastResult};
}

void ExportNow()
{
    std::lock_guard lock(stateMutex);
    if (currentMap.plots) QueueExport(currentMap, false);
    else if (lastMap.plots) QueueExport(lastMap, true);
}

bool OpenExportFolder()
{
    const auto directory = ExportDirectory();
    if (directory.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    return !error && reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool TrackBattle(std::uintptr_t battle)
{
    std::lock_guard lock(stateMutex);
    if (activeBattle == battle) return false;
    CloseMap(true);
    activeBattle = battle;
    return true;
}

void SetScanSource(std::uintptr_t battle, std::uintptr_t entities, std::string_view location, Area area)
{
    std::lock_guard lock(stateMutex);
    if (!battle || battle != activeBattle) return;
    const auto changed = [](std::string_view oldId, std::string_view newId) {
        return !oldId.empty() && !newId.empty() && oldId != newId;
    };
    if (changed(currentMap.location, location) || changed(currentMap.area.hex, area.hex) ||
        changed(currentMap.area.id, area.id) || changed(currentMap.area.sector, area.sector)) {
        CloseMap(true);
    } else if (entities != scanEntities && ((!currentMap.location.empty() && location.empty()) ||
        (!currentMap.area.hex.empty() && area.hex.empty()) || (!currentMap.area.id.empty() && area.id.empty()) ||
        (!currentMap.area.sector.empty() && area.sector.empty()))) {
        // Wait for known map identifiers before admitting a different entities model.
        return;
    }
    if (!location.empty()) currentMap.location = location;
    if (!area.hex.empty()) currentMap.area.hex = std::move(area.hex);
    if (!area.id.empty()) currentMap.area.id = std::move(area.id);
    if (!area.name.empty()) currentMap.area.name = std::move(area.name);
    if (!area.sector.empty()) currentMap.area.sector = std::move(area.sector);
    scanEntities = entities;
}

void Detach()
{
    std::lock_guard lock(stateMutex);
    CloseMap(false);
    activeBattle = 0;
}

std::uint64_t ScanToken(std::uintptr_t battle, std::uintptr_t entities)
{
    std::lock_guard lock(stateMutex);
    return battle && battle == activeBattle && entities && entities == scanEntities ? mapToken : 0;
}

void Remember(std::uint64_t token, const RobRunWorld::PlotState& live,
    const RobRunReader::Snapshot* snapshot, std::uint64_t now)
{
    if (!token) return;
    std::shared_ptr<const RobRunWorld::PlotState> previous;
    {
        std::lock_guard lock(stateMutex);
        if (token != mapToken) return;
        previous = currentMap.plots;
    }
    if (!previous && std::none_of(live.plots.begin(), live.plots.end(),
        [](const auto& plot) { return plot.workbenchesScanned; })) return;

    auto next = previous ? std::make_shared<RobRunWorld::PlotState>(*previous)
        : std::make_shared<RobRunWorld::PlotState>();
    next->Remember(live, now);
    if (snapshot) {
        for (auto& plot : next->plots) {
            if (!plot.ownerPublicId || !*plot.ownerPublicId || !plot.ownerName.empty()) continue;
            const auto owner = std::find_if(snapshot->entities.begin(), snapshot->entities.end(),
                [&](const auto& player) { return player.publicId == *plot.ownerPublicId && !player.nicknameUtf8.empty(); });
            if (owner != snapshot->entities.end()) plot.ownerName = owner->nicknameUtf8;
        }
    }

    std::lock_guard lock(stateMutex);
    if (token == mapToken && next->valid) currentMap.plots = std::move(next);
}

} // namespace HouseExport
