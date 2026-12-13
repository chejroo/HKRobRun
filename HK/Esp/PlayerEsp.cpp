#include "pch.h"
#include "PlayerEsp.h"
#include "ConfigInstance.h"
#include "RobRunReader.h"
#include "RobRunMemory.h"
#include "EspDraw.h"
#include "RoleCounts.h"
#include "WeaponSprites.h"
#include "CharacterMesh.h"
#include "DebugLog.h"
#include "Misc/Perf.h"
#include "Overlay.h"
#include "../ImGUI/imgui.h"
#include <cfloat>
#include <chrono>
#include <cmath>
#include <optional>
#include <unordered_map>

static CharacterMesh::Mesh g_charMesh;
static bool g_charMeshLoadAttempted = false;

static ImVec2 MeasureText(const char* text, float size)
{
	ImFont* font = ImGui::GetFont();
	if (!font) return ImGui::CalcTextSize(text);
	return font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
}

static bool Project(const Matrix4x4& viewProjection, const Vector3& world,
	int width, int height, ImVec2& out)
{
	Vector2 screen;
	if (!RobRunReader::ProjectWorld(viewProjection, world, width, height, screen))
		return false;
	out = ImVec2(screen.x, screen.y);
	return true;
}

static bool ProjectAimLine(const Matrix4x4& vp, const Vector3& start, const Vector3& end,
	int width, int height, ImVec2& screenStart, ImVec2& screenEnd)
{
	struct ClipPoint { double x, y, w; };
	const auto toClip = [&vp](const Vector3& point) {
		const auto component = [&](int column) {
			return double(point.x) * vp.matrix[0][column] +
				double(point.y) * vp.matrix[1][column] +
				double(point.z) * vp.matrix[2][column] + vp.matrix[3][column];
		};
		return ClipPoint{ component(0), component(1), component(3) };
	};
	const ClipPoint a = toClip(start);
	const ClipPoint b = toClip(end);

	// Clip before the perspective divide so a line pointing through the camera
	// can still draw its visible portion. Use the same near depth as WorldToScreen.
	constexpr double nearDepth = 0.05;
	const double startDistances[] = { a.w - nearDepth, a.w + a.x, a.w - a.x, a.w + a.y, a.w - a.y };
	const double endDistances[] = { b.w - nearDepth, b.w + b.x, b.w - b.x, b.w + b.y, b.w - b.y };
	double enter = 0.0;
	double exit = 1.0;
	for (int i = 0; i < IM_ARRAYSIZE(startDistances); ++i) {
		const double from = startDistances[i];
		const double to = endDistances[i];
		if (!std::isfinite(from) || !std::isfinite(to) || (from < 0.0 && to < 0.0))
			return false;
		if (from < 0.0)
			enter = std::max(enter, from / (from - to));
		else if (to < 0.0)
			exit = std::min(exit, from / (from - to));
	}
	if (enter >= exit)
		return false;

	const auto toScreen = [&](double t) {
		const double w = std::lerp(a.w, b.w, t);
		const double x = std::clamp(std::lerp(a.x, b.x, t) / w, -1.0, 1.0);
		const double y = std::clamp(std::lerp(a.y, b.y, t) / w, -1.0, 1.0);
		return ImVec2(float(width * (1.0 + x) * 0.5), float(height * (1.0 - y) * 0.5));
	};
	screenStart = toScreen(enter);
	screenEnd = toScreen(exit);
	return std::isfinite(screenStart.x) && std::isfinite(screenStart.y) &&
		std::isfinite(screenEnd.x) && std::isfinite(screenEnd.y) &&
		(screenStart.x != screenEnd.x || screenStart.y != screenEnd.y);
}

static bool ProjectWithRadius(const Matrix4x4& vp, const Vector3& world, float worldRadius,
	int width, int height, ImVec2& outScreen, float& outRadius)
{
	if (width <= 0 || height <= 0)
		return false;

	// Forward camera depth gate: reject points in the near-clipping frustum (< 0.40m)
	// where perspective projection divides by ~zero and explodes into massive screen coordinates.
	const float clipW = vp.matrix[0][3] * world.x + vp.matrix[1][3] * world.y +
		vp.matrix[2][3] * world.z + vp.matrix[3][3];
	if (!std::isfinite(clipW) || clipW < 0.40f)
		return false;

	if (!Project(vp, world, width, height, outScreen))
		return false;

	if (!std::isfinite(outScreen.x) || !std::isfinite(outScreen.y))
		return false;

	// Reject points far outside visible display margin
	constexpr float kMargin = 200.0f;
	if (outScreen.x < -kMargin || outScreen.x > (float)width + kMargin ||
		outScreen.y < -kMargin || outScreen.y > (float)height + kMargin)
		return false;

	// Analytical perspective radius: r = (worldRadius / clipW) * (height * 0.5f) * cot(fovY / 2)
	float fovScale = std::abs(vp.matrix[1][1]);
	if (fovScale < 0.5f || fovScale > 4.0f) fovScale = 1.0f;

	const float r = (worldRadius / clipW) * ((float)height * 0.5f) * fovScale;
	if (!std::isfinite(r) || r < 0.5f)
		return false;

	// Strict upper limit: no bone capsule or joint can exceed 20% of screen height
	const float maxRadius = (float)height * 0.20f;
	if (r > maxRadius)
		return false;

	outRadius = r;
	return true;
}

using Skeleton::IsValidBone;
using Skeleton::IsValidBoneSegment;

static Vector3 PlayerHeadPosition(const RobRunReader::EntityData& ent, float maxBoneDist)
{
	const Vector3& root = ent.position;
	if (ent.bonePoints.hasHead && IsValidBone(ent.bonePoints.head, root, maxBoneDist))
		return ent.bonePoints.head;
	return Vector3(root.x, root.y + (ent.inVehicle ? 1.12f : 1.70f), root.z);
}

static void DrawPlayerAimLine(ImDrawList* dl, const Matrix4x4& vp, int width, int height,
	const RobRunReader::EntityData& ent, const PlayerConfig& cfg, float maxBoneDist, float alpha)
{
	const D2D1::ColorF* colour = nullptr;
	switch (Esp::ClassifyRole(ent.role, ent.roleName)) {
	case Esp::RoleBucket::Criminal:
		if (cfg.AimLinesCriminals) colour = &cfg.CriminalColour;
		break;
	case Esp::RoleBucket::Police:
		if (cfg.AimLinesPolice) colour = &cfg.PoliceColour;
		break;
	case Esp::RoleBucket::Civilian:
	case Esp::RoleBucket::Settler:
	case Esp::RoleBucket::Hubber:
		if (cfg.AimLinesCivilians) colour = &cfg.CivilianColour;
		break;
	case Esp::RoleBucket::Unknown:
	case Esp::RoleBucket::Prisoner:
	case Esp::RoleBucket::ClanBattleMember:
		break;
	}
	if (!colour)
		return;

	Vector3 direction = ent.lookDirection;
	const float length = direction.Length();
	if (!std::isfinite(length) || length < 0.001f)
		return;

	const Vector3 start = PlayerHeadPosition(ent, maxBoneDist);
	const Vector3 end = start + direction * (float(cfg.AimLineLength) / length);
	ImVec2 screenStart{}, screenEnd{};
	if (ProjectAimLine(vp, start, end, width, height, screenStart, screenEnd))
		dl->AddLine(screenStart, screenEnd, Esp::ScaleAlpha(Esp::D2DColorToImU32(*colour), alpha), 1.5f);
}

static void DrawCapsuleSegment(ImDrawList* dl, const Matrix4x4& vp, int screenW, int screenH,
	const Vector3& a, float radiusA, const Vector3& b, float radiusB,
	const Vector3& root, ImU32 fillCol, bool outline, ImU32 outlineCol, float outlineThick,
	bool capA = true, bool capB = true)
{
	if (!IsValidBoneSegment(a, b, root))
		return;

	ImVec2 sa{}, sb{};
	float ra = 0.f, rb = 0.f;
	if (!ProjectWithRadius(vp, a, radiusA, screenW, screenH, sa, ra)) return;
	if (!ProjectWithRadius(vp, b, radiusB, screenW, screenH, sb, rb)) return;

	// Sanity limit: screen distance between two bone joints cannot exceed screen height
	const float dx = sb.x - sa.x;
	const float dy = sb.y - sa.y;
	const float distSq = dx * dx + dy * dy;
	const float maxDist = (float)screenH * 0.85f;
	if (distSq > maxDist * maxDist)
		return;

	Esp::DrawCapsule2D(dl, sa, ra, sb, rb, fillCol, outline, outlineCol, outlineThick, capA, capB);
}

