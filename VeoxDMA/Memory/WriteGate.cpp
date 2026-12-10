#include "pch.h"
#include "WriteGate.h"
#include "Memory.h"
#include "../Misc/Diag.h"
#include "../Config/ConfigInstance.h"
#include "../Config/ConfigFile.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace WriteGate {

namespace {

constexpr std::chrono::milliseconds kTickInterval{ 250 };
constexpr std::uint64_t kWatchdogTimeoutMs = 10'000;   // unpolled applied claim
constexpr std::uint64_t kFailureWindowMs = 5'000;      // per spec: 5 s window
constexpr int kMaxConsecutiveFailures = 3;             // per spec: 3 strikes
constexpr std::uint64_t kAuditAggregateMs = 2'000;     // row aggregation window
constexpr std::uintmax_t kAuditRolloverBytes = 10ull * 1024ull * 1024ull;

std::mutex g_claimsMutex;
struct ClaimState
{
	Claim claim{};
	bool granted = false;
	std::uint64_t lastTouchMs = 0;
};
std::vector<ClaimState> g_claims;

std::atomic<bool> g_running{ false };
std::thread g_worker;
std::atomic<bool> g_watchdogTripped{ false };

// Pure-read lockdown. The reason string is guarded by the mutex below.
std::mutex g_reasonMutex;
std::string g_pureReadReason;
std::atomic<bool> g_pureRead{ false };

// Active feature attribution (static const char* strings only).
std::atomic<const char*> g_activeFeature{ nullptr };

// Per-feature failure circuit breaker.
std::mutex g_failMutex;
struct FailureTrack
{
	std::uint64_t windowStartMs = 0;
	int consecutive = 0;
};
std::unordered_map<std::string, FailureTrack> g_failures;
std::unordered_set<std::string> g_suspended;

std::uint64_t NowMs()
{
	return GetTickCount64();
}

const char* ActiveFeature()
{
	return g_activeFeature.load(std::memory_order_acquire);
}

ClaimState* FindClaimLocked(const char* id)
{
	for (auto& entry : g_claims)
		if (entry.claim.id && id && std::strcmp(entry.claim.id, id) == 0)
			return &entry;
	return nullptr;
}

// Audit ----------------------------------------------------------------------

std::mutex g_auditMutex;
FILE* g_auditFile = nullptr;
std::wstring g_auditPath;
std::uintmax_t g_auditBytes = 0;

struct AuditKey
{
	std::string feature;
	std::uintptr_t address;
	bool operator==(const AuditKey& other) const
	{
		return address == other.address && feature == other.feature;
	}
};
struct AuditKeyHash
{
	std::size_t operator()(const AuditKey& k) const
	{
		return std::hash<std::string>()(k.feature) ^
			static_cast<std::size_t>(k.address * 0x9E3779B97F4A7C15ull);
	}
};
struct AuditPending
{
	std::uint64_t firstMs = 0;
	std::uint32_t folded = 0;
};
std::unordered_map<AuditKey, AuditPending, AuditKeyHash> g_auditPending;

bool AuditEnabled()
{
	return ConfigInstance.Overlay.WriteAuditLogCsv;
}

void CloseAuditLocked()
{
	if (g_auditFile) {
		fflush(g_auditFile);
		fclose(g_auditFile);
		g_auditFile = nullptr;
	}
}

void RollAuditIfNeededLocked()
{
	if (g_auditFile && g_auditBytes >= kAuditRolloverBytes)
	{
		CloseAuditLocked();
		std::error_code ec;
		const std::filesystem::path path(g_auditPath);
		std::filesystem::rename(path, path.wstring() + L".1", ec);
		g_auditBytes = 0;
	}
}

void IsoTimestamp(char* out, std::size_t cap)
{
	SYSTEMTIME st{};
	GetLocalTime(&st);
	snprintf(out, cap, "%04u-%02u-%02uT%02u:%02u:%02u",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

void AppendHex(FILE* f, const void* bytes, unsigned size)
{
	if (!bytes || size == 0) {
		fputs("?", f);
		return;
	}
	const auto* p = static_cast<const unsigned char*>(bytes);
	const unsigned shown = std::min<unsigned>(size, 8);
	for (unsigned i = 0; i < shown; ++i)
		fprintf(f, "%02X", p[i]);
}

void OpenAuditLocked()
{
	std::error_code ec;
	const std::filesystem::path dir = ConfigFile::Directory();
	std::filesystem::create_directories(dir, ec);
	g_auditPath = (dir / L"audit.csv").wstring();
	g_auditFile = _wfopen(g_auditPath.c_str(), L"a");
	if (!g_auditFile)
		return;
	fseek(g_auditFile, 0, SEEK_END);
	const long end = ftell(g_auditFile);
	g_auditBytes = end > 0 ? static_cast<std::uintmax_t>(end) : 0;
	if (g_auditBytes == 0)
		fputs("timestamp_iso | feature_id | target_class | address_range | old->new | trigger_source\n",
			g_auditFile);
}

void FlushAuditRow(const std::string& feature, std::uintptr_t address,
	unsigned size, const void* newValue, const void* oldValue,
	bool ok, std::uint32_t folded)
{
	char ts[32];
	IsoTimestamp(ts, sizeof(ts));

	const char* targetClass = "?";
	{
		std::lock_guard<std::mutex> lock(g_claimsMutex);
		if (const ClaimState* claim = FindClaimLocked(feature.c_str()))
			targetClass = claim->claim.targetClass ? claim->claim.targetClass : "?";
	}

	std::lock_guard<std::mutex> lock(g_auditMutex);
	RollAuditIfNeededLocked();
	if (!g_auditFile)
		OpenAuditLocked();
	if (!g_auditFile)
		return;

	fprintf(g_auditFile, "%s | %s | %s | 0x%llX..0x%llX | ",
		ts, feature.c_str(), targetClass,
		static_cast<unsigned long long>(address),
		static_cast<unsigned long long>(address + size));
	AppendHex(g_auditFile, oldValue, size);
	fputs("->", g_auditFile);
	AppendHex(g_auditFile, newValue, size);
	if (folded > 0)
		fprintf(g_auditFile, " (x%u)", folded + 1);
	fprintf(g_auditFile, " | %s\n", ok ? "apply" : "failed");

	std::error_code ec;
	const auto sz = std::filesystem::file_size(std::filesystem::path(g_auditPath), ec);
	if (!ec)
		g_auditBytes = sz;
	if (!ok)
		fflush(g_auditFile);
}

void AuditImpl(bool ok, std::uintptr_t address, unsigned size,
	const void* newValue, const void* oldValue)
{
	if (!AuditEnabled())
		return;
	const char* feature = ActiveFeature();
	if (!feature)
		feature = "unattributed";

	std::uint32_t folded = 0;
	bool flush = !ok; // failures always produce a row immediately
	{
		std::lock_guard<std::mutex> lock(g_auditMutex);
		AuditPending& pending = g_auditPending[AuditKey{ feature, address }];
		const std::uint64_t nowMs = NowMs();
		if (pending.firstMs == 0) {
			pending.firstMs = nowMs;
			pending.folded = 0;
		}
		else if (nowMs - pending.firstMs < kAuditAggregateMs) {
			++pending.folded; // collapse into the pending row (last wins)
		}
		else {
			flush = true;     // window expired: emit a fresh row
			pending.firstMs = nowMs;
			folded = pending.folded;
			pending.folded = 0;
		}
	}
	if (flush)
		FlushAuditRow(feature, address, size, newValue, oldValue, ok, folded);
}

// Ages aggregation windows and keeps the buffered file flushed.
void FlushPendingAuditRows()
{
	if (!AuditEnabled())
		return;
	std::lock_guard<std::mutex> lock(g_auditMutex);
	const std::uint64_t nowMs = NowMs();
	for (auto& [key, pending] : g_auditPending)
	{
		if (nowMs - pending.firstMs >= kAuditAggregateMs)
		{
			pending.firstMs = nowMs;
			pending.folded = 0;
		}
	}
	if (g_auditFile)
		fflush(g_auditFile);
}

// Claims / worker -------------------------------------------------------------

void InvokeRevoke(ClaimState& state, const char* why)
{
	state.granted = false;
	state.lastTouchMs = 0;
	VeoxDiag("[WriteGate] revoke '%s' (%s)",
		state.claim.id ? state.claim.id : "?", why);
	if (state.claim.onRevoke) {
		try {
			state.claim.onRevoke();
		}
		catch (...) {}
	}
}

void RevokeAll(const char* why)
{
	std::lock_guard<std::mutex> lock(g_claimsMutex);
	for (auto& state : g_claims)
		if (state.granted)
			InvokeRevoke(state, why);
}

void EvaluateClaims()
{
	const bool pureRead = g_pureRead.load(std::memory_order_acquire);
	const bool panic = ConfigInstance.Overlay.PanicMode;
	const bool attached = TargetProcess.GetPID() > 0;
	const std::uint64_t nowMs = NowMs();

	std::lock_guard<std::mutex> lock(g_claimsMutex);
	for (auto& state : g_claims)
	{
		bool want = false;
		if (!pureRead && !panic && attached && state.claim.desired) {
			try { want = state.claim.desired(); } catch (...) { want = false; }
		}

		if (want && !state.granted) {
			state.granted = true;
			state.lastTouchMs = nowMs;
			VeoxDiag("[WriteGate] grant '%s'", state.claim.id ? state.claim.id : "?");
			if (state.claim.onGrant) {
				try { state.claim.onGrant(); } catch (...) {}
			}
		}
		else if (!want && state.granted) {
			InvokeRevoke(state, pureRead ? "pure-read" :
				panic ? "panic mode" : "disabled/disconnected");
		}
		else if (want && state.granted && state.lastTouchMs != 0 &&
			nowMs - state.lastTouchMs > kWatchdogTimeoutMs) {
			// Watchdog breach: the applied claim has not been polled for more
			// than 10 s (feature worker hung or terminated). Revert so the
			// game recovers cleanly instead of staying modified forever.
			InvokeRevoke(state, "watchdog breach");
		}
	}
}

void WorkerLoop()
{
	// BelowNormal priority: the write coordinator must never compete with the
	// read pipeline or the render thread.
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	std::uint64_t lastTickMs = 0;
	while (g_running.load(std::memory_order_acquire))
	{
		const std::uint64_t nowMs = NowMs();
		// If this thread was frozen (debugger, suspend, system standby) for
		// longer than the watchdog window, treat every applied claim as stale.
		if (lastTickMs != 0 && nowMs - lastTickMs > kWatchdogTimeoutMs) {
			g_watchdogTripped.store(true, std::memory_order_release);
			RevokeAll("watchdog freeze");
			g_watchdogTripped.store(false, std::memory_order_release);
		}
		lastTickMs = nowMs;

		try {
			EvaluateClaims();
			FlushPendingAuditRows();
		}
		catch (...) {}

		std::this_thread::sleep_for(kTickInterval);
	}
}



} // namespace

// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

void Init()
{
	std::lock_guard<std::mutex> lock(g_claimsMutex);
	if (g_running.load(std::memory_order_acquire))
		return;
	g_running.store(true, std::memory_order_release);
	g_worker = std::thread(WorkerLoop);
	VeoxDiag("[WriteGate] started (audit csv %s)",
		ConfigInstance.Overlay.WriteAuditLogCsv ? "on" : "off");
}

void Shutdown()
{
	if (g_running.exchange(false, std::memory_order_acq_rel))
	{
		if (g_worker.joinable())
			g_worker.join();
	}
	// Teardown revert happens AFTER the worker stops so nothing competes with it.
	RevokeAll("shutdown");
	{
		std::lock_guard<std::mutex> lock(g_auditMutex);
		CloseAuditLocked();
	}
}

void Register(const Claim& claim)
{
	if (!claim.id)
		return;
	std::lock_guard<std::mutex> lock(g_claimsMutex);
	if (FindClaimLocked(claim.id))
		return; // claims are static; never registered twice
	ClaimState state{};
	state.claim = claim;
	g_claims.push_back(state);
}

bool Granted(const char* id)
{
	const std::uint64_t nowMs = NowMs();
	std::lock_guard<std::mutex> lock(g_claimsMutex);
	ClaimState* state = FindClaimLocked(id);
	if (!state)
		return false;
	if (state->granted)
		state->lastTouchMs = nowMs; // heartbeat
	return state->granted;
}

void ForcePureRead(const char* reason)
{
	// 1) Revoke everything first so revert writes still run normally.
	RevokeAll("pure-read forced");
	// 2) Arm the Memory-level no-op (see Memory.cpp write paths).
	Memory::SetPureReadMode(true, reason);
	VeoxDiag("[WriteGate] PURE READ MODE: %s", reason ? reason : "unspecified");
}

bool PureReadActive()
{
	return g_pureRead.load(std::memory_order_acquire);
}

const char* PureReadReason()
{
	std::lock_guard<std::mutex> lock(g_reasonMutex);
	return g_pureReadReason.c_str();
}

void NoteWriteResult(const char* feature, bool ok)
{
	if (!feature)
		return;
	if (ok) {
		std::lock_guard<std::mutex> lock(g_failMutex);
		g_failures.erase(feature);
		return;
	}

	const std::uint64_t nowMs = NowMs();
	bool trip = false;
	{
		std::lock_guard<std::mutex> lock(g_failMutex);
		FailureTrack& track = g_failures[feature];
		if (track.windowStartMs == 0 ||
			nowMs - track.windowStartMs > kFailureWindowMs)
		{
			track.windowStartMs = nowMs;
			track.consecutive = 1;
		}
		else
		{
			++track.consecutive;
		}
		trip = track.consecutive >= kMaxConsecutiveFailures;
	}

	if (trip) {
		bool newlySuspended = false;
		{
			std::lock_guard<std::mutex> lock(g_failMutex);
			newlySuspended = g_suspended.insert(feature).second;
		}
		if (newlySuspended) {
			VeoxDiag("[WriteGate] feature '%s' suspended after repeated write failures",
				feature);
			std::lock_guard<std::mutex> lock(g_claimsMutex);
			if (ClaimState* state = FindClaimLocked(feature);
				state && state->granted)
				InvokeRevoke(*state, "failure circuit breaker");
		}
	}
}

bool Suspended(const char* feature)
{
	if (!feature)
		return false;
	std::lock_guard<std::mutex> lock(g_failMutex);
	return g_suspended.count(feature) != 0;
}

void RearmAll()
{
	{
		std::lock_guard<std::mutex> lock(g_failMutex);
		g_failures.clear();
		const bool had = !g_suspended.empty();
		g_suspended.clear();
		if (had)
			VeoxDiag("[WriteGate] features re-armed (manual)");
	}
	// A false-positive pure-read (attach probing, not fingerprint) is the only
	// sanctioned manual exit; a build mismatch keeps the lock until restart.
	if (g_pureRead.load(std::memory_order_acquire)) {
		std::lock_guard<std::mutex> lock(g_reasonMutex);
		if (g_pureReadReason.find("build") == std::string::npos) {
			Memory::SetPureReadMode(false, nullptr);
			VeoxDiag("[WriteGate] pure read cleared (manual re-arm)");
		}
	}
}

ScopedFeature::ScopedFeature(const char* id)
	: m_prev(g_activeFeature.exchange(id, std::memory_order_acq_rel))
{
}

ScopedFeature::~ScopedFeature()
{
	g_activeFeature.store(m_prev, std::memory_order_release);
}

void NoteActiveFeatureResult(bool ok)
{
	if (!ok)
		NoteWriteResult(ActiveFeature(), false);
}

void AuditWrite(bool ok, std::uintptr_t address, unsigned size,
	const void* newValue, const void* oldValue)
{
	AuditImpl(ok, address, size, newValue, oldValue);
	if (!ok)
		NoteWriteResult(ActiveFeature(), false);
}

std::string StatusText()
{
	if (g_pureRead.load(std::memory_order_acquire)) {
		std::lock_guard<std::mutex> lock(g_reasonMutex);
		return std::string("read-only (") + g_pureReadReason + ")";
	}
	std::lock_guard<std::mutex> lock(g_failMutex);
	if (!g_suspended.empty())
		return "writers suspended";
	if (g_watchdogTripped.load(std::memory_order_acquire))
		return "watchdog revert";
	return {};
}


} // namespace WriteGate
