#!/usr/bin/env bash
# Steele Creek's fighting ring dug in and the watchtower's door (2026-12-08, agent terrain), this copy, never a visible window.
#   bash Tools/trolltown_shots.sh pit [extra]   the ring from four sides at noon (Saved/Shots/tt_pit_<n>.png); pass -NoPitDig for the old flat pad
#   bash Tools/trolltown_shots.sh tower         the watchtower's door from 9 m, 5 m and 3 m, and from the side (Saved/Shots/tt_tower_<n>.png)
#   bash Tools/trolltown_shots.sh cost          one solo window, HIGH, 1920x1080: gate, forge yard, Great Hall, then Oak Hill's plaza (JEEBEYE lines)
# (-ShotEyes X_Y_<eye height above ground cm>_yaw_pitch_sun; the ring's middle is world -92900 -3400, its floor 433; the tower -92100 -9500)
cd "$(dirname "$0")/.."
PIT="-93900_-4300_230_42_-22_0+-91750_-3400_230_180_-20_0+-92900_-1900_230_-90_-15_0+-92900_-5000_230_90_-15_0+-93700_-3400_1300_0_-50_0+-94300_-3000_70_0_-3_0+-92500_-2000_70_-90_-3_0"
# tower: centre -92100 -9500, door faces yaw 120 (dir -0.5 0.866); eyes in front of the door at distance D from the centre, looking back (yaw -60)
TOWER="-92700_-8480_200_-60_-4_0+-92560_-8720_200_-60_-3_0+-92450_-8900_200_-60_-2_0+-91700_-8500_300_-112_-8_0+-92300_-10100_300_72_-5_0"
run() { # name seconds switches...
  N=$1; S=$2; shift 2
  bash Tools/uqueue.sh run $N >/dev/null
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 $*" -Seconds $S
  bash Tools/uqueue.sh release $N >/dev/null
  grep -E "JEEBPIT|JEEBSTEELE hash|JEEBEYE |Error: |Fatal|Ensure condition" Saved/Logs/$N.log | cut -c30-300 | head -40
}
case "${1:-pit}" in
  pit)   run ttpit 300 -ShotName=tt_pit -ShotEyes=$PIT -ShotEyesStart=20 -ShotEyesGap=6 ${2:-} ;;
  tower) run tttower 300 -ShotName=tt_tower -ShotEyes=$TOWER -ShotEyesStart=20 -ShotEyesGap=6 ${2:-} ;;
  cost)  bash Tools/uqueue.sh solo ttcost >/dev/null
         MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name ttcost -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1920 -ResY=1080 -ShotName=ttcost -ShotEyes=$2 -ShotEyesStart=20 -ShotEyesGap=9 -ShotEyesNoPics" -Seconds 420
         bash Tools/uqueue.sh release ttcost >/dev/null
         grep -E "JEEBEYE |Error: |Fatal" Saved/Logs/ttcost.log | cut -c30-300 ;;
esac
