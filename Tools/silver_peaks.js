// Silver Point's summit peaks as a sculpted, water-eroded height map (2026-12-08, agent terrain; owner: "make it look AAA and more natural",
// "more like Skyrim for the nature stuff"). The second method: analytic cones (SilverShape.ini Peak lines) drew smooth towers on
// vertical walls. Here the peaks are sculpted as concave pyramids with uneven arêtes and a summit ridge with a saddle, roughened by a
// ridged noise, laid onto the real ground they stand on, then worn by tens of thousands of raindrops (gullies between the arêtes, scree
// fans where they slow), the way World Machine or Gaea do it.
//   1. bash Tools/mount_scan.sh base          (with PeakMap = 1 and no Content/Data/SilverPeaks.r16: the mountain without peaks)
//   2. node Tools/silver_peaks.js base         (writes Content/Data/SilverPeaks.r16 and Saved/MountScan/peaks_<tag> pictures)
//   3. node Tools/mount_render.js base all --peakmap   (a quick look without Unreal), then a scan and pictures in the game.
// Output: 'SPK1', int32 N, int32 Cell (cm), int32 X0, int32 Y0 (world cm of cell 0,0), then N*N uint16 (row = X index), cm over Hb
// (200 cm), 0 where there is no peak. OpenWorld.cpp (SM::PeakH) lays it over the finished mountain by a plain maximum.
// Kept off: the village (and a guard slope from 6 m past its edge), the road's side and 30 m round the road and its houses, the
// ladders' stretch of cliff, and the Deeps' cliff mouths.
'use strict';
const fs = require('fs'), path = require('path');
const DIR = path.join(__dirname, '..', 'Saved', 'MountScan');
const args = process.argv.slice(2).filter(a => !a.startsWith('--'));
const opts = Object.fromEntries(process.argv.slice(2).filter(a => a.startsWith('--')).map(a => { const [k, v] = a.slice(2).split('='); return [k, v ?? '1']; }));
const TAG = args[0] || 'base';
const meta = JSON.parse(fs.readFileSync(path.join(DIR, TAG + '_meta.json'), 'utf8'));
const gb = fs.readFileSync(path.join(DIR, TAG + '_mount.f32'));
const G0 = new Float32Array(gb.buffer, gb.byteOffset, gb.length / 4);
const g = meta.mount, N = g.nx, St = g.step;             // (481 x 481 at 2 m, world-aligned)
const [cx, cy] = meta.mid, PhiE = meta.wayIn, Top = meta.top / 100, Hb = 2;   // metres from here on
const Rs = 74, Cell = St / 100;
const G = Float64Array.from(G0, v => v / 100);

// ---------------------------------------------------------------- the design (bearings in degrees from the way in, + anticlockwise;
// the cliff's middle is 180, the road's side within 75; Oak Hill sees the mountain from about -58, so a peak near +120 stands behind
// the village from there)
const PEAKS = [
  { name: 'summit', b: 106, d: 150, top: +(opts.summit || 170), rb: 100, a3: 0.24, a5: 0.10, ph: 0.7, exp: 0.78 },
  { name: 'shoulder', b: 124, d: 170, top: 70, rb: 70, a3: 0.22, a5: 0.12, ph: 2.3, exp: 0.8 },
  { name: 'tooth', b: -112, d: 116, top: 14, rb: 36, a3: 0.25, a5: 0.10, ph: 4.1, exp: 0.85 },
];
const RIDGES = [{ a: 0, b: 1, sag: 30, rb: 62 }];   // (a summit ridge from the summit to the shoulder, with a saddle)
const GUARD = 2.2;                                   // (m up per m out from 6 m past the village's edge: nothing looms over it)
// (2026-12-09) RAMP: the first 24 m of the guard are a snow slope of RAMPUP m per m (37 degrees, walkable), steepening to GUARD over
// 10 m, so the Summit Mouth sits in a smooth slope instead of at the foot of a 65 degree wall drawn as jagged facets. The mouth is
// searched in the steepest rise by the village, so this MOVES it (to the far side of the top, by the tooth) and the Deeps are laid out
// anew. --ramp=-1: no ramp (the mouth then went 29 m below the village on the cliff's side: worse).
// EDGE: on the cliff's side the peaks rise no faster than this many m per m in from where they are kept off, so their edge there is a
// steep face, never a wall cut along whatever the ground does (the columns along the cliff's ends, when the rule was by raw height).
const RAMP = +(opts.ramp || 24), RAMPUP = +(opts.rampup || 0.75), EDGE = +(opts.edge || 3);
const DETAIL = 7;                                    // (m of ridged noise on the faces)
const DROPS = +(opts.drops || 70000);

