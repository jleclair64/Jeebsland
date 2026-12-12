# Walk-in rooms in any building

Started 2026-12-09 by agent banker for Silver Point. The owner asked why Silver Point's doors don't work like Oak Hill's, and to make them the same. The method is general, so a later agent can give any building an inside the same way: the church, the town halls, the academy, the troll buildings.

A walk-in room is a real room behind the building's real door, at street level. The doorway is cut into the shell. E opens and shuts the door through the same server-decided door code as Oak Hill's house: `EInvOp::HouseDoor`, `AKnightGameState`'s Doors list and the auto-close. You walk in and out, and the room shows through the open door. Step-through "portal" rooms (the room 600 m up, entered with a fade) stay for buildings where no room fits, and for `-PortalRooms`.

## The pipeline, per building design

Run everything with `Tools/BuildWalkIn.ps1 [-Export] [-Only A,B] [-NoFit] [-NoImport]`. Close the editor on that project first, and in an agent copy queue it with uqueue.

1. **The painted door: `Tools/interior_doors.csv`.** This is the only hand input. Each row has:
   - `Model`: the `JeebOakHill::Models()` name.
   - `Mesh`: the drawn mesh. Its `_Col` sits beside it.
   - `Side`: which wall the door is on in the model frame (`+Y`, `+X`, `-Y`, `-X`). All the TownLab and Meshy buildings have their door on `+Y`, because DoorYaw is 90.
   - `DoorX`: the painted door's middle along that wall, in cm.
   - `DoorW`, `DoorH`: the doorway to cut. It must be at least 95 wide for a knight; troll doors are bigger.
   - Optional: `FaceY` and `Floor` to override the measured values, and `X0,X1,Y0,Y1,H` to give the room box instead of growing it.

   Read DoorX and the width off a front render of the model. Saved/banker_scratch had `sp_views.py`, which draws a 50 cm grid with x = 0 at the centre.
2. **Export: `Tools/walkin_export.py` (`-Export`).** It writes the shells out at full detail. Unreal's FBX export of a Nanite mesh writes only its coarse fallback (8k of the home's 38k triangles), so Nanite is switched off in memory first and never saved.
3. **Fit: `Tools/interior_fit.py`** writes `Content/Data/InteriorFits.csv`, which the game reads. It measures two things:
   - The door's face, from rays in from the street over the door's height.
   - The threshold, from a ray down onto the top step.

   Then it grows the biggest box behind the door. The room's 15 cm walls, 10 cm ceiling and a 4 cm margin may not touch the shell anywhere. Rays out of every wall and up from the ceiling must meet the shell, so nothing pokes out of a wall or the roof. The door must sit in the box's front wall with a 7 cm jamb each side, and the passage from the face to the room may be at most 1.6 m long. It tries heights from 3.0 to 2.4 m, scored by floor area with full credit from 2.7 m. `Clash` and `Leak` must both be 0. A row that fails is skipped, and that building keeps its portal.
