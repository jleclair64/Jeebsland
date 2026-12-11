#!/usr/bin/env bash
# Room light pictures (2026-12-10, agent lights; Docs/Polish/Interiors.md "Brightness and grain"): bash Tools/room_light_shots.sh NAME LISTFILE [switches]
# LISTFILE lines: name|plot|box|view|phase[@mask]|on cmds|off cmds (cmd~arg&cmd~arg; box minX,minY,maxX,maxY; plot WORLD + view X_Y_Z_yaw_pitch for outdoors)
# env: Q (queue name), MODE=solo, RX RY, GAP, STAR (star sets). Measure: powershell -ExecutionPolicy Bypass -File Tools/RoomLightMeasure.ps1 -Set NAME
# House poses come from Saved/Logs/room_pose.log (copy any game log with the "JEEBINT house ... at" lines there).
cd "$(dirname "$0")/.."; mkdir -p Saved/RoomLight
N=$1; L=$2; shift 2
PY="C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe"
OUT=$("$PY" Tools/room_light_eyes.py Saved/Logs/room_pose.log Saved/RoomLight/${N}_eyes.txt < $L)
E=$(echo "$OUT" | sed -n 1p); S=$(echo "$OUT" | sed -n 2p)${STAR:+;$STAR}
NE=$(wc -l < Saved/RoomLight/${N}_eyes.txt)
SECS=$(( 160 + NE * 5 ))
rm -f Saved/Shots/${N}_*.png
bash Tools/uqueue.sh ${MODE:-run} ${Q:-lights} >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name lights_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=${RX:-1280} -ResY=${RY:-720} -ShotNoHud -ShotName=$N -StartAtOpenHouse -OpenHouse=SP_Home1 -OpenHouseWalk -OpenHouseStay -ShotEyes=$E -ShotEyesSet=$S -ShotEyesStart=16 -ShotEyesGap=${GAP:-4} -ShotCmds=jeeb.Weather.Force~0 $*" -Seconds $SECS
bash Tools/uqueue.sh release ${Q:-lights} >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