// ---------------------------------------------------------------- noise (deterministic, no engine)
function hash(i, j, s) { let h = (i * 374761393 + j * 668265263 + s * 1442695041) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); h ^= h >>> 16; return h; }
function grad(i, j, s, x, y) { const a = (hash(i, j, s) >>> 0) / 4294967296 * Math.PI * 2; return Math.cos(a) * x + Math.sin(a) * y; }
function perlin(x, y, s) {
  const i = Math.floor(x), j = Math.floor(y), fx = x - i, fy = y - j;
  const u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  const a = grad(i, j, s, fx, fy), b = grad(i + 1, j, s, fx - 1, fy), c = grad(i, j + 1, s, fx, fy - 1), d = grad(i + 1, j + 1, s, fx - 1, fy - 1);
  return 1.4 * ((a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v);
}
// ridged multifractal: sharp crests, each octave weighted by the one before (crests branch into smaller crests, never a uniform field)
function ridged(x, y, s) {
  let sum = 0, amp = 0.5, f = 1, w = 1;
  for (let o = 0; o < 4; ++o) {
    // (rotated and offset per octave: no grid lines)
    const c = Math.cos(0.7 * o + 0.3), sn = Math.sin(0.7 * o + 0.3);
    const X = (x * c - y * sn) * f + 17.3 * o, Y = (x * sn + y * c) * f - 9.1 * o;
    let r = 1 - Math.abs(perlin(X, Y, s + o)); r *= r; r *= w; w = Math.min(1, r * 2);
    sum += r * amp; amp *= 0.5; f *= 2.03;
  }
  return sum;   // (0 .. about 1)
}
const smooth = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
const angd = x => ((x + 180) % 360 + 360) % 360 - 180;
const ridgeF = x => 1 - 2 * Math.abs(Math.sin(0.5 * x));

// ---------------------------------------------------------------- where the peaks may go (mask M, 0 .. 1)
const road = meta.silverRoad, houses = meta.houses || [];
// (the Deeps' cliff, summit, road and foot mouths, x y and floor in m, as JEEBDEEP logs them on the mountain without peaks; kept clear
// round the mouth and above its floor less 15 m: the ground far below a cliff mouth may still change)
// (2026-12-09: the Summit Mouth is searched in the peaks' own slope beside the village, so it is not in this list)
const mouths = [[55978, 63481, 140.0], [51455, 66442, 143.4], [63073, 36870, 124.3], [39890, 23512, 34.7]];
// (the ground smoothed over 12 m, for the rule by height below: the cliff's ledges and rubble no longer cut the peaks' edge into shreds)
const Gb = (() => { let a = G; for (let p = 0; p < 2; ++p) { const o = new Float64Array(N * N), r = 6; for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) { let v = 0, n = 0; for (let c = -r; c <= r; ++c) { const y = j + c; if (y >= 0 && y < N) { v += a[i * N + y]; ++n; } } o[i * N + j] = v / n; } const q = new Float64Array(N * N); for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) { let v = 0, n = 0; for (let c = -r; c <= r; ++c) { const x = i + c; if (x >= 0 && x < N) { v += o[x * N + j]; ++n; } } q[i * N + j] = v / n; } a = q; } return a; })();
const M = new Float64Array(N * N), T = new Float64Array(N * N), W = new Float64Array(N * N), MC = new Float64Array(N * N);
const X = i => g.x0 + i * St, Y = j => g.y0 + j * St;
// a coarse bucket of road points for the distance
const RB = new Map(); const rk = (x, y) => Math.floor(x / 4000) + ',' + Math.floor(y / 4000);
for (const p of road) { const k = rk(p[0], p[1]); if (!RB.has(k)) RB.set(k, []); RB.get(k).push(p); }
function roadDist(x, y) {
  let best = 1e9; const bx = Math.floor(x / 4000), by = Math.floor(y / 4000);
  for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) for (const p of RB.get((bx + a) + ',' + (by + b)) || []) best = Math.min(best, Math.hypot(p[0] - x, p[1] - y));
  return best / 100;
}
for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
  const x = X(i), y = Y(j), R = Math.hypot(x - cx, y - cy) / 100;
  const deg = angd((Math.atan2(y - cy, x - cx) - PhiE) * 180 / Math.PI);
  let m = smooth(Rs + 6, Rs + 16, R);
  m *= smooth(72, 88, Math.abs(deg));                                // (the road's side)
  let mc = smooth(30, 46, Math.abs(angd(deg - 180)));
  m *= mc;                    // (the ladders' stretch of cliff; 2026-12-09: was 25-33, the peaks stood in among the cliff's ledges)
  m *= smooth(28, 42, roadDist(x, y));
  // (the road's houses keep their hillside: the first try stood a crag wall right behind the wizard's house)
  for (const h of houses) m *= smooth(45, 70, Math.hypot(h[0] - x, h[1] - y) / 100);
  // (the cliff's side: the peaks stop at the ground 70-100 m up, so the trench at the cliff's foot keeps its way out; the first try
  // dammed it into an 87 m pit and its hollow fill buried a cave mouth)
  if (Math.abs(angd(deg - 180)) < 62) { const q = smooth(+(opts.lo || 30), +(opts.lo || 30) + 30, Gb[i * N + j]); m *= q; mc *= q; }
  MC[i * N + j] = mc;   // (the cliff-side rules alone: EDGE is measured from their edge)
  for (const [mx, my, mz] of mouths) m *= 1 - (1 - smooth(22, 36, Math.hypot(x - mx, y - my) / 100)) * smooth(mz - 25, mz - 15, G[i * N + j]);
  m *= 1 - smooth(N * Cell / 2 - 60, N * Cell / 2 - 20, Math.max(Math.abs(x - cx), Math.abs(y - cy)) / 100);   // (the map's edge)
  M[i * N + j] = m;
}

