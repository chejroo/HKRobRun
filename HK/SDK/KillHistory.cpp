#include "pch.h"
#include "json.hpp"
#include "KillHistory.h"
#include "Il2Cpp.h"
#include "RobRunMemory.h"
#include "RobRunSDK.h"

#include <ShlObj.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

namespace KillHistory {
namespace {

using Json = nlohmann::json;

std::mutex historyMutex;
std::condition_variable historyChanged;
std::shared_ptr<const History> history = std::make_shared<const History>();
std::filesystem::path historyPath;
HANDLE historyLock = nullptr;
std::thread writer;
bool stopping = false;
std::uint64_t revision = 0;
std::atomic<bool> storageError{false};
std::atomic<SourceState> sourceState{SourceState::WaitingForMatch};

struct Source {
    std::uintptr_t battle = 0;
    std::uintptr_t updater = 0;
    std::uint64_t localPublicId = 0;
    std::uint32_t processId = 0;
    bool operator==(const Source&) const = default;
};

std::mutex sourceMutex;
std::mutex captureMutex;
std::condition_variable sourceChanged;
Source currentSource;
std::thread collector;
bool stopCollector = false;

std::filesystem::path HistoryPath()
{
    wchar_t localAppData[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData)))
        return {};
    return std::filesystem::path(localAppData) / L"HK" / L"rr" / L"kill-history.json";
}

bool LoadEntries(const Json& rows, std::vector<Entry>& entries)
{
    if (!rows.is_array()) return false;
    for (const auto& row : rows) {
        if (!row.is_object()) return false;
        const auto time = row.find("observedAt");
        const auto name = row.find("opponent");
        if (time == row.end() || !time->is_number_integer() ||
            name == row.end() || !name->is_string())
            return false;
        if (time->is_number_unsigned() &&
            time->get<std::uint64_t>() > INT64_MAX)
            return false;
        Entry entry{time->get<std::int64_t>(), name->get<std::string>()};
        if (entry.observedAt <= 0 || entry.opponent.empty()) return false;
        entries.push_back(std::move(entry));
    }
    return true;
}

bool LoadHistory(const std::filesystem::path& path, History& result)
{
    if (path.empty()) return false;
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error || !exists) return !error;

    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    const auto data = Json::parse(input, nullptr, false);
    if (!data.is_object()) return false;
    const auto kills = data.find("kills");
    const auto deaths = data.find("deaths");
    return kills != data.end() && deaths != data.end() &&
        LoadEntries(*kills, result.kills) && LoadEntries(*deaths, result.deaths);
}

Json SaveEntries(const std::vector<Entry>& entries)
{
    auto rows = Json::array();
    for (const auto& entry : entries)
        rows.push_back({{"observedAt", entry.observedAt}, {"opponent", entry.opponent}});
    return rows;
}

