# More huntable animals (2026-11-24, agent `animals`; ThursdayList items 4, 5, 13)

Built on the stag (Docs/DeerPlan.md, `Deer.h/.cpp`): every new animal is a row in `Content/Data/Animals.csv` run by the same `ADeer`
server-side mind, placed by `AnimalHerds.csv`, sharing the flee distance (`AnimalFleeMul`), tiring (`AnimalTire.h`), Hunting XP and the
`HuntDrops.csv` meat-and-bones tables. Nothing new is trusted from a player's machine.

## Models (all Meshy community library, CC0; links in Art/Animals/Sources.md)

| Animal | Library model | Rig and clips |
|---|---|---|
| Rabbit (hare) | European Hare (johaniashivclaw) | Meshy quadruped rig; Rabbit idle, hop, gallop, death |
| Fox | Danfield (chrismayac) | rig; Fox idle, dog walk and run (free with the rig), Wolf death |
| Boar | Wild Boar (cyber_fox, the stag's maker) | rig; Cow idle and death, dog walk and run, Leopard pounce as the charge |
| Wolf | Wolf (Ganda) | rig; Wolf idle and death, dog walk and run, Leopard pounce as the bite |
| Moose | Moose (cyber_fox) | rig; Deer idle, Cow death, dog walk and run, Leopard pounce |
| Bear | Eurasian Brown Bear (johaniashivclaw) | Meshy's rig did not recognise it twice (it is modelled mid-stride): no clips yet |
| Eagle | Eagle (cyber_fox, perched) and Ascendant Eagle (Talli, wings spread) | no rig: two still poses swapped (the bird plan in Docs/AnimalPlan.md) |

Each is cut to 8-20k triangles with baked 2048 colour pictures (`Tools/deer_clean.py`), rigged by Meshy (5 credits; the rig comes with
a free dog walk and run), given 2-4 paid clips (3 credits each), merged into one clips file (`Tools/animal_merge_clips.py`) and brought in
by `Tools/BuildDeer.ps1` like the stag and horse.

## Behaviour (one mind, a temper per kind: Animals.csv `Temper`)

- **Flee** (rabbit, fox, stag): as the stag.
- **Cornered** (boar): flees, but when hit by a player within 8 m it turns and charges him for a while, then runs.
- **Fight** (wolf, bear): instead of bolting it chases the nearest player it senses (the whole pack: the herd alarm), runs to its
  reach, and strikes after a short tell (`Windup`); the server takes `Damage` off the player through `AKnightCharacter::Hurt`
  (armour and shield as against a bandit). It gives up past `Leash` metres from home, walks back and heals.
- **Moody** (moose): each moose rolls once when it is placed: half fight like a wolf, half flee like a stag.
- Players fight back with everything that already hurts the stag (melee, arrows, spells: `UHealthComponent` and its hurt boxes). The
  hurt boxes are the stag's, stretched to each animal (`BoxLong`, `BoxTall`).
- **Eagle** (later step): circles high over its home, sometimes perches in a tree for a while; when a player kills an animal nearby it
  lands on the body and pecks for a few seconds (the window to shoot it); can be shot in flight. Drops Eagle Feathers (a new material,
  saved for the future top-tier arrow, item 13).

## Health and drops

Health follows the owner's arrow rule (the stag's comment in Animals.csv: a low archer 3-4 arrows, a medium about 2, a high one 1):
everything from 20 (rabbit) to 30 (moose, bear). Meat and bones per kill come from `HuntDrops.csv` tables scaled by size: `Small`
(rabbit, fox: 1, at most 2), `Deer` (boar, wolf: the stag's 1-5), `Big` (moose, bear: 2-7). New materials at the end of `EItemType`:
`GameMeat` (Raw Game Meat) and `EagleFeather`. The boar drops the existing Raw Pork, the moose Deer Meat.

## Where

Wild groups spread over the open world by the stag's rule (`AnimalHerds.csv` wild rows: good ground, away from roads and towns, 250 m
apart), plus a few rabbits and foxes near Oak Hill to find quickly. Wolves and bears only wild (none within 300 m of a town).

## Cost

- Network: as the stag (20 updates a second near players, 1 when nobody is within 180 m, never sent past 160 m; a few bytes each).
- Frame: one skinned mesh each, no pose updates off screen, shadow only within 60 m; the server needs no bodies. Totals stay near the
  stag's 71 animals plus about 90 more, most of them asleep at any time.

# The animals batch (2026-12-09/10, agent `animals`; owner's numbers)

## The placement bug, fixed at the source
The old rule kept every herd 250 m from EVERY other herd. 21 such circles cover 4.1 km2, more than the whole 3.9 km2 map, so the
stag herds placed first left room for nothing else: 0 wolves, bears, boar, moose and wild foxes. Now `AnimalHerds.csv` has three new
columns and spacing is per kind:
- **Biome** (words joined by +): `any`, `north` (THE FROZEN NORTH and the land north of it), `south` (300 m or more south of Oak
  Hill), `woods`, `open`, `wet` (within 130 m of a river or lake), `high` (mountains and rocky hills allowed).
