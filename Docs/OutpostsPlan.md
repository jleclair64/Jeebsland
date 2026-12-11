# Walk-in stone watchtower and the PvP outposts (2026-12-09, agent `outposts`)

Owner: "Can you make this tower bigger so the players can fit in the doorway, and add a spiral staircase inside that goes up to the
floor? I want some of these to be added in the PvP areas too, along with the wooden forts. You can arm the wooden forts with hostile NPCs
that attack players and have chests inside with valuable goods like ingots and potions and weapons."

## What was measured first (Blender ray casts on the Meshy model, `OakHillWatchtower_300k.glb`, at the game's old size)

- The painted door is 1.0 m wide and 1.65 m high: nobody fits (the knight stands 1.9 m, the troll 2.4 m tall and 1.04 m wide).
- The tower is already a hollow tube (Meshy made an inner skin): 1.85 m inside radius at the foot, 1.35 m under the balcony, walls 0.4 m.
  No floor at the bottom; the balcony floor is one disc 7.1 m up; above it only the roof posts.

## The tower (one new model, `SM_TL_WatchtowerOpen`, used in Oak Hill and at every outpost)

- **1.65 times bigger.** The doorway becomes 1.65 m wide and 2.75 m high (troll with margin), the inside 6.1 m across at the foot and
  4.5 m at the top, the balcony floor 11.8 m up, the balcony 8.7 m across, the roof's tip 20.8 m. Smaller scales leave no room for a
  stair a troll can climb (the stair needs 2.2 m of inside radius at the top).
- `Tools/watchtower_open.py` (Blender; run by `Tools/BuildOutposts.ps1` after `Tools/watchtower_export.py` wrote the game model out):
  scales the model, cuts the doorway through both skins with a stone lining, lays a stone floor, builds the stair and cuts the well in
  the balcony floor. New stone and wood take patches of the tower's own painted picture, several different ones, so it stays one mesh
  and one material and nothing reads as a flat sticker.
- **The stair:** a stone spiral round a newel post, 65 steps of 18 cm, 3.2 m of rise per turn (a troll's head clears the turn above),
  starting beside the door's swing and ending at the balcony floor. A stair rising through a floor needs the floor open above its
  last three quarters of a turn, so the balcony floor inside the wall line becomes an open well with a wooden rail round it and a gap
  where the stair arrives; the balcony itself is the 2.1 m ring outside, with the model's own railing.
- **Solid shape** (`SM_TL_WatchtowerOpen_Col`, the server's and every client's): built from plain shapes, not from Meshy's skin: outer and
  inner wall rings with the doorway gap, the floor, the stair as a smooth ramp (no step snagging), the balcony ring, both rails, the
  roof posts and the roof. The same on every machine, so the server decides where he walks.
- **The door:** `AHouseInterior`'s real door (E to open, server decided, replicated through the Doors list, shuts by itself), hung in the
  tower's doorway. Change to `HouseInterior.h/.cpp` kept to the minimum: the door's hinge, size and zones were file constants and are now
  members with the same defaults, plus `bDoorOnly` (a door with no room list). The room generator is untouched.
- **Oak Hill:** the `OakHillWatchtower` model row grows to the new size (its pad, plot, tree clearing and spacing follow from the row);
  the spacing pass is checked in the log (no neighbour may move) and the town's hash changes (expected, reported).

## Outposts in the PvP lands

- **Data:** `Content/Data/Outposts.csv`, one row per outpost: Key, Name, Kind (tower / fort), North, East (metres, the PvP files' own
  axes), Face (the bearing its door faces), Foes (Foes.csv keys, as FoeCamps.csv), Chests. First set: 3 forts and 5 towers (2 forts and
  3 towers in the Southern Wilds, 1 fort and 2 towers in the Frozen North).
- **Placement** (`Outposts.cpp`, `JeebOutposts::Prepare`, the roadside houses' pattern): a pure function of the fixed world. Each row
  settles on the nearest good ground to its spot on fixed rings: wholly inside a PvP zone, dry, off roads, towns, bridges, caves, stone
  circles, the mountain and the other outposts, on gentle ground. Each gets a level pad through the existing building-pad code (trees,
  grass and ground smoothing keep off through the same checks the roadside houses use). Log `JEEBOUTPOST ... hash=`; added to
  `Tools/map_net.sh`'s list.
- **Lore:** the old Bridge Quarrel forts and towers, now held by the Gilt Company's hired **tollmen** (never called Collectors: canon says nobody has seen one since the Hollow Night) (cream and pale gold), who keep
  "what is owed" there. Logged in the World Bible.
- **Garrison** (server only): `AFoeKnight` with new Foes.csv rows (`Tollman`, `TollCaptain`), the bandits' own brain (notice,
  chase, leash, go home, heal, respawn on the row's timer, loot and XP). A fort has a captain and four collectors (two in the yard, two
  before the gate); a tower two at its foot. They sleep while no player is within 90 m, as camps do.
- **Chests** (server decides, `HouseLoot`): two in a fort's yard under the back walk, one on a tower's balcony. `HouseLoot.csv` gets a
  tier 4 (4 draws: ingots 150-400, bars, potions, steel weapons and shields, armour pieces, rare gems), never locked, refill
  `[Outposts] ChestRefillSeconds` (1800 s, three times a town chest), and taking from them is not theft. One shared world: emptied for
  everyone until it refills.

## Checks

1. Log lines first: placement, pads, the Oak Hill spacing pass, loot table errors.
2. Close-ups of the scaled tower from several sides and inside (shattering, flecks, wrong-facing triangles).
3. A walk test: a knight-sized and a troll-sized capsule swept through the doorway and up every step to the balcony (log), then a real
   walk in an online run.
4. `Tools/outpost_net.sh`: a server and two clients; both see the same garrison; one empties a chest, the other finds it empty; the door
   opens for both. `Tools/map_net.sh` for the hashes.
5. Frame cost beside a fort with its garrison awake, HIGH and LOW, in one solo window.
