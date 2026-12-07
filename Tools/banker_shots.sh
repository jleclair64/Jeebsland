#!/usr/bin/env bash
# towns polish (agent banker): bash Tools/banker_shots.sh NAME SUN [extra switches]: the survey eyes, hidden, Saved/Shots/NAME_<n>.png
cd "$(dirname "$0")/.."
N=$1; S=$2; shift 2
EYES=$(bash Tools/banker_eyes.sh "$S")+$(bash Tools/banker_eyes2.sh "$S")
bash Tools/uqueue.sh run banker_$N >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name banker_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=12 -ShotEyesGap=3 $*" -Seconds 420
bash Tools/uqueue.sh release banker_$N >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
