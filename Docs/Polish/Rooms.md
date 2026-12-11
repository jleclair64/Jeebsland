# Insides for every building (2026-12-11, agent rooms2)

Owner: "I want to be able to go into all buildings ... make insides to everything like the church and the town hall and all other buildings".

Method: the walk-in pipeline of `Docs/Interiors/WalkIn.md` (one row per design in `Tools/interior_doors.csv`, `Tools/BuildWalkIn.ps1`, room lists from `Tools/interior_walkin.py`). A room is fitted inside the building's own shell, the doorway is cut, and E opens the real door through Oak Hill's server-decided door code. What this batch added to the pipeline is at the end.

## Survey

"Inside": **walk-in** = a real room behind the building's own opening door; **step-through** = the older room reached with a fade at the door (E); **open shell** = the model is already a hollow shell with an open doorway you can walk through, bare inside; **none**.

| Building | Town | Before | Now | Door works |
|---|---|---|---|---|
| 10 thatched houses | Oak Hill | walk-in | walk-in | yes |
| 6 corner houses | Oak Hill | step-through | walk-in, 4.7 x 6.4 m (four furnishings) | yes (tour 2026-12-11) |
| Church | Oak Hill | step-through | walk-in nave 3.6 x 10 m, 4 m high: aisle, pews, altar | yes (tour 2026-12-11) |
| Town Hall | Oak Hill | step-through | walk-in council chamber 14 x 6 m, 4 m high | yes (tour 2026-12-11) |
| Bank | Oak Hill | step-through | walk-in 4.4 x 6.6 m, banker behind the counter | yes (tour 2026-12-11) |
| Smithy | Oak Hill | step-through | walk-in shop room 3.6 x 4.1 m | yes (tour 2026-12-11) |
| Potion shop | Oak Hill | step-through | walk-in 7.1 x 4.5 m | yes (tour 2026-12-11) |
| Store | Oak Hill | step-through | step-through (its front is an open counter under an awning: no door to cut) | fade |
| Market, bank and potion stalls | Oak Hill | open-air | open-air (no inside to have) | - |
| Watchtower | Oak Hill, outposts | walk-in (the tower's own inside) | same | yes |
| Forts, castle ruins, well | Oak Hill, outposts | open-air yards | same | - |
| Homes 1-8, road homes SPM* | Silver Point | walk-in | walk-in | yes (SPM6 too, since the solid doorstep) |
| Pet, crystal, potion shops, store | Silver Point | walk-in | walk-in | yes |
| Wand shop, smithy | Silver Point | step-through | step-through (modelled shelves fill the wand shop; the smithy is an open forge arch) | fade |
| Bank | Silver Point | none | walk-in 4.2 x 4.5 m, 3.5 m high | yes (tour 2026-12-11) |
| Tavern | Silver Point | none | walk-in 6.0 x 3.8 m: bar, casks, table by the fire | yes (tour 2026-12-11) |
| Town Hall | Silver Point | none | walk-in council chamber 12.5 x 5.1 m, 4 m high | yes (tour 2026-12-11) |
| Academy | Silver Point | none | walk-in library 14 x 7.9 m, 4 m high | yes (tour 2026-12-11) |
| Broom shop | Silver Point | open bay (the keeper's) | same: the model is an open-fronted bay 3 m deep, nothing behind it to fit a room in | - |
| Great Hall | Steele Creek | none | walk-in 8.7 x 5.4 m, 5 m high, troll scale | yes (tour 2026-12-11) |
| Vault (bank) | Steele Creek | none | walk-in 7.2 x 6.5 m, 4.5 m high | yes (tour 2026-12-11) |
| Trading post | Steele Creek | open shell | walk-in 5.4 x 9.7 m, 4 m high | yes (tour 2026-12-11) |
| Grog hall | Steele Creek | open shell | walk-in 4.2 x 8.5 m, 4.5 m high | yes (tour 2026-12-11) |
| War-forge | Steele Creek | open forge bay | store room 8.1 x 3.5 m behind a door at the back of the bay | yes (tour 2026-12-11) |
| 11 troll huts | Steele Creek | step-through | walk-in 3.1 x 6.5 m, 4 m high (four furnishings) | yes (tour 2026-12-11) |
| Brew hut | Steele Creek | step-through | step-through (its front is a round serving hatch) | fade |
| Bone carver, Tanner, Caves | Steele Creek | open shell, bare | same (no room fits: modelled benches and low cave roofs inside) | open doorway |
| Watchtower | Steele Creek | none | none (2 x 0.5 m inside: too thin) | - |
| Fight pit, cairn, gate, palisade, stall, well | Steele Creek | open-air | same | - |
| Roadside wizard homes | Silver / Steele roads | step-through | walk-in (the Silver home's) | yes (tour 2026-12-11) |
| Roadside troll huts | Steele road | step-through | walk-in (the hut's); a roadside brew hut keeps its step-through | yes (tour 2026-12-11) |
| Roadside thatched houses | both roads | none | walk-in: drawn as Oak Hill's open house, each borrows one of the ten Oak Hill rooms | yes (tour 2026-12-11) |
| Blackrock | - | taken out of the game 2026-11-22 | - | - |

## Results (2026-12-11, after merging main)

- **Door test:** `-WalkInTour` over all 56 walk-in rooms (`Saved/Logs/r2tour3.log`): **56 of 56 open, he walks in and walks back out** (Oak Hill 11: bank, church, town hall, smithy, potion shop and the six corner houses; Silver Point 16; Steele Creek 16; 13 huts and homes along the roads).. No ground comes up through any floor (closest: 1 to 2 cm under, at the two smithies, the Vault and the Grog hall). The road's thatched houses (9) log `an open thatched house` and use Oak Hill's own tested open house; they are not in the tour.
- **Two rounds of fixes.** Round 1 (after the first tour): a narrow door's open leaf no longer blocks you (corner houses, potion shop); floors raised to the street (tavern, troll hut, Silver town hall, trading post). Round 2: raising a floor had left only the shell's sliced sheets under the doorway in the solid copy, and a bare sheet edge is not ground to the character, so a 2 to 16 cm rise stopped him at every troll hut and the tavern. **Method changed, not the numbers:** the solid copy now gets a solid doorstep (`interior_open.py`), which also let him into the road home SPM6 at last. The tour now steers back to the door's middle on the way out (furniture had turned him into the wall beside two corner-house doors).
- **Online:** `Tools/map_net.sh`: all 24 world hash lines equal on the server and the client; 56 walk-in rooms on both; no server errors.
- **Pictures** (six views a design, half size): `Docs/Polish/rooms2_<Id>.jpg` for Bank, Church, House_CLN1, PotionShop, Smithy, TownHall, SP_Academy, SP_Bank, SP_Tavern, SP_TownHall, SC_Bank, SC_GreatHall, SC_GrogHall, SC_House1, SC_Smithy, SC_Store. In the Silver Point and Smithy sheets the door is shut and he is not in view: the camera's clock ran ahead of the tour's there; the tour log is the door test.
- **Shattering found:** two older prop models, `SM_Int_Scroll` and `SM_Int_Tapestry`, are shattered in the game (most triangles missing: `Docs/Polish/rooms2_broken_scroll_tapestry.jpg`). `interior_walkin.py` now leaves both out of every walk-in list (`BROKEN`); the two step-through lists `Interior_SP_CrystalShop.csv` and `Interior_SP_WandShop.csv` still name them. Both models need remaking. The dark slivers in the Grog hall and Trading post sheets are the camera standing inside the keeper, not a broken model.
- **Sawteeth on the potion shop's arch:** faces lying across the outer end of the cut went or stayed whole; the cut now slices there too (all 21 shells re-cut).
- **Frame cost** (editor -game, 1080p, HIGH, solo window, whole frame in ms; `Saved/rooms2_scratch/cost.sh`, `cost2.sh`):
  - *At the plazas* (every fit against only the five older Silver fits, two runs each): Oak Hill 14.4 / 14.3 against 14.6 / 14.3; Steele Creek 13.5 / 13.4 against 13.3 / 13.3: no change (the rooms are only built within 6 m of a door). The Silver Point view chosen stood inside the bank and is not a street figure.
  - *4.5 m outside a door, its room built* (against no rooms at all): Silver store 9.55 / 9.55, Silver bank 10.72 / 10.63, tavern 9.74 / 9.69, Oak Hill bank 11.40 / 10.82, Oak Hill town hall 10.28 / 10.08, Great Hall 10.16 / 10.11: +0.0 to +0.6 ms.
  - ***Inside a room it is dear, and dearer with every shadow-casting light*:** Silver store (the older room, one chandelier) 16.2; Silver bank (one) 16.1; Great Hall (the hearth) 15.9; Oak Hill bank (two chandeliers) 22.7; tavern (hearth and chandelier) 22.0; **Oak Hill town hall (hearth and three chandeliers) 30.9**. About +6 ms for each light that casts shadows (a walk-in room's hearth and every `SM_Lamp_001` chandelier do: `HouseInterior.cpp`, `SetCastShadows`), over a street at about 10. The church (two), the Academy (three) and Silver Point's town hall (hearth and three) will be the same. Not fixed here: it is a looks decision as well (a light without shadows shines through the walls onto the street). The way to try first: one shadow-casting light a room (the plan's own rule, `Docs/InteriorsPlan.md`), the others shadowless with their reach kept inside the room's box, then measure again.
  - **Fixed 2026-12-11 (owner: "let's go with your pick on the shadows"): shadows only from the nearest lights.** Every hearth and chandelier keeps its light, colour and reach; each is now a shadowless light plus a shadowed twin, the brightness shared between them, and only the `jeeb.Room.ShadowLights` (2) nearest the camera (the room you are in first; 30% hysteresis) carry it on the twin, fading over `jeeb.Room.ShadowFade` (0.6 s). The shadowless lights of a walk-in room (lamps, fills, window light) light only lighting channel 1 (`jeeb.Room.Channel`): the room's furniture, door, cut-open shell, things in the room and people, so nothing shines through a wall onto the street. ProfileGPU showed the cost was Nanite culling every instance in the world twice for each of a cube shadow's six faces: while a room light shadows, `r.Shadow.NaniteUseHZB` goes to 0 (`jeeb.Room.ShadowHZB`), and the twins draw at half shadow-map size (`jeeb.Room.ShadowRes` 0.5). Frame ms before / after (N=2) / N=1: OH bank 22.5/16.9/14.3, Great Hall 15.9/13.1/13.1, SP bank 16.1/12.7/12.7, SP store 16.0/12.7/12.7, tavern 21.9/16.3/13.5, OH town hall 30.7/16.5/13.8, church 22.9/17.7/15.2, SP town hall 30.5/15.4/12.7, Academy 26.9/15.9/13.1; street 14.3/14.4/14.3. Pictures: `Docs/Polish/rooms2_shadows_townhall.jpg`, `_tavern.jpg` (left before, right after), `_outside_night.jpg` (outside both at night with no shadows: no light through the walls).
- **Open:** the plain rectangular lining inside a stone arch reads as set in rather than built (town halls, potion shop, banks); its colour comes out black at the Grog hall and pale cream at the Vault; the church nave is narrow (3.6 m, all the shell allows); weapons on the Oak Hill smithy's counter stand on their points. Codex's art opinion could not be had (its plan's limit was used up until the evening); the question is in `Saved/Codex/20261211_131253_eyes.md.log`.

## What changed in the pipeline

- `interior_doors.csv` has new optional columns. `Scale`: the scale the building is drawn at; every number of the row and of its fit is then in drawn cm (Oak Hill's and Steele Creek's models are drawn at 0.65 to 1.35). `MaxH`: the highest ceiling to try (halls). `Open`: the shell's doorway is already an open hole (give `FaceY`, the wall's plane, and `Floor`). `Pass`: a longer passage than 1.6 m.
- `interior_fit.py`: the threshold is no longer fooled by door knobs; a room under 6 m2 counts as no fit; `FIT_PROFILE=1` and `FIT_DEBUG=1` print what it measured.
- `InteriorFits.csv` carries `Scale`; `AHouseInterior::FindFit(Model, Scale)` only matches a building drawn at that scale, so the same model at another scale keeps its step-through room.
- `interior_walkin.py` programs: `church`, `hall`, `library`, `tavern`, `bank`, `cottage`, `forge`, and the trolls' `troll_hall`, `troll_home`, `troll_shop`, `troll_den` (furniture at 1.3 times, torches, the great hearth).
- The towns: `ATownLabTown` (ids `OH_W_<Id>`, corner houses the pool `OHCornerW_A..D`), `ASteeleCreekTown` (`SC_W_<Name>`, huts `TrollHutW_A..D`), `AOpenWorld` roadside houses.