static void DrawSpherePoint(ImDrawList* dl, const Matrix4x4& vp, int screenW, int screenH,
	const Vector3& p, float radius, const Vector3& root,
	ImU32 fillCol, bool outline, ImU32 outlineCol, float outlineThick)
{
	if (!IsValidBone(p, root))
		return;

	ImVec2 sp{};
	float r = 0.f;
	if (!ProjectWithRadius(vp, p, radius, screenW, screenH, sp, r)) return;

	Esp::DrawSphere2D(dl, sp, r, fillCol, outline, outlineCol, outlineThick);
}

static void DrawPlayerChams(ImDrawList* dl, const RobRunReader::EntityData& ent,
	const Matrix4x4& vp, int screenW, int screenH, const PlayerConfig& pcfg)
{
	if (!pcfg.Chams)
		return;

	const Vector3 root = ent.position;
	if (std::abs(root.x) < 0.1f && std::abs(root.y) < 0.1f && std::abs(root.z) < 0.1f)
		return;

	// Reject entities inside the near camera clipping plane
	const float rootClipW = vp.matrix[0][3] * root.x + vp.matrix[1][3] * root.y +
		vp.matrix[2][3] * root.z + vp.matrix[3][3];
	if (!std::isfinite(rootClipW) || rootClipW < 0.40f)
		return;

	ImU32 chamsCol = ent.IsTeammate()
		? Esp::ShadeColour(pcfg.TeammateColour, pcfg.ChamsAlpha)
		: Esp::ShadeColour(pcfg.ChamsColour, pcfg.ChamsAlpha);
	const bool chamsVisActive = !ent.IsTeammate() && pcfg.ChamsVisCheck && ent.visibilityChecked;
	if (chamsVisActive) {
		chamsCol = ent.visible
			? Esp::ShadeColour(pcfg.ChamsVisibleColour, pcfg.ChamsAlpha)
			: Esp::ShadeColour(pcfg.ChamsHiddenColour, pcfg.ChamsAlpha);
	}

	const bool outline = pcfg.ChamsOutline;
	const ImU32 outlineCol = Esp::ShadeColour(pcfg.ChamsOutlineColour, std::min(1.0f, pcfg.ChamsAlpha * 1.5f));
	const float outlineThick = 1.0f;
	const float scale = std::clamp(pcfg.ChamsScale, 0.4f, 2.5f);

	// Mesh-based chams: skin the character mesh and draw filled triangles
	if (!g_charMeshLoadAttempted) {
		g_charMeshLoadAttempted = true;
		DLOG("PlayerEsp: attempting CharacterMesh::Load");
		try {
			bool loadOk = CharacterMesh::Load("character_mesh.bin", g_charMesh);
			DLOG("PlayerEsp: CharacterMesh::Load returned %d, valid=%d, bones=%u, verts=%zu, tris=%zu",
				loadOk, g_charMesh.valid, g_charMesh.numBones,
				g_charMesh.vertices.size(), g_charMesh.indices.size() / 3);
		} catch (const std::exception& e) {
			DLOG("PlayerEsp: CharacterMesh::Load EXCEPTION: %s", e.what());
			g_charMesh.valid = false;
		} catch (...) {
			DLOG("PlayerEsp: CharacterMesh::Load UNKNOWN EXCEPTION");
			g_charMesh.valid = false;
		}
	}
	if (g_charMesh.valid && ent.boneWorldMatrices.size() >= 2) {
		thread_local std::vector<Vector3> skinned;
		static bool loggedOnce = false;
		if (!loggedOnce) {
			DLOG("PlayerEsp: mesh chams path entered, boneWorldMatrices.size=%zu, boneMap.size=%zu",
				ent.boneWorldMatrices.size(), ent.boneMap.size());
			loggedOnce = true;
		}

		static const int kDefaultBoneMap[94] = {
			9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 116, 130, 132, 133, 140, 141, 142, 143, 144, 146, 147, 148, 149, 150
		};

		const int* activeBoneMap = nullptr;
		if (ent.boneMap.size() >= g_charMesh.numBones) {
			activeBoneMap = ent.boneMap.data();
		} else if (g_charMesh.numBones == 94) {
			activeBoneMap = kDefaultBoneMap;
		}

		skinned.resize(g_charMesh.vertices.size());

		const int safeBoneCount = static_cast<int>(ent.boneWorldMatrices.size());
		CharacterMesh::Skin(g_charMesh, ent.boneWorldMatrices.data(),
			safeBoneCount, activeBoneMap, skinned.data());

		if (CharacterMesh::Draw(dl, g_charMesh, skinned.data(), vp,
			screenW, screenH, chamsCol))
			return;
	}

	const auto& bp = ent.bonePoints;
	const float maxBoneDist = ent.inVehicle ? 12.0f : 3.0f;

	const bool haveHead = bp.hasHead && IsValidBone(bp.head, root, maxBoneDist);
	const bool haveNeck = bp.hasNeck && IsValidBone(bp.neck, root, maxBoneDist);
	const bool haveChest = bp.hasChest && IsValidBone(bp.chest, root, maxBoneDist);
	const bool havePelvis = bp.hasPelvis && IsValidBone(bp.pelvis, root, maxBoneDist);

	const bool haveLS = IsValidBone(bp.leftShoulder, root, maxBoneDist);
	const bool haveRS = IsValidBone(bp.rightShoulder, root, maxBoneDist);
	const bool haveLE = IsValidBone(bp.leftElbow, root, maxBoneDist);
	const bool haveRE = IsValidBone(bp.rightElbow, root, maxBoneDist);
	const bool haveLH = IsValidBone(bp.leftHand, root, maxBoneDist);
	const bool haveRH = IsValidBone(bp.rightHand, root, maxBoneDist);

	const bool haveLHip = IsValidBone(bp.leftHip, root, maxBoneDist);
	const bool haveRHip = IsValidBone(bp.rightHip, root, maxBoneDist);
	const bool haveLKnee = IsValidBone(bp.leftKnee, root, maxBoneDist);
	const bool haveRKnee = IsValidBone(bp.rightKnee, root, maxBoneDist);
	const bool haveLFoot = IsValidBone(bp.leftFoot, root, maxBoneDist);
	const bool haveRFoot = IsValidBone(bp.rightFoot, root, maxBoneDist);

	bool drawnAny = false;

	// ---- PASS 1: FILL everything (no outlines) ----
	// Draw all fills first so overlapping capsules create a solid body.

	// 1a. Torso capsules (always drawn — provides fill even when quad is used)
	if (haveNeck && haveChest)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.neck, 0.14f * scale,
			bp.chest, 0.24f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	if (haveChest && havePelvis)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.chest, 0.24f * scale,
			bp.pelvis, 0.20f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}
	if (haveLS && haveRS)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.14f * scale,
			bp.rightShoulder, 0.14f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	if (haveLHip && haveRHip)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.14f * scale,
			bp.rightHip, 0.14f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}

	// 1b. Torso quad overlay (extra fill, wider coverage at any angle)
	bool torsoQuadOk = false;
	ImVec2 sLS{}, sRS{}, sRHip{}, sLHip{};
	if (haveLS && haveRS && haveLHip && haveRHip)
	{
		float rLS = 0.f, rRS = 0.f, rRHip = 0.f, rLHip = 0.f;
		if (ProjectWithRadius(vp, bp.leftShoulder, 0.18f * scale, screenW, screenH, sLS, rLS) &&
			ProjectWithRadius(vp, bp.rightShoulder, 0.18f * scale, screenW, screenH, sRS, rRS) &&
			ProjectWithRadius(vp, bp.rightHip, 0.16f * scale, screenW, screenH, sRHip, rRHip) &&
			ProjectWithRadius(vp, bp.leftHip, 0.16f * scale, screenW, screenH, sLHip, rLHip))
		{
			const ImVec2 pts[4] = { sLS, sRS, sRHip, sLHip };
			bool isConvex = true;
			float sign = 0.f;
			for (int i = 0; i < 4; ++i) {
				const ImVec2& p0 = pts[i];
				const ImVec2& p1 = pts[(i + 1) % 4];
				const ImVec2& p2 = pts[(i + 2) % 4];
				const float cp = (p1.x - p0.x) * (p2.y - p1.y) - (p1.y - p0.y) * (p2.x - p1.x);
				if (std::abs(cp) < 1.0f) { isConvex = false; break; }
				if (sign == 0.f) sign = (cp > 0.f) ? 1.f : -1.f;
				else if ((cp > 0.f && sign < 0.f) || (cp < 0.f && sign > 0.f)) { isConvex = false; break; }
			}
			if (isConvex) {
				dl->AddQuadFilled(sLS, sRS, sRHip, sLHip, chamsCol);
				torsoQuadOk = true;
				drawnAny = true;
			}
		}
	}

	// 2a. Head fill
	if (haveHead)
	{
		DrawSpherePoint(dl, vp, screenW, screenH, bp.head, 0.14f * scale, root,
			chamsCol, false, 0, 0);
		drawnAny = true;
	}
	if (haveHead && haveNeck)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.head, 0.12f * scale,
			bp.neck, 0.12f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	else if (haveHead && haveChest)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.head, 0.12f * scale,
			bp.chest, 0.16f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}

	// 3a. Arm fills
	if (haveLS && haveLE)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.12f * scale,
			bp.leftElbow, 0.10f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveLE && haveLH)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftElbow, 0.10f * scale,
			bp.leftHand, 0.08f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}
	if (haveRS && haveRE)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightShoulder, 0.12f * scale,
			bp.rightElbow, 0.10f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveRE && haveRH)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightElbow, 0.10f * scale,
			bp.rightHand, 0.08f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}

	// 4a. Leg fills
	if (haveLHip && haveLKnee)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.15f * scale,
			bp.leftKnee, 0.12f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveLKnee && haveLFoot)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftKnee, 0.12f * scale,
			bp.leftFoot, 0.09f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}
	if (haveRHip && haveRKnee)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightHip, 0.15f * scale,
			bp.rightKnee, 0.12f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveRKnee && haveRFoot)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightKnee, 0.12f * scale,
			bp.rightFoot, 0.09f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}

	// ---- PASS 2: OUTLINE only (on top of all fills) ----
	if (outline && (outlineCol & IM_COL32_A_MASK) != 0)
	{
		const ImU32 noFill = IM_COL32(0, 0, 0, 0);

		// Torso quad outline
		if (torsoQuadOk) {
			dl->AddLine(sLS, sRS, outlineCol, outlineThick);
			dl->AddLine(sRS, sRHip, outlineCol, outlineThick);
			dl->AddLine(sRHip, sLHip, outlineCol, outlineThick);
			dl->AddLine(sLHip, sLS, outlineCol, outlineThick);
		}

		// Head outline
		if (haveHead)
			DrawSpherePoint(dl, vp, screenW, screenH, bp.head, 0.14f * scale, root,
				noFill, true, outlineCol, outlineThick);

		// Arm outlines (outer contour only — cap at shoulder and hand)
		if (haveLS && haveLE)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.12f * scale,
				bp.leftElbow, 0.10f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveLE && haveLH)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftElbow, 0.10f * scale,
				bp.leftHand, 0.08f * scale, root, noFill, true, outlineCol, outlineThick, false, true);
		if (haveRS && haveRE)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightShoulder, 0.12f * scale,
				bp.rightElbow, 0.10f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveRE && haveRH)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightElbow, 0.10f * scale,
				bp.rightHand, 0.08f * scale, root, noFill, true, outlineCol, outlineThick, false, true);

		// Leg outlines (cap at hip and foot)
		if (haveLHip && haveLKnee)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.15f * scale,
				bp.leftKnee, 0.12f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveLKnee && haveLFoot)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftKnee, 0.12f * scale,
				bp.leftFoot, 0.09f * scale, root, noFill, true, outlineCol, outlineThick, false, true);
		if (haveRHip && haveRKnee)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightHip, 0.15f * scale,
				bp.rightKnee, 0.12f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveRKnee && haveRFoot)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightKnee, 0.12f * scale,
				bp.rightFoot, 0.09f * scale, root, noFill, true, outlineCol, outlineThick, false, true);
	}

	// 5. Fallback: if named bone points didn't resolve, render validated ent.bones
	if (!drawnAny)
	{
		for (const auto& seg : ent.bones)
		{
			if (!IsValidBoneSegment(seg.a, seg.b, root))
				continue;

			ImU32 segChamsCol = chamsCol;
			if (chamsVisActive) {
				segChamsCol = seg.visible
					? Esp::ShadeColour(pcfg.ChamsVisibleColour, pcfg.ChamsAlpha)
					: Esp::ShadeColour(pcfg.ChamsHiddenColour, pcfg.ChamsAlpha);
			}
			DrawCapsuleSegment(dl, vp, screenW, screenH, seg.a, 0.12f * scale,
				seg.b, 0.12f * scale, root, segChamsCol, outline, outlineCol, outlineThick, true, true);
		}
	}
}

