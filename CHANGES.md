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

## TASK 8 — dma-pacing
Configurable inter-transfer pacing of DMA bursts (`HK/Memory/Memory.cpp`,
`HK/SDK/RobRunReader.cpp`): `[Overlay] DmaReadPacingN` (default 8) and
`DmaReadPacingUs` (default 100 µs; either ≤ 0 disables). Every scatter
execution path (fresh + cached reads, gated writes) and the camera worker's
fresh samples account into one process-wide burst budget via the new
`Memory::NoteDmaTransfer()`; the Nth transfer parks its caller on a lazily
created high-resolution waitable timer (`std::this_thread` fallback).
Rationale: game-PC PCIe saturation while shader/asset-streaming bursts
coincide with DMA bursts is the suspected driver-level 0xD1 race on
X570/Gen1; spreading DMA load sharply reduces the collision probability at
negligible FPS overlay cost. Acceptance: 15-minute live game session with
active HK reads = zero BSOD.

## TASK 9 — write-signature pass (EAC hardening, part 1)

Backlog i model zagrożenia: `docs/EAC_HARDENING.md`. Wdrożone pozycje
EAC-01…EAC-05 — wszystkie dotyczą **podpisu ruchu i zapisu**, nie architektury:

- **EAC-05 walidacja wyjścia** — `CommitCameraAngles` odrzuca niepoprawny basis
  (NaN/Inf, niejednostkowy forward/right/up) zanim cokolwiek trafi do gry
  (`HK/Aim/AimController.cpp:1144`). Pojedynczy zły tick nie zostawia już
  kamery w kosmosie.
- **EAC-01 bramka redundantnych zapisów** — zapis pomijany, gdy korekta jest
  mniejsza niż `[Aim] MinWriteDeltaDeg` (domyślnie 0,02°), z wymuszonym
  commitem co 40 ms (`kForcedCommitUs`). Stan smoothingu dalej się liczy, więc
  wartość nie ginie — wychodzi z następnym commitem.
- **EAC-02 jitter kadencji** — `kWriteIntervalUs` (8 ms) mnożony przez
  ±`[Aim] WriteIntervalJitterPct`% (domyślnie 12%, xorshift32 z ziarnem na
  start workera). Koniec z metronomem 125,000 Hz.
- **EAC-03 limit burstów NoSpread** — zerowanie `Spread/Air/Move` nie częściej
  niż `[Aim] SpreadWriteIntervalMs` (domyślnie 16 ms) zamiast co tick.
- **EAC-04 bramka zmiany recoila** — zapis `RecoilOffset` tylko gdy przeliczona
  wartość różni się od ostatnio wysłanej o ≥1e-3 przy tym samym modelu.

Tryb debug pokazuje teraz stan `redundant` w `dbg.writeState`. Wszystkie trzy
progi mają wiersze w menu (Aim ▸ humanizacja) i clamp w deserializacji; 0 w
którymkolwiek wyłącza daną bramkę (powrót do zachowania sprzed zmiany).
Pozostałe pozycje backlogu (EAC-06…EAC-09) były otwarte; EAC-06 i EAC-09 domyka
TASK 10, otwarte zostają już tylko EAC-07 (D4) i EAC-08 (D5).

## TASK 10 — write-signature pass (EAC hardening, part 2: D1 + D2 domknięte)

Domknięcie klas **D1** (semantyka danych i tor kamery) i **D2** (rytm zapisów)
z `docs/EAC_HARDENING.md`; architektura bez zmian, nowych transakcji DMA brak.

- **EAC-05 pełna walidacja wyjścia** — `CommitCameraAngles` odrzuca teraz także
  basis niejednostkowy (|forward| poza 0,99–1,01) i kwaternion poza |q|² 1±0,15,
  nie tylko NaN/Inf. Zdegenerowany basis nie wygina już cicho kamery.
