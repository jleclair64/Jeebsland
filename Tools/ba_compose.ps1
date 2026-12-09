# Left-before right-after composite of paired pictures (half size jpg). Tools\ba_compose.ps1 -Out x.jpg -Pairs "before1.png,after1.png;before2.png,after2.png"
param([string]$Out, [string]$Pairs)
Add-Type -AssemblyName System.Drawing
$rows = $Pairs -split ';'
$w = 640; $h = 360
$bmp = New-Object System.Drawing.Bitmap ($w * 2), ($h * $rows.Count)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = 'HighQualityBicubic'
for ($r = 0; $r -lt $rows.Count; $r++) {
  $p = $rows[$r] -split ','
  for ($c = 0; $c -lt 2; $c++) { $img = [System.Drawing.Image]::FromFile((Resolve-Path $p[$c])); $g.DrawImage($img, $c * $w, $r * $h, $w, $h); $img.Dispose() }
}
$enc = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
$ep = New-Object System.Drawing.Imaging.EncoderParameters 1; $ep.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), 85L
$bmp.Save($Out, $enc, $ep); $g.Dispose(); $bmp.Dispose()
