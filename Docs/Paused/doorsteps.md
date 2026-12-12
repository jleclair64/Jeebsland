# doorsteps agent (copy ../JeebsAgents/doorsteps, branch agent/doorsteps)
Task: 14 walk-in rooms (SP_Home1-8, SPM2, SPM4, SR2-5) failed -WalkInTour on main a9c5d19f (stuck on the SilverHome solid, ISM_11/16).
CAUSE (measured): not sculpt/bench. Short tour passes on main code with/without -NoSculpt and at dusk; my full tour on main code: only SR3
 failed. Step profile (probe in tour): the home has ~5 steps of 21 cm, ~30 cm deep (0,-22,-43,-64,-87, ground -96); knight stands on -43
 step and intermittently fails UE step-up at the -22 riser. Flaky, so rooms2's 56/56 was luck.
FIX: AHouseInterior::BuildStepRamp (HouseInterior.cpp, before SpawnWalkIn): next tick after BeginPlay for walk-in rooms, profiles the
 owner's solid + DrawnHeight 3 lines x 5 cm out 4 m, upper hull from landing to foot, hidden pawn-only boxes (tags JeebNoMantle,
 JeebStepRamp). Log JEEBSTEPRAMP. -NoStepRamp switch. Also tour probe lines "step profile"/"drawn ground".
Scripts: Saved/doorsteps_scratch/ds_build.sh, ds_run.sh NAME SECS "args".
Next: check ds_ramp log -> full tour x2 (ds_full2/3) -> map_net (timeout 2400 bash Tools/map_net.sh) -> -SilverRoadWalk -> one half-size
 picture of a Silver Point doorstep -> docs (WalkIn.md, HowToTest, ProjectNotes) -> merge main -> commit (not KnightClips.bin) -> report.
