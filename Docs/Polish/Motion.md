# Motion polish (2026-12-06, agent `creatures`)

Measured, not eyeballed: `-PeopleLog` now also logs **JEEBNPCSLIP** (Npc.cpp, non-Shipping): every 30 walking frames, the average ground
speed of the lowest foot/toe bone (a planted foot should be ~0) against the body's speed, as a slide share.
Run: `-PeopleLineup=90 -PeopleWalk -PeopleWalkLen=900 -PeopleWalkNear=0 -PeopleLog -PeopleModels=...` in MoveLab; take the median per model
(corners and the toe rolling over put a floor of about 8-15% on good bodies; trolls' big feet read 25-35% at best).

## Measured (lineup at 95 cm/s, median slide)
| Body | stride (People.csv) | slide | note |
|---|---|---|---|
| Guard / Townswoman | 149.6 / 149.4 | 9% | floor of the metric |
| Townsman | 73.1 | 15% | fine |
| Troll / TrollWarrior | 41.6 / 42.1 | 26% / 34% | csv stride is right: tried 31 (47-52%, worse) and 52-56 (26-35%, same) |
| Goblin / TrollRunt | 225 / 280 | 48% / 64% | lineup speed (95) is far under their real speeds (300-650); not judged by this test |

## Fixed
1. **Townsfolk walk rate cap 2x -> 3x, and body scale counted** (Npc.cpp): Steele Creek trolls walk errands at 95 cm/s = 2.26x their clip; the 2x cap
   left them sliding ~12% on top of the floor. PeopleWho.csv `Scale` (body component scale) now lengthens the stride too (it was ignored).
2. **Troll guards' patrol walk** (TrollGuards.cpp): the rate used stride x 3 (126 cm/s) against a measured 42 cm/s stride, so the legs played
   1.35x while the ground asked for 4x: feet slid ~60%. Rate now uses the real stride (cap 3x) and the patrol walk is 130 cm/s (was 170),
   which the clip covers at its cap. Server-side speed; replicated as before.

## Left (ranked)
1. **Troll guard chase (560 cm/s) has only a walk clip**: at the 3x cap the feet cover 126 cm/s (~78% slide). Needs a run clip on the TrollWarrior
   rig (Meshy action on the rig, like `Tools/ImportGoblinClips.ps1`). Biggest remaining slide in the game.
2. Goblin / runt slide at their real speeds not measured (needs a goblin lab run with JEEBNPCSLIP-style logging in Goblins.cpp).
3. Not surveyed this pass: knight, horse (gallop clip already rate-matched), deer, eagle, Grumlok; no frame sheets or smear films taken.