// how far in from the mask's edge each cell is (m; a two-pass chamfer)
const ED = new Float64Array(N * N);
{
  for (let k = 0; k < N * N; ++k) ED[k] = MC[k] <= 0.01 ? 0 : 1e9;
  const a = Cell, b = Cell * Math.SQRT2;
  for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) { const k = i * N + j; ED[k] = Math.min(ED[k], ED[k - N] + a, ED[k - 1] + a, ED[k - N - 1] + b, ED[k - N + 1] + b); }
  for (let i = N - 2; i > 0; --i) for (let j = N - 2; j > 0; --j) { const k = i * N + j; ED[k] = Math.min(ED[k], ED[k + N] + a, ED[k + 1] + a, ED[k + N + 1] + b, ED[k + N - 1] + b); }
}
const GT = [0]; for (let d = 1; d <= 700; ++d) GT.push(GT[d - 1] + (RAMP > 0 ? RAMPUP + (GUARD - RAMPUP) * smooth(RAMP - 5, RAMP + 5, d - 0.5) : GUARD));
const guard = d => { if (d <= 0) return 0; const i = Math.min(699, Math.floor(d)); return GT[i] + (GT[i + 1] - GT[i]) * (d - i); };

// ---------------------------------------------------------------- the sculpt
const pos = p => { const b = PhiE + p.b * Math.PI / 180; return [cx + Math.cos(b) * p.d * 100, cy + Math.sin(b) * p.d * 100]; };
const P = PEAKS.map(p => ({ ...p, xy: pos(p), z: Top + p.top }));
function pyramid(p, x, y) {
  const dx = (x - p.xy[0]) / 100, dy = (y - p.xy[1]) / 100, d = Math.hypot(dx, dy);
  // (arêtes: three or five uneven crests round the top, wandering as they run down)
  const av = Math.atan2(dy, dx) + 0.35 * perlin(d / 45, p.ph, 71) + 0.12 * perlin(dx / 30, dy / 30, 73);
  const lobe = Math.max(0.55, 1 - p.a3 * ridgeF(3 * av + p.ph) - p.a5 * ridgeF(5 * av + 1.7 * p.ph) + 0.06 * Math.cos(av - p.ph));
  const de = d * lobe;
  return { h: p.z - p.top * Math.pow(de / p.rb, p.exp) * 1.0 - (de > p.rb ? 0.9 * (de - p.rb) : 0), crest: 1 - lobe };
}
function ridgeLine(r, x, y) {
  const A = P[r.a], B = P[r.b];
  const ax = A.xy[0], ay = A.xy[1], bx = B.xy[0], by = B.xy[1];
  const vx = bx - ax, vy = by - ay, L2 = vx * vx + vy * vy;
  const t = Math.min(1, Math.max(0, ((x - ax) * vx + (y - ay) * vy) / L2));
  // (the crest wanders sideways a little and its saddle sits off-centre)
  const off = 900 * perlin(t * 3.1, 5.5, 81);
  const nx = -vy / Math.sqrt(L2), ny = vx / Math.sqrt(L2);
  const qx = ax + vx * t + nx * off, qy = ay + vy * t + ny * off;
  const d = Math.hypot(x - qx, y - qy) / 100;
  const zc = A.z + (B.z - A.z) * t - r.sag * Math.sin(Math.PI * Math.pow(t, 0.8)) - 6 * perlin(t * 7, 1.3, 83);
  const lift = zc - Top;
  return zc - lift * Math.pow(d / r.rb, 0.8) - (d > r.rb ? 0.9 * (d - r.rb) : 0);
}
let mx = 0;
for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
  const k = i * N + j; if (M[k] <= 0) { T[k] = -1e9; continue; }
  const x = X(i), y = Y(j);
  let h = -1e9;
  for (const p of P) h = Math.max(h, pyramid(p, x, y).h);
  for (const r of RIDGES) h = Math.max(h, ridgeLine(r, x, y));
  // (the faces roughened: a ridged noise, strongest where the peak stands highest over the ground under it; buttresses and ribs)
  const over = h - G[k], wr = smooth(0, 35, over);
  h += wr * DETAIL * (ridged(x / 7000, y / 7000, 91) - 0.42) + wr * 3 * perlin(x / 1300, y / 1300, 95);
  const R = Math.hypot(x - cx, y - cy) / 100;
  h = Math.min(h, Top + guard(R - Rs - 6));
  T[k] = h; mx = Math.max(mx, h);
}
// laid onto the ground: a soft maximum 8 m wide (the peak grows out of the slope), then faded by the mask
const S = new Float64Array(N * N);
for (let k = 0; k < N * N; ++k) {
  const a = G[k], b = T[k];
  const kk = 8, sm = Math.max(a, b) + 0.25 * Math.max(kk - Math.abs(a - b), 0) ** 2 / kk;
  S[k] = Math.min(a + M[k] * (sm - a), a + EDGE * ED[k]);
}

