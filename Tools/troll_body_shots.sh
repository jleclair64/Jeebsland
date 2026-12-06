#!/usr/bin/env bash
# The troll's body checks (2026-11-30, new upright Meshy body), MoveLab, never a visible window. Pictures in Saved/Shots.
#   bash Tools/troll_body_shots.sh sheets <tag>   bare troll (-ShotBare): club swings (jab: both blows), idle and walk, side and 3/4,
#                                                 frame sheets (every 12th frame at 120 fps), plus front and back stills
#   bash Tools/troll_body_shots.sh armour <tag>   armoured troll stills from six sides, close
#   bash Tools/troll_body_shots.sh film <tag>     120 fps film of both club swings, the camera turning and sliding (smear check)
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
MODE=$1; TAG=${2:-x}; E="0_0_130_0_-4_0.1_1024_-1"
case "$MODE" in
  sheets)
    EYES="${E}_90_520+${E}_135_520+${E}_90_520+${E}_135_520+${E}_90_520+${E}_135_520+${E}_180_380+${E}_0_380"
    SET="0:jeeb.Test.TrollDo=jab;1:jeeb.Test.TrollDo=jab!2;2:jeeb.Test.TrollDo=unblock;4:jeeb.Test.Walk=0.4;6:jeeb.Test.Walk=0"
    ARGS="-ShotBare -ShotEyesFilm=0.3_18 -ShotEyesFilmEvery=12 -ShotEyesGap=6 -benchmark -fps=120"; SECS=420 ;;
  armour)
    EYES="${E}_180_330+${E}_135_330+${E}_90_330+${E}_45_330+${E}_0_330+${E}_-90_330+${E}_-135_330"
    SET="0:jeeb.Test.TrollDo=unblock"
    ARGS="-ShotEyesGap=4"; SECS=240 ;;
  moves)
    L="0_0_35_0_20_0.1_1024_-1"
    EYES="${E}_90_420+${E}_135_420+${E}_0_420+${E}_90_420+${L}_150_300+${L}_90_300+${E}_45_420"
    SET="0:jeeb.Test.TrollDo=run3;1:jeeb.Test.TrollDo=sprint3;2:jeeb.Test.TrollDo=sprint3!2;3:jeeb.Test.TrollDo=jab;4:jeeb.Test.TrollDo=run3!2;5:jeeb.Test.TrollDo=sprint3!3;6:jeeb.Test.Walk=0.4"
    ARGS="-ShotEyesFilm=0.3_10 -ShotEyesFilmEvery=4 -ShotEyesGap=6"; SECS=360 ;;
  loco)
    # (2026-12-06) fixed side camera, 120 fps: walk, run, sprint, then standing and the start into the walk (foot slide and smear check)
    EYES="${E}_90_520+${E}_90_520+${E}_90_900+${E}_90_520+${E}_90_520"
    SET="0:jeeb.Test.Walk=0.4;1:jeeb.Test.Walk=0;1:jeeb.Test.TrollDo=run3;2:jeeb.Test.TrollDo=sprint3;3:jeeb.Test.Walk=0;4:jeeb.Test.Walk=0.4"
    ARGS="-ShotWalk -ShotGroundMarks -ShotEyesFilm=0.05_96 -ShotEyesFilmEvery=3 -ShotEyesGap=4 -benchmark -fps=120"; SECS=420 ;;
  film)
    EYES="${E}_120_520"; SET="0:jeeb.Test.TrollDo=jab"
    ARGS="-ShotEyesFilm=0.3_200 -ShotEyesMove=25_80_0 -ShotEyesGap=6 -benchmark -fps=120"; SECS=300 ;;
esac
NAME=trollbody_${MODE}_$TAG
bash Tools/uqueue.sh run trollfix
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotName=$NAME -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 $ARGS -ResX=1280 -ResY=720" -Seconds $SECS
bash Tools/uqueue.sh release trollfix
grep -E "JEEBTROLL|JEEBTROLLDO|Error: |Failed to compile" Saved/Logs/$NAME.log | cut -c30-260 | head -20
ls Saved/Shots | grep -c $NAME
