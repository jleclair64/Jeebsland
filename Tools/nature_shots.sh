#!/usr/bin/env bash
# Nature pass (2026-12-07, agent lights; Docs/Polish/Nature.md): the open-world survey eyes in one hidden run.
#   bash Tools/nature_shots.sh NAME [SET] [extra switches]   -> Saved/Shots/NAME_<n>.png, log Saved/Logs/nature_NAME.log
# SET: survey (default) | water | spire | aerial | film. Eyes are X_Y_Z_yaw_pitch_sun (Z above the ground; sun 0 noon, 0.26 low).
cd "$(dirname "$0")/.."
N=$1; SET=${2:-survey}; shift; [ $# -gt 0 ] && shift
case "$SET" in
survey) EYES="20000_24000_170_36_-6_0+-9000_50000_170_90_-6_0+-3000_8000_170_90_-4_0+-2000_10600_250_90_-5_0+800_22200_1800_0_-4_0+75000_80000_2000_186_-22_0+20000_30000_20000_0_-30_0+20000_24000_170_36_-6_0.26+-3000_8000_170_90_-4_0.26+-2000_11300_170_90_-22_0" ;;
water)  EYES="-2000_11300_170_90_-22_0+-2000_10600_250_90_-5_0+-2000_11300_170_90_-22_0.26+-2000_10600_250_90_-5_0.26" ;;
spire)  EYES="75000_80000_2000_186_-22_0+75000_80000_2000_200_-30_0+74000_79000_1200_200_-20_0" ;;
aerial) EYES="20000_30000_20000_0_-30_0+20000_30000_10000_0_-25_0+60000_70000_15000_200_-20_0" ;;
*)      EYES="$SET" ;;
esac
bash Tools/uqueue.sh run nature_$N >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name nature_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=14 -ShotEyesGap=4 $*" -Seconds 480
bash Tools/uqueue.sh release nature_$N >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