- **EAC-05/R5 luka przy instant-snap** — `Smoothness ≤ 1` przeskakiwał cap, bo
  tryb „natychmiastowy” wpisywał kąt docelowy wprost. Teraz i on przechodzi
  przez `MaxAngularVelocity` (cap na krok wg dt), więc nawet snap nie jest
  teleportem dla porównania z własnym inputem gry.
- **EAC-01/D2 jitter commitu wymuszonego** — 40 ms wymuszonego commitu mnożone
  tym samym ±% co interwał, żeby bramka redundantna nie stała się drugim
  metronomem (wcześniej: równo co 40 ms przy stojącym celu).
- **EAC-06 pauzy „oddechowe”** — po >3 s ciągłego trackingu strumień kątów staje
  na 30–80 ms co 20–40 s; bramka interwału jest zamknięta przez całą pauzę,
  stan smoothingu liczy dalej, więc błąd schodzi pierwszym commitem po pauzie.
  Nie odpala się w oknie reaction-delay (tam write path nie jest osiągany),
  re-armuje się przy zmianie celu.
- **EAC-03 na steady_clock** — limit burstów NoSpread liczył się z
  `GetTickCount64` (krok 15,6 ms), więc 16 ms bramka realnie dawała ~31 ms;
  teraz liczy się z `steady_clock` w mikrosekundach.
- **EAC-09 telemetria podpisu** — liczniki pominięć EAC-01/03/04 (relaksowane
  atomiki) plus okno 1 s na commity, widoczne w HUD przy `ShowDebug`
  (`EAC: N writes/s  skip 01:x 03:y 04:z`). Bez tego kryteriów z sekcji 3 nie
  da się wykazać.

Progi pozostają zerowalne (`MinWriteDeltaDeg`, `WriteIntervalJitterPct`,
`SpreadWriteIntervalMs` = 0 wyłącza daną bramkę); pauzy EAC-06 są wbudowane i
nie mają własnego suwaka, bo nie wpływają na celowanie.
Zakres bramek EAC-01/02/03/04/06 to tor pamięciowy (`AimType=0`); profil na
Makcu (HID) korzysta z nich dopiero po przełączeniu na memory-aim, a NoSpread i
recoil-assist działają w obu trybach.

## TASK 11 — backlog EAC domknięty (EAC-07 D4, EAC-08 D5)

Ostatnie dwie pozycje `docs/EAC_HARDENING.md`. Architektura bez zmian.

- **EAC-07 sufiks okna** — `[Overlay] WindowTitleSuffix` (alnum, max 16,
  domyślnie pusty = dotychczasowe zachowanie). Klasa okna to `HK`+sufiks, tytuł
  `HK sufiks`; sufiks jest sanityzowany w deserializacji i drugi raz w
  `Main.cpp` przed `Overlay::Run`. W Settings ▸ Overlay doszły `Randomize`
  (4 znaki hex, per instalacja) i `Clear`; zmiana działa od następnego startu.
  Nazwa procesu i binarki bez zmian, więc skrypty po `HK.exe` działają dalej.
- **EAC-08 jitter pacingu DMA** — `[Overlay] DmaReadPacingJitterPct` (0–50,
  domyślnie 20, 0 = stała pauza). Pauza między burstami jest mnożona przez
  0,8–1,2 (clamp 1..4×), PRNG to per-thread xorshift32 z ziarnem ze
  `steady_clock` — bez `rand()`, bez locka na hot path. Liczba transferów na
  klatkę bez zmian (R6), więc budżet DMA i FPS zostają te same.

Oba progi mają wiersze/komentarze w configu i clamp w deserializacji.

## TASK 12 — eskalacja „body → head”

Opcja celowania (Aim ▸ General): po `BoneEscalationHits` utratach HP na
śledzonym celu w oknie `BoneEscalationWindowMs` reszta starcia celuje w głowę.

- Sygnał to spadek `ent.health` między snapshotami (reader odświeża detale
  najwyżej co 500 ms na encję), więc licznik jest detektorem serii, nie logiem
  pelletów: przerwa dłuższa niż okno zeruje licznik, zmiana celu i utrata locka
  też. Wzrost HP (apteczka) tylko przenosi bazę.
