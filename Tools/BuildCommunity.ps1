# The owner's Meshy community models (Art/Community/Originals/*.glb, git-ignored; Art/Community/Sources.md, Docs/Community.md): cleans them in
# Blender (community_clean.py: reduce, bake or keep, recolour to the house style, collision hulls) and imports them into /Game/Community/<Name>
# (community_import.py). The Unreal editor must be closed on this project. Pass names to do only some (Tools\BuildCommunity.ps1 Inn Sled);
# -ImportOnly skips Blender. Agents: hold a slot first (bash Tools/uqueue.sh build NAME).
param([switch]$ImportOnly, [Parameter(ValueFromRemainingArguments = $true)][string[]]$Names)
$proj = Split-Path $PSScriptRoot -Parent
$open = Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains((Join-Path $proj 'Jeebsland.uproject')) }
if ($open) { Write-Host 'The Unreal editor is still open on this project. Close it first.'; exit 1 }
$work = Join-Path $proj 'Saved\KnightBuild\Community'
$orig = Join-Path $proj 'Art\Community\Originals'
if (-not (Test-Path $orig)) { $orig = 'C:\Users\johnl\Documents\Unreal Projects\Jeebsland\Art\Community\Originals' }   # (agent copies: the originals stay in main)
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
if (-not $ImportOnly) {
  & $blender -b -P (Join-Path $PSScriptRoot 'community_clean.py') -- $orig $work @Names | Select-String -Pattern 'CPROP |Traceback|Error' | ForEach-Object { Write-Host $_.Line }
}
$env:JEEB_COMMUNITY = ($Names -join ',')
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$log = Join-Path $proj 'Saved\Logs\community_import.log'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') -run=pythonscript "-script=$((Join-Path $PSScriptRoot 'community_import.py').Replace([char]92,'/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false "-abslog=$log"
$out | Select-String -Pattern 'COMMDIAG|Traceback|Failed to compile' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'COMMDIAG done') { Write-Host 'Community models imported.'; exit 0 } else { Write-Host 'Community import FAILED.'; exit 1 }
