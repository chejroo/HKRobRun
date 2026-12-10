#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace KillHistory {

struct Entry {
    std::int64_t observedAt = 0; // UTC Unix seconds
    std::string opponent;
};

struct History {
    std::vector<Entry> kills;
    std::vector<Entry> deaths;
};

enum class SourceState { WaitingForMatch, Unavailable, Ready };

void Start();
void Stop();
std::shared_ptr<const History> Get();
bool HasStorageError();
SourceState GetSourceState();

// Called by the reader worker. The history file is written on a separate thread.
void Observe(std::uintptr_t battle, std::uintptr_t updater, std::uint64_t localPublicId,
    std::uint32_t processId);
void Detach();

} // namespace KillHistory
