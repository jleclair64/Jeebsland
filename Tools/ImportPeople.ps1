# The townspeople (2026-11-18): Meshy models, rigs and clips in Art\People\<Name> -> Saved\PeopleBuild (people_export.py in Blender)
# -> /Game/People (people_import.py in a windowless editor, which wipes that folder). The Unreal editor must be closed.
# After it, check Content\Data\People.csv: the PEOPLE lines printed here give each clip's walking speed, the walk's foot lift and
# the garment's brightness (GarmentLum) the dye needs.
param([string]$Project = '')
$proj = if ($Project) { $Project } else { Split-Path $PSScriptRoot -Parent }
if (Get-Process -Name 'UnrealEditor' -ErrorAction SilentlyContinue | Where-Object { $_.Path -notlike '*-Cmd*' }) { Write-Host 'Note: an Unreal editor is open (fine if it is another project copy).' }
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$art = Join-Path $proj 'Art\People'
$out = Join-Path $proj 'Saved\PeopleBuild'
New-Item -ItemType Directory -Force $out | Out-Null
# name, idle (file:action), walk, talk
$people = @(
  @('Townsman',   'idle:Idle_3',  'clips:Casual_Walk',   'clips:Talk_with_Hands_Open'),
  @('Townswoman', 'clips:Idle_4', 'clips:Walking_Woman', 'clips:Talk_with_Right_Hand_Open'),
  @('Elder',      'clips:Idle_4', 'clips:Walking_Woman', 'clips:Talk_with_Right_Hand_Open'),
  @('Smith',      'clips:Idle_3', 'clips:Casual_Walk',   'clips:Talk_with_Hands_Open'),
  @('Banker',     'clips:Idle_3', 'clips:Casual_Walk',   'clips:Talk_with_Hands_Open'),
  @('Guard',      'clips:Idle_3', 'clips:Quick_Walk',    'clips:Talk_with_Hands_Open'),
  @('Troll',      'idle:Idle_3',  'walk:Slow_Orc_Walk',  'talk:Talk_with_Hands_Open'),   # (2026-11-18: one file per clip, Meshy actions 243, 119, 313; rigged at 2.2 m)
  # Silver Point's people (2026-11-26, agent wizvillage): Meshy actions; the goblin runs (Run_02) where the others walk
  @('Wizard',     'idle:Idle_3',  'walk:Casual_Walk',    'talk:Talk_with_Hands_Open'),
  @('Witch',      'idle:Idle_4',  'walk:Walking_Woman',  'talk:Talk_with_Right_Hand_Open'),
  @('Goblin',     'idle:Idle_3',  'walk:Run_02',         'talk:Talk_with_Left_Hand_Raised'),
  # Steele Creek's troll town (2026-11-28, agent trolltown): warriors and the shaman walk like the troll, the runts run like the goblins
  @('TrollWarrior', 'idle:Idle_3', 'walk:Slow_Orc_Walk', 'talk:Talk_with_Hands_Open'),
  @('TrollShaman',  'idle:Idle_3', 'walk:Slow_Orc_Walk', 'talk:Talk_with_Hands_Open'),
  @('TrollRunt',    'idle:Idle_3', 'walk:Run_02',        'talk:Talk_with_Left_Hand_Raised')
)
foreach ($p in $people) {
  $n = $p[0]; $dir = Join-Path $art $n
  $clip = { param($spec) $f, $a = $spec.Split(':'); "$(Join-Path $dir "${n}_$f.glb"):$a" }
  & $blender -b -P (Join-Path $PSScriptRoot 'people_export.py') -- $n (Join-Path $dir "${n}_rigged.glb") $out "Idle=$(& $clip $p[1])" "Walk=$(& $clip $p[2])" "Talk=$(& $clip $p[3])" 2>&1 |
    Select-String 'PEOPLE|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
}
# (a fresh /Game/People: deleting it inside Unreal trips over half-loaded clips)
$content = Join-Path $proj 'Content\People'
if (Test-Path $content) { Remove-Item -Recurse -Force $content }
$exe = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$out = & $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'people_import.py').Replace([string][char]92, '/'))"   # (forward slashes: Unreal read "\townbuild2" in a copy's path as a tab) -unattended -nosplash -stdout -FullStdOutLogOutput
$out | Select-String -Pattern 'PEOPLEDIAG|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
if ($out -match 'PEOPLEDIAG done') { Write-Host 'People imported.' } else { Write-Host 'People import FAILED.'; exit 1 }
# (2026-12-08, agent creatures) the runt's walk is the goblin's crouch walk bound to his rig (his own Run_02 lifts his feet for a fifth of the cycle: 17-19% slide;
# this one 7%); his old Run_02 stays as A_TrollRunt_Run02 for the gait lab's before/after. ImportPeople wiped /Game/People, so both are put back.
# (2026-12-09) and the upright alternative, A_TrollRunt_Upright (Walking_Woman; jeeb.Runt.Walk 1).
$rb = Join-Path $proj 'Saved\RuntBuild'
& $blender -b -P (Join-Path $PSScriptRoot 'trollrunt_walk_export.py') -- $rb "Walk=$(Join-Path $art 'Goblin\Goblin_crouch.glb'):Cautious_Crouch_Walk_Forward_inplace:1.398" "Run02=$(Join-Path $art 'TrollRunt\TrollRunt_walk.glb'):Run_02:1.0" "Upright=$(Join-Path $art 'Townswoman\Townswoman_clips.glb'):Walking_Woman" 2>&1 | Select-String 'RUNTWALK.*clip|Traceback|Error' | ForEach-Object { Write-Host $_.Line }
$env:RUNT_BUILD = $rb; $env:RUNT_KEYS = 'Walk,Run02,Upright'
& $exe (Join-Path $proj 'Jeebsland.uproject') "-ExecutePythonScript=$((Join-Path $PSScriptRoot 'trollrunt_walk_import.py').Replace([string][char]92, '/'))" -unattended -nosplash -stdout -FullStdOutLogOutput | Select-String 'RUNTCLIPS|Traceback|Error:' | ForEach-Object { Write-Host $_.Line }
