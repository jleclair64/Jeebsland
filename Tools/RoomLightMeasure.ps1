# powershell -ExecutionPolicy Bypass -File Tools/RoomLightMeasure.ps1 -Set NAME [-Compare OLD]: per picture: mean linear Y (x100), mean L*, clipped % (any channel >= 250), bright % (L*>90), chroma C*, contrast stops (p95/p5 of Y), b*
param([string]$Set, [string]$Compare = "")
$root = Split-Path $PSScriptRoot -Parent
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Meter {
  static double Lin(double c){ c/=255.0; return c<=0.04045? c/12.92 : Math.Pow((c+0.055)/1.055,2.4); }
  static double F(double t){ return t>0.008856? Math.Pow(t,1.0/3): 7.787*t+16.0/116; }
  public static string Measure(string p){
    using (var bm = new Bitmap(p)){
      var r = new Rectangle(0,0,bm.Width,bm.Height);
      var d = bm.LockBits(r, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
      byte[] b = new byte[d.Stride*d.Height]; Marshal.Copy(d.Scan0,b,0,b.Length); bm.UnlockBits(d);
      int n=0, clip=0, bright=0; double sy=0, sl=0, sc=0, sb=0; var ys = new double[bm.Width*bm.Height/4+bm.Width];
      int k=0;
      for(int y=0;y<bm.Height;y+=2) for(int x=0;x<bm.Width;x+=2){
        int o=y*d.Stride+x*3; double B=b[o],G=b[o+1],R=b[o+2];
        double lr=Lin(R),lg=Lin(G),lb=Lin(B);
        double X=0.4124*lr+0.3576*lg+0.1805*lb, Y=0.2126*lr+0.7152*lg+0.0722*lb, Z=0.0193*lr+0.1192*lg+0.9505*lb;
        double fx=F(X/0.9505), fy=F(Y), fz=F(Z/1.089);
        double L=116*fy-16, a=500*(fx-fy), bb=200*(fy-fz);
        n++; sy+=Y; sl+=L; sc+=Math.Sqrt(a*a+bb*bb); sb+=bb; if (R>=250||G>=250||B>=250) clip++; if (L>90) bright++;
        if (k<ys.Length) ys[k++]=Y;
      }
      // grain: luminance (0-255) minus its 3x3 mean, |.| averaged in 16x16 blocks; the median block (flat areas, edges ignored) and the mean
      int W=bm.Width, H=bm.Height; var g=new double[W*H];
      for(int y=0;y<H;y++) for(int x=0;x<W;x++){ int o=y*d.Stride+x*3; g[y*W+x]=0.299*b[o+2]+0.587*b[o+1]+0.114*b[o]; }
      int BW=W/16, BH=H/16; var blk=new double[BW*BH]; double hfAll=0; int hfN=0;
      for(int y=1;y<H-1;y++) for(int x=1;x<W-1;x++){
        double m=0; for(int j=-1;j<=1;j++) for(int i=-1;i<=1;i++) m+=g[(y+j)*W+x+i]; m/=9;
        double h=Math.Abs(g[y*W+x]-m); hfAll+=h; hfN++;
        int bx=x/16, by=y/16; if(bx<BW&&by<BH) blk[by*BW+bx]+=h/256.0;
      }
      Array.Sort(blk); double hfMed=blk[blk.Length/2];
      Array.Sort(ys,0,k); double p5=ys[(int)(k*0.05)]+1e-4, p95=ys[(int)(k*0.95)]+1e-4;
      return String.Format("{0,6:F1} {1,5:F1} {2,5:F1} {3,5:F1} {4,5:F1} {5,5:F2} {6,6:F1} {7,6:F2} {8,6:F2}", sy/n*100, sl/n, clip*100.0/n, bright*100.0/n, sc/n, Math.Log(p95/p5,2), sb/n, hfAll/hfN, hfMed);
    }
  }
}
"@
function Get-Rows($name) {
  $man = Get-Content (Join-Path $root "Saved\RoomLight\${name}_eyes.txt")
  $h = @{}
  foreach ($l in $man) { $f = $l.Split('|'); $png = Join-Path $root ("Saved\Shots\{0}_{1}.png" -f $name, $f[0]); if (Test-Path $png) { $h[$l.Substring($l.IndexOf('|')+1)] = [Meter]::Measure($png) } else { $h[$l.Substring($l.IndexOf('|')+1)] = "(missing)" } }
  return @($man | ForEach-Object { $k = $_.Substring($_.IndexOf('|')+1); ,@($_.Split('|')[0], $k, $h[$k]) })
}
"{0,-3} {1,-44} {2}" -f "#", "name|plot|view|phase", "  Y%   L*  clip%  L>90   C*  stops    b*  grain gr.med"
$old = @{}
if ($Compare) { foreach ($r in (Get-Rows $Compare)) { $old[$r[1]] = $r[2] } }
foreach ($r in (Get-Rows $Set)) {
  "{0,-3} {1,-44} {2}" -f $r[0], $r[1], $r[2]
  if ($old.ContainsKey($r[1])) { "{0,-3} {1,-44} {2}" -f "", "   (was)", $old[$r[1]] }
}
