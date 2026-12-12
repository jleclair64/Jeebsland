# The mining rocks (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md): our Meshy bodies, nugget and crystal (Art/MineRocks/Originals,
# git-ignored) cleaned in Blender by Tools/community_clean.py (bake mode), the ore mask picture by Tools/minerock_veins.py, then imported to
# /Game/MineRocks/<Name> by Tools/community_import.py and given M_OreRock / M_OreAccent by Tools/minerock_material.py.
# The Unreal editor must be closed on this project. -MaterialOnly skips Blender and the import. Agents: hold a slot first (uqueue.sh build NAME).
param([switch]$MaterialOnly)
$proj = Split-Path $PSScriptRoot -Parent
$open = Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains((Join-Path $proj 'Jeebsland.uproject')) }
if ($open) { Write-Host 'The Unreal editor is still open on this project. Close it first.'; exit 1 }
$work = Join-Path $proj 'Saved\KnightBuild\MineRocks'
$orig = Join-Path $proj 'Art\MineRocks\Originals'
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$names = @('MineBodyA', 'MineBodyB', 'MineBodyC', 'MineSeam', 'MineNugget', 'MineCrystal')
if (-not $MaterialOnly) {
  & $blender -b --factory-startup -P (Join-Path $PSScriptRoot 'minerock_veins.py') -- (Join-Path $proj 'Art\MineRocks\T_OreVeins.png') | Select-String -Pattern 'OREVEINS|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
  & $blender -b -P (Join-Path $PSScriptRoot 'community_clean.py') -- $orig $work @names | Select-String -Pattern 'CPROP |Traceback|Error' | ForEach-Object { Write-Host $_.Line }
  $env:JEEB_COMMUNITY = ($names -join ','); $env:JEEB_COMMUNITY_WORK = $work; $env:JEEB_COMMUNITY_ROOT = '/Game/MineRocks'
  $log = Join-Path $proj 'Saved\Logs\minerocks_import.log'
  $out = & $exe (Join-Path $proj 'Jeebsland.uproject') -run=pythonscript "-script=$((Join-Path $PSScriptRoot 'community_import.py').Replace([char]92,'/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false "-abslog=$log"
  $out | Select-String -Pattern 'COMMDIAG|Traceback|Failed to compile' | ForEach-Object { Write-Host $_.Line }
  if (-not ($out -match 'COMMDIAG done')) { Write-Host 'Mining rock import FAILED.'; exit 1 }
}
$log = Join-Path $proj 'Saved\Logs\minerocks_material.log'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'minerock_material.py').Replace('\', '/'))" -Multiprocess -unattended -nosplash -stdout -FullStdOutLogOutput -LiveCoding=false "-abslog=$log"
$out | Select-String -Pattern 'MINEROCK|Traceback|Error:|Failed to compile' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'MINEROCK done') { Write-Host 'Mining rocks built.'; exit 0 } else { Write-Host 'Mining rock materials FAILED.'; exit 1 }
