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


## Forest pass (2026-12-08, agent forest)

Owner: "keep going to make it look AAA and more natural". Survey: the 12 open-land views above plus 12 forest views (interiors at
noon, low sun, dawn and night; a wood's edge; 30 m and 60 m aerials; the far west wilds), beside `Docs/TownLab/Refs`.

What read as unnatural, biggest first, and what was done:
1. **The floor of every wood was a mown lawn** (bright grass right up to the trunks, even under red autumn crowns). FIXED: a litter
   skin under the canopy (`AForestFloor` litter, `M_ForestLitter` from `Tools/build_forest_litter.py`): the Spruce Forest pack's own
   forest-floor photo (needles, cones, twigs) sampled twice at unrelated sizes and angles, needles under conifers and leaf litter with
   our fallen-leaf picture under broadleaves (`JeebCanopy` now knows which), moss patches, a ragged dithered rim from four noises, laid
   on the drawn ground in 32 m pieces within 90 m of the camera (55 m on MEDIUM/LOW), never on rock, mud, sand, snow, roads or towns.
   The grass thins more under trees (`jeeb.Grass.UnderTrees` 0.6, was 0.35). Round 1 was orange sand and lay on a rock slope; round 2
   is darker, greyer brown and follows the grass mask. Client only, no collision.
2. **Clean edges**: woods stopped at a line of grown trees, edge bushes only round Oak Hill. FIXED: 5395 young spruces, oaks, aspens
   and saplings in front of 5636 edge trees (`EdgeBand`, own stream after everything else), edge bushes along every wood
   (`jeeb.Bush.WildEdges`, 3437 forest-edge bushes now).
3. **Evenly spaced, same-size trees** (hills read as orchards). FIXED: copses with open gaps (two noises), older and younger stands
   (0.8-1.22x), each tree 0.86-1.18x taller or squatter. `jeeb.Forest.Natural` (build time, same on every machine).
4. **No stones in the woods.** FIXED: 10985 small half-sunk mossy stones (the TownDecor boulder at 0.07-0.32), more in stony patches.
5. **Few logs and stumps in the deep wilds.** More (about 60% more undergrowth rolls, a larger share logs and stumps).
6. **Low sun all one sepia.** The shade now leans cool against the warm light (`jeeb.Look.LowShade`). Subtle in stills.
7. Not done: saturated red/orange crowns at distance (the tree colours belong to the TREES look and the owner's picks); night blue
   (owner-tuned sliders); wind the same everywhere (the trees' sway is in the pack materials).

Pictures: `forest_floor_before_after.jpg` (left before, right after: Oak Hill's west woods, the wilds, the far west),
`forest_aerial_lowsun_before_after.jpg` (30 m over a wood: litter under the crowns and clumped stands; a wood's edge at the low sun).

Checks: smear film (HIGH, 120 fps, camera sliding past a litter patch round a trunk): the dithered rim holds still frame to frame, no
ghosts. Stone close-ups from 2.5 m, four sites, noon and low sun: solid, no cracks, flecks or see-through faces. Tiling: the litter
from 30 m shows ragged patches of different sizes, no grid; it is gone by 90 m. Forest hash the same on a dedicated server and every client run (2789807a; the server looks at the same 2255 wild edge-bush spots).
Frame cost (solo window, editor -game 1280x720, GPU ms, four forest views): litter and stones on / off / on, HIGH 6.69 / 6.73 / 6.77,
LOW 3.39 / 3.37 / 3.41 (nothing past the noise). The woods' new shape (edge trees, clumps, more undergrowth: 29907 tree instances, was
24157) against `-DPCVars=jeeb.Forest.Natural=0,jeeb.Bush.WildEdges=0`: HIGH 6.69 vs 6.47 (+0.2 ms on average, +0.3 to +0.45 in three
of the four views), LOW 3.39 vs 3.35 (+0.04). Litter pieces take 1-1.8 ms each to build on the game thread, at most 2.5 ms a tick.
Open: the litter still a little reddish beside a lone trunk (`jeeb.Floor.LitterLeaf`); LowShade barely shows in stills; distant
saturated crowns; the edge trees cost +0.3-0.45 ms on HIGH in thick woods (fewer would be a build-time change).

### Forest pass round 2 (2026-12-08, from the coordinator's look at the pictures)
- (a) Litter pulled to dark umber and olive (`jeeb.Floor.LitterNeedle` 0.36 0.37 0.32, `LitterLeaf` 0.40 0.37 0.29, LitterLook
  0.65 0.4 0.5 0.42 0.45; the leaf-card picture a browner 0.26 0.19 0.10). Reads brown now, not terracotta.
- (b) Red trees a deep russet (`jeeb.Trees.DzRed` 0.30 0.055 0.018, was crimson-magenta 0.3418 0.0113 0.0347) and aerial perspective
  from 120 m (`jeeb.Look.AerialStart` 0.12, was 0.3; `jeeb.Look.Aerial` 24, was 18.35): far woods calm toward the sky.
- (c) Low sun: the shade grade keeps green (`jeeb.Look.LowShade` gain 0.90 1.03 1.10) and the sky fill is cooler and 18% stronger at
  the low sun (`jeeb.Look.LowFill`, new). In stills of an open meadow the change is small (the meadow is all sunlit): still
  golden-mustard; try `jeeb.Look.LowShade 2` / `jeeb.Look.LowFill 2` live if it should go further.
- (d) Under trees the grass thins more (`jeeb.Grass.UnderTrees` 0.85), so fewer sunlit yellow tufts and more floor show; grass in sun
  flecks at a wood's edge is still bright (the grass pack's colour, not touched).
Picture: `forest_round2_after.jpg` (the wilds' floor; the red trees over Oak Hill at noon; the meadow at the low sun; 60 m over the
valley at the low sun). No frame-cost change expected (colours, light and fewer grass tufts); forest hash unchanged (2789807a).