static void DrawOffscreenArrow(ImDrawList* dl, int screenW, int screenH,
	const Vector3& targetPos, const RobRunCamera::CameraState& cam,
	bool showDistance, float distMeters, ImU32 color, ImFont* font, float fontSize)
{
	const float cx = (float)screenW * 0.5f;
	const float cy = (float)screenH * 0.5f;
	Vector3 toTarget = targetPos - cam.position;
	const float toTargetLen = toTarget.Length();
	if (toTargetLen < 0.001f) return;
	toTarget = toTarget / toTargetLen;

	float x = Vector3::Dot(toTarget, cam.right);
	float y = Vector3::Dot(toTarget, cam.up);
	float z = Vector3::Dot(toTarget, cam.forward);

	if (z < 0.f) {
		x = -x;
		y = -y;
	}

	const float angle = std::atan2(-y, x);
	const float radius = std::min(cx, cy) * 0.82f;
	const ImVec2 arrowPos(cx + std::cos(angle) * radius, cy + std::sin(angle) * radius);

	constexpr float arrowLen = 14.f;
	constexpr float arrowWidth = 9.f;
	const ImVec2 tip = arrowPos;
	const ImVec2 baseCenter(arrowPos.x - std::cos(angle) * arrowLen, arrowPos.y - std::sin(angle) * arrowLen);
	const ImVec2 normal(-std::sin(angle), std::cos(angle));
	const ImVec2 left(baseCenter.x + normal.x * arrowWidth * 0.5f, baseCenter.y + normal.y * arrowWidth * 0.5f);
	const ImVec2 right(baseCenter.x - normal.x * arrowWidth * 0.5f, baseCenter.y - normal.y * arrowWidth * 0.5f);

	dl->AddTriangleFilled(tip, left, right, color);
	dl->AddTriangle(tip, left, right, IM_COL32(0, 0, 0, 200), 1.2f);

	if (!showDistance) return;

	char distBuf[16];
	std::snprintf(distBuf, sizeof(distBuf), "%.0fm", distMeters);
	const float distanceFontSize = std::max(1.f, fontSize - 2.f);
	ImVec2 txtSz = font ? font->CalcTextSizeA(distanceFontSize, FLT_MAX, 0.f, distBuf) : ImGui::CalcTextSize(distBuf);
	ImVec2 txtPos(arrowPos.x - txtSz.x * 0.5f, arrowPos.y + (std::sin(angle) >= 0.f ? 8.f : -8.f - txtSz.y));
	Esp::DrawOutlinedText(dl, txtPos, color, font, distanceFontSize, distBuf);
}

static std::optional<ImU32> GetRolePaletteColour(RobRunReader::PlayerRole role, const PlayerConfig& pcfg)
{
	using RobRunReader::PlayerRole;
	switch (role) {
	case PlayerRole::Robber: return Esp::D2DColorToImU32(pcfg.CriminalColour);
	case PlayerRole::Cop: return Esp::D2DColorToImU32(pcfg.PoliceColour);
	case PlayerRole::Citizen:
	case PlayerRole::Settler: return Esp::D2DColorToImU32(pcfg.CivilianColour);
	case PlayerRole::Hubber: return Esp::D2DColorToImU32(pcfg.HubberColour);
	default: return std::nullopt;
	}
}

