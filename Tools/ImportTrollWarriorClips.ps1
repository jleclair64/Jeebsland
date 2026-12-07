# The troll guards' run for chases (2026-12-06, agent creatures): Meshy action 14 (Run_02) on the TrollWarrior's own rig
# -> Blender (people_export.py) -> Saved\TrollWarriorBuild -> /Game/TrollWarrior/A_TrollWarrior_Run (trollwarrior_clips_import.py).
# The Unreal editor must be closed. The printed planted-toe speed goes into TrollGuards.cpp (RunClipSpeed).
$proj = Split-Path $PSScriptRoot -Parent
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$d = Join-Path $proj 'Art\People\TrollWarrior'
& $blender -b -P (Join-Path $PSScriptRoot 'people_export.py') -- TrollWarrior (Join-Path $d 'TrollWarrior_rigged.glb') (Join-Path $proj 'Saved\TrollWarriorBuild') "Run=$(Join-Path $d 'TrollWarrior_run.glb'):Run_02" 2>&1 | Select-String 'clip|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'trollwarrior_clips_import.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput
$out | Select-String -Pattern 'TWCLIPS|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'TWCLIPS done') { Write-Host 'TrollWarrior clips imported.'; exit 0 } else { Write-Host 'TrollWarrior clips import FAILED.'; exit 1 }
