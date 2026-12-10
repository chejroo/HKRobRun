#pragma once

namespace RobRunReader { struct Snapshot; }
namespace RobRunWorld { struct PlotInfo; }

// World-entity ESP: containers, loot, vehicles and grenades. Reads only the
// snapshot produced by RobRunReader::Update; no DMA work happens here.
void DrawWorldEntities(const RobRunReader::Snapshot* snapshot);
void DrawGrenadePrediction(const RobRunReader::Snapshot* snapshot);
void DrawHouseInfo(const RobRunReader::Snapshot* snapshot);
void DrawHouseDetailsContent(const RobRunWorld::PlotInfo& plot, const RobRunReader::Snapshot& snapshot,
	int distance, bool showShelfContents3D = false);
void DrawUnrevealedLootLabels(const RobRunReader::Snapshot* snapshot);
