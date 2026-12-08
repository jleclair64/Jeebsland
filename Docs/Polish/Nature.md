# Nature pass (2026-12-07, agent lights)

Owner: "keep working to make the game more like Skyrim for the nature stuff ... like a AAA game". Skyrim's richness (layered forest
floors, varied trees, rushing rivers, misty valleys, vistas, meadows, light shafts, life) in our art direction (Breath of the Wild
meets Overwatch; grass leans realistic). Follows `OpenWorld.md` (the 2026-12-06 pass) and closes three of its open items.

Survey: 10 views (a rock slope NE of Oak Hill, a wilds forest, the meadow, the river by Oak Hill, the far hills, the spire facet, a
200 m aerial, low-sun repeats, the water close up). Tool: `bash Tools/nature_shots.sh NAME [survey|water|spire|aerial|<eyes>]`,
contact sheets with `Tools/nature_sheet.ps1`.

## Ranked plan

1. **Bare forest floor** (biggest gap with Skyrim). Under the trees the ground was grass and nothing else: the wilds have 14731
   trees and 1213 undergrowth pieces, no pack in the project holds a fern, the Filler logs and shrubs were judged too cartoony
   (2026-11-18). BUILT: `AForestFloor` (ForestFloor.cpp) scatters two made ferns (lady and shield fern, `Tools/BuildFerns.ps1`,
   Blender + a painted frond picture, /Game/Ferns, M_Fern) under every canopy JeebCanopy knows, in beds from two noises at
   unrelated sizes. Visual only, clients only, deterministic per 2.5 m cell. Live: `jeeb.Floor.Density`, `Reach`, `FernTint`,
   `FernTintB`, `Shadows`.
2. **White-out from 200 m up** (OpenWorld.md item 8). FIXED: the always-on high haze (Tuning [Weather] HighHaze 0.15, owner
   2026-12-02: nobody sees across the whole map from Silver Point's height) mixed its density in a straight line towards the
   storm's: ten times the valley haze, so looking down was a white wall. It mixes in orders of magnitude now (about twice the valley
   haze, laid even through its height), so the far land fades but the valleys show. `jeeb.Weather.HighHaze` tries strengths live.
3. **Blotchy water** (OpenWorld.md item 5). New method, not new values: the ripple normal T_WaterN had crests running every way
   (spread 0.85 rad) and M_Water crossed its two samplings at 90 degrees, which boxed the sky's reflection into jagged cells. Now
   the crests run in a narrower spread (0.45, NORMAL_VERSION 2) and the two samplings cross at 35 degrees, so the reflection
   streaks along the wind like real water.
4. **Flat pale facet on the spire NE of Silver Point's cliff** (OpenWorld.md item 7). FIXED at the source (WorldTerrain.cpp
   BuildFine): a pillar top in the walled 2 m patch (a few points with a drop on every side) was snapped out to the drop's lines
   into one flat 4-6 m square. Such tops are now lowered into an uneven crown. `-OldSpireTops` compares.
5. Later, not built (no assets or systems yet): rapids/foam/waterfalls on the rivers (needs a river slope model and a foam
   material on breaks), birds and ambient sound (no ambient sound system exists; Frogs.cpp is the only sound), valley mist at
   dawn (the height fog's second layer), real light shafts (volumetric fog is off for frame time), more tree species.

## Status

(see the end of the pass)
