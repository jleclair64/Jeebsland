# towns polish (agent banker): up to 6 pictures (alpha ignored) into one 1280x1080 sheet. -Out sheet.png -InList a.png,b.png,...
param([string]$Out, [string]$InList)
$In = $InList.Split(",")
Add-Type -AssemblyName System.Drawing
$b = New-Object Drawing.Bitmap 1280, 1080, ([Drawing.Imaging.PixelFormat]::Format24bppRgb); $g = [Drawing.Graphics]::FromImage($b)
$font = New-Object Drawing.Font 'Arial', 14
$cm = New-Object Drawing.Imaging.ColorMatrix; $cm.Matrix33 = 0; $cm.Matrix43 = 1
$ia = New-Object Drawing.Imaging.ImageAttributes; $ia.SetColorMatrix($cm)
for ($i = 0; $i -lt [Math]::Min(6, $In.Count); $i++) {
  $p = Join-Path (Get-Location) $In[$i]; if (-not (Test-Path $p)) { continue }
  $im = [Drawing.Image]::FromFile($p); $x = ($i % 2) * 640; $y = [Math]::Floor($i / 2) * 360
  $g.DrawImage($im, (New-Object Drawing.Rectangle $x, $y, 640, 360), 0, 0, $im.Width, $im.Height, [Drawing.GraphicsUnit]::Pixel, $ia); $im.Dispose()
  $g.DrawString([IO.Path]::GetFileNameWithoutExtension($In[$i]), $font, [Drawing.Brushes]::Yellow, $x + 4, $y + 4)
}
if ($Out -like "*.jpg") { $b.Save($Out, [Drawing.Imaging.ImageFormat]::Jpeg) } else { $b.Save($Out) }