4. **Cut: `Tools/interior_open.py`** cuts the doorway into the shell and into its solid copy, using the same bisect-and-delete as `interior_house_open.py`.
   - It cuts the passage from the room's front wall out to 15 cm in front of the face, DoorW wide and DoorH tall from 2 cm under the threshold.
   - The solid copy is also cleared from 15 cm to 1 m in front of the face, from 30 cm over the threshold up (2026-12-11): the store's collision model stood 31 cm proud of its drawn door and stopped him there. The steps below stay, so he can still climb them.
   - The room's own box, floor to ceiling, is cleared of shell faces too (none of the five Silver designs had any).
   - It lines the passage with jambs, a head and a threshold board, coloured from the door frame's own texture patch and marked "not glass" in the vertex colour.
   - The solid copy gets solid jambs and a solid head.
   - The solid copy also gets a **solid doorstep** (2026-12-11): the threshold's top from the room's front wall out to 16 cm past the face, 30 cm deep. A floor set above the street otherwise leaves only the shell's sliced sheets under the doorway, and a sheet's bare top edge is not ground to the character: a 2 to 16 cm rise stopped him at the trolls' huts and Silver Point's tavern.
   - The outer end of the cut (15 cm past the face) is always sliced, so no face lies across it (the potion shop's arch had a row of sawteeth there).
   - `interior_doors.csv` columns added by the all-buildings pass: `Scale` (the scale the building is drawn at; the row and its fit are then in drawn cm), `MaxH` (highest ceiling to try), `Open` (the doorway is already a hole: give `FaceY` and `Floor`), `Pass` (a passage longer than 1.6 m).
   - Output is `<Mesh>Open.fbx` and `<Mesh>Open_Col.fbx`.
5. **Import: `Tools/walkin_import.py`** imports them as `<Mesh>Open` and `<Mesh>Open_Col` beside the closed meshes. The shell keeps the closed mesh's material and its Nanite setting. The solid copy uses complex-as-simple collision. The closed meshes stay for `-PortalRooms` and the roadside houses.
6. **Rooms: `Tools/interior_walkin.py`** writes `Content/Data/Interior_<Id>.csv`. It needs no build: the game reads the lists at start. Programs: `church`, `hall`, `library`, `tavern`, `bank`, `cottage`, `forge`, `troll_hall`, `troll_home`, `troll_shop`, `troll_den` (plus the Silver shops'); each places a piece only where the room's check passes, so it adapts to any fitted box. Models named in its `BROKEN` list are left out of every list (2026-12-11: `SM_Int_Scroll`, `SM_Int_Tapestry`, both shattered in the game).
   - **`ROOMS` list:** each entry is (room list id, fit Model, program, title, options). Ids ending A..H form a pool, and `"WizHomeW_*"` picks one per building by its id.
   - **Frame:** the standard one AHouseInterior's door code uses, the same as Oak Hill's house. The door's middle is at X 27, the front wall's room face at Y 230 (+Y out), and the planks' top at Z 3. The fit box is moved there.
   - **`shell()`:** builds the floor, the ceiling, walls tiled to any length, and the doorway (DoorW + 14 wide with a lintel over it). It adds a beam every 2.2 m and corner posts, and optionally a hearth on the west wall.
   - **Programs** (`home`, `shop`): they place pieces through `attempt()`, which keeps a piece only if `WRoom.check()` still passes. The check covers: nothing through a wall, the floor or the ceiling; nothing in the door's swing or the doorway's path; no lane or keeper spot blocked; no floor pieces overlapping.
   - **Placement helpers:** `against()` (a wall, or its corners first), `hang_any()`, `free()` (open floor) and `counter()`. `counter()` puts the counter on the back or a side wall, shrinks it to fit, puts the KEEPER behind it facing out, and keeps a lane from the door to its front.
   - **New programs:** add a function and an entry in `PROGRAMS`. A town hall or church program would mostly be `against()`/`free()` calls with its own kit.

## In the game

- `AHouseInterior::FindFit(Model)` reads InteriorFits.csv.
- `WalkInMesh(Model)` returns the `...Open` path, or empty with `-PortalRooms` (non-Shipping) or when there is no fit.
- `SpawnWalkIn(Owner, Id, File, Model, MeshXf)` places the room in the drawn building's transform: turned from the door's wall, the door's middle on DoorX, the front wall on the fit's Y1, the planks on the threshold. It sets the door's size (`SetDoorSize`: hinge, swing and clear zones follow the width) and `bWalkIn`.
- Lights: `BuildWindowView`'s fill, corner and window lights were placed for the standard 9.5 x 5.45 m room. In a walk-in room they move in proportion to its own box, and their lumens scale by its floor area against the standard room (`LightScale`, 0.35 to 1). Before this, the window light stood in the pet shop's back wall: a white strip on the floor and glare on the plaster.
- **Step ramps** (2026-12-11, agent doorsteps): the steps up to a walk-in door get a hidden, pawn-only ramp over their noses (`BuildStepRamp`, next frame after the room spawns): the building's own solid (the owner's components) and `JeebTerrain::DrawnHeight` are measured down three lines across the doorway every 5 cm for 4 m, then a line is laid from the landing's edge that never dips under the profile nor falls faster than 32 degrees, out until it meets the ground. Steps under 12 cm get none, a drop over 45 cm (the Great Hall's porch edge) none. Traces, feet and camera still see the real treads (the ramp blocks only the Pawn channel; tags `JeebNoMantle`, `JeebStepRamp`). `JEEBSTEPRAMP` logs each; `-NoStepRamp` (test builds) turns them off. Why: the wizard home's five 21 cm steps, 30 cm deep, made the engine's step-up fail now and then (14 of 56 doors in one tour, 1 in the next, the same code).
- The room's solid boxes and its door exist on every machine. The door's state is the server's.
- `KeeperSpot` (NpcLife's shop keepers), `PortalNear` (street counters stand down) and `InPortalRoom` (no broom indoors; for walk-in rooms only inside the walls) all cover walk-in rooms.
- A town drawing buildings needs a design's open kit, plus `SpawnWalkIn` with the transform it drew the building at. See `AOpenWorld::BuildHouses`: `SilverPath`, `LastPut`.

## Tests

`-WalkInTour[=Id+Id]` (test builds; add `-JeebShot`, or the game stops at the login menu) walks him into and out of every walk-in room in turn and logs `JEEBTOUR`:
- `GOT IN` / `GOT OUT` (or `DID NOT`); `STUCK on <actor> / <component> at (x, y, z)` names whatever stops him on the way in or out.
- `room scan, N foreign hits`: traces down a 10 x 10 grid in each room and names anything that isn't the room's own (the keeper shows here, nothing else should).
- `step profile` / `drawn ground` (2026-12-11): what he stands on every 10 cm from the door out (height over the planks; R the room incl. its step ramp, O the open world's solids, F a foundation, G the ground) and the drawn ground. A `STUCK on <room> / BoxComponent` well inside the room (Y under 230) at the end of the walk in is his own furniture or back wall, not the door: those rooms pass.
- E again on the way out if the door shut by itself while he was deep inside (the store's 5.8 m room).
- `JEEBINT WALK-IN GROUND` (at spawn): how far the ground lies under each room's floor.
- On the way out he steers back to the door's middle, as a player would (2026-12-11). All rooms take 12 s each: give the run 900 s for the 56.
- A short summary of a tour log (in and out per room, foreign hits, ground near a floor): `python Tools/walkin_toursum.py <log>`.

All buildings (2026-12-11, `Docs/Polish/Rooms.md`): 56 of 56 walk-in rooms pass the tour, the road home SPM6 included.

For pictures, add the output of `python Tools/walkin_eyes.py <an earlier run's log> [Id+Id]` (any Python 3, e.g. Blender's). During the tour the eyes only watch; they no longer move him. Without eyes, `-JeebShot` would quit at 11 s; the tour keeps it running.

## Silver Point (2026-12-09)

| Design | Result |
|---|---|
| SilverHome | walk-in, 2.8 x 3.45 m. Also the road homes SPM*. |
| SilverPetShop | walk-in, 6.7 x 4.25 m |
| SilverCrystalShop | walk-in, 4.05 x 2.6 m |
| SilverStore | walk-in, 3.3 x 5.8 m |
| SilverPotionShop | walk-in, 4.1 x 4.4 m |
| SilverWandShop | portal: modelled shelves and cases fill its small inside |
| SilverSmith | portal: its front is an open forge arch with the forge in it, no door to cut |

The Bank, Tavern, TownHall, Academy and BroomShop have no room at all yet.

Tested 2026-12-11 (all 15 walk-in rooms, -WalkInTour): every one opens, he walks in and back out, except the road home SPM6, whose front step stands too high over the ground there to climb (a placement issue, not the room). Online (`Tools/portal_net.sh SP_PotionShop`): the server opens the door on E and every client sees it open. Server and client hashes match (`Tools/map_net.sh`). Frame cost at the plaza (1080p, HIGH, three views): GPU the same as the step-through rooms (4.9 to 5.1 ms); the game thread 0.2 to 1.1 ms more.

Still open: a pale band along the pet shop's back wall at the floor (`Docs/Polish/silver_doors_petstrip.jpg`, right with the sun off). Ruled out by measurement: the sun, the window light, the floor slab (a full 10 x 10 m slab, clean atlas UVs), the shell (no faces inside the room box), foreign actors (the room scan), any drawn piece with bounds 6 cm over the floor 25 cm from the wall. Next to try: hide the room's pieces one kind at a time (walls, floor, ceiling) in one picture run, and check whether Oak Hill's 5.45 m deep rooms show the same band behind their furniture.
