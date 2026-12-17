# VERIFICATION — mandatory checklist before handing out HK.zip

Run every step; do not distribute the package if any box fails.
Artifact under test: `_upload/HK.zip` — first verify
`SHA256 = 4EB06B80464047EF94C00147A3D55A10C1C33D2EBECFBDB5D73D5BFEC66517BF`.

## 0. Package integrity
- [ ] Automated: `powershell -File tools\release\verify_package.ps1 -ExpectedHash <zip hash>`
      → covers zip hash, per-file MANIFEST.txt comparison, .pdb/info.db
      hygiene, HK.exe identity strings scan and layout spot-check
      (exit 0 = sections 0, the objective parts of section 6, and layout pass).
- [ ] Recompute the zip hash manually once; it matches the value above.
- [ ] Unzip to a fresh folder; every file's SHA-256 equals the corresponding
      `MANIFEST.txt` entry (`Get-FileHash -Algorithm SHA256`).
- [ ] Folder layout: `HK.exe`, `MANIFEST.txt`, `vmm.dll`, `leechcore.dll`,
      `FTD3XX.dll`, `OrbitResources.dll`, `city_colliders.bvh`,
      `abcurves_continuous.bin`, `maps\` (8 pngs). **No `.pdb`, no `info.db`.**

## 1. Launch & attach (two-PC DMA)
- [ ] No console window appears at startup (debug console ships default-off).
- [ ] Runtime-missing dialog (rename-away test: move vmm.dll) reads
      **"HK - runtime components missing"**.
- [ ] With the game closed, status cycles "Attaching..." then errors cleanly;
      with the game open, status becomes `Attached | read-only` flavour.

## 2. Write-gate discipline
- [ ] Fresh config ⇒ `Mem Write Master Switch` OFF; toggles under it locked;
      `audit.csv` not created in `%LOCALAPPDATA%\HK\rr`.
- [ ] Raise master, enable Memory Aim → `audit.csv` appears; rows aggregate
      high-rate aim writes with `(xN)` folding, tagged `memory_aim`.
- [ ] Panic key mid-track: camera writes stop immediately; resumed writes only
      after panic clears.
- [ ] Disconnect cable / stop device → claims revoke, no crash, status degrades.
- [ ] Only two write domains ever appear: `memory_aim`, `recoil_assist`.
      (fov_changer / instant_loot / instant_unlock / custom_camera /
      skin_changer are GONE from this build — absent from audits and menus.)

## 3. Stripped-module regressions
- [ ] Misc ▸ Gameplay & Tools shows only master switch + crosshair hiding;
      no Camera Zoom / FOV Changer / Instant Loot / Instant Unlock rows.
- [ ] Misc tab has no "Skins" sub-page; AimController never spawns a skin
      worker (Task Manager: no unexpected thread spikes on attach).

## 4. Web radar (TASK 6)
- [ ] Radar ▸ Web Radar ON → dashboard reachable at `http://localhost:<port>`;
      URL contains the password path; netstat shows **127.0.0.1** binding
      (`netstat -ano | findstr <port>`).
- [ ] Enable **Allow LAN Devices** → listener rebinds (0.0.0.0), and
      *Require Password* reports locked-on; clearing it is a no-op.
- [ ] Browser cookie name is `hk_sid`; page stylesheet references `hk-btn`,
      `hk-select` (view-source: no `veox` substring anywhere).
- [ ] Inspect `%LOCALAPPDATA%\HK\rr\web-radar-access.json`: contains
      `passwordSha256` + `passwordProtected` + `passwordPlain` (base64, added in
      TASK 11b because DPAPI rotates under SSH), **no `"password"` plaintext
      key**. Base64 is reversible — treat the file as secret-bearing, not
      secret-free.

## 5. Aim humanization (TASK 4)
- [ ] Enable ShowDebug; on every new target pick a 150–250 ms freeze occurs
      with reason `reaction delay`, and never reappears while tracking.
- [ ] Long tracking (>1 s) shows ±~1 px organic drift (HandJitter on).
- [ ] Body to Head Escalation: `Target Bone = Chest`, włączone, 2 trafienia → po
      drugim trafieniu cel przeskakuje na głowę i już tam zostaje; przy HP ≤ 40
      z `Dynamic Bone Fallback` wraca na mostek; zmiana celu i przerwa > okna
      zerują licznik (widać powrót na klatkę).
- [ ] Eskalacja z zasłoniętą głową (np. za parapetem): po 2 trafieniach cel
      **nie** idzie na głowę, zostaje na klatce; po odsłonięciu głowy przechodzi
      na nią bez nowych trafień.
- [ ] Eskalacja „tylko nogi spod auta”: cel za samochodem, widoczne same nogi,
      po 2 trafieniach celownik schodzi na widoczne nogi/biodra, nie wisi na
      mostku za blachą; po wyjściu zza auta wraca na głowę.
