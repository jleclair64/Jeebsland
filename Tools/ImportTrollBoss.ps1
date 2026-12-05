# The cave troll boss (2026-12-05): Meshy model, rig and clips in Art\TrollBoss -> Saved\TrollBossBuild (people_export.py in Blender)
# -> /Game/TrollBoss (trollboss_import.py in a windowless editor). Touches only /Game/TrollBoss. Close this copy's editor first.
param([string]$Project = '')
$proj = if ($Project) { $Project } else { Split-Path $PSScriptRoot -Parent }
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$a = Join-Path $proj 'Art\TrollBoss'
$out = Join-Path $proj 'Saved\TrollBossBuild'
New-Item -ItemType Directory -Force $out | Out-Null
$clips = @('Idle=idle:Idle_3', 'Walk=walk:Slow_Orc_Walk', 'Run=running:running', 'Slam=slam:Charged_Ground_Slam', 'Sweep=sweep:Reaping_Swing', 'Roar=roar:Chest_Pound_Taunt', 'Death=death:dying_backwards') |
  ForEach-Object { $k, $r = $_.Split('='); $f, $act = $r.Split(':'); "$k=$(Join-Path $a "TrollBoss_$f.glb"):$act" }
& $blender -b -P (Join-Path $PSScriptRoot 'people_export.py') -- TrollBoss (Join-Path $a 'TrollBoss_rigged.glb') $out @clips 2>&1 |
  Select-String 'PEOPLE|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$res = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'trollboss_import.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput
$res | Select-String -Pattern 'BOSSDIAG|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($res -match 'BOSSDIAG done') { Write-Host 'Troll boss imported.'; exit 0 } else { Write-Host 'Troll boss import FAILED.'; exit 1 }
