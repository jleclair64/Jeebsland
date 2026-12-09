#!/usr/bin/env bash
# The waterfall's solid rock walked (2026-12-08, Waterfalls.cpp; Docs/Polish/Nature.md item 9): one hidden standalone run in this copy,
# the knight walked by -MapWalk (MapWalkTest.cpp) round the pool on the east bank, along the ledge's foot to the west bank, across the
# ledge's top by the basin and off its front, down the chute's bed from above its step, up the low rock east of the ledge, and from the pool into the ledge's
# face (that last leg stops at the rock or climbs it: a TIMEOUT there is expected). Prints the JEEBMAPWALK lines: STUCK (under 30 cm in
# 3 s) and UNDER-GROUND (feet over a metre under what is above them) mark a snag or a fall through.   bash Tools/fall_walk.sh [seconds, 420]
cd "$(dirname "$0")/.."
N="$(basename "$(pwd)")"
# (frame metres x along the river from the fall's foot, u across, from Art/Waterfall/site0.json; T: stand him there)
PTS="83570_45594;82968_45619;82708_45551;82635_45207;82577_44912;82540_44615;82523_44314;82615_44001;83148_43833;82286_44596_T;82352_44880;82354_45061;82639_45005;81617_44886_T;81815_44861;82004_44843;82776_45694_T;82298_45501;81992_45469;81799_45534;82807_44732_T;82360_44788"
bash Tools/uqueue.sh run $N >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name fallwalk -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=640 -ResY=360 -ShotNoHud -MapWalk=$PTS" -Seconds ${1:-420}
bash Tools/uqueue.sh release $N >/dev/null
grep -E "JEEBMAPWALK|JEEBFALL (solid|built)|Error: |Fatal" Saved/Logs/fallwalk.log | cut -c30-300
