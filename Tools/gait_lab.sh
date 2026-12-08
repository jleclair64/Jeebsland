#!/usr/bin/env bash
# The gait lab (2026-12-08, agent creatures; NpcBody.cpp -GaitLab): every creature's every gait on its own lane of MoveLab's floor at its
# game speed, foot slide measured the old way (jeeb.Npc.Feet 0, labels "/old") then the new (JeebFeet), never a visible window.
#   bash Tools/gait_lab.sh [phase seconds, 30] [more args, e.g. -GaitLabOnly=Goblin_dash,Guard_run]
# (The camera looks straight down from 34 m with the feet range at 100 m, so every lane end is in view and the feet show fully.)
# Prints each clip's measured planted-foot speed (JEEBGAITCLIP) and the last running median of every lane (JEEBSLIPSUM), old and new.
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
PH=${1:-30}; shift
NAME=motion_gaitlab
bash Tools/uqueue.sh run motion
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -LabKnight=3000 -GaitLab=-1950_-1950 -GaitLabGap=230 -GaitLabLen=2900 -GaitLabPhase=$PH -ShotName=$NAME -ShotEyes=-500_-900_3400_0_-89 -ExecCmds=\"jeeb.Npc.FeetRange 100\" -ShotEyesStart=2 -ShotEyesGap=600 -ShotEyesNoPics -ResX=960 -ResY=540 $*" -Seconds $((2 * PH + 170))
bash Tools/uqueue.sh release motion
L=Saved/Logs/$NAME.log
grep -o "JEEBGAITCLIP .*" $L | sort -u
grep -oE "JEEBGAITLAB (lane|done).*" $L | head -20
grep -o "JEEBSLIPSUM .*" $L | awk '{ last[$2] = $0 } END { for (k in last) print last[k] }' | sort
