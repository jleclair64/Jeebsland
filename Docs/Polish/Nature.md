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
   BuildFine): the wall snapping stretched a cell on the pillar to 2-4x its size, one big flat face. Cells past 2x now ease back
   with the anti-fold pass, and small isolated pillar tops are lowered into uneven crowns. `-OldSpireTops` compares.
5. Later, not built (no assets or systems yet): rapids/foam/waterfalls on the rivers (needs a river slope model and a foam
   material on breaks), birds and ambient sound (no ambient sound system exists; Frogs.cpp is the only sound), valley mist at
   dawn (the height fog's second layer), real light shafts (volumetric fog is off for frame time), more tree species.

## Status (end of the pass)

1. **Ferns**: built and on by default. About 108k instances (69k lady, 38k shield) in two HISMs, built in 1.1-1.9 s at load on clients
   (was 7.8 s before the road check per 10 m cell and the cached grid heights; `JEEBFLOOR time` logs each part). Pictures:
   `nature_ferns_before_after.jpg` (left without, right with: Oak Hill's north woods, an autumn wood, the wilds), `nature_fern_close.jpg`
   (1-1.5 m, several sides, noon and low sun: no cracks, holes or white flecks). Smear film (HIGH, 120 fps, camera sliding and turning
   past a bed, `bash Tools/floor_lab.sh film`): the fronds stay single and crisp. Tiling: beds of different sizes from two unrelated
   noises, no grid at 6 m or 25 m; they end at 32-40 m so nothing far. Frame cost: no solo window could be had (three other agents
   ran all evening); on a quiet shared run one view switched on/off/on measured about +0.05 ms GPU, and four views off/on/off were
   within the noise. An earlier on-then-off run read +5 ms, an ordering artefact (see ReviewLessons). A solo measurement is still owed.
   First tint was a neon lime; now an olive green from the palette.
2. **High haze**: fixed (`nature_aerial.jpg`: the 2026-12-06 survey's white 200 m view, then clear-day views from 200 m, 100 m and
   300 m over Silver Point). The survey's white-out was a storm day's fog (the camera above 190 m of world height); the high haze
   itself is now much lighter.
3. **Water**: fixed (`nature_water_before_after.jpg`): the reflection streaks along the wind instead of breaking into cells. The
   reflection's jagged edges (half-resolution screen reflections) are still there.
4. **Spire facet**: fixed in round 2 (`nature_spire_before_after.jpg`, left `-OldSpireTops`): round 1 (crowning pillar tops) missed it;
   a measurement of the shelves showed the facet was a stretched cell, and capping the stretch took the flat pale face away. A few
   hundred cells eased across all the walled patches (the sea cliffs too; JEEBREWORK "stretched" counts per patch).
