# Polish: rooms and caves (2026-12-06, agent knockdown)

Ranked by how much they break the picture. Before, round 1 and after pictures were taken with `Tools/room_shots.sh` and `Tools/deep_run.sh`
(deleted after checking, as the rules say); colours below are measured with `Tools/room_px.py`.

## Fixed

1. **Cave lights blow out bright "after killing the boss".** Measured: the boss is not the cause (14 lamps at 320-335 lm mean before
   and after his death, same pictures). The time of day's exposure lifts (low sun, night, twilight, dusk, up to about 4 stops at dusk)
   applied underground too. `DayNight.cpp`: inside a cave (`ACaves::CameraInside`, The Deeps included) they fade out; only
   `jeeb.Cave.Exposure` applies. Checked at noon and sunset in the boss chamber: the same brightness.
2. **Orange rooms (plaster, wainscot, floors, furniture).** Measured, not eyeballed: the "Grey" plaster rendered 232 171 109 (peach),
   the wainscot 199 74 13, the floor 137 43 27. `Tools/interior_fix.py` now multiplies each family's tints by a correction
   (`CORR_PLASTER`, `CORR_WOOD`, `CORR_FURN`, `CORR_FLOOR`), solved from two measured renders per channel (`Tools/room_tint_solve.py`;
   the picture answers a tint as a power law, so the first straight ratio overshot into lilac walls and a green floor). After round 2
   the plaster reads a warm cream in every room. The woods were rolled back to their old tints: one correction did not fit all five woods
   (Cherry came out brown, the shared wood grey-green). The wizard home's Plum plaster measured 230 98 144 (hot pink): now a muted plum
   (`interior_import.py`, applied once by a scratch script).
3. **Sword (and axe, club) standing bolt upright on the smithy counter, through it:** `counter()` in `interior_rooms.py` lays a
   `(mesh,)` item on its side along the counter; the smithy uses it.
