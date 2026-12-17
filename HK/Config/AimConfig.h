#pragma once
#include "pch.h"
#include "../Input/Hotkey.h"
#include "SkeletonExtractor.h"
#include <algorithm>
#include <array>
#include <mutex>
#include <set>

// Per-weapon class profile overriding global targeting and auto-fire settings
// whenever the local player equips a matching weapon class.
struct WeaponProfile
{
	bool Enabled = false;
	int TargetBone = -1;              // -1 = Inherit, 0 = Head, 1 = Neck, 2 = Chest, 3 = Pelvis, 4 = Closest, 5 = Head & Body, 6 = Auto
	int FovOverride = 0;              // 0 = Inherit global FOV, else 5..180 deg
	int SmoothnessOverride = 0;       // 0 = Inherit, else 1..100
	int SmoothAlgorithmOverride = -1; // -1 = Inherit, 0 = EMA, 1 = Linear, 2 = Bezier, 3 = ABCurves
	int TriggerBindingOverride = Hotkey::Inherit;
	bool TriggerEnabled = true;       // allow auto-fire when this profile is active
	int TriggerMinDelayMs = -1;       // -1 = Inherit, else 0..500 ms
	int TriggerMaxDelayMs = -1;       // -1 = Inherit, else 0..500 ms
	float TriggerHitboxScale = 0.f;   // 0 = Inherit, else 0.25..2.0
	int TriggerMaxDistance = 0;       // 0 = Inherit, else 5..500 m
};

// Aim settings for the Device Connections tab.
//
// Memory Aim writes the camera orientation/look quaternion and basis vectors
// into BattleCameraModel over DMA (one scatter transaction per step), which
// works on a two-PC setup. If the device rejects writes, or the game rebuilds
// the camera from its own input state, the optional cursor fallback drives the
// host cursor through SendInput instead.
//
// Hardware Aim submits the same pixel error to the selected KMBox/Makcu/Ferrum
// device through DeviceSession.
class AimConfig
{
	std::string ConfigName;

public:
	static constexpr int kWeaponProfileCount = 5; // 0=Rifle, 1=SMG, 2=Shotgun, 3=Pistol, 4=DMR/Sniper
	static constexpr float MinFovCircleThicknessPx = 1.0f;
	static constexpr float MaxFovCircleThicknessPx = 8.0f;
	static constexpr float DefaultFovCircleThicknessPx = 1.5f;
	inline static const D2D1::ColorF DefaultFovCircleColour = Colour(30, 120, 255, 110);

	AimConfig(const std::string& name)
	{
		ConfigName = name;
	}
	const std::string& GetConfigName() const { return ConfigName; }

