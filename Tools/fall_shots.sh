#!/usr/bin/env bash
# Waterfall set piece pictures (2026-12-08, agent lights/waterfall; Docs/Polish/Nature.md item 9): hidden test pictures in one run.
#   bash Tools/fall_shots.sh NAME EYES [extra switches]   -> Saved/Shots/NAME_<n>.png, log Saved/Logs/fall_NAME.log
# EYES: survey | <X_Y_Z_yaw_pitch_sun+...> (Z above the ground; sun 0 noon, 0.26 low). FALL_SECS: time limit (480).
cd "$(dirname "$0")/.."
N=$1; SET=$2; shift 2
case "$SET" in
survey) EYES="82900_44950_200_180_35_0+84400_44700_300_175_18_0+88300_44200_700_175_8_0+84500_44800_3500_180_-40_0+82200_44974_6000_180_-89_0+82300_48500_800_-90_5_0+82300_41500_800_90_5_0+95000_44000_2500_175_-3_0" ;;
*)      EYES="$SET" ;;
esac
bash Tools/uqueue.sh run lights >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name fall_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=14 -ShotEyesGap=4 $*" -Seconds ${FALL_SECS:-480}
bash Tools/uqueue.sh release lights >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
