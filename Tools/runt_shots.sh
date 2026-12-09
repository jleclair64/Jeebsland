#!/usr/bin/env bash
# The troll runt's two walks side by side (2026-12-09, agent creatures; jeeb.Runt.Walk 0 crouch / 1 upright), MoveLab gait lab lanes,
# HIGH, 120 fps steps (-benchmark), the camera drifting sideways (a smear check too), never a visible window:
#   bash Tools/runt_shots.sh
# Eyes 0-1: lane TrollRunt_walk (the crouch walk), then TrollRunt_upright (Walking_Woman on his rig), 32 frames each, every 2nd frame
# (60 a second): Saved/Shots/runtshots_<eye>_<NNN>.png. Slide numbers: bash Tools/gait_lab.sh 40 -GaitLabOnly=TrollRunt_walk,TrollRunt_upright
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
NAME=runtshots
OX=-1800; OY=-1950; GAP=780
lane() {   # lane index, lane length, eye distance, eye height
	local Y=$((OY + GAP * $1)); local X=$((OX + $2 / 2))
	echo "${X}_$((Y - $3))_$4_90_-4_0.1_0_-1"
}
L0=$(lane 0 396 330 70); L1=$(lane 1 396 330 70)
EYES="$L0+$L1"
rm -f Saved/Shots/${NAME}_*.png
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name motion_$NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -LabKnight=3000 -GaitLab=${OX}_${OY} -GaitLabGap=$GAP -GaitLabShort -GaitLabFree -GaitLabOnly=TrollRunt_walk,TrollRunt_upright -ShotName=$NAME -ShotFov=60 -ShotEyes=$EYES -ShotEyesSet=*:jeeb.Npc.Feet=15 -ShotEyesStart=8 -ShotEyesGap=3.5 -ShotEyesMove=0_40_0 -ShotEyesFilm=1.6_32 -ShotEyesFilmEvery=2 -benchmark -fps=120 -ResX=960 -ResY=540 $*" -Seconds 400
bash Tools/uqueue.sh release $NAME
grep -E "JEEBGAITLAB|JEEBGAITCLIP|JEEBEYE |Error: " Saved/Logs/motion_$NAME.log | cut -c30-260 | head -30
ls Saved/Shots | grep -c "^${NAME}_"
