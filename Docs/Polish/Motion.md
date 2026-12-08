# Motion polish (2026-12-06, agent `creatures`)

## Tools
- **JEEBNPCSLIP** (`JeebSlip::Sample`, NpcBody.cpp; test builds, `-PeopleLog`): for townsfolk lineups, goblins and troll guards, the lowest
  foot/toe bone's ground speed against the body's, only on frames where that foot is on the ground; logged every 30 such frames. Measured bodies
  have the update-rate optimisation turned off (it made far bodies read 100%+). Floor of the metric on good walks: 8-15% (trolls' big feet 25-30%).
- Lineup at a chosen speed: `-PeopleLineup=90 -PeopleWalk -PeopleWalkLen=1500 -PeopleWalkNear=0 -PeopleLog -PeopleWalkSpeed=330 -PeopleModels=...` (MoveLab).
- Goblin lab with guard numbers: `bash Tools/goblin_lab.sh -108742 2464 film -PeopleLog` (guards walk nearby); `-GuardOldGait` (or
  `jeeb.Guard.OldGait 1`) puts the guards' legs back as before, for before/after.
- Knight: `bash Tools/pose_check.sh`, the "footsweep" lines (ratio 1 = planted foot keeps pace with the ground).

## Fixed (measured before -> after)
| What | Before | After | Where |
|---|---|---|---|
| Knight and wizard run (500 cm/s): the run clip's stride is a jog's (163 cm a cycle), and the 1.45x cadence cap left the feet sliding | footsweep ratio 0.568 (43% slide) | 0.908 (the owner's chosen 10% slower legs), feet on the ground | KnightAnimator.cpp: strides lengthened (the troll's TrollStride, planted foot only, no foot lock) up to `jeeb.Knight.RunStride` 1.7 (1 = old). Sheets `knight_run_before.png` / `knight_run_after.png` (120 fps, side; crisp, no ghosting) |
| Troll guards' patrol walk (rate used stride x 3) | 68% | 26% (troll floor) | TrollGuards.cpp: real stride, patrol 170 -> 130 cm/s |
| Troll guards' chase (560 cm/s on a walk clip at 3x) | about 78% by arithmetic | run clip Run_02 (Meshy action 14 on his rig, 3 credits), planted toe 536 cm/s, plays at 1.04x | `/Game/TrollWarrior/A_TrollWarrior_Run`, `Tools/ImportTrollWarriorClips.ps1`; run from 230 cm/s, walk under 190 |
| Goblin dash (1100 cm/s, sprint clip capped 3x of the 5.6x needed) | 58% | 37% | Goblins.cpp: sprint cap 4.5x |
| Steele Creek townsfolk trolls (95 cm/s needs 2.26x; cap was 2x) and `PeopleWho.csv` Scale ignored | about 12% over the floor | at the floor | Npc.cpp: cap 3x, body scale counted |

## Checked, fine
- Townsman / Townswoman / Guard walks 8-15%; knight walk 0.99, sprint 0.96; troll run/rush 1.00 (pose check).
- Grumlok by arithmetic: walk 250 / (41.5 x 2) = 3.0x (cap 3.6), enraged 3.76x capped 3.6 (4%), charge 1250 / (631.6 x 2) = 0.99x.

## Left (ranked)
1. (Measured 2026-12-08, below: 47% at full chase, the clip speed is right.) Guard chase on the new run clip not measured in game.
2. Goblin dash still 37% at the 4.5x cap; the walk-clip "run" between spots only had 4-6 samples. A longer-stride goblin sprint clip would fix it properly.
3. TrollRunt at 330 cm/s read 80% in the lineup but the lineup turned it around too often (body speed logged 0): not trusted, re-measure on a longer lap.
4. Not surveyed this pass: horse (gallop already rate-matched by an earlier agent), deer, eagle, knight turns/stops/jumps/swings/bow frame sheets.
5. (Done 2026-12-08, below: crisp.) Goblin smear film: the 120 fps film's camera missed the dasher; knight run frames are crisp.

## 2026-12-07/08 polish lead round (agent knockdown)
- **Tool:** `-ShotFootGround` (test builds) logs the knight's lowest foot against the real ground every 0.5 s while he runs (JEEBFOOTGROUND:
  speed, slope, stride, lowest foot, how high the lower foot gets). `-SilverRoadWalk -ShotFootGround` runs him up Silver Point's road;
  `-ExecCmds="jeeb.Knight.RunStride 1"` works from the start now (the knob moved to file scope in KnightAnimator.cpp).
- **Knight's longer run stride (1.7) on slopes**, the mountain road, about 700 samples each (lowest foot against the ground, cm):

  | Grade | stride 1.7: mean, worst, samples under -2 cm | stride 1.0 |
  |---|---|---|
  | flat | 4.7, -11.1, 1 of 163 | 4.2, -7.4, 3 of 192 |
  | up 4-12% | 2.7, -6.9, 4 of 418 | 3.1, -5.3, 3 of 512 |
  | up over 12% | 3.7, -10.7, 9 of 53 | 5.9, -8.6, 6 of 50 |
  | down 4-12% | 8.3, -7.6, 1 of 9 | 6.0, -8.1, 3 of 13 |

  The feet stay on or just above the ground on every grade at both strides; on the steepest bits (over 12%) the long stride sinks a toe
  slightly more often (17% of samples against 12%, worst about 11 cm for a frame). Kept at 1.7. The real cure for the odd sunk toe on steep
  ground is foot IK, which the knight has none of.
- **Troll guards' new run clip in a real chase** (goblin lab inside Steele Creek, guards chasing goblins at 560 cm/s, `-PeopleLog`): the
  chase legs' clip speed is now a live knob, `jeeb.Guard.RunClipSpeed`. Measured slide at full speed: 280 -> 86%, **536 (the clip's toe,
  kept) -> 47%**, 850 -> 67%. So the clip speed was right; the rest is in the clip itself (a Meshy action on his rig: the toe is not
  quite still while planted). The patrol walk reads 15-35% (the troll floor). Next step if it shows: a run clip with a truly planted foot.
- **Goblin dash checked for smearing on HIGH:** a 600-frame film at 120 fps with the camera tracking alongside: crisp, no ghost copies.
  Its slide stays 37-40% at the 4.5x sprint cap (as above; a longer-stride sprint clip would fix it).
- **Hearth flames** (InteriorFlames FIRE rows): a 240-frame film at 120 fps on HIGH, camera moving: no ghosting (the flames update with motion).