4. **Potions floating over the shelf (the Bottles rack's upper row hung in air):** `shelf()` adds a half-width board 26 cm up under any
   Bottles rack (generated rooms); the hand-made House_CLS1 row added by hand. Checked: the upper row stands on its board.
5. **CLS1 window cells black:** its window wall had no glass material (the pack's glass is a black pane); now `M_Int_Glass` like the
   other thatched rooms.
6. **Blue circle on the wine rug in NL1:** a small navy rug laid on top of it; taken out (CSV and `interior_rooms.py`).
7. **Pale, near-white crystals:** the glow tint had a lot of every channel and washed out through the tone curve.
   `JeebCaves::CrystalTint` (Caves.h) takes most of the grey out for the crystal material (lights keep the soft colour), in the old
   caves and The Deeps. Now clearly cyan and violet.
8. **Black Mushroom cavern:** its glowing caps lit nothing round them. A light at every 4th mushroom (was 7th), about 4 more lights in
   that one room, shadowless; the floor and stems now read.
9. **Cave cones (part of the specks):** stalactites were hung from a guessed roof height, flat-topped in the dark, and thin ones broke on
   the 75 cm rock grid. They are now set on the real roof and floor (`RoofOver` / `FloorUnder`), no thinner than 1.5 cells, and run
   1 m into the rock. Loose rock islands under 16 triangles are dropped (20-32 triangles in the whole maze).
10. **The cave troll's own fill light** fades out as he lies dead instead of lighting the empty floor (`TrollBoss.cpp`).

## Left

- **Specks in the Mushroom cavern's dark roof** (yellow-green flakes high up): not mesh islands (the island filter found almost
  none) and not the cones (they did not move when the cones did). Best guess: the roof there is open and the camera sees the
  surface's two-sided foliage through it. Next step: a picture looking straight up in that room.
- The woods (wainscot, floors, furniture) are still the old orange-brown: solve each wood on its own room with Tools/room_tint_solve.py.
- The troll huts' stump chips, beds half hidden in the corner houses, dark corners and small hearth flames in the wizard and troll
  rooms: not reached. Note: `InteriorFlames.csv` has no `FIRE` row, so hearth FIRE rows get no flame cones at all.
- Free-standing Bottles racks (SC_BrewHut, the SP_PotionShop counter) still have a floating upper row (no wall to hang a board on).

## 2026-12-07 round
- Hearth fires: `FIRE` rows in `InteriorFlames.csv` (Z is height over the room floor, raised to 31-38 cm so tall logs no longer hide them); flames grow with the troll hearths (`LightAt.Z / 88`, clamped 0.8-1.6).
- Wizard (WizHome, SP_) and troll (TrollHut, BrewHut) rooms get four extra corner fills (450 cm, warm), so their corners are no longer black.
- Hidden beds in corner houses: the east corner posts (X 485) overlapped the bed corner; `shell(east_posts=False)` for `corner_home`.
- Troll stumps sunk 4 cm so their root chips meet the floor (`p.sink` lets the floor check allow it).
- Free-standing Bottles racks stand on a half-width shelf board (`rack_board`).
- Wood colours solved per room from measured wainscot (`WCORR` in `interior_fix.py`; Oak and Honey left as they were).
- Deeps build timed solo: mesh 21.2 s, plan 1.9 s (baseline 22 s): the stalactite roof search is not slow, left alone.
- Mushroom cavern specks: straight-up pictures show a solid roof. Drifting autumn leaves are now hidden in caves, but the yellow flakes are still seen there, so they come from something else. Still open.

## 2026-12-07 polish lead round (agent knockdown)
Pictures: `Interiors/beds_after.jpg`, `Interiors/hearths_after.jpg`, `Interiors/mushroom_specks.jpg`.
- **Corner-house beds (CLN1, CLN3, CLS3, FL0, SW1, WS1):** close-ups of every bed (and FL0's second one): all stand clear, nothing through them. Taking the east corner posts away had opened the seam where the east wall meets the back and front walls: a thin green line (the painted view outside) ran up every corner. A slim 8 cm trim now fills both east corners (`Tools/interior_rooms.py` `shell`, `east_posts=False`; the six room files regenerated, only those two rows changed).
- **Hearth flames (brew hut and every hearth):** the FIRE rows' flames were bare engine cones, yellow party hats on the logs. They now burn the torches' modelled flame (`SM_TorchWallFlame`), six sizes turned every way, flickering in height and swaying, centred on their wicks (the mesh sits 30 cm off its pivot), and updated with motion so TSR does not ghost them. Candles keep their small cones.
- **Hearth flames after:** centred on the logs in the brew hut and the corner houses (`Interiors/hearths_after.jpg`: top left the first try, off on the jamb; then the brew hut, a corner-house hearth and the brew hut's room). A 120 fps film on HIGH with the camera moving shows no ghosting.
- **Frame cost of the four extra corner fills** (one solo window, 1920x1080, three on/off pairs in one run each, GPU median): Mother Vruska's brew hut 3.20 ms on, 3.17 off (+0.03); a Silver Point wizard home (SP_Home1) 3.88 on, 3.81 off (+0.07). Far under the 0.5 ms limit: kept. `jeeb.Interior.CornerFills 0` turns them off.
- **Mushroom cavern roof specks: NOT fixed after two rounds; needs a different approach** (`Interiors/mushroom_specks.jpg`: top left now, top right with `ShowFlag.DirectionalLights 0`, middle with the armour glint off and with specular off, bottom the crystal rooms after round 2, fine). What they are: three or four flat yellow-green (moss-coloured) roof triangles about 20 m up, plus fine white streaks in the first second after arriving (weather flakes fading as the camera enters; they go by themselves).
  - Measured: `pick=` traces every speck pixel to the Deeps' own rock mesh (ProceduralMeshComponent_7) at 18-22 m, collision normals facing down; nothing else (no prop, no terrain) within 59 m along the ray. One showflag at a time: they stay with SkyLighting, Reflections, GlobalIllumination, PointLights, Specular or AmbientOcclusion off and go only with **DirectionalLights** off. Not the armour glint (a channel-1 directional light; `jeeb.Armour.Glint 0` leaves them).
  - Round 1: deep rock off the sun's lighting channel (0). Round 2: every cave prop, torch, crystal and pool deep in off channel 0 too (`SunReaches`, DeepCaves.cpp; kept, as nothing deep casts a shadow; `-CaveSunAll` for the old). Neither changed them.
  - So a directional light reaches those triangles in spite of the lighting channel. Best lead: they are moss-coloured, which the rock gets only where its *vertex* normal points up (N.Z > 0.72), on a roof whose faces point down: folds where the smoothed normal and the face disagree, lit as if facing the sky. Next: (1) add each component's lighting channels and shadow flags to the `pick=` lines, and log the sun's and moonlight's channels, to see which light and why the channel mask does not hold; (2) at the source, when building the rock, flip or re-derive a vertex normal that disagrees with its faces (and never colour a down-facing face as moss).
  - **Fixed 2026-12-08 (agent caves, Docs/Polish/Caves.md):** they were holes, not lit faces: 2601 roof quads were wound the wrong way (the turn was judged from a twisted quad's shape), culled from below, and the mountain's sunlit grass showed through from underneath (hence DirectionalLights). Each quad now takes its turn from the grid; the normal mismatch (the lead above) was real too and is mended (`JEEBDEEP winding`, `JEEBDEEP normals`, 0 after).

## Brightness and grain (2026-12-09/10, agent lights)
Owner: "the wizard houses are wayyy too bright" (a Silver Point wizard home: blown-out walls, beams and table, washed pastel colours), then
"Is there anything to can do to make the shadows less grainy? I want them to be softer and less rigid/spotty" (dark speckle on wood indoors).
Pictures: `interiors_brightness.jpg` (left before, right after; rows: wizard home noon, sunset, night; a second wizard home and the Oak Hill
store at sunset; a thatched house at noon; the troll brew hut at sunset; a corner house at night), `shadows_grain.jpg` (2x crops, left
sharpening 1.0, right 0.4: room ceiling, grass, town path; bottom row MEDIUM 1.2 against 0.6).

### Measured first (one hidden run each; the same build with the old settings gave the same numbers as the old build)
Same still frame, one light source off at a time, in a wizard home (L* = average lightness 0-100; Y = linear luminance %):

| Probe (wizard home, noon) | Y | L* |
|---|---|---|
| as it was | 17.5 | 43 |
| no sky light / no sun | 16.9 / 17.5 | 42 / 43 |
| no point lights at all | 1.6 | 5 |
| no lamps (candles, chandelier, hearth) | 15.9 | 41 |
| no soft fills | 10.8 | 31 |
| no window light | 10.8 | 34 |
| no indoor exposure (-1 stop) | 33.1 | 60 |

So the sky light and the sun do not leak in (no distance fields, but the walls and ceiling shadow the sun); nearly all the light came from
seven shadowless fill lights and the window light (about 5,000 lm in a 9.5 x 5.5 m room against a 6.2 lux sun), the lamps only 10%.
The real cause of "wayyy too bright": the clock's exposure lifts (`jeeb.Look.LowLift` 1.56 stops whenever the sun is low AND all night,
plus the night, twilight, dusk and sunset lifts) applied indoors too. Measured with the sun 1 degree down:

| Room | Before: noon / 5 deg / -1 deg / night (L*) | Clipped at -1 deg | After: noon / 5 deg / -1 deg / night | Clipped |
|---|---|---|---|---|
| Wizard home 1 | 43 / 72 / 87 / 45 | 45% | 36 / 28 / 29 / 28 | 0.1% |
| Wizard home 5 | 62 / 84 / 93 / 64 | 74% | 39 / 31 / 31 / 31 | 0.1% |
| Silver Point store | 47 / 74 / 89 / 49 | 41% | 39 / 30 / 31 / 30 | 0% |
| Oak Hill store | 55 / 79 / 90 / 59 | 78% | 51 / 43 / 43 / 43 | 0% |
| Corner house CLN1 | 51 / 73 / 86 / 55 | 58% | 48 / 40 / 41 / 41 | 0.7% |
| Thatched house SE1 | 57 / 78 / 90 / 63 | 74% | 54 / 46 / 47 / 48 | 2.4% |
| Troll brew hut | 35 / 66 / 83 / 41 | 59% | 30 / 24 / 25 / 26 | 1.4% |
| Troll hut | 36 / 64 / 81 / 38 | 46% | 30 / 22 / 22 / 23 | 0.7% |

Colour (chroma) at -1 degree 9-29 before (pastel), 25-33 after; contrast 0.9-2.3 stops before, 4.7-7.5 after.

### The fix (HouseInterior.cpp light/exposure code, DayNight.cpp)
- Inside a room the clock's lifts give way to the room's own exposure, as in caves: `ADayNight::IndoorShare` (written each frame by the
  room the camera is most inside) takes them out of `SkyShare`. `jeeb.Interior.SkyLifts` 1 brings the old behaviour back to compare.
- The room's exposure: `jeeb.Interior.Exposure` -0.3 stops by day (the brightness knob), `jeeb.Interior.NightExposure` +0.3 at night.
- The lamps lead: soft fills `jeeb.Interior.Fill` 0.6 -> 0.15, kept at night (`jeeb.Interior.FillNight` 1, was 0.25: they stand for the
  lamps' bounce); window light `jeeb.Interior.WindowLight` 0.5 -> 0.12; the painted view `jeeb.Interior.WindowView` 1.6 -> 1.0 (it read white
  at the new noon exposure).
- Two rooms built near each other no longer fight over the exposure (the last to tick used to win: a wizard home measured half lifted).
- Log `JEEBINTLIGHT` (non-Shipping, every 2 s inside): lamps, fills and window in lumens, the room's exposure and the share of lifts kept.
- Lights and exposure are local looks: no hash changes.

### Grain (KnightCharacterUI.cpp ApplyGraphics)
One still frame, one setting at a time, in the wizard room, the forest edge and an Oak Hill street, TSR as shipped and raw (anti-aliasing off);
grain = mean |pixel - its 3x3 mean| (luminance, 0-255). PCF instead of the soft filter, search kernel 4, 2048 shadow map, contact shadows off,
AO quality 100, reflections off: all within +-0.1 (noise). Ambient occlusion off: -5 to -10%. The final picture's sharpening
(`r.Tonemapper.Sharpen`): 1.0 / 0.7 / 0.5 / 0.3 / 0: room 3.06 / 2.75 / 2.53 / 2.31 / 2.00, forest 6.78 / 6.02 / 5.52 / 4.99 / 3.81, town
6.69 / 5.96 / 5.51 / 5.05 / 4.22. The sharpening lifts the leftover per-pixel speckle (soft shadow and AO samples TSR has not fully settled,
the wood texture's fine noise) into visible grain. HIGH 1.0 -> 0.4, MEDIUM and LOW (TAA) 1.2 -> 0.6. After: HIGH grain -20% (room 2.87 -> 2.28,
forest 6.51 -> 5.16, town 6.35 -> 5.19), panning camera -18 to -21%; MEDIUM -17 to -20%. The picture is a touch softer overall.

### Frame cost
One solo window, 1920x1080 HIGH, night, old settings against new twice each (`jeeb.Interior.*` set per eye): wizard home GPU 3.82 / 3.85 ms
old, 3.83 / 3.84 new; Oak Hill store 3.65 / 3.66 old, 3.66 / 3.67 new. Unchanged (the same lights, only their strength and the exposure
change; the sharpening is the same pass at another strength). Tools: `Tools/room_light_shots.sh` and `Tools/RoomLightMeasure.ps1`.

### Left
- If the owner wants it softer still: `r.Tonemapper.Sharpen 0` halves the grain again at the cost of crispness (try live); AO off removes a
  little more. Not judged live yet.
- Oak Hill rooms with cream plaster are still the brightest (L* 43-54): cream walls; `jeeb.Interior.Exposure` lowers all rooms at once.

## Silver Point walk-in doors (2026-12-11, agent banker)
Pictures: `Docs/Polish/silver_doors.jpg` (per shop: walking in through the opened door, the doorway, inside looking out, the room). All 15 walk-in rooms tested with `-WalkInTour` (Docs/Interiors/WalkIn.md).
- The store's collision stood 31 cm proud of its door: cleared 1 m out at body height in the solid copy.
- The pet shop's white strip along the back wall and the glare discs on the plaster were the standard room's window light standing inside the small room's back wall: fill, corner and window lights now follow each room's own box, lumens scaled by floor area.
- Still open: a pale band along the pet shop's back wall at the floor (`Docs/Polish/silver_doors_petstrip.jpg`, right with the sun off). Ruled out by measurement: the sun, the window light, the floor slab (a full 10 x 10 m slab, clean atlas UVs), the shell (no faces inside the room box), foreign actors (the room scan), any drawn piece with bounds 6 cm over the floor 25 cm from the wall. Next to try: hide the room's pieces one kind at a time (walls, floor, ceiling) in one picture run, and check whether Oak Hill's 5.45 m deep rooms show the same band behind their furniture.
- Codex (eyes): rooms cosy and distinct; wood reads too orange, lamps a little hot, the smallest rooms crowded. Not changed here (the shared kit and the interiors agent's light values); for the owner to judge live.
