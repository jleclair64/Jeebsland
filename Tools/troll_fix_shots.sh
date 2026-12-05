#!/usr/bin/env bash
# Troll skin + forearm close-ups (2026-12-05, agent trollfix), MoveLab, off screen. Pictures in Saved/Shots.  bash Tools/troll_fix_shots.sh <tag>
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; TAG=${1:-x}
F="0_0_130_0_-4_0.1_1024_-1"; B="0_0_130_0_-4_0.1_1024_-1"
EYES="${B}_180_330+${B}_135_330+${F}_90_200+${F}_-90_200+${F}_135_200+${F}_-135_200+${F}_90_200+${F}_-90_200+${F}_45_200+${F}_-45_200"
SET="0:jeeb.Test.TrollDo=unblock;6:jeeb.Test.TrollDo=jab"
NAME=trollfix_$TAG
bash Tools/uqueue.sh run trollfix
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotName=$NAME -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=5 -ResX=1920 -ResY=1080" -Seconds 300
bash Tools/uqueue.sh release trollfix
grep -E "Error: |Failed to compile" Saved/Logs/$NAME.log | cut -c30-260 | head; ls Saved/Shots | grep $NAME
