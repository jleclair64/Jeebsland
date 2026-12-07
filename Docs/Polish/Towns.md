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
- **The Silver Point plaza is a bare 40 m sheet of cobbles with nothing on it:** no well, carts, lamp posts, benches or market. It reads as empty next to Oak Hill. It needs a fill set (a `FillOakHill.csv`-style file for Silver Point) with wizard-flavoured props. This is the biggest look gain left in the towns.
- **Steele Creek's square, looking east:** the dirt streets end in hard straight polygon edges against the grass, because they are painted on the ground's large triangles. Fixing it means ribbons or a finer paint grid; this is ground work.
- **The Oak Hill bank's goblin clerk stands on top of the counter.** Another agent did this on purpose on 2026-12-06 so he shows over it. From the street it reads as standing on the furniture; a box or step behind the counter would read better.
- **Road house 7's new bank is still steep (about 50 degrees), and the house sits about 1.5 m from the edge.** A low dry-stone retaining wall along the pad's edge would read as more deliberate.
- **Where the road meets the disc's rim** was not photographed; the eye I guessed missed the road. The rim is soft earth by design.
- **Frame cost:** the snow adds a few math steps to every TownLab building's material, including Oak Hill's at Snow 0. In the same views before and after (not a solo timing; other agents were running), GPU time was +0.06 ms at Silver Point and about 0 at Oak Hill, which is within noise.
