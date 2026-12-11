# Towns polish (2026-12-06/07, agent banker)

**Survey:** 48 street-level views at noon and at dusk (`bash Tools/banker_shots.sh NAME SUN [switches]`, eyes in `Tools/banker_eyes.sh` and `banker_eyes2.sh`). They cover the Oak Hill plaza and a street, the Silver Point plaza and lanes, roofs from 12 m up, the Steele Creek square, and road houses 4 and 7. The checks were `-FloatScan`, the new `-NpcCheck` and `JEEBHOUSECHECK`. Blackrock was taken out of the game on 2026-11-22 and has nothing left to survey.

Pictures (left before, right after): `Towns/roofs_before_after.jpg`, `Towns/lanes_before_after.jpg`, `Towns/house7_and_dusk.jpg`.

## Found and fixed, ranked
1. **Silver Point lanes were brown earth strips (worst).** A 3 m strip of muddy green-brown earth ran down every lane and across the plaza, with no snow on it. It was the dirt road's ribbon (APaths), which lies 1.5-7 cm over the ground. On 2026-12-02 the cobble disc came down from 14 cm to 3 cm, so the ribbon now drew over it. This was proved with `-NoSilverDisc`: the strip stayed with the disc hidden. Retuning the disc's own paint had no effect.
   - **Fix (Paths.cpp):** there is no ribbon under the disc any more.
   - The disc paints the road's last 8-25 m before its rim as packed earth. Inside the village the road is a cobbled lane.
   - The lane edges are now cobbled right to the edge, with snow banked beside them (they had been half paved).
   - Switches to compare: `-OldSilverRoad`, `-OldSilverLanes`.
2. **No snow on Silver Point's roofs.** An overlay material was tried first, but it draws nothing on Nanite meshes.
   - **Fix:** `M_TL_Building` gains a `Snow` parameter (`Tools/RoofSnowMaterial.ps1`).
   - Faces that point up turn white, with ragged edges from two noises at unrelated sizes. Roofs, sills and ledges get it; walls and glass stay clear.
   - AOpenWorld sets it on buildings that stand in snow, as deep as the ground's snow there (`JEEBROOFSNOW`). In practice that is the whole village plus the high road houses.
   - Oak Hill and Steele Creek are unchanged.
3. **Road house 7 stood on the edge of a 6-8 m wall of grass.** The pad's level ground eased back over a fixed 2 m, so the drop beside it was nearly vertical.
   - **Fix (OpenWorld.cpp `SilverMount`):** the ease is now as wide as the drop needs to stay around 50 degrees (up to 9 m). It narrows back to 2 m on the road, so the road keeps its level. The other mountain pads get the same easing.
   - Switch to compare: `-OldPadEase`.
4. **A Silver Point home was sunk 16 cm** (Home1, `JEEBHOUSECHECK BAD`).
   - **Fix:** each house's seat now samples its whole footprint instead of just the edge, and sinks at most 12 cm.
   - Now 0 bad of 107 buildings; worst floating 11 cm, worst sunk 13 cm.
5. **WorldFill floaters sorted.** The old count ("308 of 1005 off by over 8 cm") measures each piece against its mesh's median sink, which varies on purpose.
   - **New check:** `JEEBFLOAT hangs` counts pieces whose whole base is more than 6 cm off the drawn ground, which are real floaters.
   - Result: 12 hang, and all 12 are torch flames on their posts, which is intended. They are now left out of the count, so it reads **0 real floaters**.
   - The "ends" list (corners more than 10 cm off) is pieces on slopes that stand on their lowest corner on purpose: lamp posts, barrels, wells, bushes with round bases.
6. **Fill "Cube" corners** (4 of 33 hung up to 16 cm on slopes). These are the hidden collision boxes of the fill.
   - **Fix (Fill.cpp):** each box now reaches 25 cm into the ground; the top is unchanged.
   - The ends check now skips hidden pieces.
7. **People in walls: none found.** The new `-NpcCheck` (`JEEBNPCCHECK`) tests all 108 people's capsules against everything solid, six times over about 2.5 minutes while the villagers walk their rounds. Result: 0 in anything solid.
   - Three keepers stand inside their stall's single collision box, behind the counter on purpose: Bertram Hale (Oak Hill market), Grenna Oreheart (Steele Creek) and the goblin bank clerk. They are listed apart as expected. The pictures show all three behind or on their counters.
8. **Lamps at dusk: fine.** Oak Hill's windows and lanterns light one by one. Silver Point's windows and floating candles are lit, and the roof snow takes the warm light. Steele Creek's lamp posts and torches burn.

