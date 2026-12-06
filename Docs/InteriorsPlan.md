# Insides for every house: plan (2026-12-06, agent banker)

Owner: "Can you add insides to all the houses including the troll houses and the wizard houses?"

This is the plan, plus a small working proof (end of this file). It builds on the walk-in system already in the game:
the ten thatched Oak Hill houses have had real rooms since 2026-11-21 (`AHouseInterior`, `Content/Data/Interior_<PlotId>.csv`,
`Tools/interior_rooms.py`, a door that opens with E and is decided by the server, rooms built only near the player; Docs/TownLab/InteriorPlan.md).

## 1. What there is to fill

Every building model in the game is a Meshy **shell**: closed outside walls and a roof, with the door and windows painted or
modelled on the outside and nothing behind them (collision from each model's `_Col`, plus a solid box on the foundation). The one
exception is `SM_TL_HouseOpen`, the thatched house with its doorway cut in Blender. Footprints below are as drawn in game (OakHill.h `Models()`, times each plot's scale).

| Building | Model | Count | Footprint (m) | Inside now | Door |
|---|---|---|---|---|---|
| Thatched house (Oak Hill) | SM_TL_House / HouseOpen | 10 (+ road houses) | 11.5 x 8.6 | **walk-in room** | real, E, server |
| Corner house (Oak Hill) | SM_TL_CornerHouse | 7 | 9.0 x 9.8 | shell (proof: CLS3) | painted |
| Store, potion shop, bank, smithy (Oak Hill) | SM_TL_Store/PotionShop/Bank/Smith | 1 each | 9.4 x 10.1, 9.8 x 7.9, 10.1 x 10.4, 9.8 x 7.4 | shell; E at the counter outside opens the shop | painted |
| Town hall (Oak Hill) | SM_TL_TownHall | 1 | 17.9 x 10.3 | shell | painted |
| Church (Oak Hill) | SM_TL_Church | 1 | 11.3 x 12.8 (door on the short end) | shell, lit glass | painted |
| Stalls, well | MarketStall, PotionStall, BankStall, Well | 4 | 7.7 x 5.4 to 8.8 x 6 | open-fronted, nothing to add | none |
| War buildings | SM_TL_Fort, Watchtower, Ruins | several | 20 x 11, 5.3 x 5.3, 19 x 10 | walls only, already open | gates |
| Wizard home (Silver Point + wizard road) | SM_TL_SPHome / WizardHouse | 8 + 7 on the road | 7.2 x 9.8 | shell | painted |
| Wizard shops (Silver Point) | SPPetShop, CrystalShop, BroomShop, WandShop, Store, PotionShop, Smith | 1 each | 5.6 x 6.2 (wand) to 13 x 9.5 (store) | shell; broom shop E at the door opens its shop | painted |
| Wizard big halls | SPBank, SPTavern, SPTownHall, SPAcademy | 1 each | 9 x 7.3, 15 x 9.4, 17 x 13.6, 24 x 15.4 | shell | painted |
| Troll hut (Steele Creek + troll road) | SM_TL_TRHut | 11 + about 4 | 9.0 x 13.7 (drawn up to 1.35x) | shell | painted, troll-sized |
| Troll brew hut | SM_TL_TRBrewHut | 1 + about 3 | 9.0 x 8.6 | shell | painted |
| Troll shops | TRBoneCarver, TRTanner, TRTradingPost, TRWarForge, TRVault | 1 each | 12 x 15 to 14 x 13 (tanner 13 x 20) | shell; E at the counter | painted, troll-sized |
| Troll halls | TRHall (Great Hall, 1.35x: 13.5 x 21), TRGrogHall (15 x 17.6) | 1 each | | shell | painted, troll-sized |
| Troll open pieces | FightPit, Gate, Palisade, Cairn, Caves, Watchtower | | | open or not a room (the pit is still to be dug) | |
| Old cottages (`ACottage`, MoveLab and the woods) | procedural in C++ | few | | **already walk-in**, door and loot | real |
| Hamlets (OpenWorldPlan) | not built yet | 0 | | | |

About 75 buildings could take a room: 10 done, about 65 to go (about 30 homes, about 20 shops, about 10 big halls).

## 2. Ways to do it

**(a) Walk-in rooms inside the real building** (what the thatched houses have). The doorway is cut through the shell in Blender
(`interior_house_open.py`), and a room kit (tavern-pack floor, walls, beams, hearth, then furniture from a csv, written and
collision-checked by `interior_rooms.py`) is placed inside by code.
- Pros: no loading moment, you see the street through the door and windows, other players walk in beside you, best feel.
- Cons: every model needs its own doorway cut and a room fitted inside a Meshy shell whose inside is uneven and one-sided.
  Many Meshy walls are thick or the roof sits low inside, so the usable room is smaller than the footprint. One Blender pass
  and a check per model design (not per copy), about 15 designs. Troll buildings are the worst: lumpy boulder bases.

**(b) RuneScape-style rooms you step into through the door.** The shell stays closed; E at its door moves you (server side)
to a room somewhere out of sight, and E at the room's door brings you back.
- Pros: no Blender work on the shell, so works for every model at once; the room can be bigger than the house (a wizard tower
  that is larger inside, a troll hall that fits its benches); one room design serves every copy of a building.
- Cons: a cut (a fade would hide it); the windows can't show the real street; other players vanish from view at the door; a
  few more checks online (the server moves you, and every machine must agree where the rooms are).

**(c) Fake insides in the windows** (an interior-mapping material: a room painted into a cube behind each pane, with a parallax
so it looks deep). Not enterable.
- Pros: cheap (one material, no geometry), makes every lit window look lived-in from the street; works for buildings nobody
  needs to enter (town hall upper floors, the academy's tower, the troll huts' slit windows).
- Cons: the glass on our models is a vertex-coloured patch in one shared material (`M_TL_Building`), so it needs its own
  material slot per building (a pipeline change in `window_inserts.py`) and room pictures in our style.

**Recommendation: a mix.**
- Homes everyone lives in (corner houses, wizard homes, troll huts, troll brew huts) and the shops: **(b)**. One furnished
  room per building design, deterministic from a seed and the plot id, so each copy gets a different arrangement and colour
  scheme from the same kit (the 10 thatched rooms prove the kit). This covers about 55 buildings with no Blender work.
- The few important buildings the owner wants to feel special: **(a)** later, one at a time (the Silver Point tavern and the
  troll Grog Hall would be the best ones: people meet there).
- Big halls nobody needs to walk through yet (town halls, academy, church upper windows): **(c)** first, a room later.
- Keep the 10 thatched rooms as they are.

## 3. Rules for every room

- **Look (CLAUDE.md):** Breath of the Wild meets Overwatch, a touch cartoonish, rich clean colours, polished wood, no dirt.
  Human homes: pale plasters, browner woods, a hearth (as the thatched rooms after `interior_fix.py`).
  **Wizard:** deep blue and plum plaster, silver and brass fittings, star-patterned rugs, shelves of books and jars, floating
  candles, a crystal lamp with a cool light against the warm hearth, a broom rack; the academy and wand shop taller inside than out.
  **Troll:** everything at 1.35x (doors 3.5 x 2.5 m, benches knee-high to a troll, a knight's head at the table's edge), stone
  and hide walls, bone and tusk fittings, a fire pit in the middle with a smoke hole instead of a hearth, furs on the floor,
  skulls and leather, warm orange light, no clutter that looks dirty.
- **Frame cost:** room meshes and lights only on the machine of a player near it (already so: built at 6 m, gone at 10 m);
  all lights shadowless except, at most, one; props cast no shadows; one room built at a time. Measured on the thatched rooms:
  street pays nothing, inside about +0.2 to +0.4 ms on HIGH. (b) rooms are out of sight, so the street can never see them.
- **Online:** the server decides the door, the move through it, and every chest (lock level and loot from a hash of plot id
  and number, as now, `HouseLoot.h`); rooms are built from the same csv on every machine (JEEBINT hash). Clients only ask.
- **Where (b) rooms live:** straight above their own building, 600 m up (out of sight, under the clouds; the rooms' collision
  exists there on every machine so the server can hold you). Keep brooms from flying that high, or move the rooms to a
  sealed area under the map later if that matters.
- **Troll scale:** the room kit gets a scale per town (1.35 for trolls); the camera arm already shrinks inside rooms.

## 4. Build phases

| Phase | Work | Model | Assets |
|---|---|---|---|
| 1 | Finish (b) from the proof: a fade at the door, the move as one server step, a "room hub" so many rooms share one spot, tests (`-HouseDoorNet` for portals) | Opus high | code |
| 2 | Furnish human homes and shops: a seeded room maker in `interior_rooms.py` (per design: shell, then furniture chosen and placed from a seed, checked as now), one shop room per shop type with the keeper inside | Sonnet high | Fab tavern packs already in; code and csv |
| 3 | Wizard kit: 15-25 props (bookcases, crystal lamp, star rug, cauldron, potion shelves, broom rack, telescope, floating candles) | Sonnet high | Meshy community library first, then Meshy text-to-3d (about 5-10 credits each); one material tint pass |
| 4 | Troll kit: fire pit, hide walls, bone shelves, fur beds, huge benches and tables, skull lamps | Sonnet high | Meshy (style picture: the Great Hall concept); scale 1.35 |
| 5 | Fake window insides (c) for the big halls | Opus high (new material path) | code and a few room pictures from Meshy/our own renders |
| 6 | Walk-in (a) for the tavern and Grog Hall, if the owner wants | Opus high | Blender doorway cut on each |
| Each | Reviews: visual (close-ups for shattering), performance (one solo window), online (two clients through a door) | Sonnet reviewers | |

Meshy credits: about 560 left; phases 3 and 4 need roughly 150-250.

## 5. Questions for the owner

1. Is the RuneScape-style step through the door (b) fine for most houses, or should every house be walk-in like the thatched ones (a lot more Blender work, and smaller rooms)?
2. Should rooms be bigger inside than out (the wizard way), or match the house's size?
3. Which first: wizard homes, troll huts, or the shops (with their keepers inside)?

## 6. The proof (built 2026-12-06)

**House_CLS3**, the corner house on Church Lane's south side, has a room by method (b). The shell in town is unchanged (closed).
Its room is `Content/Data/Interior_House_CLS3.csv` (for now a copy of the CLS2 family home) and floats 600 m above the house
(`AHouseInterior::PortalLift`). Walk to the corner house's front door: "Press E to go in"; inside, at the room's door, "Press E
to go out". The server moves the knight both ways (`EInvOp::HouseDoor`, range checked, `AHouseInterior::PortalMove`), log `JEEBINT portal`.
Code: `HouseInterior.h/.cpp` (bPortal, PortalOuter, PortalMove), `TownLabTown.cpp` (spawns it for any corner house with a room
list), `KnightCharacterNet.cpp`, `KnightCharacterInteract.cpp`. Any corner house becomes a (b) house by adding its csv. `-NoOpenHouse` leaves it out.
Test: `-StartAtOpenHouse -OpenHouse=House_CLS3 -OpenHouseWalk -OpenHouseFilm`.

**Checked (one run, Field, single player):** log `JEEBOAK PORTAL HOUSE House_CLS3 ... street door at (-1852, 24503, 469)` and
`JEEBINT portal House_CLS3: in` 1.5 s after the test pressed E outside; he lands inside the room's door, the room builds, the
arm shortens, and he walks to the hearth. Pictures: `Docs/Interiors/proof_cls3_hearth.png`, `proof_cls3_room.png`.
Not checked: going back out (same code path, untested), online with two clients, frame time, the outer door's exact spot on the
painted door (it uses the middle of the front wall), a fade on the cut (the first frame after the move is dark while the room builds).

## Wizard and troll rooms (2026-12-06, agent creatures)
Step-through rooms for the wizard buildings (Silver Point homes and shops, wizard-road and mountain homes) and the troll huts (Steele
Creek and the road huts). `Tools/interior_wizard_troll.py` writes the csvs (any Python 3, then no build): `WizHome_A-D` (a design is
picked per building id, `HouseInterior::RoomFile` "WizHome_*"), `SP_PotionShop`, `SP_WandShop`, `SP_CrystalShop`, `SP_PetShop`,
`SP_Store`, `SP_Smith`, `TrollHut_A-C` and `SC_BrewHut` (troll rooms are the same frame at 1.35 times, in the csv; the `ROOM` row has
the extents). Shop keepers stand inside behind their counters (`KEEPER` rows; ids "SP_"+place and "SC_"+place in `NpcLife.cpp`).
Painted doors: `PaintedDoorX` in `OakHill.h` has the new models (measured with `Tools/door_front.py`, grids in the agent's Saved/Doors).
New kit (Meshy, 192 credits, reduced in Blender; `Tools/meshy_kit.sh`, `interior_props.py`, `interior_import.py`, concepts in
`Art/Interior/Kit`): alchemy table, robe stand, armchair, star-map rug (`interior_starrug.py`), fur bed, bone rack, big hearth, crude
shelf; the crystal ball and books are the existing item props. Pictures: `Tools/room_shots.sh <id> <csv>` (walk in, stay with
`-OpenHouseStay`, `-ShotEyes` overviews and close-ups from `Tools/room_eyes.py`) and `Tools/room_sheet.py` (contact sheets, Blender).
Fix found by the pictures: the rooms float 600 m up, over Silver Point's summit, so its always-on haze, storm, mist and snow filled
them grey; `OpenWorldActor.cpp` now fades all of those out above the summit by 150-300 m (`RoomUp`).
Not done: the broom shop (kept its stall), the troll shops and halls, the large library; hearth flames are small.
