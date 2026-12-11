# rooms2 RESUME (insides for every building; copy ../JeebsAgents/rooms2, branch agent/rooms2; never push)
Owner: "I want to be able to go into all buildings ... make insides to everything like the church and the town hall and all other buildings".
Brief: survey table Docs/Polish/Rooms.md (written; fill in "Door works" from the tour); walk-in rooms through the existing pipeline
(Docs/Interiors/WalkIn.md); checks: Tools/map_net.sh hashes, frame cost in one uqueue solo window, close-up pictures, 1-2 AskCodex --eyes
(from the main folder); final report (<25 lines) via SubagentHandback. Don't touch caves/water/troll animator/terrain generators.

## State at the pause (2026-12-11 ~08:45): ONE WIP commit on agent/rooms2 holds everything (all three towns + road houses)
- Pipeline: interior_doors.csv (+Scale, MaxH, Open, Pass), interior_fit.py, interior_open.py, interior_walkin.py (new programs), InteriorFits.csv (+Scale).
- All 16 fitted shells are cut and imported (Content/TownLab/*/SM_TL_*Open + _Col), incl. the re-cut Tavern, Silver TownHall, TrollHut, TradingPost.
- Room lists regenerated ("WALKIN ok").
- C++ edited; the copy's BINARIES ARE STALE: built before two source fixes. FIRST STEP: `bash Saved/rooms2_scratch/build.sh` (log Saved/rooms2_scratch/build.log).
  Uncompiled fixes: (1) HouseInterior.cpp: open leaf of a walk-in door < 125 cm wide ignores pawns (corner houses + Oak Hill potion shop
  were STUCK on DoorSolid); (2) OpenWorldActor.cpp: thatched road houses compare Sc to the model's scale (0 of them opened before).

## First tour (Saved/Logs/r2tour.log, 56 rooms, old binaries)
GOT IN and OUT: Oak Hill Bank, Church, TownHall, Smithy; Silver Bank, TownHall, Academy + all old Silver rooms; Steele GreatHall, Bank(Vault),
GrogHall, Smithy(WarForge), Store(TradingPost), all 11 huts (SC_House*), road huts SC1.. and road wizard homes SR*/SPM*.
FAILED then, fixed since, NOT re-tested: 6 corner houses + PotionShop (narrow door leaf, fix 1); SP_Tavern (head hit the lintel: floor was
16 cm under the cobbles; Floor=15, DoorH 205, re-cut); terrain 4-13 cm over hut floors (TrollHut Floor=16, re-cut);
SP_TownHall ground 5 cm over floor (Floor=7); TradingPost plinth 3 cm over floor (Floor=137).
Harmless: STUCK lines on a furniture box at the end of the walk (he walks straight to the back); GreatHall exit brushes a town prop off its porch.

## Restart 2026-12-11 12:00 (fresh agent)
- Main merged (ba8f3e8e + e4fcb988 notes fix); built OK. NOTE: `python` is not on PATH: use Blender's ("/c/Program Files/Blender Foundation/Blender 5.2/5.2/python/bin/python.exe").
- Tour 2 (Saved/Logs/r2tour2.log, all 56; summary: `$PY Saved/rooms2_scratch/toursum.py LOG`): 35 in and out. Corner houses + PotionShop now get IN.
  Failed: all huts (SC_House*, SC*) + SP_Tavern stuck at the threshold: floor raised over the street left the solid copy's sliced sheets
  under the doorway (bare edges are not walkable). 2 corner houses did not get OUT (tour bot walked into the jamb after furniture turned him). TownHall not reached (800 s too short: use 900).
- Round 2 fix (running at 12:55 as one background chain; marker Saved/rooms2_scratch/r3.done): interior_open.py solid copy gets a sill box
  (threshold top, to face+16 cm, 30 cm down); tour steers to the door's middle on the way out; `cut_import.sh ""` (all 21), build.sh, tour r2tour3 (900 s).
- If round 2 still fails: that is the two-round limit: report with the log lines, change the method (not values).
- Then: pictures (16 designs, walkin_eyes.py on r2tour3.log), AskCodex --eyes, map_net, cost (Saved/rooms2_scratch/cost.sh: plazas with all fits vs only main's five Silver fits), docs, commit.

## 14:10 state: nearly done (commits 45f051f8 doorstep fix, 0f6abb5b props/sawteeth/docs)
- Tour 3: 56 of 56 in and out. map_net: 24 hash lines equal, 56 rooms both sides. Pictures in Docs/Polish/rooms2_*.jpg. Codex --eyes: its limit was used up (retry after 17:10; question in main Saved/Codex/20261211_131253_eyes.md.log).
- Frame cost (1080p HIGH, frame ms): plazas Oak Hill 14.4 vs 14.6 before, Steele 13.5 vs 13.3 (no change). My Silver "plaza" eye stood inside the bank (not valid).
  4.5 m outside six doors, rooms loaded vs no fits: +0.0 to +0.6 ms (town hall worst). Inside-room run r2cost_in (Saved/rooms2_scratch/cost3.txt) was queued at 14:10.
- Inside rooms: store 16.2, SP bank 16.1, Great Hall 15.9, OH bank 22.7, tavern 22.0, OH town hall 30.9 ms (about +6 ms per shadowed light). Written in Rooms.md, committed. Task reported; nothing left but the open items in Rooms.md.

## Next
1. build.sh, then `bash Saved/rooms2_scratch/r2_run.sh r2tour2 330 -WalkInTour=Church+TownHall+Bank+Smithy+PotionShop+House_CLN1+House_SW1+SP_Bank+SP_Tavern+SP_TownHall+SP_Academy+SC_GreatHall+SC_Bank+SC_Store+SC_GrogHall+SC_Smithy+SC_House1+SC1+SC6+SR2`
   grep JEEBTOUR (GOT IN/OUT, DID NOT, FOREIGN), "WALK-IN GROUND", "an open thatched house" (road thatched houses are open houses, not in the tour: check by picture).
2. Pictures: `python Tools/walkin_eyes.py Saved/Logs/r2tour2.log Id+Id` gives -ShotEyes for the same tour; sheets with Tools/banker_sheet.ps1; half-size jpg into Docs/Polish/; check shatter/see-through at the cut doorways (Open=1 shells GrogHall/TradingPost had 0-6 faces cut), keepers at counters, light in the big halls (LightScale now up to 1.8).
3. AskCodex --eyes once; `timeout 2400 bash Tools/map_net.sh` (Oak Hill and Steele hashes change: rooms hashed in; server must equal client);
   frame cost at the three plazas in one `uqueue.sh solo` window (see Tools/room_cost.sh for the pattern); Tools/portal_net.sh for one new door.
4. Fill Rooms.md results, update Docs/Interiors/WalkIn.md (new columns/programs), delete Saved/Shots, commit, SubagentHandback.
No fit / left as is: Oak Hill Store, Silver WandShop + Smith, BrewHut (step-through); BroomShop, BoneCarver, Tanner, Caves (bare open shells); troll Watchtower.
Open, not started: SPM6 step too high, pet shop pale band. Existing Silver room lists changed by a wall piece or candle (new hearth rule).
Scratch tools here: build.sh, cut_import.sh Names, r2_run.sh, fit.sh, setdoor.py, r2_plan.py, r2_front.py, r2_probe.py, dbg.py.
