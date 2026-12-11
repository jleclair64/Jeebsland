# Draws an eagle's flight from a test run's log (2026-12-09): the path seen from above, coloured by move, and its height, lean (bank)
# and wing beat against time, so the flight is measured, not guessed from pictures.
#   powershell -ExecutionPolicy Bypass -File Tools\eagle_path.ps1 -Log Saved\Logs\eaglestills.log -Out Saved\Shots\eagle_path.png [-Bird Eagle_0]
# The log lines come from a run with -EagleLab -EagleLog (Eagle.cpp, JEEBEAGLEPATH: name time x y height yaw bank pitch flap state move).
param([string]$Log, [string]$Out, [string]$Bird = '')
Add-Type -AssemblyName System.Drawing
$rows = @()
foreach ($l in Get-Content $Log) {
	if ($l -notmatch 'JEEBEAGLEPATH (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\d+) (\d+)') { continue }
	if ($Bird -eq '') { $Bird = $Matches[1] }
	if ($Matches[1] -ne $Bird) { continue }
	$rows += [pscustomobject]@{ T = [double]$Matches[2]; X = [double]$Matches[3]; Y = [double]$Matches[4]; H = [double]$Matches[5]; Yaw = [double]$Matches[6]; Bank = [double]$Matches[7]; Pitch = [double]$Matches[8]; Flap = [double]$Matches[9]; State = [int]$Matches[10]; Move = [int]$Matches[11] }
}
if ($rows.Count -lt 2) { Write-Host "no JEEBEAGLEPATH lines for $Bird in $Log"; exit 1 }
$W = 1500; $Hh = 1000
$bmp = New-Object System.Drawing.Bitmap $W, $Hh
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = 'AntiAlias'
$g.Clear([System.Drawing.Color]::FromArgb(250, 250, 246))
$font = New-Object System.Drawing.Font 'Segoe UI', 10
$ink = [System.Drawing.Brushes]::Black
$names = 'thermal', 'glide', 'figure of eight', 'low swoop', 'stoop', 'contour glide', 'landing / leaving'
$cols = @([System.Drawing.Color]::FromArgb(214, 96, 32), [System.Drawing.Color]::FromArgb(40, 110, 200), [System.Drawing.Color]::FromArgb(140, 70, 180), [System.Drawing.Color]::FromArgb(30, 150, 90), [System.Drawing.Color]::FromArgb(200, 30, 50), [System.Drawing.Color]::FromArgb(120, 120, 40), [System.Drawing.Color]::FromArgb(130, 130, 130))
function ColOf($r) { if ($r.State -ne 0) { return $cols[6] } return $cols[[Math]::Min($r.Move, 5)] }
# the plan: north (X) up, east (Y) right, one scale
$x0 = ($rows | Measure-Object X -Minimum).Minimum; $x1 = ($rows | Measure-Object X -Maximum).Maximum
$y0 = ($rows | Measure-Object Y -Minimum).Minimum; $y1 = ($rows | Measure-Object Y -Maximum).Maximum
$pw = 880; $ph = 900; $px = 20; $py = 60
$sc = [Math]::Min($pw / [Math]::Max(1, $y1 - $y0), $ph / [Math]::Max(1, $x1 - $x0))
function Pt($r) { return New-Object System.Drawing.PointF ([float]($px + ($r.Y - $y0) * $sc)), ([float]($py + $ph - ($r.X - $x0) * $sc)) }
for ($i = 1; $i -lt $rows.Count; $i++) {
	$pen = New-Object System.Drawing.Pen (ColOf $rows[$i]), 2.2
	$g.DrawLine($pen, (Pt $rows[$i - 1]), (Pt $rows[$i]))
}
# a tick every 5 s with the time, so the plan can be read against the charts
$t0 = $rows[0].T
foreach ($r in $rows) { if ([Math]::Abs((($r.T - $t0) % 5.0)) -lt 0.06) { $p = Pt $r; $g.FillEllipse($ink, $p.X - 2.5, $p.Y - 2.5, 5, 5); $g.DrawString(('{0:0}' -f ($r.T - $t0)), $font, $ink, $p.X + 3, $p.Y - 7) } }
$g.DrawString(("$Bird from above (north up): {0:0} x {1:0} m, {2:0} s; dots every 5 s" -f (($x1 - $x0) / 100), (($y1 - $y0) / 100), ($rows[-1].T - $t0)), $font, $ink, 20, 12)
for ($i = 0; $i -lt 7; $i++) { $b = New-Object System.Drawing.SolidBrush $cols[$i]; $g.FillRectangle($b, 20 + 125 * $i, 36, 14, 10); $g.DrawString($names[$i], $font, $ink, 38 + 125 * $i, 30) }
# three charts against time: height over the ground (m), bank (degrees), wing beat (0..1)
function Chart($title, $prop, [double]$lo, [double]$hi, $top) {
	$cx = 940; $cw = 540; $ch = 250
	$g.DrawRectangle([System.Drawing.Pens]::Gray, $cx, $top, $cw, $ch)
	$g.DrawString(("$title ({0} .. {1})" -f $lo, $hi), $font, $ink, $cx, $top - 20)
	if ($lo -lt 0) { $zy = $top + $ch - (0 - $lo) / ($hi - $lo) * $ch; $g.DrawLine([System.Drawing.Pens]::LightGray, $cx, [float]$zy, $cx + $cw, [float]$zy) }
	$span = [Math]::Max(1, $rows[-1].T - $t0)
	for ($i = 1; $i -lt $rows.Count; $i++) {
		$a = $rows[$i - 1]; $b = $rows[$i]
		$pen = New-Object System.Drawing.Pen (ColOf $b), 1.8
		$ya = $top + $ch - ([Math]::Min($hi, [Math]::Max($lo, $a.$prop)) - $lo) / ($hi - $lo) * $ch
		$yb = $top + $ch - ([Math]::Min($hi, [Math]::Max($lo, $b.$prop)) - $lo) / ($hi - $lo) * $ch
		$g.DrawLine($pen, [float]($cx + ($a.T - $t0) / $span * $cw), [float]$ya, [float]($cx + ($b.T - $t0) / $span * $cw), [float]$yb)
	}
}
$hmax = [Math]::Ceiling((($rows | Measure-Object H -Maximum).Maximum / 100) / 10) * 10
$rows | ForEach-Object { $_.H = $_.H / 100 }
Chart 'height over the ground, m' 'H' 0 $hmax 80
Chart 'lean into the turn, degrees' 'Bank' -55 55 390
Chart 'wing beat (0 gliding, 1 full)' 'Flap' 0 1 700
# the numbers a reviewer wants: the biggest change of lean and of tilt between two samples (a snap would show here)
$dB = 0; $dP = 0; $dYaw = 0
for ($i = 1; $i -lt $rows.Count; $i++) {
	$dt = [Math]::Max(0.05, $rows[$i].T - $rows[$i - 1].T)
	$dB = [Math]::Max($dB, [Math]::Abs($rows[$i].Bank - $rows[$i - 1].Bank) / $dt)
	$dP = [Math]::Max($dP, [Math]::Abs($rows[$i].Pitch - $rows[$i - 1].Pitch) / $dt)
	$d = $rows[$i].Yaw - $rows[$i - 1].Yaw; while ($d -gt 180) { $d -= 360 }; while ($d -lt -180) { $d += 360 }
	$dYaw = [Math]::Max($dYaw, [Math]::Abs($d) / $dt)
}
$beat = ($rows | Where-Object { $_.Flap -gt 0.3 }).Count / $rows.Count
$g.DrawString(('fastest change: lean {0:0} deg/s, tilt {1:0} deg/s, heading {2:0} deg/s; wings beating {3:0}% of the time' -f $dB, $dP, $dYaw, (100 * $beat)), $font, $ink, 940, 965)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Host ('JEEBEAGLEPLOT {0}: {1} samples, {2:0} s; fastest lean change {3:0} deg/s, tilt {4:0} deg/s, heading {5:0} deg/s; beating {6:0}% of the time; height {7:0}..{8:0} m' -f $Bird, $rows.Count, ($rows[-1].T - $t0), $dB, $dP, $dYaw, (100 * $beat), (($rows | Measure-Object H -Minimum).Minimum), (($rows | Measure-Object H -Maximum).Maximum))
