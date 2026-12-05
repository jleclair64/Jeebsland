#!/usr/bin/env bash
# Quick troll fist try (2026-12-05, agent trollfix): club at ease, front and right side, one -TrollFist value.  bash Tools/troll_fist_try.sh <tag> X_Y_Z [extra]
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; TAG=$1; FIST=$2; shift 2; EXTRA="$*"
E="0_0_150_0_-4_0.1_1024_-1"
EYES="${E}_180_260+${E}_90_260+${E}_135_260"; SET="0:jeeb.Test.TrollDo=kind23"
NAME=trollfist_$TAG
bash Tools/uqueue.sh run trollfist$TAG
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotName=$NAME -ShotFov=40 -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=8 -ShotEyesGap=3 -TrollClubFist=$FIST $EXTRA -ResX=960 -ResY=540" -Seconds 150
bash Tools/uqueue.sh release trollfist$TAG