## Left (judgement or bigger work)
- (Done 2026-12-07, below.) **The Silver Point plaza is a bare 40 m sheet of cobbles with nothing on it:** no well, carts, lamp posts, benches or market. It reads as empty next to Oak Hill. It needs a fill set (a `FillOakHill.csv`-style file for Silver Point) with wizard-flavoured props. This is the biggest look gain left in the towns.
- (Done 2026-12-07 with rounded ribbon ends, below.) **Steele Creek's square, looking east:** the dirt streets end in hard straight polygon edges against the grass, because they are painted on the ground's large triangles. Fixing it means ribbons or a finer paint grid; this is ground work.
- **The Oak Hill bank's goblin clerk stands on top of the counter.** Another agent did this on purpose on 2026-12-06 so he shows over it. From the street it reads as standing on the furniture; a box or step behind the counter would read better.
- (Done 2026-12-07, below.) **Road house 7's new bank is still steep (about 50 degrees), and the house sits about 1.5 m from the edge.** A low dry-stone retaining wall along the pad's edge would read as more deliberate.
- **Where the road meets the disc's rim** was not photographed; the eye I guessed missed the road. The rim is soft earth by design.
- **Frame cost:** the snow adds a few math steps to every TownLab building's material, including Oak Hill's at Snow 0. In the same views before and after (not a solo timing; other agents were running), GPU time was +0.06 ms at Silver Point and about 0 at Oak Hill, which is within noise.

## 2026-12-07 round (agent knockdown, polish lead)
Pictures (left before, right after): `Towns/silver_plaza_before_after.jpg`, `Towns/steele_ends_before_after.jpg`, `Towns/house7_wall_before_after.jpg`; close-ups `Towns/silver_fountain_closeups.jpg`.

1. **Silver Point plaza dressed.** 22 hand-placed rows in `FillOakHill.csv` with `Site` = `Silver`, laid out in the plaza's own frame (E across the road, N out along it, yaw from the road's heading), placed by a fourth WorldFill pass (`Fill.cpp`, zone `SilverRows`):
   - centrepiece: an **arcane fountain** (`SM_ArcaneFountain`, Meshy: a picture then image-to-3D, 19 credits; 4.2 m, 12,000 triangles, 68 collision hulls; `Art/WorldProps/Sources.md`), a rune-cut basin of turquoise water under a column whose silver arms hold a pale crystal, with a cool blue light at the crystal (`[Lamps] FountainLumens`, 90; no shadows);
   - four tall candle cages round it, four stone benches facing in, four pillar lamp posts, a green and a red-tent stall (their wares kept), a cauldron with a pot and a jug, two stone banner poles and two gilded planters.
   - The road's line still runs to the plaza's middle in the fill's road mask (no road is drawn on the cobbles), so the Silver rows are not kept off it. Silver Point's wandering villagers keep 1 m clear of the pieces (`NpcLife.cpp`).
   - Close-ups from four sides: no shattering, cracks or see-through faces.
2. **Steele Creek's street ends** were cut square against the grass. The streets are road ribbons (`Paths.cpp`); an open end that meets no other ribbon now closes in a rounded cap that keeps the frayed edge. `-SquareRoadEnds` puts the square ends back for a compare.
3. **Road house 7's steep bank** (and the other mountain road houses'): a low dry-stone retaining wall (`SM_WallStone`, 60 cm above the pad, footed below the lowest ground) runs along each pad's edge wherever the ground 2.5 m out falls more than 1.5 m, never on the road (`JeebOpen::SilverPadWalls`, 65 pieces on 7 pads; hidden solid boxes on every machine). It reads as a terrace. `-NoPadWalls` turns it off.
4. **Frame cost of the roof snow** (one solo window, 1920x1080, Silver Point's four lane views and the plaza from above, GPU median, snow on against `-NoRoofSnow`): 4.83/4.78, 4.66/4.63, 4.61/4.58, 4.78/4.72, 4.57/4.56 ms, about +0.04 ms; the same draw calls (it is a term in the buildings' own material). Kept.

## Roof snow re-check (2026-12-08, agent dusk)
Asked again for snow on Silver Point's roofs; it was already in (item 2 above, `Snow` in M_TL_Building). Looked again at noon: roofs, dormers, sills and the tower's cap carry ragged white patches, walls and glass stay clear, Oak Hill is unchanged. `silver_roof_snow_before_after.jpg` (left `-NoRoofSnow`, right as shipped). CLAUDE.md's "no snow on roofs" open item is stale. No change made.

## Props review: Oak Hill tidied, Silver Point dressed, hung pieces on the real wall (2026-12-10, agent `terrain`)
Pictures: `oakhill_props_before_after.jpg`, `silver_props_before_after.jpg` (left before, right after).

