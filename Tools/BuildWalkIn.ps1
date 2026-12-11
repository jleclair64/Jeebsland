# Walk-in rooms in building shells (2026-12-09, agent banker; Docs/Interiors/WalkIn.md). The editor closed on this project.
#   1. -Export: the shells named in Tools/interior_doors.csv out of Unreal at full detail (Nanite off in memory: Unreal's export of a Nanite
#      mesh is its coarse fallback) into Saved/KnightBuild/WalkIn/Src   (Tools/walkin_export.py)
#   2. Tools/interior_fit.py: the room that fits behind each door  -> Content/Data/InteriorFits.csv   (skip with -NoFit)
#   3. Tools/interior_open.py: the doorway cut into the shell and its solid copy -> Saved/KnightBuild/WalkIn/*Open*.fbx
#   4. Tools/walkin_import.py: imported next to the closed meshes as <Mesh>Open and <Mesh>Open_Col
#   5. Tools/interior_walkin.py: the rooms' lists (Content/Data/Interior_<Id>.csv)
#   -Only SilverHome,SilverStore   just those designs
param([string]$Only = '', [switch]$Export, [switch]$NoFit, [switch]$NoImport)
$proj = Split-Path $PSScriptRoot -Parent
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$py = 'C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe'
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$work = Join-Path $proj 'Saved\KnightBuild\WalkIn'; $src = Join-Path $work 'Src'
New-Item -ItemType Directory -Force $src | Out-Null
$open = Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains((Join-Path $proj 'Jeebsland.uproject')) }
if ($open) { Write-Host 'The Unreal editor is open on this project. Close it first.'; exit 1 }
$env:WALKIN_WORK = $work; $env:WALKIN_ONLY = $Only
if ($Export) {
    & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'walkin_export.py').Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false -RenderOffScreen "-abslog=$(Join-Path $proj 'Saved\Logs\walkin_export.log')" | Select-String -Pattern 'WALKEXPORT|Traceback' | ForEach-Object { Write-Host $_.Line }
}
if (-not $NoFit) { & $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'interior_fit.py') -- $src $Only 2>&1 | Select-String -Pattern 'FIT .*(grown|given|NO ROOM)|Traceback' | ForEach-Object { Write-Host $_.Line } }
& $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'interior_open.py') -- $src $work $Only 2>&1 | Select-String -Pattern 'WALKOPEN|Traceback' | ForEach-Object { Write-Host $_.Line }
if (-not $NoImport) {
    & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'walkin_import.py').Replace('\', '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false -RenderOffScreen "-abslog=$(Join-Path $proj 'Saved\Logs\walkin_import.log')" | Select-String -Pattern 'WALKIMPORT|Traceback' | ForEach-Object { Write-Host $_.Line }
}
& $py (Join-Path $PSScriptRoot 'interior_walkin.py')
$env:WALKIN_WORK = ''; $env:WALKIN_ONLY = ''
