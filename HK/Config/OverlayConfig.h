#pragma once
#include "../Input/Hotkey.h"
#include "pch.h"
#include <cmath>

// Last on-screen position (and size, when the window is resizable) of one of
// the floating windows. Coordinates are in overlay/monitor space, which is the
// space ImGui uses for windows on the pinned display.
struct WindowPlacement
{
	bool Saved = false;
	float X = 0.f;
	float Y = 0.f;
	float Width = 0.f;
	float Height = 0.f;
};

struct CrosshairConfig
{
	enum Style { Cross, TShape, Dot, Circle };

	static constexpr int MinSize = 2;
	static constexpr int MaxSize = 30;
	static constexpr int MinThickness = 1;
	static constexpr int MaxThickness = 8;
	static constexpr int MaxGap = 20;
	static constexpr int MinDotSize = 2;
	static constexpr int MaxDotSize = 12;

	bool Enabled = false;
	int Shape = Cross;
	int Size = 8;
	int Thickness = 2;
	int Gap = 4;
	bool CenterDot = false;
	int CenterDotSize = 3;
	bool Outline = true;
	D2D1::ColorF Colour{ 1.f, 1.f, 1.f, 1.f };
};

// Window/render settings for the external overlay. Mirrors PureDMADBD's
// OverlayConfig so the same monitor/transparency/frame-cap behaviour ports
// across without dragging the DBD-specific fields along.
class OverlayConfig
{
	std::string ConfigName;

public:
	OverlayConfig(const std::string& name)
	{
		ConfigName = name;
	}
	const std::string& GetConfigName() const { return ConfigName; }

	int MonitorIndex = 0;            // display the overlay is pinned to
	bool FPSEnabled = false;         // small FPS readout in the top-left
	bool StatusPanel = true;         // feature status dots in the top-left
	CrosshairConfig Crosshair;
	int FrameCap = 240;              // default 240 fps, 0 = uncapped
	std::string FontName = "Maven Pro";
	bool Transparent = true;         // per-pixel alpha over the game
	bool HighContrastMenu = false;   // solid menu fills for bright scenes
	bool ClickThroughWhenClosed = true;
	bool AlwaysOnTop = true;
	// EAC-07: optional suffix appended to the overlay window title and class
	// ("HK" -> "HK 6f2a", class "HK6f2a"), so FindWindow/EnumWindows by the
	// plain "HK" stops working in single-PC setups. Empty = unchanged
	// behaviour. Alphanumeric only, clipped to 16 chars, read once at startup.
	std::string WindowTitleSuffix;
	bool BackdropVisible = false;
	bool BackdropFullscreen = true;
	bool BackdropCustomRes = false;
	int BackdropWidth = 1920;
	int BackdropHeight = 1080;
	// Battle Mode suppresses selected overlays unless an exception is enabled.
	bool BattleMode = false;
	int BattleModeBinding = VK_RBUTTON;
	int BattleModeBehavior = 0;      // 0 = Hold, 1 = Toggle
	bool BattleModeKeepWorldEsp = false;
	bool BattleModeKeepHouseInfo = false;
	bool BattleModeKeepMinimap = false;
	bool BattleModeKeepFullMap = false;
	bool BattleModeKeepMoneyHud = false;
	bool BattleModeKeepLootyBayTimer = false;
	bool BattleModeKeepVehicles = false;
	bool BattleModeKeepDroppedBags = false;
	bool BattleModeKeepGoldKeyDoors = false;
	bool BattleModeKeepPurpleKeyDoors = false;
	int MenuBinding = VK_INSERT;
	int TransparencyBinding = VK_F10;
	int ExitBinding = VK_END;
	bool PanicMode = false;          // true = immediately blank overlay & stop targeting
	int PanicBinding = Hotkey::Off;
	int ReattachBinding = Hotkey::Off;
	bool MemWriteMaster = false;     // master gate: must be true for any DMA memory write feature to run
	                                 // NON-PERSISTENT: every session boots with it OFF; only a manual
	                                 // menu action raises it (see ConfigSerialization.cpp).
	bool WriteAuditLogCsv = true;    // append every gated write to audit.csv in the profile dir
	// TASK-DMA-PACING: spread DMA load against the game PC's PCIe traffic.
	// After every DmaReadPacingN completed DMA transfers the transferring
	// thread pauses DmaReadPacingUs microseconds before the next burst.
	// Either value <= 0 disables pacing. Conservative defaults: 8 / 100 us.
	int DmaReadPacingN = 8;          // max consecutive DMA transfers before an inter-burst pause
	int DmaReadPacingUs = 100;       // inter-burst pause length in microseconds
	// EAC-08: the inter-burst pause above is multiplied by a random factor of
	// 1 +/- this percentage (0 = fixed pause). Breaks the perfectly periodic
	// PCIe burst pattern without changing the transfer count per frame.
	int DmaReadPacingJitterPct = 20;
	bool CustomCameraDistance = false; // extended third-person camera
	bool DebugConsole = false;       // TASK 6: debug console window at startup (default off)
	float CameraDistance = 3.5f;     // follow distance in meters (1.0 - 15.0)
	bool FovChanger = false;         // override Cinemachine virtual camera FOV
	float CameraFov = 90.0f;         // target FOV in degrees (20.0 - 160.0)
	D2D1::ColorF BackgroundColour = Colour(0, 0, 0);
	D2D1::ColorF AccentColour = Colour(139, 92, 246);

	// Saved screen placements. The menu and radar also remember their size.
	WindowPlacement MenuWindow;
	WindowPlacement RadarWindow;
	WindowPlacement AlertWindow;
	WindowPlacement StatusPanelWindow;
	WindowPlacement FullMapRoleCounterWindow;
	WindowPlacement MinimapRoleCounterWindow;
	WindowPlacement LootyBayTimerWindow;
};
