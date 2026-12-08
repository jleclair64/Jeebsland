#!/usr/bin/env bash
# Pictures and films of the quest bosses of The Deeps (QuestBoss.cpp, 2026-12-07), this project copy, never a visible window.
# Single player; jeeb.Test.QBossDo makes a boss repeat a move. Pictures land in Saved/Shots (<name>_<eye>.png, films <name>_<eye>_<nnn>.png).
#   bash Tools/qboss_shots.sh stills   each boss from the front, the side and close up, then three of his moves from above (frames 0.5 s apart)
#   bash Tools/qboss_shots.sh check    the Tusk Crown close up from four sides; Grubnik walking at four gaits (jeeb.QBoss.KingGait 0.8 1 1.25 1.5:
#                                      foot slide in the log, JEEBNPCSLIP GoblinKing); his bombs
#   bash Tools/qboss_shots.sh smear    120 fps films with a sliding camera: the Warden's blink, the Construct's beam, Grubnik walking and spinning
# The eyes come from the last log with "JEEBQBOSS spawned" lines (any run of the real map: Tools/quest_run.sh makes one).
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
MODE=${1:-stills}
LOG=$(grep -l "JEEBQBOSS spawned" $(ls -t Saved/Logs/*.log) 2>/dev/null | head -1)
eval "$(node Tools/qboss_eyes.js "$LOG")" || exit 1
case "$MODE" in
  stills)
    EYES="$W_FRONT+$W_SIDE+$W_CLOSE+$W_HIGH+$W_HIGH+$W_HIGH+$C_FRONT+$C_SIDE+$C_CLOSE+$C_HIGH+$C_HIGH+$C_HIGH+$G_FRONT+$G_SIDE+$G_CLOSE+$G_HIGH+$G_HIGH+$G_WATCH"
    SET="0:jeeb.Test.QBossDo=99;3:jeeb.Test.QBossDo=1;4:jeeb.Test.QBossDo=2;5:jeeb.Test.QBossDo=3;6:jeeb.Test.QBossDo=99;9:jeeb.Test.QBossDo=5;10:jeeb.Test.QBossDo=6;11:jeeb.Test.QBossDo=7;12:jeeb.Test.QBossDo=99;15:jeeb.Test.QBossDo=8;16:jeeb.Test.QBossDo=10;17:jeeb.Test.QBossDo=11"
    ARGS="-ShotName=qboss -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=16 -ShotEyesGap=6 -ShotEyesFilm=2.4_6 -ShotEyesFilmEvery=12 -benchmark -fps=30 -ResX=1280 -ResY=720"; SECS=320; NAME=qbossstills ;;
  crown)
    EYES="$CROWN_A+$CROWN_B+$CROWN_C+$CROWN_D"
    ARGS="-ShotName=qbcrown -ShotEyes=$EYES -ShotEyesSet=0:jeeb.Test.QBossDo=99 -ShotEyesStart=16 -ShotEyesGap=3 -ResX=1280 -ResY=720"; SECS=200; NAME=qbcrown ;;
  check)
    EYES="$CROWN_A+$CROWN_B+$CROWN_C+$CROWN_D+$G_HIGH+$G_HIGH+$G_HIGH+$G_HIGH+$G_HIGH"
    SET="0:jeeb.Test.QBossDo=99;4:jeeb.Test.QBossDo=50;4:jeeb.QBoss.KingGait=0.8;5:jeeb.QBoss.KingGait=1;6:jeeb.QBoss.KingGait=1.25;7:jeeb.QBoss.KingGait=1.5;8:jeeb.Test.QBossDo=8;8:jeeb.QBoss.KingGait=1"
    ARGS="-ShotName=qbcheck -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=16 -ShotEyesGap=8 -ShotEyesFilm=2.4_6 -ShotEyesFilmEvery=12 -benchmark -fps=30 -ResX=1280 -ResY=720"; SECS=300; NAME=qbcheck ;;
  smear)
    EYES="$W_WATCH+$C_HIGH+$G_HIGH+$G_HIGH"
    SET="0:jeeb.Test.QBossDo=4;1:jeeb.Test.QBossDo=5;2:jeeb.Test.QBossDo=50;3:jeeb.Test.QBossDo=10"
    ARGS="-ShotName=qbsmear -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=16 -ShotEyesGap=10 -ShotEyesMove=3_40_0 -ShotEyesFilm=4.9_90 -benchmark -fps=120 -ResX=1280 -ResY=720"; SECS=360; NAME=qbsmear ;;
esac
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -PeopleLog $ARGS" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -aE "JEEBQBOSS |JEEBEYESET|JEEBSLIP|Failed to compile Material|Error: " Saved/Logs/$NAME.log | cut -c30-260 | head -40
ls Saved/Shots | wc -l
