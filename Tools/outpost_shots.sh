#!/usr/bin/env bash
# Test pictures of the outposts (Outposts.cpp; Docs/OutpostsPlan.md): the walk-in tower from four sides, its doorway, inside, its
# balcony; a fort from outside, above and in its yard; Oak Hill's own tower with its neighbours; a tower in the snow.
#   bash Tools/outpost_shots.sh [name, default outp] [extra switches]
# One queue slot. Pictures in Saved/Shots (delete them once checked). The eyes are for the first build's sites (JEEBOUTPOST lines in the
# log): QuarrelWatch at -38551 84161, TollgateFort at -45000 70000, Oak Hill's tower at 1353 13722, FrostWatch at 49013 11468.
cd "$(dirname "$0")/.."
N=${1:-outp}; shift
E="-41051_84161_400_0_14_0+-38551_86661_400_-90_14_0+-36051_84161_400_180_14_0+-38551_81661_400_90_14_0"
E="$E+-39600_84161_170_0_2_0+-38551_84700_170_-90_10_0+-38801_84161_A3754_0_15_0+-38451_84011_A3754_135_60_0"
E="$E+-38428_83823_A4933_141_-12_0+-38678_84509_A4933_-70_-15_0"
E="$E+-42000_70000_250_180_-2_0+-43300_69000_900_150_-25_0+-45000_69370_170_90_-8_0+1353_13722_1800_0_-89_0+-39000_70000_300_180_0_0+-30000_70000_400_180_0_0"
E="$E+-1150_13722_300_0_12_0+1353_16200_300_-90_12_0+3850_13722_300_180_12_0+1353_11200_300_90_12_0+250_13722_170_0_2_0"
E="$E+46600_11468_350_0_12_0"
bash Tools/uqueue.sh run outposts >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name "shots_$N" -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$E -ShotEyesStart=12 -ShotEyesGap=3 $*" -Seconds 330
bash Tools/uqueue.sh release outposts >/dev/null
ls Saved/Shots | grep "$N" | head -40
