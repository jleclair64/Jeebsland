# Runs Tools/glare_material.py and Tools/moonshade_material.py in a windowless editor of this project (this project's editor closed):
# /Game/Effects/M_SunGlare (the sun's glare, ADayNight::TickGlare) and /Game/Effects/M_MoonShade (the moon's light function, ADayNight::BakeMoonShade).
$proj = Split-Path $PSScriptRoot -Parent
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$log = & $exe (Join-Path $proj 'Jeebsland.uproject') -run=pythonscript "-script=$((Join-Path $PSScriptRoot 'glare_material.py').Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false "-abslog=$(Join-Path $proj 'Saved\Logs\light_materials.log')"
$log += & $exe (Join-Path $proj 'Jeebsland.uproject') -run=pythonscript "-script=$((Join-Path $PSScriptRoot 'moonshade_material.py').Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput  -Multiprocess -LiveCoding=false
$log | Select-String -Pattern 'GLAREMAT|Traceback|Failed to compile Material|Error:' | ForEach-Object { Write-Host $_.Line }
if (($log -match 'GLAREMAT done') -and ($log -match 'GLAREMAT made /Game/Effects/M_MoonShade')) { Write-Host 'Glare and moon-shade materials done.'; exit 0 } else { Write-Host 'Glare or moon-shade material FAILED.'; exit 1 }
