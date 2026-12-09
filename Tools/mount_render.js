// A quick picture of the dumped ground (Tools/mount_scan.sh) from an eye, without Unreal (2026-12-08, agent terrain): ray-marched
// heightfield, sun-shaded, grass / rock past 50 degrees / snow by height, distance haze. For judging shape and skyline between tries.
//   node Tools/mount_render.js TAG EYES [--proto=peaks.json] [--w=480] [--out=name]
// EYES as -ShotEyes: X_Y_Zabove_yaw_pitch[_sun] joined by +, or a preset: oak (Oak Hill), road, far, east, north, west, all.
// Writes Saved/MountScan/<out>_view.png, the views stacked.
'use strict';
const fs = require('fs'), path = require('path');
const lib = fs.readFileSync(path.join(__dirname, 'mount_profile.js'), 'utf8').split('// ---------------------------------------------------------------- run')[0];
const M = {}; new Function('require', 'process', '__dirname', 'M', lib + '; M.load = load; M.sampler = sampler; M.applyProto = applyProto; M.png = png; M.canvas = canvas;')(require, { argv: [] }, __dirname, M);
const args = process.argv.slice(2).filter(a => !a.startsWith('--'));
const opts = Object.fromEntries(process.argv.slice(2).filter(a => a.startsWith('--')).map(a => { const [k, v] = a.slice(2).split('='); return [k, v ?? '1']; }));
const D = M.load(args[0]);
if (opts.proto) M.applyProto(D, JSON.parse(fs.readFileSync(opts.proto, 'utf8')));
const H = M.sampler(D), [cx, cy] = D.meta.mid, PhiE = D.meta.wayIn, top = D.meta.top;
function aim(x, y, up, tz) { const z = H(x, y) + up; return [x, y, up, Math.atan2(cy - y, cx - x) * 180 / Math.PI, Math.atan2(tz - z, Math.hypot(cx - x, cy - y)) * 180 / Math.PI]; }
const pol = (b, r) => [cx + Math.cos(PhiE + b) * r, cy + Math.sin(PhiE + b) * r];
const oak = D.meta.towns.find(t => t.name === 'Oak Hill');
const presets = {
  oak: () => aim(oak.x, oak.y, 400, 16000), road: () => aim(...pol(0.25, 58000), 12000, 7000), far: () => aim(...pol(-0.5, 92000), 2500, 12000),
  east: () => aim(...pol(Math.PI + 0.3, 46000), 1500, 13000), north: () => aim(...pol(Math.PI / 2, 48000), 600, 16000), west: () => aim(...pol(-Math.PI / 2, 90000), 600, 16000),
};
let eyes = (args[1] || 'all') === 'all' ? Object.keys(presets) : args[1].split('+');
eyes = eyes.map(e => presets[e] ? presets[e]() : e.split('_').map(v => v[0] === 'A' ? { abs: +v.slice(1) } : Number(v)));   // (Z as A12345: absolute cm, as -ShotEyes)
const W = +(opts.w || 480), Hh = Math.round(W * 9 / 16), fov = 70 * Math.PI / 180;
const cv = M.canvas(W, Hh * eyes.length);
const sun = (() => { const az = -2.2, el = 0.75; return [Math.cos(el) * Math.cos(az), Math.cos(el) * Math.sin(az), Math.sin(el)]; })();
eyes.forEach((e, n) => {
  const [ex, ey, up, yaw, pitch] = e; const ez = up.abs !== undefined ? up.abs : H(ex, ey) + up;
  const yw = yaw * Math.PI / 180, pt = pitch * Math.PI / 180;
  const fwd = [Math.cos(pt) * Math.cos(yw), Math.cos(pt) * Math.sin(yw), Math.sin(pt)], right = [-Math.sin(yw), Math.cos(yw), 0];
  const upv = [fwd[1] * right[2] - fwd[2] * right[1], fwd[2] * right[0] - fwd[0] * right[2], fwd[0] * right[1] - fwd[1] * right[0]];
  const t = Math.tan(fov / 2);
  for (let py = 0; py < Hh; ++py) for (let px = 0; px < W; ++px) {
    const sx = (2 * (px + 0.5) / W - 1) * t, sy = (1 - 2 * (py + 0.5) / Hh) * t * Hh / W;
    let d = [fwd[0] + right[0] * sx + upv[0] * sy, fwd[1] + right[1] * sx + upv[1] * sy, fwd[2] + right[2] * sx + upv[2] * sy];
    const l = Math.hypot(...d); d = d.map(v => v / l);
    let r = 100, hit = false, x = 0, y = 0, z = 0, prev = 0;
    while (r < 250000) {
      x = ex + d[0] * r; y = ey + d[1] * r; z = ez + d[2] * r; const g = H(x, y); if (Number.isNaN(g)) break;
      if (z < g) { // refine
        let a = prev, b = r; for (let k = 0; k < 8; ++k) { const m = (a + b) / 2; const gm = H(ex + d[0] * m, ey + d[1] * m); if (ez + d[2] * m < gm) b = m; else a = m; }
        r = b; x = ex + d[0] * r; y = ey + d[1] * r; z = H(x, y); hit = true; break;
      }
      prev = r; r += Math.max(100, r * 0.004);
    }
    let c;
    const skyc = [150 + 60 * (1 - Math.max(0, d[2]) * 3), 185 + 40 * (1 - Math.max(0, d[2]) * 3), 235];
    if (!hit) c = skyc;
    else {
      const s = 150, gx = (H(x + s, y) - H(x - s, y)) / (2 * s), gy = (H(x, y + s) - H(x, y - s)) / (2 * s);
      const nl = Math.hypot(gx, gy, 1), nx = -gx / nl, ny = -gy / nl, nz = 1 / nl;
      const lit = Math.max(0, nx * sun[0] + ny * sun[1] + nz * sun[2]) * 0.8 + 0.25;
      const slope = Math.acos(nz) * 180 / Math.PI;
      let base = z < D.meta.riverLevel + 30 ? [60, 90, 140] : [95, 135, 70];
      if (slope > 48) base = [125, 118, 110];
      const snow = Math.min(1, Math.max(0, (z - 0.667 * top) / (0.17 * top))) * (slope > 55 ? 0.2 : 1);
      base = base.map((v, i) => v * (1 - snow) + [235, 240, 248][i] * snow);
      c = base.map(v => v * lit);
      const fog = 1 - Math.exp(-r / 250000);
      c = c.map((v, i) => v * (1 - fog) + skyc[i] * fog);
    }
    cv.set(px, n * Hh + py, ...c.map(v => Math.max(0, Math.min(255, v))));
  }
  for (let px = 0; px < W; ++px) cv.set(px, n * Hh, 0, 0, 0);
});
const out = path.join(__dirname, '..', 'Saved', 'MountScan', (opts.out || args[0] + (opts.proto ? '_proto' : '')) + '_view.png');
M.png(out, W, Hh * eyes.length, cv.b);
console.log(out);
