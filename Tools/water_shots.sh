#!/usr/bin/env bash
# Water, waterfall and birds pass (2026-12-08, agent water; Docs/Polish/Nature.md): hidden test pictures in one run.
#   bash Tools/water_shots.sh NAME EYES [extra switches]   -> Saved/Shots/NAME_<n>.png, log Saved/Logs/water_NAME.log
# EYES: fall | birds | water | <X_Y_Z_yaw_pitch_sun+...> (Z above the ground; sun 0 noon, 0.26 low).
cd "$(dirname "$0")/.."
N=$1; SET=$2; shift 2
case "$SET" in
fall)  EYES="85000_44600_250_173_12_0+88500_44000_900_172_8_0+82000_40000_1500_95_-8_0+77500_45500_400_0_-28_0+83200_44700_150_172_25_0+85000_44600_250_173_12_0.26" ;;
water) EYES="-24000_69627_400_180_-30_0+-2000_11300_170_90_-22_0+-2000_10600_250_90_-5_0+-2000_10600_250_90_-5_0.26" ;;
*)     EYES="$SET" ;;
esac
bash Tools/uqueue.sh run water >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name water_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=14 -ShotEyesGap=4 $*" -Seconds ${WATER_SECS:-480}
bash Tools/uqueue.sh release water >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