// ---------------------------------------------------------------- the rain (particle erosion, after Hans Beyer / Sebastian Lague)
function erode(H, drops, seed) {
  const R = 2, brush = []; let wsum = 0;
  for (let a = -R; a <= R; ++a) for (let b = -R; b <= R; ++b) { const d = Math.hypot(a, b); if (d <= R) { const w = R - d + 0.5; brush.push([a, b, w]); wsum += w; } }
  for (const b of brush) b[2] /= wsum;
  const inertia = 0.06, capF = 2.2, minCap = 0.02, depo = 0.25, eros = 0.22, evap = 0.025, grav = 9.8, maxStep = 80;
  let rs = seed >>> 0; const rnd = () => (rs = (Math.imul(rs, 1664525) + 1013904223) >>> 0) / 4294967296;
  const hg = (x, y) => {
    const i = Math.floor(x), j = Math.floor(y), u = x - i, v = y - j, k = i * N + j;
    const a = H[k], b = H[k + N], c = H[k + 1], d = H[k + N + 1];
    return [a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v, ((b - a) * (1 - v) + (d - c) * v) / Cell, ((c - a) * (1 - u) + (d - b) * u) / Cell];
  };
  // (the drops fall on the peaks only: where the sculpt stands over the ground)
  const spawn = []; for (let k = 0; k < N * N; ++k) if (M[k] > 0.5 && S[k] - G[k] > 3) spawn.push(k);
  let removed = 0, laid = 0;
  for (let n = 0; n < drops; ++n) {
    const k0 = spawn[Math.floor(rnd() * spawn.length)];
    let x = Math.floor(k0 / N) + rnd(), y = (k0 % N) + rnd(), dx = 0, dy = 0, sp = 1, wa = 1, sed = 0;
    for (let s = 0; s < maxStep; ++s) {
      const i = Math.floor(x), j = Math.floor(y), u = x - i, v = y - j;
      const [h, gx, gy] = hg(x, y);
      dx = dx * inertia - gx * (1 - inertia); dy = dy * inertia - gy * (1 - inertia);
      const l = Math.hypot(dx, dy); if (l < 1e-6) break; dx /= l; dy /= l;
      const nx = x + dx, ny = y + dy;
      if (nx < 2 || ny < 2 || nx >= N - 3 || ny >= N - 3) break;
      const dh = hg(nx, ny)[0] - h;
      const cap = Math.max(-dh / Cell * sp * wa * capF, minCap);
      const k = i * N + j;
      if (sed > cap || dh > 0) {
        const amt = dh > 0 ? Math.min(dh, sed) : (sed - cap) * depo;
        sed -= amt; laid += amt;
        H[k] += amt * (1 - u) * (1 - v) * M[k]; H[k + N] += amt * u * (1 - v) * M[k + N]; H[k + 1] += amt * (1 - u) * v * M[k + 1]; H[k + N + 1] += amt * u * v * M[k + N + 1];
      } else {
        const amt = Math.min((cap - sed) * eros, -dh);
        for (const [a, b, w] of brush) {
          const q = (i + a) * N + (j + b); const e = Math.min(H[q] - G[q] > 0 ? amt * w * M[q] : 0, Math.max(H[q] - G[q], 0));   // (never below the ground the peak stands on)
          H[q] -= e; sed += e; removed += e;
        }
      }
      sp = Math.sqrt(Math.max(0, sp * sp - dh * grav / Cell * 0.3)); sp = Math.min(sp, 6);
      wa *= 1 - evap; x = nx; y = ny;
    }
  }
  return { removed, laid };
}
const t0 = Date.now();
const E = Float64Array.from(S);
const er = erode(E, DROPS, 20261208);
// (a light settling: loose stuff over 38 degrees slides, only where the rain laid it down, so fans form and the rock stays sharp)
const tal = Math.tan(38 * Math.PI / 180) * Cell;
for (let it = 0; it < 12; ++it)
  for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) {
    const k = i * N + j; const loose = E[k] - S[k]; if (loose <= 0.05 || M[k] <= 0) continue;
    for (const q of [k + 1, k - 1, k + N, k - N]) { const dz = E[k] - E[q] - tal; if (dz > 0) { const mv = Math.min(dz * 0.25, E[k] - S[k]); if (mv > 0 && M[q] > 0) { E[k] -= mv; E[q] += mv; } } }
  }

