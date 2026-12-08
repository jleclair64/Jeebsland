# Nature pass (2026-12-07/08, agent lights)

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
5. Later list, second pass (2026-12-08): rapids and foam, one or two waterfalls, valley morning mist, light shafts through the
   canopy, birds (results under Status 5-9). Still later: ambient sound (no system exists; Frogs.cpp is the only sound), more
   tree species, a hand-made waterfall set piece.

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
5. **Rapids**: built and on (`nature_rapids_before_after.jpg`, left `jeeb.Water.RapidFoam 0`, right as built, main river NW of
   Oak Hill). White water streaks down the middle of narrow reaches and below the main river's spring, calm at the banks; ripples run
   faster there. 429 of 10449 water points carry rapids. Smear film (HIGH, 120 fps, camera moving along the bank): the foam stays crisp,
   no ghost copies. Tiling: near patches of different sizes, mid (40 m) streaks along the flow,
   far invisible; no grid. Owner to judge: the near foam reads a little blotchy (`jeeb.Water.RapidFoam` 0.5-2 to try).
6. **Valley morning mist**: built and on (`nature_mist_before_after.jpg`: top from 60 m over the valley at phase 0.66, bottom Oak Hill's
   river bridge; left off, right on). It lies in the valleys while the hills stand out, and burns off as the sun climbs past ~15 degrees.
   Owner to judge the thickness (`jeeb.Mist.Density`, 0.12).
7. **Light shafts**: the sun's shafts had never drawn (`sg.PostProcessQuality` 1 turned `r.LightShaftQuality` off); HIGH draws them
   again, and under the canopy at a low sun they are strengthened. Two rounds: the result is still subtle
   (`nature_shafts_before_after.jpg`, left off, right on: hard to tell apart in a still). Real shafts through leaves need volumetric fog
   (off for frame time) or a cheap fake: billboard beams placed in clearings facing the sun. Owner to say if it is worth it.
8. **Birds** (third pass, 2026-12-08, agent water): our own model, made in Blender (`Tools/bird_build.py`, `Tools/BuildBirds.ps1`,
   `/Game/Birds`: SM_BirdFly wings out, SM_BirdPerch folded on its legs, 1.4k triangles each; M_Bird beats the wings in the material
   by the vertex alpha). Jackdaw-like crows (34 cm, 70 cm span) and, every other flock, small brown songbirds (0.55 size, faster beat).
   20 flocks (14 wild, one over each town), 133 birds; they wheel, come down on paths, open level ground or roofs (towns more often),
   hop and peck, and scatter from the camera or the pawn within 12 m. Close-ups from all sides (`jeeb.Birds.Test 3`, the model stand)
   show no broken triangles; the crows read as glossy cartoon crows (`nature_birds_model.jpg`). Meshy credits spent: 0 (the community library had only perched crows).
9. **Waterfall** (third pass, the set piece; on, `jeeb.Fall.Show 1`; `nature_waterfall_before_after.jpg`). Built from a measurement of the
   cliff face at the finder's site (82081, 44974): a spring pours from a rock cleft 16 m up the 40 m face and falls free to a foaming pool
   with spray and mist. Three layers (main sheet, thinner veil in front, a side spill from a notch 2.5 m lower), streaks that fall with
   the water (speeding up and stretching), ragged sides, upright rock ribs sunk into the face, pool stones. Three rounds: round 1 a
   cascade down the whole face (rocks like stuck-on potatoes), round 2 the free fall (a stone lintel read as a doorway, shelf-fungus
   slabs), round 3 the cleft and ribs. Owner to judge: the curtain is a fairly even comb of white stripes close up, and the two cheek
   rocks are smooth ovals; a hand-sculpted rock notch (Blender or Meshy) would be the next step, not more tuning.
10. **Shores**: a damp dark band on the banks just above the water (209 deferred decals down 5.2 km of river, one over the lake;
   `jeeb.Water.Wet`, `jeeb.Water.WetHeight` 28 cm); subtle on the muddy banks. Lapping shore foam is built but off
   (`jeeb.Water.Foam 0.6` to try): like the owner's 2026-11-21 foam it draws a pale straight line along the water mesh's outer edge;
   needs an edge fade in the river mesh (WorldTerrain, not this agent's file). Rapids (item 5) round 3: finer streakier small foam and
   softer edges; still reads blotchy near; the real fix is a streak picture in the channel's own along/across UVs.

Third pass frame cost (solo window, editor -game 1280x720 HIGH, GPU ms): waterfall view 5.11 on / 4.94 off / 5.08 on again (about
+0.15 ms, 17 draws), rapids bank with the wet band 4.51 / 4.50 off (none), town meadow with the test flock 6.58 / 6.65 birds off (none).
Smear films (HIGH, 120 fps, camera turning and sliding): the curtain, the rapids and the flock stay crisp, no ghost copies.

Frame cost (solo window, editor -game 1280x720 HIGH, GPU ms, all five additions on / off / on over four views): fern bed 6.70 / 6.79 /
6.91, rapids 5.82 / 5.87 / 5.85, valley at dawn 5.36 / 5.40 / 5.46, under trees facing a low sun 6.77 / 6.74 / 6.85: no cost beyond the
noise (about 0.1 ms). Switching RapidFoam to 0 keeps the shader's extra samples, so the rapids' shader cost (two foam samples on all
river water) is in both numbers. Client build: ferns 1.1 s, rapids 36 ms, waterfall finder 0.05 s, birds under 10 ms.

