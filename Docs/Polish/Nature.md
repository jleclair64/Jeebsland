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
8. **Birds** (water round 2, 2026-12-08): Meshy models with their own painted textures (`nature_birds_model.jpg`): a glossy crow in
   flight made for us (picture 4 credits + image-to-3D 15 = 19 credits), a perched crow, a colourful songbird in flight and a perched
   house sparrow from the CC0 community library (`Art/Birds/Sources.md`). `Tools/bird_meshy.py` turns, trims (4-5k triangles), sizes
   them and writes the wing beat into the vertex alpha; `Tools/bird_import.py` makes `M_BirdTex` and one instance each. Flap, landing,
   pecking and scattering unchanged. Round 1's Blender bird (clay-black body, wire wings) is gone. Cost: +0.05 ms GPU with a flock in view.
9. **Waterfall** (set piece, 2026-12-08; **shown by default** now, `jeeb.Fall.Show 0` hides it; `nature_waterfall_setpiece.jpg`
   left before / right after at 20 m, noon and low sun; `nature_waterfall_views.jpg` 60 m, 5 m, chute, 45 m from above). Four rounds of
   tuning a noise curtain fitted to the bare cliff failed at 20 m, so the method changed: `Tools/fall_rock.py` (Blender, about a minute)
   sculpts the rock as a signed distance field round the drawn ground and lays the water along the channel cut in it. A spring from a
   cleft high on the slope runs down a chute with one small step, over a rounded lip as a 6 m fall into a basin on a jutting ledge, then
   two strands of unequal width from notches in the ledge into the foaming pool (spray ring, mist). The rock hugs the cliff and is
   painted with the ground's own stone, chiselled into flat tilted cells (crisp edges, no boulders); cell borders are blended and the
   field blurred one voxel, which removed the sawtooth edges the first close-ups showed. Checks: 20 m and 60 m views read as a natural
   two-tier fall; close-ups at 1-3 m, noon and low sun, show no shattering, holes or flecks; smear film (HIGH, 120 fps, camera sliding
   and turning past both tiers) stays single and crisp; 462 water points: none inside the rock. Frame cost (solo, HIGH, on/off/on, GPU):
   +0.28 ms at 20 m, +0.22 at 60 m, +0.09 at 5 m (about 0.2-0.28 M more triangles). Deterministic: built from committed files
   (`Content/Data/FallRock0.bin`, `FallPiece0.csv`); terrain untouched, no terrain hash changes. Still weak: the chute's water is a flat
   pale ribbon seen from above; the upper fall's top edge is straight; the rock has no collision (clients only), so you can walk into
   its ledges; seen from right under the fall the rock is plain.
   **Finish (2026-12-08):** (a) *Solid rock on every machine.* `fall_rock.py` now also writes `Content/Data/FallCol0.bin`, the rock
   cut to 6000 triangles (from 70k; half the surface within 1.4 cm of the drawn rock, 99% within 5 cm, the worst 10 cm), run alone with
   `-- colonly`. `AWaterfalls` is now spawned on the server too and builds only that hidden, climbable (`JeebClimb`) solid there; players
   build it plus the look. Its places, rounded to the centimetre, go into the hash: server and player both log `JEEBFALL solid ...
   hash=cadbdca1` and `built ... hash=f9c83d18` (`Tools/fall_net.sh`; the built hash was 02c0ec3f before, changed by the solid).
   Scripted walk (`Tools/fall_walk.sh`, 22 points): round the pool along the ledge foot, onto the ledge top, across its basin and off
   the front, up the low east rock and from the pool into the ledge, plus down the chute from above its step: all 18 legs reach their points, nothing stuck or under the ground. Pictures of the knight on the ledge top, the chute
   wall, the low rock and in the pool by the ledge: `nature_waterfall_solid.jpg`. (b) *Chute water* (`water_material.py`, M_Waterfall
   only): above the lip the sheet is dark slate water, deeper in the middle, with the rapids' streak picture laid in its own across/down
   coordinates, scrolling at 2.2 and 3 m/s, and white where it breaks over the step; less opaque, so the rock shows through at its sides.
   (c) *Rounded lip:* the upper fall's top follows the lip: the edge bows forward in the middle and droops at the sides, each column
   starting a little apart, thinner and more see-through at the sides. Before/after (20 m, 60 m, from above, 5 m at the lip):
   `nature_waterfall_finish.jpg`. Smear film (HIGH, 120 fps, moving camera, 20 m, lip and chute from above): single and crisp. Cost
   (solo, HIGH, GPU, 20 m, on/off three times each): 4.89 vs 4.64 ms, **+0.25 ms** (was +0.28; the chute's extra samples are paid by the
   thinner sheet). Still wrong: from the pool at 5 m the wide strand starts at a straight edge (the flat sill of its notch in the rock,
   not the water); the upper fall's shoulders are a little boxy at 20 m; a small pale jug-like prop sits on the rock right of the lip in
   low sun (unidentified, it was inside the rock before); from the ground at 60 m trees hide the fall from both spots tried, so the 60 m row is from a raised spot (after) beside the old 60 m view (before, another spot).
   (d) *Finish round 2 (2026-12-09, `nature_waterfall_lip.jpg`: 20 m noon, pool 5 m, 60 m bank; left before, right after):*
   the notches' flat sills are now worn bullnose lips (Tools/fall_rock.py `notch_lip`: dipped in the middle, wavy along the edge,
   rounded over a 30 cm radius, with a groove under them; the chisel and the bedding grooves are kept off the lip) and the strands hug
   them before falling. The upper fall's boxy shoulders came from both sides of the sheet swelling together 1.5-2.5 m below the lip;
   now each side wanders on its own, half as much (Python and Waterfalls.cpp). The "jug" was a 38 x 33 x 44 cm loose chip of rock
   (43 corners) on the cliff right of the lip: fall_rock.py's "drop loose pieces" step was a comment with no code; it now drops every
   island under 500 corners from the drawn rock and the solid. View: two deterministic lanes from the river banks 60 m downstream
   (worked out from the river's line, logged as `JEEBFALL keep clear: view lanes from ...`) plus the rock's own footprint
   (`cover` line in FallPiece0.csv) keep trees, wild bushes, ferns and mossy stones off through JeebCaves::CoveredSolid;
   `-FallNoClear` (non-Shipping) shows the old forest. Hashes: JEEBFALL solid ea7a97b5 (was cadbdca1), built ca59fe63 (was f9c83d18),
   matching on a server and a player (`Tools/fall_net.sh`; forest hash matches too); JEEBFOREST fea51b62 unchanged. The banks 60 m downstream turned out to be open already (no trees or bushes in the lanes,
   22 ferns go): last round's hidden 60 m views were from guessed spots inside the forest, so the lanes only keep the view open.
   Walk test (`Tools/fall_walk.sh`): all 22 legs end within 1.5 m, no STUCK or UNDER-GROUND. Smear film (HIGH, 120 fps, moving
   camera, 20 m and lip): crisp. Cost (solo, HIGH, GPU, interleaved old/new twice, 20 m view): 4.87 vs 4.86 ms, no change.
   Still wrong: from the 60 m banks the fall is small in the frame (a 6 m drop) behind a wide pool.
10. **Shores and rapids** (water round 2): the river sheets now carry the channel's own coordinates (UV0: across and down the river,
   restarting only where its middle is calm, as UVs are half floats) and their outer ring (UV1.x; WorldTerrain.cpp, a small commented
   change). Shore foam fades out on that ring, so the pale straight line along the sheet's edge is gone; the lapping foam is back on
   (`jeeb.Water.Foam 0.6`). The rapids' white water is now mostly a streak picture laid down the channel, running downstream at
   2.2-3 m/s (`nature_rapids_streaks.jpg`): streaks instead of cloud blobs. Damp bank band as before (`jeeb.Water.Wet`).
   Cost (solo, HIGH, GPU): the rapids bank 4.59 ms (4.51 before the streak samples: about +0.1).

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
6. **Low sun all one sepia.** The shade now leans cool against the warm light (`jeeb.Look.LowShade`). Subtle in stills. (Superseded 2026-12-08: the cause was the sun reddened twice; fixed at the source and LowShade/LowFill set to 0, see `Docs/Polish/Light.md`.)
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