bool SaveHistory(const History& current)
{
    std::error_code error;
    std::filesystem::create_directories(historyPath.parent_path(), error);
    if (error) return false;

    auto temporary = historyPath;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    const Json data{{"kills", SaveEntries(current.kills)}, {"deaths", SaveEntries(current.deaths)}};
    output << data.dump(-1, ' ', false, Json::error_handler_t::replace) << '\n';
    output.close();
    if (output && MoveFileExW(temporary.c_str(), historyPath.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;

    std::filesystem::remove(temporary, error);
    return false;
}

void WriteChanges()
{
    std::uint64_t savedRevision = 0;
    std::unique_lock lock(historyMutex);
    for (;;) {
        historyChanged.wait(lock, [&] { return stopping || savedRevision != revision; });
        if (savedRevision == revision) return;

        const auto pending = history;
        const auto pendingRevision = revision;
        const bool finalWrite = stopping;
        lock.unlock();
        bool saved = false;
        try {
            saved = SaveHistory(*pending);
        } catch (const std::exception&) {
            saved = false;
        }
        storageError.store(!saved, std::memory_order_relaxed);
        lock.lock();
        if (finalWrite) return;
        if (saved)
            savedRevision = pendingRevision;
        else
            historyChanged.wait_for(lock, std::chrono::seconds(1), [] { return stopping; });
    }
}

void Record(History events)
{
    if (events.kills.empty() && events.deaths.empty()) return;
    {
        std::lock_guard lock(historyMutex);
        auto next = std::make_shared<History>(*history);
        for (auto& entry : events.kills) next->kills.push_back(std::move(entry));
        for (auto& entry : events.deaths) next->deaths.push_back(std::move(entry));
        history = std::move(next);
        ++revision;
    }
    historyChanged.notify_one();
}

enum class ManagedType : std::uint8_t { Int64 = 0x0a, String = 0x0e, Class = 0x12, Generic = 0x15 };

std::uint32_t FieldOffset(std::uintptr_t klass, const char* name, ManagedType type, int minimum)
{
    Il2Cpp::Field field;
    if (!Il2Cpp::FindField(klass, name, field, false) ||
        field.typeCode != static_cast<std::uint8_t>(type) ||
        field.offset < minimum || field.offset > 0x2000)
        return 0;
    return static_cast<std::uint32_t>(field.offset);
}

template <class T>
bool ReadFresh(std::uintptr_t address, T& value)
{
    return RobRunMemory::ReadBytesFresh(address, &value, sizeof(value));
}

std::uintptr_t ResolveNotificationList(const Source& source)
{
    // BattleUpdater holds the unformatted List<ClientNotification>. The HUD
    // entries derived from it contain text and colors but discard player IDs.
    std::uintptr_t type = 0;
    if (!ReadFresh(source.updater, type)) return 0;
    if (Il2Cpp::ClassNameOfClass(type) != "BattleUpdater") return 0;
    const auto battleOffset = FieldOffset(type, "_battleModel", ManagedType::Class, 0x10);
    const auto listOffset = FieldOffset(type, "_clientNotifications", ManagedType::Generic, 0x10);
    std::uintptr_t battle = 0, list = 0;
    if (!battleOffset || !listOffset ||
        !ReadFresh(source.updater + battleOffset, battle) || battle != source.battle ||
        !ReadFresh(source.updater + listOffset, list) ||
        !Il2Cpp::IsClass(list, "List`1"))
        return 0;
    return list;
}

struct NotificationLayout {
    std::uintptr_t type = 0;
    std::array<std::uint32_t, 5> offsets{};
    std::uint32_t begin = 0;
    std::uint32_t size = 0;
};

NotificationLayout ResolveLayout(std::uintptr_t type)
{
    NotificationLayout layout;
    layout.offsets = {
        FieldOffset(type, "<ActorPublicId>k__BackingField", ManagedType::Int64, 0x10),
        FieldOffset(type, "<TargetPublicId>k__BackingField", ManagedType::Int64, 0x10),
        FieldOffset(type, "<ActorName>k__BackingField", ManagedType::String, 0x10),
        FieldOffset(type, "<TargetName>k__BackingField", ManagedType::String, 0x10),
        FieldOffset(type, "<Reason>k__BackingField", ManagedType::Class, 0x10),
    };
    const auto bounds = std::minmax_element(layout.offsets.begin(), layout.offsets.end());
    layout.begin = *bounds.first;
    layout.size = *bounds.second - layout.begin + sizeof(std::uint64_t);
    if (layout.begin && layout.size <= 256) layout.type = type;
    return layout;
}

struct Reasons {
    std::uintptr_t murdered = 0;
    std::uintptr_t knockoutFinish = 0;

    bool Resolve(std::uintptr_t reason)
    {
        const auto type = Il2Cpp::ClassOf(reason);
        if (Il2Cpp::ClassNameOfClass(type) != "KillLogReasonDescription") return false;
        const auto statics = Il2Cpp::GetStaticFieldsForClass(type);
        const auto murderOffset = FieldOffset(type, "<Murdered>k__BackingField", ManagedType::Class, 0);
        const auto finishOffset = FieldOffset(type, "<KnockoutFinish>k__BackingField", ManagedType::Class, 0);
        if (!statics || !murderOffset || !finishOffset) return false;
        return ReadFresh(statics + murderOffset, murdered) && murdered > 0x10000 &&
            ReadFresh(statics + finishOffset, knockoutFinish) && knockoutFinish > 0x10000 &&
            murdered != knockoutFinish;
    }
};

enum class NotificationStatus { Ignored, Recognized, Unsupported };

NotificationStatus ReadNotification(std::uintptr_t notification, std::uint64_t localPublicId,
    NotificationLayout& layout, Reasons& reasons, History& events)
{
    std::uintptr_t type = 0;
    if (notification <= 0x10000 || !ReadFresh(notification, type) || !type)
        return NotificationStatus::Ignored;
    if (type != layout.type) {
        if (Il2Cpp::ClassNameOfClass(type) != "KillLog") return NotificationStatus::Ignored;
        const auto resolved = ResolveLayout(type);
        if (!resolved.type) return NotificationStatus::Unsupported;
        layout = resolved;
        reasons = {};
    }

    std::array<std::uint8_t, 256> bytes{};
    if (!RobRunMemory::ReadBytesFresh(notification + layout.begin, bytes.data(), layout.size))
        return NotificationStatus::Ignored;
    std::array<std::uint64_t, 5> fields{};
    for (std::size_t i = 0; i < fields.size(); ++i)
        std::memcpy(&fields[i], bytes.data() + layout.offsets[i] - layout.begin, sizeof(fields[i]));
    const auto [actor, target, actorName, targetName, reason] = fields;
    if (!actor || !target || actor > INT64_MAX || target > INT64_MAX || actor == target ||
        (actor != localPublicId && target != localPublicId))
        return NotificationStatus::Ignored;
    if (!reasons.knockoutFinish && !reasons.Resolve(reason)) {
        reasons = {};
        return NotificationStatus::Unsupported;
    }
    if (reason != reasons.murdered && reason != reasons.knockoutFinish)
        return NotificationStatus::Recognized;

    const bool isKill = actor == localPublicId;
    std::wstring name;
    RobRunMemory::ReadString(isKill ? targetName : actorName, name, 128);
    auto nickname = RobRunMemory::WideToUtf8(name);
    // Keep a notification name on one line in the history table.
    std::replace_if(nickname.begin(), nickname.end(), [](unsigned char ch) { return ch < 0x20; }, ' ');
    if (nickname.empty()) nickname = "Unknown player";
    auto& entries = isKill ? events.kills : events.deaths;
    entries.push_back({std::time(nullptr), std::move(nickname)});
    return NotificationStatus::Recognized;
}

struct Cursor {
    std::uintptr_t list = 0;
    std::uint32_t processId = 0;
    std::uint64_t localPublicId = 0;
    std::uint32_t version = 0;
    bool compatible = true;
    std::vector<std::uintptr_t> notifications;
    NotificationLayout layout;
    Reasons reasons;
};

bool ReadNotifications(const Source& source, std::uintptr_t list, Cursor& cursor)
{
    // Clear and Add both advance the list version. An empty list takes one
    // fresh read, and a nonempty list goes through the stable snapshot reader.
    struct ListState { std::intptr_t items; std::int32_t count; std::uint32_t version; } state{};
    constexpr int kMaxNotifications = 256;
    if (!ReadFresh(list + rr::List::items, state) || state.items <= 0x10000 ||
        state.count < 0 || state.count > kMaxNotifications)
        return false;

    const bool sameList = cursor.list == list && cursor.processId == source.processId &&
        cursor.localPublicId == source.localPublicId;
    if (sameList && cursor.version == state.version &&
        cursor.notifications.size() == static_cast<std::size_t>(state.count))
        return cursor.compatible;

    std::vector<std::uintptr_t> notifications;
    auto version = state.version;
    if (state.count && !RobRunMemory::ReadListFresh(list, notifications, kMaxNotifications, &version))
        return false;
    if (!sameList) {
        // Establish a baseline on attachment so reopening the app cannot
        // re-import an event still present in the game.
        cursor = {};
        cursor.list = list;
        cursor.processId = source.processId;
        cursor.localPublicId = source.localPublicId;
    } else {
        const auto oldSize = cursor.notifications.size();
        const bool appended = notifications.size() >= oldSize &&
            version - cursor.version == notifications.size() - oldSize &&
            std::equal(cursor.notifications.begin(), cursor.notifications.end(), notifications.begin());
        History events;
        for (auto i = appended ? oldSize : std::size_t{0}; i < notifications.size(); ++i) {
            const auto status = ReadNotification(notifications[i], source.localPublicId,
                cursor.layout, cursor.reasons, events);
            if (status != NotificationStatus::Ignored)
                cursor.compatible = status == NotificationStatus::Recognized;
        }
        Record(std::move(events));
    }
    cursor.version = version;
    cursor.notifications = std::move(notifications);
    return cursor.compatible;
}

void CollectNotifications()
{
    using namespace std::chrono_literals;
    Source active;
    Cursor cursor;
    std::uintptr_t list = 0;
    std::uint64_t nextResolve = 0;
    std::uint64_t lastReady = 0;
    std::unique_lock lock(sourceMutex);
    while (!stopCollector) {
        if (!currentSource.battle) {
            active = {};
            sourceChanged.wait(lock, [] { return stopCollector || currentSource.battle; });
            continue;
        }
        if (active != currentSource) {
            active = currentSource;
            nextResolve = 0;
            list = 0;
            lastReady = 0;
        }
        lock.unlock();
        {
            // Detach waits for an in-flight read. Ordinary source updates
            // take only sourceMutex, so the pose worker can publish promptly.
            std::lock_guard captureLock(captureMutex);
            lock.lock();
            if (stopCollector || currentSource != active) continue;
            lock.unlock();

            const auto now = GetTickCount64();
            bool ready = false;
            try {
                if (now >= nextResolve) {
                    list = active.localPublicId && active.updater ? ResolveNotificationList(active) : 0;
                    nextResolve = now + 250;
                }
                ready = list && ReadNotifications(active, list, cursor);
            } catch (const std::exception&) {
                list = 0;
            }

            lock.lock();
            if (currentSource == active) {
                if (ready) {
                    lastReady = now;
                    sourceState.store(SourceState::Ready, std::memory_order_relaxed);
                } else if (!list || now - lastReady >= 250) {
                    sourceState.store(SourceState::Unavailable, std::memory_order_relaxed);
                }
            }
        }
        sourceChanged.wait_for(lock, list ? 4ms : 250ms,
            [&] { return stopCollector || currentSource != active; });
    }
}

} // namespace

void Start()
{
    historyPath = HistoryPath();
    // Serialize writers even if two overlays are opened on the same desktop.
    if (!historyPath.empty()) {
        historyLock = CreateMutexW(nullptr, FALSE, L"Local\\HK.rr.KillHistory");
        if (historyLock) {
            const auto result = WaitForSingleObject(historyLock, 0);
            if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) {
                CloseHandle(historyLock);
                historyLock = nullptr;
            }
        }
    }
    auto loaded = std::make_shared<History>();
    const bool loadedOk = LoadHistory(historyPath, *loaded);
    if (loadedOk)
        history = std::move(loaded);

    const bool writable = loadedOk && historyLock;
    storageError.store(!writable, std::memory_order_relaxed);
    if (writable) writer = std::thread(WriteChanges);
    collector = std::thread(CollectNotifications);
}