- **Apart**: metres between two herds of the SAME animal (different animals only keep 60 m).
- **Range**: metres the herd's home drifts every few minutes, so packs and bears wander their country.
- **The check:** the server logs one line per row, `JEEBDEER CHECK PASS | SHORT | FAIL <row>: N of M ... turned down: ...` with the
  reasons, then `JEEBDEER counts (animals in herds): ...` and `JEEBDEER CHECK placement PASS | FAIL`. FAIL = a row got under half
  its herds. Read it after any change to the file (`SECS=260 bash Saved/animals_scratch/place_run.sh`, or any server log).
- Herds named near Oak Hill (`plaza` rows) take the nearest good ground within 300 m of their spot (was 80 m).

| Kind | Asked | Where | In the world (server log) |
|---|---|---|---|
| Stag | 5 herds by Oak Hill + 14 wild | anywhere | 74 |
| Rabbit | 1 + 14 groups | anywhere | 20 |
| Fox | 1 + 17, alone, wandering 60 m | anywhere | 18 |
| Boar | 8 groups of 2-4 | woods | 24 |
| Wolf | 6 packs of 3-4, roaming 120 m | north, mountains too | 20 |
| Moose | 5 of 1-2 | by rivers and lakes | 7 |
| Bear | 4, alone, roaming 200 m | south | 4 |
| Eagle | 20 (`jeeb.Eagle.Count`) | over the herds | 20 |
| Wild horse | 10 in 3 herds (`Stables.csv` WildCount, WildHerds) | Oak Hill's meadow and two more 300-800 m from the stable | 10 |
| Cat | 30 (each machine's own, looks only) | every town, the old village, lit rooms and mouths of The Deeps | 30 |
| Frog | hundreds (each machine's own) | every bank: up to 4 groups per 25 m square of bank, on land and lily pads, never in water | by where you stand |

## Never downtown
Herds are placed 70 m or more from any town (150 m for the animals that attack), `ADeer::Clear` keeps every step out of the town
circles, and a fighter that follows a player into a town gives up and walks home (the leash in `TickMind`).

## How dangerous (Animals.csv; worked out on paper from the knight's numbers, not yet played)
A level 10 knight has 127 health and hits for about 10-13 a second-and-a-bit; armour lets through 0.7-0.8.
| Animal | Health | Hit | Seconds between hits | Leash |
|---|---|---|---|---|
| Boar (only when cornered) | 36 | 12 | 2.0 | 35 m |
| Wolf (packs of 3-4) | 40 | 11 | 1.1 | 45 m |
| Moose (half fight, half flee) | 70 | 20 | 1.6 | 45 m |
| Bear | 90 | 26 | 1.3 | 40 m |
One wolf is a fair fight at level 10 and easy at 20; a pack of four is deadly at 10 and hard at 20. A bear alone is the hardest
single animal: about even at level 15.

## Eagles
- 20, each over a herd. The flight is a string of moves chosen by the server (`EEagleFlight`): thermal circles, a long glide to a
  new spot, a figure of eight, a low swoop over the tree tops, a steep stoop, a contour glide along the ground's shape. It lands on
  a tree every 40-100 s (65% of the time near where it is).
- The body leans by what the turn really needs (`atan(turn rate x speed / g)` on a smoothed turn rate, at most 40 degrees and never faster than 30 degrees a second; `jeeb.Eagle.Bank`), lies level
  (`jeeb.Eagle.BodyPitch -35`, set from a side picture of level flight: at 0 the model rears up about 40 degrees), tilts 40% of a
  climb or dive (`jeeb.Eagle.ClimbTilt`), all of it in a stoop.
- Wings: main's rhythm kept (6.5 s: about 5 s of beats, a 1.5 s glide); climbs beat harder, stoops hold the wings.
- Measured, not guessed: `-EagleLog` writes `JEEBEAGLEPATH` ten times a second and `Tools/eagle_path.ps1` draws the path from above
  by move, with height, lean and wing beat against time, and prints the fastest changes and the share of time beating.
- Small birds (`AmbientBirds`): the flock's middle now wanders, wheels and swerves; birds hold their places in the flock.

## Frame cost (measured 2026-12-11)
One solo window, editor game on HIGH, four spots (lab stags and eagles, a frog bank, Oak Hill plaza with its cats, a wolf pack's
home), then the same four with every animal hidden (554 parts): GPU 6.58/6.64, 8.46/8.56, 6.41/6.45, 6.84/6.80 ms. Nothing
measurable (under 0.1 ms, 6-24 draws). `bash Saved/animals_scratch/cost_run.sh` in the animals copy.

## Cats, horses, frogs
- `ACat::SpawnAll`: 30 cats on each player's machine (none on a world server); far ones sleep (hidden, ticking twice a second).
- Wild horses: `AStable::FindMeadows` picks open, level meadows outside the PvP zones, 300 m apart, 300-800 m from the stable.
- Frogs sit on the bank and on pads, hop now and then within 2.6 m of home, and never land in water. (The fishing agent makes them
  catchable: its Frogs.cpp must be settled against this one at merge.)