## River banks and the second waterfall (2026-12-11, agent water)
Owner: "The river banks are too straight. Please adjust so it looks more like a real river. Please reference the shape of real rivers and
other rivers in video games" and, at the Frozen North's rock face, "Can we add a waterfall here?"

- **What real rivers (and BotW's Hyrule Ridge / Witcher 3 / RDR2 rivers) do that ours didn't:** width changes all the time, the two banks
  never run parallel, the outside of a bend is cut steep and the inside is a shallow gravel slope, gravel bars split wider reaches, mouths
  flare into the lake or sea. Now each bank has its own line (three noise scales, bend bias), a small ragged edge, cut and point-bar
  profiles, up to two gravel bars per river, flared mouths; the east branch opens into Anchorage's bay instead of ending square on the beach.
  Banks are drawn on 2 m ground (the pale 8 m sawtooth along them is gone). `water_banks_above_before_after.jpg` (90 m up: the main river,
  Steele road, the bay mouth; left before, right after), `water_banks_eye_level_before_after.jpg`. Kept as they were: the stone bridge's
  reach and the first fall's. `-StraightBanks` compares.
- **Second waterfall** (`water_second_fall.jpg`: from the far bank at noon and low sun, both sides, 6 m): the set piece fitted to the
  east-bank rock face entering the Frozen North (`Tools/fall_rock.py -- site 1`, dx -3.0 m, height x0.85), solid and climbable, 69986
  triangles. Checked: close-ups from both sides with no shards, flecks or see-through; smear film (HIGH, 120 fps, moving camera) single and crisp
  at both falls; banks from 2 m, 40 m and 150 m with no grid or repeated blobs.
- **First waterfall remade** (`water_first_fall_refit.jpg`): the new banks move the open world's road routes, which moved Silver Point's
  road and the mountain round the fall (its foot slid 7.6 m to 82835 44837). Both rocks were remade from fresh `-FallSite` dumps; both
  grounds now within 0 cm. Each set piece is now pinned to its stored frame within 30 m, so small changes no longer slide it.
- **Online:** `Tools/map_net.sh` all 37 world hashes equal on server and player (JEEBWATER shape a88652e8, was e8b6b7c1); both falls'
  solids equal (1ecd3755, cd7226d0).
- **Frame cost** (one solo window, editor -game 1920x1080 HIGH, GPU ms; old banks via `-StraightBanks` / now / falls hidden): river bank at
  eye level 6.27 / 6.26; second fall 5.58 / 5.45 / 5.27 (the fall about +0.2); first fall 4.94 / 5.00 / 4.77; river from 90 m up
  4.94 / 5.20 (+0.26, more 2 m ground). Client 2 m ground 250,639 -> 331,535 cells, built in 13.9-18.5 s (was 15.9; noisy, one run each).
- **Open:** the pale rock band beside the main river (a northern-range rock band, not the bank) still reads pale from above; the first
  fall's rock is regenerated, so the owner should look at it again; Codex's look was not possible (its usage limit until 11:16).
