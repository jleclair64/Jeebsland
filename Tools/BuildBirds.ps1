# The ambient birds' bodies (2026-12-08, agent water; Source/Jeebsland/AmbientBirds.h): the bodies, and
# imports them into /Game/Birds with M_BirdTex (Tools/bird_import.py). Round 2: Tools/bird_meshy.py from the Meshy models in Art/Birds. Nothing else of Unreal's may have THIS project open (take
# `bash Tools/uqueue.sh build <name>` first). 
$proj = Split-Path $PSScriptRoot -Parent
$uproj = Join-Path $proj 'Jeebsland.uproject'
$busy = Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/', '\').ToLower().Contains($uproj.ToLower()) }
if ($busy) { Write-Host 'Unreal has this project open. Close it first.'; exit 1 }
$work = Join-Path $proj 'Art\Birds'
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
# (round 2: the Meshy models; with their sources in Art\Birds\src the bodies are made again, else the committed SM_*.fbx are used)
if (Test-Path (Join-Path $work 'src\crow_fly_src.glb')) {
  & $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'bird_meshy.py') -- $work | Select-String -Pattern 'BIRDM|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
}
if (-not (Test-Path (Join-Path $work 'SM_CrowFly.fbx'))) { Write-Host 'Bird build FAILED (no SM_CrowFly.fbx).'; exit 1 }
$env:JEEB_BIRD_DIR = $work
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe $uproj "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'bird_import.py').Replace([char]92,'/'))" -unattended -nosplash -RenderOffScreen -Multiprocess -LiveCoding=false -stdout -FullStdOutLogOutput "-abslog=$(Join-Path $proj 'Saved\Logs\water_birds.log')"
$out | Select-String -Pattern 'BIRDDIAG|Traceback|Failed to compile' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'BIRDDIAG done') { Write-Host 'Birds imported.'; exit 0 } else { Write-Host 'Bird import FAILED.'; exit 1 }
