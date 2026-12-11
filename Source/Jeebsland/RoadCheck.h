#pragma once

#include "CoreMinimal.h"

class UWorld;

// The roads check (2026-12-11, owner: "What's up with the paths sometimes being on steep hills? Please ensure the paths are on mostly flat
// ground and not on the sides of hills like this", with a picture of hillside ground drawn in jagged triangles over a dirt road).
// -RoadCheck (any run, after the world is built; -RoadCheckQuit quits afterwards): logs JEEBROADCHECK lines:
//  - side: every road (JeebTerrain::PathDefs, the bridge deck left out) walked every metre: the side slope of the land across it (the
//    drawn ground 15 m either side of its middle), its grade (10 m along its middle) and the bank rising beside it (highest ground 10 m
//    out over the road); per road and in all, the metres past 15, 20 and 25 degrees of side slope, and the worst places (one per 40 m).
//  - pokes: every point of the road ribbons (APaths, Paths.cpp) and the middle of each of their cells against every up-facing triangle of
//    every other procedural mesh drawn in the world (the ground's chunks and patches, Oak Hill's ground, cave shells...), read from the
//    meshes themselves, not from the height functions: the points where something is drawn 1-200 cm above the ribbon (it shows through
//    the road). PASS at 0 with more than 1 cm.
//  - grass: the meadow's tufts standing more than 40 cm inside a road's edge (only round the camera on a client: the meadow is built there).
namespace JeebRoadCheck
{
	void Run(UWorld* World);
}
