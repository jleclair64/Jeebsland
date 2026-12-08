# Nature pass (2026-12-07, agent lights): pictures into one JPEG contact sheet, labelled.
#   powershell -ExecutionPolicy Bypass -File Tools/nature_sheet.ps1 -Out sheet.jpg -InList a.png,b.png,... [-Cols 3] [-W 640]
# Optional crop of every input: -Crop x,y,w,h (source pixels) for close-ups.
param([string]$Out, [string]$InList, [int]$Cols = 3, [int]$W = 640, [string]$Crop = "")
$In = @($InList.Split(",") | Where-Object { $_ -ne "" })
Add-Type -AssemblyName System.Drawing
$first = [Drawing.Image]::FromFile((Resolve-Path $In[0]).Path)
$cx = 0; $cy = 0; $cw = $first.Width; $ch = $first.Height
if ($Crop -ne "") { $c = $Crop.Split(",") | ForEach-Object { [int]$_ }; $cx = $c[0]; $cy = $c[1]; $cw = $c[2]; $ch = $c[3] }
$first.Dispose()
$H = [int]($W * $ch / $cw)
$Rows = [Math]::Ceiling($In.Count / $Cols)
$b = New-Object Drawing.Bitmap ($W * $Cols), ($H * $Rows), ([Drawing.Imaging.PixelFormat]::Format24bppRgb)
$g = [Drawing.Graphics]::FromImage($b)
$g.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object Drawing.Font 'Arial', 12
$cm = New-Object Drawing.Imaging.ColorMatrix; $cm.Matrix33 = 0; $cm.Matrix43 = 1
$ia = New-Object Drawing.Imaging.ImageAttributes; $ia.SetColorMatrix($cm)
for ($i = 0; $i -lt $In.Count; $i++) {
  $p = (Resolve-Path $In[$i] -ErrorAction SilentlyContinue); if (-not $p) { continue }
  $im = [Drawing.Image]::FromFile($p.Path); $x = ($i % $Cols) * $W; $y = [Math]::Floor($i / $Cols) * $H
  $g.DrawImage($im, (New-Object Drawing.Rectangle $x, $y, $W, $H), $cx, $cy, $cw, $ch, [Drawing.GraphicsUnit]::Pixel, $ia); $im.Dispose()
  $g.DrawString([IO.Path]::GetFileNameWithoutExtension($In[$i]), $font, [Drawing.Brushes]::Yellow, $x + 4, $y + 4)
}
$enc = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
$ep = New-Object Drawing.Imaging.EncoderParameters 1
$ep.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality), ([long]88)
$b.Save($Out, $enc, $ep)
