# Runs Tools/roof_snow_material.py in a windowless editor of this project (this project's editor closed): the roof snow overlay
# M_TL_Building gains its Snow parameter (snow on the roofs that stand in the snow).
$proj = Split-Path $PSScriptRoot -Parent
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$log = & $exe (Join-Path $proj 'Jeebsland.uproject') -run=pythonscript "-script=$((Join-Path $PSScriptRoot 'roof_snow_material.py').Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false "-abslog=$(Join-Path $proj 'Saved\Logs\roof_snow_material.log')"
$log | Select-String -Pattern 'ROOFSNOW|Traceback|Failed to compile Material|Error:' | ForEach-Object { Write-Host $_.Line }
if ($log -match 'ROOFSNOW done') { Write-Host 'Roof snow material done.'; exit 0 } else { Write-Host 'Roof snow material FAILED.'; exit 1 }
