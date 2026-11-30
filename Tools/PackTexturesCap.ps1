# Mips and size caps for the Fab packs' unmipped colour textures (pack_textures_cap.py). Editor closed.
$proj = Split-Path $PSScriptRoot -Parent
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'pack_textures_cap.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput
$out | Select-String -Pattern 'PACKCAP|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
