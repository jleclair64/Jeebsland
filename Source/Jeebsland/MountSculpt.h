#pragma once
#include "CoreMinimal.h"

// (2026-12-11, agent mountain3) Silver Point's mountain as sculpted offline: the bake-off's winning shape (Codex's broken summit with
// ribs, Docs/Bakeoff/codex) plus the village's shoulders (Tools/mountain3_sculpt.js). The sculpt is stored as a change in height over
// the game's own finished ground, Content/Data/SilverSculpt.bin (2 m grid, float32 cm), so SilverMount() still makes the base the
// road, walls, ladders and the Deeps are laid out on, and the grid is zero over the village's pads and lanes, the road and 30 m round
// it, its houses, the Deeps' mouths and the cliff's ladder corridor. Read from the file on every machine, added last of all in
// JeebTerrain::HeightAt (bilinear, the same float maths everywhere), so server and clients build the same ground. Log JEEBSCULPT.
// -NoSculpt turns it off (every machine of a test). Edit the shape in the script and rerun it; no build.
namespace JeebSculpt
{
	void Prepare();                    // KnightGameState::BuildWorld, after JeebSmooth::Prepare (everything placed from the bare ground first)
	void Reset();                      // off until Prepare runs again (BuildWorld's start: a player's machine builds the world twice)
	float Delta(float X, float Y);     // cm added to the ground there (0 before Prepare)
}
