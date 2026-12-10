# HK — Network / OPSEC Audit (TASK 6)

Scope: full-tree source audit of `HK/**` for network activity, plus the
hardening shipped in this task. Audited 2026-12-10 on branch `opsec`.

## Hardening shipped

- **Web Radar binds to 127.0.0.1 by default.** Listening on all interfaces
  (0.0.0.0) requires enabling `Radar > Web Radar > Allow LAN Devices`;
  toggling it restarts the listener.
- **LAN exposure forces password authentication.** `Require Password` is
  derived (`config || LAN`), so an exposed listener can never run open.
- **Credential file is hashed at rest.** `%LOCALAPPDATA%\HK\rr\web-radar-access.json`
  now stores `requirePassword`, `passwordSha256` (hex) and `passwordProtected`
  (DPAPI, per-user). Plaintext never reaches disk; requests are verified by
  hashing the presented credential and comparing digests in constant time.
  Legacy plaintext records are migrated on first load and rewritten. Losing
  the DPAPI blob (other user/profile) rotates the credentials rather than
  leaking them.
- **Debug console ships default-off.** `AllocConsole()` only runs when
  `Settings > Overlay > Debug Console` is enabled (config `DebugConsole`,
  default `false`). A visible console window was free intelligence for any
  observer; now it is opt-in per session preference.

## Outbound-traffic audit (compile-time findings)

| Endpoint | Direction | Transport | Purpose |
|---|---|---|---|
| 127.0.0.1:`WebRadarPort` | inbound (loopback default) | TCP listener (`Esp/WebRadar.cpp`) | local browser dashboard |
| LAN interface (opt-in only) | inbound | TCP listener | dashboards on other devices |
| KMBox/Makcu/Medius device IP | outbound | UDP/TCP (`Input/DeviceBackend.cpp`, `Input/kmboxNet.cpp`, transports) | hardware aim peripheral control — only when a device is explicitly configured |
| *(none)* | — | — | **No HTTPS/internet endpoints, no telemetry, no update checks, no DNS lookups anywhere in `HK/**`.** |

Notes:

- `KillHistory` uses a named mutex (`Local\HK.rr.KillHistory`), not sockets.
- Map images are served from the local `WebRadar` map cache; nothing is
  downloaded.
- The only `http://` strings in the codebase are localhost URLs constructed
  for `ShellExecuteA` ("open browser").

## Residual risks / follow-ups

1. ~~Web radar pages keep the historical `veox_sid` cookie/session-token name~~
   **Resolved in TASK 7:** cookie/session token is now `hk_sid`, the served
   HTML/CSS carries `hk-*` class names (`hk-select`, `hk-btn`, `hkPulse`),
   the backdrop window class is `HKBackdrop`, the notify window label is
   `##hk_status_overlay`, and the perf env flags are `HK_PERF(_TRACE)`.
   Internal-only code identifiers (VeoxDiag, VeoxMenu, VeoxFonts,
   VEOX_PLAIN_STRINGS) are intentionally unchanged: they never leave the
   source tree or the process (no exports, PDBs stripped, no RTTI leakage
   of those names to observers).
2. The DPAPI blob is per-Windows-user, per-machine. Copying the profile
   directory between machines invalidates it (credentials rotate, which is
   the intended failure mode).
3. Device transports trust the configured device address; operators on the
   same LAN segment as an aim device can spoof it. Consider an explicit
   allowlist if multi-device setups grow.