// (no needles: a point standing over all eight neighbours by more than 1.2 m comes down to 1.2 m over the highest; then a light
// slide past 72 degrees, so no face overhangs its 2 m cells)
for (let it = 0; it < 3; ++it)
  for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) {
    const k = i * N + j; if (M[k] <= 0) continue;
    let hi = -1e9; for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) if (a || b) hi = Math.max(hi, E[k + a * N + b]);
    if (E[k] > hi + 1.2) E[k] = Math.max(G[k], hi + 1.2);
  }
const tal2 = Math.tan(72 * Math.PI / 180) * Cell;
for (let it = 0; it < 6; ++it)
  for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) {
    const k = i * N + j; if (M[k] <= 0 || E[k] <= G[k]) continue;
    for (const q of [k + 1, k - 1, k + N, k - N]) { const dz = E[k] - E[q] - tal2; if (dz > 0 && M[q] > 0) { const mv = Math.min(dz * 0.5, E[k] - G[k]); E[k] -= mv; E[q] += mv; } }
  }

// (2026-12-09: no fins or pillars: the same wear as the mountain under the peaks gets (OpenWorld.cpp, SilverShape.ini Wear), gentler: an
// opening by a cone of FINSLOPE over FINR m. A crest thinner than twice FINR with sides steeper than that comes down to a ridge of that
// slope; pyramids, arêtes and walls stay. The rain had cut the arêtes of the small peaks into rows of teeth.)
const FINSLOPE = +(opts.finslope || 2.4), FINR = +(opts.finr || 10);
if (FINSLOPE > 0) {
  const r = Math.round(FINR / Cell), offs = [];
  for (let a = -r; a <= r; ++a) for (let b = -r; b <= r; ++b) { const d = Math.hypot(a, b) * Cell; if (d <= FINR + 0.01) offs.push([a, b, d * FINSLOPE]); }
  const pass = (src, lo) => { const o = Float64Array.from(src); for (let i = r; i < N - r; ++i) for (let j = r; j < N - r; ++j) { let v = lo ? 1e9 : -1e9; for (const [a, b, w] of offs) { const q = src[(i + a) * N + j + b] + (lo ? w : -w); if (lo ? q < v : q > v) v = q; } o[i * N + j] = v; } return o; };
  const op = pass(pass(E, true), false); let cut = 0, most = 0;
  // (not on the summit and its ridge to the shoulder, FINHERO m round them: the one bold jagged crest is meant)
  const FINHERO = +(opts.finhero || 70), A = P[0].xy, B = P[1].xy, hero = k => { const x = X(Math.floor(k / N)), y = Y(k % N), vx = B[0] - A[0], vy = B[1] - A[1]; const t = Math.min(1, Math.max(0, ((x - A[0]) * vx + (y - A[1]) * vy) / (vx * vx + vy * vy))); return smooth(FINHERO, FINHERO + 40, Math.hypot(x - A[0] - vx * t, y - A[1] - vy * t) / 100); };
  for (let k = 0; k < N * N; ++k) { if (M[k] <= 0) continue; const z = Math.max(G[k], E[k] + M[k] * hero(k) * (op[k] - E[k])); if (E[k] - z > 1) { ++cut; most = Math.max(most, E[k] - z); } E[k] = z; }
  console.log(`fins: ${cut} cells cut by 1 m+, most ${most.toFixed(1)} m`);
}

