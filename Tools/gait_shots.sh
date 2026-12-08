#!/usr/bin/env bash
# Frame sheets of the gait lab (2026-12-08, agent creatures; NpcBody.cpp -GaitLab), MoveLab, HIGH, 120 fps steps (-benchmark), the camera
# drifting sideways (so the films double as smear checks), never a visible window:
#   bash Tools/gait_shots.sh
# Eyes 0-11: lanes Goblin_scurry, Goblin_dash, GoblinKing_walk, Guard_walk, Guard_run, Townsman_walk (over four steps), each old
# (jeeb.Npc.Feet 0) then new; 32 frames each, every 2nd frame (60 a second): Saved/Shots/gaitshots_<eye>_<NNN>.png.
# Eyes 12-19: standing astride an 18 cm step's edge, front view: townsman, troll guard, Grubnik, the knight; each old then new.
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
NAME=gaitshots
OX=-1800; OY=-1800; GAP=450
lane() {   # lane index, lane length, eye distance, eye height
	local Y=$((OY + GAP * $1)); local X=$((OX + $2 / 2))
	echo "${X}_$((Y - $3))_$4_90_-4_0.1_0_-1"
}
SX=-1700; SY=1200
stand() { echo "$(($SX + $1))_${SY}_$2_180_-12_0.1_0_-1"; }   # offset along X from the stand spot, height
L0=$(lane 0 504 450 70); L1=$(lane 1 1000 750 80); L2=$(lane 2 396 520 110); L3=$(lane 3 300 560 160); L4=$(lane 4 672 650 160); L5=$(lane 5 900 520 120)
S0=$(stand 250 110); S1=$(stand 850 170); S2=$(stand 1260 120); S3=$(stand 1860 115)
EYES="$L0+$L0+$L1+$L1+$L2+$L2+$L3+$L3+$L4+$L4+$L5+$L5+$S0+$S0+$S1+$S1+$S2+$S2+$S3+$S3"
SET="*:jeeb.Npc.Feet=15"; for i in 0 2 4 6 8 10 12 14 16; do SET="$SET;$i:jeeb.Npc.Feet=0"; done
SET="$SET;18:jeeb.Knight.FootIK=0;19:jeeb.Knight.FootIK=1"
rm -f Saved/Shots/${NAME}_*.png
bash Tools/uqueue.sh run motion
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name motion_$NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -LabKnight=3000 -GaitLab=${OX}_${OY} -GaitLabGap=$GAP -GaitLabShort -GaitLabFree -GaitLabOnly=Goblin_scurry,Goblin_dash,GoblinKing_walk,Guard_walk,Guard_run,Townsman_walk -GaitLabStairs=Townsman_walk -GaitLabStand -GaitLabStandAt=${SX}_${SY} -ShotName=$NAME -ShotFov=55 -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=8 -ShotEyesGap=3.5 -ShotEyesMove=0_40_0 -ShotEyesFilm=1.6_32 -ShotEyesFilmEvery=2 -benchmark -fps=120 -ResX=960 -ResY=540 $*" -Seconds 900
bash Tools/uqueue.sh release motion
grep -E "JEEBGAITLAB|JEEBFOOTIK|JEEBEYE |Error: " Saved/Logs/motion_$NAME.log | cut -c30-260 | head -40
ls Saved/Shots | grep -c "^${NAME}_"