- [ ] Kucający cel za niską osłoną: ESP pokazuje `[C]`, aim nie ucieka nad
      głowę, przy zasłonięciu mostka schodzi na miednicę; po wstaniu wraca wyżej.
- [ ] `Avoid Cover` ON, cel za autem z widoczną tylko głową (City): po
      `Cover Promote Delay` aim siedzi na głowie, `ShowDebug` pokazuje
      `Aim point: head (cover:alt)`; po wyjściu zza auta wraca na mostek
      (`Aim point: chest (bone)`), a strzały nie idą w blachę.
- [ ] Cel wsiada do auta i tylko głowa wystaje z okna: aim nie zostaje na
      zamkniętej szybie, przechodzi na widoczną głowę.
- [ ] Poza mapą City (Hub/Cottage) HUD pokazuje `cover: off (map/bvh)`, a aim
      zachowuje się jak przed zmianą (bez promocji, bez fałszywych osłon).
- [ ] Reakcja: ustawienie 110 ms daje w praktyce ~60–180 ms (notka w menu),
      nie stałe 150+; przy 200 ms band ~130–270 ms.
- [ ] Flick-heavy scenario: no overshoot beyond ~400°/s (cap engaged); raising
      the slider to 2000 lifts the limiter visibly.

## 6. Hygiene & exit
- [ ] `hk-diag.log` (profile dir) contains no "veox"/"Veox" tokens; log trails
      rename cleanly across sessions.
- [ ] Exit key / console close → clean teardown, no zombie processes; config
      saved under `%LOCALAPPDATA%\HK\rr`.
- [ ] Optional deep check: `strings HK.exe | findstr /i veox` → 0 hits
      (already verified at packaging; re-verify after any local rebuild).

## 7. Write signature (TASK 9 / `docs/EAC_HARDENING.md`)

- [ ] Cel stojący > 1 s przy włączonym memory-aim: `ShowDebug` pokazuje
      `writes/s` wyraźnie niższe niż przy prowadzeniu, a licznik `skip 01`
      rośnie; `g_lastVerdict` nie schodzi poniżej ±1 px na dłużej niż 100 ms.
      *Nie mierzyć tego wierszami `audit.csv` — audyt zwija wiersze per
      feature/adres co 2 s (WriteGate.cpp), więc `memory_aim` daje ~4 wiersze/s
      niezależnie od tempa zapisów.*
- [ ] Ciągły ogień 5 s z włączonym NoSpread/DynamicRecoil: `recoil_assist`
      **≤ 65 wierszy/s**, rozrzut wizualnie niezmieniony.
- [ ] 2-minutowy track: w logu/audit występują pauzy „oddechowe" (brak zapisów
      30–80 ms), a cel nie jest tracony po pauzie. HUD `ShowDebug` pokazuje
      w tym momencie `Write: ok  breath` / `Reason: breath` (EAC-06).
- [ ] `ShowDebug` pokazuje linię `EAC: … writes/s  skip 01/03/04`, a przy
      stojącym celu licznik `01` rośnie szybciej niż `writes/s` (EAC-09).
- [ ] `audit.csv` nie zawiera `NaN`/`Inf`.
- [ ] Wyzerowanie progów (`WriteIntervalJitterPct`, `MinWriteDeltaDeg`,
      `SpreadWriteIntervalMs` = 0) przywraca zachowanie sprzed TASK 9;
      pauzy EAC-06 i telemetria działają niezależnie od progów.

## 8. Window identity & DMA pacing (TASK 11 / D4, D5)

- [ ] Settings ▸ Overlay ▸ Window Identity ▸ Randomize → po restarcie tytuł to
      `HK <4 znaki>`, klasa `HK<4 znaki>` (dowód: linia `[Main] window identity`
      w `hk-diag.log`), proces nadal `HK.exe`, wsad/overlay działa.
      `FindWindow(nullptr, "HK")` daje 0 **tylko gdy sondę uruchomisz w sesji
      interaktywnej** — z SSH (sesja 0) okno jest w innej sesji i zwraca 0
      niezależnie od sufiksu.
- [ ] Clear + restart → okno znów `HK` (zgodność ze starymi narzędziami).
- [ ] `hk-diag.log` zawiera linię `[Main] window identity: class=HK<sufiks>`.
- [ ] 15-min sesja z domyślnym `DmaReadPacingJitterPct=20` bez 0xD1; po
      ustawieniu 0 pauza jest stała (zachowanie sprzed TASK 11).

## 9. Sign-off

Record date, builder and checkbox state alongside the distributed zip hash.
Any failure → fix, rebuild via `publish.ps1`, and repeat this sheet with the
NEW zip hash (never redistribute under an old hash).
