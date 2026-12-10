#pragma once

namespace RobRunReader { struct Snapshot; }

void DrawPlayers();
void DrawMoneyHud(const RobRunReader::Snapshot* snapshot);
void DrawLootyBayHud(const RobRunReader::Snapshot* snapshot);
void DrawBvhDebug();
bool HasHighlightedBvhSurface();
bool IgnoreHighlightedBvhSurface();
