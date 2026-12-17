#pragma once
#include <string>

namespace WebRadar {

inline const std::string& GetWebRadarHtml()
{
	static const std::string kHtml = std::string(R"raw_html(<!DOCTYPE html>
<html lang="en">
<head>
<link rel="icon" href="data:,">
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<title>HK — Web Radar</title>
<style>
  :root {
    --bg: #101016;
    --card: #14141c;
    --elevated: #1a1a24;
    --control: #1c1c27;
    --stroke: #1e1e29;
    --stroke-soft: #191923;
    --track: #232330;
    --text: #e4e4ee;
    --text-mid: #b6b6c8;
    --text-dim: #68687c;
    --text-faint: #4c4c5e;
    --accent: #8b5cf6;
    --accent-bright: #a884ff;
    --green: #46c278;
    --amber: #e6b84c;
    --red: #e55353;
    --teal: #2ec4b6;
    --radius-card: 10px;
    --radius-ctrl: 6px;
  }

  * { box-sizing: border-box; margin: 0; padding: 0; }
  html, body {
    width: 100%; height: 100%;
    background: var(--bg);
    color: var(--text);
    font-family: "Maven Pro", "Segoe UI", -apple-system, BlinkMacSystemFont, Roboto, sans-serif;
    font-size: 12px;
    overflow: hidden;
    user-select: none;
    -webkit-user-select: none;
  }

  /* App Shell: Topbar + Main (Canvas + Collapsible Drawer) + Footer */
  .app {
    display: flex;
    flex-direction: column;
    width: 100%;
    height: 100%;
    background: var(--bg);
  }

  /* Top Bar (matches HK Menu kTop header) */
  .topbar {
    height: 50px;
    min-height: 50px;
    background: var(--card);
    border-bottom: 1px solid var(--stroke);
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 0 14px;
    gap: 12px;
    z-index: 50;
  }

  .topbar-left, .topbar-center, .topbar-right {
    display: flex;
    align-items: center;
    gap: 10px;
  }

  .brand {
    display: flex;
    align-items: center;
    gap: 9px;
    padding-right: 12px;
    border-right: 1px solid var(--stroke);
  }
  .brand-mark {
    width: 28px; height: 28px;
    border-radius: 7px;
    background: var(--elevated);
    border: 1px solid var(--stroke);
    display: flex;
    align-items: center;
    justify-content: center;
    color: var(--accent);
    font-weight: 800;
    font-size: 14px;
    letter-spacing: -0.5px;
  }
  .brand-title {
    display: flex;
    flex-direction: column;
    line-height: 1.1;
  }
  .brand-name {
    font-size: 13px;
    font-weight: 700;
    color: var(--text);
    letter-spacing: 0.4px;
  }
  .brand-sub {
    font-size: 10px;
    font-weight: 600;
    color: var(--text-dim);
    letter-spacing: 0.8px;
    text-transform: uppercase;
  }

  /* Status Pill */
  .status-pill {
    display: inline-flex;
    align-items: center;
    gap: 6px;
    height: 26px;
    padding: 0 10px;
    border-radius: 999px;
    background: var(--elevated);
    border: 1px solid var(--stroke);
    font-size: 11px;
    font-weight: 600;
    color: var(--text-dim);
  }
  .status-dot {
    width: 7px; height: 7px;
    border-radius: 50%;
    background: var(--red);
  }
  .status-pill.online { color: var(--text); border-color: rgba(70, 194, 120, 0.35); }
  .status-pill.online .status-dot { background: var(--green); }
  .status-pill.waiting .status-dot { background: var(--amber); }

  /* Role Counter Strip */
  .role-strip {
    display: inline-flex;
    align-items: center;
    overflow-x: auto;
    gap: 10px;
    height: 28px;
    padding: 0 11px;
    border-radius: 999px;
    background: var(--elevated);
    border: 1px solid var(--stroke);
    font-size: 11px;
    font-weight: 700;
    letter-spacing: 0.4px;
    color: var(--text);
  }
  .role-strip.hidden { display: none; }
  .role-chip {
    display: inline-flex;
    align-items: center;
    flex-shrink: 0;
    white-space: nowrap;
    gap: 5px;
    color: var(--text-mid);
  }
  .role-chip.dim { opacity: 0.43; }
  .role-chip.hidden { display: none; }
  .role-chip-dot {
    width: 7px; height: 7px;
    border-radius: 50%;
    flex-shrink: 0;
  }
  .role-chip-val {
    color: var(--accent-bright);
    font-variant-numeric: tabular-nums;
    min-width: 2ch;
    text-align: right;
    display: inline-block;
  }

  /* Segmented Mode Switch (Full Map / Minimap) */
  .segmented {
    display: inline-flex;
    background: var(--bg);
    border: 1px solid var(--stroke);
    border-radius: 7px;
    padding: 2px;
    gap: 2px;
  }
  .seg-btn {
    border: none;
    background: transparent;
    color: var(--text-dim);
    font-family: inherit;
    font-size: 11.5px;
    font-weight: 600;
    padding: 5px 12px;
    border-radius: 5px;
    cursor: pointer;
    transition: background 0.14s, color 0.14s;
  }
  .seg-btn:hover { color: var(--text-mid); }
  .seg-btn.active {
    background: var(--accent);
    color: #fff;
  }

  /* Flat Matte Select & Buttons (HK Menu style) */
  .hk-select {
    background: var(--control);
    color: var(--text);
    border: 1px solid var(--stroke);
    border-radius: var(--radius-ctrl);
    padding: 5px 10px;
    font-family: inherit;
    font-size: 11.5px;
    font-weight: 600;
    outline: none;
    cursor: pointer;
  }
  .hk-select:hover, .hk-select:focus {
    border-color: var(--accent);
  }
  .hk-select option {
    background: var(--card);
    color: var(--text);
  }

  .hk-btn {
    background: var(--control);
    color: var(--text-mid);
    border: 1px solid var(--stroke);
    border-radius: var(--radius-ctrl);
    height: 28px;
    padding: 0 10px;
    font-family: inherit;
    font-size: 11.5px;
    font-weight: 600;
    cursor: pointer;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    gap: 5px;
    transition: background 0.12s, border-color 0.12s, color 0.12s;
  }
  .hk-btn:hover {
    background: var(--elevated);
    border-color: var(--accent);
    color: var(--text);
  }
  .hk-btn.accent {
    background: var(--accent);
    border-color: var(--accent);
    color: #fff;
  }
  .hk-btn.accent:hover {
    background: var(--accent-bright);
    border-color: var(--accent-bright);
  }
  .hk-btn.icon-only {
    width: 28px;
    padding: 0;
  }
)raw_html") + R"raw_html(
  /* Workspace */
  .workspace {
    position: relative;
    flex: 1;
    display: flex;
    min-height: 0;
    overflow: hidden;
  }

  .canvas-wrap {
    position: relative;
    flex: 1;
    min-width: 0;
    background: var(--bg);
    overflow: hidden;
  }

  #radarCanvas {
    position: absolute;
    inset: 0;
    width: 100%;
    height: 100%;
    display: block;
    cursor: grab;
  }
  #radarCanvas:active { cursor: grabbing; }

  .house-markers, .workbench-markers { position: absolute; inset: 0; pointer-events: none; }
  .house-markers { z-index: 4; }
  .workbench-markers { z-index: 2; }
  .house-pin {
    position: absolute;
    left: 0; top: 0;
    width: 30px; height: 30px;
    translate: -50% -50%;
    display: grid;
    place-items: center;
    pointer-events: auto;
    touch-action: manipulation;
    cursor: pointer;
    border: 1px solid var(--accent);
    border-radius: 8px;
    background: var(--elevated);
    color: var(--accent-bright);
    font: 700 24px/1 "Segoe UI Symbol", "Segoe UI", sans-serif;
  }
  .house-pin:hover, .house-pin:focus-visible, .house-pin[aria-expanded="true"] {
    color: #fff;
    background: var(--accent);
  }
  .house-detail-title { font-weight: 700; overflow-wrap: anywhere; }
  .house-section-title { color: var(--text-dim); font-weight: 700; margin-top: 4px; }
  .house-detail-indent { padding-left: 10px; overflow-wrap: anywhere; }
  .house-detail-cargo { padding-left: 20px; color: var(--text-mid); overflow-wrap: anywhere; }
  .house-warning { color: #ffbf70; }
  .house-danger { color: #ff8484; }

  .workbench-pin {
    position: absolute;
    left: 0; top: 0;
    translate: -50% -50%;
    display: grid;
    place-items: center;
    padding: 0;
    border: 0;
    border-radius: 50%;
    background: transparent;
    color: #e2f4ff;
    cursor: pointer;
    pointer-events: auto;
    touch-action: manipulation;
  }
  .workbench-dot {
    display: grid;
    place-items: center;
    min-width: 17px;
    height: 17px;
    padding: 0 3px;
    border: 1px solid #9edfff;
    border-radius: 999px;
    background: #23506d;
    font-size: 11px;
    font-weight: 700;
    line-height: 1;
  }
  .workbench-pin[aria-expanded="true"] .workbench-dot,
  .workbench-pin:focus-visible .workbench-dot {
    background: #b6e7ff;
    color: #173047;
  }
  .workbench-pin:focus-visible { outline: 2px solid #b6e7ff; outline-offset: -4px; }
  .map-details-card {
    position: absolute;
    left: 0; top: 0;
    z-index: 3;
    display: flex;
    flex-direction: column;
    width: 260px;
    border: 1px solid var(--stroke);
    border-radius: 10px;
    background: var(--card);
    box-shadow: 0 6px 20px #0005;
    overflow: hidden;
  }
  .map-details-card[hidden] { display: none; }
  .map-details-head {
    flex-shrink: 0;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 6px;
    padding: 5px 8px 5px 10px;
    border-bottom: 1px solid var(--stroke);
    font-weight: 700;
    overflow-wrap: anywhere;
  }
  .map-details-body {
    min-height: 0;
    overflow-y: auto;
    overscroll-behavior: contain;
    scrollbar-color: var(--track) var(--card);
    scrollbar-width: thin;
    touch-action: pan-y;
    padding: 0 10px;
    overflow-wrap: anywhere;
  }
  .map-details-body section { padding: 7px 0; }
  .map-details-body section + section { border-top: 1px solid var(--stroke); }
  .workbench-card-name { font-weight: 700; }
  .workbench-card-cargo { color: var(--text-mid); margin-top: 3px; }
  .house-details-card {
    left: auto;
    top: 8px;
    right: 8px;
    z-index: 5;
    width: 300px;
    max-width: calc(100% - 16px);
    max-height: min(460px, calc(100% - 16px));
  }
  .house-details-body { padding: 8px 10px; }
  .house-details-body > div + div { margin-top: 5px; }

  /* Floating Compass Badge */
  .compass {
    position: absolute;
    top: 12px; left: 12px;
    width: 40px; height: 40px;
    border-radius: 50%;
    background: rgba(20, 20, 28, 0.92);
    border: 1px solid var(--stroke);
    display: flex;
    align-items: center;
    justify-content: center;
    font-size: 12px;
    font-weight: 800;
    color: var(--red);
    pointer-events: none;
    z-index: 10;
  }
  .compass::after {
    content: "";
    position: absolute;
    top: 3px;
    width: 0; height: 0;
    border-left: 4px solid transparent;
    border-right: 4px solid transparent;
    border-bottom: 5px solid var(--red);
  }

  /* Quick Zoom Stack (bottom-left of canvas) */
  .zoom-stack {
    position: absolute;
    bottom: 12px; left: 12px;
    display: flex;
    flex-direction: column;
    gap: 4px;
    z-index: 10;
  }
  .zoom-stack .hk-btn {
    width: 30px; height: 30px;
    background: rgba(20, 20, 28, 0.92);
    font-size: 14px;
  }

  /* In-Menu / Lobby Overlay (HK Menu flat matte card) */
  .menu-overlay {
    position: absolute;
    inset: 0;
    background: rgba(16, 16, 22, 0.88);
    backdrop-filter: blur(6px);
    -webkit-backdrop-filter: blur(6px);
    display: flex;
    align-items: center;
    justify-content: center;
    z-index: 15;
    transition: opacity 0.2s ease;
  }
  .menu-overlay.hidden {
    opacity: 0;
    pointer-events: none;
  }
  .menu-card {
    width: 360px;
    max-width: calc(100% - 32px);
    background: var(--card);
    border: 1px solid var(--stroke);
    border-radius: 12px;
    padding: 26px 24px 22px;
    display: flex;
    flex-direction: column;
    align-items: center;
    text-align: center;
    gap: 12px;
    box-shadow: 0 18px 48px rgba(0, 0, 0, 0.55);
  }
  .menu-emblem {
    width: 52px; height: 52px;
    border-radius: 12px;
    background: var(--elevated);
    border: 1px solid var(--stroke);
    display: flex;
    align-items: center;
    justify-content: center;
    font-size: 24px;
    font-weight: 800;
    color: var(--accent);
    position: relative;
  }
  .menu-emblem::after {
    content: "";
    position: absolute;
    inset: -5px;
    border-radius: 15px;
    border: 1px solid var(--accent);
    opacity: 0.35;
    animation: hkPulse 2.2s ease-in-out infinite;
  }
  @keyframes hkPulse {
    0%, 100% { transform: scale(0.96); opacity: 0.25; }
    50% { transform: scale(1.04); opacity: 0.6; }
  }
  .menu-title {
    font-size: 18px;
    font-weight: 700;
    color: var(--text);
    letter-spacing: 0.3px;
  }
  .menu-sub {
    font-size: 12px;
    color: var(--text-dim);
    line-height: 1.45;
  }
  .menu-divider {
    width: 100%;
    height: 1px;
    background: var(--stroke-soft);
    margin: 4px 0;
  }
  .menu-actions {
    width: 100%;
    display: flex;
    align-items: center;
    gap: 8px;
  }
  .menu-actions .hk-select {
    flex: 1;
    height: 30px;
  }
  .menu-actions .hk-btn {
    height: 30px;
    padding: 0 14px;
  }
  .menu-meta {
    display: flex;
    align-items: center;
    gap: 8px;
    font-size: 11px;
    color: var(--text-dim);
  }
  .menu-meta b { color: var(--text-mid); font-weight: 600; }

  /* Right Control Panel (HK Menu flat matte cards) */
  .drawer {
    width: 286px;
    min-width: 286px;
    background: var(--bg);
    border-left: 1px solid var(--stroke);
    padding: 10px;
    display: flex;
    flex-direction: column;
    gap: 10px;
    overflow-y: auto;
    z-index: 20;
    transition: margin-right 0.16s ease;
  }
  .drawer.collapsed {
    margin-right: -286px;
    border-left: none;
  }
  .drawer::-webkit-scrollbar { width: 5px; }
  .drawer::-webkit-scrollbar-track { background: transparent; }
  .drawer::-webkit-scrollbar-thumb { background: var(--track); border-radius: 4px; }
  .drawer > .card { flex-shrink: 0; }

  .card {
    background: var(--card);
    border: 1px solid var(--stroke);
    border-radius: var(--radius-card);
    overflow: hidden;
  }
  .card-header {
    height: 32px;
    padding: 0 12px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    border-bottom: 1px solid var(--stroke-soft);
    font-size: 11px;
    font-weight: 700;
    letter-spacing: 0.6px;
    text-transform: uppercase;
    color: var(--text-mid);
  }
  .card-badge {
    font-size: 10px;
    font-weight: 700;
    color: var(--accent-bright);
    background: var(--elevated);
    padding: 1px 7px;
    border-radius: 999px;
    border: 1px solid var(--stroke);
  }
  .card-body {
    padding: 8px 12px;
    display: flex;
    flex-direction: column;
    gap: 7px;
  }

  /* Pill-only Toggle Row (matches HKMenu::ToggleRow) */
  .toggle-row {
    display: flex;
    align-items: center;
    justify-content: space-between;
    min-height: 22px;
    cursor: pointer;
    gap: 8px;
  }
  .toggle-row span {
    color: var(--text-mid);
    font-size: 12px;
    font-weight: 500;
    transition: color 0.12s;
  }
  .toggle-row:hover span { color: var(--text); }
  .pill {
    position: relative;
    width: 34px;
    height: 18px;
    border-radius: 999px;
    background: var(--track);
    border: 1px solid var(--stroke);
    transition: background 0.15s, border-color 0.15s;
    flex-shrink: 0;
  }
  .pill::after {
    content: "";
    position: absolute;
    top: 2px; left: 2px;
    width: 12px; height: 12px;
    border-radius: 50%;
    background: var(--text-dim);
    transition: transform 0.15s, background 0.15s;
  }
  .toggle-row input { display: none; }
  .toggle-row input:checked + .pill {
    background: var(--accent);
    border-color: var(--accent);
  }
  .toggle-row input:checked + .pill::after {
    transform: translateX(16px);
    background: #fff;
  }

  /* Inline Slider Row (matches HKMenu::SliderFloatRow) */
  .slider-row {
    display: flex;
    flex-direction: column;
    gap: 4px;
  }
  .slider-head {
    display: flex;
    justify-content: space-between;
    font-size: 11.5px;
    color: var(--text-mid);
  }
  .slider-val {
    color: var(--text);
    font-weight: 700;
    font-variant-numeric: tabular-nums;
  }
  input[type="range"] {
    -webkit-appearance: none;
    appearance: none;
    width: 100%;
    height: 5px;
    border-radius: 999px;
    background: var(--track);
    outline: none;
    cursor: pointer;
  }
  input[type="range"]::-webkit-slider-thumb {
    -webkit-appearance: none;
    appearance: none;
    width: 13px; height: 13px;
    border-radius: 50%;
    background: var(--accent);
    border: 2px solid var(--card);
    cursor: pointer;
  }

  .select-row {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
  }
  .select-row label {
    color: var(--text-mid);
    font-size: 11.5px;
    font-weight: 500;
  }
  .select-row .hk-select {
    min-width: 120px;
    padding: 3px 8px;
    font-size: 11px;
  }

  /* Live Players List */
  .player-list {
    display: flex;
    flex-direction: column;
    gap: 3px;
    max-height: 210px;
    overflow-y: auto;
  }
  .player-list::-webkit-scrollbar { width: 4px; }
  .player-list::-webkit-scrollbar-thumb { background: var(--track); border-radius: 4px; }
  .player-item {
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 4px 7px;
    border-radius: 6px;
    background: var(--elevated);
    border: 1px solid transparent;
    cursor: pointer;
    gap: 6px;
    font-size: 11.5px;
  }
  .player-item:hover { border-color: var(--accent); }
  .player-left {
    display: flex;
    align-items: center;
    gap: 6px;
    min-width: 0;
  }
  .role-dot {
    width: 7px; height: 7px;
    border-radius: 50%;
    flex-shrink: 0;
  }
  .player-details { min-width: 0; }
  .player-name, .player-held-item {
    display: block;
    white-space: nowrap;
    overflow: hidden;
    text-overflow: ellipsis;
  }
  .player-name { color: var(--text); font-weight: 600; }
  .player-held-item { color: var(--text-dim); font-size: 10.5px; }
  .player-meta {
    color: var(--text-dim);
    font-size: 10.5px;
    font-variant-numeric: tabular-nums;
    flex-shrink: 0;
  }

  /* Footer (matches HK Menu kFooter) */
  .footer {
    height: 30px;
    min-height: 30px;
    background: var(--card);
    border-top: 1px solid var(--stroke);
    padding: 0 14px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    font-size: 11px;
    color: var(--text-dim);
    z-index: 50;
  }
  .footer-group {
    display: flex;
    align-items: center;
    gap: 14px;
  }
  .footer-val {
    color: var(--text);
    font-weight: 600;
    font-variant-numeric: tabular-nums;
  }
  .legend-inline {
    display: flex;
    align-items: center;
    gap: 10px;
  }
  .legend-chip {
    display: inline-flex;
    align-items: center;
    gap: 4px;
    font-size: 10.5px;
    color: var(--text-mid);
  }
  .legend-chip i {
    display: inline-block;
    width: 7px; height: 7px;
    border-radius: 50%;
  }

  @media (max-width: 780px) {
    .legend-inline { display: none; }
    .drawer { position: absolute; right: 0; top: 0; bottom: 0; box-shadow: -8px 0 24px rgba(0,0,0,0.5); }
  }
</style>
</head>
)raw_html" + R"raw_html(<body>
<div class="app">
  <!-- Top Header -->
  <header class="topbar">
    <div class="topbar-left">
      <div class="brand">
        <div class="brand-mark">V</div>
        <div class="brand-title">
          <span class="brand-name">HK</span>
          <span class="brand-sub">Web Radar</span>
        </div>
      </div>
      <div id="statusPill" class="status-pill waiting">
        <span class="status-dot"></span>
        <span id="statusText">CONNECTING</span>
      </div>
    </div>

    <div class="topbar-center">
      <select id="mapSelect" class="hk-select" title="Active Map"></select>
      <div id="roleStrip" class="role-strip" title="Live Role Counts">
        <span class="role-chip"><i id="rcPolDot" class="role-chip-dot" style="background:#4A90E2"></i>Cop <span id="rcPolVal" class="role-chip-val">0</span></span>
        <span class="role-chip"><i id="rcCrmDot" class="role-chip-dot" style="background:#E04A4A"></i>Robber <span id="rcCrmVal" class="role-chip-val">0</span></span>
        <span class="role-chip"><i id="rcCivDot" class="role-chip-dot" style="background:#D8D8D8"></i>Citizen <span id="rcCivVal" class="role-chip-val">0</span></span>
        <span class="role-chip hidden" data-role-count="settler"><i class="role-chip-dot" style="background:#D8D8D8"></i>Settler <span class="role-chip-val">0</span></span>
        <span class="role-chip hidden" data-role-count="clanBattleMember"><i class="role-chip-dot" style="background:#c0a5eb"></i>Clan Battle Member <span class="role-chip-val">0</span></span>
        <span class="role-chip hidden" data-role-count="prisoner"><i class="role-chip-dot" style="background:#e8b578"></i>Prisoner <span class="role-chip-val">0</span></span>
        <span class="role-chip hidden" data-role-count="hubber"><i class="role-chip-dot" style="background:#96afe1"></i>Hubber <span class="role-chip-val">0</span></span>
        <span id="rcUnkChip" class="role-chip dim hidden"><i class="role-chip-dot" style="background:#aaaeaa"></i>Unknown <span id="rcUnkVal" class="role-chip-val">0</span></span>
      </div>
    </div>

    <div class="topbar-right">
      <button id="btnCenter" class="hk-btn" title="Center on Local Player [Space]">Center</button>
      <button id="btnReset" class="hk-btn" title="Reset View">Reset</button>
      <button id="btnDrawer" class="hk-btn accent" title="Toggle Controls Panel">Panel</button>
    </div>
  </header>

  <!-- Main Workspace -->
  <div class="workspace">
    <div class="canvas-wrap">
      <canvas id="radarCanvas"></canvas>
      <div id="workbenchMarkers" class="workbench-markers"></div>
      <div id="houseMarkers" class="house-markers" hidden></div>
      <section id="workbenchCard" class="map-details-card" aria-labelledby="workbenchCardTitle" hidden>
        <div class="map-details-head">
          <span id="workbenchCardTitle"></span>
          <button id="closeWorkbenchCard" class="hk-btn" type="button" aria-label="Close workbench details">×</button>
        </div>
        <div id="workbenchCardBody" class="map-details-body" tabindex="0"></div>
      </section>
      <section id="houseDetails" class="map-details-card house-details-card" aria-labelledby="houseDetailsTitle" hidden>
        <div class="map-details-head">
          <span id="houseDetailsTitle">House Info</span>
          <button id="closeHouseDetails" class="hk-btn" type="button" aria-label="Close House Info">×</button>
        </div>
        <div id="houseDetailsBody" class="map-details-body house-details-body" tabindex="0"></div>
      </section>
      <div id="compass" class="compass">N</div>
      <div class="zoom-stack">
        <button id="btnZoomIn" class="hk-btn" title="Zoom In (+)">+</button>
        <button id="btnZoomOut" class="hk-btn" title="Zoom Out (-)">-</button>
      </div>

      <!-- In-Menu / Lobby Screen -->
      <div id="menuOverlay" class="menu-overlay">
        <div class="menu-card">
          <div class="menu-emblem">V</div>
          <div id="menuTitle" class="menu-title">In Menu</div>
          <div id="menuSub" class="menu-sub">Waiting for a battle to start. The map will switch and lock onto your position automatically on spawn.</div>
          <div class="menu-meta">
            <span>Status: <b id="menuConn">Connecting...</b></span>
            <span>·</span>
            <span>Location: <b id="menuLoc">Lobby</b></span>
          </div>
          <div class="menu-divider"></div>
          <div class="menu-actions">
            <select id="menuMapSelect" class="hk-select" title="Preview Map"></select>
            <button id="btnPreviewMap" class="hk-btn accent">Preview Map</button>
          </div>
        </div>
      </div>
    </div>

    <!-- Flat Matte Control Drawer -->
    <aside id="drawer" class="drawer">
      <div class="card">
        <div class="card-header"><span>View &amp; Tracking</span></div>
        <div class="card-body">
          <label class="toggle-row"><span>Follow Local Player</span><input type="checkbox" id="chkFollow" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Rotate With Camera</span><input type="checkbox" id="chkRotate"><span class="pill"></span></label>
          <label class="toggle-row"><span>Show FOV Cone</span><input type="checkbox" id="chkFov" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>BVH Wall Contours</span><input type="checkbox" id="chkBvh"><span class="pill"></span></label>
          <div class="slider-row">
            <div class="slider-head"><span>Icon Scale</span><span id="valScale" class="slider-val">1.0x</span></div>
            <input type="range" id="rngScale" min="0.5" max="2.0" step="0.05" value="1.0">
          </div>
        </div>
      </div>

      <div class="card">
        <div class="card-header"><span>In-Game Map Layers</span></div>
        <div class="card-body">
          <label class="toggle-row"><span>Players</span><input type="checkbox" id="chkPlayers" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Show Teammates</span><input type="checkbox" id="chkTeammates" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Show Held Items</span><input type="checkbox" id="chkHeldItems"><span class="pill"></span></label>
          <label class="toggle-row"><span>Player &amp; Driver Names</span><input type="checkbox" id="chkNames" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Vehicles (Cars &amp; Helis)</span><input type="checkbox" id="chkVehicles" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Dropped Bags</span><input type="checkbox" id="chkBags"><span class="pill"></span></label>
          <label class="toggle-row"><span>Valuables &amp; Loot</span><input type="checkbox" id="chkLoot"><span class="pill"></span></label>
          <label class="toggle-row"><span>Cargo</span><input type="checkbox" id="chkCargo"><span class="pill"></span></label>
          <div class="select-row">
            <label for="selMinRarity">Loot Rarity</label>
            <select id="selMinRarity" class="hk-select">
              <option value="0">All</option>
              <option value="1">Uncommon+</option>
              <option value="2">Rare+</option>
              <option value="3" selected>Epic+</option>
              <option value="4">Legendary+</option>
              <option value="5">Mythical</option>
            </select>
          </div>
          <div class="select-row">
            <label for="selCargoRarity">Cargo Rarity</label>
            <select id="selCargoRarity" class="hk-select">
              <option value="0">All</option>
              <option value="1" selected>Uncommon+</option>
              <option value="2">Rare+</option>
              <option value="3">Epic+</option>
              <option value="4">Legendary+</option>
              <option value="5">Mythical</option>
            </select>
          </div>
        </div>
      </div>

      <div class="card">
        <div class="card-header"><span>House Info</span></div>
        <div class="card-body">
          <label class="toggle-row"><span>Show Houses</span><input type="checkbox" id="chkHouses"><span class="pill"></span></label>
          <div class="slider-row">
            <div class="slider-head"><label for="houseRange">House Range</label><span id="houseRangeValue" class="slider-val">300 m</span></div>
            <input type="range" id="houseRange" min="50" max="1000" step="1" value="300">
          </div>
          <label class="toggle-row"><span>Detailed Workbench Labels</span><input type="checkbox" id="chkWorkbenchLabels" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Workbench Contents</span><input type="checkbox" id="chkWorkbenchContents" checked><span class="pill"></span></label>
          <label class="toggle-row"><span>Grow Room Plant Type and Level</span><input type="checkbox" id="chkPlantLevels"><span class="pill"></span></label>
          <div class="slider-row">
            <div class="slider-head"><label for="houseFontSize">House Font Size</label><span id="houseFontValue" class="slider-val">12 px</span></div>
            <input type="range" id="houseFontSize" min="1" max="24" step="1" value="12">
          </div>
        </div>
      </div>

      <div class="card">
        <div class="card-header">
          <span>Live Players</span>
          <span id="playerCountBadge" class="card-badge">0</span>
        </div>
        <div class="card-body">
          <div id="playerList" class="player-list"></div>
        </div>
      </div>
    </aside>
  </div>

  <!-- Footer -->
  <footer class="footer">
    <div class="footer-group">
      <span>LOC <span id="hudLoc" class="footer-val">-</span></span>
      <span>POS <span id="hudPos" class="footer-val">-</span></span>
      <span>ZOOM <span id="hudZoom" class="footer-val">1.0x</span></span>
      <span>FEED <span id="hudRate" class="footer-val">0 Hz</span></span>
    </div>
    <div class="legend-inline">
      <span class="legend-chip"><i style="background:#ffffff;box-shadow:0 0 0 1px #4c4c5e"></i>You</span>
      <span class="legend-chip"><i style="background:#46e15a"></i>Civilian</span>
      <span class="legend-chip"><i style="background:#4bebeb"></i>Team</span>
      <span class="legend-chip"><i style="background:#3791ff"></i>Police</span>
      <span class="legend-chip"><i style="background:#ff4444"></i>Criminal</span>
      <span class="legend-chip"><i style="background:#ffd02a"></i>Safe / Bag</span>
    </div>
  </footer>
</div>
)raw_html" + R"raw_html(<script>
  const radarBase = new URL(".", window.location.href).pathname;
  const radarUrl = route => radarBase + (route.startsWith("/") ? route.slice(1) : route);
(() => {
  const canvas = document.getElementById("radarCanvas");
  const ctx = canvas.getContext("2d", { alpha: false });

  // DOM refs
  const statusPill = document.getElementById("statusPill");
  const statusText = document.getElementById("statusText");
  const mapSelect = document.getElementById("mapSelect");
  const btnCenter = document.getElementById("btnCenter");
  const btnReset = document.getElementById("btnReset");
  const btnDrawer = document.getElementById("btnDrawer");
  const drawer = document.getElementById("drawer");
  const btnZoomIn = document.getElementById("btnZoomIn");
  const btnZoomOut = document.getElementById("btnZoomOut");
  const compass = document.getElementById("compass");
  const menuOverlay = document.getElementById("menuOverlay");
  const menuTitle = document.getElementById("menuTitle");
  const menuSub = document.getElementById("menuSub");
  const menuConn = document.getElementById("menuConn");
  const menuLoc = document.getElementById("menuLoc");
  const menuMapSelect = document.getElementById("menuMapSelect");
  const btnPreviewMap = document.getElementById("btnPreviewMap");

  const chkFollow = document.getElementById("chkFollow");
  const chkRotate = document.getElementById("chkRotate");
  const chkFov = document.getElementById("chkFov");
  const chkBvh = document.getElementById("chkBvh");
  const rngScale = document.getElementById("rngScale");
  const valScale = document.getElementById("valScale");

  const chkPlayers = document.getElementById("chkPlayers");
  const chkTeammates = document.getElementById("chkTeammates");
  const chkHeldItems = document.getElementById("chkHeldItems");
  const chkHouses = document.getElementById("chkHouses");
  const chkWorkbenchLabels = document.getElementById("chkWorkbenchLabels");
  const chkWorkbenchContents = document.getElementById("chkWorkbenchContents");
  const chkPlantLevels = document.getElementById("chkPlantLevels");
  const houseRange = document.getElementById("houseRange");
  const houseFont = document.getElementById("houseFontSize");
  const houseRangeValue = document.getElementById("houseRangeValue");
  const houseFontValue = document.getElementById("houseFontValue");
  const houseMarkers = document.getElementById("houseMarkers");
  const workbenchMarkers = document.getElementById("workbenchMarkers");
  const workbenchCard = document.getElementById("workbenchCard");
  const workbenchCardTitle = document.getElementById("workbenchCardTitle");
  const workbenchCardBody = document.getElementById("workbenchCardBody");
  const houseDetails = document.getElementById("houseDetails");
  const houseDetailsBody = document.getElementById("houseDetailsBody");
  const chkNames = document.getElementById("chkNames");
  const chkVehicles = document.getElementById("chkVehicles");
  const chkBags = document.getElementById("chkBags");
  const chkLoot = document.getElementById("chkLoot");
  const chkCargo = document.getElementById("chkCargo");
  const selMinRarity = document.getElementById("selMinRarity");
  const selCargoRarity = document.getElementById("selCargoRarity");

  const playerListEl = document.getElementById("playerList");
  const playerCountBadge = document.getElementById("playerCountBadge");
  const hudLoc = document.getElementById("hudLoc");
  const hudPos = document.getElementById("hudPos");
  const hudZoom = document.getElementById("hudZoom");
  const hudRate = document.getElementById("hudRate");
  const roleStrip = document.getElementById("roleStrip");
  const rcPolDot = document.getElementById("rcPolDot");
  const rcCivDot = document.getElementById("rcCivDot");
  const rcCrmDot = document.getElementById("rcCrmDot");
  const rcPolVal = document.getElementById("rcPolVal");
  const rcCivVal = document.getElementById("rcCivVal");
  const extraRoleCounts = Array.from(document.querySelectorAll("[data-role-count]"), chip =>
    ({chip, label: chip.querySelector(".role-chip-val"), key: chip.dataset.roleCount}));
  const rcCrmVal = document.getElementById("rcCrmVal");
  const rcUnkChip = document.getElementById("rcUnkChip");
  const rcUnkVal = document.getElementById("rcUnkVal");

  // -------------------------------------------------------------------------
  // Exact 2-pass embedded sprite loader + offscreen tint cache
  // Matches Radar.cpp::DrawMapSprite / DrawMapSpriteRotated (128x128 PNG pairs)
  // -------------------------------------------------------------------------
  const SPRITE_SLOTS = [
    "player_arrow", "car", "police_car", "helicopter", "dropped_bag",
    "weapon", "armor", "valuable", "cash", "safe", "cargo", "medicine", "key", "generic"
  ];
  const rawSprites = {};
  const tintedCache = new Map();

  for (const slot of SPRITE_SLOTS) {
    const entry = { base: new Image(), fill: new Image(), baseOk: false, fillOk: false };
    entry.base.onload = () => { entry.baseOk = true; tintedCache.clear(); };
    entry.fill.onload = () => { entry.fillOk = true; tintedCache.clear(); };
    entry.base.src = radarUrl(`sprites/${slot}_base.png`);
    entry.fill.src = radarUrl(`sprites/${slot}_fill.png`);
    rawSprites[slot] = entry;
  }

  function getTintedSprite(slot, color) {
    const sp = rawSprites[slot];
    if (!sp || !sp.baseOk || !sp.fillOk) return null;
    const key = slot + "|" + color;
    let cached = tintedCache.get(key);
    if (cached) return cached;

    const sz = 64;
    const c = document.createElement("canvas");
    c.width = sz; c.height = sz;
    const g = c.getContext("2d");

    // Pass 1: charcoal outline silhouette (#1c1e24)
    const tmp = document.createElement("canvas");
    tmp.width = sz; tmp.height = sz;
    const tg = tmp.getContext("2d");
    tg.drawImage(sp.base, 0, 0, sz, sz);
    tg.globalCompositeOperation = "source-in";
    tg.fillStyle = "#1c1e24";
    tg.fillRect(0, 0, sz, sz);
    g.drawImage(tmp, 0, 0);

    // Pass 2: vibrant role/rarity tinted interior
    tg.globalCompositeOperation = "source-over";
    tg.clearRect(0, 0, sz, sz);
    tg.drawImage(sp.fill, 0, 0, sz, sz);
    tg.globalCompositeOperation = "source-in";
    tg.fillStyle = color;
    tg.fillRect(0, 0, sz, sz);
    g.drawImage(tmp, 0, 0);

    if (tintedCache.size > 256) tintedCache.clear();
    tintedCache.set(key, c);
    return c;
  }

  // -------------------------------------------------------------------------
  // State + Smooth 60fps Interpolation
  // -------------------------------------------------------------------------
  let state = {
    locationId: "",
    mapName: "",
    mapUrl: "",
    accent: "#8b5cf6",
    accentBright: "#a884ff",
    local: { valid: false, x: 0, y: 0, z: 0, yaw: 0 },
    inGameMap: { valid: false, fullscreenOpen: false, minimapCamSize: 0 },
    players: [],
    vehicles: [],
    doors: [],
    houses: [],
    loot: [],
    lootVer: 0,
    availableMaps: []
  };

  let defaultsApplied = false;
  let teammatesChanged = false;
  let houseDefaultsApplied = false;
  let selectedHouseId = null;
  let lastHouseDetails = null;
  const housePins = new Map();
  const workbenchPins = new Map();
  const workbenchUi = {hovered: null, focused: null, pinned: null, hideTimer: 0, rendered: null};
  const mapOccupancy = [];
  let trackMapOccupancy = false;
  const cashFormatter = new Intl.NumberFormat("en-US");
  const coarseWorkbenchPointer = matchMedia("(pointer: coarse)");
  let iconScale = 1.0;
  let previewingInMenu = false;
  let wasInMatch = false;

  const view = {
    zoom: 1.0,
    panX: 1095,
    panY: 637,
    isDragging: false,
    dragStartX: 0,
    dragStartY: 0,
    panStartX: 0,
    panStartY: 0,
    hasFitted: false
  };

  // Smooth entity interpolation map: key -> { x, z, yaw, tx, tz, tyaw }
  const interp = new Map();
  function lerpAngle(a, b, t) {
    let d = b - a;
    while (d > Math.PI) d -= Math.PI * 2;
    while (d < -Math.PI) d += Math.PI * 2;
    return a + d * t;
  }
  function updateTarget(key, x, z, yaw) {
    let e = interp.get(key);
    if (!e) {
      e = { x, z, yaw: yaw || 0, tx: x, tz: z, tyaw: yaw || 0 };
      interp.set(key, e);
    } else {
      const dx = x - e.tx, dz = z - e.tz;
      if (dx * dx + dz * dz > 2500) { // > 50m teleport snap
        e.x = x; e.z = z; e.yaw = yaw || 0;
      }
      e.tx = x; e.tz = z;
      if (yaw !== undefined) e.tyaw = yaw;
    }
    return e;
  }

  // Map image & BVH cache
  let currentMapUrl = "";
  let mapOptionsKey = null;
  let mapImage = new Image();
  let mapLoaded = false;
  let mapBgColor = "#101016";
  let bvhLines = [];
  let lastBvhFetch = 0;

  // Sample border pixels of the loaded map so the canvas extends seamlessly
  // with the exact ocean/sand/background color of whichever map is active.
  function detectMapEdgeColor(img) {
    try {
      const c = document.createElement("canvas");
      const s = 32;
      c.width = s; c.height = s;
      const g = c.getContext("2d", { willReadFrequently: true });
      g.drawImage(img, 0, 0, s, s);
      const d = g.getImageData(0, 0, s, s).data;
      const rs = [], gs = [], bs = [];
      for (let i = 0; i < s; i++) {
        const pts = [[i, 0], [i, s - 1], [0, i], [s - 1, i]];
        for (const [x, y] of pts) {
          const idx = (y * s + x) * 4;
          if (d[idx + 3] > 200) {
            rs.push(d[idx]); gs.push(d[idx + 1]); bs.push(d[idx + 2]);
          }
        }
      }
      if (rs.length > 0) {
        rs.sort((a, b) => a - b);
        gs.sort((a, b) => a - b);
        bs.sort((a, b) => a - b);
        const m = rs.length >> 1;
        return `rgb(${rs[m]}, ${gs[m]}, ${bs[m]})`;
      }
    } catch (_) {}
    return "#101016";
  }

  // Frame rate telemetry
  let msgCount = 0;
  let lastRateTick = performance.now();

  // Resize with HiDPI support
  let dpr = 1;
  function resize() {
    dpr = Math.min(window.devicePixelRatio || 1, 2);
    const rect = canvas.parentElement.getBoundingClientRect();
    canvas.width = Math.max(1, Math.floor(rect.width * dpr));
    canvas.height = Math.max(1, Math.floor(rect.height * dpr));
    if (!view.hasFitted && mapLoaded) fitMapToCanvas();
  }
  window.addEventListener("resize", resize);
  resize();

  function fitMapToCanvas() {
    if (!mapLoaded) return;
    const imgW = mapImage.naturalWidth;
    const imgH = mapImage.naturalHeight;
    const cw = canvas.width / dpr;
    const ch = canvas.height / dpr;
    const zx = (cw * 0.94) / imgW;
    const zy = (ch * 0.94) / imgH;
    view.zoom = Math.max(0.12, Math.min(zx, zy));
    view.panX = imgW * 0.5;
    view.panY = imgH * 0.5;
    view.hasFitted = true;
    hudZoom.textContent = view.zoom.toFixed(2) + "x";
  }

  // World (X, Z) -> Map Pixel (mx, my), strictly NORTH (+Z) UP!
  function worldToMapPixel(wx, wz) {
    const b = state.bounds;
    const w = (b.maxX - b.minX) || 1.0;
    const h = (b.maxZ - b.minZ) || 1.0;
    const imgW = mapImage.naturalWidth;
    const imgH = mapImage.naturalHeight;
    const nx = (wx - b.minX) / w;
    const nz = (b.maxZ - wz) / h;
    return { x: nx * imgW, y: nz * imgH };
  }
)raw_html" + R"raw_html(
  // -------------------------------------------------------------------------
  // UI Event Handlers
  // -------------------------------------------------------------------------
  btnDrawer.onclick = () => {
    const isCollapsed = drawer.classList.toggle("collapsed");
    btnDrawer.classList.toggle("accent", !isCollapsed);
    setTimeout(resize, 170);
  };

  btnCenter.onclick = () => {
    if (mapLoaded && state.local && state.local.valid) {
      const lp = worldToMapPixel(state.local.x, state.local.z);
      view.panX = lp.x;
      view.panY = lp.y;
      chkFollow.checked = true;
    }
  };

  btnReset.onclick = () => {
    chkRotate.checked = false;
    chkFollow.checked = false;
    fitMapToCanvas();
  };

  btnZoomIn.onclick = () => {
    view.zoom = Math.min(view.zoom * 1.25, 14.0);
    hudZoom.textContent = view.zoom.toFixed(2) + "x";
  };
  btnZoomOut.onclick = () => {
    view.zoom = Math.max(view.zoom * 0.8, 0.12);
    hudZoom.textContent = view.zoom.toFixed(2) + "x";
  };

  rngScale.oninput = () => {
    iconScale = parseFloat(rngScale.value) || 1.0;
    valScale.textContent = iconScale.toFixed(2).replace(/\.00$/, ".0") + "x";
  };

  function requestMap(name) {
    mapSelect.value = name;
    menuMapSelect.value = name;
    fetch(radarUrl("api/setmap?name=" + encodeURIComponent(name))).catch(() => {});
  }
  mapSelect.onchange = () => requestMap(mapSelect.value);
  menuMapSelect.onchange = () => requestMap(menuMapSelect.value);
  btnPreviewMap.onclick = () => {
    previewingInMenu = true;
    menuOverlay.classList.add("hidden");
    fitMapToCanvas();
  };

  // Keyboard shortcuts
  window.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && !workbenchCard.hidden) {
      dismissWorkbenchCard(true);
      return;
    }
    if (e.key === "Escape" && !houseDetails.hidden) {
      closeSelectedHouse();
      return;
    }
    if (e.target?.closest?.("input, select, button, .map-details-card")) return;
    if (e.key === "f" || e.key === "F") chkFollow.checked = !chkFollow.checked;
    else if (e.key === "r" || e.key === "R") chkRotate.checked = !chkRotate.checked;
    else if (e.key === " ") { e.preventDefault(); btnCenter.onclick(); }
    else if (e.key === "+" || e.key === "=") btnZoomIn.onclick();
    else if (e.key === "-") btnZoomOut.onclick();
  });

  // Mouse Pan & Zoom
  canvas.addEventListener("wheel", (e) => {
    e.preventDefault();
    const rect = canvas.getBoundingClientRect();
    const factor = e.deltaY < 0 ? 1.15 : 0.87;
    const newZoom = Math.min(Math.max(view.zoom * factor, 0.12), 10.0);
    const mx = (e.clientX - rect.left) - rect.width * 0.5;
    const my = (e.clientY - rect.top) - rect.height * 0.5;
    if (!chkFollow.checked) {
      view.panX -= mx / view.zoom - mx / newZoom;
      view.panY -= my / view.zoom - my / newZoom;
    }
    view.zoom = newZoom;
    hudZoom.textContent = view.zoom.toFixed(2) + "x";
  }, { passive: false });

  canvas.addEventListener("mousedown", (e) => {
    if (e.button === 0 || e.button === 1) {
      view.isDragging = true;
      view.dragStartX = e.clientX;
      view.dragStartY = e.clientY;
      view.panStartX = view.panX;
      view.panStartY = view.panY;
    }
  });
  window.addEventListener("mousemove", (e) => {
    if (!view.isDragging) return;
    const dx = (e.clientX - view.dragStartX) / view.zoom;
    const dy = (e.clientY - view.dragStartY) / view.zoom;
    view.panX = view.panStartX - dx;
    view.panY = view.panStartY - dy;
    chkFollow.checked = false;
  });
  window.addEventListener("mouseup", () => { view.isDragging = false; });

  // Touch Pan / Pinch
  let touchDist = 0, touchZoom = 1.0;
  canvas.addEventListener("touchstart", (e) => {
    if (e.touches.length === 1) {
      view.isDragging = true;
      view.dragStartX = e.touches[0].clientX;
      view.dragStartY = e.touches[0].clientY;
      view.panStartX = view.panX;
      view.panStartY = view.panY;
    } else if (e.touches.length === 2) {
      view.isDragging = false;
      touchDist = Math.hypot(
        e.touches[0].clientX - e.touches[1].clientX,
        e.touches[0].clientY - e.touches[1].clientY
      );
      touchZoom = view.zoom;
    }
  }, { passive: true });
  canvas.addEventListener("touchmove", (e) => {
    if (e.touches.length === 1 && view.isDragging) {
      const dx = (e.touches[0].clientX - view.dragStartX) / view.zoom;
      const dy = (e.touches[0].clientY - view.dragStartY) / view.zoom;
      view.panX = view.panStartX - dx;
      view.panY = view.panStartY - dy;
      chkFollow.checked = false;
    } else if (e.touches.length === 2 && touchDist > 0) {
      const dist = Math.hypot(
        e.touches[0].clientX - e.touches[1].clientX,
        e.touches[0].clientY - e.touches[1].clientY
      );
      view.zoom = Math.min(Math.max(touchZoom * (dist / touchDist), 0.12), 10.0);
      hudZoom.textContent = view.zoom.toFixed(2) + "x";
    }
  }, { passive: true });
  canvas.addEventListener("touchend", () => { view.isDragging = false; touchDist = 0; });

  // -------------------------------------------------------------------------
  // High-Speed SSE Stream (/api/stream) with /api/state Fallback
  // -------------------------------------------------------------------------
  let lastPlayerListRender = 0;
  let lastDoorFrameAt = 0;

  function applyStatePayload(data) {
    msgCount++;
    const now = performance.now();
    if (now - lastRateTick >= 1000) {
      hudRate.textContent = Math.round((msgCount * 1000) / (now - lastRateTick)) + " Hz";
      msgCount = 0;
      lastRateTick = now;
    }

    // Preserve cached loot if delta frame omitted it
    const prevLoot = state.loot;
    const newHouseSession = state.locationId !== data.locationId || state.houseInfo?.session !== data.houseInfo?.session;
    const newHouseContext = state.mapName !== data.mapName || newHouseSession;
    const prevHouses = state.houses;
    state = data;
    lastDoorFrameAt = now;
    if (!data.loot) state.loot = prevLoot;
    if (!data.houses) state.houses = newHouseSession ? [] : prevHouses;
    if (newHouseContext) {
      selectedHouseId = null;
      houseMarkers.hidden = true;
      clearWorkbenchMarkers();
    }

    // Sync menu accent color live
    if (data.accent) {
      document.documentElement.style.setProperty("--accent", data.accent);
      if (data.accentBright)
        document.documentElement.style.setProperty("--accent-bright", data.accentBright);
    }

    // Update live role counter strip
    if (data.roleCounters && data.roleCounters.enabled === false) {
      roleStrip.classList.add("hidden");
    } else {
      roleStrip.classList.remove("hidden");
      if (data.roleCounters) {
        if (data.roleCounters.policeColor) rcPolDot.style.background = data.roleCounters.policeColor;
        if (data.roleCounters.civilianColor) rcCivDot.style.background = data.roleCounters.civilianColor;
        if (data.roleCounters.criminalColor) rcCrmDot.style.background = data.roleCounters.criminalColor;
      }
      if (data.roleCounts) {
        rcPolVal.textContent = String(data.roleCounts.police || 0);
        rcCivVal.textContent = String(data.roleCounts.civilian || 0);
        rcCrmVal.textContent = String(data.roleCounts.criminal || 0);
        for (const {chip, label, key} of extraRoleCounts) {
          const count = data.roleCounts[key] || 0;
          label.textContent = String(count);
          chip.classList.toggle("hidden", count === 0);
        }
        const unk = data.roleCounts.unknown || 0;
        if (unk > 0) {
          rcUnkVal.textContent = String(unk);
          rcUnkChip.classList.remove("hidden");
        } else {
          rcUnkChip.classList.add("hidden");
        }
      }
    }

    // Apply HK Menu In-Game Map defaults once on first connect
    if (!defaultsApplied && data.defaults) {
      defaultsApplied = true;
      const d = data.defaults;
      chkPlayers.checked = !!d.players;
      if (!teammatesChanged) chkTeammates.checked = d.teammates !== false;
      chkVehicles.checked = !!d.vehicles;
      chkNames.checked = d.names !== undefined ? !!d.names : true;
      chkBags.checked = !!d.bags;
      chkLoot.checked = !!d.valuables;
      chkCargo.checked = !!d.cargo;
      if (d.minRarity !== undefined) selMinRarity.value = String(d.minRarity);
      if (d.cargoMinRarity !== undefined) selCargoRarity.value = String(d.cargoMinRarity);
      if (d.scale !== undefined) {
        iconScale = Math.max(0.5, Math.min(2.0, d.scale));
        rngScale.value = String(iconScale);
        valScale.textContent = iconScale.toFixed(2).replace(/\.00$/, ".0") + "x";
      }
    }

    if (!houseDefaultsApplied && data.houseInfo) {
      houseDefaultsApplied = true;
      const defaults = data.houseInfo;
      chkHouses.checked = defaults.enabled;
      chkWorkbenchLabels.checked = defaults.detailedLabels;
      chkWorkbenchContents.checked = defaults.contents;
      chkPlantLevels.checked = !!defaults.plantLevels;
      houseRange.value = defaults.range;
      houseFont.value = defaults.fontSize;
      updateHouseControls();
    }
    renderSelectedHouse();
    refreshWorkbenchDemand();

    // Keep the image and its incoming bounds together across async loads.
    const mapUrl = data.mapUrl || "";
    if (mapUrl !== currentMapUrl) {
      currentMapUrl = mapUrl;
      mapLoaded = false;
      view.hasFitted = false;
      interp.clear();
      const image = new Image();
      mapImage = image;
      image.onload = () => {
        if (image !== mapImage) return;
        mapLoaded = true;
        mapBgColor = detectMapEdgeColor(image);
        fitMapToCanvas();
      };
      if (mapUrl) image.src = radarUrl(mapUrl);
    }

    // Update interpolation targets
    if (data.local && data.local.valid) {
      updateTarget("local", data.local.x, data.local.z, data.local.yaw || 0);
    }
    if (data.players) {
      for (const p of data.players) {
        if (!p.isLocal) updateTarget("p:" + p.id, p.x, p.z, p.yaw || 0);
      }
    }
    if (data.vehicles) {
      for (const v of data.vehicles) {
        updateTarget("v:" + v.id, v.x, v.z, 0);
      }
    }

    // Status & HUD + In-Menu screen detection
    const inMatch = !!(data.local && data.local.valid);
    if (inMatch) {
      wasInMatch = true;
      previewingInMenu = false;
      menuOverlay.classList.add("hidden");
      statusPill.className = "status-pill online";
      statusText.textContent = "LIVE";
      hudLoc.textContent = data.locationId || "In Battle";
      hudPos.textContent = `${Math.round(data.local.x)}, ${Math.round(data.local.z)}`;
    } else {
      if (wasInMatch) {
        wasInMatch = false;
        previewingInMenu = false;
        interp.clear();
      }
      statusPill.className = "status-pill waiting";
      statusText.textContent = "IN MENU";
      hudLoc.textContent = data.locationId || "Menu";
      hudPos.textContent = "-";
      menuTitle.textContent = "In Menu";
      menuSub.textContent = "Waiting for a battle to start. The map will switch and lock onto your position automatically on spawn.";
      menuConn.textContent = "Connected";
      menuLoc.textContent = data.locationId || "Lobby";
      if (!previewingInMenu) menuOverlay.classList.remove("hidden");
    }

    // Map selector sync (topbar + menu card)
    const files = data.availableMaps || [];
    const optionsKey = files.join("\n");
    if (optionsKey !== mapOptionsKey) {
      mapOptionsKey = optionsKey;
      for (const select of [mapSelect, menuMapSelect]) {
        select.replaceChildren(new Option("Auto", ""));
        for (const file of files) {
          const label = file.replace(/\.[^.]+$/, "").replace(/_map$/i, " (BVH)").replace(/_/g, " ").toUpperCase();
          select.add(new Option(label, file));
        }
      }
    }
    const active = files.indexOf(data.mapName);
    const autoLabel = data.autoMap && active >= 0 ? "Auto · " + mapSelect.options[active + 1].textContent : "Auto";
    const selection = data.autoMap || active < 0 ? "" : data.mapName;
    for (const select of [mapSelect, menuMapSelect]) {
      if (select.options[0].textContent !== autoLabel) select.options[0].textContent = autoLabel;
      if (select.value !== selection) select.value = selection;
    }

    // Update live player list at 4 Hz (keeps DOM fast)
    if (now - lastPlayerListRender > 250) {
      lastPlayerListRender = now;
      renderPlayerList(data.players || []);
    }
  }

  function renderPlayerList(players) {
    const others = players.filter(showOtherPlayer).sort((a, b) => (a.distance || 0) - (b.distance || 0));
    playerCountBadge.textContent = String(others.length);
    const frag = document.createDocumentFragment();
    for (const p of others) {
      const row = document.createElement("div");
      row.className = "player-item";
      row.onclick = () => {
        if (!mapLoaded) return;
        chkFollow.checked = false;
        const pt = worldToMapPixel(p.x, p.z);
        view.panX = pt.x;
        view.panY = pt.y;
        if (view.zoom < 1.8) {
          view.zoom = 2.0;
          hudZoom.textContent = view.zoom.toFixed(2) + "x";
        }
      };
      const left = document.createElement("div");
      left.className = "player-left";
      const dot = document.createElement("span");
      dot.className = "role-dot";
      dot.style.background = p.color || "#ff4444";
      const nm = document.createElement("span");
      nm.className = "player-name";
      nm.textContent = p.name || "Player";
      const details = document.createElement("div");
      details.className = "player-details";
      details.appendChild(nm);
      const role = document.createElement("span");
      role.className = "player-held-item";
      role.textContent = p.roleLabel || "Unknown";
      details.appendChild(role);
      if (chkHeldItems.checked && p.heldItem) {
        const item = document.createElement("span");
        item.className = "player-held-item";
        item.textContent = p.heldItem;
        item.title = p.heldItem;
        details.appendChild(item);
      }
      left.appendChild(dot);
      left.appendChild(details);

      const meta = document.createElement("span");
      meta.className = "player-meta";
      meta.textContent = (p.inVehicle ? "VEH · " : "") + Math.round(p.distance || 0) + "m";

      row.appendChild(left);
      row.appendChild(meta);
      frag.appendChild(row);
    }
    playerListEl.innerHTML = "";
    playerListEl.appendChild(frag);
  }

  function showOtherPlayer(p) {
    return !p.isLocal && (chkTeammates.checked || !p.isTeammate);
  }

  chkTeammates.addEventListener("change", () => {
    teammatesChanged = true;
    renderPlayerList(state.players || []);
  });
  chkHeldItems.addEventListener("change", () => renderPlayerList(state.players || []));

  function effectiveHouseRange() {
    if (!chkHouses.checked || !state.local?.valid) return 0;
    const global = state.houseInfo?.globalRange || 0;
    return global > 0 ? Math.min(Number(houseRange.value), global) : Number(houseRange.value);
  }

  function distanceFromLocal(position) {
    const {x, y, z} = state.local;
    if (![x, y, z, ...position].every(Number.isFinite)) return Infinity;
    return Math.hypot(position[0] - x, position[1] - y, position[2] - z);
  }

)raw_html" + R"raw_html(
  function houseClock() {
    return (state.houseInfo?.nowMs || 0) + Math.min(2000, Math.max(0, performance.now() - lastDoorFrameAt));
  }

  function houseDuration(deadline, now) {
    if (!(deadline > now)) return "";
    const seconds = Math.ceil((deadline - now) / 1000);
    const minutes = Math.floor(seconds / 60);
    if (minutes >= 60) return Math.floor(minutes / 60) + "h " + minutes % 60 + "m";
    if (minutes) return minutes + "m " + seconds % 60 + "s";
    return seconds + "s";
  }

  function contentsLines(source) {
    const cargo = source.cargo || [];
    if (!source.contentsAvailable)
      return [...cargo, cargo.length ? "Some contents unavailable" : "Contents unavailable"];
    return cargo.length ? cargo : ["Empty"];
  }

  function setHouseLine(row, line) {
    if (typeof line === "string") {
      row.textContent = line;
    } else {
      row.textContent = line?.text ?? "";
      if (line?.color) row.style.color = line.color;
    }
  }

  function moneyTableClock() {
    return (state.houseInfo?.nowMs || 0) + Math.max(0, performance.now() - lastDoorFrameAt);
  }

  function moneyTableStatus(bench, now = moneyTableClock()) {
    if (!bench.statusValidUntilMs || now >= bench.statusValidUntilMs) return "ETA unavailable";
    const duration = houseDuration(bench.readyAtMs, now);
    return duration ? "ETA " + duration : (bench.status || "ETA unavailable");
  }

  function workbenchLines(bench, now) {
    const lines = [bench.name];
    if (bench.isMoneyTable) {
      lines.push(moneyTableStatus(bench));
      lines.push(bench.amounts, bench.counters);
      return lines;
    }
    const duration = houseDuration(bench.readyAtMs, bench.timerObservedAtMs || now);
    if (duration) lines.push("Next output in " + duration);
    if (bench.processingCount > 0) lines.push(bench.processingCount + " in progress");
    if (bench.outputsLeft > 0) lines.push(bench.outputsLeft + " outputs remaining");
    if (chkPlantLevels.checked && bench.plantsWithLevels?.length)
      lines.push(...bench.plantsWithLevels);
    else if (chkWorkbenchContents.checked)
      lines.push(...(bench.plants || []));
    if (chkWorkbenchContents.checked) {
      if (bench.cargo?.length || !bench.contentsAvailable || !bench.processingCount)
        lines.push(...contentsLines(bench));
    }
    return lines;
  }

  function houseAge(house, now) {
    const seconds = Math.max(0, Math.floor((now - house.observedAtMs) / 1000));
    const age = seconds < 60 ? seconds + "s" : seconds < 3600 ? Math.floor(seconds / 60) + "m" : Math.floor(seconds / 3600) + "h";
    return "Last seen " + age + " ago";
  }

  function renderSelectedHouse() {
    const range = effectiveHouseRange();
    const house = range && selectedHouseId !== null ? state.houses.find(h => h.id === selectedHouseId) : null;
    const distance = house ? distanceFromLocal(house.position) : Infinity;
    if (!house) {
      selectedHouseId = null;
      if (lastHouseDetails) houseDetailsBody.replaceChildren();
      lastHouseDetails = null;
      houseDetails.hidden = true;
      return;
    }

    const metres = Number.isFinite(distance) ? " [" + Math.floor(distance) + "m]" : "";
    const contents = chkWorkbenchContents.checked;
    const plantLevels = chkPlantLevels.checked;
    const now = houseClock();
    const money = house.buildings.find(b => b.moneyTable)?.moneyTable;
    const moneyStatus = money ? moneyTableStatus(money) : "";
    const hasWorkbenchTimer = house.buildings.some(b => b.workbenches.some(w => w.readyAtMs));
    const timerSecond = house.lastSeen || hasWorkbenchTimer ? Math.floor(now / 1000) : 0;
    houseDetailsBody.style.fontSize = houseFont.value + "px";
    if (lastHouseDetails?.house === house && lastHouseDetails.metres === metres &&
        lastHouseDetails.contents === contents && lastHouseDetails.plantLevels === plantLevels &&
        lastHouseDetails.timerSecond === timerSecond && lastHouseDetails.moneyStatus === moneyStatus) return;
    const scrollTop = lastHouseDetails?.house.id === house.id ? houseDetailsBody.scrollTop : 0;
    lastHouseDetails = {house, metres, contents, plantLevels, timerSecond, moneyStatus};
    const details = document.createDocumentFragment();
    function line(text, className) {
      const row = document.createElement("div");
      setHouseLine(row, text);
      if (className) row.className = className;
      details.appendChild(row);
    }
    line("Slot " + house.slot + " | " + house.owner + metres, "house-detail-title");
    if (house.lastSeen) line(houseAge(house, now), "house-warning");
    line("Defence", "house-section-title");
    line(house.raided ? "Raided" : "Not raided", house.raided ? "house-danger" : "");
    if (house.raidLocked) line("Raid locked", "house-danger");
    line("Doors: " + house.doorsOpen + "/" + house.doorCount + " open");
    if (house.buildings.length) line("Buildings", "house-section-title");
    for (const building of house.buildings) {
      line(building.line, "house-detail-indent" +
        (building.raided ? " house-danger" : ""));
      for (const status of building.garage || []) line(status, "house-detail-indent");
      const benches = building.moneyTable ? [building.moneyTable, ...building.workbenches] : building.workbenches;
      for (const bench of benches) {
        const lines = workbenchLines(bench, now);
        line(lines[0], "house-detail-indent");
        for (const item of lines.slice(1)) line(item, "house-detail-cargo");
      }
      if (contents && building.workbenchesUnavailable)
        line(building.workbenches.length ? "Some contents unavailable" : "Contents unavailable", "house-warning");
      else if (contents && building.isWorkbenchRoom && !building.workbenches.length)
        line("No workbenches found", "house-detail-cargo");
      if (building.furnitureSummary) line(building.furnitureSummary, "house-detail-indent");
      for (const slot of building.furniture || []) {
        line(slot.line, "house-detail-indent");
        if (contents && slot.showCargo)
          for (const item of contentsLines(slot)) line(item, "house-detail-cargo");
      }
      if (building.furnitureUnavailable) line("Some furniture slots unavailable", "house-warning");
    }
    if (!house.workbenchesScanned)
      line("Loading house details…", "house-detail-cargo");
    else if (house.workbenchesUnavailable)
      line("Some workbench details unavailable", "house-warning");
    houseDetailsBody.replaceChildren(details);
    houseDetails.hidden = false;
    houseDetailsBody.scrollTop = scrollTop;
  }

  function selectHouse(id) {
    selectedHouseId = id;
    if (id !== null) dismissWorkbenchCard();
    renderSelectedHouse();
    refreshWorkbenchDemand();
  }

  function closeSelectedHouse() {
    if (houseDetails.contains(document.activeElement))
      housePins.get(selectedHouseId)?.focus({preventScroll: true});
    selectHouse(null);
  }

  document.getElementById("closeHouseDetails").onclick = closeSelectedHouse;
  function updateHouseControls() {
    houseRangeValue.textContent = houseRange.value + " m";
    houseFontValue.textContent = houseFont.value + " px";
    renderSelectedHouse();
  }
  houseRange.addEventListener("input", updateHouseControls);
  houseFont.addEventListener("input", updateHouseControls);
  houseRange.addEventListener("change", refreshWorkbenchDemand);
  chkHouses.addEventListener("change", () => {
    updateHouseControls();
    refreshWorkbenchDemand();
  });
  chkWorkbenchLabels.addEventListener("change", refreshWorkbenchDemand);
  chkWorkbenchContents.addEventListener("change", renderSelectedHouse);
  chkPlantLevels.addEventListener("change", renderSelectedHouse);

  async function fetchBvhLines() {
    const now = Date.now();
    if (now - lastBvhFetch < 3000) return;
    lastBvhFetch = now;
    try {
      const res = await fetch(radarUrl("api/bvh"));
      if (res.ok) bvhLines = await res.json();
    } catch (_) {}
  }

  let sse = null;
  let pollTimer = 0;
  let reconnectTimer = 0;
  let workbenchDemand = 0;
  function streamRoute(route) {
    return radarUrl(route + (workbenchDemand ? "?workbenchRange=" + workbenchDemand : ""));
  }
  function refreshWorkbenchDemand() {
    const needWorkbenches = chkWorkbenchLabels.checked || selectedHouseId !== null;
    const next = needWorkbenches && effectiveHouseRange() ? Number(houseRange.value) : 0;
    if (next === workbenchDemand) return;
    workbenchDemand = next;
    if (sse || reconnectTimer) {
      if (sse) sse.close();
      sse = null;
      clearTimeout(reconnectTimer);
      reconnectTimer = setTimeout(connectStream, 80);
    }
  }
  function pollState() {
    if (pollTimer) return;
    let pending = false;
    pollTimer = setInterval(async () => {
      if (pending) return;
      pending = true;
      try {
        const r = await fetch(streamRoute("api/state"));
        if (r.ok) applyStatePayload(await r.json());
      } catch (_) {
        statusPill.className = "status-pill";
        statusText.textContent = "OFFLINE";
      } finally {
        pending = false;
      }
    }, 33);
  }
  function connectStream() {
    reconnectTimer = 0;
    if (sse) { try { sse.close(); } catch (_) {} sse = null; }
    try {
      const stream = new EventSource(streamRoute("api/stream"));
      sse = stream;
      stream.onmessage = (ev) => {
        if (sse !== stream) return;
        try { applyStatePayload(JSON.parse(ev.data)); } catch (_) {}
      };
      stream.onerror = () => {
        if (sse !== stream) return;
        statusPill.className = "status-pill waiting";
        statusText.textContent = "RECONNECTING";
        if (stream.readyState === EventSource.CLOSED) {
          sse = null;
          pollState();
        }
      };
    } catch (_) {
      pollState();
    }
  }
  connectStream();
)raw_html" + R"raw_html(
  // -------------------------------------------------------------------------
  // Crisp Name Pill Helper (matches Radar.cpp::DrawInGameMapOverlay)
  // -------------------------------------------------------------------------
  function drawNamePill(x, y, text, color, fontPx, bounds = null, accent = null) {
    ctx.font = `700 ${fontPx}px "Maven Pro", "Segoe UI", sans-serif`;
    const w = ctx.measureText(text).width;
    const padX = 5, padY = 2.5;
    const bx = x - w * 0.5 - padX;
    const by = y - fontPx - padY * 2;
    const bw = w + padX * 2;
    const bh = fontPx + padY * 2;
    if (trackMapOccupancy || bounds) {
      const box = {left: bx, top: by, right: bx + bw, bottom: by + bh};
      if (bounds && (box.left < 0 || box.right > bounds.width || box.top < 0 ||
          box.bottom > bounds.height || mapOccupancy.some(other => overlaps(box, other)))) return false;
      mapOccupancy.push(box);
    }

    ctx.fillStyle = "rgba(22, 24, 30, 0.88)";
    ctx.beginPath();
    ctx.roundRect(bx, by, bw, bh, 4);
    ctx.fill();

    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillStyle = "#000";
    const centerY = by + bh * 0.5;
    ctx.fillText(text, x + 0.8, centerY + 0.8);
    ctx.fillStyle = color;
    const accentStart = accent ? text.lastIndexOf(accent.text) : -1;
    if (accentStart < 0) {
      ctx.fillText(text, x, centerY);
      return true;
    }

    const accentEnd = accentStart + accent.text.length;
    const prefix = text.slice(0, accentStart);
    const left = x - w * 0.5;
    ctx.textAlign = "left";
    ctx.fillText(prefix, left, centerY);
    ctx.fillStyle = accent.color;
    ctx.fillText(accent.text, left + ctx.measureText(prefix).width, centerY);
    ctx.fillStyle = color;
    ctx.fillText(text.slice(accentEnd), left + ctx.measureText(text.slice(0, accentEnd)).width, centerY);
    ctx.textAlign = "center";
    return true;
  }

  function drawSpriteIcon(slot, x, y, halfPx, color, angleRad) {
    if (trackMapOccupancy)
      mapOccupancy.push(markerBounds(x, y, halfPx));
    const img = getTintedSprite(slot, color);
    if (img) {
      if (angleRad) {
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(angleRad);
        ctx.drawImage(img, -halfPx, -halfPx, halfPx * 2, halfPx * 2);
        ctx.restore();
      } else {
        ctx.drawImage(img, x - halfPx, y - halfPx, halfPx * 2, halfPx * 2);
      }
      return true;
    }
    // Lightweight fallback while PNGs decode on first frame
    ctx.fillStyle = color;
    ctx.strokeStyle = "#1c1e24";
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    ctx.arc(x, y, halfPx * 0.55, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    return false;
  }

)raw_html" + R"raw_html(
  function markerBounds(x, y, radius) {
    return {left: x - radius, top: y - radius, right: x + radius, bottom: y + radius};
  }

  function overlaps(a, b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
  }

  function workbenchGroupLabel(group) {
    const {benches} = group;
    const name = benches[0].name;
    if (benches.length === 1) return name;
    return benches.every(bench => bench.name === name) ? name + " ×" + benches.length : benches.length + " workbenches";
  }

  function placeWorkbenchGroups(points, houses, width, height, radius) {
    const groups = [];
    if (width < radius * 2 || height < radius * 2) return groups;
    const spacing = radius * 2 + 3;
    const offsets = [[0, 0], [0, 1], [1, 0], [-1, 0], [0, -1], [1, 1], [-1, 1], [1, -1], [-1, -1]];
    for (const {point, bench, key} of points) {
      let anchor;
      // Leave the house pin's hit area clear, moving the circle only when necessary.
      for (const distance of [spacing, spacing * 2]) {
        for (const [dx, dy] of offsets) {
          const x = Math.round(Math.max(radius, Math.min(width - radius, point.x + dx * distance)));
          const y = Math.round(Math.max(radius, Math.min(height - radius, point.y + dy * distance)));
          const box = markerBounds(x, y, radius + 1);
          if (!houses.some(house => overlaps(box, house))) {
            anchor = {x, y, box};
            break;
          }
        }
        if (anchor) break;
      }
      const group = anchor ? groups.find(candidate => overlaps(candidate.box, anchor.box)) : groups[0];
      if (group) {
        group.benches.push(bench);
        group.keys.push(key);
      } else if (anchor) {
        groups.push({...anchor, benches: [bench], keys: [key]});
      }
    }
    return groups;
  }

  function hideWorkbenchPreview() {
    clearTimeout(workbenchUi.hideTimer);
    workbenchUi.hideTimer = setTimeout(() => {
      workbenchUi.hovered = null;
      updateWorkbenchCard();
    }, 180);
  }

  function dismissWorkbenchCard(restoreFocus = false) {
    if (restoreFocus && workbenchCard.contains(document.activeElement)) {
      const key = workbenchUi.pinned ?? workbenchUi.focused ?? workbenchUi.hovered;
      workbenchPins.get(key)?.button.focus({preventScroll: true});
    }
    clearTimeout(workbenchUi.hideTimer);
    workbenchUi.hovered = workbenchUi.focused = workbenchUi.pinned = null;
    updateWorkbenchCard();
  }

  function clearWorkbenchMarkers() {
    if (!workbenchPins.size) return;
    workbenchMarkers.replaceChildren();
    workbenchPins.clear();
    dismissWorkbenchCard();
  }

  document.getElementById("closeWorkbenchCard").onclick = () => dismissWorkbenchCard(true);
  document.addEventListener("pointerdown", (e) => {
    if (!workbenchCard.hidden && !e.target.closest?.("#workbenchCard, .workbench-pin"))
      dismissWorkbenchCard();
  });
  workbenchCard.addEventListener("pointerenter", () => clearTimeout(workbenchUi.hideTimer));
  workbenchCard.addEventListener("pointerleave", hideWorkbenchPreview);
  workbenchCard.addEventListener("focusout", (e) => {
    if (!workbenchCard.contains(e.relatedTarget)) {
      workbenchUi.focused = null;
      updateWorkbenchCard();
    }
  });

  function createWorkbenchPin(key) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "workbench-pin";
    button.setAttribute("aria-controls", "workbenchCard");
    const dot = document.createElement("span");
    dot.className = "workbench-dot";
    dot.setAttribute("aria-hidden", "true");
    button.appendChild(dot);
    button.onpointerenter = (e) => {
      if (e.pointerType === "touch") return;
      clearTimeout(workbenchUi.hideTimer);
      workbenchUi.hovered = key;
      updateWorkbenchCard();
    };
    button.onpointerleave = hideWorkbenchPreview;
    button.onfocus = () => {
      workbenchUi.focused = key;
      updateWorkbenchCard();
    };
    button.onblur = (e) => {
      if (workbenchUi.focused === key && !workbenchCard.contains(e.relatedTarget)) {
        workbenchUi.focused = null;
        updateWorkbenchCard();
      }
    };
    button.onclick = () => {
      if (workbenchUi.pinned === key) {
        dismissWorkbenchCard();
      } else {
        if (selectedHouseId !== null) selectHouse(null);
        workbenchUi.pinned = key;
        updateWorkbenchCard();
      }
    };
    workbenchMarkers.appendChild(button);
    return {button, dot};
  }

  function updateWorkbenchCard() {
    const key = selectedHouseId === null ?
      workbenchUi.pinned ?? workbenchUi.focused ?? workbenchUi.hovered : null;
    const pin = workbenchPins.get(key);
    const previous = workbenchUi.active;
    if (previous !== key) {
      workbenchPins.get(previous)?.button.setAttribute("aria-expanded", "false");
      pin?.button.setAttribute("aria-expanded", "true");
      workbenchUi.active = key;
    }
    if (!pin) {
      workbenchCard.hidden = true;
      workbenchUi.rendered = null;
      return;
    }

    const {width, height, radius} = workbenchUi.layout;
    const {x, y, benches} = pin.group;
    const contents = chkWorkbenchContents.checked;
    const plantLevels = chkPlantLevels.checked;
    const font = Number(houseFont.value);
    const margin = 8;
    const prior = workbenchUi.rendered;
    const now = houseClock();
    const timerSecond = benches.some(bench => bench.readyAtMs) ? Math.floor(now / 1000) : 0;
    if (!prior || prior.key !== key || prior.source !== state.houses || prior.contents !== contents ||
        prior.plantLevels !== plantLevels ||
        prior.font !== font || prior.width !== width || prior.height !== height || prior.timerSecond !== timerSecond) {
      const scrollTop = prior?.key === key ? workbenchCardBody.scrollTop : 0;
      workbenchCardTitle.textContent = workbenchGroupLabel(pin.group);
      workbenchCardBody.style.fontSize = font + "px";
      workbenchCard.style.maxWidth = Math.max(1, width - margin * 2) + "px";
      workbenchCard.style.maxHeight = Math.max(1, Math.min(340, height - margin * 2)) + "px";
      const details = document.createDocumentFragment();
      benches.forEach((bench, index) => {
        const section = document.createElement("section");
        const name = document.createElement("div");
        name.className = "workbench-card-name";
        name.textContent = benches.length > 1 ? (index + 1) + ". " + bench.name : bench.name;
        section.appendChild(name);
        for (const item of workbenchLines(bench, now).slice(1)) {
          const row = document.createElement("div");
          row.className = "workbench-card-cargo";
          setHouseLine(row, item);
          section.appendChild(row);
        }
        details.appendChild(section);
      });
      workbenchCardBody.replaceChildren(details);
      workbenchCard.hidden = false;
      workbenchCardBody.scrollTop = scrollTop;
      workbenchUi.rendered = {key, source: state.houses, contents, plantLevels, font, width, height, timerSecond,
        cardWidth: workbenchCard.offsetWidth, cardHeight: workbenchCard.offsetHeight};
    }

    const {cardWidth, cardHeight} = workbenchUi.rendered;
    const gap = radius + 7;
    const left = x - gap - cardWidth;
    const right = x + gap;
    let cardX = x - cardWidth / 2;
    let cardY = y - cardHeight / 2;
    if (right + cardWidth + margin <= width) cardX = right;
    else if (left >= margin) cardX = left;
    else cardY = y + gap + cardHeight + margin <= height ? y + gap : y - gap - cardHeight;
    cardX = Math.max(margin, Math.min(width - margin - cardWidth, cardX));
    cardY = Math.max(margin, Math.min(height - margin - cardHeight, cardY));
    workbenchCard.style.transform = "translate(" + Math.round(cardX) + "px, " + Math.round(cardY) + "px)";
  }

  function drawWorkbenchMarkers(points, houses, width, height) {
    const radius = coarseWorkbenchPointer.matches ? 20 : 16;
    workbenchUi.layout = {width, height, radius};
    const groups = placeWorkbenchGroups(points, houses, width, height, radius);
    const visible = new Set();
    for (const group of groups) mapOccupancy.push(group.box);
    const bounds = {width, height};
    const fontPx = Number(houseFont.value);
    for (const group of groups) {
      const key = group.keys.slice().sort().join("|");
      visible.add(key);
      let pin = workbenchPins.get(key);
      if (!pin) {
        pin = createWorkbenchPin(key);
        workbenchPins.set(key, pin);
      }
      pin.group = group;
      const label = workbenchGroupLabel(group);
      if (pin.button.getAttribute("aria-label") !== label) pin.button.setAttribute("aria-label", label);
      if (!pin.button.hasAttribute("aria-expanded")) pin.button.setAttribute("aria-expanded", "false");
      pin.button.style.width = pin.button.style.height = radius * 2 + "px";
      pin.button.style.transform = "translate(" + group.x + "px, " + group.y + "px)";
      const count = group.benches.length > 1 ? String(group.benches.length) : "";
      if (pin.dot.textContent !== count) pin.dot.textContent = count;
      const money = group.benches.length === 1 && group.benches[0].isMoneyTable ? group.benches[0] : null;
      const pill = money ? label + " · " + moneyTableStatus(money) : label;
      drawNamePill(group.x, group.y - radius - 3, pill, money ? "#ffdb82" : "#afdfff", fontPx, bounds);
    }
    for (const [key, pin] of workbenchPins) {
      if (visible.has(key)) continue;
      if (workbenchUi.hovered === key) workbenchUi.hovered = null;
      if (workbenchUi.focused === key) workbenchUi.focused = null;
      if (workbenchUi.pinned === key) workbenchUi.pinned = null;
      pin.button.remove();
      workbenchPins.delete(key);
    }
    updateWorkbenchCard();
  }

)raw_html" + R"raw_html(
  function drawHouses(project, width, height) {
    const range = effectiveHouseRange();
    houseMarkers.hidden = !range;
    if (!range) {
      clearWorkbenchMarkers();
      return;
    }
    const visible = new Set();
    const workbenchPoints = [];
    const workbenchKeys = new Set();
    const houseBoxes = [];
    let workbenchWidth = width;
    if (chkWorkbenchLabels.checked || !houseDetails.hidden) {
      const mapBounds = canvas.getBoundingClientRect();
      const mapRight = Math.min(mapBounds.right, drawer.getBoundingClientRect().left);
      const visibleWidth = Math.max(0, mapRight - mapBounds.left);
      workbenchWidth = Math.min(width, visibleWidth);
      if (!houseDetails.hidden) {
        houseDetails.style.right = Math.round(mapBounds.width - visibleWidth + 8) + "px";
        houseDetails.style.maxWidth = Math.max(1, Math.floor(visibleWidth - 16)) + "px";
      }
    }
    for (const house of state.houses) {
      const sp = project(house.position[0], house.position[2]);
      if (sp.x >= 0 && sp.x <= width && sp.y >= 0 && sp.y <= height) {
        visible.add(house.id);
        const box = markerBounds(Math.round(sp.x), Math.round(sp.y), 15);
        houseBoxes.push(box);
        if (trackMapOccupancy) mapOccupancy.push(box);
        let pin = housePins.get(house.id);
        if (!pin) {
          pin = document.createElement("button");
          pin.type = "button";
          pin.className = "house-pin";
          pin.textContent = "⌂";
          pin.setAttribute("aria-controls", "houseDetails");
          pin.onclick = () => selectHouse(selectedHouseId === house.id ? null : house.id);
          houseMarkers.appendChild(pin);
          housePins.set(house.id, pin);
        }
        pin.style.transform = "translate(" + Math.round(sp.x) + "px, " + Math.round(sp.y) + "px)";
        pin.style.opacity = house.lastSeen ? "0.65" : "";
        const label = "House slot " + house.slot + " | " + house.owner + (house.lastSeen ? " | " + houseAge(house, houseClock()) : "");
        if (pin.title !== label) {
          pin.title = label;
          pin.setAttribute("aria-label", label);
        }
        pin.setAttribute("aria-expanded", String(selectedHouseId === house.id));
      }

      if (!chkWorkbenchLabels.checked || house.lastSeen) continue;
      for (const [buildingIndex, building] of house.buildings.entries()) {
        const benches = building.moneyTable ? [...building.workbenches, building.moneyTable] : building.workbenches;
        for (const [benchIndex, bench] of benches.entries()) {
          if (!bench.position || distanceFromLocal(bench.position) > range) continue;
          const point = project(bench.position[0], bench.position[2]);
          if (point.x < 0 || point.x > workbenchWidth || point.y < 0 || point.y > height) continue;
          const id = Number.isInteger(bench.id) && bench.id >= 0 ? "e" + bench.id : buildingIndex + ":" + benchIndex;
          const key = house.id + ":" + id;
          if (workbenchKeys.has(key)) continue;
          workbenchKeys.add(key);
          workbenchPoints.push({point, bench, key});
        }
      }
    }
    for (const [id, pin] of housePins) {
      if (!visible.has(id)) {
        pin.remove();
        housePins.delete(id);
      }
    }
    if (workbenchPoints.length) drawWorkbenchMarkers(workbenchPoints, houseBoxes, workbenchWidth, height);
    else clearWorkbenchMarkers();
  }

  // -------------------------------------------------------------------------
  // Main 60fps Render Loop (screen-space crisp icons + interpolated positions)
  // -------------------------------------------------------------------------
  let lastFrameMs = performance.now();

  function draw(now) {
    requestAnimationFrame(draw);
    const dt = Math.min(0.1, Math.max(0.001, (now - lastFrameMs) / 1000));
    lastFrameMs = now;
    const smooth = 1 - Math.exp(-dt * 24); // ~40ms crisp follow

    // Step interpolation
    for (const e of interp.values()) {
      e.x += (e.tx - e.x) * smooth;
      e.z += (e.tz - e.z) * smooth;
      e.yaw = lerpAngle(e.yaw, e.tyaw, smooth);
    }

    const cw = canvas.width / dpr;
    const ch = canvas.height / dpr;
    const wantLoot = chkLoot.checked;
    mapOccupancy.length = 0;
    trackMapOccupancy = (chkHouses.checked && chkWorkbenchLabels.checked) ||
      (wantLoot && state.loot?.some(it => Number.isSafeInteger(it.cashAmount)));
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    // Seamless map-edge background fill (matches ocean/sand/dark map borders)
    ctx.fillStyle = mapLoaded ? mapBgColor : "#101016";
    ctx.fillRect(0, 0, cw, ch);
    if (!mapLoaded) return;

    // Follow local player smoothly
    const localI = interp.get("local");
    if (chkFollow.checked && state.local && state.local.valid && localI) {
      const lp = worldToMapPixel(localI.x, localI.z);
      view.panX = lp.x;
      view.panY = lp.y;
    }

    const cx = cw * 0.5;
    const cy = ch * 0.5;
    const rotYaw = (chkRotate.checked && state.local && state.local.valid && localI)
      ? localI.yaw
      : 0;

    compass.style.transform = `rotate(${(-rotYaw * 180 / Math.PI).toFixed(1)}deg)`;

    const cosR = Math.cos(-rotYaw);
    const sinR = Math.sin(-rotYaw);

    // Transform map pixel -> screen pixel (so icons & text stay razor-sharp at constant screen size!)
    function mapToScreen(mx, my) {
      const dx = (mx - view.panX) * view.zoom;
      const dy = (my - view.panY) * view.zoom;
      if (rotYaw === 0) return { x: cx + dx, y: cy + dy };
      return {
        x: cx + dx * cosR - dy * sinR,
        y: cy + dx * sinR + dy * cosR
      };
    }
    function worldToScreen(wx, wz) {
      const mp = worldToMapPixel(wx, wz);
      return mapToScreen(mp.x, mp.y);
    }

    // 1. Draw Map Image + Optional BVH Walls in Map Transform
    ctx.save();
    ctx.translate(cx, cy);
    if (rotYaw !== 0) ctx.rotate(-rotYaw);
    ctx.scale(view.zoom, view.zoom);
    ctx.translate(-view.panX, -view.panY);

    ctx.imageSmoothingEnabled = true;
    ctx.imageSmoothingQuality = "high";
    ctx.drawImage(mapImage, 0, 0);

    if (chkBvh.checked) {
      fetchBvhLines();
      if (bvhLines && bvhLines.length > 0) {
        ctx.strokeStyle = "rgba(139, 92, 246, 0.55)";
        ctx.lineWidth = 1.4 / view.zoom;
        ctx.beginPath();
        for (let i = 0; i < bvhLines.length; i++) {
          const ln = bvhLines[i];
          const p1 = worldToMapPixel(ln[0], ln[1]);
          const p2 = worldToMapPixel(ln[2], ln[3]);
          ctx.moveTo(p1.x, p1.y);
          ctx.lineTo(p2.x, p2.y);
        }
        ctx.stroke();
      }
    }
    ctx.restore();

    const sc = iconScale * 1.15;
    const showNames = chkNames.checked;
    const fontPx = Math.max(11, Math.round(11.5 * sc));

    // 2. Draw Loot, Cargo & Dropped Bags (exact Radar.cpp filtering & rarity icons)
    const wantBags = chkBags.checked;
    const wantCargo = chkCargo.checked;
    const cashLabels = [];
    const halfLoot = 9.5 * sc;
    if (state.loot && state.loot.length > 0) {
      const minLootTier = parseInt(selMinRarity.value, 10) + 1;
      const minCargoTier = parseInt(selCargoRarity.value, 10) + 1;
      const halfBag = 10.5 * sc;

      for (let i = 0; i < state.loot.length; i++) {
        const it = state.loot[i];
        if (it.cat === "bag") {
          if (!wantBags) continue;
        } else if (it.cat === "cargo") {
          if (!wantCargo) continue;
          if ((it.tier || 1) < minCargoTier) continue;
        } else if (it.cat === "bush") {
          // Bush Mode layer: own colour and always drawn, independent of the
          // loot/cargo toggles and of the rarity sliders.
        } else {
          if (!wantLoot) continue;
          if (!it.alwaysShow && (it.tier || 1) < minLootTier) continue;
        }

        const sp = worldToScreen(it.x, it.z);
        if (sp.x < -24 || sp.x > cw + 24 || sp.y < -24 || sp.y > ch + 24) continue;
        drawSpriteIcon(it.sprite || "generic", sp.x, sp.y, it.cat === "bag" ? halfBag : halfLoot, it.color || "#64ff8c", 0);
        if (Number.isSafeInteger(it.cashAmount))
          cashLabels.push({x: sp.x, y: sp.y, amount: it.cashAmount, color: it.color});
      }
    }

    if (state.doors && performance.now() - lastDoorFrameAt < 2000) {
      const radius = Math.max(2.5, 3.2 * sc);
      for (const door of state.doors) {
        const sp = worldToScreen(door.x, door.z);
        if (sp.x < -24 || sp.x > cw + 24 || sp.y < -24 || sp.y > ch + 24) continue;
        ctx.beginPath();
        ctx.arc(sp.x, sp.y, radius, 0, Math.PI * 2);
        ctx.fillStyle = door.color;
        ctx.fill();
        ctx.strokeStyle = "#1a1c20";
        ctx.lineWidth = 1;
        ctx.stroke();
        const label = door.label ?? (door.name + " - " + door.status);
        drawNamePill(sp.x, sp.y - radius - 2, label, door.color, fontPx, null, door.labelAccent);
      }
    }

    // 3. Draw Vehicles (Cars, Police Cars, Helicopters — role-tinted with occupant/owner pills)
    if (chkVehicles.checked && state.vehicles && state.vehicles.length > 0) {
      const vehScale = sc * 0.95;
      for (let i = 0; i < state.vehicles.length; i++) {
        const v = state.vehicles[i];
        const style = !chkTeammates.checked && v.withoutTeammates ? v.withoutTeammates : v;
        const vi = interp.get("v:" + v.id);
        const vx = vi ? vi.x : v.x;
        const vz = vi ? vi.z : v.z;
        const sp = worldToScreen(vx, vz);
        if (sp.x < -36 || sp.x > cw + 36 || sp.y < -36 || sp.y > ch + 36) continue;

        const half = (style.sprite === "helicopter" ? 15.0 : (style.sprite === "police_car" ? 14.5 : 14.0)) * vehScale;
        drawSpriteIcon(style.sprite || "car", sp.x, sp.y, half, style.color || "#d2d8e0", 0);

        if (showNames && style.label) {
          drawNamePill(sp.x, sp.y - half + 1, style.label, style.color || "#e4e4ee", fontPx);
        }
      }
    }

    // 4. Draw Other Players (exact Rob Run rotated player_arrow sprite)
    if (chkPlayers.checked && state.players && state.players.length > 0) {
      const arrowHalf = 12.5 * sc;
      for (let i = 0; i < state.players.length; i++) {
        const p = state.players[i];
        if (!showOtherPlayer(p)) continue;

        // When vehicles layer is ON, players inside a matched vehicle are represented
        // cleanly by their role-colored vehicle icon + name pill (exact Radar.cpp logic)
        if (chkVehicles.checked && p.inVehicle && p.matchedVeh) continue;

        const pi = interp.get("p:" + p.id);
        const px = pi ? pi.x : p.x;
        const pz = pi ? pi.z : p.z;
        const pyaw = pi ? pi.yaw : (p.yaw || 0);
        const sp = worldToScreen(px, pz);
        if (sp.x < -36 || sp.x > cw + 36 || sp.y < -36 || sp.y > ch + 36) continue;

        const col = p.color || "#ff4444";
        if (chkVehicles.checked && p.inVehicle) {
          drawSpriteIcon("car", sp.x, sp.y, 13.5 * sc, col, 0);
        } else {
          drawSpriteIcon("player_arrow", sp.x, sp.y, arrowHalf, col, pyaw - rotYaw);
        }

        const name = showNames ? (p.name ? p.name + " · " : "") + (p.roleLabel || "Unknown") : "";
        const item = chkHeldItems.checked ? p.heldItem : "";
        const label = name && item ? name + " · " + item : name || item;
        if (label) drawNamePill(sp.x, sp.y - arrowHalf - 1, label, col, fontPx);
      }
    }

    // 5. Draw Local Player (YOU) — ALWAYS ON TOP in crisp pure white + accent halo
    if (state.local && state.local.valid && localI) {
      const sp = worldToScreen(localI.x, localI.z);
      const relYaw = localI.yaw - rotYaw;

      if (chkFov.checked) {
        const coneR = Math.max(48, 74 * sc);
        const fovHalf = Math.PI * 0.22;
        const a = relYaw - Math.PI * 0.5;
        const grad = ctx.createRadialGradient(sp.x, sp.y, 4, sp.x, sp.y, coneR);
        grad.addColorStop(0, "rgba(255, 255, 255, 0.26)");
        grad.addColorStop(1, "rgba(255, 255, 255, 0.0)");
        ctx.fillStyle = grad;
        ctx.beginPath();
        ctx.moveTo(sp.x, sp.y);
        ctx.arc(sp.x, sp.y, coneR, a - fovHalf, a + fovHalf);
        ctx.closePath();
        ctx.fill();
      }

      const myHalf = 14.5 * sc;
      // Subtle high-visibility outer halo so YOU always stand out on top
      ctx.strokeStyle = "rgba(255, 255, 255, 0.55)";
      ctx.lineWidth = 1.6;
      ctx.beginPath();
      ctx.arc(sp.x, sp.y, myHalf * 0.92, 0, Math.PI * 2);
      ctx.stroke();

      drawSpriteIcon("player_arrow", sp.x, sp.y, myHalf, "#ffffff", relYaw);
    }
    drawHouses(worldToScreen, cw, ch);
    if (cashLabels.length) {
      const width = Math.min(cw, drawer.getBoundingClientRect().left - canvas.getBoundingClientRect().left);
      const bounds = {width: Math.max(1, width), height: ch};
      for (const {x, y, amount, color} of cashLabels) {
        const text = "$" + cashFormatter.format(amount);
        if (!drawNamePill(x, y - halfLoot - 3, text, color, fontPx, bounds))
          drawNamePill(x, y + halfLoot + fontPx + 8, text, color, fontPx, bounds);
      }
    }
  }

  requestAnimationFrame(draw);
})();
</script>
</body>
</html>
)raw_html";
	return kHtml;
}

} // namespace WebRadar
