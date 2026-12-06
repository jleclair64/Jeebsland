#!/usr/bin/env bash
# Pictures and films of the cave troll boss and Trollmaw Cave (TrollBoss.cpp, Caves.cpp), this project copy, never a visible window.
# Pictures land in Saved/Shots (<name>_<eye>.png, films <name>_<eye>_<nnn>.png). Single player; jeeb.Test.BossDo makes him repeat a move.
#   bash Tools/boss_shots.sh stills   the cave from near, mid and far, the passage, the chamber, the boss from every side and close up
#   bash Tools/boss_shots.sh moves    frame sheets' frames (10 a second): slam, sweep, charge, wake roar, walk, death, each from the side
#   bash Tools/boss_shots.sh smear    120 fps films, sliding and turning camera: the walk, the sweep and the slam with its shockwave
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
MODE=${1:-stills}
# the eyes come from the last log that has the cave and the boss (any earlier run; bash Tools/boss_shots.sh probe makes one: a server for 150 s)
if [ "$MODE" = probe ]; then bash Tools/uqueue.sh run bossprobe; MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name bossprobe -ArgLine "/Game/Field -server -log -port=7795 -nullrhi" -Seconds 150; bash Tools/uqueue.sh release bossprobe; grep -E "JEEBCAVE (search Trollmaw|7|all)|JEEBBOSS spawned" Saved/Logs/bossprobe.log | cut -c30-400; exit 0; fi
LOG=$(grep -l "JEEBBOSS spawned" $(ls -t Saved/Logs/*.log) 2>/dev/null | head -1)
eval "$(node Tools/boss_eyes.js "$LOG")" || exit 1
case "$MODE" in
  stills)
    EYES="$NEAR+$MID+$FAR+$MOUTH+$MSIDE+$MTOP+$PASSAGE+$CHAMBER+$WIDE+$HIGHV+$DOOR+$FRONT+$SIDE+$OTHER+$BACK+$FACE+$CLUBF+$CLUBS+$CLUBB+$WIDE"
    ARGS="-ShotName=boss -ShotEyes=$EYES -ShotEyesSet=*:jeeb.Test.BossDo=8;19:jeeb.Test.BossDo=1 -ShotEyesStart=14 -ShotEyesGap=3.5 -ResX=1280 -ResY=720"; SECS=280; NAME=bossstills ;;
  moves)
    EYES="$WATCH+$WATCH+$HIGHV+$WATCH+$WIDE+$WATCH+$HIGHV"
    SET="0:jeeb.Test.BossDo=1;1:jeeb.Test.BossDo=2;2:jeeb.Test.BossDo=3;3:jeeb.Test.BossDo=6;4:jeeb.Test.BossDo=7;5:jeeb.Test.BossDo=5;6:jeeb.Test.BossDo=1"
    ARGS="-ShotName=bossmove -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=14 -ShotEyesGap=9 -ShotEyesFilm=0.3_70 -ShotEyesFilmEvery=12 -benchmark -fps=120 -ResX=1280 -ResY=720"; SECS=420; NAME=bossmoves ;;
  cave)   # (2026-12-05b) the long passage every 50 m and its three side rooms, from the log's JEEBCAVE Trollmaw eyes lines
    PE=$(grep -a "JEEBCAVE Trollmaw eyes:" $(grep -la "JEEBCAVE Trollmaw eyes:" $(ls -t Saved/Logs/*.log) | head -1) | tail -1 | sed 's/.*eyes: *//' | tr ' ' '+')
    RE=$(grep -a "JEEBCAVE Trollmaw room eyes:" $(grep -la "JEEBCAVE Trollmaw eyes:" $(ls -t Saved/Logs/*.log) | head -1) | tail -1 | sed 's/.*eyes: *//' | tr ' ' '+')
    EYES="$PE+$RE"
    ARGS="-ShotName=bosscave -ShotEyes=$EYES -ShotEyesStart=16 -ShotEyesGap=3 -ResX=1280 -ResY=720"; SECS=200; NAME=bosscave ;;
  tells)  # (2026-12-05b) the new tells, from above and the side: slam, sweep, charge, rockfall, phase roar, death (frames every 0.5 s)
    EYES="$HIGHV+$WATCH+$HIGHV+$HIGHV+$HIGHV+$WATCH+$WATCH"
    SET="0:jeeb.Test.BossDo=1;1:jeeb.Test.BossDo=1;2:jeeb.Test.BossDo=2;3:jeeb.Test.BossDo=3;4:jeeb.Test.BossDo=9;5:jeeb.Test.BossDo=4;6:jeeb.Test.BossDo=5"
    ARGS="-ShotName=bosstell -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=14 -ShotEyesGap=8 -ShotEyesFilm=0.5_12 -ResX=1280 -ResY=720"; SECS=360; NAME=bosstells ;;
  smear)
    EYES="$WATCH+$WATCH+$WATCH"
    SET="0:jeeb.Test.BossDo=7;1:jeeb.Test.BossDo=2;2:jeeb.Test.BossDo=1"
    ARGS="-ShotName=bosssmear -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=14 -ShotEyesGap=10 -ShotEyesMove=3_40_0 -ShotEyesFilm=4.9_90 -benchmark -fps=120 -ResX=1280 -ResY=720"; SECS=420; NAME=bosssmear ;;
esac
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen $ARGS" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -E "JEEBBOSS (spawned|body)|JEEBEYESET|Failed to compile Material|Error: " Saved/Logs/$NAME.log | cut -c30-260 | head -20
ls Saved/Shots | wc -l