	bool Enabled = false;
	int AimType = 0;        // 0 = Memory Aim, 1 = Hardware Aim
	int TargetBone = 0;     // 0 = Head, 1 = Neck, 2 = Chest, 3 = Pelvis, 4 = Closest, 5 = Head & Body (Random), 6 = Auto (All Bones)
	bool NearestBone = false;
	std::uint32_t NearestBoneMask = Skeleton::kDefaultAimBones;
	int BoneSwitchDelay = 100; // ms the next bone must stay closest
	int TargetPriority = 0; // 0 = Crosshair FOV, 1 = 3D Distance, 2 = Lowest Health
	bool DynamicBoneFallback = false; // drop to chest if head is occluded or low health
	// TASK 14: per-tick cover avoidance. When the configured bone is occluded,
	// the aim point moves to the exposed anchor nearest the crosshair (head
	// first) instead of shooting the bodywork. Needs the BVH, independent of
	// VisibleBonesOnly, and only applies to the fixed-bone modes.
	bool AvoidCover = false;
	// How long the configured bone has to stay occluded before the promotion
	// kicks in, so one grazing frame at a corner does not jerk the crosshair.
	int CoverPromoteDelayMs = 120;
	// TASK 12: body -> head escalation. Once BoneEscalationHits health drops on
	// the tracked target land inside BoneEscalationWindowMs, the rest of that
	// engagement aims at the head; occlusion/low health still drop to chest via
	// DynamicBoneFallback. Only the fixed-bone modes (Head/Neck/Chest/Pelvis/
	// Head & Body) - Closest, Auto and Nearest Bone already pick per frame.
	bool BoneEscalation = false;
	int BoneEscalationHits = 2;         // body hits needed before the switch (1-5)
	int BoneEscalationWindowMs = 1500;  // max gap between hits before the burst resets
	int Smoothness = 18;    // 1 (instant) .. 100 (very slow); TASK 4: conservative default (medium)
	// Multi-curve smoothing algorithm: 0 = EMA, 1 = Linear, 2 = Bezier, 3 = ABCurves
	int SmoothAlgorithm = 0;
	float BezierBend = 0.35f;  // 0.0 .. 1.0 lateral curve factor for Bezier
	float BezierSpeed = 1.0f;  // 0.25 .. 3.0 travel speed multiplier for Linear / Bezier / ABCurves
	// ABCurves options:
	// - ABCurvesRenderer: 1 kHz fixed-point GRU packet renderer (works with any curve on Hardware/Cursor)
	// - ABCurvesScale: sensitivity multiplier into ABCurves common angular count space (0.25 .. 4.0)
	// - ABCurvesSeed: 0 = random seed per target, >0 = fixed seed
	bool ABCurvesRenderer = false;
	float ABCurvesScale = 1.0f;
	int ABCurvesSeed = 7741; // TASK 4: fixed private default, diverges from the stock-shared random path
	// Hardware Aim only: multiplies the pixel error before it is sent to the
	// device, so a low in-game sensitivity (where one mouse count travels less
	// than one screen pixel) can be compensated without changing Smoothness.
	float HardwareGain = 1.0f; // 0.25 .. 5.0
	int Fov = 12;           // 5 .. 180 degrees; TASK 4: modest default radius
	bool DynamicFov = false;
	int MinDynamicFov = 5;
	int AimBinding = VK_RBUTTON;
	int SecondaryAimBinding = Hotkey::Off;
	int HeadOverrideBinding = VK_LSHIFT;
	int MaxDistance = 400;  // metres
	bool ShowFov = true;
	float FovCircleThicknessPx = DefaultFovCircleThicknessPx;
	D2D1::ColorF FovCircleColour = DefaultFovCircleColour;
	// Draws the live aim state (key source, candidate count, chosen target,
	// pixel delta, write verdict and the reason the loop stopped) in the
	// top-left corner.
	bool ShowDebug = false;
	// Only consider characters whose animator is still evaluating (the same
	// per-character state the ESP colours as "visible"). This is an
	// animator/cull check, not wall occlusion: read-only DMA cannot tell
	// whether a bone is behind geometry.
	bool VisibleBonesOnly = false;

	// --- Controller & Input Flexibility --------------------------------
	bool ControllerEnabled = true;           // poll hardware controller + host XInput gamepad
	int ControllerSlot = 0;                  // 0 = Auto (0..3), 1..4 = specific XInput slot
	bool ControllerSecondaryEnable = false;  // allow controller activation alongside the primary binding
	int ControllerAimBinding = CTL_VK_LT;
	float ControllerTriggerThreshold = 0.25f;// 0.05 .. 0.95 normalized LT/RT threshold
	float ControllerStickDeadzone = 0.15f;   // 0.00 .. 0.80 stick deflection threshold
	bool ControllerRequireStick = false;     // gate gamepad activation on right-stick deflection
	float ControllerStickScale = 120.0f;     // 10.0 .. 500.0 stick output deflection scale

	// --- Precision Auto-Fire (Trigger) ---------------------------------
	bool TriggerEnabled = false;
	int TriggerBinding = VK_LMENU;
	int TriggerBone = 4;                     // 0 = Head, 1 = Neck, 2 = Chest, 3 = Pelvis, 4 = Any/Closest
	int TriggerMinDelayMs = 20;              // 0 .. 500 ms minimum reaction delay
	int TriggerMaxDelayMs = 60;              // 0 .. 500 ms maximum reaction delay
	int TriggerBurstMs = 35;                 // 10 .. 250 ms fire hold duration
	int TriggerCooldownMs = 60;              // 0 .. 500 ms pause between pulses
	float TriggerHitboxScale = 1.0f;         // 0.25 .. 2.0 screen hitbox radius scale
	int TriggerMaxDistance = 200;            // 5 .. 500 metres
	bool TriggerVisibleOnly = true;          // respect visibility & BVH occlusion

	// --- Per-Weapon Profiles -------------------------------------------
	bool WeaponProfilesEnabled = false;
	std::array<WeaponProfile, kWeaponProfileCount> WeaponProfiles{};

	// --- Memory Aim write path -----------------------------------------
	// Write the camera angles through DMA instead of moving the local cursor.
	bool MemoryWrite = false;
	// If the write is unavailable, fall back to SendInput cursor movement so
	// aim still does something on a single-PC setup.
	bool CursorFallback = true;
	// 0 = derive from Smoothness (20..92 ms). Any other value is an explicit
	// exponential response time in milliseconds.
	int ResponseMs = 0;