- Zakres: tryby stałej kości (Head/Neck/Chest/Pelvis/Head & Body). Closest,
  Auto i Nearest Bone pomijają eskalację, bo i tak wybierają kość co klatkę.
- `DynamicBoneFallback` dalej działa: przy HP ≤ 40 albo zasłoniętej głowie
  schodzi do mostka, więc eskalacja nie trzyma w ścianie.
- Widoczność głowy jest sprawdzana **przed** przejściem: promień głowy z pose
  (gdy reader go policzył) albo bezpośredni promień BVH z kamery. Głowa schowana
  = eskalacja **nie** wchodzi na głowę.
- Przypadek „nogawki spod auta": gdy głowa jest zasłonięta, eskalacja strzela w
  widoczną część najbliższą celownikowi (szyja, mostek, miednica, biodra,
  kolana, stopy), a nie w mostek za blachą; po odsłonięciu głowy wraca na nią
  bez nowych trafień. Nic widocznego = normalna ścieżka kości (strzał przez
  osłonę), jak dotąd. Bez BVH nie ma czym sprawdzać — głowa uznawana za
  widoczną, tak jak w `VisibleBonesOnly`.

### TASK 13: kucanie i latencja (korekta po testach)

Objaw z gry: kucający cel = pudła, każda bliska walka przegrana.
- `EntityData::isCrouching` było **martwe** (deklaracja bez zapisu), więc
  `crouchHeights` nie odpalało się nigdy, a ESP nie miało tagu `[C]`.
  Detekcja z pozy: `Skeleton::LooksCrouched` (głowa blisko miednicy, oba
  anchory sanityzowane). Kucnięty cel: fallback syntetycznych wysokości na
  tabelę kucania, przy zasłonięciu zejście na **miednicę** (mostek jest za tą
  samą osłoną), w `VisibleBonesOnly` kolejność alt-kosci od miednicy. Tag `[C]`
  w ESP działa z tej samej funkcji.
- Reakcja: stały band 150–250 ms zamieniony na ±70 ms wokół ustawienia z
  podłogą 60 ms (ustawienie 110 ms i tak dawało 150 ms martwej ręki).
  Notka w menu pokazuje realny band.
- Profil `soloaim` nastawiony na zwarcie: `TargetBone=2` + eskalacja do głowy,
  Fov 26, Smoothness 8, EMA, reakcja 110, HardLock, switch 80 ms, cap 700 deg/s.
- Domyślnie wyłączone, progi w deserializacji zacieśnione (1–5 trafień,
  200–3000 ms); opcja i oba suwaki siedzą w menu i w indeksie wyszukiwania.
  Profil `soloaim` włącza ją przy `TargetBone=5`.

Brak zmian w torze zapisów: eskalacja wybiera tylko inny punkt kości.

## TASK 13 — offsets-20261218 (Cinemachine 3.1 patch)

Patch report only, nothing live-measured. Cinemachine 3.1 moves
`CinemachineBrain.m_CameraState` to `+0x90` as an inline struct, so `BrainFov`
now points at `CameraState + 0x00` (`Lens.FieldOfView`) and a `rr::CameraState`
layout block was added. `Game.GameModel` -> `0xE0` (`_screensUpdater` at `0xD0`,
used as a validated fast path in `FindScreensUpdater`), `GlobalModel` -> `0x38`,
`EosGlobalModel` -> `0x3A8`, `BattleCharacterPublicData.Nickname` -> `0x48`,
`References.InventoryItemDescriptions` -> `0x670`, `BattleScreenContent`
`RevealViewDescriptions`/`Scene` -> `0x548`/`0x580`,
`StartGameScreenUpdater._battleUpdaters` -> `0xA0`. `RobberInventoryCostModel`
lost both container aggregates; `Inventory::ReadBag` reads the new five-int
block and re-derives the totals as cash + items. Only `TypeInfo::GameModel` and
`TypeInfo::WorldEntitiesModel` were re-pinned (`0x74B1C68` / `0x74D4688`); the
rest of the TypeInfo table, `ClassTable::Slot`, `ClassIndex` and `AccessorRva`
are marked STALE and rely on the existing name validation / AOB fallbacks.
`ReadMoneyRules` accepts the renamed `Models.References.EnvironmentPreset`
class. PE fingerprints were measured on 2026-12-18 and pinned (GameAssembly
`0x6B25229D`/`0x081F1000`; UnityPlayer unchanged), so the pure-read gate no
longer trips on build identity.

