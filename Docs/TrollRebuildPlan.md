# Rebuilding the troll's skeleton and movement (plan, 2026-12-11)

Owner, 2026-12-11 evening, after Codex's round 1 (b3fd7685): "The troll part one looks awful. I think you need to
completely rebuild the trolls skeleton and movement again." This has been retuned for a month, so the rule applies: change the method, not the numbers.

## 1. What's wrong now (from the code and notes)

- **Two skeletons, one copied onto the other.** The pose is solved on the knight's 24 bones stretched to troll lengths
  (`FClipLib::GetTroll`, `Content/Data/TrollRig.csv`), then copied bone by bone onto Meshy's own rig on `SK_Troll`
  (`TrollPose`: mesh-space turn from bind). The two bind poses agree only to 7.7-13 cm on average, and knees, ankles and wrists
  sit up to 30 cm apart (ReviewLessons, 2026-12-05). So every foot plant, grip and hand target is solved on one body and drawn
  on another. The fixes for that: `TrollFistWorld` reads the drawn hand because ours is wrong, the rock still sinks 6.3 cm into the palm,
  and the 2026-11-21 back-to-front fit.
- **Human clips, then bent back by hand.** The moves are the knight's 85 clips plus Mixamo mutant and axe clips
  (`TrollIdle/Walk/Run/Throw/Smash/Backhand`, since 12-05), all retargeted onto the *knight's* proportions first. Then passes
  undo what the clips are: `TrollIdleTall` stands the mutant up, `MatchGaitCarriage` swaps his carriage for the knight's
  Walking/WeightedRun, `TrollSwingUpright` cuts 85% of the blow's bends, `TrollStandTall`, and round 1 stretched strides 70%
  (past the 1.6x warp lesson). What's left is neither the clip's brute motion nor a designed troll motion.
- **A stack of order-dependent passes.** About 20 `Troll*` passes in `KnightAnimatorTroll*.cpp` (2,300 lines) run on top of one another:
  idle tall, gait feet, stride, foot lock, swing upright, swing weight, club clear, arms clear (wrist cap), bare guard, club carry,
  sack hand, throw, punch, leap air. There are 66 `jeeb.Troll.*` console variables and 60 troll lines in Tuning.ini. Each fixes the one before it.
  For example, the 12-09 swing weight made `TrollArmsClear` turn the club 45 cm. Knight-only fallbacks still leak through
  (12-11: the knight's `SlashDown` and the `Idle_SS` guard's 54-degree hip turn).
- **A poor rig and weights at the source.** Meshy's auto-rig has 24 bones: one neck, no clavicle travel worth the name, no fingers
  (`troll_fingers.py` and the grip cvars fake a fist), and automatic weights. Results: chest specks and seams, the shoulder hump
  folding into the head, palms through the rock, and armour fitted to a body whose weighting keeps changing (`troll_armour_fit.py` pose_clear).
- **Net:** the motion is designed nowhere. It comes out of a human clip, a lossy retarget, a lossy copy and a dozen corrections.
  No more passes will make it read as a troll.

## 2. Ways to rebuild

| | (a) His own skeleton, his own clips, engine-played | (b) Meshy rig + Meshy action library | (c) Knight skeleton, authored clips instead of passes |
|---|---|---|---|
| Skeleton | Mixamo auto-rig of his mesh (about 65 bones: 3 spine, neck, clavicles, fingers), weights cleaned in Blender (or Rigify if Mixamo fails) | Meshy's 24 bones, as now | Knight's 24, stretched (as now) |
| Clips | Mixamo clips retargeted by Mixamo *onto his own body*, so what the viewer shows is what plays. No retarget of ours. | Meshy actions on his rig, already used for the NPC trolls (Idle_3, Slow_Orc_Walk, Run_02, boss Slam/Sweep/Roar) | Blender-keyed or Mixamo-on-knight clips |
| Look | Best: brute weight from the clip, real fingers round the club, weights made for his shape | Fair for walking and roaring; few one-handed club blows; same weight and finger problems | Same 7-30 cm copy error and human base; fewer passes, same ceiling |
| Work | Large: new skeleton and import, anim instance, hit data, armour re-bind, cleanup | Medium | Medium-large (keying clips by hand is slow) |
| Risk | Mixamo rig quality on a 2.2 m hunchbacked body (checked first, at no cost); armour must be re-bound | Low technically, but the look ceiling is the problem | Repeats the failing method |
| Cost | Free (Mixamo); Blender time | About 3 credits a clip | Free |