	// --- Target leading / sticky lock ----------------------------------
	bool Prediction = false;      // Adaptive target prediction
	bool HardLock = false;        // keep the current target outside the FOV
	bool KeepLockAfterVehicleExit = true;
	int TargetSwitchDelay = 200;  // ms from acquisition or loss (0 = instant)

	// --- Natural Aim Assist / Humanization -----------------------------
	float DeadzonePx = 0.0f;       // 0..25 px: stop pulling once crosshair is already on target
	float HumanizeOffsetCm = 0.0f; // 0..10 cm: slow wandering offset around the bone
	bool SoftEntry = false;        // gentle ramp-in + FOV edge falloff on target entry

	// --- TASK 4: aim humanization --------------------------------------
	// Randomized reaction delay on every target RE-selection (not re-applied
	// while smoothly tracking an already-selected target). Sampled from an
	// approximately gaussian distribution around ReactionDelayMs with
	// ReactionSigmaMs sigma. Band: +-70 ms around the setting with a 60 ms
	// floor (the old fixed 150..250 band made 110 ms still feel like 150+).
	int ReactionDelayMs = 200;         // 0 = disabled
	int ReactionSigmaMs = 25;          // gaussian sigma in ms
	// Hard cap on the emitted angular aim speed (deg/s). The per-tick pixel
	// step is scaled down when the instantaneous angular rate exceeds it.
	float MaxAngularVelocity = 400.f;  // deg/s; human-plausible default
	// Deterministic per-session seeded Perlin-like noise on long tracking
	// segments (>1 s). Subpixel-to-small-pixel amplitude, visually smooth.
	bool HandJitter = true;
	float HandJitterAmplitudePx = 1.2f;

	// --- EAC hardening: write signature (docs/EAC_HARDENING.md) ---------
	// The write cadence, the redundancy gate and the spread/recoil rate caps
	// exist so the memory traffic does not look like a metronome. All three
	// defaults are the documented ones; 0 disables an individual gate.
	float WriteIntervalJitterPct = 12.f; // EAC-02: +/-% randomisation of the 8 ms interval
	float MinWriteDeltaDeg = 0.02f;      // EAC-01: skip a write when the pending correction is tinier (deg)
	float SpreadWriteIntervalMs = 16.f;  // EAC-03: min gap between NoSpread zeroing bursts (0 = every tick)

	// --- Recoil / spread suppression ----------------------------------
	bool NoRecoil = false;
	bool NoSpread = false;
	bool DynamicRecoilCompensation = false;
	float RecoilStrength = 1.0f;

	// Role filters - all set to false to always allow all targets
	bool ExpIgnorePolice = false;
	bool ExpIgnoreCriminal = false;
	bool ExpIgnoreCivilian = false;
	bool ExpIgnoreTeammates = true;
	bool SkipKnocked = true;
	bool HideCrosshair = false;

	// Manually trusted players (by publicId / account id). Aimbot skips these
	// the same way it skips party members when ExpIgnoreTeammates is on.
	// Accessed concurrently by the UI thread and the 500 Hz targeting worker;
	// always go through the synchronized helpers below (or lock TrustedMutex()).
	std::set<std::uint64_t> TrustedPlayers;

	static std::mutex& TrustedMutex()
	{
		static std::mutex m;
		return m;
	}

	bool IsTrusted(std::uint64_t publicId) const
	{
		if (!publicId) return false;
		std::lock_guard<std::mutex> lock(TrustedMutex());
		return TrustedPlayers.count(publicId) > 0;
	}

	void SetTrusted(std::uint64_t publicId, bool trusted)
	{
		if (!publicId) return;
		std::lock_guard<std::mutex> lock(TrustedMutex());
		if (trusted)
			TrustedPlayers.insert(publicId);
		else
			TrustedPlayers.erase(publicId);
	}

	int TrustedCount() const
	{
		std::lock_guard<std::mutex> lock(TrustedMutex());
		return static_cast<int>(TrustedPlayers.size());
	}

	// Hardware Device connection settings
	int DeviceIndex = 0;
	std::string ComPort = "";
	std::string IpAddr = "";
	std::string NetPort = "8899";
	std::string MacId = "";
	int BaudIndex = 0;
	bool ManualPort = false;
	bool FerrumController = false;
};
