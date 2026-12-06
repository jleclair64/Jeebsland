#!/usr/bin/env bash
# Troll movement pictures (2026-12-05, agent trollmoves): MoveLab, off screen, Saved/Shots. bash Tools/troll_moves_shots.sh stills|moves|smear [tag] [extra args]
#   stills: club at ease from the front, both sides and behind; the sack and rock held (rockhold) from the front and both sides
#   moves:  frame sheets' frames (10 a second): run, sprint, rock throw (side, front), club swings (front, side), run from the front
#   smear:  120 fps films with a sliding, turning camera: run, swing, throw
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"; MODE=${1:-stills}; TAG=${2:-a}; shift 2 2>/dev/null; EXTRA="$*"
E="0_0_160_0_-4_0.1_1024_-1"
case "$MODE" in
  stills)
    EYES="${E}_180_550+${E}_90_550+${E}_-90_550+${E}_0_550+${E}_135_550+${E}_180_450+${E}_90_450+${E}_-90_450"
    SET="*:jeeb.Test.TrollDo=kind23;5:jeeb.Test.TrollDo=rockhold"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=3 -ShotFov=50 -ResX=1280 -ResY=720"; SECS=200 ;;
  moves)
    EYES="${E}_90_600+${E}_90_700+${E}_90_400+${E}_180_400+${E}_180_450+${E}_90_450+${E}_180_600"
    SET="*:jeeb.Test.TrollDo=kind23;0:jeeb.Test.TrollDo=run3;1:jeeb.Test.TrollDo=sprint3;2:jeeb.Test.TrollDo=rockthrow100;3:jeeb.Test.TrollDo=rockthrow100!2;4:jeeb.Test.TrollDo=jab;5:jeeb.Test.TrollDo=jab!2;6:jeeb.Test.TrollDo=run3!2"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=5 -ShotEyesFilm=0.2_30 -ShotEyesFilmEvery=12 -benchmark -fps=120 -ShotFov=50 -ResX=960 -ResY=540"; SECS=320 ;;
  smear)
    EYES="${E}_90_600+${E}_180_450+${E}_90_400"
    SET="*:jeeb.Test.TrollDo=kind23;0:jeeb.Test.TrollDo=run4;1:jeeb.Test.TrollDo=jab;2:jeeb.Test.TrollDo=rockthrow100"
    ARGS="-ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=10 -ShotEyesGap=6 -ShotEyesMove=3_40_0 -ShotEyesFilm=0.3_150 -benchmark -fps=120 -ShotFov=50 -ResX=1280 -ResY=720"; SECS=300 ;;
esac
NAME=trollmv_${MODE}_$TAG
bash Tools/uqueue.sh run $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/MoveLab -game -JeebShot -RenderOffScreen -PlayAs=Troll -LabKnight=3000 -ShotNoHud -ShotName=$NAME $ARGS $EXTRA" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -E "JEEBTROLL (throw|rig|mesh)|Error: |JEEBTROLLDO" Saved/Logs/$NAME.log | cut -c30-260 | head -20; ls Saved/Shots | grep -c $NAME