Notes: `docs/issues/2026-12-18-patch-offsets.md`; changelog: `CHANGELOG.md`.

## TASK 4 — offsets-20261218-dump (supersedes the report pass)

Report values replaced by dump values. New `tools/sdk/` pair: `fetch_dump.py`
gates the HyperSDK upload on the pinned sha256 / PE stamp / metadata version and
caches it gitignored, `check_offsets.py` diffs header against dump and is at
`GONE=0 MOVED=0` on both scopes. `GlobalModel` corrected to `0x30`,
`RealmInfoModel` to `0x258`, `DisposeModels` to `0x30`, the CM2 prev-camera slot
dropped. `WorldEntitiesModel` re-derived in full because the patch re-declared
it (size `0x8F0`) instead of shifting it, and the entire TypeInfo table is now
dump-pinned. Roughly 130 patch renames are mapped through an explicit alias
table, kept-only native layout is listed in `KEPT` and annotated in the header.
`ClassTable::Slot`, `ClassIndex` and `AccessorRva` stay declared-stale: advisory,
self-healing, not derivable from the dump.

## Open items

0a. **Aim orbits the target** — deadzone from config (was hardcoded 0.5 px),
   3 ms interval floor on serial devices (1 kHz stream was coalesced away by the
   Makcu outbox), and a 125 % ceiling on the ABCurves renderer emission. A 200 ms
   `[Aim]` trace (dx/dy/vp/dev/kind/dz/gain) now lands in `hk-diag.log`; if the
   orbit survives, read that line first — a rotating dx/dy with `vp=native`
   means the projection, not the gain.
0. **Web radar IN MENU in-match** — `inMatch` is derived from `local.valid`
   (`localPosition.IsZero()`), so the local chain is the whole symptom. Two
   defects fixed: the local look-direction read skipped the
   `BattleCharacterData` → `<CommonData>` hop, and the character transform read
   assumed the inline `CharacterTransformModel` layout although `+0x58` is typed
   `ITransformModel` (a `TransformModel` wrapper instance is possible and is now
   tried first). Release logging of attach stages and a 2 s `[LocalChain]` probe
   were added because `DLOG` is compiled out in Release — judge the next session
   on `hk-diag.log` before touching offsets again.
1. **Live smoke test on 2026-12-18** — Release builds and the overlay starts,
   initialises and renders a first frame, but the DMA cable was not attached, so
   attach / FOV / ESP depth / bag value still need one session with the game
   running (`hk-diag.log`).
2. **`ClassTable::Slot` / `AccessorRva` / `ClassIndex`** — still stale and
   marked so; an AOB scan re-derives the slot at runtime, the accessor block is
   advisory, and a wrong TypeDef index fails the name check.
3. **Measured build fingerprints** — done for **2026-12-18** (GameAssembly
   `0x6B25229D` / `0x081F1000` / SHA-256 `4d66edc6…25f910`, UnityPlayer
   unchanged); `kPe*`/`k*Sha256` in `RobRunSDK.h` are filled and now also gate
   the dump fetch. Re-run `tools/fingerprint/read_build_fingerprint.ps1` on
   every game patch.
4. **abcurves generator** — if the original curve generator surfaces, rebuild
   `tools/abcurves_continuous.bin` with private seeds and refresh its
   manifest entry; until then the shipped curve DB is stock-derived (the
   fixed seed 7741 differentiates runtime behaviour, not the asset bytes).
5. **v145** — revisit when VS 2026 toolchain installs cleanly; the in-project
   pin means only two `<PlatformToolset>` lines change.
