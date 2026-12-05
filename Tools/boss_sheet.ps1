# Contact sheet of pictures in Saved/Shots: Tools\boss_sheet.ps1 -Out name -Files a.png,b.png,... [-Cols 3] [-TileW 640]
param([string]$Out, [string[]]$Files, [int]$Cols = 3, [int]$TileW = 640)
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent; $dir = "$root\Saved\Shots"
$Files = ($Files -join ",").Split(",") | Where-Object { Test-Path "$dir\$_" }
$Files = @($Files); $TileH = [int]($TileW * 9 / 16); $rows = [math]::Ceiling($Files.Count / $Cols)
$bmp = New-Object System.Drawing.Bitmap ($Cols * $TileW), ($rows * $TileH)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = 'HighQualityBicubic'
for ($i = 0; $i -lt $Files.Count; $i++) { $img = [System.Drawing.Image]::FromFile("$dir\$($Files[$i])"); $g.DrawImage($img, ($i % $Cols) * $TileW, [math]::Floor($i / $Cols) * $TileH, $TileW, $TileH); $img.Dispose() }
New-Item -ItemType Directory -Force "$dir\review" | Out-Null
$bmp.Save("$dir\review\$Out.png"); $g.Dispose(); $bmp.Dispose(); Write-Host "$Out.png $($Files.Count) tiles"
