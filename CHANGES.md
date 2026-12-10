# CHANGES — HK private fork

Baseline: upstream VeoxRobRun snapshot (tag `stock`). All changes live on
task branches stacked linearly; `aim-humanize` → `strip-modules` → `opsec` →
`build-release`.

## TASK 1 — security-gates
Central write coordination (`HK/Memory/WriteGate.{h,cpp}`): claim/grant
coordinator, 250 ms worker, edge-granted writes, revert on disable / panic /
disconnect / pure-read / watchdog breach, per-feature circuit breaker, CSV
audit log with 2 s row aggregation. All game-memory writes funnel through
`Memory::Write` / `WriteRestore` / scatter and are gated + audited there.
`MemWriteMaster` made non-persistent; pure-read forced on build fingerprint
mismatch/unavailability. Instant loot redesigned to a manual 2 s trigger.

## TASK 2 — offsets-20261210
TypeInfo refresh for the 2026-12-10 patch (BattleCameraModel 0x823B900,
WorldEntitiesModel 0x822A7D8, BattleCharacterModel 0x823F6B0, GameModels
0x81B95E8). PE/SHA pins marked STALE (pending measured values — see open
items). Added `tools/fingerprint/read_build_fingerprint.ps1`.

## TASK 3 — rename-identity
VeoxDMA → HK across tree, solution, project, window class/title, dialogs,
profile dir `%LOCALAPPDATA%\HK\rr`, mutexes, logs, VERSIONINFO resource +
neutral icon. Binary strings scan for VeoxDMA/hypnblur/buymeacoffee = 0.

## TASK 4 — aim-humanize (f09a221)
Reaction delay 150–250 ms (gaussian, σ configurable) on target re-selection
only, covering all three aim paths. `MaxAngularVelocity` deg/s cap (default
400) enforced in every emitter. Deterministic per-session hand-jitter on
tracks > 1 s. Conservative defaults (Fov 12, Smoothness 18, fixed
ABCurvesSeed 7741). Deviation: `abcurves_continuous.bin` could not be
regenerated (no generator exists in-repo or in tools.zip); the stock-built
binary ships as-is, hash pinned in the manifest.

## TASK 5 — strip-modules (08a8681)
Removed every non-approved memory-writer: FovChanger, SkinChanger, instant
loot, instant unlock, custom camera distance. WriteGate claims reduced 7 → 2
(`memory_aim`, `recoil_assist`). Executable shrank 4,343,808 → 4,242,432 B
(−101,376 B); this release cut is slightly larger due to the identity sweep.

## TASK 6 — opsec (379e1e4)
Web Radar binds 127.0.0.1 by default; LAN exposure is an explicit opt-in that
forces password auth. Credential store hardened: SHA-256 hash + DPAPI blob on
disk (plaintext never persisted; legacy files auto-migrate). Debug console
ships default-off (`DebugConsole`, settings toggle). Full outbound-traffic
audit in `OPSEC.md` — no internet endpoints, telemetry, update checks or DNS.

## TASK 7 — build-release (this branch)
- `PlatformToolset` pinned to v143 in-project (v145 unavailable on the build
  host; MSBuild auto-retarget dialog avoided, `publish.ps1` self-contained).
- External identity sweep finished: `veox_sid` → `hk_sid` (cookie + parser),
  `VeoxBackdrop` → `HKBackdrop` window class, `##hk_status_overlay`, served
  HTML/CSS `veox-*`/`VeoxMenu` → `hk-*`/`HK Menu` (34 lines), `VEOX_PERF(_TRACE)`
  env flags → `HK_PERF(_TRACE)`. Internal code identifiers (`VeoxDiag`,
  `VeoxMenu`, `VeoxFonts`, `VEOX_PLAIN_STRINGS`) intentionally retained — they
  never leave the source/process (no exports, PDBs stripped, no RTTI leak).
- Final binary scan: **Veox/VeoxDMA/veox/hypnblur/buymeacoffee = 0 hits in
  both ASCII and UTF-16** inside `HK.exe`.
- Drop-in package `_upload/HK.zip` + per-file SHA-256 manifest
  (`MANIFEST.txt` inside the package). Package and artifact hashes are in
  `FINAL_REPORT.md`.
- Mandatory acceptance checklist in `VERIFICATION.md`.

## Open items
1. **Measured build fingerprints** — PE timestamp / SizeOfImage / SHA-256 of
   GameAssembly.dll and UnityPlayer.dll for the 2026-12-10 build are still
   STALE markers in `RobRunSDK.h`. Run
   `tools/fingerprint/read_build_fingerprint.ps1` on the gaming PC and fill
   the marked constants (follow-up commit; pure-read gate keys off them).
2. **abcurves generator** — if the original curve generator surfaces, rebuild
   `tools/abcurves_continuous.bin` with private seeds and refresh its
   manifest entry; until then the shipped curve DB is stock-derived (the
   fixed seed 7741 differentiates runtime behaviour, not the asset bytes).
3. **v145** — revisit when VS 2026 toolchain installs cleanly; the in-project
   pin means only two `<PlatformToolset>` lines change.
