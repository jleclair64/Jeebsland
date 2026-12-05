#!/usr/bin/env bash
# Troll grip close-ups (2026-12-05, agent trollfix): each troll club (Club 23, Spiked 25, Goblin 26) at ease (shoulder carry) from three
# sides, then a swing filmed (frames every 15th), plus his left hand. MoveLab, off screen. Pictures in Saved/Shots.
#   bash Tools/troll_grip_shots.sh <tag> [extra args, e.g. -TrollFist=X_Y_Z]
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; TAG=${1:-x}; shift; EXTRA="$*"
Z=${GRIP_Z:-150}; D=${GRIP_D:-260}
E="0_0_${Z}_0_-4_0.1_1024_-1"
EYES=""; SET=""; i=0
for K in 23 25 26; do
  for T in 90 150 30 120; do EYES="${EYES}+${E}_${T}_${D}"; done
  SET="${SET};$i:jeeb.Test.TrollDo=kind$K;$((i+3)):jeeb.Test.TrollDo=jab!$K"; i=$((i+4))
done
EYES="${EYES}+${E}_-90_${D}+${E}_-150_${D}"; EYES=${EYES#+}; SET=${SET#;}
NAME=trollgrip_$TAG
bash Tools/uqueue.sh run trollfix
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotName=$NAME -ShotFov=40 -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=5 -ShotEyesFilm=0.6_60 -ShotEyesFilmEvery=15 $EXTRA -ResX=1280 -ResY=720" -Seconds 300
bash Tools/uqueue.sh release trollfix
grep -E "JEEBTROLL|Error: |Failed to compile" Saved/Logs/$NAME.log | cut -c30-200 | head
ls Saved/Shots | grep -c $NAME
