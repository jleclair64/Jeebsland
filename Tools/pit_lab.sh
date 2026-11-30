#!/usr/bin/env bash
# Test pictures of Steele Creek's pit (2026-11-29, PitFight.h), never a visible window: bash Tools/pit_lab.sh [extra arguments]
# Eyes round the ring at (-92900, -3400): a spectator at the south-east, from above, the south-east corner's bones close up, and from the west.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
X=-92900; Y=-3400
e() { echo "$(($X + $1))_$(($Y + $2))_$3_$4_$5"; }
EYES="$(e -1400 700 170 -27 -6)+$(e -1300 0 2200 0 -58)+$(e -900 850 80 -45 -6)+$(e 0 -1400 170 90 -5)+$(e -1400 700 170 -27 -6)_0.35"
NAME=pitpics
rm -f Saved/Shots/${NAME}_*.png
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=$NAME -ShotEyes=$EYES -ShotEyesStart=14 -ShotEyesGap=6 -ResX=1280 -ResY=720 $*" -Seconds 170
bash Tools/uqueue.sh release $NAME
grep -E "JEEBEYE |JEEBPIT|Error: " Saved/Logs/$NAME.log | cut -c30-300 | head -20
ls Saved/Shots | grep $NAME
