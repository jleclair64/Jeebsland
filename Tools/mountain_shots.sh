#!/usr/bin/env bash
# Silver Point mountain pictures (agent terrain, 2026-12-08): bash Tools/mountain_shots.sh NAME "EYES" [extra switches]
#   EYES: X_Y_Zabove_yaw_pitch_sun joined by +  -> Saved/Shots/NAME_<n>.png, log Saved/Logs/mountain_shots_NAME.log
cd "$(dirname "$0")/.."
N=$1; EYES=$2; shift; shift
bash Tools/uqueue.sh run mountain >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name mountain_shots_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=16 -ShotEyesGap=4 -ShotCmds=jeeb.Weather.Force~0;jeeb.Silver.Weather~0 $*" -Seconds 480
bash Tools/uqueue.sh release mountain >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