void DrawPlayers()
{
	static int drawCount = 0;
	++drawCount;
	if (drawCount <= 3 || (drawCount % 500) == 0)
		DLOG("DrawPlayers #%d", drawCount);

	try {

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const int screenW = (int)display.x;
	const int screenH = (int)display.y;
	if (screenW <= 0 || screenH <= 0)
		return;

	// One snapshot for the whole frame. No DMA reads happen here; bones and
	// positions were resolved by the reader worker.
	const auto snapshot = RobRunReader::GetSnapshot();
	if (!snapshot) {
		RobRunReader::ReportRenderState(false, FLT_MAX);
		return;
	}
	if (snapshot->battleModel > 0x10000 && snapshot->battleEntities > 0x10000 && snapshot->stampUs != 0) {
		const auto renderUs = Perf::StartTimer();
		if (renderUs >= snapshot->stampUs) {
			const auto age = renderUs - snapshot->stampUs;
			Perf::Record(Perf::Metric::SnapshotAge, age);
			static thread_local std::uint64_t lastStaleStamp = 0;
			if (age > 50'000 && lastStaleStamp != snapshot->stampUs) {
				const auto point = Perf::TraceAt(renderUs);
				Perf::TraceInterval(Perf::TraceOp::StalePlayerSnapshot, point, renderUs, 0, nullptr, age);
				lastStaleStamp = snapshot->stampUs;
			}
		}
	}

	Matrix4x4 viewProjection{};
	if (!RobRunReader::ResolveViewProjection(viewProjection, screenW, screenH)) {
		RobRunReader::ReportRenderState(false, FLT_MAX);
		return;
	}

	const int32_t localId = snapshot->localEntityId;
	const Vector3 localPos = snapshot->localPosition;
	const bool haveLocalPosition = !localPos.IsZero();

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const auto& pcfg = ConfigInstance.Player;
	const float fontSize = (float)pcfg.FontSize;
	ImFont* font = ImGui::GetFont();

	// --- pose ---------------------------------------------------------
	// The reader smooths the pose on the worker (EMA over consecutive valid
	// samples) and publishes one immutable snapshot per pass, so the overlay
	// projects exactly the points it is given. There is no render-thread
	// interpolation or extrapolation: extrapolating past the newest sample was
	// what made bones overshoot and spring back every frame.
	thread_local std::vector<std::string> lookingNames;
	lookingNames.clear();

	// Text segments are rebuilt every frame for every player. Keep the buffers
	// (and the joined-line scratch) alive across frames instead of allocating
	// them per entity per frame.
	struct TextSeg { std::string text; ImU32 col; };
	thread_local std::vector<TextSeg> topSegs;
	thread_local std::vector<TextSeg> stateSegs;
	thread_local std::vector<TextSeg> lookSeg;
	thread_local std::string segFull;

	// Per-entity / per-bone render-thread visibility transition state so
	// individual bones (e.g. a peeking forearm) glide smoothly between hidden
	// and visible colours and cover-edge splits slide smoothly along limbs.
	struct BoneVisSmooth {
		float vis = 0.f;
		float split0 = 1.f;
		float split1 = 1.f;
		bool lastStartsVis = false;
		bool lastHasSplit = false;
		bool initialized = false;
	};
	struct EntityVisSmooth {
		std::uint64_t lastFrame = 0;
		float headVis = 0.f;
		float bodyVisRatio = 0.f;
		bool initialized = false;
		std::unordered_map<std::uint64_t, BoneVisSmooth> bones;
	};
	thread_local std::unordered_map<int, EntityVisSmooth> visSmoothMap;
	thread_local std::uint64_t visSmoothFrame = 0;
	++visSmoothFrame;
	const bool skeletonBoneVisCheck = pcfg.SkeletonBoneVisCheck;
	thread_local bool lastSkeletonBoneVisCheck = skeletonBoneVisCheck;
	if (lastSkeletonBoneVisCheck != skeletonBoneVisCheck) {
		for (auto& entry : visSmoothMap)
			entry.second.bones.clear();
		lastSkeletonBoneVisCheck = skeletonBoneVisCheck;
	}

	const float rawDt = ImGui::GetIO().DeltaTime;
	const float dt = std::clamp(std::isfinite(rawDt) && rawDt > 0.f ? rawDt : (1.f / 60.f), 0.001f, 0.10f);
	const float visBlendK = 1.f - std::exp(-dt / 0.090f);   // ~90 ms smooth colour fade per bone
	const float splitBlendK = 1.f - std::exp(-dt / 0.055f); // ~55 ms responsive cover-edge slide

	bool anyEnemyOnScreen = false;
	float nearestOnScreenDist = FLT_MAX;

	for (const auto& ent : snapshot->entities)
	{
		if (ent.entityId == localId)
			continue;
		if (ent.isDead)
			continue;
		const bool isTeammate = ent.IsTeammate();
		if (pcfg.HideTeammates && isTeammate)
			continue;
		const bool visRequested = pcfg.VisCheck || pcfg.WallCheck;
		const bool visChecked = visRequested && ent.visibilityChecked;
		const bool visActive = !isTeammate && visChecked;

		const Vector3 entPos = ent.position;

		const float distF = Distance(entPos, localPos);
		if (haveLocalPosition && (int)distF > pcfg.MaxDistance)
			continue;

		// Filter out local player and near-camera intersecting models:
		// If localEntityId is unresolved (-1), local player has distF ~ 0.
		if (haveLocalPosition && distF < 0.75f)
			continue;

		// Camera proximity filter: entities clipping directly into camera
		if (snapshot->camera.valid) {
			const float camDist = Distance(entPos, snapshot->camera.position);
			if (camDist < 0.50f)
				continue;
		}

		ImVec2 screenPos{};
		const bool projected = Project(viewProjection, entPos, screenW, screenH, screenPos);
		const bool onScreen = projected &&
			screenPos.x >= 0.f && screenPos.x <= (float)screenW &&
			screenPos.y >= 0.f && screenPos.y <= (float)screenH;

		if (!onScreen)
		{
			if (pcfg.EspEnabled && pcfg.OffscreenArrows && snapshot->camera.valid)
			{
				ImU32 offCol = isTeammate
					? Esp::D2DColorToImU32(pcfg.TeammateColour)
					: Esp::D2DColorToImU32(pcfg.OffscreenColour);
				if (visActive) {
					offCol = ent.visible
						? Esp::D2DColorToImU32(pcfg.VisibleColour)
						: Esp::D2DColorToImU32(pcfg.HiddenColour);
				}
				DrawOffscreenArrow(dl, screenW, screenH, entPos, snapshot->camera,
					pcfg.ShowOffscreenDistance, distF, offCol, font, fontSize);
			}
			continue;
		}

		if (!isTeammate) {
			anyEnemyOnScreen = true;
			if (haveLocalPosition && distF < nearestOnScreenDist)
				nearestOnScreenDist = distF;
		}

		if (!pcfg.EspEnabled)
			continue;

		const auto role = RobRunReader::RoleIdentity(ent.role, ent.roleName);
		const auto rolePaletteCol = GetRolePaletteColour(role, pcfg);
		const bool geometryByRole = !isTeammate && pcfg.EspByRole && rolePaletteCol.has_value();
		const float maxBoneDist = ent.inVehicle ? 12.0f : 4.5f;

		// Update per-entity and per-bone smooth visibility transitions.
		EntityVisSmooth& visSmooth = visSmoothMap[ent.entityId];
		visSmooth.lastFrame = visSmoothFrame;
		if (visChecked) {
			float fracSum = 0.f;
			int validSegCount = 0;
			for (const auto& seg : ent.bones) {
				if (!IsValidBoneSegment(seg.a, seg.b, entPos, maxBoneDist))
					continue;
				fracSum += std::clamp(seg.visibleFraction, 0.f, 1.f);
				++validSegCount;
			}
			const float rawBodyRatio = (validSegCount > 0)
				? (fracSum / static_cast<float>(validSegCount))
				: (ent.visible ? 1.f : 0.f);
			const float rawHeadVis = ent.headVisible ? 1.f : 0.f;
			if (!visSmooth.initialized) {
				visSmooth.bodyVisRatio = rawBodyRatio;
				visSmooth.headVis = rawHeadVis;
				visSmooth.initialized = true;
			} else {
				visSmooth.bodyVisRatio += (rawBodyRatio - visSmooth.bodyVisRatio) * visBlendK;
				visSmooth.headVis += (rawHeadVis - visSmooth.headVis) * visBlendK;
			}
		} else {
			visSmooth.bodyVisRatio = 1.f;
			visSmooth.headVis = 1.f;
			visSmooth.initialized = false;
		}

		const float hiddenAlpha = std::clamp(pcfg.HiddenAlpha, 0.15f, 1.0f);
		const float entityVisBoost = std::clamp(visSmooth.bodyVisRatio * 2.5f, 0.f, 1.f);
		const float alphaMult = !visActive
			? 1.0f
			: (hiddenAlpha + (1.0f - hiddenAlpha) * entityVisBoost);
		const ImU32 teamCol = Esp::D2DColorToImU32(pcfg.TeammateColour);
		const ImU32 teamBoxCol = Esp::D2DColorToImU32(pcfg.TeammateBoxColour);
		const ImU32 teamSkelCol = Esp::D2DColorToImU32(pcfg.TeammateSkeletonColour);
		const ImU32 nameCol = isTeammate ? teamCol : Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.NameColour), alphaMult);
		const ImU32 distCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.DistanceColour), alphaMult);
		const ImU32 weapCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.WeaponColour), alphaMult);
		const ImU32 roleCol = isTeammate ? teamCol : Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.RoleColour), alphaMult);
		const ImU32 lookCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.LookingColour), alphaMult);
		const ImU32 stateCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.StateColour), alphaMult);
		const ImU32 skeletonCol = isTeammate ? teamSkelCol
			: (geometryByRole ? *rolePaletteCol : Esp::D2DColorToImU32(pcfg.TextColour));

		// Status Ring: Subtle screen-space halo around torso/head centroid when visible (item 8)
		if (!isTeammate && pcfg.StatusRing && ent.visibilityChecked && ent.visible)
		{
			const Vector3 centroid = ent.bonePoints.hasChest ? ent.bonePoints.chest : Vector3(entPos.x, entPos.y + 1.25f, entPos.z);
			ImVec2 screenCentroid;
			if (Project(viewProjection, centroid, screenW, screenH, screenCentroid)) {
				const float pulse = 0.70f + 0.30f * std::sin((float)ImGui::GetTime() * 10.f);
				const ImU32 statusCol = IM_COL32(
					(int)(pcfg.StatusRingColour.r * 255.f),
					(int)(pcfg.StatusRingColour.g * 255.f),
					(int)(pcfg.StatusRingColour.b * 255.f),
					(int)(230.f * pulse));
				dl->AddCircle(screenCentroid, 18.f, statusCol, 0, 1.8f);
			}
		}

		// --- chams ---
		if (pcfg.Chams)
		{
			DrawPlayerChams(dl, ent, viewProjection, screenW, screenH, pcfg);
		}

		// --- skeleton bones + box ---
		bool boxValid = false;
		float minX = FLT_MAX, minY = FLT_MAX, maxX = -FLT_MAX, maxY = -FLT_MAX;

		const bool drawSkeleton = isTeammate ? pcfg.TeammateSkeleton : pcfg.Skeleton;
		const bool skeletonVisActive = skeletonBoneVisCheck && visChecked;
		const ImU32 visCol = Esp::D2DColorToImU32(pcfg.VisibleColour);
		// Hidden bones stay dimmed at HiddenAlpha even when another limb (e.g. forearm) peeks out.
		const ImU32 hidCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), hiddenAlpha);
		const ImU32 visibleBoneCol = (isTeammate || geometryByRole) ? skeletonCol : visCol;
		const ImU32 hiddenBoneCol = geometryByRole ? Esp::ScaleAlpha(skeletonCol, hiddenAlpha) : hidCol;

		for (std::size_t segIdx = 0; segIdx < ent.bones.size(); ++segIdx)
		{
			const auto& seg = ent.bones[segIdx];
			if (!IsValidBoneSegment(seg.a, seg.b, entPos, maxBoneDist))
				continue;

			ImVec2 a{}, b{};
			if (!Project(viewProjection, seg.a, screenW, screenH, a)) continue;
			if (!Project(viewProjection, seg.b, screenW, screenH, b)) continue;

			if (drawSkeleton)
			{
				if (!skeletonVisActive) {
					dl->AddLine(a, b, skeletonCol, pcfg.SkeletonThickness);
				} else {
					const std::uint64_t segKey = seg.id ? seg.id : (static_cast<std::uint64_t>(segIdx) + 1ULL);
					BoneVisSmooth& bs = visSmooth.bones[segKey];
					const bool hasSplit = seg.visibilitySplits[0] < 1.f;
					const float targetVis = hasSplit
						? std::clamp(seg.visibleFraction, 0.f, 1.f)
						: (seg.visible ? 1.f : 0.f);
					if (!bs.initialized) {
						bs.vis = targetVis;
						bs.split0 = seg.visibilitySplits[0];
						bs.split1 = seg.visibilitySplits[1];
						bs.lastStartsVis = seg.startsVisible;
						bs.lastHasSplit = hasSplit;
						bs.initialized = true;
					} else {
						bs.vis += (targetVis - bs.vis) * visBlendK;
						if (hasSplit) {
							if (bs.lastHasSplit && bs.lastStartsVis == seg.startsVisible) {
								bs.split0 += (seg.visibilitySplits[0] - bs.split0) * splitBlendK;
								if (seg.visibilitySplits[1] < 1.f && bs.split1 < 1.f)
									bs.split1 += (seg.visibilitySplits[1] - bs.split1) * splitBlendK;
								else
									bs.split1 = seg.visibilitySplits[1];
							} else {
								bs.split0 = seg.visibilitySplits[0];
								bs.split1 = seg.visibilitySplits[1];
							}
						}
						bs.lastStartsVis = seg.startsVisible;
						bs.lastHasSplit = hasSplit;
					}

					if (hasSplit) {
						// Draw partially occluded bone with a soft feathered gradient
						// across each cover boundary so visibility glides smoothly along limbs.
						const float splits[2] = {
							std::clamp(bs.split0, 0.01f, 0.99f),
							(bs.split1 < 1.f) ? std::clamp(bs.split1, std::clamp(bs.split0, 0.01f, 0.98f) + 0.01f, 0.99f) : 1.f
						};
						auto projAt = [&](float t, ImVec2& outPt) {
							if (t <= 0.f) { outPt = a; return true; }
							if (t >= 1.f) { outPt = b; return true; }
							return Project(viewProjection, Vector3::Lerp(seg.a, seg.b, t), screenW, screenH, outPt);
						};
						constexpr float kFeather = 0.07f;
						float cursorT = 0.f;
						ImVec2 cursorPt = a;
						bool curVis = seg.startsVisible;

						auto drawSpan = [&](float nextT, ImU32 col) {
							if (nextT <= cursorT + 1e-4f) return;
							ImVec2 nextPt{};
							if (!projAt(nextT, nextPt)) return;
							dl->AddLine(cursorPt, nextPt, col, pcfg.SkeletonThickness);
							cursorT = nextT;
							cursorPt = nextPt;
						};

						for (int si = 0; si < 2; ++si) {
							const float sp = splits[si];
							if (sp >= 1.f) break;
							const float prevLim = cursorT;
							const float nextLim = (si == 0 && splits[1] < 1.f) ? splits[1] : 1.f;
							const float fLo = std::max(prevLim, sp - kFeather);
							const float fHi = std::min(nextLim, sp + kFeather);
							const ImU32 fromCol = curVis ? visibleBoneCol : hiddenBoneCol;
							const ImU32 toCol = curVis ? hiddenBoneCol : visibleBoneCol;
							drawSpan(fLo, fromCol);
							drawSpan(sp, Esp::LerpColour(fromCol, toCol, 0.35f));
							drawSpan(fHi, Esp::LerpColour(fromCol, toCol, 0.70f));
							curVis = !curVis;
						}
						drawSpan(1.f, curVis ? visibleBoneCol : hiddenBoneCol);
					} else {
						const ImU32 segCol = Esp::LerpColour(hiddenBoneCol, visibleBoneCol, bs.vis);
						dl->AddLine(a, b, segCol, pcfg.SkeletonThickness);
					}
				}
			}
			minX = std::min(minX, std::min(a.x, b.x));
			maxX = std::max(maxX, std::max(a.x, b.x));
			minY = std::min(minY, std::min(a.y, b.y));
			maxY = std::max(maxY, std::max(a.y, b.y));
			boxValid = true;
		}

		if (pcfg.HeadCircle && drawSkeleton &&
			ent.bonePoints.hasHead &&
			IsValidBone(ent.bonePoints.head, entPos, maxBoneDist))
		{
			const Vector3& center = ent.bonePoints.head;
			constexpr float headRadius = 0.10f;
			ImVec2 sc{}; float sr = 0.f;
			if (ProjectWithRadius(viewProjection, center, headRadius,
					screenW, screenH, sc, sr))
			{
				const ImU32 headCol = skeletonVisActive
					? Esp::LerpColour(hiddenBoneCol, visibleBoneCol, visSmooth.headVis)
					: skeletonCol;
				dl->AddCircle(sc, sr, headCol, 0, 2.f);
			}
		}

		if (!boxValid)
		{
			auto projector = [&](const Vector3& world, float& sx, float& sy) {
				Vector2 screen;
				if (!RobRunReader::ProjectWorld(viewProjection, world, screenW, screenH, screen))
					return false;
				sx = screen.x;
				sy = screen.y;
				return true;
			};
			// Transform position is the character root at the feet; centre the
			// box half a body height above it.
			const Vector3 center(entPos.x, entPos.y + 0.95f, entPos.z);
			ImVec2 mn{}, mx{};
			if (Esp::ProjectWorldAABB(projector, center, 0.35f, 0.95f, mn, mx))
			{
				minX = mn.x; minY = mn.y; maxX = mx.x; maxY = mx.y;
				boxValid = true;
			}
		}

		const bool drawBox = isTeammate ? pcfg.TeammateBox : pcfg.BoxEsp;
		if (boxValid && drawBox)
		{
			ImU32 currentBoxCol = isTeammate ? teamBoxCol : Esp::D2DColorToImU32(pcfg.BoxColour);
			if (geometryByRole) {
				currentBoxCol = (visActive && !ent.visible)
					? Esp::ScaleAlpha(*rolePaletteCol, hiddenAlpha)
					: *rolePaletteCol;
			} else if (visActive) {
				currentBoxCol = ent.visible ? visCol : hidCol;
			}
			Esp::DrawCornerBox(dl, ImVec2(minX - 4.f, minY - 4.f),
				ImVec2(maxX + 4.f, maxY + 4.f), currentBoxCol, 1.5f, 25.f, true);
		}

		// --- snaplines ---
		if (pcfg.Snaplines)
		{
			ImVec2 origin(screenW * 0.5f, (float)screenH);
			if (pcfg.SnaplineOrigin == 1) {
				origin = ImVec2(screenW * 0.5f, screenH * 0.5f);
			} else if (pcfg.SnaplineOrigin == 2) {
				origin = ImVec2(screenW * 0.5f, 0.f);
			}

			const ImVec2 snapTarget = boxValid
				? ImVec2((minX + maxX) * 0.5f, maxY + 4.f)
				: screenPos;

			ImU32 snapCol = isTeammate ? teamCol : Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.SnaplineColour), alphaMult);
			if (visActive) {
				snapCol = Esp::LerpColour(hidCol, visCol, entityVisBoost);
			}
			dl->AddLine(origin, snapTarget, snapCol, 1.2f);
		}

		if (pcfg.AimLines)
			DrawPlayerAimLine(dl, viewProjection, screenW, screenH, ent, pcfg, maxBoneDist, alphaMult);

		// --- head dot ---
		if (pcfg.HeadDot)
		{
			const Vector3 headPos = PlayerHeadPosition(ent, maxBoneDist);

			ImVec2 headScreen{};
			if (Project(viewProjection, headPos, screenW, screenH, headScreen))
			{
				ImU32 headCol = isTeammate ? teamCol : Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HeadDotColour), alphaMult);
				if (visActive) {
					headCol = Esp::LerpColour(hidCol, visCol, visSmooth.headVis);
				}
				dl->AddCircleFilled(headScreen, pcfg.HeadDotRadius, headCol);
				dl->AddCircle(headScreen, pcfg.HeadDotRadius, IM_COL32(0, 0, 0, 180), 0, 1.0f);
			}
		}

		// --- colored text segments ---

		// Pulse multiplier for active state indicators (0.5..1.0 alpha cycle)
		const float pulse = 0.6f + 0.4f * std::sin((float)ImGui::GetTime() * 8.f);
		auto PulseCol = [&](const D2D1::ColorF& c) -> ImU32 {
			return IM_COL32(
				(int)(c.r * 255.f),
				(int)(c.g * 255.f),
				(int)(c.b * 255.f),
				(int)(c.a * 255.f * pulse));
		};
		const ImU32 fireCol = PulseCol(pcfg.FiringColour);
		const ImU32 reloadCol = PulseCol(pcfg.ReloadColour);
		const ImU32 armorCol = PulseCol(pcfg.ArmorColour);

		const float textX = boxValid
			? (minX + maxX) * 0.5f
			: screenPos.x;

		auto drawSegLine = [&](const std::vector<TextSeg>& segs, float y) {
			segFull.clear();
			for (const auto& s : segs) segFull += s.text;
			if (segFull.empty()) return y;
			ImVec2 fullSize = MeasureText(segFull.c_str(), fontSize);
			float cx = textX - fullSize.x * 0.5f;
			for (const auto& s : segs) {
				ImVec2 sz = MeasureText(s.text.c_str(), fontSize);
				Esp::DrawOutlinedText(dl, ImVec2(cx, y), s.col, font, fontSize, s.text.c_str());
				cx += sz.x;
			}
			return y + fullSize.y;
		};

		const std::string roleLabel(RobRunReader::PlayerRoleName(role));
		ImU32 roleBasedCol = nameCol;
		if (!isTeammate && pcfg.NameByRole && !roleLabel.empty()) {
			if (rolePaletteCol)
				roleBasedCol = *rolePaletteCol;
			if (alphaMult < 1.f)
				roleBasedCol = Esp::ScaleAlpha(roleBasedCol, alphaMult);
		}

		// Top: name + clan tag
		topSegs.clear();
		if (pcfg.ShowPlayerName && !ent.nicknameUtf8.empty())
			topSegs.push_back({ ent.nicknameUtf8, roleBasedCol });
		if (pcfg.ShowClanTag && !ent.clanTagUtf8.empty()) {
			const char* prefix = topSegs.empty() ? "<" : " <";
			topSegs.push_back({ prefix + ent.clanTagUtf8 + ">", roleBasedCol });
		}

		float topY = boxValid ? (minY - 6.f) : screenPos.y;
		if (!topSegs.empty()) {
			segFull.clear();
			for (const auto& s : topSegs) segFull += s.text;
			ImVec2 sz = MeasureText(segFull.c_str(), fontSize);
			topY -= sz.y;
			drawSegLine(topSegs, topY);
		}

		// Bottom: weapon sprite + weapon name + distance
		float botY = boxValid ? (maxY + 8.f) : (screenPos.y + 14.f);
		{
			const std::string& weapStr = ent.weaponNameUtf8;
			const bool drawWeaponName = pcfg.WeaponEsp && !weapStr.empty();
			char distBuf[32]{};
			if (pcfg.Distance)
				snprintf(distBuf, sizeof(distBuf), "%.1f m", distF);

			float spriteW = 0.f, spriteH = 0.f;
			WeaponSprites::SpriteInfo sprite{};
			if (pcfg.WeaponSprite && !weapStr.empty()) {
				sprite = WeaponSprites::Get(weapStr);
				if (sprite.srv) {
					spriteH = fontSize + 2.f;
					spriteW = spriteH * ((float)sprite.width / (float)sprite.height);
				}
			}

			// Measure the full bottom line to center it
			float totalW = 0.f;
			if (sprite.srv) totalW += spriteW + 3.f;
			ImVec2 weapSz{};
			if (drawWeaponName) {
				weapSz = MeasureText(weapStr.c_str(), fontSize);
				totalW += weapSz.x;
			}
			ImVec2 distSz{};
			if (distBuf[0]) {
				distSz = MeasureText(distBuf, fontSize);
				if (totalW > 0.f) totalW += 6.f;
				totalW += distSz.x;
			}

			if (totalW > 0.f) {
				float cx = textX - totalW * 0.5f;
				if (sprite.srv) {
					dl->AddImage((ImTextureID)sprite.srv,
						ImVec2(cx, botY), ImVec2(cx + spriteW, botY + spriteH));
					cx += spriteW + 3.f;
				}
				if (drawWeaponName) {
					Esp::DrawOutlinedText(dl, ImVec2(cx, botY), weapCol,
						font, fontSize, weapStr.c_str());
					cx += weapSz.x;
				}
				if (distBuf[0]) {
					if (drawWeaponName || sprite.srv) cx += 6.f;
					Esp::DrawOutlinedText(dl, ImVec2(cx, botY), distCol,
						font, fontSize, distBuf);
				}
				botY += std::max(spriteH, (float)fontSize) + 2.f;
			}
		}

		// State indicators line
		stateSegs.clear();
		if (pcfg.ShowVisibilityTags && visChecked)
			stateSegs.push_back({ ent.visible ? "[VIS]" : "[WALL]",
				ent.visible ? visCol : Esp::D2DColorToImU32(pcfg.HiddenColour) });
		else if (pcfg.ShowVisibilityTags && visRequested)
			stateSegs.push_back({ "[VIS ?]", stateCol });
		if (pcfg.ShowFiring && ent.isFiring)
			stateSegs.push_back({ "[FIRE]", fireCol });
		if (pcfg.ShowReloading && ent.isReloading)
			stateSegs.push_back({ "[RLD]", reloadCol });
		if (pcfg.ShowArmor && (ent.hasArmor || ent.armor > 0.f))
		{
			if (pcfg.ShowArmorValue && ent.armor > 0.f)
				stateSegs.push_back({ "[ARM:" + std::to_string((int)ent.armor) + "]", armorCol });
			else
				stateSegs.push_back({ "[ARM]", armorCol });
		}
		if (pcfg.ShowStamina && ent.stamina >= 0.f)
		{
			const ImU32 stmCol = Esp::D2DColorToImU32(pcfg.StaminaColour);
			stateSegs.push_back({ "[STM:" + std::to_string((int)ent.stamina) + "]", stmCol });
		}
		if (pcfg.ShowAimingTag && ent.isAimingAtLocal)
			stateSegs.push_back({ "[AIMING]", lookCol });
		if (pcfg.ShowKnockedDownTag && ent.isKnockedDown) stateSegs.push_back({ "[KD]", stateCol });
		if (pcfg.ShowKnockedOutTag && ent.isKnockedOut) stateSegs.push_back({ "[KO]", stateCol });
		if (pcfg.ShowSurrenderedTag && ent.isSurrendered) stateSegs.push_back({ "[SUR]", stateCol });
		if (pcfg.ShowHandcuffedTag && ent.isHandcuffed) stateSegs.push_back({ "[HC]", stateCol });
		if (pcfg.ShowRole)
		{
			ImU32 roleTextCol = roleCol;
			if (pcfg.ExpRoleColors && !roleLabel.empty()) {
				if (rolePaletteCol)
					roleTextCol = *rolePaletteCol;
				if (alphaMult < 1.f)
					roleTextCol = Esp::ScaleAlpha(roleTextCol, alphaMult);
			}
			if (!roleLabel.empty())
				stateSegs.push_back({ "[" + roleLabel + "]", roleTextCol });
		}
		if (ent.inVehicle) {
			if (pcfg.ShowInVehicleTag) stateSegs.push_back({ "[V]", stateCol });
		} else if (ent.bonePoints.valid && pcfg.ShowCrouchingTag &&
			Skeleton::LooksCrouched(ent.bonePoints.hasHead, ent.bonePoints.hasPelvis,
				ent.bonePoints.head, ent.bonePoints.pelvis,
				Vector3(ent.position.x, ent.position.y + 1.f, ent.position.z))) {
			stateSegs.push_back({ "[C]", stateCol });
		} else if (ent.isSprinting && pcfg.ShowSprintingTag) {
			stateSegs.push_back({ "[S]", stateCol });
		}
		if (!stateSegs.empty())
			botY = drawSegLine(stateSegs, botY);

		// Looking-at-you detection (skip teammates)
		if (!isTeammate && (pcfg.LookingAtYou || pcfg.LookingAlert) && haveLocalPosition)
		{
			const float dx = localPos.x - entPos.x;
			const float dy = localPos.y - entPos.y;
			const float dz = localPos.z - entPos.z;
			const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (len > 0.01f)
			{
				const float invLen = 1.f / len;
				const float dot = ent.lookDirection.x * dx * invLen
					+ ent.lookDirection.y * dy * invLen
					+ ent.lookDirection.z * dz * invLen;
				if (dot > 0.90f)
				{
					if (pcfg.LookingAtYou) {
						lookSeg.clear();
						lookSeg.push_back({ "[LOOKING]", lookCol });
						botY = drawSegLine(lookSeg, botY);
					}
					if (pcfg.LookingAlert) {
						if (ent.nicknameUtf8.empty())
							lookingNames.push_back("Entity " + std::to_string(ent.entityId));
						else
							lookingNames.push_back(ent.nicknameUtf8);
					}
				}
			}
		}
	}

	// Prune smoothing state for entities absent for > 120 frames.
	if ((visSmoothFrame & 63u) == 0 && visSmoothMap.size() > 64) {
		for (auto it = visSmoothMap.begin(); it != visSmoothMap.end(); ) {
			if (visSmoothFrame - it->second.lastFrame > 120)
				it = visSmoothMap.erase(it);
			else
				++it;
		}
	}

	RobRunReader::ReportRenderState(anyEnemyOnScreen, nearestOnScreenDist);
	if (!pcfg.EspEnabled)
		return;

	if (pcfg.LookingAlert && !lookingNames.empty())
	{
		const WindowPlacement& savedAlert = ConfigInstance.Overlay.AlertWindow;
		if (savedAlert.Saved)
			ImGui::SetNextWindowPos(ImVec2(savedAlert.X, savedAlert.Y), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(280.f, 0.f), ImGuiCond_FirstUseEver);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(34, 26, 28, 235));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 55, 55, 220));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(140, 26, 26, 235));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(180, 32, 32, 240));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);

		ImGui::Begin("Looking Alert", nullptr,
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);

		// Remember where the alert was dragged so it reopens there.
		{
			WindowPlacement& place = ConfigInstance.Overlay.AlertWindow;
			const ImVec2 wp = ImGui::GetWindowPos();
			place.Saved = true;
			place.X = wp.x;
			place.Y = wp.y;
		}

		const ImU32 alertCol = Esp::D2DColorToImU32(pcfg.LookingColour);
		ImDrawList* alertDl = ImGui::GetWindowDrawList();
		ImFont* alertFont = ImGui::GetFont();
		const float alertFontSize = ImGui::GetFontSize();
		for (const auto& name : lookingNames)
		{
			std::string line = name + " is looking at you!";
			const ImVec2 pos = ImGui::GetCursorScreenPos();
			const ImVec2 sz = alertFont->CalcTextSizeA(alertFontSize, FLT_MAX, 0.f, line.c_str());
			Esp::DrawOutlinedText(alertDl, pos, alertCol, alertFont, alertFontSize, line.c_str());
			ImGui::Dummy(sz);
		}

		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(4);
	}

	} catch (const std::exception& e) {
		DLOG("DrawPlayers EXCEPTION #%d: %s", drawCount, e.what());
	} catch (...) {
		DLOG("DrawPlayers UNKNOWN EXCEPTION #%d", drawCount);
	}
}

