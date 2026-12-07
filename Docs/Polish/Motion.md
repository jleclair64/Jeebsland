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
1. Guard chase on the new run clip not measured in game (needs `Tools/guard_net.sh` with `-PeopleLog`, three slots); no picture of it.
2. Goblin dash still 37% at the 4.5x cap; the walk-clip "run" between spots only had 4-6 samples. A longer-stride goblin sprint clip would fix it properly.
3. TrollRunt at 330 cm/s read 80% in the lineup but the lineup turned it around too often (body speed logged 0): not trusted, re-measure on a longer lap.
4. Not surveyed this pass: horse (gallop already rate-matched by an earlier agent), deer, eagle, knight turns/stops/jumps/swings/bow frame sheets.
5. Goblin smear film: the 120 fps film's camera missed the dasher; knight run frames are crisp.
