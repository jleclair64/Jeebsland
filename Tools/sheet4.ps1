# Contact sheets: every four pictures named <Prefix>_<n>.png in a folder onto one 1280x720 sheet (<Prefix>_sheet<k>.jpg), in number order.
param([string]$Dir, [string]$Prefix)
Add-Type -AssemblyName System.Drawing
$files = Get-ChildItem $Dir -Filter "$($Prefix)_*.png" | Where-Object { $_.BaseName -match '_(\d+)$' } | Sort-Object { [int]($_.BaseName -replace '.*_', '') }
for ($k = 0; $k * 4 -lt $files.Count; $k++) {
  $bmp = New-Object System.Drawing.Bitmap 1280, 720
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = 'HighQualityBicubic'
  for ($i = 0; $i -lt 4 -and ($k * 4 + $i) -lt $files.Count; $i++) {
    $img = [System.Drawing.Image]::FromFile($files[$k * 4 + $i].FullName)
    $g.DrawImage($img, (New-Object System.Drawing.Rectangle (($i % 2) * 640), ([math]::Floor($i / 2) * 360), 640, 360)); $img.Dispose()
  }
  $g.Dispose(); $bmp.Save((Join-Path $Dir "$($Prefix)_sheet$k.jpg"), [System.Drawing.Imaging.ImageFormat]::Jpeg); $bmp.Dispose()
}
