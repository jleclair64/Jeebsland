# Draws a ruler in the game's X (a red line every 50 cm, numbers every 100) over the bottom of each front render from Tools/door_front.py, and one sheet of them.
param([string]$Root = 'Saved\Doors')
Add-Type -AssemblyName System.Drawing
$spec = @{SilverHome=@(2744.7,720);SilverPetShop=@(2192.0,1100);SilverCrystalShop=@(2356.1,900);SilverBroomShop=@(1881.6,1300);SilverWandShop=@(2854.4,560);SilverStore=@(2519.0,1300);SilverSmith=@(2219.6,1100);SilverPotionShop=@(2371.1,900);TrollHut=@(1804.8,900);TrollBrewHut=@(1241.8,900)}
foreach ($n in ($spec.Keys | sort)) {
  $span = $spec[$n][0]; $len = $spec[$n][1]; $ppc = 1600 / $span
  $im = [System.Drawing.Image]::FromFile("$Root\${n}_front.png")
  $x0 = [int](800 - ($len / 2 + 40) * $ppc); $w = [int](($len + 80) * $ppc); $h = [int](420 * $ppc); $y0 = 1000 - $h
  $crop = [System.Drawing.Bitmap]::new($w, $h)
  $g = [System.Drawing.Graphics]::FromImage($crop)
  $g.DrawImage($im, [System.Drawing.Rectangle]::new(0, 0, $w, $h), [System.Drawing.Rectangle]::new($x0, $y0, $w, $h), [System.Drawing.GraphicsUnit]::Pixel)
  $oh = [int](1000 * $h / $w)
  $out = [System.Drawing.Bitmap]::new(1000, $oh)
  $g2 = [System.Drawing.Graphics]::FromImage($out); $g2.InterpolationMode = 'HighQualityBicubic'
  $g2.DrawImage($crop, 0, 0, 1000, $oh)
  $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::Red, 1); $f = [System.Drawing.Font]::new('Arial', 11); $k = 1000 / $w
  for ($x = -[int]([math]::Floor(($len / 2 + 40) / 50)) * 50; $x -le $len / 2 + 40; $x += 50) {
    $px = (($x * $ppc) + 800 - $x0) * $k
    if ($px -ge 0 -and $px -lt 1000) { $g2.DrawLine($pen, [single]$px, 0, [single]$px, $oh); if ($x % 100 -eq 0) { $g2.DrawString("$x", $f, [System.Drawing.Brushes]::Blue, [single]$px, 2) } }
  }
  $g2.DrawString($n, $f, [System.Drawing.Brushes]::Black, 5, $oh - 20)
  $out.Save((Join-Path (Resolve-Path $Root) "${n}_grid.png")); $im.Dispose()
}
"done"