// (no new hollows: a peak can close a basin against the cliff (an 87 m deep one on the first try). A priority flood from the map's
// edge raises every closed hollow inside the mask to its spill level plus a 1.5% fall, so it drains like a cirque's floor; cells
// outside the mask take part at their own height, never raised)
{
  const F = Float64Array.from(E), done = new Uint8Array(N * N), heap = [];
  const push = (h, k) => { heap.push([h, k]); let c = heap.length - 1; while (c > 0) { const p = (c - 1) >> 1; if (heap[p][0] <= heap[c][0]) break; [heap[p], heap[c]] = [heap[c], heap[p]]; c = p; } };
  const pop = () => { const top = heap[0], last = heap.pop(); if (heap.length) { heap[0] = last; let c = 0; for (;;) { const l = 2 * c + 1, r = l + 1; let m = c; if (l < heap.length && heap[l][0] < heap[m][0]) m = l; if (r < heap.length && heap[r][0] < heap[m][0]) m = r; if (m === c) break; [heap[m], heap[c]] = [heap[c], heap[m]]; c = m; } } return top; };
  for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) if (i === 0 || j === 0 || i === N - 1 || j === N - 1) { done[i * N + j] = 1; push(F[i * N + j], i * N + j); }
  while (heap.length) {
    const [h, k] = pop(); const i = Math.floor(k / N), j = k % N;
    for (const q of [i > 0 ? k - N : -1, i < N - 1 ? k + N : -1, j > 0 ? k - 1 : -1, j < N - 1 ? k + 1 : -1]) {
      if (q < 0 || done[q]) continue; done[q] = 1;
      if (F[q] < h + 0.03) F[q] = h + 0.03;
      push(F[q], q);
    }
  }
  let raised = 0, deep = 0;
  for (let k = 0; k < N * N; ++k) if (F[k] - E[k] > 0.15 && M[k] > 0) { deep = Math.max(deep, F[k] - E[k]); E[k] += (F[k] - E[k]) * M[k]; ++raised; }
  console.log(`hollows: ${raised} cells raised, deepest ${deep.toFixed(1)} m`);
}

