# Animals batch (2026-12-09/11, agent animals)

Owner's list: more animals everywhere (stags, rabbits, foxes, boar, wolf packs, moose, bears), eagles that fly like eagles, wild
horses, cats in towns, frogs on the banks; never downtown; dangerous animals in their own country. The full write-up, numbers per
kind and the fight balance are in `Docs/AnimalsPlan2.md` ("The animals batch").

## What changed
- **Placement fixed at the source:** herds kept 250 m from every other herd, which used up the whole map on stags. Spacing is now
  per kind (`AnimalHerds.csv` Biome, Apart, Range). Server log: `JEEBDEER CHECK placement PASS`; 167 animals in 75 herds (Stag 74,
  Rabbit 20, Fox 18, Boar 24, Wolf 20, Moose 7, Bear 4), placed in about 300 ms on the server; 20 eagles; 10 wild horses in 3 herds;
  30 cats per player.
- **Eagles:** the body lies level in flight (`jeeb.Eagle.BodyPitch -35`, from a side picture: at 0 the model reared about 40
  degrees), leans by the real turn, and climbs no longer fill the glides.
- **Wild horses** in three meadows 300-800 m from the Oak Hill stable (`Stables.csv` WildHerds).

## Measured
- Online (server + two players, `Tools/wolf_net.sh`): 6 passed, 0 failed. A pack of 4 chases, a bite takes 100 -> 92 on the server,
  the kill gives +40 XP and +45 Hunting with 3 drops, nobody is chased into Oak Hill, 0 of 167 animals stand in a town. Player A was
  sent Stag 3 Wolf 4, player B Wolf 4 (3 after the kill).
- Eagle flight (`-EagleLog`, `Tools/eagle_path.ps1`, 62 s): wings beating 80% of the time (the owner's 75% rhythm), fastest lean change
  30 deg/s after the fix (was 70: the lean snapped 50 degrees at the figure-of-eight reversal; now a smoothed turn rate, at most
  40 degrees, at most 30 deg/s), heading 47 deg/s, height 15-79 m. Plot: `animals_eagle_path.jpg`. The motion reviewer also asked
  for far less flapping (10-25%, none in thermals) and wider figure-of-eight loops (25 deg/s): not done, the rhythm is the owner's.
- Smear films at 120 fps on HIGH: the wolf and a circling eagle (40 m off) are clean under a moving camera: no ghost copies.
- Frame cost (one solo window, editor game on HIGH, four spots: lab stags and eagles, a frog bank, Oak Hill plaza with cats,
  a wolf pack's home; then the same with every animal hidden, 554 parts): GPU 6.58 vs 6.64, 8.46 vs 8.56, 6.41 vs 6.45, 6.84 vs
  6.80 ms; frame 7.7-9.4 ms either way. The animals cost nothing measurable (under 0.1 ms GPU, 6-24 draws).

## Pictures
- `animals_eagle_pitch_before_after.jpg`: top, side views of level flight at body pitch 0, -15 and -35 (left to right); bottom,
  from below.
- `animals_eagle_path.jpg`: one eagle's flight from above by move, with height, lean and wing beat against time.

## Still open
- Fight balance worked out on paper from the knight's numbers, not played.
- Meadow 2 of the wild horses can move between server starts (its ground test depends on what has loaded): server only, harmless.
- Inner wing down in a turn not confirmed in a picture (`jeeb.Eagle.BankSign -1` flips it live).
- `Frogs.cpp` is also changed by the fishing branch (same class `AFrogs`): settle at merge.
