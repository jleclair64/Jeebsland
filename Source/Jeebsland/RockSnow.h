#pragma once

#include "CoreMinimal.h"

class UWorld;

// Snow on the rocks follows the snow on the ground (2026-12-11, owner: "Please check that the rocks that have snow on them are also in
// areas where the ground has snow. I found some rocks that go against this"; their picture: a boulder and two stones snow-white in a
// green summer meadow). The boulders and stones (M_Boulder: SM_BoulderMossy in the forest, the forest floor, the cave mouths and the
// fill; M_Stone: foundation stones, the stone circles, the towns' loose stones) used to paint snow by height above 38-48 m east of
// X 290-330 m, while the ground's own snow (JeebOpen::Snow) stays off the land south of X 350-550 m and breaks up with noise, so rocks
// stood white on green grass. Now each rock carries the ground's snow at its own spot (JeebOpen::SnowOnGround; none under the ground,
// in the caves) in per-instance custom data 0 (instanced meshes) or custom primitive data 0 (single meshes), and the materials
// (Tools/world_material.py) lay snow only as deep as that: none where the ground is bare, some on a bare rock's top in deep snow.
// Looks only (clients); a pure function of each rock's position, so every machine draws the same.
namespace JeebRockSnow
{
	// The rocks' snow amount at a spot (0..1): the ground's snow there, or 0 if Z is well under the ground (caves)
	float At(float X, float Y, float Z);
	// Tags every boulder and stone in the world that has not been tagged yet and logs JEEBROCKSNOW for them; with bCheck every rock
	// (tagged before or not) is counted: the check (0 mismatches expected) and, for the record, how many rocks the old height rule
	// painted white on bare ground. Run at the end of the world build (checked) and every 10 s after (quiet), for meshes made later.
	void Apply(UWorld* World, const TCHAR* When, bool bCheck);
}
