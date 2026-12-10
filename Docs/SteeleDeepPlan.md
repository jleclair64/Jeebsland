# The Delve: caves under Steele Creek (plan, 2026-12-09)

Owner: "Can you add a system of caves underneath steel creek with a few quests? I'm thinking similar to the extent we did caves in the mountain, except going underground. I want there to be trolls and goblins mining down there with pickaxes too."

The trolls call it **the Delve** (code `SteeleDeep`). It goes down, not into a hill: the upper levels are the trolls' worked galleries (timber, rails, carts, ore seams), the lower ones the Coil's own water-worn burrow (an underground river, a goblin warren, the founders' first forge, a boss's den). Built the way The Deeps is: fixed seeds, the same on every machine, the server decides everything that changes game state.

Owner's answers to the open questions (section 7) go here when given.

## 1. Layout

**Where.** Middle about 40 m north-east of the town centre, under the quarry slope (town ground about +4.5 to +6 m, river -0.2 m).

| Level | Floor | Radius | What it is |
|---|---|---|---|
| L0 | -10 m | 140 m | worked galleries |
| L1 | -24 m | 150 m | worked galleries and the miners' camp |
| L2 | -38 m | 140 m | natural: river, warren, silver seams |
| L3 | -52 m | 100 m | the deep: lore room and boss den |

- At least 6 m of rock over every roof (`NeedCover`), so L0 keeps clear of the riverbed; L1-L3 run under the river.
- Nodes on a jittered 30 m grid per level; depth-first maze plus about 15% loops, cut-off pieces joined, as in The Deeps.
- Expected size: about 230-260 passages, 7.5-8.5 km, a box about 300 x 300 x 65 m (The Deeps: 277 passages, 10 km, 5 levels).

**Passage kinds** (new per-passage profile and roughness in the field):

| Kind | Size | Shape |
|---|---|---|
| Galleries (L0-L1) | 4.4 m wide, 4.5 m high | near-straight; flat-sided rounded box; low noise plus fine pick marks; timber sets every 3.5 m; rails in the main runs |
| Coil burrows (L2-L3) | Deeps sizes (4.5-5.4 x 4.7-5.6 m) | bowed; smooth, scalloped, water-worn |
| Goblin crawls | 2.4 m wide, 2.8 m high | short side burrows off the warren; never on a quest path |

