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
