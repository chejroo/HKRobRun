#pragma once

#include <cstdint>
#include <thread>

namespace Perf {

enum class Metric {
    FrameInterval, OverlayDraw, OverlayPresent, PlayerEsp, WorldEsp, Minimap,
    FullMap, InGameMap, SnapshotAge, PoseWorker, SnapshotPublish, CameraWorker,
    WorldWorker, WorldScan, PlotScan, InventoryScan,
    DataCacheRefresh, TlbCacheRefresh, CachedScatter, FreshScatter,
    SnapshotPublishGap, CameraUpdateInterval, WorldPublishInterval, PoseVisibility, RigLayoutBuild, Count
};

enum class TraceWorker { Other, Attach, Pose, World, Camera, Render, Rig, Count };
enum class TraceMode { Inactive, Gameplay, FullMap, Count };
enum class TraceOp {
    Scene, SnapshotGap, PosePass, PoseRoots, PoseViews, PoseSetup, PoseScatter,
    RigResolve, PoseDetails, PoseCompose, PoseViewMatch, PoseFinalize,
    BvhLoad, TrackedAimRead, SnapshotPublish, LootPreview, GrenadePreview,
    PartialDataRefresh, PartialTlbRefresh, FullDataRefresh, FullTlbRefresh, ProcessRefresh,
    WorldScan, PlotScan, InventoryScan, WorldPublish,
    ScatterPrepare, CachedScatterRead, FreshScatterRead, ScatterClear,
    CameraRead, CameraGap, MapStateRead, VehicleMetadata, VehiclePositions,
    ViewUpdater, ViewDictionary, WorldGap, FrameGap, OverlayTick, OverlayDraw,
    OverlayPresent, FrameCap, CameraSource, StalePlayerSnapshot, KillHistoryObserve,
    WatchdogCheck, PoseVisibility, RigLayoutBuild, Count
};

struct TracePoint {
    std::uint64_t us = 0;
    std::uint64_t scene = 0;
};

struct UpdateClock {
    std::uint64_t completedUs = 0;
    std::uint64_t session = 0;
    TracePoint trace;
};

std::uint64_t NowUs() noexcept;
void SetTraceWorker(TraceWorker worker) noexcept;
void BeginReaderTrace() noexcept;
void SetTraceScene(std::uint64_t session, TraceMode mode) noexcept;
TracePoint TraceAt(std::uint64_t us = 0) noexcept;
TracePoint TracePoseAt() noexcept;
// Reasons are string literals retained until the collector writes the trace.
void TraceInterval(TraceOp op, TracePoint start, std::uint64_t endUs,
    std::uint64_t minUs = 0, const char* reason = nullptr, std::uint64_t value = 0) noexcept;
void RecordUpdate(UpdateClock& previous, std::uint64_t endUs, std::uint64_t session,
    Metric metric, TraceOp op, std::uint64_t minUs) noexcept;

class TraceSpan {
public:
    TraceSpan(TraceOp op, std::uint64_t minUs, const char* reason = nullptr) noexcept
        : op_(op), start_(TraceAt()), minUs_(minUs), reason_(reason) {}
    ~TraceSpan()
    {
        if (start_.us != 0)
            TraceInterval(op_, start_, NowUs(), minUs_, reason_);
    }

    TraceSpan(const TraceSpan&) = delete;
    TraceSpan& operator=(const TraceSpan&) = delete;

private:
    TraceOp op_;
    TracePoint start_;
    std::uint64_t minUs_;
    const char* reason_;
};

// One capture per process, enabled with VEOX_PERF=1.
class Capture {
public:
    Capture();
    ~Capture();

private:
    std::thread worker_;
};

bool Recording() noexcept;
void Record(Metric metric, std::uint64_t elapsedUs) noexcept;
void RecordScatterRequest(std::uint64_t bytes, bool prepared) noexcept;
void RecordScatterExecution(Metric metric, std::uint64_t elapsedUs, bool ok) noexcept;
void RecordPoseSamples(std::uint64_t samples, std::uint64_t failures) noexcept;
void RecordRigCoverage(std::uint64_t nearbyPlayers, std::uint64_t withSkeletons) noexcept;

inline std::uint64_t StartTimer() noexcept
{
    return Recording() ? NowUs() : 0;
}

class Timer {
public:
    explicit Timer(Metric metric) noexcept : metric_(metric), startedUs_(StartTimer()) {}
    ~Timer()
    {
        if (startedUs_ != 0)
            Record(metric_, NowUs() - startedUs_);
    }

    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

private:
    Metric metric_;
    std::uint64_t startedUs_;
};

template<typename Work>
decltype(auto) Measure(Metric metric, Work&& work)
{
    const Timer timer(metric);
    return work();
}

} // namespace Perf