**Between levels:** L0-L1-L2 by switchback declines (two per pair; two straight 18% legs with a flat timbered landing; a new link type). L2-L3 by two Coil spirals (The Deeps' helix code as it is).

**Rooms (11):**

| Level | Room | Lit? | Contents |
|---|---|---|---|
| L0 | Shaft Bottom | lit | the Mine Head decline arrives; winch rope, carts, rails |
| L0 | Troll Gallery | lit | iron and coal seams, four miners |
| L0 | Old Shaft | daylight | under the woods sinkhole: sunlit disc on rubble, roots, troll ladder, scree |
| L1 | Mining Camp | lit | braziers, hide bunks, grog barrels, cookfire; Dorga and the tally goblin Tibbs |
| L1 | Ore Hall | lit | the big worked hall: stepped benches, iron/coal/silver seams, carts, six miners |
| L2 | Underground River | dark, a few goblin lanterns | about 70 m of winding wide shallow channel, wading depth (max 60 cm, no swimming), stepping stones, rope bridge; the Creek Mouth comes in along it |
| L2 | Goblin Warren | goblin-lit, green-gold | Grabber diggers, stolen carts, crawls |
| L2 | Silver Seam | dark | faintly glowing silver veins, rich seams (Mining 20) |
| L3 | Old Hearth | dark, warm | lore room (section 3) |
| L3 | Gnawer's Den | dark | boss: gnawed-smooth walls, chewed rails and carts, no gore |

Spots (chest, quest, item, boss) in a new `Content/Data/SteeleDeepSpots.csv`, same format as `CaveSpots.csv`; 5-6 chests through the house-loot system.

**Mouths (3):**
1. **Mine Head (in town, kind "cut").** Beside the mine track inside the palisade; first candidate E 40-48, N 26-36, between the Bone Carver and the mine-track gate. An offline layout check fixes the spot (at least 3 m from every plot's walls; clear of pads, lanes, the ring, the pit's dig box and the fill; rebuild the old layout.py from `SteeleCreek.h`). The ground is sculpted into a box-cut decline: 5 m wide, 18% over about 26 m to 4.5 m below the yard, banks eased at about 35 degrees and faced with timber cribbing. At its foot an ordinary slope mouth (hood frame, `CutsTri`) enters the end face. A Meshy timber portal arch at the top, open like the bone gates, with a headframe and winch.
2. **Creek Mouth (outside).** A low water-worn arch in the river bank downstream of the landing (about E -66, N -88), floor about +0.5 m; a short passage then a 3-turn Coil spiral down to the Underground River. Reuses `FindSlopeMouth` over a box on the bank; fallback an adit in the quarry face up the mine track.
3. **Old Shaft (outside).** A sinkhole in the forest 150-200 m south or east of town: a new vertical mouth kind (a cylinder of air through the ground, a rock collar hiding the cut). A timber ladder (`JeebTerrain::FLadder`, as on Silver Point's cliff) and a scree slope to the Old Shaft room 14 m below; jumping in takes ordinary fall damage. `WorldEdge` must not "rescue" someone at the bottom.

**Reuse `DeepCaves.cpp`: generalise, don't copy.** All its state is file-level globals (`GMouths`, `GTun`, `GRooms`, `GSegs`, `GGrid`, `GLights`...); only the mouth finders, level heights, radii, room table, lit rule and room dressing are Silver-specific. A copy would split every polish fix since 11-28.
- Move the state into `FDeepSet` (members keep their G-names; anonymous-namespace functions become members, so the change is mechanical). Describe each site in `FDeepSite`: seed and salt, centre, level heights and radii, grid angle, room table, mouth-finder callback, lit rule, spots CSV, room-dress callback, materials.
- The field and the rock build take an explicit set (two sets may build at once on worker threads: no global current set). `ERoom` gains the Steele kinds after `Crystal2`; `Deeds.cpp` keeps its loop to `Crystal2` plus a second range.
- Old free functions keep working for any set: `JeebDeep::Field` takes the lowest value of either set; `CutsTri`, `Covered`, `Apron` answer for any set; `InsideAt` takes the larger. `Rooms()`, `Spots()`, `Mouths()` stay The Deeps'; new `JeebDeep::Set(ESet::Steele)` gives the Delve's. Callers stay almost untouched (`WorldTerrain`, `WorldEdge`, `Caves`, `GroundSmooth`, `OpenWorld` ladders, `QuestBoss` floor, `TrollBoss`, `MapWalkTest`).
- About three quarters carries over unchanged: maze, field, surface-nets rock, worker-thread build, hoods, pads, torches and pool, drips, haze, chests, spots, `Route`/`-DeepWalk`. One actor per set (or one holding both); the light pool is shared.
- New code in `SteeleDeep.cpp`: the three mouth kinds, switchback declines, gallery profile and pick-mark noise, the river channel, crawl size, the Steele room table. Room dressing in `SteeleDeepDress.cpp`.
- **Test:** The Deeps must come out bit-identical: plan hash `b5da5975`, mesh `74caf48e`, pads `753649b7`, walk test unchanged after the refactor, before any Steele code lands.

**The ground over the caves** stays whole except at the three mouths; rock under the town is hidden from the surface. The Mine Head cut is a new terrain hook `JeebTerrain::MineCut` (`WorldTerrain.cpp`, in `HeightAt` after `MouthPad`, before `PitDig`), drawn with collision by Steele Creek's own 2 m ground; the mouth at its foot cuts ground triangles (`CutsTri` in `BuildFine`); grass, trees and fill keep off through `Covered`/`Apron`; Steele fill rows (`FillOakHill.csv` 7100-7127) landing in the cut are moved, not deleted. Mouths are found on the bare ground, then the cut and pads are set (as `SetPads`); the second-build reset in `BuildWorld` covers both sets. The pit's dig and every building pad stay at least 6 m above L0's roofs.

## 2. Miners

Fits the lore: the trolls found iron in this creek and founded the town on it (World Bible 4.3).
- **Troll miners** (about 12): Steele Creek's own, friendly; talkable (greeting lines carry lore), can't be hit.
- **Counting-House tally goblins** (about 6): honest goblins on contract; count carts on slates, dig the narrow seams trolls can't fit; peaceful (World Bible 4.9: tolerated honest goblins with ledgers).
- **Grabber diggers** (8-10, hostile): Nackle's gang in the Goblin Warren on L2, stealing troll ore. When a player comes within 12 m they shout; some run into the crawls, some throw rocks. Beatable; quest kill target `GoblinDigger`. No troll miner enters the warren.

**Friendly miners** run on `JeebLife` rounds like townsfolk (a fixed timeline on the server's clock, the same everywhere, nothing sent over the network). Extra needs: a floor height for every stay and walk (worked out once from the set's field, as the quest boss bisects for its floor; `ANpc::SetFloorZ`), and an "act" on stays (swing loop, carry a sack, push a cart). A round: swing at the seam 40-70 s (pauses to look at the rock, wipe a brow); pick up a sack (`RockSack` prop); walk to the nearest cart, tip it in; walk back; every third round rest at the camp fire and chat with a partner. One cart in three moves along the rails on the clock, pushed by a hauler troll (arms-forward held pose); carts have no collision, rails beside the walking line. Data in `Content/Data/Miners.csv`.

**Grabber diggers**: server actors replicated like `AGoblin`; a cave band built on `Goblins.cpp` with a Dig state; asleep while no player is within 60 m. Fixes with them: the pickpockets' 75 m safe circle is map-only (the band must ignore it or the warren sit outside it); troll guards and `ShopRefuses` (`TrollGuards.cpp`) must ignore anyone more than 6 m below the ground.

**Seams**: players mine the same seams. A wall seam is the existing `AMiningRock` with a new look (no boulder: ore lumps and a vein band in a 1.6 m patch of wall); server-side charges, ore, XP and refill unchanged; the knight's swing aims at the wall point (`SurfaceAlong`/`SurfaceRadius`). Each seam has a miner spot beside it; NPC swings are looks only. Ores: iron and coal on L0-L1, silver on L1-L2, richer deeper; gold, emerald and diamond stay vaulted (`Tiers.csv`). Places and ores in `Content/Data/SteeleSeams.csv`.

**Pickaxe in hand**: `SM_Pickaxe` at about 1.5x for trolls and 0.8x for goblins on `RightHand` like the guards' club; Grips.csv rows `NpcPickaxe` (Who `npc`, the Pickaxe row's measured grip) and RockSack; a small helper reading Grips.csv replaces the guards' hard-coded hand offset. Optional Meshy troll mattock (about 34 credits).

**Clips**: existing TrollWarrior (Idle 243, Slow_Orc_Walk 119, Talk 313, Run_02 14), Goblin (Idle 243, Walk 14, Talk 310, crouch 616, sprint 644), TrollRunt (idle, walk, talk, Run02, Upright); no mining, carry or push clip.
1. Free, try first: loop the guards' code-driven overhead blow (`DriveBlow`, `JeebPeople::GuardBlow`) with the pickaxe; a goblin-sized blow table; held poses for sack on shoulder and hands on the cart bar.
2. Meshy: rig tasks expire after 3 days, so each body needs a new rig (5 credits, from the saved model) before new clips (3 each). First `GET /openapi/v1/animations/library` (free), filter for mine, pick, dig, hammer, chop, shovel, carry, push, lift, tired, sit. Try ONE clip on one body first. About 34 credits for 2 rigs and 8 clips.
3. Mixamo "Mining" (and "Pushing", "Carrying") through the main session's Chrome only, retargeted in Blender.
Pick by a 120 fps film side by side.

## 3. Quests

The existing troll keepers (Grakka, Grenna, Mossjaw, Brug) are not made givers (a QuestsPeople row would duplicate them); each gets one hint line in their greeting. New places use `sdeep:<Room>:<kind>` (the set's spots CSV), parsed beside `deep:` in `QuestData.cpp`.

| Key | Title | Giver | Needs | Steps | Reward |
|---|---|---|---|---|---|
| `DeepShift` | The Deep Shift | Bruga Seamsplitter, Mine-Boss (new; `steele:MineHead`) | Mining 10 | talk Dorga Pickfist, shift-boss (`sdeep:Camp:quest`); bring 6 IronOre from the Ore Hall to Dorga; visit the Old Shaft (the missing night shift is safe behind a fall whose rubble is *gnawed*); talk Bruga | Mining 400, Smithing 150; 90 ingots; Healing Potion x1; 1 point |
| `ShortCarts` | Short Carts | Pennick Tallyclaw, Counting-House tally-clerk (new goblin; `steele:Bank`) | Attack 10, Lockpicking 5 | talk Tibbs Notchtally at the Ore Hall (carts a sack short; chalk marks of small feet); kill 4 GoblinDigger (mark: Warren); find the diggers' ledger (`sdeep:Warren:item`): "a letter in pale gold wax, signed with a drawn smile: one old gold coin a cart. With the warmest regards."; talk Pennick | Attack 400, Lockpicking 200, Mining 100; 140 ingots; Healing Potion x2; 1 point |
| `OldHearth` | The Old Hearth | Mother Ashra Forgesong, forge-singer (new; `steele:Smithy`) | Smithing 12; Quest DeepShift | visit the Old Hearth (`sdeep:Hearth:quest`); find the hearthstone (`sdeep:Hearth:item`): "black, ringed with old soot, warm as a hand"; bring 2 Steel Bars for her new forge-bell; talk Ashra (she sings the forge song's first verse) | Smithing 500, Mining 150; 100 ingots; Hearthstone Band (new Accessories row at the end); 1 point |
| `Rockgnawer` | What Gnaws Below | Bruga | Quest DeepShift; Attack 14; Defence 12 | talk Dorga (goblin blasting powder by the gnawed fall); bring 6 Logs to shore the Den's mouth (in the fight the props are cover from the roof-shake); find a shed scale "as big as a door, grey as river stone" in the River (`sdeep:River:item`); kill Grindmaw the Rockgnawer (`sdeep:Den:boss`); talk Bruga | Attack 800, Defence 400, Mining 300; 220 ingots; Steel Bar x5, Silver Bar x2, Healing Potion x3; Gnawer's Tooth (new accessory); 2 points |
| `UnmarkedIron` (optional) | Iron Without a Mark | Pell (Oak Hill) | Quest ShortCarts | talk Pennick ("every honest ingot bears three tiny marks"); find the crate of unmarked bars in the Warren (`sdeep:Warren:item2`); talk Pell | Smithing 300, Mining 100; 80 ingots; 1 point |

Scale check: Iron 350 XP/100 ingots; Red Hal 600/300 and 150; Trollmaw 800/400, 200 plus bars; The Deeps' quests 700-800 XP, 160-250 ingots, an accessory, 2 points.

**Boss, built in code** like the Shardheart Construct (a new `AQuestBoss` kind, no skeletal mesh, no Meshy model): Grindmaw, 9-12 rock segments in the Delve's rock material with ore plating and grinding-stone teeth, following the head along its replicated path. Health 1050 plus 460 per extra player.

| Move | Tell | Answer |
|---|---|---|
| Burrow | a crack line runs under the floor to the target for 1.4 s, then a 3 m eruption | step off the line |
| Tail Lash | a fan beside or behind it fills over 1.1 s | move out of the fan |
| Gravel Spit | three fall spots (the troll boss's rockfall look) | step out |
| Roof Shake (phase 2) | rocks fall across the whole room | shelter under the shored timber |

After every eruption its jaw is stuck for 3 s (the Vent state, double damage). Tells use the troll boss's cracks and dust (`M_BossFx`). Loot in a Foes.csv row.

**World Bible additions** (all fit section 9): Places, the Delve: dug from H ~150 into the creek's iron; its lower half is the Coil's old burrow, the stream that sinks at the Creek Mouth the Coil's water. Timeline H ~152 "The First Hearth": the exiles' first forge, underground, lit from coal carried out of the warm hills, later carried up to the war-forge when the Great Hall rose; the hearthstone stayed warm (the Ember's coal in the Coil's cold rock, mystery 1); hide-paint pictures of a great warm shape asleep under hills; the forge song is a piece of the Lullaby (mystery 5). H 412 Signs: carts come up short; the deep galleries shake. 4.4: Nackle's Grabbers sell stolen troll ore to a buyer who pays in old gold and sends letters in pale gold wax (mysteries 2 and 4); the unmarked bars are "unowed" metal; the Counting-House refuses the gold (4.9); the buyer is never named or shown. 4.8: when the Coil turns in its sleep it sheds its rock skin; deep under the river a shed skin can stir and gnaw (Rockgnawers); goblin blasting woke this one; it is not the Coil, which stays asleep (rule 6). People: Bruga Seamsplitter, Dorga Pickfist, Mother Ashra Forgesong, Pennick Tallyclaw, Tibbs Notchtally, Nackle; a few Lore.h fragments.

## 4. Online

- **Same on every machine from fixed seeds:** the plan (mouths, maze, rooms, declines), the Mine Head cut and pads, the rock mesh, torches and props, spots, seam places and ores, the miners' rounds, the digger band's home spots.
- **Server decides:** mining (`AMiningRock`), chests (`JeebHouseLoot`), the diggers (states, hits, deaths, kill credit via `QuestComponent`), the boss (as `AQuestBoss`), quest steps, fall damage, the "is this knight in the town" tests (now ignoring anyone underground).
- **This machine only:** the light pool, drips, haze, cart motion, miners' swings, showing or hiding the rock.
- **New hash lines for `Tools/map_net.sh`:** `JEEBSDEEP all`, `mesh`, `pads`, `spots`, `seams`, `life`. Expected to change near Steele Creek only: `JEEBOPEN`, Steele's fine ground, the Steele houses. The Deeps' hashes must not change.
- **Join time:** the maze plan runs on the game thread (budget 1 s or less; log ms). Rock about 0.8 M triangles: about 12 s on worker threads after joining, about 15 s more for a world server to start. Today a player within 90 m of a mouth waits for the whole rock, and the Mine Head is in town: build chunks nearest the player first and force only those within 50 m. Consider the deferred on-disk mesh cache keyed by the mesh hash.
- **Water fix (ships with the caves):** `JeebWater::DepthAt` treats any point under a river's outline as under water; return 0 when the point is more than 3 m under the ground there, or inside cave air (else a player under the creek starts swimming).

## 5. Looks (AAA, natural; distinct from The Deeps)

- **Rock `M_SteeleRock`** (same script as `M_DeepRock`, `Tools/deep_rock_material.py`, a Steele variant): dark slate ironstone with deep red-brown bands following tilted layers, warped by noise at two sizes with one rotated (no tiling); fine pick-mark grooves in the galleries; smooth water-worn scallops and a wet sheen in the Coil burrows; the same vertex channels (damp floor, wet, crevice, torch bounce); clean, no grime crust.
- The Deeps is pale hill rock, crystals, mushrooms and Ringfolk carvings; the Delve is dark worked stone, rich brown timber, dark steel rails and warm forge light.
- Timber set (two posts, cap, wedges, lagging boards) as one Meshy prop instanced every 3.5 m; rails as instanced pieces; carts the existing `SM_MineCart`.
- **Light:** troll torches and braziers warm orange; goblin lanterns bottle-green and gold. L0-L1 about 75% lit, L2-L3 about 25% (truly dark: bring a torch or Glimmer). One shared pool of 24 shadowless lights on channel 1 (`jeeb.Deep.*`). The Old Shaft's sunlit disc is the one daylight moment. Silver veins glow faintly (emissive 0.3-0.6), the hearthstone ember-warm; a few are pool sources rather than their own lights.
- **Nothing on the surface:** rock meshes hidden while the camera is above ground and more than 30 m from every mouth frame; the pool lights Delve torches only inside or within 20 m of a mouth; no torch within 11 m of the surface; the Mine Head's own flames on channel 1 (outside the town's 16-light cap); underground meshes never cast sun shadows.

| Where (editor, solo, HIGH, 1080p) | Target | Compare |
|---|---|---|
| Ore Hall, six miners, a moving cart | 6.5 ms frame or less, GPU 5.0 or less | The Deeps 5.2-6.4 |
| Steele Creek surface | within 0.15 ms of `-NoSteeleDeep` | gate 5.98, forge 6.31, Great Hall 6.06 GPU |
| 20 miners (game thread) | 0.4 ms or less | |
| Diggers (server) | 0.1 ms or less | |
| Boss fight | 6.8 ms frame or less | |

## 6. Build order

**Step 1, alone first: A1, generalise the caves** (Opus 5.5 high). `FDeepSet`/`FDeepSite`, any-set queries, the shared light pool, nearest-first chunks, the `ESet` API header (committed first with the room and spot names). Owns `DeepCaves.h/.cpp` plus small touches in `Caves.cpp`, `GroundSmooth.cpp`, `OpenWorld.cpp`, `MapWalkTest.cpp`, `KnightGameState.cpp`. Checks: The Deeps' plan, mesh and pads hashes unchanged; `-DeepWalk` 30/30 legs; `caves_net.sh` join time no worse; Shipping compile.

**Step 2, four agents in parallel** (each its own asset folder):
- **A2. Layout and rock** (Opus high). Owns new `SteeleDeep.h/.cpp`, `WorldTerrain.cpp`/`Terrain.h` (`MineCut`), `WorldEdge.cpp`, `JeebWater.h` (the underground fix), `TrollGuards.cpp` (ignore players underground), `SteeleDeepSpots.csv`, `Tools/map_net.sh`, `Tools/deep_run.sh` (set switch), `-NoSteeleDeep`. Checks: JEEBSDEEP lines match on server and client; `-DeepWalk` every mouth to every mouth with no TIMEOUT or STUCK; a walk under the river doesn't swim; each mouth pictured at 10 and 30 m; close-ups for holes and flecks (winding and normals logs 0); surface frame cost with and without; join time.
- **B. Miners and diggers** (Opus high). Owns new `Miners.h/.cpp`, `NpcLife.h/.cpp` (floor height, acts), `NpcBody.h/.cpp` (looped swing, push and carry poses), `Goblins.h/.cpp` (dig state, cave band), Grips.csv rows, `Miners.csv`, `[Miners]` in Tuning.ini and `JeebTuningList.h`, `/Game/Miners`, `Tools/ImportMinerClips.ps1`. Checks: motion-reviewer sheets (swing, carry, push); `JEEBNPCSLIP` 15% or less; 120 fps smear film (troll swinging, digger running, cart moving); online-reviewer (diggers on two clients, server kill credit); life hash; cost of 20 miners; pickaxe-in-hand close-ups; one Meshy clip before any batch.
- **C. Looks, props and seams** (Sonnet high; Opus if the material misbehaves). Owns new `SteeleDeepDress.cpp`, `MiningRock.h/.cpp` (wall seam look), the Steele variant of `deep_rock_material.py` and `M_SteeleRock`, `/Game/SteeleDeep/*`, `Art/SteeleDeep/*` (Meshy Mine Head portal and headframe about 39 credits, timber set about 34, optional mattock about 34), `SteeleSeams.csv`. Checks: close-ups of every new model; tiling near, 20-60 m, far; smear film of the river and ore glow; visual-reviewer; performance-reviewer for the pool and rock hide/show.
- **D. Quests, lore and boss** (Opus high; CSV and lore could be Sonnet medium). Owns `Quests.csv`, `QuestsSteps.csv`, `QuestsPeople.csv`, `Accessories.csv` (rows at the end), `Foes.csv` (boss row, B's `GoblinDigger` row), Townsfolk greeting hints, `[QuestBosses]` in Tuning.ini, `QuestData.h/.cpp` (`sdeep:`), `QuestPeople.cpp`, `QuestBoss.h/.cpp` (Grindmaw), `QuestTest.cpp`, `KnightHUDBoss.cpp`, `Deeds.cpp`, `Docs/Lore/WorldBible.md`, `Lore.h`. Checks: `Tools/quest_run.sh` / `-JeebQuestTest` through all five; online-reviewer for the boss (credit, health per player, return home); smear film of the segments (motion vectors); boss frame cost; package-reviewer; lore read against World Bible section 9.

**Credits:** about 110-145 Meshy credits (models about 73-107, clips about 34 if taken); check the balance first.

The main session merges A2, C, B, D, runs one shared build, then `map_net`, then one solo frame-timing window.

## 7. Open questions for the owner

1. Goblins: hostile Grabber diggers plus peaceful tally goblins, or all peaceful?
2. Boss: the Rockgnawer (a stone wyrm stirred from the Coil's shed skin) or Nackle's goblin drilling engine, the Grinder? Both built in code, no model cost.
3. Ways in: the dug ramp in town (about 13 x 26 m beside the mine track, moving a few props), the river-bank arch, the woods sinkhole (ladder or a jump with fall damage). Knights can't reach the in-town givers (the town refuses knights in plate): fine, or should one giver stand outside the palisade?
4. Ores: iron, coal and silver only, with gold, emerald and diamond still vaulted?
5. The mining swing: the free code-driven swing first, about 34 Meshy credits on new rigs and clips, or Mixamo's "Mining" clip?