**Gameplay under each.** Today the server runs the same C++ pose code, so hit spheres ride the club bone (`JEEBTROLLTIP`) on the
knight's Jab1/Jab2 rows. Under (a) and (b) the pose is played by the engine on clients, the way `TrollBoss` already does with
`UNpcAnimInstance`. The server must not depend on a ticking mesh, so:
- **Hit and hurt data are baked**: an editor script samples each attack clip on his skeleton (club tip, fist and forearm
  spheres, hurt bones every 1/60 s) into `Content/Data/TrollHitPaths.csv`. The server reads the sphere path by move time and draws nothing.
  It is the same idea as the boss's fixed `SlamHitT`/`SweepHitT`, but with real paths. Hurt boxes come from a baked
  bone-at-time table, or simple capsules on the pawn while nothing plays.
- **Timing comes from his own data**: troll rows (a `TrollMoves.csv`, or rows tagged troll in KnightMoves.csv) take each clip's own
  length, wind-up and hit window (read from the clip, per the lessons), not the knight's Jab windows warped to fit.
- **Online:** unchanged in kind. The move id and start time already replicate, and each client plays the clip from them. The server
  decides hits from the baked table. Movement speeds stay server-owned; clients pick play rate from speed / stride.
- **Club, rock and sack:** sockets on his own `hand_r` and `hand_l`, closed by real finger bones (a grip pose layered on the fingers only).
  The throw spawns at the releasing hand socket (12-11 lesson). The punch, hop and charged jump use clips (Mutant Punch, Mutant
  Jumping, a hop) on the same server timing.

## 3. Pick and staged build

**Pick (a).** It is the only option that removes both root causes, the copy between skeletons and human motion bent by hand.
It also follows the boss's working path. (b) stays the fallback for single clips Mixamo lacks, re-keyed onto the new skeleton in Blender.

**Stage 0: taste in the Mixamo viewer (no code, about 1 hour, main session in Chrome).** Export his bare mesh from
`Art/People/Troll/Troll_rigged.glb` as an unrigged FBX (Blender), upload it to Mixamo's auto-rigger, and check the markers and
the deformation at the shoulders and hump. Preview the candidates *on his body*:
idle (Mutant Breathing Idle, Breathing Idle, Brute-style heavy idle), walk (Mutant Walking, Drunk/Heavy Walk), run (Mutant Run,
Running with a weight), one-handed blows (Standing Melee Attack Downward / Horizontal / Backhand, Mutant Swiping), punch
(Mutant Punch), roar (Mutant Roaring), throw (Throw), hit (Big Hit / Hit Reaction), block, death (Mutant Dying), jump (Mutant Jumping).
These are candidates; measure them before wiring them in (JEEBPATH). Screen-record 6-10 of them as GIFs, then give the owner a two-way pick: stooped brute (Mutant set) or upright warrior (standard heavy set).
If the auto-rig deforms badly, try Rigify in Blender (via Blender MCP) before going further.