**What was wrong, and why (found by a survey of every placed piece, `-FillDump`):**
1. **Lone "random" items.** 35 of Oak Hill's 109 hand rows had lost pieces: a hand row placed whichever of its pieces happened to fit and dropped the rest without a word, so a cart corner became one sack, a market stall's stock one crate in the grass. Cause fixed in `Fill.cpp`: a hand row (and a plot's open or row set) is now **whole or nothing**: if its main piece or more than a third of its pieces cannot stand, none are placed and a `JEEBFILL OAKROW` line says which piece and why.
2. **Banners hanging in the air** (town hall, bank, smithy, church; a repeat). They were pushed back to the building's outer box (`OakHill.h` wall boxes), which is 1.6-2.4 m in front of the real wall wherever a porch, steps or a jetty stick out. New method, no numbers to tune: every hung piece (banner, sconce, window box) casts 9 rays at the building's own **collision triangles** (the `SM_TL_*_Col` models, the same data on server and clients, no scene query) and its back goes 1 cm off the nearest upright face. A wall over 40 cm uneven behind the piece (a porch post in front of a deeper wall) makes it look 60 cm either way for a flat stretch; with none, the set is left out (`JEEBFILL HUNG NOFLAT`), never hung beside a post.
3. **The check:** `JEEBFILL HUNG n hung pieces in every town, FAIL k`: every hung piece in every town re-measured against the triangles, FAIL for one over 3 cm off a wall or with no wall. Old method: 8 pieces, 8 FAIL (162-241 cm). Now: 13 pieces, FAIL 0, worst 1.1 cm.
4. **No street lamps.** All 9 `LampStone` rows were refused by the road check (set 70 cm from the road's edge, the check wants the post's half-width + 40 cm clear). The offset is now worked out from the post's own size.
5. **Graveyard** read as bollards on a lawn: now a smaller walled plot beside the church with graves in rows (a stone and a flower bed each), cypresses at the corners.

**Oak Hill:** 43 hand rows removed (orphans, pieces on roads or in doorways, repeats of the same pot row, the smithy's and church's banners that had no flat wall), 10 added (four benches on the plaza facing the well, a vegetable corner by the stalls, a dock stack at the bridge end, a smith's yard and wood yard, two pairs of planters at the town hall), the graveyard reshaped.
**Silver Point:** 59 new rows, each in a building's own frame (`Site` = `SilverF|B|L|R`: front, back, left, right wall; E along the wall, N out from it): keg rows and crate stacks at the tavern and store, amphoras and herbs at the potion shop, a winter store of firewood and sacks at the houses, broom straw at the broom shop, feed at the pet shop, sconces by shop doors, banners on the town hall, bank and academy, stone benches at the town hall and academy. Nothing within 1.6 m of a door's sides or 2.8 m in front of it, nor in a lane's middle (`SilverKeep`).

**Checks:** hash `c3488513` on server and client (`Tools/map_net.sh`, every server hash in the client's log); OVERLAP 0; reach unchanged (the bridge plot was unreachable before too).

**New spots villagers could use** (nothing changed in NpcLife/OakHillLife/Townsfolk): Oak Hill's four plaza benches (E -7..7, N -6..6 round the well); Silver Point's stone benches at the town hall and academy fronts and the tavern's bench.

**Left:** the church and smithy have no banner now (no flat wall where they hung; a standing banner pole would suit); the academy has one griffin banner (the tower side is too uneven); a street lamp now stands in the view of the bank's door from the road; sled, brazier and fur models for Silver Point wait for the community models from main; the old square's zones were not reviewed.

**Frame cost** (one solo window, 1920x1080, old fill and new fill twice each, GPU ms): Oak Hill plaza, three views: 6.91 before, 6.95 after (run-to-run spread 0.07: no change; draws +30 to +95). Silver Point plaza, four views: 5.07 before, 5.15 after (+0.08 ms; draws +170 to +300, the town had almost no props before). Frame time stays far inside the budget on both.

## Townsfolk life and the bank clerk (2026-12-11, agent `npclife`)

Townsfolk now walk errands and hold planned conversations (Oak Hill folk walking 54% / talking 15% / still 31%, was 31/6/64 with 56% long stands; details in ProjectNotes "NPC life and chatter"). Snickle, the Oak Hill bank clerk, stands behind the counter on the stall's raised floor: `bank_clerk_before_after.jpg` (left the owner's picture, right after). Planning at load 2.9 s -> 2.2 s (cell tests on the task threads, same plan, 0 cells differ).
