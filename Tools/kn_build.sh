#!/usr/bin/env bash
# polish lead (agent knockdown, 2026-12-07): one editor build of this copy inside the queue; with "props NAME,NAME" it then imports those world
# props (Tools/worldprop_import.py; the Blender step already run) in the same slot. Never a visible window.
cd "$(dirname "$0")/.."
P="$(cygpath -w "$(pwd)")"
bash Tools/uqueue.sh build kn_build >/dev/null
powershell -NoProfile -Command "& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' JeebslandEditor Win64 Development '$P\Jeebsland.uproject' -waitmutex" 2>&1 | grep -E "error|Result:" | tail -8
if [ "${1:-}" = props ]; then
  export JEEB_WORLDPROPS="$2"
  MSYS_NO_PATHCONV=1 timeout 1200 "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$P\\Jeebsland.uproject" -run=pythonscript "-script=$P\\Tools\\worldprop_import.py" -unattended -nosplash -Multiprocess -LiveCoding=false -stdout -FullStdOutLogOutput "-abslog=$P\\Saved\\Logs\\kn_props.log" 2>&1 | grep -E "WPROPDIAG|Traceback|Failed to compile|Error" | head -20
fi
bash Tools/uqueue.sh release kn_build >/dev/null
