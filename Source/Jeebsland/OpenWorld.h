#pragma once

#include "CoreMinimal.h"
namespace JeebTerrain { struct FLadder; }

// The open world outside Oak Hill and its hills (owner, 2026-11-21: "I want the mountains into the north to be twice as tall, and I want
// them to have snow ... add roads and trees to the rest of the map ... For the towns, just place a house where we will eventually build
// the towns as a placeholder ... review the topography of the map outside oak hill and redo it. I want it to look something like the
// skyrim and hogwarts and breath of the wild topography"). Docs/OpenWorldPlan.md has the research and the plan.
//
//  - The land: one grid over the whole world on the 8 m ground mesh's own points, added to the land like JeebHills (Terrain.h HeightAt).
//    North of Oak Hill's hills the old 48 m range is replaced by one about 100 m tall with rounded summits, saddles, spurs, foothills and
//    a broad trough where the river runs; elsewhere outside the hills, rolling country. Slopes are cut to 35 degrees except a few rock
//    bands (climbable), convex places are eased so nothing ends in a point. Zero in Oak Hill, the hills round it and Steele Creek, the
//    original square and the level town sites.
//  - The roads: from the forest roads' ends on to Silver Point and Anchorage, Steele Creek to Birch Grove, Birch Grove to Palmer Square
//    and north to the river; a least-climb search over the finished ground, levelled to 5 degrees with banks. JeebTerrain::PathDefs makes
//    them ordinary forest roads.
//  - Where woods grow (Woods), where snow lies (Snow), when it snows (Snowing), the placeholder town sites (Sites).
// Everything is worked out once from fixed numbers, the same on the server and every player's machine: log JEEBOPEN (hashes).
namespace JeebOpen
{
	constexpr float PeakTop = 10000.f;     // cm: about the height of the tallest summit (the height rules for trees and snow are shares of it)
	constexpr float SnowFrom = 4500.f, SnowTo = 7500.f;   // cm: where snow starts to lie in patches, and where it is solid (M_Ground: Tools/world_material.py)
	// (2026-12-11) how strongly the roads between the towns (and the forest roads round Oak Hill: OakForest.cpp) shun a hillside's side slope
	// when they are routed: a step costs RoadSideK x the slope across it squared (tan) on top of its length and climb. -OldRoads: 0 (the
	// routes before); -RoadSideK=N tries another weight (test runs only: every machine must use the same, or the worlds differ).
	float RoadSideK();
	constexpr float Treeline = 0.64f;      // of PeakTop: no trees above (ragged by noise)

	// cm added to the land at a point (from the grid, laid flat across the world mesh's triangles so it adds nothing the 8 m ground can't draw)
	float Offset(float X, float Y);
	// (2026-12-11, agent landforms) 0 .. 1: the scree apron under one of the range's rock bands (OpenWorld.cpp Bands; GroundMask.h paints it stone)
	float CliffScree(float X, float Y);
	// Builds the grid and the roads now (BuildWorld calls it on the game thread, after JeebHills::Prepare) and logs JEEBOPEN
	void Prepare();
	// Logs the finished ground's heights and slopes and each road's length and steepest climb; after the world's ground exists
	void LogStats();
	// The new roads' centre lines (a point every 60 cm). Never calls JeebTerrain::PathDefs.
	const TArray<TArray<FVector2D>>& RoadLines();

	// 0 .. 1: how wooded the land is at a point before height, water and roads are counted (0.03 open plain with the odd lone tree, about
	// 0.5 intermittent groves, 1 deep forest)
	float Woods(float X, float Y);
	// 0 .. 1: how much snow lies on ground at height Z whose normal's Z is Up (as M_Ground paints it, without its fine noise)
	float Snow(float X, float Y, float Z, float Up);
	// the same before it is clamped (under 0 none, over about 0.8 solid): AWorldTerrain gives it to M_Ground in the ground's second UV, which adds its fine noise
	float SnowRaw(float X, float Y, float Z, float Up);
	// 0 .. 1: the snow on the world's ground at a spot (Snow at the ground's own height and slope)
	float SnowOnGround(float X, float Y);
	// cm a character's drawn body sinks into the snow when its feet stand at Feet on the open ground (0 off the snow, in the air, on
	// rock or roofs); a pure function of the position, so every machine draws the same (2026-11-22, owner: feet sink into the snow)
	constexpr float SinkDepth = 6.f;   // (13 until 2026-12-06: the owner saw the troll "step through the floor at Silver Point"; measured 12 cm sunk there, his toes 4 cm under the drawn ground)
	float SnowSink(const FVector& Feet);
	// 0 .. 1: the weather of a moment of the shared clock (AGameStateBase::GetServerWorldTimeSeconds): 1 a storm day, 0 blue skies; one per game day
	float Snowing(double ServerSeconds);   // (2026-11-26: one weather per game day, see OpenWorld.cpp)
	float StormAlt(float Z);   // 0 .. 1 by the camera's height: the storm is on the mountain tops only