**Stage 1: rough in game, looks only (one Claude agent, own copy, about a day).** Download the picked clips (FBX Binary, With Skin
for the first, Without Skin for the rest, 30 fps, no keyframe reduction) to `Art/People/Troll2/`. New `Tools/ImportTroll2.ps1`,
modelled on `ImportTrollBoss.ps1` and `ImportTrollWarriorClips.ps1`: a Blender clean-up pass (weights round the hump and chest,
scale, facing) and a windowless import to `/Game/Troll2` (SK_Troll2, its own skeleton, the clips). Draw him with an anim instance
(idle/walk/run/rush blend by speed and an action slot) behind `jeeb.Troll.Rig 2`. The old path stays on 1, and hit boxes stay on the old server path.
The owner plays it live: walk, run, swing, throw. Polish only what he likes.

**Stage 2: gameplay on his own clips.** Bake the hit and hurt tables, write the troll move rows from the clips, move the club, rock and sack onto sockets
with a finger grip, and use engine two-bone foot IK on slopes. Re-bind the troll armour kit to the new skeleton (Blender weight transfer from the body,
then `troll_armour_fit.py` re-run). Reviews in one round on one build: motion (sheets plus foot slide), visual (club grip, armour),
smear film at 120 fps, shattering close-ups of the re-bound kit, online (server plus two clients, hit parity with the baked table),
and performance (engine anim on many trolls).

**Stage 3: remove the old path** once the owner approves. Delete `FClipLib::GetTroll`, `TrollRig.csv`, `troll_rig_export.py`, `TrollPose`
and the procedural passes (IdleTall, MatchGaitCarriage, SwingUpright/Weight, StandTall, ClubClear, ArmsClear, BareGuard, ClubCarry,
SackHand, Stride, GaitFeet, FootLock, LeapAir, Punch, Throw poses), their cvars and the `[Troll]` pose keys in Tuning.ini, plus `SK_Troll`
and the old clips. Keep gameplay numbers (speeds, leap, cooldowns). Later, optionally: the NPC trolls and boss move onto the same skeleton.

## 4. Who does what

- **Main session (Claude):** Mixamo in Chrome (upload, previews, GIFs, downloads; the owner is logged in there), the owner's pick,
  merging, and online and integration review.
- **Claude agent `troll2` (Opus, high), own copy:** stages 1-3 plumbing: Blender export and import script, anim instance, baked
  hit tables, move rows, sockets, armour re-bind, old-path removal.
- **Codex (leads movement and animation, one big job per 5 hours):** (1) `--eyes` on the stage 0 GIFs to pick clips and say what the rig does
  badly (cheap, same evening). (2) Its one big job after stage 1: motion polish in its own copy on the new path (blend
  times, play rates against stride, the grip pose, foot IK, hit-window placement), reviewed by Claude's motion reviewer before merge.
  Files split: Codex owns the anim instance's tuning values and the grip pose; `troll2` owns import, server and data.
- **Blender weight clean-up:** `troll2` with the Blender MCP (precedent `troll_kit_clean.py`), checked by Codex `--eyes` pictures.

## 5. Questions for the owner

1. Feel: a stooped heavy brute (Mixamo's Mutant set) or an upright warrior with heavy weapon clips? Stage 0 shows both on his body.
2. May the main session upload his model to your Mixamo account for auto-rigging? His armour pieces will need re-binding to the new skeleton.
3. May his attacks have their own timing and reach (slower, heavier blows than the knight's), or must they keep the knight's windows?

## Codex's view

Not asked yet: Codex was at its usage limit when this plan was written (19:26; it is free again at 10:13 PM). Ask it then with
`bash Tools/AskCodex.sh --quick "read Docs/TrollRebuildPlan.md; what would you change; agree with (a)?"`, and add its answer here before stage 1 starts.

## Owner's answers (2026-12-11 evening)
1. Style: "whatever will have the least problems adding, so probably whatever is closest to the knight or fits the mixamo movements the best" -> upright heavy humanoid set (Mixamo's standard heavy/brute humanoid clips), not the stooped Mutant set, unless the stage 0 preview shows the Mutant rig fits his body clearly better.
2. Mixamo: "Yes, upload it" (main session in Chrome, the owner's account).
3. Timing: "Yes, own timing" (slower, heavier swings and reach from his own clips).
