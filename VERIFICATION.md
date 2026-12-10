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
      `passwordSha256` + `passwordProtected`, **no `"password"` plaintext key**.

## 5. Aim humanization (TASK 4)
- [ ] Enable ShowDebug; on every new target pick a 150–250 ms freeze occurs
      with reason `reaction delay`, and never reappears while tracking.
- [ ] Long tracking (>1 s) shows ±~1 px organic drift (HandJitter on).
- [ ] Flick-heavy scenario: no overshoot beyond ~400°/s (cap engaged); raising
      the slider to 2000 lifts the limiter visibly.

## 6. Hygiene & exit
- [ ] `hk-diag.log` (profile dir) contains no "veox"/"Veox" tokens; log trails
      rename cleanly across sessions.
- [ ] Exit key / console close → clean teardown, no zombie processes; config
      saved under `%LOCALAPPDATA%\HK\rr`.
- [ ] Optional deep check: `strings HK.exe | findstr /i veox` → 0 hits
      (already verified at packaging; re-verify after any local rebuild).

## Sign-off
Record date, builder and checkbox state alongside the distributed zip hash.
Any failure → fix, rebuild via `publish.ps1`, and repeat this sheet with the
NEW zip hash (never redistribute under an old hash).
