# The ferns of the forest floor (2026-12-07, AForestFloor): paints the frond picture and builds the two fern clumps in Blender
# (fern_build.py: T_Fern.png, SM_FernA / SM_FernB and their far LODs), then imports them into /Game/Ferns with M_Fern (fern_import.py).
# Nothing else of Unreal's may have THIS project open (take `bash Tools/uqueue.sh build <name>` first). Scratch files go to Saved\FernBuild.
$proj = Split-Path $PSScriptRoot -Parent
$uproj = Join-Path $proj 'Jeebsland.uproject'
$busy = Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/', '\').ToLower().Contains($uproj.ToLower()) }
if ($busy) { Write-Host 'Unreal has this project open. Close it first.'; exit 1 }
$work = Join-Path $proj 'Saved\FernBuild'
New-Item -ItemType Directory -Force $work | Out-Null
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
& $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'fern_build.py') -- $work | Select-String -Pattern 'FERNB|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
if (-not (Test-Path (Join-Path $work 'SM_FernA.fbx'))) { Write-Host 'Fern build FAILED (no SM_FernA.fbx).'; exit 1 }
$env:JEEB_FERN_DIR = $work
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe $uproj "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'fern_import.py').Replace([char]92,'/'))" -unattended -nosplash -RenderOffScreen -Multiprocess -LiveCoding=false -stdout -FullStdOutLogOutput "-abslog=$(Join-Path $proj 'Saved\Logs\fern_build.log')"   # (the full editor, windowless: its StaticMeshEditorSubsystem imports the far LODs)
$out | Select-String -Pattern 'FERNDIAG|Traceback' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'FERNDIAG done') { Write-Host 'Ferns imported.'; exit 0 } else { Write-Host 'Fern import FAILED.'; exit 1 }
