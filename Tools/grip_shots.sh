#!/usr/bin/env bash
# Close-ups of hands on what they hold, jeeb.Grip.Auto on (2026-12-05, agent posecheck): bash Tools/grip_shots.sh <who: knight|troll|wizard> [auto 0|1]
# knight: sword at rest (eyes 0-2), lit torch (3-5); troll: club at ease (0-2), rock wind-up (3-4); wizard: on the broom (0-2, -ShotMount).
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; WHO=$1; AUTO=${2:-1}
E="0_0_120_0_-6_0.1_1024_-1"; T="0_0_170_0_-8_0.1_1024_-1"; U="0_0_225_0_-12_0.1_1024_-1"; H="0_0_150_0_-10_0.1_1024_-1"
EYES="${E}_180_230+${E}_90_230+${E}_135_230+${E}_180_230+${E}_-90_230+${E}_-135_230"
case $WHO in
  knight) SET="*:jeeb.Grip.Auto=$AUTO;3:jeeb.Test.Light=1"; EXTRA="-ShotKind=0"; EYES="${H}_180_280+${H}_-90_280+${H}_-135_280" ; SET="*:jeeb.Grip.Auto=$AUTO;*:jeeb.Test.Light=1" ;;
  troll)  SET="*:jeeb.Grip.Auto=$AUTO;0:jeeb.Test.TrollDo=kind23;3:jeeb.Test.TrollDo=rockhold"; EXTRA="-PlayAs=Troll"; EYES="${U}_180_560+${U}_90_560+${U}_135_560+${U}_180_560+${U}_90_560" ;;
  wizard) SET="*:jeeb.Grip.Auto=$AUTO"; EXTRA="-PlayAs=Wizard -BroomShot"; EYES="${T}_180_300+${T}_90_300+${T}_-90_300" ;;
esac
NAME=grip_${WHO}_$AUTO
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen $EXTRA -LabKnight=3000 -ShotName=$NAME -ShotFov=30 -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=8 -ShotEyesGap=3 -ResX=1280 -ResY=720" -Seconds 200
bash Tools/uqueue.sh release $NAME
ls Saved/Shots | grep $NAME
