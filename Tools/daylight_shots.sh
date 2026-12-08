#!/usr/bin/env bash
# Daylight colour pass (2026-12-08, agent light; Docs/Polish/Light.md): the look board's 11 views at five times of day, and/or probe
# eyes (one thing changed at a time), in one hidden run. Pictures -> Saved/Shots/<NAME>_<n>.png; the eye list ->
# Saved/Light/<NAME>_eyes.txt (index|view|phase|probe), which Tools/LightMeasure.ps1 -Set NAME reads.
#   bash Tools/daylight_shots.sh NAME board [-- extra switches]          11 views x phases 0 0.26 0.33 0.38 0.5 (noon, 15, 5, -1, -7.6 degrees)
#   bash Tools/daylight_shots.sh NAME probe                                the built-in probes (the meadow at 0.26 and at 0, see PROBES)
#   bash Tools/daylight_shots.sh NAME both                                 board then probes
#   bash Tools/daylight_shots.sh NAME FILE                                 probes from a file, one per line:
#        name|view|phase|cmd~arg&cmd~arg|cmd~arg&cmd~arg                   (set as the eye starts | put back on the next eye; view = a VIEWS name)
#      every view a file uses gets a plain noon eye first (the measure takes its plant and sky masks from it)
# Extra Unreal switches after the mode, e.g. -DPCVars=jeeb.Light.SunTemp=0 for a whole run. Clouds held at cover 1, no mountain storm.
cd "$(dirname "$0")/.."
N=$1; MODE=${2:-both}; shift; [ $# -gt 0 ] && shift
VIEWS=(
 "Meadow river valley|-3000_8000_170_90_-4"
 "Meadow to forest edge|-3000_5000_170_180_-3"
 "Oak Hill plaza|-3550_17490_170_90_8"
 "Oak Hill street|-2600_18000_170_60_-2"
 "River and bank|-2000_10600_250_90_-5"
 "Building close-up|-2500_17000_170_28_3"
 "Knight third person|-3000_8000_190_90_-6"
 "Far hills|800_22200_1800_0_-4"
 "Sky and clouds|-3000_8000_170_90_28"
 "Water close|-2000_11300_170_90_-22"
 "Oak Hill from the air|-3550_15500_3000_90_-32"
)
PHASES=(${PHASES:-0 0.26 0.33 0.38 0.5})
EYES=(); MAN=(); SETS="*:jeeb.Cloud.Cover=1"
add() { EYES+=("$1"); MAN+=("${#MAN[@]}|$2|$3|$4"); }
eyeof() { for v in "${VIEWS[@]}"; do [ "${v%%|*}" = "$1" ] && { mk=0; [ "$1" = "Knight third person" ] && mk=1024; echo "${v#*|}_${2}_${mk}"; return; }; done; }
sets() { local i=$1 cmds=$2 c; IFS='&' read -ra CS <<< "$cmds"; for c in "${CS[@]}"; do [ -n "$c" ] && SETS="$SETS;$i:exec=$c"; done; }
if [ "$MODE" = board ] || [ "$MODE" = both ]; then
 for ph in "${PHASES[@]}"; do for v in "${VIEWS[@]}"; do add "$(eyeof "${v%%|*}" $ph)" "${v%%|*}" "$ph" base; done; done
fi
PLIST=()
if [ "$MODE" = probe ] || [ "$MODE" = both ]; then
 for ph in 0.26 0; do PLIST+=(
  "control|Meadow river valley|$ph||"
  "sun only|Meadow river valley|$ph|ShowFlag.SkyLighting~0|ShowFlag.SkyLighting~1"
  "sky only|Meadow river valley|$ph|ShowFlag.DirectionalLights~0|ShowFlag.DirectionalLights~1"
  "no low lift|Meadow river valley|$ph|jeeb.Look.LowLift~0|jeeb.Look.LowLift~1.563"
  "no warm grade|Meadow river valley|$ph|jeeb.Look.Warm~0|jeeb.Look.Warm~0.0941"
  "old look|Meadow river valley|$ph|jeeb.Look~0|jeeb.Look~1"
  "GreenDry 0|Meadow river valley|$ph|jeeb.Grass.GreenDry~0|jeeb.Grass.GreenDry~1"
  "no haze colour|Meadow river valley|$ph|jeeb.Look.HazeBlue~0|jeeb.Look.HazeBlue~0.85"
  "no fog|Meadow river valley|$ph|ShowFlag.Fog~0|ShowFlag.Fog~1"
  "no LowShade LowFill|Meadow river valley|$ph|jeeb.Look.LowShade~0&jeeb.Look.LowFill~0|jeeb.Look.LowShade~1&jeeb.Look.LowFill~1"
  "aerial 1|Meadow river valley|$ph|jeeb.Look.Aerial~1|jeeb.Look.Aerial~24"
  "Palette sat +0.5|Meadow river valley|$ph|jeeb.Palette.Saturation~0.5|jeeb.Palette.Saturation~0"
 ); done
elif [ -f "$MODE" ]; then
 mapfile -t PLIST < <(grep -v '^\s*#' "$MODE" | grep -v '^\s*$' | tr -d '\r')
 if [ -z "$NOBASE" ]; then
  for v in $(printf '%s\n' "${PLIST[@]}" | cut -d'|' -f2 | sort -u | tr ' ' '#'); do v=${v//#/ }; add "$(eyeof "$v" 0)" "$v" 0 base; done
 fi
fi
for p in "${PLIST[@]}"; do
 IFS='|' read -r nm view ph on off <<< "$p"; i=${#EYES[@]}
 add "$(eyeof "$view" $ph)" "$view" "$ph" "$nm"
 sets $i "$on"; sets $((i+1)) "$off"
done
SETS=${SETS#;}
printf '%s\n' "${MAN[@]}" > Saved/Light/${N}_eyes.txt
E=$(IFS=+; echo "${EYES[*]}")
echo "eyes: ${#EYES[@]}"
SECS=$(( 150 + ${#EYES[@]} * 5 ))
rm -f Saved/Shots/${N}_*.png
bash Tools/uqueue.sh run daylight >/dev/null
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name daylight_$N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotNoHud -ShotName=$N -ShotEyes=$E -ShotEyesSet=$SETS -ShotEyesStart=14 -ShotEyesGap=4 -ShotCmds=jeeb.Weather.Force~0 $*" -Seconds $SECS
bash Tools/uqueue.sh release daylight >/dev/null
ls Saved/Shots/${N}_*.png 2>/dev/null | wc -l
