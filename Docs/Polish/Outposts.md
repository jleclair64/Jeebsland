# Outposts: walk-in watchtower, PvP towers and forts (2026-12-09 to 12-11, agent outposts)
Plan and measurements: `Docs/OutpostsPlan.md`. Test steps: `Docs/HowToTest.md` "Outposts". Code: `Outposts.cpp`, list `Content/Data/Outposts.csv`.

## Pictures (all new, no "before": the towers and forts did not exist; Oak Hill's tower was a solid model)
- `outposts_tower_four_sides.jpg`: Quarrel Watch from four sides, 25 m out (no shattering, flecks or wrong-facing faces seen).
- `outposts_tower_door_and_stair.jpg`: the real door with two tollmen; the wall close up; the lit stair inside; looking up the spiral.
- `outposts_balcony_and_fort.jpg`: the balcony with its well, rail and chest; Tollgate Fort from 30 m and from above.
- `outposts_fort_yard_and_far.jpg`: the fort's yard with garrison and chests under the plank walk; Oak Hill's tower from above; the fort at 60 m and 150 m.
- `outposts_oakhill_tower_door.jpg`: Oak Hill's tower turned a quarter (plot 32, door now faces east onto open grass; the north fort is 18 m south).

## What was checked
- **Same world everywhere:** `Tools/map_net.sh`: every world hash equal on server and client. New lines `JEEBOUTPOST all bb7dbc69`,
  `JEEBOUTPOST built 51e8b0c3` (8 outposts, 11 chests, 5 doors, built in 6.3 ms). Changed by the outposts' level pads, tree-free door
  lanes and Oak Hill's turned tower: ROADS eased Oak, HILLS stats, OPEN stats, WATER pads, CAVE shells, OAK built, FOREST, FILL, FOE camps.
- **Online:** `Tools/outpost_net.sh` (server + two players): 11 passed, 0 failed, plus the stair walk passing on the player's machine too
  (66 spots, none blocked for a troll, biggest step 18 cm, ends 1179 cm up on the balcony). Garrisons sleep with nobody near, wake and
  attack 11 m before the gate, can be beaten; A empties the hoard chest (ingots 823 -> 824), B finds it empty; the door opens from the server.
- **Smearing:** a 120 fps HIGH film (240 frames, camera turning and sliding) past the fort's gate and garrison: no ghosts or smears.
- **Frame cost:** see below.

## Frame cost (editor, solo, 1920x1080; `Tools/outpost_cost.sh`; ms per frame, with outposts / `-NoOutposts`)
Two views: 30 m before Tollgate Fort's gate (garrison in view), 10 m before Quarrel Watch's door. Only runs in the same solo window are
compared (the same baseline moved 6.0 -> 6.9 ms between windows on a busy PC).
- **Buildings alone** (`-dpcvars=jeeb.Outposts.Foes=0` vs `-NoOutposts`, LOW, same window): fort 6.03 vs 5.97 (+0.06); tower 6.17 vs 6.67
  (-0.5: the tower hides the land behind it, 3.1 M triangles instead of 6.2 M). HIGH (GPU): fort 6.64 vs 6.79, tower 6.25 vs 6.96: no cost.
- **The garrison** (all vs `Foes=0`, LOW, same window): fort 7.5 vs 6.96 (+0.5 ms; +170 draws, +1.0 M triangles for five full knight bodies
  in view), tower 7.65 vs 6.85 (+0.8, game thread). The same order as the bandit camps (ProjectNotes: awake foes 0.25 to 0.5 ms near a camp).
  The garrisons were asleep in these runs (nearest player 800 m+); asleep, a foe thinks and poses once a second.
- If it matters later: the foes' bodies are the player's full knight (procedural parts); NPC-style LODs and 30 m shadows would cut both.

## Still open
- The fort's gate leaves read as flat orange slabs (the existing `SM_TL_Fort` model; likely the same cause as the troll tower's door:
  pieces without their own UVs sampling one corner of the texture; fix as in `Tools/troll_tower_door.py`).
- The underside of the spiral stair shows long radial streaks of wood texture looking straight up (only seen from the foot of the stair).
- Codex had no usage left (until 01:11) when asked for its look; no second opinion on these pictures yet.
