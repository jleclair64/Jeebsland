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

## 2026-12-08 feet on the ground (agent creatures): JeebFeet and the knight's foot IK
The slides kept coming back after each rate retune, so the method changed: measure every clip, time the legs from it, and hold planted feet
in the world (NpcBody.cpp "JeebFeet", in `FNpcAnimProxy::FeetPass` after the pose is built; the knight in `FKnightAnimator::FootIK`).
- **Measured clips:** when a body first plays a walk, crouch or run clip, its feet are sampled 60 times a second: when each heel and each ball
  of the foot is down, how fast a planted foot moves at rate 1, and which way is ahead (JEEBGAITCLIP). Goblin crouch 69.8 cm/s (mesh units),
  walk 209.2, sprint 182.7; Townsman 68.5; Townswoman 144.7; TrollRunt 263.9; TrollWarrior walk 39.1, run 500.4.
- **Gait by speed** (`UNpcAnimInstance::Move`, goblins, guards, Grubnik; townsfolk use `ClipSpeed`): walk or run by a run-from speed with a
  10% band (goblins 330, guards 230, Grubnik 650), played at speed / measured clip speed (capped), and the stride stretched along the clip's
  ahead for the rest (0.6-1.8x; a foot kicked up high behind is not stretched).
- **Planted feet** stay where they touched down in the world: the ball of the foot whenever it is down, the ankle while only the heel is;
  the foot's heading is held too and eased back after lift-off. A foot that runs out of reach (30% of the leg past where it was pinned) is
  let go for the rest of that stance and eased back over the swing. Standing bodies keep both feet still while they turn on the spot and step
  one foot back (0.3 s) when it is twisted past 6% of the leg or 30 degrees.
- **Ground:** three short traces per body (middle, each foot; WorldStatic, 40 m from the camera, eased out over the last fifth): each foot onto
  its own ground, the hips dropped for the lower one (and for a long planted stride), the foot tipped to the slope (30 degrees at most).
  Local and visual only; servers skip it.
- **How it was found** (the gait lab's per-line split: pinned or free frames, the pinned ankle's own speed, IK miss, pins and let-gos a second,
  the weight shown): (1) a let-go whose leftover offset was already past the reach was carried into the next pin and let go again every frame
  (86 a second on the townsman); (2) bodies off the lab's picture faded their feet off; (3) with the ankle pinned through a flat foot, the toe
  (always the lowest bone) slid 60-130 cm/s as the foot pitched; (4) a foot let go for reach while still down was pinned again at once,
  over and over. Tried and dropped: counting a low foot moving back as down (+5-7 points
  everywhere). Kept though it measured no change: a swinging foot clears the ground by a tenth of the leg at mid-swing (squashed clips skim).
