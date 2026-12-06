#!/usr/bin/env bash
# One solo window inside a step-through room (frame time + a picture each): bash Tools/room_cost.sh <PlotId> <room csv>; JEEBEYE lines in Saved/Logs/roomcost.log
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
PY="C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe"
ID=$1; CSV=$2
POSE=$(grep -a "JEEBINT house $ID at" Saved/Logs/room_pose.log | head -1 | sed -E 's/.*house [A-Za-z0-9_]+ at (-?[0-9.]+) (-?[0-9.]+) (-?[0-9.]+) yaw (-?[0-9.]+):.*/\1 \2 \3 \4/')
EYES=$("$PY" Tools/room_eyes.py $CSV $POSE | cut -d+ -f1-4)
bash Tools/uqueue.sh solo roomcost
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name roomcost -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1920 -ResY=1080 -ShotName=roomcost -StartAtOpenHouse -OpenHouse=$ID -OpenHouseWalk -OpenHouseStay -ShotEyes=$EYES -ShotEyesStart=11 -ShotEyesGap=9" -Seconds 200
bash Tools/uqueue.sh release roomcost
