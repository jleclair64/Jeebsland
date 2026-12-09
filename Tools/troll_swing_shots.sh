#!/usr/bin/env bash
# The troll's club blows, before/after the upright base (2026-12-08, agent trollswing): MoveLab, off screen, Saved/Shots.
#   bash Tools/troll_swing_shots.sh sheets|smear [tag] [extra args]
#   sheets: both blows (jab, then the queued second) at 30 frames a second from the side (90) and three-quarter (135), first with
#           jeeb.Troll.SwingBase=0 (as before), then the default; then the block from the front and side, before and after.
#           JEEBHUNCH lines (every swing frame) and JEEBTROLLTIP lines (the hit balls) go to Saved/Logs/<name>_lines.txt.
#   smear:  120 fps film of the blows with a sliding, turning camera (after only).
# BEFORE=... / AFTER=... override the two SwingBase values (default 0 and the cvar's default); WBEFORE=... / WAFTER=... the two
# jeeb.Troll.SwingWeight values (2026-12-09: the weight into the blow; default 0 and the cvar's default). Weight before/after alone:
#   BEFORE=1_0.85_12_0.3_45_30_6 bash Tools/troll_swing_shots.sh sheets w   (JEEBWEIGHT lines: shift, give, heel, step, drop, miss)
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; MODE=${1:-sheets}; TAG=${2:-a}; shift 2 2>/dev/null; EXTRA="$*"
E="0_0_160_0_-4_0.1_1024_-1"
B0=${BEFORE:-0}; A1=${AFTER:-1_0.85_12_0.3_45_30_6}; WB=${WBEFORE:-0}; WA=${WAFTER:-1_8_12_7_0.12_18_5_3_0.7_0.3}
case "$MODE" in
  sheets)
    EYES="${E}_90_550+${E}_135_550+${E}_90_550+${E}_135_550+${E}_180_450+${E}_90_450+${E}_180_450+${E}_90_450"
    SET="*:jeeb.Test.TrollDo=kind23"
    for i in 0 1 4 5; do SET="$SET;$i:jeeb.Troll.SwingBase=$B0;$i:jeeb.Troll.SwingWeight=$WB"; done
    for i in 2 3 6 7; do SET="$SET;$i:jeeb.Troll.SwingBase=$A1;$i:jeeb.Troll.SwingWeight=$WA"; done
    for i in 0 1 2 3; do SET="$SET;$i:jeeb.Test.TrollDo=jab!$i"; done
    for i in 4 5 6 7; do SET="$SET;$i:jeeb.Test.TrollDo=block!$i"; done
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=6 -ShotEyesFilm=0_80 -ShotEyesFilmEvery=4 -benchmark -fps=120 -ShotFov=50 -ResX=960 -ResY=540"; SECS=360 ;;
  smear)
    EYES="${E}_90_450+${E}_135_450"
    SET="*:jeeb.Test.TrollDo=kind23;*:jeeb.Troll.SwingBase=$A1;*:jeeb.Troll.SwingWeight=$WA;0:jeeb.Test.TrollDo=jab!0;1:jeeb.Test.TrollDo=jab!1"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=6 -ShotEyesMove=3_40_0 -ShotEyesFilm=0_200 -benchmark -fps=120 -ShotFov=50 -ResX=1280 -ResY=720"; SECS=260 ;;
esac
NAME=trollsw_${MODE}_$TAG
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotNoHud -ShotName=$NAME $ARGS $EXTRA" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -E "JEEBHUNCH|JEEBWEIGHT|JEEBTROLLTIP|JEEBEYE|JEEBTROLLDO|JEEBTROLL swing|Error: " Saved/Logs/$NAME.log | cut -c30-400 > Saved/Logs/${NAME}_lines.txt; wc -l Saved/Logs/${NAME}_lines.txt; ls Saved/Shots | grep -c $NAME
