# Gives the flying eagle its wing-beat material (Tools\eagle_flap.py); run after Tools\BuildDeer.ps1, editor closed. 2026-12-06
param([string]$Project = '')
$proj = if ($Project) { $Project } else { Split-Path $PSScriptRoot -Parent }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$log = Join-Path $proj 'Saved\Logs\eagleflap.log'
$res = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'eagle_flap.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput -Multiprocess -LiveCoding=false "-abslog=$log"
$res | Select-String -Pattern 'EAGLEFLAP|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($res -match 'EAGLEFLAP done') { exit 0 } else { Write-Host 'Eagle flap FAILED.'; exit 1 }
