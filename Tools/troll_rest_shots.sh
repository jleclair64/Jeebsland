#!/usr/bin/env bash
# Troll at rest (2026-12-05, agent trollrest): MoveLab, off screen, Saved/Shots. bash Tools/troll_rest_shots.sh stills|walk|start [tag] [extra args]
#   stills: eyes 0-1 the pose before round 3 (side, front; for the JEEBTROLLLINE numbers), then front, right side, left side, back, 3/4,
#           a closer front and side, and the neck from behind; jeeb.Test.TrollLog logs his joints once a second
#   walk:   frame sheets' frames (10 a second) from eyes that follow him: stand, walk 3 s, stand; from the side, the front and 3/4
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; MODE=${1:-stills}; TAG=${2:-a}; shift 2 2>/dev/null; EXTRA="$*"
E="0_0_160_0_-4_0.1_1024_-1"
case "$MODE" in
  stills)
    EYES="${E}_90_550+${E}_180_550+${E}_180_550+${E}_90_550+${E}_-90_550+${E}_0_550+${E}_135_550+${E}_180_400+${E}_90_400+0_0_230_0_-8_0.1_1024_-1_20_300"
    SET="*:jeeb.Test.TrollDo=kind23;*:jeeb.Test.TrollLog=1;0:jeeb.Troll.IdleLine=0_0_0_0;0:jeeb.Troll.IdleArm=0_22_2_0.96;0:jeeb.Troll.IdleTall=1_-4_1;2:jeeb.Troll.IdleLine=${LINE:-1_0_1_0};2:jeeb.Troll.IdleArm=${ARM:-1_22_2_0.96};2:jeeb.Troll.IdleTall=${TALL:-1_0_1}"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=3 -ShotFov=50 -ResX=1280 -ResY=720"; SECS=200 ;;
  walk)
    EYES="${E}_90_550+${E}_180_550+${E}_135_550"   # (550: at 650 he stands inside the lab wall and is not drawn)
    SET="*:jeeb.Test.TrollDo=kind23;0:jeeb.Test.TrollDo=walk3;1:jeeb.Test.TrollDo=walk3!2;2:jeeb.Test.TrollDo=walk3!3"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=9 -ShotEyesFilm=0.1_70 -ShotEyesFilmEvery=12 -benchmark -fps=120 -ShotFov=50 -ResX=960 -ResY=540"; SECS=320 ;;
  start)   # the first second of stand-to-walk, 40 frames a second, side and front
    EYES="${E}_90_550+${E}_180_550"
    SET="*:jeeb.Test.TrollDo=kind23;0:jeeb.Test.TrollDo=walk3;1:jeeb.Test.TrollDo=walk3!2"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=6 -ShotEyesFilm=0_40 -ShotEyesFilmEvery=3 -benchmark -fps=120 -ShotFov=50 -ResX=960 -ResY=540"; SECS=280 ;;
esac
NAME=trollrest_${MODE}_$TAG
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotNoHud -ShotName=$NAME $ARGS $EXTRA" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -E "JEEBTROLLLINE|JEEBEYE|Error: " Saved/Logs/$NAME.log | cut -c30-700 > Saved/Logs/${NAME}_lines.txt; wc -l Saved/Logs/${NAME}_lines.txt; ls Saved/Shots | grep -c $NAME
