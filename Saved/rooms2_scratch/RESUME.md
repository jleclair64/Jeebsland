# rooms2 RESUME (insides for every building; copy ../JeebsAgents/rooms2, branch agent/rooms2; never push)
Owner: "I want to be able to go into all buildings ... make insides to everything like the church and the town hall and all other buildings".
Brief: survey table Docs/Polish/Rooms.md (written; fill in "Door works" from the tour); walk-in rooms through the existing pipeline
## (older rooms work done and reported: tour 56/56, commits up to 4224083d; details in git log and Docs/Polish/Rooms.md)

## NEW TASK 2026-12-11 evening: shadows only from the nearest lights (owner: "go with your pick on the shadows")
- Main merged (fe2a298d; KnightClips.bin conflict took main's; leave KnightClips.bin uncommitted after).
- Engine options weighed: VSM off project-wide (pine woods), MegaLights/RT off, mesh distance fields off: none usable cheaply -> own manager.
- Code (HouseInterior.cpp/.h): each shadowed light (hearth/chandelier) = shadowless light + shadowed twin, brightness shared by ShadowMix
  (fade jeeb.Room.ShadowFade 0.6 s); PickShadows (static, once a frame) picks jeeb.Room.ShadowLights (default 2) nearest the camera
  (camera's room first, ahead before behind, 30% hysteresis). jeeb.Room.Channel 1: walk-in rooms' shadowless lights (lamps, fills, window)
  on lighting channel 1 only; pieces, door, the *Open shell, actors in the room box and all pawns take channel 1 too (no bleed through walls).
- Scripts: Saved/rooms2_scratch/shcost.sh (solo, 3 runs 99/2/0, 10 eyes: 0 OHbank 1 GreatHall 2 SPbank 3 SPstore 4 tavern 5 OHtownhall
  6 church 7 SPtownhall 8 SPacademy 9 street), shpics.sh (town hall + tavern 99 vs 2, outside at night with 0).
## Next: build (build.sh) -> shcost.sh + shpics.sh -> check pics (half size, Docs/Polish/rooms2_shadows_*.jpg) -> tour
   (r2_run.sh r2tour4 900 -WalkInTour) -> Rooms.md/HowToTest notes -> commit -> SubagentHandback (<15 lines).
## Results so far (1080p HIGH frame ms; eyes as shcost.sh)
- Before (all shadowed, r2sh_99): OHbank 22.5, GreatHall 15.9, SPbank 16.1, SPstore 16.0, tavern 21.9, OHtownhall 30.7, church 22.9,
  SPtownhall 30.5, SPacademy 26.9, street 14.3. None shadowed (r2sh_0): rooms 10.1-12.5, street 14.0.  N=2 (r2sh_2): TH 21.8, SPTH 21.1, Acad 22.1, rest same.
- ProfileGPU (r2shp.log): the cost is "Nanite Cubemap": InstanceCull over the whole world, main+post pass, x6 faces; raster tiny.
  r.Shadow.NaniteUseHZB 0: bank 2 lights 22.5 -> 17.7 (also sun CSM Nanite 1.26 -> 0.70). Added jeeb.Room.ShadowHZB (off while a twin shadows)
  and jeeb.Room.ShadowRes 0.5 (twin ShadowResolutionScale). Rebuilt; shcost.sh now runs N=2 and N=1 (r2sh2_*), shpics2.sh after pictures.
- Pictures Docs/Polish/rooms2_shadows_{townhall,tavern,outside_night}.jpg (first round; redo townhall/tavern right half from r2shpics2_0/1).
- If still > street+3: spot-light twins (1 face instead of 6) were the next idea (cone max 80 deg leaves a horizon ring: look risk).
