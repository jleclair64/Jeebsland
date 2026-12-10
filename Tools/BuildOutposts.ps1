# The walk-in stone watchtower (2026-12-09; Docs/OutpostsPlan.md). With the editor closed on this project (inside Tools/uqueue.sh build):
#  1. (-Export, or no exported FBX yet) Unreal writes SM_TL_Watchtower, SM_TL_Fort and their solid copies out as FBX (Tools/watchtower_export.py)
#  2. Blender hollows the tower: doorway cut, inner wall, spiral stair, hatch in the balcony floor (Tools/watchtower_open.py)
#  3. Unreal imports SM_TL_WatchtowerOpen(+_Col) into /Game/TownLab/War on the tower's own material (Tools/watchtower_import.py)
# -ImportOnly skips 1-2; -NoImport stops after 2.
param([switch]$Export, [switch]$ImportOnly, [switch]$NoImport)
$proj = Split-Path $PSScriptRoot -Parent
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$work = Join-Path $proj 'Saved\KnightBuild\Outposts'
New-Item -ItemType Directory -Force $work | Out-Null
function RunUnreal($script, $log) {
    & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot $script).Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false -RenderOffScreen "-abslog=$(Join-Path $proj "Saved\Logs\$log.log")"
}
if (-not $ImportOnly) {
    if ($Export -or -not (Test-Path (Join-Path $work 'SM_TL_Watchtower_Col.fbx'))) { RunUnreal 'watchtower_export.py' 'outposts_export' | Select-String 'WTEXPORT|Traceback' | ForEach-Object { Write-Host $_.Line } }
    if (Test-Path (Join-Path $PSScriptRoot 'watchtower_open.py')) {
        & $blender -b -P (Join-Path $PSScriptRoot 'watchtower_open.py') -- $work | Select-String 'WTOPEN|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
    }
}
if ($NoImport) { exit 0 }
$out = RunUnreal 'watchtower_import.py' 'outposts_import'
$out | Select-String 'WTIMPORT|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'WTIMPORT done') { Write-Host 'Watchtower imported.'; exit 0 } else { Write-Host 'Watchtower import FAILED.'; exit 1 }