- **Measured** (gait lab, `bash Tools/gait_lab.sh 25`, the same run with jeeb.Npc.Feet 0 then 15, median of 60-175 lines of 30 planted frames each;
  the earlier JEEBNPCSLIP numbers in this file came from lineups and real chases, so they differ a little):

  | Gait (cm/s) | before | after |
  |---|---|---|
  | Goblin creep 170 | 25% | 2% |
  | Goblin scurry 420 | 40% | 6% |
  | Goblin dash 1100 | 27% | 4% |
  | Grubnik walk 330 | 34% | 7% (quartiles 0-25) |
  | Grubnik sprint 800 | 33% | 2% |
  | Troll guard walk 130 | 27% | 0% |
  | Troll guard run 560 | 33% | 7% |
  | Townsman / Townswoman 95 | 16% / 12% | 0% / 0% |
  | Troll runt walk 330 | 34% | 17% (its clip's feet touch down for only a fifth of the cycle and skim the ground between) |

- **Knight foot IK** (`bash Tools/feet_check.sh road`, Silver Point's road, 0.5 s samples of the lowest foot against the real ground):
  samples sunk over 2 cm 17 of 606 -> 5 of 537; on 4-12% climbs the worst -12.0 cm -> +1.4 cm; on climbs over 12% his feet sit about 2 cm
  higher than on the flat (the hips only drop, never rise). Pictures: frame sheets old/new at 120 fps on HIGH with the camera moving
  (`bash Tools/gait_shots.sh`): crisp, no ghosting; `Docs/Polish/motion_grubnik_walk_before_after.jpg`, `motion_guard_run_before_after.jpg`,
  `motion_goblin_scurry_before_after.jpg` (top row before, bottom after).
- **Frame cost** (`bash Tools/feet_check.sh cost`, solo, Oak Hill plaza with its townsfolk, HIGH 1920x1080): all off 7.43 / 7.45 ms,
  all on 7.44 / 7.52 ms (game thread 5.75-5.88 -> 5.96-6.02 ms): about 0.05 ms a frame, 0.2 ms of game thread.
- **Open:** the troll runt (17%) needs a walk clip whose feet stay down longer; pictures of townsfolk on the steps were not captured
  (the lab's townsman was always at the far end of his lane during the films; the slide numbers include the steps); standing-on-a-step
  pictures (`-GaitLabStand`) showed no bodies and need a look; the playable troll's foot IK stays off (`jeeb.Knight.FootIK 2` tries it:
  his pose skeleton is not his mesh).
- **Online** (`GN_EXTRA="-PeopleLog -FootIKJitter" bash Tools/guard_net.sh`, kept running 150 s longer): server and two clients, all five
  guard checks PASS, no errors; each client's own knight/wizard foot IK steady (worst frame-to-frame step of hips or feet 2.3 cm, mostly
  under 0.1). Not measured: remote players' IK and the creatures' slide on clients, because the clients ran at about 1 fps beside the other
  agents' Unreal runs. Everything here is local and visual (animation thread, from each machine's own body positions), the same for remote
  bodies. Town guards and foe knights (actors sharing the knight's animator) are left out of foot IK: updated only now and then when far,
  their feet jumped up to 86 cm between updates. One client hit an engine skinning assert (SkeletalRenderGPUSkin.cpp line 336) in the first
  try; the same assert is in a client log from 2026-11-19, before this work.

## 2026-12-08 troll runt walk (agent creatures)
- **Problem:** the runt walked on Meshy's Run_02 (feet down 22% of the cycle, 75% leg lift): 17-19% slide in the gait lab (330 cm/s).
- **Method:** surveyed every walk/run clip on the Meshy rig (Blender, `Tools/trollrunt_walk_export.py`: binds another rig's action to the runt's rig by
  bone name, location keys scaled by hip height). Foot-down share per foot: Run_02 0.22, goblin sprint 0.33, goblin crouch walk 0.45, Walking_Woman 0.56-0.60,
  Slow_Orc_Walk 0.65, Quick_Walk 0.65, Casual_Walk 0.70 (orc walk is 25 cm/s on the runt: far too slow; casual 46). Tried in the lab on the runt:
  Walking_Woman 6-10%, Quick_Walk 13%, goblin crouch walk 6-9%.
- **Chosen:** the goblin's crouch walk on the runt's rig (hunched, suits him; planted foot 99 cm/s at his size, plays at the 3x cap at 330 cm/s, rest by
  the stride stretch). Runt speed unchanged (330, NpcLife.cpp). `People.csv` TrollRunt WalkSpeed 99.4, WalkSink 0.
- **Measured** (gait lab, 50 m lanes, 60 s phases, median of ~300 lines): runt 19% -> 7% (quartiles 5-15); in a 2-lane run 11%, 9-lane runs 6%: it moves
  with frame rate, so call it 6-11. Controls in the same run: Townsman 0%, Goblin scurry 7%, Guard run 11% (the doc's 7% was a different lane count);
  no code or clip of theirs changed. Slide falls as speed rises (absolute residual ~15 cm/s): 130-220 cm/s read 8-9%.
- **Why not under 7 for sure:** the metric counts every frame the lowest toe is within 3 cm of the floor, and a 48 cm leg's foot sits there for the first
  frames of every swing. Tried raising the swing with Blender IK baked to rotations: the solver went wild without poles (dropped).
- **Pictures:** `motion_runt_walk_before_after.jpg` (top before, bottom after, 120 fps HIGH, moving camera: crisp, no ghost copies). Look: a low scuttle,
  arms forward; ask the owner whether it is too gollum-like (Walking_Woman retarget is the upright alternative: `Tools/trollrunt_walk_export.py`).
- **Tools:** lab labels `TrollRunt_walk` (new) and `TrollRunt_run02` (old clip, `/Game/People/A_TrollRunt_Run02`); `Tools/ImportPeople.ps1` now rebuilds both.

## 2026-12-08 troll club blows stand up (agent trollswing)
Picture: `motion_troll_swing_before_after.jpg` (side and three-quarter at wind-up, hit and end; each pair left before, right after).
- **Cause (measured, not guessed):** the blows are Mixamo's one-handed axe clips (`TrollSmash`, `TrollBackhand`, since 2026-12-05). Their own spine and neck curl over the axe, they were laid over the knight's crouched sword guard (`Idle_SS` legs and hips), and he stood in that guard for 4 s after every blow. Two rounds of key numbers (2026-11-24/27) were on the old hand-placed keys, which no longer play.
- **New method (`jeeb.Troll.SwingBase`, KnightAnimatorTroll.cpp `TrollSwingUpright`):** standing, his own upright rest is the base; the clip's trunk, neck and head keep their twist (the coil) and lose 85% of their bend; the trunk leans 30% of the clip's lean, at most 12 degrees; the old pose's hip turn is kept; feet stagger 30 cm, hips 6 cm down. The right fist is put back exactly where the old pose had it after its club and arm clearing (`TrollClubClear` and `TrollArmsClear` run on the old pose first), turned the same way, the elbow swung to the straightest wrist (so the wrist cap bends nothing); where the straighter shoulder can't reach, the hips step in (at most 45 cm) and drop as the further foot needs. After a fight he stands in his own upright rest (club on the shoulder), not the sword guard. `jeeb.Troll.SwingBase 0` = before (live).
- **Numbers (JEEBHUNCH, drawn mesh; before -> after, blow 1 / blow 2):** trunk lean max 25 / 24 -> 8 / 5 degrees (mean 17 / 15 -> 5 / 0); chest lean max 45 / 42 -> 17 / 10; neck forward max 48 / 58 -> 10 / 8; head over shoulder joints min 5.4 / 1.4 -> 7.5 / 7.6 cm (mean 9.6 / 9.1 -> 13.7 / 15.9); head height mean 174 / 169 -> 186 / 180 cm.
- **Reach (JEEBTROLLTIP, the hit balls the server uses):** max flat reach 143.5 -> 143.0 cm (blow 1), 133.0 -> 133.1 (blow 2); blow 1 within 2-7 cm through the impact frames (the last four hit frames, after the impact, run up to 23 cm higher: the low follow-through is shorter); blow 2 within 4-7 cm from its impact on, 14-17 cm off in its first hit frames (club behind him, where the arm clearing acts on the new trunk). Timing rows unchanged.
- **Checks:** 120 fps film with a moving camera (side and three-quarter): crisp, no ghost copies. Motion review PASS (upright, same arcs, feet steady, no clipping, no pops); note: the impact reads a little more arm-driven and lighter than the old crouch.
- **Block:** the club no longer crosses his chest (fixed 2026-11-27, `TrollBareGuard`); nothing changed there. In the after film the base under the block is his upright rest.
- **Tools:** `bash Tools/troll_swing_shots.sh sheets|smear [tag]` (before and after eyes in one run; `BEFORE=`/`AFTER=` set the two SwingBase values), `JEEBHUNCH` lines on every swing frame with `-JeebShot`; `JEEBTROLLTIP` now also logs in `-ShotEyes` films.

## 2026-12-09 wizard: closed hands on the staff, robe hips in motion (agent knockdown)
Pictures: `wizard_robe_motion.jpg` (rows: side walk, side run, back walk, front run; left before, right after) and `wizard_hands.jpg` (front walk and run, right hand on the staff; left before, right after). All 120 fps HIGH films in MoveLab with the camera following him (`-ShotEyesMove`), side, front and back, walk 0.4 and run 1, plus cast, dash, teleport and the orb (`jeeb.Test.WizDo`).
- **Robe:** the before films show dark stair-step lining squares and grey shards on the right hip at every step (the Meshy skirt's inner layer showing through cut cloth). New method instead of more lining: `hip_patch` (wizard_export.py) rebuilds the outer skirt over both hips as a clean grid (62 degrees each side, z 0.56-0.925 m, 1968 faces) just inside the old surface, weighted from the cloth under it, with its picture carried over from the robe's own outward faces; 652 broken faces gone. No legs through the skirt seen in any film (walk, run, cast, dash, teleport, orb). No ghost copies or smears.
- **Hands:** the wizard's own Meshy hands (no fist morphs; open fingers with dark nail shards round the staff) are cut out and the knight's bare hands put in, with the knight's `FistR`/`FistL` (`knight_fist.make_fists`), painted in his skin, morphs smoothed (Taubin, size kept) so the knuckles are not faceted. Blender check with a 3 cm rod on the grip line (`Saved/knockdown_scratch/wiz_hand_rod.py` in the copy): fingers wrap it, none pass through. In game the right fist closes round the staff in walk, run and cast.
- **Still wrong:** a small dark-grey shard by the belt on the right hip (in the before too, from the Meshy belt/sleeve, not the patch); a brownish smudge on the patch near the right hem when running; the hands read a little low-poly very close up (the knight's bare hands are the same); the sleeve's jagged inner cuff edge shows from below.
- **Book on the belt:** already hangs upright (long side up); the old "landscape" note was out of date. Nothing changed.
## 2026-12-10 wizard fix 2: side hole, belt, hair under the hat, amulet, right elbow, armpit (agent knockdown)
Pictures (left before, right after): `wizard_fix2_hole.jpg` (running, his right side; standing), `wizard_fix2_run.jpg` (belt from behind running, side and front run films; last two rows: right elbow running, left ElbowCalm 0, right 0.6), `wizard_fix2_amulet_hat.jpg` (hat from behind standing and running, amulet from the front, then the six amulet models), `wizard_fix2_armpit.jpg` (front-right running before/after, then his right and left armpit now, arm forward and back).
- **Side hole:** Meshy gave his side above the belt forearm weights, and those faces were cut with the hand-to-thigh bridges. Now points inside the body (|x| < 23.5 cm, waist to elbow height, clear of the sleeve) lose the forearm: its share goes to the upper arm near the elbow (60% there) and to the body near the belt (`torso_off_forearms`, wizard_export.py). The first try also took the sleeve's inner cloth and left long grey flaps from the armpit to the belt when he ran; new check `Tools/wizard_stretch_check.py` (skinned in Blender, shoulder swing +-35, elbow bent 0/80): forearm up 80 (the staff carry) edges stretched past 2x: before 2, first try 23, now 0; shoulder swing: 26/17, 77/69, now 42/33 (worst 4.1x, 9.8x, now 5.6x). The four open loops at his sides (+-0.2 m, z 1.02-1.05) are gone. In game: no hole, no flaps.
- **Belt:** Meshy weighted it half to the thighs; the band (found by its brown paint, 0.93-1.01 m) now follows the hips 0.8 / spine 0.2, eased 7 cm below and 5 cm above (`rigid_belt`). Drift in the hips' frame (knight run and sprint clips): run 95% 13.0 -> 0.5 cm, sprint 19.9 -> 0.4 cm.
- **Hair through the hat:** shape keys HatHair (robe) / HatHairBase draw the hair 1.2 cm inside the crown's inner wall from the brim up (`hat_hair`); the game sets them while the hat shows (`WizardHatShown`). Gone standing and running, from behind, the sides and the front.
- **Amulet:** wizard-only place `jeeb.Wizard.AmuletAt` "19,30,3.4" (cm ahead of the neck, cm below it, pendant scale; the knight keeps 21/6/3.9): the pendant hangs just under the beard's tip, chain behind the beard. Checked with all six models.
- **Right elbow:** running, the staff reach swung his elbow out and in 9.0 cm (39.2-48.2 cm out from his hips, JEEBELBOW, 1429 running frames). The arm now turns about its own shoulder-to-fist line so the elbow keeps 40% of its swing about its slow mean (`jeeb.Wizard.ElbowCalm` 0.6, running only): shown range 3.9 cm (42.0-45.9), rms swing 2.48 -> 0.98 cm (-60%). The fist and the staff do not move; no forearm through the robe in the films.
- **Armpit: not fixed, owner to choose.** Two methods measured no gain (95% edge stretch within 16 cm of the armpit, arm forward 45): weight changes 1.16 -> 1.17 (smoothing 1.24); pose-space corrective shapes (`pit_keys`, built OFF, WIZ_PITKEYS=1) right 1.27 -> 1.25, left 1.13 -> 1.26. The stretch comes from Meshy's thin, fused underarm cloth. Next options: **(A) a helper armpit bone** (a twist/pit bone in the skeleton driven half-way between chest and upper arm: needs a skeleton change for the wizard only, so his own rig, more work in the animator) or **(B) remade armpit cloth in Blender** (new topology round each underarm with an even ring of edge loops, re-weighted by distance, like the hip patch: no game code, one export).
- **Still wrong:** small dark shards at the right hip below the belt (in the before too); the left sleeve's edge shows a thin dark tab at the back when running.
## 2026-12-09 runt walk: upright choice (agent creatures)
Picture: `motion_runt_upright.jpg` (left the crouch walk, right the upright walk; 120 fps HIGH, moving camera).
- **New:** `jeeb.Runt.Walk` 0 crouch (default) / 1 upright, live in Play (looks only, each machine its own). The upright clip is the townswoman's
  Walking_Woman retargeted to the runt (`Tools/trollrunt_walk_export.py`, imported by `Tools/ImportPeople.ps1` as `/Game/People/A_TrollRunt_Upright`).
- **Slide (gait lab, `TrollRunt_walk,TrollRunt_upright`):** crouch median 11% (quartiles 9-12), upright 10% (8-12); townsman reference 1%.
  Both clips' planted feet move 85-90 cm/s in the clip, which the speed match takes out.
- **Films:** crisp, no ghost copies on either. The upright walk reads as a small busy porter with his sack; the crouch is the scuttle.

## 2026-12-09 troll club blows land heavy (agent creatures)
Picture: `motion_troll_impact.jpg` (side and three-quarter around the impact; left the 2026-12-08 upright blow, right with the weight).
- **Measured first (JEEBWEIGHT, new log):** the upright blow's reach step followed the fist frame by frame: at the impact his hips went 35 cm
  in and 11 cm down, then 4 frames later back to 9 cm and 0. A spring back up right after the hit, which read light.
- **New (`jeeb.Troll.SwingWeight`, live; `TrollSwingUpright`):** On_Back_Fwd_Drop_Settle_Heel_Nod_Crunch_Second_Hold, default
  `1_8_12_7_0.12_18_5_3_0.7_0.3`. Over the wind-up the hips rock 8 cm back over the rear foot; from the start of the hit they drive 12 cm into the
  front foot, landing just before the club; the rear heel lifts 18 degrees (toes flat); at the impact the knees give 7 cm and the chest and head
  dip 3 and 5 degrees, peaking 0.12 of the blow later, then he rises through the follow-through. The step and drop the reach needs no longer
  spring back: they ease back over 0.3 s (Hold). The backhand gets 70% of it. Lean stays about 6 degrees (no hunch).
- **Hit balls unchanged (JEEBTROLLTIP, the server's):** the fist goes exactly where it went, but two later passes reacted to the new body:
  TrollClubClear (fixed: the club is cleared once on the unweighted body) and TrollArmsClear's wrist cap, which turned the club 45 cm at its head
  after the impact (found by tracing the hand through every pass). Through the hit frames the weighted blow's hand now takes the turn that
  pass gave the unweighted arm. Result, weight off vs on: blow 1 within 1-4 cm through every frame from u 0.36 (12 cm at the club's head on
  the first two wind-up frames, behind him); blow 2 within 4-7 cm from u 0.44 (12 cm at its first wind-up frame); max reach 144/143 and
  133/132 cm, same timing. Nothing the server decides changed.
- **Checks:** JEEBHUNCH weight off -> on: lean max 8.3 -> 8.5 degrees (mean 2.2 -> 2.3), head over shoulders min 7.5 -> 7.5 cm, hips at the
  impact 105 -> 96 cm. 120 fps HIGH film with a moving camera: crisp, no ghost copies. No motion-reviewer round (the owner judges it live).
- **Still:** the backhand's first wind-up frames sit 8 cm further out (reach 111 vs 103 at its start; max reach unchanged).

## 2026-12-11 playable troll

The held club attack started with the troll's first blow, then switched to the knight's full-body `SlashDown`. The drawn pelvis, trunk and upper chest reached 36.6°, 43.6° and 49.6° forward, compared with 0.8°, 8.4° and 17.7° on the original regular first blow. The charged attack now reaches for its original arm arc from the troll's own upright stance. It peaks at 0.7°, 9.5° and 19.4°. The combo takes the pelvis turn from its attack clips. It had inherited the sword guard's 54° turn to the right, which sent the drawn club sideways. The hips ease off their reach step after the active part of a blow.

The leading hit sphere reached 184 cm forward on the first blow and 146 cm on the backhand, from 68 and 91 cm. In MoveLab the charged hit dealt 50 damage at a starting distance of 200 cm and missed at 280 cm. Both combo blows hit for 15 each at 125 cm. The first blow dealt 14 at 160 cm, where the backhand missed after the first blow pushed the knight back.

The run lean was also visible on an unobstructed MoveLab lane. In the pose test, peak hips-to-neck and upper-chest lean went from 51.0° and 79.3° to 16.2° and 22.7°. The weighted-run reference reached 16.6° and 21.6°. The gait clips take their average pelvis, spine and arm rotations from the upright reference and keep their movement around those averages.

At 200 and 500 cm/s, distance between contacts of the same foot went from 255.0 to 433.6 cm walking and 384.4 to 653.6 cm running, both up 70%. With the soles at floor height, forward drift of the drawn ankles and toes averaged 0.27 cm/s and never exceeded 0.4 cm/s at the log's precision. The broader 2 cm window includes the first and last airborne frames. It measured mean ankle drift of 1.44 cm/s walking and 0.82 cm/s running, with brief peaks of 67 and 74 cm/s as the boots lifted or landed. The long walk has short airborne intervals between contacts.

The chest had 4,301 of 22,832 triangles sampling both sides of its metal mask. Its two sections now share the same material instance, so the texture controls the finish across their edges. In the same front chevron crop, pixels below 12/255 mean RGB fell from 262 to 15. The visible triangular breaks cleared on the front, shoulder straps and back. [Three views in MoveLab light](troll_chest_seams.jpg)

At the final defaults `JEEBFIST` measured 0.0 cm between the server's club hit volumes and the drawn club. The rock wrapped at least 0.72 with 0.0 cm gap. The rounded proxy still measured 6.3 cm of palm penetration against the 5 cm check. Sack wrap was 1.00 with 0.0 cm gap and 3.2 cm penetration through carry, wind-up, release, run and rush. The 0.05 s and 1.25 s throws launched at 4,230 and 4,800 cm/s, both at the configured 3° lift from the reticle line. The release still pops from the raised fist to the fixed spawn position near the shoulder, about 49 cm lower on the held throw.

[Walk and run frames](troll_gait_comparison.jpg) · [Club and rock frames](troll_club_and_throw.jpg)

The 700-frame HIGH film covered the run, club combo, rock throw and charged hit at 120 fps with a moving camera and TSR. Adjacent-frame crops showed single silhouettes on the moving boots, arms, club and rock. The swing ribbon stays visible behind the club. [HIGH film](troll_motion_120fps.mp4)
