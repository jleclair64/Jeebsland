# Light pass colour meter (2026-12-08, agent light; Docs/Polish/Light.md). Measures test pictures instead of judging them by eye.
#
#   powershell -ExecutionPolicy Bypass -File Tools\LightMeasure.ps1 -Set NAME     the pictures of one Tools/daylight_shots.sh run
#   powershell -ExecutionPolicy Bypass -File Tools\LightMeasure.ps1 -Refs         the owner's reference pictures (Docs\TownLab\Refs)
#   -Compare OLD   a second set: prints OLD -> NAME side by side for the same eyes
#   -Csv           also writes Saved\Light\NAME.csv
#
# Per picture (colours in CIE Lab/LCh, D65, from the sRGB pixels; hue h in degrees: red 30, orange 60, mustard 85, yellow-green 100,
# grass green 110-135, cyan 200, sky blue 230-270):
#   L      mean lightness of the ground (not the sky), 0-100
#   Stops  contrast: log2 of the ground's 95th / 5th percentile luminance
#   Clip   % of pixels with a channel at 255
#   Veg h/C  the plants' mean hue and chroma (plants = pixels green at noon in the same eye; refs: green pixels in the lower 65%)
#   Sun h / Shade h  the brightest and darkest quarters of the plants: natural light has the shade cooler (a higher h) than the sun
#   dH     Shade h - Sun h (target +8 or more)
#   Sky/Gnd  log2 of the sky's mean luminance over the ground's (stops); Sky h / C the sky's mean hue and chroma
#   Spread  the ground's hue spread (chroma-weighted circular deviation, degrees): a flat one-colour (sepia) picture is small
#   a b    the whole picture's mean a* (green- red+) and b* (blue- yellow+): its colour cast
param(
	[string]$Set,
	[string]$Compare,
	[switch]$Refs,
	[switch]$Csv,
	[string]$ProjectDir = (Split-Path -Parent $PSScriptRoot)
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
if (-not ('JeebMeter.Meter' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices; using System.Collections.Generic;
namespace JeebMeter {
public class Pic { public int W, H; public float[] L, A, B, Y; public bool[] Clip; }
public class Stats {
	public double L, Stops, Clip, VegH, VegC, SunH, ShadeH, SunC, ShadeC, SkyGnd, Spread, CastA, CastB, VegShare, SkyShare, SkyH, SkyC;
}
public static class Meter {
	static float[] Lin = new float[256];
	static Meter() { for (int i = 0; i < 256; i++) { double c = i / 255.0; Lin[i] = (float)(c <= 0.04045 ? c / 12.92 : Math.Pow((c + 0.055) / 1.055, 2.4)); } }
	static double F(double t) { return t > 0.008856 ? Math.Pow(t, 1.0 / 3.0) : 7.787 * t + 16.0 / 116.0; }
	public static Pic Load(string path) {
		using (var src = new Bitmap(path)) {
			int W = src.Width, H = src.Height;
			var bmp = src.Clone(new Rectangle(0, 0, W, H), PixelFormat.Format24bppRgb);
			var d = bmp.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
			byte[] buf = new byte[d.Stride * H]; Marshal.Copy(d.Scan0, buf, 0, buf.Length); bmp.UnlockBits(d); bmp.Dispose();
			var p = new Pic { W = W, H = H, L = new float[W * H], A = new float[W * H], B = new float[W * H], Y = new float[W * H], Clip = new bool[W * H] };
			for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
				int o = y * d.Stride + x * 3; byte bb = buf[o], gg = buf[o + 1], rr = buf[o + 2];
				double r = Lin[rr], g = Lin[gg], b = Lin[bb];
				double X = 0.4124 * r + 0.3576 * g + 0.1805 * b, Yv = 0.2126 * r + 0.7152 * g + 0.0722 * b, Z = 0.0193 * r + 0.1192 * g + 0.9505 * b;
				double fx = F(X / 0.95047), fy = F(Yv), fz = F(Z / 1.08883);
				int i = y * W + x;
				p.L[i] = (float)(116 * fy - 16); p.A[i] = (float)(500 * (fx - fy)); p.B[i] = (float)(200 * (fy - fz)); p.Y[i] = (float)Yv;
				p.Clip[i] = rr == 255 || gg == 255 || bb == 255;
			}
			return p;
		}
	}
	public static double Hue(double a, double b) { double h = Math.Atan2(b, a) * 180 / Math.PI; return h < 0 ? h + 360 : h; }
	// masks from a picture (the eye's noon picture): 1 sky, 2 plants, 0 other ground
	public static byte[] Mask(Pic p, bool refMode) {
		var m = new byte[p.W * p.H];
		for (int y = 0; y < p.H; y++) for (int x = 0; x < p.W; x++) {
			int i = y * p.W + x; double c = Math.Sqrt(p.A[i] * p.A[i] + p.B[i] * p.B[i]), h = Hue(p.A[i], p.B[i]);
			bool upper = y < p.H * 0.62;
			bool sky = upper && ((h > 190 && h < 300 && p.L[i] > 50) || (c < 10 && p.L[i] > 78));
			if (sky) { m[i] = 1; continue; }
			bool lower = !refMode || y > p.H * 0.35;
			if (lower && h > 95 && h < 175 && c > 8 && p.L[i] > 8) m[i] = 2;
		}
		return m;
	}
	static double Pct(List<double> v, double q) { if (v.Count == 0) return double.NaN; v.Sort(); return v[Math.Min(v.Count - 1, (int)(q * v.Count))]; }
	static void HueMean(List<int> idx, Pic p, out double h, out double c, out double spread) {
		double sa = 0, sb = 0, sc = 0; foreach (int i in idx) { double cc = Math.Sqrt(p.A[i] * p.A[i] + p.B[i] * p.B[i]); sa += p.A[i]; sb += p.B[i]; sc += cc; }
		int n = Math.Max(1, idx.Count); h = Hue(sa / n, sb / n); c = sc / n;
		double R = sc > 1e-6 ? Math.Sqrt(sa * sa + sb * sb) / sc : 0; spread = R > 1e-6 ? Math.Sqrt(-2 * Math.Log(Math.Max(R, 1e-6))) * 180 / Math.PI : 180;
	}
	public static Stats Measure(Pic p, byte[] m) {
		var s = new Stats(); var gnd = new List<int>(); var veg = new List<int>(); var skyI = new List<int>(); double skyY = 0, gY = 0; int nSky = 0, nClip = 0; double ca = 0, cb = 0;
		var ys = new List<double>(); double sl = 0;
		for (int i = 0; i < p.L.Length; i++) {
			ca += p.A[i]; cb += p.B[i]; if (p.Clip[i]) nClip++;
			if (m[i] == 1) { skyY += p.Y[i]; nSky++; skyI.Add(i); continue; }
			gnd.Add(i); gY += p.Y[i]; ys.Add(p.Y[i]); sl += p.L[i];
			if (m[i] == 2) veg.Add(i);
		}
		int N = p.L.Length; s.CastA = ca / N; s.CastB = cb / N; s.Clip = 100.0 * nClip / N;
		s.L = sl / Math.Max(1, gnd.Count);
		s.Stops = Math.Log(Math.Max(Pct(ys, 0.95), 1e-5) / Math.Max(Pct(ys, 0.05), 1e-5), 2);
		s.SkyGnd = nSky > 200 ? Math.Log((skyY / nSky) / Math.Max(gY / Math.Max(1, gnd.Count), 1e-6), 2) : double.NaN;
		s.SkyShare = 100.0 * nSky / N; s.VegShare = 100.0 * veg.Count / N;
		double dummy; HueMean(gnd, p, out dummy, out dummy, out s.Spread);
		if (nSky > 200) HueMean(skyI, p, out s.SkyH, out s.SkyC, out dummy); else s.SkyH = s.SkyC = double.NaN;
		if (veg.Count > 500) {
			HueMean(veg, p, out s.VegH, out s.VegC, out dummy);
			var ls = new List<double>(); foreach (int i in veg) ls.Add(p.L[i]);
			double lo = Pct(ls, 0.25), hi = Pct(ls, 0.75); var sun = new List<int>(); var sh = new List<int>();
			foreach (int i in veg) { if (p.L[i] >= hi) sun.Add(i); else if (p.L[i] <= lo) sh.Add(i); }
			HueMean(sun, p, out s.SunH, out s.SunC, out dummy); HueMean(sh, p, out s.ShadeH, out s.ShadeC, out dummy);
		} else { s.VegH = s.VegC = s.SunH = s.ShadeH = s.SunC = s.ShadeC = double.NaN; }
		return s;
	}
}}
'@
}
$Project = (Resolve-Path $ProjectDir).Path
$Shots = Join-Path $Project 'Saved\Shots'
$OutDir = Join-Path $Project 'Saved\Light'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$inv = [Globalization.CultureInfo]::InvariantCulture
function Fm($v, [string]$f = 'F0') { if ($v -is [double] -and [double]::IsNaN($v)) { return '-' } return $v.ToString($f, $inv) }
$Head = '| # | view | phase | probe | L | Stops | Clip% | Veg h | Veg C | Sun h | Shade h | dH | Sky/Gnd | Sky h | Sky C | Spread | a | b |'
$Rule = '|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|'
function Row($id, $view, $ph, $probe, $s) {
	$dh = if ([double]::IsNaN($s.SunH)) { [double]::NaN } else { $d = $s.ShadeH - $s.SunH; if ($d -gt 180) { $d - 360 } elseif ($d -lt -180) { $d + 360 } else { $d } }
	"| $id | $view | $ph | $probe | $(Fm $s.L) | $(Fm $s.Stops 'F1') | $(Fm $s.Clip 'F1') | $(Fm $s.VegH) | $(Fm $s.VegC) | $(Fm $s.SunH) | $(Fm $s.ShadeH) | $(Fm $dh) | $(Fm $s.SkyGnd 'F1') | $(Fm $s.SkyH) | $(Fm $s.SkyC) | $(Fm $s.Spread) | $(Fm $s.CastA 'F1') | $(Fm $s.CastB 'F1') |"
}

if ($Refs) {
	$Ff = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1
	$Tmp = Join-Path $OutDir 'refs_png'; New-Item -ItemType Directory -Force $Tmp | Out-Null
	$lines = @($Head, $Rule)
	foreach ($f in Get-ChildItem (Join-Path $Project 'Docs\TownLab\Refs') -Include 'ref_*.png', 'ref_*.jpg', 'ref_*.webp' -Recurse | Sort-Object Name) {
		$p = $f.FullName
		if ($f.Extension -eq '.webp') { $p = Join-Path $Tmp ($f.BaseName + '.png'); if (-not (Test-Path $p)) { & $Ff.FullName -y -loglevel error -i $f.FullName $p } }
		$pic = [JeebMeter.Meter]::Load($p)
		$s = [JeebMeter.Meter]::Measure($pic, [JeebMeter.Meter]::Mask($pic, $true))
		$lines += Row $f.BaseName 'reference' '-' '-' $s
	}
	$out = Join-Path $OutDir 'refs_table.md'; $lines | Set-Content -Encoding utf8 $out; $lines; Write-Host "-> $out"; return
}

function Measure-Set([string]$Name) {
	$man = Get-Content (Join-Path $OutDir "${Name}_eyes.txt") | ForEach-Object { $a = $_ -split '\|'; [pscustomobject]@{ I = [int]$a[0]; View = $a[1]; Phase = $a[2]; Probe = $a[3] } }
	# picture n of the run: Saved\Shots\NAME_<n>.png; find the numbering base from the files
	$files = Get-ChildItem $Shots -Filter "${Name}_*.png" | Where-Object { $_.BaseName -match "^$([regex]::Escape($Name))_(\d+)$" }
	$nums = $files | ForEach-Object { [int]($_.BaseName -replace '.*_', '') } | Sort-Object
	if (-not $nums) { throw "no pictures Saved\Shots\${Name}_*.png" }
	$base = $nums[0]
	$masks = @{}; $res = @{}
	foreach ($e in $man) {   # noon base eyes first: their masks
		if ($e.Phase -ne '0' -or $e.Probe -ne 'base') { continue }
		$f = Join-Path $Shots ("{0}_{1}.png" -f $Name, ($e.I + $base)); if (-not (Test-Path $f)) { continue }
		$masks[$e.View] = [JeebMeter.Meter]::Mask([JeebMeter.Meter]::Load($f), $false)
	}
	foreach ($e in $man) {
		$f = Join-Path $Shots ("{0}_{1}.png" -f $Name, ($e.I + $base)); if (-not (Test-Path $f)) { continue }
		$pic = [JeebMeter.Meter]::Load($f)
		$m = if ($masks.ContainsKey($e.View)) { $masks[$e.View] } else { [JeebMeter.Meter]::Mask($pic, $false) }
		$res[$e.I] = @{ E = $e; S = [JeebMeter.Meter]::Measure($pic, $m) }
	}
	return $res
}

if (-not $Set) { throw 'give -Set NAME or -Refs' }
$R = Measure-Set $Set
$lines = @("Set $Set", $Head, $Rule)
foreach ($k in ($R.Keys | Sort-Object)) { $x = $R[$k]; $lines += Row $k $x.E.View $x.E.Phase $x.E.Probe $x.S }
if ($Compare) {
	$O = Measure-Set $Compare
	$lines += ''; $lines += "Before ($Compare) -> after ($Set), same eyes"
	$lines += '| # | view | phase | probe | L | Stops | Veg h | Veg C | Sun h | Shade h | Sky/Gnd | Spread | b |'
	$lines += '|---|---|---|---|---|---|---|---|---|---|---|---|---|'
	foreach ($k in ($R.Keys | Sort-Object)) {
		if (-not $O.ContainsKey($k)) { continue }
		$a = $O[$k].S; $b = $R[$k].S; $e = $R[$k].E
		$p = { param($u, $v, $f) "$(Fm $u $f)>$(Fm $v $f)" }
		$lines += "| $k | $($e.View) | $($e.Phase) | $($e.Probe) | $(& $p $a.L $b.L 'F0') | $(& $p $a.Stops $b.Stops 'F1') | $(& $p $a.VegH $b.VegH 'F0') | $(& $p $a.VegC $b.VegC 'F0') | $(& $p $a.SunH $b.SunH 'F0') | $(& $p $a.ShadeH $b.ShadeH 'F0') | $(& $p $a.SkyGnd $b.SkyGnd 'F1') | $(& $p $a.Spread $b.Spread 'F0') | $(& $p $a.CastB $b.CastB 'F1') |"
	}
}
$out = Join-Path $OutDir "${Set}_table.md"
$lines | Set-Content -Encoding utf8 $out
$lines
if ($Csv) {
	$R.Keys | Sort-Object | ForEach-Object { $x = $R[$_]; $s = $x.S; [pscustomobject]@{ I = $_; View = $x.E.View; Phase = $x.E.Phase; Probe = $x.E.Probe; L = $s.L; Stops = $s.Stops; Clip = $s.Clip; VegH = $s.VegH; VegC = $s.VegC; SunH = $s.SunH; ShadeH = $s.ShadeH; SunC = $s.SunC; ShadeC = $s.ShadeC; SkyGnd = $s.SkyGnd; Spread = $s.Spread; A = $s.CastA; B = $s.CastB } } | Export-Csv -NoTypeInformation (Join-Path $OutDir "$Set.csv")
}
Write-Host "-> $out"
