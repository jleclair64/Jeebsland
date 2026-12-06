# Pose check and grip points (2026-12-05, agent posecheck)

Owner: "You seem to have a lot of trouble with 3d spatial things like making sure hands are on weapons ... fingers around a handle ... hands going around poles." Hand placement used to be hand-tuned offsets judged from pictures (`jeeb.Broom.HandL`, `WristL`, `jeeb.Troll.FistAt`, `CarrySlide` ...). Now there are measured grip points, a grip solver, and a check that measures every pose in numbers.

## Run it

    bash Tools/pose_check.sh                 # about 2 minutes, hidden server, one Unreal slot
    bash Tools/pose_check.sh -GripMeasure    # also re-measures every mesh in Grips.csv

Writes `Saved/PoseCheck/`:
- `report.txt`: both summaries (old offsets, then `jeeb.Grip.Auto 1`).
- `baseline_report.txt`, `auto_report.txt`: counts by rule, then one line per character | scenario | item | rule with the failing frames, the worst number and its frame.
- `baseline_fails.csv`, `auto_fails.csv`: one line per failing frame (who, scenario, item, rule, frame, value).
- `grips_measured.csv` (with `-GripMeasure`).

Code: `Source/Jeebsland/PoseCheck.cpp` (run from `AWorldTerrain::BeginPlay` like `-JagScan`), `GripSolver.cpp/.h`.

## What it does

It drives the real animator (`FKnightAnimator`, the code every machine runs) at 60 fps through 128 scenarios: knight with every weapon (idle, walk, run, sprint, both jabs, block), bows (draw), axe chop, pickaxe mine, fishing, drinking, sitting, the torch; wizard with staff and wand (idle, walk, run, cast, block), on the broom (hover and sprint), torch; troll with the three clubs and the broadsword (same moves), the rock wind-up and throw, the sack, the torch. The first 0.7 s of each is skipped (blend in).

**Every joint is read off the DRAWN mesh** (component-space bones of the mesh you see), never the rig file. The troll's `TrollRig.csv` joints sit far from his drawn ones (log `JEEBPOSE joints`: at idle his drawn right hand is 40 cm from the rig's, knees and ankles about 20 cm, reversed front to back). The knight and wizard rigs match their drawn mesh exactly (0 cm, every joint). The troll's fists are his drawn fists (`TrollRightFistWorld`/`TrollLeftFistWorld`).

## Rules (Tuning.ini `[PoseCheck]`, live-reloaded)

| Rule | Limit |
|---|---|
| palm off grip (fist hole off the handle line; broom: off the broom's line) | 3 cm (`PalmOff`) |
| fingers off / into grip (fist inner radius 2.4 cm vs the measured handle radius) | 1.5 cm (`FingerGap`) |
| wrist flex / bent back / sideways | 75 / 65 / 35 degrees |
| elbow or knee backwards (middle joint on the wrong side of the line, in the upper bone's own frame: knee forward, elbow back) | 8 degrees of bend (`HingeBack`) |
| standing: ankles ahead/behind the hips' ground point | 8 cm |
| standing: head ahead of the chest | 22 cm |
| fist or held item inside head, trunk or legs (the game's hurt capsules) | 1 cm |
| planted foot sliding (lowest foot within 2 cm of its floor) | 30 cm/s |
| rig joint off drawn joint (once per character) | 2 cm |

## Grips.csv

`Content/Data/Grips.csv`: one row per held or carried thing: sword, axe, pickaxe, spear, broadsword, battle axe, katana, wand, staff, bow, fishing rod, longbow, crossbow, the three troll clubs, dagger, broom (both hands), torch, the troll's rock (type `sphere`), the rock sack (type `neck`, the slimmest slice in its top half), three potions, the arrow (`pinch`). Columns: grip centre and handle axis in the model's space, handle radius, cm along the axis for the first and second hand, item length past the grip each way. Values marked `measured` came from `-GripMeasure` (the mesh's vertices 2 cm either side of the grip, 75th percentile radius); the procedural weapons (spear, broadsword, battle axe, katana, rod) use WeaponDesign.h's 2.2-2.6 cm.

Measured radii: sword 1.6, dagger 1.5, wand 2.0, axe 2.4, staff 3.0, pickaxe 3.1, longbow 2.9, bow 3.4, broom 3.8, clubs 3.5-3.9, torch 1.6, rock 5.9 (ball), sack neck 3.0, potions 1.8-2.3 cm.

## The grip solver (`jeeb.Grip.Auto`, 0 by default)

- **Broom:** both fists' holes put ON the handle line (24 and 54 cm ahead of the seat, from Grips.csv), the hand turned so the hole runs along the handle, two-bone reach, and the elbow swung round the shoulder-to-grip line (13 tries, 15 degrees apart) to the straightest wrist.
- **Any one-handed item:** if the wrist is past 80% of a limit, the arm is re-solved with the fist hole and handle line held where they are (the item doesn't move; it may roll about its own handle).
- **Troll:** the held item moves from the rig file's fist to his drawn fist (`RightGripWorld`). His arms are not re-solved yet (the solver works on rig joints; it must use `TrollAt`/`TrollReach`). On a dedicated server there is no drawn mesh, so the server's hit boxes still follow the rig fist.
- **Fingers:** none of our skeletons has finger bones. The knight's and wizard's fingers are the `FistR`/`FistL` morph targets (a fixed curl, inner radius about 2.4 cm, `Tools/knight_fist.py`), the troll's fist is sculpted. So the per-joint finger curl the brief asked for can't be done without new finger bones; the check compares the fist's inner radius with each handle instead.

## Baseline vs Auto (2026-12-05, after merging main at 115b1dcb)

| | old offsets | Auto |
|---|---|---|
| failing frames (of 18,992) | 15,775 | 8,693 |
| troll palm off grip R (club 30-40 cm off his drawn fist) | 4,394 | 0 |
| troll item inside body | 1,400 | 719 |
| wizard palm off grip on the broom R / L | 278 / 139 | 0 / 139 (left fist 8.8 cm short of 54 cm: arm too short at that spacing) |
| wrist sideways R (all) | 4,585 | 3,258 |
| wrist flex / bent back R (all) | 919 / 74 | 575 / 28 |

Still failing with Auto on (report, not hand-tuned): troll standing ankles about 9 cm behind his hips (1,273 frames, every standing scenario); troll wrists flexed and sideways on the club (his rig-joint arm poses); troll left elbow backwards carrying the sack (25 degrees), right elbow in a few jab frames; the club through his body while running (up to 14 cm); knight right elbow backwards in some jabs; knight fist and blade into his legs in some swings; planted feet sliding in the knight's and wizard's walk and run (up to 390 cm/s on the wizard's run with a staff: the stride doesn't match the 500 cm/s test speed); wizard's staff wrist sideways at idle. Goblins are not covered (they are `UNpcAnimInstance` people, not this animator, and hold nothing).
