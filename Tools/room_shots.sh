#!/usr/bin/env bash
# Inside pictures of step-through rooms (this project copy, never a visible window): bash Tools/room_shots.sh <PlotId> <room csv> [<PlotId> <room csv> ...]
# Each pair gets one run: he walks in through the portal and stays (-OpenHouseStay), then -ShotEyes (Tools/room_eyes.py) takes overviews and
# close-ups of the kit: Saved/Shots/room_<id>_<n>.png, JEEBINT/JEEBLIFE lines in Saved/Logs/room_<id>.log. House poses come from Saved/Logs/room_pose.log
# (any earlier run's log with the "JEEBINT house" lines).
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
PY="C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe"
while [ $# -ge 2 ]; do
  ID=$1; CSV=$2; shift 2
  POSE=$(grep -a "JEEBINT house $ID at" Saved/Logs/room_pose.log | head -1 | sed -E 's/.*house [A-Za-z0-9_]+ at (-?[0-9.]+) (-?[0-9.]+) (-?[0-9.]+) yaw (-?[0-9.]+):.*/\1 \2 \3 \4/')
  EYES=$("$PY" Tools/room_eyes.py $CSV $POSE)
  bash Tools/uqueue.sh run rooms
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name room_$ID -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotName=room_$ID -StartAtOpenHouse -OpenHouse=$ID -OpenHouseWalk -OpenHouseStay -ShotEyes=$EYES -ShotEyesStart=11 -ShotEyesGap=3" -Seconds 240
  bash Tools/uqueue.sh release rooms
done
