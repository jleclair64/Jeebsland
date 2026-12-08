#!/usr/bin/env bash
# The forest floor's ferns (2026-12-07, ForestFloor.cpp), test runs in this project copy, never a visible window:
#   bash Tools/floor_lab.sh stills|close|film|cost [extra switches]
# Eyes on fern beds from "JEEBFLOOR spot" log lines (any -JeebShot run). stills: near (6 m), mid (25 m) and a low sun, ferns on;
# close: 1-1.5 m from ferns, several sides (shattering check); film: HIGH 120 fps, camera sliding and turning past a bed (smear
# check: the fronds sway in the wind); cost: frame timing on four bed views with the ferns on, then the same four off
# (-ShotEyesSet: jeeb.Floor.Density 0 from eye 4); run it inside one `uqueue.sh solo` window.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
MODE=${1:-stills}; shift
NEAR="-5209_36238_170_0_-12_0+3023_-6292_170_0_-12_0+-89069_44987_170_0_-12_0+47296_9032_170_0_-12_0"
case "$MODE" in
  stills) NAME=floorstills; ARGS="-ShotEyes=$NEAR+-7109_36238_300_0_-7_0+-90969_44987_300_0_-7_0+-5209_36238_170_0_-12_0.26+-4609_33238_400_0_-6_0 -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720 -ShotNoHud"; SECS=420 ;;
  close)  NAME=floorclose; ARGS="-ShotEyes=-4759_36238_90_0_-25_0+-4609_36088_90_90_-25_0+-4459_36238_90_180_-25_0+-4609_36388_90_-90_-25_0+-4759_36238_90_0_-25_0.26 -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720 -ShotNoHud"; SECS=360 ;;
  film)   NAME=floorfilm; ARGS="-ShotEyes=-5209_36238_150_0_-10_0 -ShotEyesStart=14 -ShotEyesGap=12 -ShotEyesMove=15_150_0 -ShotEyesFilm=2.2_120 -ShotEyesNoPics -benchmark -fps=120 -ResX=1280 -ResY=720 -ShotNoHud"; SECS=300 ;;
  cost)   NAME=floorcost; ARGS="-ShotEyes=$NEAR+$NEAR -ShotEyesSet=4:jeeb.Floor.Density=0 -ShotEyesStart=14 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1280 -ResY=720"; SECS=360 ;;
esac
rm -f Saved/Shots/${NAME}_*.png
[ "$MODE" = cost ] || bash Tools/uqueue.sh run $NAME >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=$NAME -ExecCmds=\"jeeb.Weather.Force 0\" $ARGS $*" -Seconds $SECS
[ "$MODE" = cost ] || bash Tools/uqueue.sh release $NAME >/dev/null
grep -E "JEEBEYE |JEEBFLOOR ferns|Error: " Saved/Logs/$NAME.log | cut -c30-300 | head -20
ls Saved/Shots | grep "^${NAME}_" | wc -l
