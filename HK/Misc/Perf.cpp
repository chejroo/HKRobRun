#include "pch.h"
#include "Perf.h"
#include "Diag.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <system_error>

namespace Perf {
namespace {

using namespace std::chrono_literals;
constexpr auto kWarmup = 15s;
constexpr auto kDuration = 60s;
constexpr unsigned kRecording = 1u << 31;
constexpr std::size_t kBuckets = 32 * 60;
constexpr std::size_t kMetricCount = static_cast<std::size_t>(Metric::Count);
constexpr std::array<const char*, kMetricCount> kMetricNames{
    "frame_interval", "overlay_draw", "overlay_present", "player_esp", "world_esp", "minimap",
    "full_map", "in_game_map", "snapshot_age", "pose_worker", "snapshot_publish", "camera_worker",
    "world_worker", "world_scan", "plot_scan", "inventory_scan",
    "data_cache_refresh", "tlb_cache_refresh", "cached_scatter", "fresh_scatter",
    "snapshot_publish_gap", "camera_update_interval", "world_publish_interval", "pose_visibility", "rig_layout_build"
};

constexpr std::array<const char*, static_cast<std::size_t>(TraceOp::Count)> kTraceNames{
    "scene", "snapshot_gap", "pose_pass", "pose_roots", "pose_views", "pose_setup", "pose_scatter",
    "rig_resolve", "pose_details", "pose_compose", "pose_view_match", "pose_finalize",
    "bvh_load", "tracked_aim_read", "snapshot_publish", "loot_preview", "grenade_preview",
    "partial_data_refresh", "partial_tlb_refresh", "full_data_refresh", "full_tlb_refresh", "process_refresh",
    "world_scan", "plot_scan", "inventory_scan", "world_publish",
    "scatter_prepare", "cached_scatter_read", "fresh_scatter_read", "scatter_clear",
    "camera_read", "camera_gap", "map_state_read", "vehicle_metadata", "vehicle_positions",
    "view_updater", "view_dictionary", "world_gap", "frame_gap", "overlay_tick", "overlay_draw",
    "overlay_present", "frame_cap", "camera_source", "stale_player_snapshot", "kill_history_observe",
    "watchdog_check", "pose_visibility", "rig_layout_build"
};
constexpr std::array<const char*, static_cast<std::size_t>(TraceWorker::Count)> kWorkers{
    "other", "attach", "pose", "world", "camera", "render", "rig"
};
constexpr std::array<const char*, static_cast<std::size_t>(TraceMode::Count)> kModes{
    "inactive", "gameplay", "full_map"
};
constexpr std::uint64_t kSceneModeMask = 3;
constexpr unsigned kSessionShift = 2;
constexpr unsigned kAttachmentShift = 34;
constexpr std::uint64_t kSessionMask = 0xffffffffULL;
constexpr std::uint64_t kAttachmentMask = (~std::uint64_t{0}) << kAttachmentShift;
constexpr std::size_t kTraceCapacity = 65'536;

struct TraceEvent {
    TracePoint start;
    std::uint64_t endUs;
    TraceOp op;
    TraceWorker worker;
    const char* reason;
    std::uint64_t value;
};

std::atomic<bool> g_traceEnabled{ false };
std::atomic<std::uint64_t> g_traceScene{ 0 };
std::atomic<std::size_t> g_traceCount{ 0 };
std::array<TraceEvent, kTraceCapacity> g_traceEvents{};
thread_local TraceWorker t_worker = TraceWorker::Other;

struct Distribution {
    std::array<std::atomic<std::uint64_t>, kBuckets> buckets{};
    std::atomic<std::uint64_t> totalUs{ 0 };
    std::atomic<std::uint64_t> maxUs{ 0 };
    std::atomic<std::uint64_t> failures{ 0 };
};

std::array<Distribution, kMetricCount> g_distributions;
std::atomic<std::uint64_t> g_scatterRequests{ 0 };
std::atomic<std::uint64_t> g_scatterRequestBytes{ 0 };
std::atomic<std::uint64_t> g_scatterPrepareFailures{ 0 };
std::atomic<std::uint64_t> g_poseSamples{ 0 };
std::atomic<std::uint64_t> g_poseFailures{ 0 };
std::atomic<std::uint64_t> g_nearbyPlayers{ 0 };
std::atomic<std::uint64_t> g_nearbyPlayersWithSkeletons{ 0 };
std::atomic<std::uint64_t> g_staleFrames{ 0 };

// The high bit admits samples. The remaining bits count writers so the
// collector can close the window and wait for the final writes before logging.
std::atomic<unsigned> g_sampleWriters{ 0 };
std::mutex g_captureMutex;
std::condition_variable g_captureChanged;
bool g_stopCapture = false;

class Sample {
public:
    Sample() : admitted_((g_sampleWriters.fetch_add(1, std::memory_order_acq_rel) & kRecording) != 0) {}
    ~Sample() { g_sampleWriters.fetch_sub(1, std::memory_order_acq_rel); }
    explicit operator bool() const { return admitted_; }

private:
    bool admitted_;
};

// Exact through 63 us. Above that, each doubling of the range has 32 bins.
std::size_t BucketFor(std::uint64_t us)
{
    if (us < 32)
        return static_cast<std::size_t>(us);
    const auto shift = std::bit_width(us) - 6;
    return static_cast<std::size_t>(shift * 32 + (us >> shift));
}

std::uint64_t BucketUpperBound(std::size_t bucket)
{
    if (bucket < 32)
        return bucket;
    const auto shift = bucket / 32 - 1;
    return ((std::uint64_t{32} + bucket % 32) << shift) | ((std::uint64_t{1} << shift) - 1);
}

void AddTiming(Distribution& distribution, std::uint64_t us)
{
    distribution.buckets[BucketFor(us)].fetch_add(1, std::memory_order_relaxed);
    distribution.totalUs.fetch_add(us, std::memory_order_relaxed);
    auto maxUs = distribution.maxUs.load(std::memory_order_relaxed);
    while (maxUs < us && !distribution.maxUs.compare_exchange_weak(maxUs, us, std::memory_order_relaxed)) {}
}

void Report(std::uint64_t elapsedUs, bool complete)
{
    VeoxDiag("[PerfCapture] summary elapsed_us=%llu complete=%d", elapsedUs, complete ? 1 : 0);
    for (std::size_t i = 0; i < kMetricCount; ++i) {
        const auto& distribution = g_distributions[i];
        std::uint64_t count = 0;
        for (const auto& bucket : distribution.buckets)
            count += bucket.load(std::memory_order_relaxed);
        const auto maxUs = distribution.maxUs.load(std::memory_order_relaxed);
        const auto percentile = [&](std::uint64_t p) -> std::uint64_t {
            if (count == 0)
                return 0;
            const auto rank = count - count * (100 - p) / 100;
            std::uint64_t seen = 0;
            for (std::size_t bucket = 0; bucket < kBuckets; ++bucket) {
                seen += distribution.buckets[bucket].load(std::memory_order_relaxed);
                if (seen >= rank)
                    return (std::min)(BucketUpperBound(bucket), maxUs);
            }
            return maxUs;
        };
        VeoxDiag("[PerfCapture] %s n=%llu p50_us=%llu p95_us=%llu p99_us=%llu max_us=%llu total_us=%llu failures=%llu",
            kMetricNames[i], count, percentile(50), percentile(95), percentile(99), maxUs,
            distribution.totalUs.load(std::memory_order_relaxed),
            distribution.failures.load(std::memory_order_relaxed));
    }
    VeoxDiag("[PerfCapture] scatter_requests n=%llu requested_bytes=%llu prepare_failures=%llu",
        g_scatterRequests.load(std::memory_order_relaxed), g_scatterRequestBytes.load(std::memory_order_relaxed),
        g_scatterPrepareFailures.load(std::memory_order_relaxed));
    VeoxDiag("[PerfCapture] pose_samples n=%llu failures=%llu",
        g_poseSamples.load(std::memory_order_relaxed), g_poseFailures.load(std::memory_order_relaxed));
    VeoxDiag("[PerfCapture] rig_coverage nearby=%llu with_skeletons=%llu",
        g_nearbyPlayers.load(std::memory_order_relaxed),
        g_nearbyPlayersWithSkeletons.load(std::memory_order_relaxed));
    VeoxDiag("[PerfCapture] snapshot_age_tail over_50ms=%llu", g_staleFrames.load(std::memory_order_relaxed));
    if (g_traceEnabled.load(std::memory_order_relaxed)) {
        const auto total = g_traceCount.load(std::memory_order_relaxed);
        const auto retained = (std::min)(total, kTraceCapacity);
        VeoxDiag("[PerfTrace] recorded=%zu dropped=%zu", retained, total - retained);
        for (std::size_t i = 0; i < retained; ++i) {
            const auto& event = g_traceEvents[i];
            const auto scene = event.start.scene;
            VeoxDiag("[PerfTrace] op=%s worker=%s mode=%s attach=%llu session=%llu start_us=%llu end_us=%llu reason=%s value=%llu",
                kTraceNames[static_cast<std::size_t>(event.op)], kWorkers[static_cast<std::size_t>(event.worker)],
                kModes[static_cast<std::size_t>(scene & kSceneModeMask)], scene >> kAttachmentShift,
                (scene >> kSessionShift) & kSessionMask, event.start.us, event.endUs,
                event.reason ? event.reason : "-", event.value);
        }
    }
    VeoxDiag("[PerfCapture] end");
}

void CaptureWindow()
{
    std::unique_lock lock(g_captureMutex);
    if (g_captureChanged.wait_for(lock, kWarmup, [] { return g_stopCapture; })) {
        lock.unlock();
        VeoxDiag("[PerfCapture] stopped during warm-up");
        return;
    }

    const auto startedUs = NowUs();
    g_sampleWriters.fetch_or(kRecording, std::memory_order_release);
    const auto point = TraceAt(startedUs);
    TraceInterval(TraceOp::Scene, point, point.us, 0, "capture_started");
    const bool stopped = g_captureChanged.wait_for(lock, kDuration, [] { return g_stopCapture; });
    g_sampleWriters.fetch_and(~kRecording, std::memory_order_acq_rel);
    const auto elapsedUs = NowUs() - startedUs;
    lock.unlock();
    while (g_sampleWriters.load(std::memory_order_acquire) != 0)
        std::this_thread::yield();
    Report(elapsedUs, !stopped);
}

} // namespace

Capture::Capture()
{
    wchar_t value[2]{};
    if (GetEnvironmentVariableW(L"VEOX_PERF", value, 2) != 1 || value[0] != L'1')
        return;
    g_traceEnabled.store(GetEnvironmentVariableW(L"VEOX_PERF_TRACE", value, 2) == 1 && value[0] == L'1',
        std::memory_order_relaxed);
    try {
        worker_ = std::thread(CaptureWindow);
        VeoxDiag("[PerfCapture] enabled warmup_s=%lld duration_s=%lld", kWarmup.count(), kDuration.count());
    } catch (const std::system_error& e) {
        VeoxDiag("[PerfCapture] could not start collector (%s)", e.what());
    }
}

Capture::~Capture()
{
    if (!worker_.joinable())
        return;
    {
        std::lock_guard lock(g_captureMutex);
        g_stopCapture = true;
    }
    g_captureChanged.notify_one();
    worker_.join();
}

bool Recording() noexcept
{
    return (g_sampleWriters.load(std::memory_order_relaxed) & kRecording) != 0;
}

void SetTraceWorker(TraceWorker worker) noexcept
{
    t_worker = worker;
}

void BeginReaderTrace() noexcept
{
    if (!g_traceEnabled.load(std::memory_order_relaxed))
        return;
    const auto scene = (g_traceScene.load(std::memory_order_relaxed) & kAttachmentMask)
        + (std::uint64_t{1} << kAttachmentShift);
    g_traceScene.store(scene, std::memory_order_relaxed);
    const auto point = TraceAt();
    TraceInterval(TraceOp::Scene, point, point.us, 0, "reader_started");
}

void SetTraceScene(std::uint64_t session, TraceMode mode) noexcept
{
    if (!g_traceEnabled.load(std::memory_order_relaxed))
        return;
    const auto previous = g_traceScene.load(std::memory_order_relaxed);
    const auto scene = (previous & kAttachmentMask) | ((session & kSessionMask) << kSessionShift)
        | static_cast<std::uint64_t>(mode);
    if (scene != previous) {
        g_traceScene.store(scene, std::memory_order_relaxed);
        const auto point = TraceAt();
        TraceInterval(TraceOp::Scene, point, point.us, 0, "scene_changed");
    }
}

TracePoint TraceAt(std::uint64_t us) noexcept
{
    if (!g_traceEnabled.load(std::memory_order_relaxed) || !Recording())
        return {};
    return { us != 0 ? us : NowUs(), g_traceScene.load(std::memory_order_relaxed) };
}

TracePoint TracePoseAt() noexcept
{
    return t_worker == TraceWorker::Pose ? TraceAt() : TracePoint{};
}

void TraceInterval(TraceOp op, TracePoint start, std::uint64_t endUs, std::uint64_t minUs,
    const char* reason, std::uint64_t value) noexcept
{
    if (start.us == 0 || endUs < start.us || endUs - start.us < minUs || !Recording())
        return;
    const Sample sample;
    if (!sample)
        return;
    const auto index = g_traceCount.fetch_add(1, std::memory_order_relaxed);
    if (index < kTraceCapacity)
        g_traceEvents[index] = { start, endUs, op, t_worker, reason, value };
}

void RecordUpdate(UpdateClock& previous, std::uint64_t endUs, std::uint64_t session,
    Metric metric, TraceOp op, std::uint64_t minUs) noexcept
{
    const auto current = TraceAt(endUs);
    const bool sameAttachment = ((previous.trace.scene ^ current.scene) & kAttachmentMask) == 0;
    if (previous.completedUs != 0 && previous.session == session && sameAttachment &&
        endUs >= previous.completedUs) {
        Record(metric, endUs - previous.completedUs);
        TraceInterval(op, previous.trace, endUs, minUs);
    }
    previous = { endUs, session, current };
}

std::uint64_t NowUs() noexcept
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

void Record(Metric metric, std::uint64_t elapsedUs) noexcept
{
    if (Recording()) {
        const Sample sample;
        if (sample) {
            AddTiming(g_distributions[static_cast<std::size_t>(metric)], elapsedUs);
            if (metric == Metric::SnapshotAge && elapsedUs > 50'000)
                g_staleFrames.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

void RecordScatterRequest(std::uint64_t bytes, bool prepared) noexcept
{
    if (Recording()) {
        const Sample sample;
        if (!sample)
            return;
        g_scatterRequests.fetch_add(1, std::memory_order_relaxed);
        g_scatterRequestBytes.fetch_add(bytes, std::memory_order_relaxed);
        if (!prepared)
            g_scatterPrepareFailures.fetch_add(1, std::memory_order_relaxed);
    }
}

void RecordScatterExecution(Metric metric, std::uint64_t elapsedUs, bool ok) noexcept
{
    if (Recording()) {
        const Sample sample;
        if (!sample)
            return;
        auto& distribution = g_distributions[static_cast<std::size_t>(metric)];
        AddTiming(distribution, elapsedUs);
        if (!ok)
            distribution.failures.fetch_add(1, std::memory_order_relaxed);
    }
}

void RecordPoseSamples(std::uint64_t samples, std::uint64_t failures) noexcept
{
    if (samples == 0 || !Recording())
        return;
    const Sample sample;
    if (sample) {
        g_poseSamples.fetch_add(samples, std::memory_order_relaxed);
        g_poseFailures.fetch_add(failures, std::memory_order_relaxed);
    }
}

void RecordRigCoverage(std::uint64_t nearbyPlayers, std::uint64_t withSkeletons) noexcept
{
    if (nearbyPlayers == 0 || !Recording())
        return;
    const Sample sample;
    if (sample) {
        g_nearbyPlayers.fetch_add(nearbyPlayers, std::memory_order_relaxed);
        g_nearbyPlayersWithSkeletons.fetch_add(withSkeletons, std::memory_order_relaxed);
    }
}

} // namespace Perf
