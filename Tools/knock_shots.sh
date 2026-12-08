#!/usr/bin/env bash
# polish lead (agent knockdown, 2026-12-07): bash Tools/knock_shots.sh NAME SECONDS "<eyes>" [switches]: one hidden run of the real map,
# pictures Saved/Shots/NAME_<n>.png, log Saved/Logs/kn_NAME.log. Never a visible window; inside the machine queue.
cd "$(dirname "$0")/.."
N=$1; SECS=$2; EYES=$3; shift 3
Q=run; [ "${KNSOLO:-}" = 1 ] && Q=solo
bash Tools/uqueue.sh $Q kn_$N >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name kn_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=${KNRES:-1280} -ResY=${KNRESY:-720} -ShotNoHud -ShotName=$N -ShotEyes=$EYES -ShotEyesStart=${KNSTART:-12} -ShotEyesGap=${KNGAP:-3} $*" -Seconds $SECS
bash Tools/uqueue.sh release kn_$N >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
grep -a -E "Error: |Fatal|Ensure condition" Saved/Logs/kn_$N.log | head -5