// (and nothing rises in front of a mouth: within 25-40 m of one, the ground stays under its floor less 10 m, or where it was)
for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
  const k = i * N + j;
  for (const [mx, my, mz] of mouths) {
    const w = 1 - smooth(25, 40, Math.hypot(X(i) - mx, Y(j) - my) / 100); if (w <= 0) continue;
    const cap = Math.max(G[k], mz - 10); if (E[k] > cap) E[k] -= (E[k] - cap) * w;
  }
}

// ---------------------------------------------------------------- write
const out = Buffer.alloc(20 + N * N * 2);
out.write('SPK1', 0, 'ascii'); out.writeInt32LE(N, 4); out.writeInt32LE(St, 8); out.writeInt32LE(g.x0, 12); out.writeInt32LE(g.y0, 16);
let cells = 0, top = 0, maxOver = 0, slope60 = 0;
for (let k = 0; k < N * N; ++k) {
  const over = E[k] - G[k];
  let v = 0;
  if (M[k] > 0 && over > 0.3) { v = Math.max(1, Math.min(65535, Math.round((E[k] - Hb) * 100))); ++cells; top = Math.max(top, E[k]); maxOver = Math.max(maxOver, over); }
  out.writeUInt16LE(v, 20 + 2 * k);
}
for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) {
  const k = i * N + j; if (E[k] - G[k] <= 0.3) continue;
  const s = Math.atan(Math.hypot(E[k + N] - E[k - N], E[k + 1] - E[k - 1]) / (2 * Cell)) * 180 / Math.PI; if (s > 60) ++slope60;
}
const file = opts.out || path.join(__dirname, '..', 'Content', 'Data', 'SilverPeaks.r16');
fs.writeFileSync(file, out);
// the result as a scan the other tools can read: <TAG>pk_*
const pk = TAG + 'pk';
fs.writeFileSync(path.join(DIR, pk + '_mount.f32'), Buffer.from(Float32Array.from(E, v => v * 100).buffer));
for (const n of ['world.f32', 'water.u8']) fs.copyFileSync(path.join(DIR, TAG + '_' + n), path.join(DIR, pk + '_' + n));
fs.writeFileSync(path.join(DIR, pk + '_meta.json'), JSON.stringify(meta));
console.log(`SilverPeaks.r16: ${cells} cells of 2 m over the ground (${(cells * 4 / 1e4).toFixed(1)} ha), top ${top.toFixed(1)} m (${(top - Top).toFixed(0)} over the village), up to ${maxOver.toFixed(0)} m over the ground; ${slope60} cells over 60 deg; rain: ${DROPS} drops wore away ${er.removed.toFixed(0)} m3/4 and laid ${er.laid.toFixed(0)}; ${Date.now() - t0} ms; preview scan '${pk}'`);
