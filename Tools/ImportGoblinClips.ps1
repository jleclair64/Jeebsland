# The goblins' crouched creep and sprint clips (2026-11-29): Blender (people_export.py) -> Saved\GoblinBuild -> /Game/Goblin (goblin_clips_import.py).
# The Unreal editor must be closed. Clip speeds printed here (planted toe) go into Goblins.cpp (CrouchClipSpeed, SprintClipSpeed).
$proj = Split-Path $PSScriptRoot -Parent
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$d = Join-Path $proj 'Art\People\Goblin'
& $blender -b -P (Join-Path $PSScriptRoot 'people_export.py') -- Goblin (Join-Path $d 'Goblin_rigged.glb') (Join-Path $proj 'Saved\GoblinBuild') "Crouch=$(Join-Path $d 'Goblin_crouch.glb'):Cautious_Crouch_Walk_Forward_inplace" "Sprint=$(Join-Path $d 'Goblin_sprint.glb'):Lean_Forward_Sprint_inplace" 2>&1 | Select-String 'clip|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'goblin_clips_import.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput
$out | Select-String -Pattern 'GOBLINCLIPS|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'GOBLINCLIPS done') { Write-Host 'Goblin clips imported.'; exit 0 } else { Write-Host 'Goblin clips import FAILED.'; exit 1 }