	// The towns still to be built: a placeholder house each, and the name shown on walking in
	struct FSite { const TCHAR* Name; FVector2D Pos; float Radius; FVector2D House; float HouseYaw; };
	const TArray<FSite>& Sites();

	// ---- Silver Point's mountain (2026-11-27, agent mountain; owner: "up on a mountain ... unusually high for that area ... one side of the
	// mountain to have a steep cliff drop off, and the other side to have a winding road leading to the top"). OpenWorld.cpp, log JEEBMOUNT.
	// A peak 175 m high (the land round it tops out near 90 m) round the village, laid over the ground last (Terrain.h HeightAt):
	// a broad top with gentle rolls (level under the buildings, the plaza and every door), steep natural slopes, a sheer stepped cliff with
	// two ledges on the side away from the road (the 2 m walled ground, as the sea cliffs), and a road of four legs and three hairpins from
	// the Oak Hill road's foot up to the high street. The grid (Offset) does not see it, so every older shape and hash stays.
	FVector2D SilverMid();
	float SilverWayIn();                            // radians: the bearing (from the middle) the road comes in on (2026-12-08)
	constexpr float SilverTop = 23000.f;   // cm: the summit's level (the village; 125 m until round 2, 175 m until round 4, 2026-11-28)
	constexpr float SilverReach = 46500.f; // cm from the middle: nothing changes further out
	float SilverMount(float X, float Y, float H);   // the ground H with the mountain
	float SilverMountW(float X, float Y);           // 0 .. 1: how much of the ground there is the mountain's
	bool SilverOnLedge(float X, float Y);           // on one of the cliff's ledges, 1.5 m or more from both edges (pines grow there)
	bool SilverWallsAt(float X, float Y);           // the fine ground may draw stone walls here (off the mountain, or on its cliff side)
	bool SilverRoadUnsnapped(float X, float Y);     // (2026-12-11) within 14 m of the mountain road: the fine ground's points stay on their grid there (no drop snapping), so the bench, its cut and fill are drawn as the height says
	const TArray<FVector2D>& SilverRoadLine();      // the mountain road's centre line (60 cm), foot to the village; empty if none
	struct FSilverHouse { FVector2D Pos; float FaceYaw = 0.f, Radius = 0.f; bool bWizard = false; };
	void SilverRoadHouses(TArray<FSilverHouse>& Out);   // the houses along the mountain road (2026-11-28)
	bool SilverOnPad(float X, float Y, float Margin);   // on one of their level pads, or within Margin of it
	void SilverPadWalls(TArray<FTransform>& Out);       // (2026-12-07) the low dry-stone walls along the pads' falling edges: SM_WallStone pieces, pivot at the foot
	void SilverPrepare();                           // works it out now (from Prepare), with the summit's rolls
	void SilverReset();                             // (2026-12-09) its wear and pit fill off, at the start of every world build: plans are worked out on the bare ground
	void SilverLogStats();
	// (2026-11-29) the ladders up the cliff, ledge to ledge: found by SilverLadderPrepare (KnightGameState, after the Deeps are placed and
	// before any ground is built), climbed like every other ladder, drawn by AOpenWorld; SilverLadderClear is how far a spot is from the
	// nearest one's line (the cliff's stone is left smooth behind it, and no pine grows at its foot or top)
	const TArray<JeebTerrain::FLadder>& SilverLadders();
	void SilverLadderPrepare();
	float SilverLadderClear(float X, float Y);
	// (2026-11-29) the northern range's ridgelines and gullies, laid over the finished ground (OpenWorld.cpp, log JEEBNORTH): NorthPrepare
	// after the caves are placed; -NoNorthRidges leaves the range as it was
	void NorthPrepare();
	float NorthAlps(float X, float Y, float H);
	// The summit's own weather, one schedule from the shared clock so every machine agrees: fog and snowfall each come and go, never
	// together, with clear spells between (0 .. 1 each)
	void SilverWeather(double ServerSeconds, float& OutFog, float& OutSnow);
	// (2026-12-11, agent landforms) -ValleyCheck (test builds): cross-sections through the six tightest free bends (JEEBVALLEYX lines:
	// crossing depth, each side's meadow width, bank-exit and climb grades) and camera spots for pictures (JEEBVALLEYEYE)
	void ValleyCheck();
}
