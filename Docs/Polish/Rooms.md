# Insides for every building (2026-12-11, agent rooms2)

Owner: "I want to be able to go into all buildings ... make insides to everything like the church and the town hall and all other buildings".

Method: the walk-in pipeline of `Docs/Interiors/WalkIn.md` (one row per design in `Tools/interior_doors.csv`, `Tools/BuildWalkIn.ps1`, room lists from `Tools/interior_walkin.py`). A room is fitted inside the building's own shell, the doorway is cut, and E opens the real door through Oak Hill's server-decided door code. What this batch added to the pipeline is at the end.

## Survey

"Inside": **walk-in** = a real room behind the building's own opening door; **step-through** = the older room reached with a fade at the door (E); **open shell** = the model is already a hollow shell with an open doorway you can walk through, bare inside; **none**.

| Building | Town | Before | Now | Door works |
|---|---|---|---|---|
| 10 thatched houses | Oak Hill | walk-in | walk-in | yes |
| 6 corner houses | Oak Hill | step-through | walk-in, 4.7 x 6.4 m (four furnishings) | see Results |
| Church | Oak Hill | step-through | walk-in nave 3.6 x 10 m, 4 m high: aisle, pews, altar | see Results |
| Town Hall | Oak Hill | step-through | walk-in council chamber 14 x 6 m, 4 m high | see Results |
| Bank | Oak Hill | step-through | walk-in 4.4 x 6.6 m, banker behind the counter | see Results |
| Smithy | Oak Hill | step-through | walk-in shop room 3.6 x 4.1 m | see Results |
| Potion shop | Oak Hill | step-through | walk-in 7.1 x 4.5 m | see Results |
| Store | Oak Hill | step-through | step-through (its front is an open counter under an awning: no door to cut) | fade |
| Market, bank and potion stalls | Oak Hill | open-air | open-air (no inside to have) | - |
| Watchtower | Oak Hill, outposts | walk-in (the tower's own inside) | same | yes |
| Forts, castle ruins, well | Oak Hill, outposts | open-air yards | same | - |
| Homes 1-8, road homes SPM* | Silver Point | walk-in | walk-in | yes (SPM6: step too high, open) |
| Pet, crystal, potion shops, store | Silver Point | walk-in | walk-in | yes |
| Wand shop, smithy | Silver Point | step-through | step-through (modelled shelves fill the wand shop; the smithy is an open forge arch) | fade |
| Bank | Silver Point | none | walk-in 4.2 x 4.5 m, 3.5 m high | see Results |
| Tavern | Silver Point | none | walk-in 6.0 x 3.8 m: bar, casks, table by the fire | see Results |
| Town Hall | Silver Point | none | walk-in council chamber 12.5 x 5.1 m, 4 m high | see Results |
| Academy | Silver Point | none | walk-in library 14 x 7.9 m, 4 m high | see Results |
| Broom shop | Silver Point | open bay (the keeper's) | same: the model is an open-fronted bay 3 m deep, nothing behind it to fit a room in | - |
| Great Hall | Steele Creek | none | walk-in 8.7 x 5.4 m, 5 m high, troll scale | see Results |
| Vault (bank) | Steele Creek | none | walk-in 7.2 x 6.5 m, 4.5 m high | see Results |
| Trading post | Steele Creek | open shell | walk-in 5.4 x 9.7 m, 4 m high | see Results |
| Grog hall | Steele Creek | open shell | walk-in 4.2 x 8.5 m, 4.5 m high | see Results |
| War-forge | Steele Creek | open forge bay | store room 8.1 x 3.5 m behind a door at the back of the bay | see Results |
| 11 troll huts | Steele Creek | step-through | walk-in 3.1 x 6.5 m, 4 m high (four furnishings) | see Results |
| Brew hut | Steele Creek | step-through | step-through (its front is a round serving hatch) | fade |
| Bone carver, Tanner, Caves | Steele Creek | open shell, bare | same (no room fits: modelled benches and low cave roofs inside) | open doorway |
| Watchtower | Steele Creek | none | none (2 x 0.5 m inside: too thin) | - |
| Fight pit, cairn, gate, palisade, stall, well | Steele Creek | open-air | same | - |
| Roadside wizard homes | Silver / Steele roads | step-through | walk-in (the Silver home's) | see Results |
| Roadside troll huts | Steele road | step-through | walk-in (the hut's); a roadside brew hut keeps its step-through | see Results |
| Roadside thatched houses | both roads | none | walk-in: drawn as Oak Hill's open house, each borrows one of the ten Oak Hill rooms | see Results |
| Blackrock | - | taken out of the game 2026-11-22 | - | - |

## What changed in the pipeline

- `interior_doors.csv` has new optional columns. `Scale`: the scale the building is drawn at; every number of the row and of its fit is then in drawn cm (Oak Hill's and Steele Creek's models are drawn at 0.65 to 1.35). `MaxH`: the highest ceiling to try (halls). `Open`: the shell's doorway is already an open hole (give `FaceY`, the wall's plane, and `Floor`). `Pass`: a longer passage than 1.6 m.
- `interior_fit.py`: the threshold is no longer fooled by door knobs; a room under 6 m2 counts as no fit; `FIT_PROFILE=1` and `FIT_DEBUG=1` print what it measured.
- `InteriorFits.csv` carries `Scale`; `AHouseInterior::FindFit(Model, Scale)` only matches a building drawn at that scale, so the same model at another scale keeps its step-through room.
- `interior_walkin.py` programs: `church`, `hall`, `library`, `tavern`, `bank`, `cottage`, `forge`, and the trolls' `troll_hall`, `troll_home`, `troll_shop`, `troll_den` (furniture at 1.3 times, torches, the great hearth).
- The towns: `ATownLabTown` (ids `OH_W_<Id>`, corner houses the pool `OHCornerW_A..D`), `ASteeleCreekTown` (`SC_W_<Name>`, huts `TrollHutW_A..D`), `AOpenWorld` roadside houses.
