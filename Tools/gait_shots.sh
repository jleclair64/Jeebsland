#!/usr/bin/env bash
# Frame sheets of the gait lab (2026-12-08, agent creatures; NpcBody.cpp -GaitLab), MoveLab, HIGH, 120 fps steps (-benchmark), the camera
# drifting sideways (so the films double as smear checks), never a visible window:
#   bash Tools/gait_shots.sh
# Eyes 0-11: lanes Goblin_scurry, Goblin_dash, GoblinKing_walk, Guard_walk, Guard_run, Townsman_walk (over four steps), each old
# (jeeb.Npc.Feet 0) then new; 32 frames each, every 2nd frame (60 a second): Saved/Shots/gaitshots_<eye>_<NNN>.png.
# Lanes are 7.8 m apart and every camera stands between two lanes, under 5.2 m from its own (a nearer lane's walkers pass behind it).
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
NAME=gaitshots
OX=-1800; OY=-1950; GAP=780
lane() {   # lane index, lane length, eye distance, eye height
	local Y=$((OY + GAP * $1)); local X=$((OX + $2 / 2))
	echo "${X}_$((Y - $3))_$4_90_-4_0.1_0_-1"
}
L0=$(lane 0 504 450 70); L1=$(lane 1 1000 520 80); L2=$(lane 2 396 480 110); L3=$(lane 3 300 500 160); L4=$(lane 4 672 520 160); L5=$(lane 5 900 450 120)
EYES="$L0+$L0+$L1+$L1+$L2+$L2+$L3+$L3+$L4+$L4+$L5+$L5"
SET="*:jeeb.Npc.Feet=15"; for i in 0 2 4 6 8 10; do SET="$SET;$i:jeeb.Npc.Feet=0"; done
rm -f Saved/Shots/${NAME}_*.png
bash Tools/uqueue.sh run motion
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name motion_$NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -LabKnight=3000 -GaitLab=${OX}_${OY} -GaitLabGap=$GAP -GaitLabShort -GaitLabFree -GaitLabOnly=Goblin_scurry,Goblin_dash,GoblinKing_walk,Guard_walk,Guard_run,Townsman_walk -GaitLabStairs=Townsman_walk -ShotName=$NAME -ShotFov=70 -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=8 -ShotEyesGap=3.5 -ShotEyesMove=0_40_0 -ShotEyesFilm=1.6_32 -ShotEyesFilmEvery=2 -benchmark -fps=120 -ResX=960 -ResY=540 $*" -Seconds 600
bash Tools/uqueue.sh release motion
grep -E "JEEBGAITLAB|JEEBEYE |Error: " Saved/Logs/motion_$NAME.log | cut -c30-260 | head -30
ls Saved/Shots | grep -c "^${NAME}_"