static bool BeginCompactHud(const char* id, ImGuiWindowFlags extraFlags = ImGuiWindowFlags_None)
{
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(26, 28, 34, 235));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 200, 75, 210));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.f, 8.f));
	return ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing |
		ImGuiWindowFlags_NoNav | extraFlags);
}

static void EndCompactHud()
{
	ImGui::End();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor(2);
}

static void DrawCompactHudLine(ImU32 color, const char* format, ...)
{
	char text[192];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	ImFont* font = ImGui::GetFont();
	const float size = ImGui::GetFontSize();
	Esp::DrawOutlinedText(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), color, font, size, text);
	ImGui::Dummy(font->CalcTextSizeA(size, FLT_MAX, 0.f, text));
}

void DrawMoneyHud(const RobRunReader::Snapshot* snapshot)
{
	const auto& overlay = ConfigInstance.Overlay;
	if (!ConfigInstance.Player.ExpMoneyHud ||
		(overlay.BattleMode && !overlay.BattleModeKeepMoneyHud) ||
		!snapshot || !snapshot->battleModel || !snapshot->battleEntities)
		return;

	ImGui::SetNextWindowPos(ImVec2(20.f, 106.f), ImGuiCond_FirstUseEver);
	if (BeginCompactHud("##MoneyCountHud")) {
		const auto* inventory = snapshot->inventory.get();
		if (inventory && inventory->coinsValid)
			DrawCompactHudLine(IM_COL32(255, 214, 76, 255), "COINS : $%s",
				FormatCash(inventory->coins).c_str());
		else
			DrawCompactHudLine(IM_COL32(191, 209, 235, 255), "COINS : Unavailable");
		if (inventory && inventory->cryptoCoins > 0)
			DrawCompactHudLine(IM_COL32(115, 224, 255, 255), "CRYPTO : %s",
				FormatCash(inventory->cryptoCoins).c_str());
		if (inventory && inventory->bagValuesPartial)
			DrawCompactHudLine(IM_COL32(153, 245, 166, 255), "BAG VALUE : $%s known",
				FormatCash(inventory->inventoryTotalValue).c_str());
		else if (inventory && inventory->bagValuesValid)
			DrawCompactHudLine(IM_COL32(153, 245, 166, 255),
				"BAG VALUE : %s$%s (Cash $%s / Items %s$%s)",
				inventory->bagValuesEstimated ? "~" : "", FormatCash(inventory->inventoryTotalValue).c_str(),
				FormatCash(inventory->inventoryCashValue).c_str(),
				inventory->bagValuesEstimated ? "~" : "", FormatCash(inventory->inventoryItemsValue).c_str());
		else
			DrawCompactHudLine(IM_COL32(191, 209, 235, 255), "BAG VALUE : Unavailable");
		if (inventory && (inventory->equipValue > 0 || inventory->vehicleTotalValue > 0))
			DrawCompactHudLine(IM_COL32(191, 209, 235, 255),
				"EQUIP : $%s  |  VEH : $%s", FormatCash(inventory->equipValue).c_str(),
				FormatCash(inventory->vehicleTotalValue).c_str());
	}
	EndCompactHud();
}

