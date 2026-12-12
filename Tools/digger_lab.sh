#!/usr/bin/env bash
# Test pictures and frame cost of the Grabber diggers (Diggers.cpp) in the Delve's Goblin Warren, this project copy, never a visible window:
#   bash Tools/digger_lab.sh stills   the gang digging, then awake (shouting, throwing, running) from three eyes: Saved/Shots/diggerstills_N.png
#   bash Tools/digger_lab.sh film     HIGH at 120 fps, 300 frames, camera turning: -DiggerLab has digger 0 running laps across the middle and
#                                     digger 1 throwing a rock every ~2 s across it (smear check): Saved/Shots/diggerfilm_0_NNN.png
#   bash Tools/digger_lab.sh cost     one solo window, HIGH 1920x1080: the warren with the whole gang awake (the hidden player stands under
#                                     the eye, so they shout and throw at him), then the same eyes with -NoDiggers. JEEBEYE frame/gpu lines.
# The warren's middle and floor come from the server log's "JEEBDIGGER band:" line (WX WY WZ below; override with env vars).
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
MODE=${1:-stills}; shift
WX=${WX:--84987}; WY=${WY:-5554}; WZ=${WZ:--3820}
e() { echo "$(($WX + $1))_$(($WY + $2))_A$(($WZ + $3))_$4_$5_0"; }   # an eye: offsets from the warren's middle, height over its floor, yaw, pitch
run() {   # NAME SECONDS QUEUE ARGS...
  local N=$1 S=$2 Q=$3; shift 3
  rm -f Saved/Shots/${N}_*.png
  [ "$Q" = none ] || bash Tools/uqueue.sh $Q $N >/dev/null
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen $*" -Seconds $S
  [ "$Q" = none ] || bash Tools/uqueue.sh release $N >/dev/null
  grep -aE "JEEBEYE |JEEBDIGGER (band|grid|lab|[0-9]+ throws|lab runner)|Error: |Fatal|Ensure condition" Saved/Logs/$N.log | cut -c30-300 | head -${LINES_MAX:-24}
}
case "$MODE" in
  stills)
    EYES="$(e -1100 0 220 0 -8)+$(e 0 -1000 260 90 -10)+$(e 900 600 300 -150 -14)"
    run diggerstills 260 run "-ShotName=diggerstills -ShotEyes=$EYES+$EYES -ShotEyesStart=30 -ShotEyesGap=4 -ResX=1280 -ResY=720 -ShotNoHud $*" ;;
  film)
    EYES="$(e -1500 -250 260 5 -12)"
    run diggerfilm 300 run "-DiggerLab -ShotName=diggerfilm -ShotEyes=$EYES -ShotEyesStart=30 -ShotEyesGap=12 -ShotEyesMove=10_60_0 -ShotEyesFilm=3_300 -ShotEyesNoPics -ShotEyesSet=0:jeeb.Test.Light=1 -benchmark -fps=120 -ResX=1280 -ResY=720 -ShotNoHud $*" ;;
  cost)
    EYES="$(e -1100 0 200 0 -6)+$(e 900 600 220 -150 -8)"
    bash Tools/uqueue.sh solo diggercost >/dev/null
    echo "== the gang awake"; run diggercost 260 none "-ShotName=diggercost -ShotEyes=$EYES -ShotEyesStart=30 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080 $*"
    echo "== no diggers"; run diggercost0 260 none "-NoDiggers -ShotName=diggercost0 -ShotEyes=$EYES -ShotEyesStart=30 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080 $*"
    bash Tools/uqueue.sh release diggercost >/dev/null ;;
esac
ls Saved/Shots 2>/dev/null | grep -c digger
