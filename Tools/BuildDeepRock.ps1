# Builds The Deeps' cave rock material (/Game/Caves/M_DeepRock) with Tools/deep_rock_material.py in a windowless editor (2026-12-08, agent caves).
# This project's Unreal editor must be closed. Agents: run it inside `bash Tools/uqueue.sh build NAME`.
$proj = Split-Path $PSScriptRoot -Parent
if (Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" | Where-Object { $_.CommandLine -and $_.CommandLine.Replace('/', '\').ToLower().Contains($proj.ToLower() + '\jeebsland.uproject') }) { Write-Host 'The Unreal editor is still open. Close it first.'; exit 1 }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'deep_rock_material.py').Replace('\', '/'))" -Multiprocess -unattended -nosplash -stdout -FullStdOutLogOutput
$out | Select-String -Pattern 'DEEPROCK|WORLDDIAG|Traceback|Error:|Failed to compile' | ForEach-Object { Write-Host $_.Line }
if (($out -match 'DEEPROCK built M_DeepRock') -and ($out -match 'DEEPROCK built M_DeepGem')) { Write-Host 'M_DeepRock and M_DeepGem built.'; exit 0 } else { Write-Host 'M_DeepRock build FAILED.'; exit 1 }