void DrawLootyBayHud(const RobRunReader::Snapshot* snapshot)
{
	const auto& player = ConfigInstance.Player;
	auto& overlay = ConfigInstance.Overlay;
	if (!snapshot || !snapshot->lootyBayVisit ||
		(!player.ShowLootyBayElapsed && !player.ShowLootyBayRemaining) ||
		(overlay.BattleMode && !overlay.BattleModeKeepLootyBayTimer))
		return;

	auto& placement = overlay.LootyBayTimerWindow;
	ImGui::SetNextWindowPos(placement.Saved ? ImVec2(placement.X, placement.Y) : ImVec2(20.f, 248.f),
		ImGuiCond_Appearing);
	if (BeginCompactHud("##LootyBayTimer", ImGuiWindowFlags_NoSavedSettings |
		(Overlay::MenuOpen() ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoInputs))) {
		const ImVec2 pos = ImGui::GetWindowPos();
		placement.Saved = true;
		placement.X = pos.x;
		placement.Y = pos.y;

		const auto time = snapshot->lootyBayVisit->At(GetTickCount64());
		const char* estimate = time.estimated ? "~" : "";
		constexpr ImU32 textColor = IM_COL32(191, 209, 235, 255);
		DrawCompactHudLine(IM_COL32(255, 214, 76, 255), "LOOTY BAY");
		if (player.ShowLootyBayElapsed)
			DrawCompactHudLine(textColor, "%s %s%02u:%02u", time.remainingSeconds ? "Elapsed" : "Observed",
				estimate, time.elapsedSeconds / 60, time.elapsedSeconds % 60);
		if (player.ShowLootyBayRemaining) {
			if (const auto seconds = time.remainingSeconds)
				DrawCompactHudLine(textColor, "Remaining %s%02u:%02u", estimate, *seconds / 60, *seconds % 60);
			else
				DrawCompactHudLine(textColor, "Remaining --:--");
		}
	}
	EndCompactHud();
}