void Stop()
{
    {
        std::lock_guard lock(sourceMutex);
        stopCollector = true;
    }
    sourceChanged.notify_one();
    if (collector.joinable()) collector.join();
    {
        std::lock_guard lock(historyMutex);
        stopping = true;
    }
    historyChanged.notify_one();
    if (writer.joinable()) writer.join();
    if (historyLock) {
        ReleaseMutex(historyLock);
        CloseHandle(historyLock);
        historyLock = nullptr;
    }
}

std::shared_ptr<const History> Get()
{
    std::lock_guard lock(historyMutex);
    return history;
}

bool HasStorageError()
{
    return storageError.load(std::memory_order_relaxed);
}

SourceState GetSourceState()
{
    return sourceState.load(std::memory_order_relaxed);
}

void Observe(std::uintptr_t battle, std::uintptr_t updater, std::uint64_t localPublicId,
    std::uint32_t processId)
{
    {
        std::lock_guard lock(sourceMutex);
        const Source next{battle, updater, localPublicId, processId};
        if (next == currentSource) return;
        currentSource = next;
        sourceState.store(battle ? SourceState::Unavailable : SourceState::WaitingForMatch,
            std::memory_order_relaxed);
    }
    sourceChanged.notify_one();
}

void Detach()
{
    std::lock_guard captureLock(captureMutex);
    Observe(0, 0, 0, 0);
}

} // namespace KillHistory
