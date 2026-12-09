#pragma once
#include "CoreMinimal.h"

// (2026-12-05, owner: "check the whole map for this type of jagged corner and smooth them out to look more natural") The last pass on
// the ground: wherever the finished height turns sharply across a vertex of the mesh that draws it (a crease the scan -JagScan finds:
// stamp edges, road banks, ridge crests, cone tips), the ground there is relaxed toward its neighbours a few times, so the fold becomes
// a curve. Cliffs and climb faces (a side of 45 degrees or more), water, roads' level benches, towns, building pads, Oak Hill, the
// original square, Steele Creek, the bridge, cave mouths, the Deeps' mouths, Silver Point's village, pads, cliff side and ladders are
// held. One grid on the world's 8 m mesh and one 2 m grid over Silver Point's mountain; worked out once on every machine from the same
// heights (no randomness), so server and clients build the same ground. Log JEEBSMOOTH. -NoGroundSmooth turns it off (every machine).
namespace JeebSmooth
{
	void Prepare();                    // KnightGameState::BuildWorld, after everything placed from the height, before any ground is built
	float Delta(float X, float Y);     // cm added to the ground there (0 before Prepare and while it works)
	void Reset();                      // off until Prepare runs again (BuildWorld's start: a player's machine builds the world twice, and the second build's plans must see the same bare ground as the first)
}