static struct {
	int frame = -1;
	std::weak_ptr<const CollisionBVH::Scene> scene;
	CollisionBVH::SegmentHit hit;
} g_bvhHighlight;

bool HasHighlightedBvhSurface()
{
	return ConfigInstance.Player.ShowBvh && g_bvhHighlight.frame == ImGui::GetFrameCount() &&
		!g_bvhHighlight.scene.expired();
}

bool IgnoreHighlightedBvhSurface()
{
	return HasHighlightedBvhSurface() &&
		RobRunReader::IgnoreVisibilitySurface(g_bvhHighlight.scene.lock(), g_bvhHighlight.hit);
}

void DrawBvhDebug()
{
	if (!ConfigInstance.Player.ShowBvh) return;

	const auto bvh = RobRunReader::GetVisibilityBvh();
	const auto& scene = bvh.scene;
	if (!scene || !scene->valid || scene->nodes.empty()) return;

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const int screenW = (int)display.x;
	const int screenH = (int)display.y;
	if (screenW <= 0 || screenH <= 0) return;

	Matrix4x4 vp{};
	if (!RobRunReader::ResolveViewProjection(vp, screenW, screenH)) return;

	const auto snapshot = RobRunReader::GetSnapshot();
	if (!snapshot) return;
	const Vector3 cam = snapshot->localPosition;
	const float maxDist = (float)ConfigInstance.Player.BvhDrawDist;
	const float maxDistSq = maxDist * maxDist;

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const auto project = [&](const CollisionBVH::Float3& point, ImVec2& out) {
		return Project(vp, Vector3(point.x, point.y, point.z), screenW, screenH, out);
	};
	const ImU32 col = IM_COL32(0, 235, 255, 110);
	int drawnTris = 0;
	constexpr int kMaxDebugTris = 2500;

	for (const auto& node : scene->nodes) {
		if (!node.isLeaf()) continue;
		if (drawnTris >= kMaxDebugTris) break;

		// Skip flat ground/roof leaf slabs so only vertical walls/cover clutter the view.
		if ((node.aabbMax.y - node.aabbMin.y) < 0.25f) continue;

		const float cx = (node.aabbMin.x + node.aabbMax.x) * 0.5f;
		const float cy = (node.aabbMin.y + node.aabbMax.y) * 0.5f;
		const float cz = (node.aabbMin.z + node.aabbMax.z) * 0.5f;
		const float dx = cx - cam.x, dy = cy - cam.y, dz = cz - cam.z;
		if (dx*dx + dy*dy + dz*dz > maxDistSq) continue;

		const std::uint32_t start = node.triStart();
		const std::uint32_t count = node.triCount();
		for (std::uint32_t i = 0; i < count && drawnTris < kMaxDebugTris; ++i) {
			if (bvh.ignoredTriangles && (*bvh.ignoredTriangles)[start + i]) continue;
			const auto& t = scene->tris[start + i];
			const auto e1 = t.v1 - t.v0;
			const auto e2 = t.v2 - t.v0;
			const auto n  = CollisionBVH::cross(e1, e2);
			const float lenSq = n.x*n.x + n.y*n.y + n.z*n.z;
			if (lenSq < 0.02f) continue; // skip tiny debris slivers
			// Skip mostly-horizontal floor/ceiling triangles (|ny| >= 0.70)
			if ((n.y * n.y) >= 0.49f * lenSq) continue;

			ImVec2 s0{}, s1{}, s2{};
			if (!project(t.v0, s0) || !project(t.v1, s1) || !project(t.v2, s2)) continue;
			dl->AddTriangle(s0, s1, s2, col, 1.0f);
			++drawnTris;
		}
	}

	CollisionBVH::SegmentHit hit{};
	if (!RobRunReader::PickVisibilitySurface(bvh, maxDist, hit)) return;
	const auto& triangle = scene->tris[hit.triangleIndex];
	const ImU32 highlight = IM_COL32(255, 197, 65, 255);
	ImVec2 a{}, b{}, c{}, point{};
	if (project(triangle.v0, a) && project(triangle.v1, b) && project(triangle.v2, c)) {
		dl->AddTriangleFilled(a, b, c, IM_COL32(255, 197, 65, 65));
		dl->AddTriangle(a, b, c, highlight, 2.f);
	}
	if (!project(hit.point, point)) return;
	dl->AddCircleFilled(point, 4.f, highlight);
	g_bvhHighlight = { ImGui::GetFrameCount(), scene, hit };
}
