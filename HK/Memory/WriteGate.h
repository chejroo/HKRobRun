#pragma once
#include <cstdint>
#include <string>

// ---------------------------------------------------------------------------
// WriteGate - central coordinator for every feature that writes game memory.
//
// Policy (see TASK 1 / security-gates):
//  * The overlay ALWAYS boots with MemWriteMaster OFF and no active claims.
//    Only a manual menu action raises the master switch, and only for the
//    running session (MemWriteMaster is deliberately not persisted).
//  * Pure-read mode (forced on build-fingerprint mismatch/unavailable) revokes
//    every claim and makes all Memory write paths hard no-ops.
//  * Claims are evaluated on a 250 ms worker tick (below-normal priority).
//    Writing only ever starts on an edge (desired && not granted), and the
//    claim's revert runs on every revoke edge: feature disabled, panic mode,
//    process disconnect, fingerprint mismatch, watchdog breach.
//  * Corrections that land inside one worker tick naturally collapse to a
//    single state transition (coalescing, last wins).
//  * Watchdog: Granted() doubles as the claim's heartbeat. An applied claim
//    that is not polled for more than 10 s (hung/terminated feature worker)
//    is revoked automatically.
//  * CSV audit log (config: WriteAuditLogCsv): one row per audited write,
//    rolled over at 10 MB, stored next to the profile configs. Never
//    transmitted anywhere.
// ---------------------------------------------------------------------------

namespace WriteGate {

struct Claim
{
	const char* id = nullptr;          // stable feature id, e.g. "fov_changer"
	const char* targetClass = nullptr; // game class of the write target (audit)
	bool (*desired)() = nullptr;       // feature wants to write right now?
	void (*onGrant)() = nullptr;       // optional: called on the rising edge
	void (*onRevoke)() = nullptr;      // optional: called on the falling edge (revert)
};

// Starts the worker thread and the audit log. Call once after config load.
void Init();

// Stops the worker and revokes every applied claim (teardown path).
void Shutdown();

// Registers a feature claim. Call once per feature during startup, before or
// after Init(); the worker picks new claims up on its next tick.
void Register(const Claim& claim);

// Cheap hot-path check used by every writer. Returns true only while the
// claim is granted (master on, feature enabled, no panic, attached, no
// pure-read, not suspended). Also refreshes the claim's watchdog heartbeat.
bool Granted(const char* id);

// Pure-read lockdown. ForcePureRead revokes all claims first (their reverts
// still run through the normal restore path), then arms the Memory-level
// no-op flag so not even a restore write can slip through afterwards.
void ForcePureRead(const char* reason);
bool PureReadActive();
const char* PureReadReason();

// Per-feature failure circuit breaker shared with Memory.cpp:
// >= 3 failed writes within 5 s suspends the feature (Granted() returns
// false for it) until RearmAll() is called from the menu (master switch
// edge) or the process restarts.
void NoteWriteResult(const char* feature, bool ok);
bool Suspended(const char* feature);
void RearmAll();

// Feeds the failure circuit breaker for whichever feature is currently in
// scope. Used by paths that cannot attribute a single address (a whole
// scatter transaction failed).
void NoteActiveFeatureResult(bool ok);

// Audits one write attempt attributed to the feature id that is currently in
// scope (see ScopedFeature). oldValue may be nullptr when the previous value
// was not captured ("?"). Rows for the same feature/address are aggregated to
// one row per 2 s so the 125 Hz aim stream cannot flood the log.
void AuditWrite(bool ok, std::uintptr_t address, unsigned size,
	const void* newValue, const void* oldValue);

// Attributes writes on a thread to a feature id (RAII):
//   { WriteGate::ScopedFeature scope("fov_changer"); ... }
class ScopedFeature
{
public:
	explicit ScopedFeature(const char* id);
	~ScopedFeature();
	ScopedFeature(const ScopedFeature&) = delete;
	ScopedFeature& operator=(const ScopedFeature&) = delete;

private:
	const char* m_prev = nullptr;
};

// Human-readable gate status for the menu/status line, e.g.
// "" (normal), "read-only (build mismatch)", "writers suspended".
std::string StatusText();

} // namespace WriteGate
