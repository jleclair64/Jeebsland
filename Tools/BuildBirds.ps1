# The ambient birds' bodies (2026-12-08, agent water; Source/Jeebsland/AmbientBirds.h): builds the two in Blender (Tools/bird_build.py) and
# imports them into /Game/Birds with M_Bird (Tools/bird_import.py). Nothing else of Unreal's may have THIS project open (take
# `bash Tools/uqueue.sh build <name>` first). Scratch files go to Saved\BirdBuild.
$proj = Split-Path $PSScriptRoot -Parent
$uproj = Join-Path $proj 'Jeebsland.uproject'
$busy = Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/', '\').ToLower().Contains($uproj.ToLower()) }
if ($busy) { Write-Host 'Unreal has this project open. Close it first.'; exit 1 }
$work = Join-Path $proj 'Saved\BirdBuild'
New-Item -ItemType Directory -Force $work | Out-Null
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
& $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'bird_build.py') -- $work | Select-String -Pattern 'BIRDB|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
if (-not (Test-Path (Join-Path $work 'SM_BirdFly.fbx'))) { Write-Host 'Bird build FAILED (no SM_BirdFly.fbx).'; exit 1 }
$env:JEEB_BIRD_DIR = $work
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe $uproj "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'bird_import.py').Replace([char]92,'/'))" -unattended -nosplash -RenderOffScreen -Multiprocess -LiveCoding=false -stdout -FullStdOutLogOutput "-abslog=$(Join-Path $proj 'Saved\Logs\water_birds.log')"
$out | Select-String -Pattern 'BIRDDIAG|Traceback|Failed to compile' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'BIRDDIAG done') { Write-Host 'Birds imported.'; exit 0 } else { Write-Host 'Bird import FAILED.'; exit 1 }
