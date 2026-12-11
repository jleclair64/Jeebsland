// Mountain bake-off, Claude's sculpt (2026-12-11). Reads the dumped ground Saved/MountScan/base_* and writes the same files as tag
// "claude" (override: --tag=NAME), with Silver Point's mountain re-sculpted. Node only, deterministic (prints a hash of the heights).
//   node Tools/bakeoff_claude.js [--tag=claude] [--noerode]
// Method (Docs/Bakeoff/claude/Notes.md has the plain-words version):
//  1 KEEP map: 1 where the ground must stay (village, road + 30 m, houses, the cliff's ladder sector, the Deeps' mouths, water, the
//    land past the mountain's reach), easing to 0 over a blend band.
//  2 A ridge skeleton: a main summit south of the village (seen whole from Oak Hill and the road, where the old horn hid behind the
//    flat top), aretes running down from it, and the old north horn lowered into a second, blunter peak. Each ridge is a line in
//    space; the ground falls away from it steep at the crest and easing lower down; lines are bent by noise.
//  3 Joined to the old ground by a smooth maximum, then held under a slope cap that grows out from every kept cell (no walls at the
//    blend's edge), instead of two layers fighting.
//  4 Water erosion over the free ground (flow routed down the filled surface, cut = k * area^m * slope) plus scree slip, so gullies,
//    spurs and concave slopes come from one process over old and new ground alike.
//  5 Finish: closed hollows filled to their spill point, needle tips blunted, the 4 m world grid moved by the same amount.
'use strict';
const fs = require('fs'), path = require('path');
const DIR = path.join(__dirname, '..', 'Saved', 'MountScan');
const opts = Object.fromEntries(process.argv.slice(2).filter(a => a.startsWith('--')).map(a => { const [k, v] = a.slice(2).split('='); return [k, v ?? '1']; }));
const TAG = opts.tag || 'claude', SRC = opts.src || 'base';

// ------------------------------------------------------------------ the design (metres; bearings in degrees from the way in, + = north)
const P = {
  summit: { r: +(opts.sr || 186), b: +(opts.sb || -119), z: +(opts.sz || 320) },   // (base's highest point, the old horn, is 322.4 m)
  north:  { r: +(opts.nr || 170), b: +(opts.nb || 105), z: +(opts.nz || 287.4), zCut: 232, squash: 0.3 },   // the old horn (a 322 m needle): squashed, then rebuilt lower and blunter
  // slope caps (rise per metre) out from kept ground
  capVillage: 1.4, capRoad: 1.35, capMouth: 1.6, capFoot: 1.08,
  capFootNorth: 1.7, capRoadNorth: 1.7,   // (the north flank already falls into its ravine at 60 degrees)
  capGorge: 3.0, capPond: 2.4, capCol: 2.3,
  // the col between the village's shoulder and the summit: the Summit Mouth looks into it, and it drains east to the cliff's flank
  col: [[100, -88, 204], [105, -96, 204], [108, -104, 203], [111, -116, 202], [116, -128, 198], [121, -140, 185], [125, -150, 156]],
  erode: { iters: +(opts.iters || 60), k: +(opts.k || 0.003), m: 0.42, thresh: 3.4, deepest: 9, talus: 1.5, talusRock: 2.1, talusCliff: 3.2 },
};
// ridges from the summit: [r, bearing, height] points; drop = a*d + b*(1-exp(-d/L)) off the crest
const RIDGES = [
  { name: 'north buttress', a: 1.05, b: 26, L: 22, pts: [['S'], [156, -121, 258]] },
  { name: 'west arete',     a: 0.92, b: 30, L: 26, pts: [['S'], [196, -110, 282], [216, -102, 248], [250, -98, 204], [296, -98, 152], [345, -96, 96]] },
  { name: 'south arete',    a: 0.92, b: 30, L: 26, pts: [['S'], [208, -124, 284], [240, -130, 240], [282, -128, 186], [330, -131, 124], [372, -129, 76]] },
  { name: 'east spur',      a: 1.10, b: 22, L: 18, pts: [['S'], [184, -131, 286], [196, -140, 240]] },
  { name: 'south-west rib', a: 1.00, b: 22, L: 20, pts: [[214, -114, 262], [258, -113, 208], [308, -111, 146], [352, -110, 92]] },
  { name: 'north shoulder', a: 0.95, b: 20, L: 18, pts: [['N'], [148, 103, 262], [126, 99, 247], [104, 92, 237]] },
  { name: 'north-east rib', a: 1.00, b: 20, L: 16, pts: [['N'], [190, 113, 244], [212, 118, 200]] },
  { name: 'north ridge',    a: 0.95, b: 20, L: 18, pts: [['N'], [200, 100, 258], [230, 95, 228], [262, 92, 198]] },
  { name: 'north-west rib', a: 1.00, b: 18, L: 16, pts: [['N'], [170, 95, 258], [178, 87, 236], [176, 78, 214]] },
];

// ------------------------------------------------------------------ data
const meta = JSON.parse(fs.readFileSync(path.join(DIR, SRC + '_meta.json'), 'utf8'));
const rd = n => { const b = fs.readFileSync(path.join(DIR, SRC + '_' + n)); return b; };
const f32 = b => new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length));
const base = f32(rd('mount.f32')), world = f32(rd('world.f32')), wet = rd('water.u8');
const g = meta.mount, wg = meta.world, NX = g.nx, NY = g.ny, N = NX * NY, ST = g.step;
const [cx, cy] = meta.mid, wi = meta.wayIn, REACH = meta.reach;
const X = i => g.x0 + i * ST, Y = j => g.y0 + j * ST;
const pol = (r, b) => [cx + Math.cos(wi + b * Math.PI / 180) * r * 100, cy + Math.sin(wi + b * Math.PI / 180) * r * 100];
const sstep = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
// noise: hashed value noise, fbm and ridged
const h2 = (i, j, s) => { let n = Math.imul(i, 374761393) ^ Math.imul(j, 668265263) ^ Math.imul(s, 2147483647); n = Math.imul(n ^ (n >>> 13), 1274126177); return ((n ^ (n >>> 16)) >>> 0) / 4294967296; };
const vn = (x, y, s) => { const i = Math.floor(x), j = Math.floor(y), fx = x - i, fy = y - j, u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy); return (h2(i, j, s) * (1 - u) + h2(i + 1, j, s) * u) * (1 - v) + (h2(i, j + 1, s) * (1 - u) + h2(i + 1, j + 1, s) * u) * v; };
const fbm = (x, y, s, oct = 4) => { let a = 0, w = 0.5, t = 0; for (let o = 0; o < oct; ++o) { a += w * vn(x * 0.866 - y * 0.5 + o * 17.3, x * 0.5 + y * 0.866 - o * 9.1, s + o); t += w; x *= 2.03; y *= 2.03; w *= 0.5; } return a / t * 2 - 1; };
const ridged = (x, y, s, oct = 4) => { let a = 0, w = 0.5, t = 0; for (let o = 0; o < oct; ++o) { a += w * (1 - Math.abs(2 * vn(x * 0.94 + y * 0.34 + o * 5.7, -x * 0.34 + y * 0.94 + o * 3.3, s + o) - 1)); t += w; x *= 2.11; y *= 2.11; w *= 0.5; } return a / t; };

// ------------------------------------------------------------------ 1 keep map
const ladders = [[52316, 64847], [49264, 65336], [53713, 67026], [48580, 67512], [49859, 67356], [49227, 68637]];   // (feet, from the base scan's log)
const mouths = [[51455, 66442, 2200, 3600, 3], [55978, 63481, 2200, 3600, 3], [63073, 36870, 2200, 3600, 5], [39890, 23512, 3500, 5000, 5], [43000, 57800, 1900, 3000, 5]];   // x, y, kept whole within, blended out by, class
const roadPts = meta.silverRoad.concat(meta.roads.flat().filter(([x, y]) => x > g.x0 - 5000 && y > g.y0 - 5000 && x < X(NX - 1) + 5000 && y < Y(NY - 1) + 5000));
const SEA = new Uint8Array(N);   // water and the land past the mountain: where every flood starts (as mount_profile.js's pits do)
const K = new Float32Array(N), KCLS = new Uint8Array(N), CLIFFSIDE = new Uint8Array(N);   // CLIFFSIDE: beside the cliff, where new ground may stand as a wall   // class of the strongest keep: 1 village/mouth/house, 2 road, 3 cliff, 4 foot/water
{
  // road distance by a coarse bucket grid
  const B = 4000, bk = new Map(); for (const p of roadPts) { const k = Math.floor(p[0] / B) + ',' + Math.floor(p[1] / B); if (!bk.has(k)) bk.set(k, []); bk.get(k).push(p); }
  const roadD = (x, y) => { let d = 1e9; const a = Math.floor(x / B), b = Math.floor(y / B); for (let u = a - 2; u <= a + 2; ++u) for (let v = b - 2; v <= b + 2; ++v) { const L = bk.get(u + ',' + v); if (L) for (const p of L) { const q = Math.hypot(p[0] - x, p[1] - y); if (q < d) d = q; } } return d; };
  // water, widened by 16 m
  const wetNear = (x, y) => { const i0 = Math.round((x - wg.x0) / wg.step), j0 = Math.round((y - wg.y0) / wg.step); for (let a = -4; a <= 4; ++a) for (let b = -4; b <= 4; ++b) { const i = i0 + a, j = j0 + b; if (i >= 0 && j >= 0 && i < wg.nx && j < wg.ny && wet[i * wg.ny + j] === 1 && a * a + b * b <= 17) return true; } return false; };
  for (let i = 0; i < NX; ++i) for (let j = 0; j < NY; ++j) {
    const k = i * NY + j, x = X(i), y = Y(j), dx = x - cx, dy = y - cy, r = Math.hypot(dx, dy);
    const beta = (((Math.atan2(dy, dx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180, delta = ((beta - 180) % 360 + 540) % 360 - 180;   // delta: from the cliff's middle
    let kk = 0, cls = 0; const put = (v, c) => { if (v > kk) { kk = v; cls = c; } };
    put(1 - sstep(7900, 9700, r), 1);                                                      // village
    put(1 - sstep(3000, 4700, roadD(x, y)), 2);                                            // road and 30 m each side
    for (const [hx, hy, hr] of meta.houses) put(1 - sstep(hr + 900, hr + 2400, Math.hypot(x - hx, y - hy)), 1);
    for (const [mx, my, r0, r1, mc] of mouths) put(1 - sstep(r0, r1, Math.hypot(x - mx, y - my)), mc);
    // the cliff's ladder sector: all six ladders, both cliff mouths, the ledges between
    if (r > 6000) put((1 - sstep(16, 26, delta)) * sstep(-52, -43, delta) * (1 - sstep(23000, 26000, r)), 3);
    for (const [lx, ly] of ladders) put(1 - sstep(2600, 4000, Math.hypot(x - lx, y - ly)), 3);
    put(sstep(REACH - 5500, REACH - 1500, r), 4);                                          // the land around
    if (base[k] < meta.riverLevel + 300 || (base[k] < 1500 && wetNear(x, y))) put(1, 4);   // (the water map also flags an old river bed high on the slope: not water)                       // rivers and lakes
    if (i < 2 || j < 2 || i > NX - 3 || j > NY - 3) put(1, 4);
    { const wi2 = Math.round((x - wg.x0) / wg.step), wj2 = Math.round((y - wg.y0) / wg.step); SEA[k] = (base[k] < meta.riverLevel + 300 || r > REACH - 400 || (base[k] < 1500 && wi2 >= 0 && wj2 >= 0 && wi2 < wg.nx && wj2 < wg.ny && wet[wi2 * wg.ny + wj2] === 1)) ? 1 : 0; }
    K[k] = kk; KCLS[k] = cls; CLIFFSIDE[k] = (delta > -75 && delta < 50 && r > 7000 && r < 27000) ? 1 : 0;
  }
  // big closed hollows of the old ground (the river gorge under the cliff: 2.4 ha) stay as they are
  const { F, to } = fillPits(base, 0, true), seen = new Uint8Array(N);
  for (let k0 = 0; k0 < N; ++k0) { if (seen[k0] || F[k0] - base[k0] < 30) continue; const st = [k0], L = []; seen[k0] = 1; while (st.length) { const c = st.pop(); L.push(c); for (const q of [c - NY, c + NY, c - 1, c + 1]) if (q >= 0 && q < N && !seen[q] && F[q] - base[q] >= 30) { seen[q] = 1; st.push(q); } } if (L.length >= 750) { let lowest = L[0]; for (const c of L) if (base[c] < base[lowest]) lowest = c; const hc = base[lowest] < 1000 ? 6 : 7; for (const c of L) { K[c] = 1; KCLS[c] = hc; }   // (the gorge under the cliff may have walls over it; the pond hollow at the south foot only a 60-degree face)
      // ... and the way its water would leave by (the flood's own path to the edge), with the valley floor, so nothing new dams it
      if (base[lowest] < 6000) for (let c = lowest, guard = 0; c >= 0 && guard < 4000; c = to[c], ++guard) { const ci = Math.floor(c / NY), cj = c % NY; for (let a = -20; a <= 20; ++a) for (let b = -20; b <= 20; ++b) { const u = ci + a, v = cj + b, q = u * NY + v; if (u >= 0 && v >= 0 && u < NX && v < NY && a * a + b * b <= 400 && K[q] < 1 && (a * a + b * b <= 9 || base[q] <= Math.max(base[c], F[c]) + 500)) { K[q] = 1; KCLS[q] = 6; } } } } }   // (and the valley floor beside it: within 40 m and 5 m of its bed)
}

{ const c = new Array(8).fill(0); let part = 0; for (let k = 0; k < N; ++k) { if (K[k] >= 1) ++c[KCLS[k]]; else if (K[k] > 0) ++part; } console.log(`kept whole: village/houses ${c[1]}, road ${c[2]}, cliff ${c[3]}, foot and water ${c[4]}, mouths ${c[5]}, gorge and its way out ${c[6]}, pond hollow ${c[7]} cells; blended ${part}; free ${N - part - c.reduce((a, b) => a + b, 0)}`); }

// ------------------------------------------------------------------ 2 skeleton
const S = P.summit, SXY = pol(S.r, S.b), NXY = pol(P.north.r, P.north.b);
const segs = [];
for (const R of RIDGES) {
  const pts = R.pts.map(p => p[0] === 'S' ? [SXY[0], SXY[1], S.z * 100] : p[0] === 'N' ? [...pol(P.north.r, P.north.b), P.north.z * 100] : [...pol(p[0], p[1]), p[2] * 100]);
  for (let q = 0; q + 1 < pts.length; ++q) segs.push({ R, a: pts[q], b: pts[q + 1], n: segs.length });
}
const T = new Float32Array(N).fill(-1e9), SECT = new Float32Array(N);   // SECT: the two sectors the new peaks may fill (south: between the road and the gorge's valley; north: between the road and the cliff)
for (let i = 0; i < NX; ++i) for (let j = 0; j < NY; ++j) {
  const k = i * NY + j; if (K[k] >= 1) continue;
  let x = X(i), y = Y(j);
  { const beta = (((Math.atan2(y - cy, x - cx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180 + 5 * fbm(x / 6500, y / 6500, 53, 3); const rr = Math.hypot(x - cx, y - cy); SECT[k] = Math.max(sstep(-153, -139, beta) * (1 - sstep(-96, -80, beta)) * sstep(10600, 12200, rr), sstep(64, 78, beta) * (1 - sstep(114, 127, beta))); if (SECT[k] <= 0) continue; }   // (south: only beyond the col)
  // bend space so no crest runs ruler-straight: 90 m and 28 m swirls
  const wx = fbm(x / 9000, y / 9000, 11) * 1500 + fbm(x / 2800, y / 2800, 12) * 450, wy = fbm(x / 9000, y / 9000, 13) * 1500 + fbm(x / 2800, y / 2800, 14) * 450;
  const dS = Math.min(Math.hypot(x - SXY[0], y - SXY[1]), Math.hypot(x - NXY[0], y - NXY[1])), wS = sstep(1500, 7000, dS);   // (none at the two tops themselves)
  x += wx * wS; y += wy * wS;
  const r0 = 700 + 900 * (1 - sstep(1000, 4500, dS));
  let best = -1e9;
  for (const s of segs) {
    const ux = s.b[0] - s.a[0], uy = s.b[1] - s.a[1], L2 = ux * ux + uy * uy;
    const t = Math.min(1, Math.max(0, ((x - s.a[0]) * ux + (y - s.a[1]) * uy) / L2));
    const d = Math.sqrt((x - s.a[0] - ux * t) ** 2 + (y - s.a[1] - uy * t) ** 2 + r0 * r0) / 100 - r0 / 100;   // (crests rounded over 7 m, the two tops over 16 m: no knife edges, no needle tops)
    // the crest rises and dips along its length (never at the summit)
    const along = s.n * 7.31 + t * Math.sqrt(L2) / 4200;
    const crest = s.a[2] + (s.b[2] - s.a[2]) * t + (vn(along, s.n * 3.7, 21) - 0.5) * 1300 * Math.min(1, dS / 6000);
    const R = s.R, z = crest - (R.a * d + R.b * (1 - Math.exp(-d / R.L))) * 100;
    if (z > best) best = z;
  }
  // buttresses and gullies: ridged noise, stronger on high new ground
  {
    const x0 = X(i), y0 = Y(j), dSo = Math.hypot(x0 - SXY[0], y0 - SXY[1]), dNo = Math.hypot(x0 - NXY[0], y0 - NXY[1]), top = dSo < dNo ? SXY : NXY, rho = Math.min(dSo, dNo) / 100;
    const th = Math.atan2(y0 - top[1], x0 - top[0]) + 0.5 * fbm(x0 / 7000, y0 / 7000, 41, 2), tri = v => 1 - Math.abs(2 * (v - Math.floor(v)) - 1);
    const rel = Math.max(0, best - base[k]) / 100;   // how far the new face stands over the old ground here (m)
    const amp = Math.min(22, 0.2 * rho) * Math.min(1, rel / 30);
    const ribs = (tri(th * (dSo < dNo ? 9 : 7) / (2 * Math.PI) + 0.25 * fbm(rho / 55, 3.3, 43, 2)) - 0.62) * amp + (tri(th * (dSo < dNo ? 23 : 19) / (2 * Math.PI) + 0.4 * fbm(rho / 30, 9.1, 47, 2)) - 0.6) * amp * 0.38;
    best += ribs * 100 + (fbm(x0 / 13000, y0 / 13000, 29, 3) * 900 + (ridged(x0 / 5600, y0 / 5600, 31) - 0.6) * (700 + 16 * Math.min(rel, 80)) + (ridged(x0 / 1900, y0 / 1900, 35, 3) - 0.55) * 420) * wS;
  }
  T[k] = best;
}

// ------------------------------------------------------------------ 3 join: the old horn squashed, smooth maximum, slope cap from kept ground
const H = Float32Array.from(base);
{
  const zc = P.north.zCut * 100, [hx, hy] = [66850, 61050];
  for (let i = 0; i < NX; ++i) for (let j = 0; j < NY; ++j) {
    const k = i * NY + j, w = (1 - sstep(9000, 15000, Math.hypot(X(i) - hx, Y(j) - hy))) * (1 - K[k]);
    if (w > 0 && H[k] > zc) H[k] -= w * (H[k] - zc) * (1 - P.north.squash);
  }
  const kk = 900;   // smooth maximum, 9 m wide
  for (let k = 0; k < N; ++k) { if (K[k] >= 1 || T[k] < -1e8) continue; const a = H[k], b = T[k], h = Math.max(kk - Math.abs(a - b), 0) / kk; const m = Math.max(a, b) + h * h * kk * 0.25; H[k] = a + (1 - K[k]) * SECT[k] * (m - a); }
}
// cap: every kept cell lets the ground rise away from it no steeper than its class allows (Dijkstra over 8 neighbours)
function capFrom(cls, slope, line) {
  const C = new Float32Array(N).fill(1e9), heap = [];
  const push = (h, k) => { heap.push([h, k]); let i = heap.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (heap[p][0] <= heap[i][0]) break; [heap[p], heap[i]] = [heap[i], heap[p]]; i = p; } };
  const pop = () => { const t = heap[0], l = heap.pop(); if (heap.length) { heap[0] = l; let i = 0; for (;;) { const a = 2 * i + 1, b = a + 1; let s = i; if (a < heap.length && heap[a][0] < heap[s][0]) s = a; if (b < heap.length && heap[b][0] < heap[s][0]) s = b; if (s === i) break; [heap[s], heap[i]] = [heap[i], heap[s]]; i = s; } } return t; };
  for (let k = 0; k < N; ++k) if (K[k] >= 0.97 && KCLS[k] === cls) { C[k] = base[k]; push(base[k], k); }
  if (line) for (let q = 0; q + 1 < line.length; ++q) { const a = [...pol(line[q][0], line[q][1]), line[q][2] * 100], b = [...pol(line[q + 1][0], line[q + 1][1]), line[q + 1][2] * 100]; for (let t = 0; t <= 1; t += 0.02) { const i0 = Math.round((a[0] + (b[0] - a[0]) * t - g.x0) / ST), j0 = Math.round((a[1] + (b[1] - a[1]) * t - g.y0) / ST), z = Math.fround(a[2] + (b[2] - a[2]) * t); for (let u = -4; u <= 4; ++u) for (let v = -4; v <= 4; ++v) { if (u * u + v * v > 16) continue; const k = (i0 + u) * NY + j0 + v; if (z < C[k]) { C[k] = z; push(z, k); } } } }   // (a floor 16 m wide)
  while (heap.length) {
    const [h, k] = pop(); if (h > C[k]) continue; const i = Math.floor(k / NY), j = k % NY;
    for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) { if (!a && !b) continue; const u = i + a, v = j + b; if (u < 0 || v < 0 || u >= NX || v >= NY) continue; const n = u * NY + v, c = Math.fround(h + slope * ST * (a && b ? 1.4142 : 1)); if (c < C[n]) { C[n] = c; push(c, n); } }
  }
  return C;
}
{
  const caps = [capFrom(1, P.capVillage), capFrom(2, P.capRoad), capFrom(5, P.capMouth), capFrom(4, P.capFoot), capFrom(6, P.capGorge), capFrom(99, P.capCol, P.col), capFrom(7, P.capPond)];
  { const cn = capFrom(4, P.capFootNorth), cr = capFrom(2, P.capRoadNorth); for (let k = 0; k < N; ++k) { const x = X(Math.floor(k / NY)), y = Y(k % NY), beta = (((Math.atan2(y - cy, x - cx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180; if (beta > 40 && beta < 140) { caps[3][k] = cn[k]; caps[1][k] = cr[k]; } } }   // (none from the cliff: it is a wall already)
  const sk = Math.round((SXY[0] - g.x0) / ST) * NY + Math.round((SXY[1] - g.y0) / ST); console.log('cap at the summit: ' + caps.map(c => (c[sk] / 100).toFixed(0)).join(' / ') + ' m (village, road, mouth, foot, gorge, col, pond); old ground ' + (base[sk] / 100).toFixed(0));
  if (opts.dbg) { for (const [dn, de] of [[0, 0], [20, 0], [-20, 0], [0, 20], [0, -20], [40, 0], [-40, 0], [0, 40], [0, -40]]) { const k = Math.round((NXY[0] + dn * 100 - g.x0) / ST) * NY + Math.round((NXY[1] + de * 100 - g.y0) / ST); console.log(`north top +${dn} m north, +${de} m east: caps ` + caps.map(c => (c[k] / 100).toFixed(0)).join(' / ') + `; old ${(base[k] / 100).toFixed(0)}, now ${(H[k] / 100).toFixed(0)}, T ${(T[k] / 100).toFixed(0)}, K ${K[k].toFixed(2)}`); } }
  if (opts.dbg) { const si = Math.round((SXY[0] - g.x0) / ST), sj = Math.round((SXY[1] - g.y0) / ST); const c = {}; let ex = ''; for (let a = -40; a <= 40; ++a) for (let b = -40; b <= 40; ++b) { const k = (si + a) * NY + sj + b; if (K[k] >= 0.97) { c[KCLS[k]] = (c[KCLS[k]] || 0) + 1; if (KCLS[k] === 4 && !ex) ex = `first class 4: ${a} ${b} base ${base[k]} sea ${SEA[k]}`; } } console.log(JSON.stringify(c), ex); }
  if (opts.capmap) {   // what the caps allow, by bearing (rows) and distance (columns), with the class that binds (v village, r road, c cliff, f foot)
    console.log('bearing ' + [90, 110, 130, 150, 170, 190, 210, 240, 270, 300].map(r => String(r).padStart(5)).join(''));
    for (let b = -180; b < 180; b += 10) { let row = String(b).padStart(7) + ' '; for (const r of [90, 110, 130, 150, 170, 190, 210, 240, 270, 300]) { const [x, y] = pol(r, b), k = Math.round((x - g.x0) / ST) * NY + Math.round((y - g.y0) / ST); let m = 1e9, w = 0; caps.forEach((c, q) => { if (c[k] < m) { m = c[k]; w = q; } }); row += K[k] >= 0.97 ? '    .' : (String(Math.round(m / 100)).padStart(4) + 'vrmfgcp'[w]); } console.log(row); }
    process.exit(0);
  }
  let clipped = 0, worst = 0;
  for (let k = 0; k < N; ++k) { const c = Math.max(base[k], Math.min(caps[0][k], caps[1][k], caps[2][k], caps[3][k], caps[4][k], caps[5][k], caps[6][k])); if (H[k] > c) { ++clipped; worst = Math.max(worst, H[k] - c); H[k] = c; } }
  console.log(`cap: ${clipped} cells held down, most ${(worst / 100).toFixed(1)} m`);
}

// kept ground that the new ground has walled in gets its old way out back: a gully along the old ground's own drainage line
function freeKept(tagline) {
  const DBG = {};
  const fb = fillPits(base, 0, true), fh = fillPits(H, 0, true), src = new Float32Array(N).fill(1e9); let n = 0, skipped = 0;
  for (let k = 0; k < N; ++k) {
    if (K[k] < 1 || fh.F[k] - H[k] < 25 || fb.F[k] - base[k] >= 25) continue; ++n;
    if (opts.dbg) { const x = X(Math.floor(k / NY)), y = Y(k % NY), key = Math.round(Math.hypot(x - cx, y - cy) / 2000) * 20 + 'm/' + Math.round((((Math.atan2(y - cy, x - cx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180) / 10 * 10 + 'deg/c' + KCLS[k] + '/z' + Math.round(H[k] / 1000) * 10 + '/pond' + Math.round((fh.F[k] - H[k]) / 1000) * 10; DBG[key] = (DBG[key] || 0) + 1; }
    let level = H[k], worst = 0; const L = []; for (let c = fb.to[k], guard = 0; c >= 0 && guard < 3000; c = fb.to[c], ++guard) { level -= 1; if (H[c] <= level && fh.F[c] - H[c] < 1) break; if (K[c] < 1) { L.push(c, level); worst = Math.max(worst, H[c] - level); } }
    if (worst > 2500) { ++skipped; continue; }   // (never a canyon: say so instead)
    for (let q = 0; q < L.length; q += 2) src[L[q]] = Math.min(src[L[q]], L[q + 1]);
  }
  if (opts.dbg) console.log(JSON.stringify(DBG));
  if (skipped) console.log(`${tagline}: ${skipped} walled-in kept cells would need a cut over 25 m: left`);
  if (!n) return 0;
  // the gully's sides rise at 50 degrees from its bed
  const C = Float32Array.from(src), heap = [];
  const push = (h, k) => { heap.push([h, k]); let i = heap.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (heap[p][0] <= heap[i][0]) break; [heap[p], heap[i]] = [heap[i], heap[p]]; i = p; } };
  const pop = () => { const t = heap[0], l = heap.pop(); if (heap.length) { heap[0] = l; let i = 0; for (;;) { const a = 2 * i + 1, b = a + 1; let s = i; if (a < heap.length && heap[a][0] < heap[s][0]) s = a; if (b < heap.length && heap[b][0] < heap[s][0]) s = b; if (s === i) break; [heap[s], heap[i]] = [heap[i], heap[s]]; i = s; } } return t; };
  for (let k = 0; k < N; ++k) if (C[k] < 1e8) push(C[k], k);
  while (heap.length) { const [h, k] = pop(); if (h > C[k]) continue; const i = Math.floor(k / NY), j = k % NY; for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) { if (!a && !b) continue; const u = i + a, v = j + b; if (u < 1 || v < 1 || u >= NX - 1 || v >= NY - 1) continue; const q = u * NY + v, c = Math.fround(h + 1.2 * ST * (a && b ? 1.4142 : 1)); if (c < C[q] && c < H[q]) { C[q] = c; push(c, q); } } }
  let cut = 0, deep = 0; for (let k = 0; k < N; ++k) if (K[k] < 1 && C[k] < H[k]) { const c = Math.max(C[k], H[k] - 3000); deep = Math.max(deep, H[k] - c); H[k] = c; ++cut; }   // (never more than 30 m off any cell)
  console.log(`${tagline}: ${n} kept cells walled in; ${cut} cells cut, deepest ${(deep / 100).toFixed(1)} m`);
  return n;
}
if (opts.dbg) { const o = {}; for (let k = 0; k < N; ++k) { const d = H[k] - base[k]; if (Math.abs(d) < 300) continue; const x = X(Math.floor(k / NY)), y = Y(k % NY), r = Math.hypot(x - cx, y - cy), b = (((Math.atan2(y - cy, x - cx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180; if (r < 25000 || Math.abs(b) < 140) continue; const key = Math.round(r / 4000) * 40 + '/' + Math.round(b / 10) * 10; o[key] = o[key] || [0, 0, 0]; o[key][0]++; o[key][1] = Math.max(o[key][1], Math.round(d / 100)); o[key][2] = Math.min(o[key][2], Math.round(d / 100)); } console.log('east changes after join', JSON.stringify(o)); }
const topOf = (xy) => { let m = -1e9; const i0 = Math.round((xy[0] - g.x0) / ST), j0 = Math.round((xy[1] - g.y0) / ST); for (let a = -6; a <= 6; ++a) for (let b = -6; b <= 6; ++b) m = Math.max(m, H[(i0 + a) * NY + j0 + b]); return (m / 100).toFixed(1); };
const stage = s => console.log(`  ${s}: south top ${topOf(SXY)} m, north top ${topOf(NXY)} m`);
stage('after the join and caps');
freeKept('way out (after the join)');

// ------------------------------------------------------------------ 4 erosion
function fillPits(A, eps, four) {   // priority flood from the grid's edge; returns the filled surface (each cell at least eps over the one it drains to)
  const F = Float32Array.from(A), done = new Uint8Array(N), heap = [], order = new Int32Array(N), to = new Int32Array(N).fill(-1); let no = 0;
  const push = (h, k) => { heap.push([h, k]); let i = heap.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (heap[p][0] <= heap[i][0]) break; [heap[p], heap[i]] = [heap[i], heap[p]]; i = p; } };
  const pop = () => { const t = heap[0], l = heap.pop(); if (heap.length) { heap[0] = l; let i = 0; for (;;) { const a = 2 * i + 1, b = a + 1; let s = i; if (a < heap.length && heap[a][0] < heap[s][0]) s = a; if (b < heap.length && heap[b][0] < heap[s][0]) s = b; if (s === i) break; [heap[s], heap[i]] = [heap[i], heap[s]]; i = s; } } return t; };
  for (let i = 0; i < NX; ++i) for (let j = 0; j < NY; ++j) { const k = i * NY + j; if (i === 0 || j === 0 || i === NX - 1 || j === NY - 1 || SEA[k]) { done[k] = 1; push(F[k], k); } }
  while (heap.length) {
    const [h, k] = pop(); order[no++] = k; const i = Math.floor(k / NY), j = k % NY;
    for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) { if ((!a && !b) || (four && a && b)) continue; const u = i + a, v = j + b; if (u < 0 || v < 0 || u >= NX || v >= NY) continue; const n = u * NY + v; if (done[n]) continue; done[n] = 1; to[n] = k; if (F[n] < h + eps) F[n] = h + eps; push(F[n], n); }
  }
  return { F, order, to };
}
const H3 = Float32Array.from(H);
const EM = new Float32Array(N);   // 1 on changed ground, easing to 0 about 25 m out
{ const A = new Float32Array(N), B = new Float32Array(N); for (let k = 0; k < N; ++k) A[k] = Math.abs(H3[k] - base[k]) > 100 ? 1 : 0;
  const R = 8; for (let pass = 0; pass < 2; ++pass) { for (let i = 0; i < NX; ++i) { let sum = 0; for (let j = -R; j < NY; ++j) { if (j + R < NY) sum += A[i * NY + j + R]; if (j - R - 1 >= 0) sum -= A[i * NY + j - R - 1]; if (j >= 0) B[i * NY + j] = sum / (2 * R + 1); } } for (let j = 0; j < NY; ++j) { let sum = 0; for (let i = -R; i < NX; ++i) { if (i + R < NX) sum += B[(i + R) * NY + j]; if (i - R - 1 >= 0) sum -= B[(i - R - 1) * NY + j]; if (i >= 0) A[i * NY + j] = sum / (2 * R + 1); } } }
  for (let k = 0; k < N; ++k) { const x = X(Math.floor(k / NY)), y = Y(k % NY); EM[k] = Math.min(1, A[k] * 2.2) * (1 - K[k]) * sstep(600, 2600, Math.min(Math.hypot(x - SXY[0], y - SXY[1]), Math.hypot(x - NXY[0], y - NXY[1]))); } }
if (!opts.noerode) {
  const E = P.erode, area = new Float32Array(N), RT = new Float32Array(N), floor = new Float32Array(N); for (let k = 0; k < N; ++k) floor[k] = Math.min(base[k], H3[k]) - E.deepest * 100 * (1 - K[k]);
  for (let it = 0; it < E.iters; ++it) {
    for (let k = 0; k < N; ++k) RT[k] = H[k] + h2(k % NY, (k / NY) | 0, 77 + it) * 6;   // (3 cm of jitter so rills don't all take the grid's diagonals)
    const { F, order, to } = fillPits(RT, 0.2);
    area.fill(1); for (let q = N - 1; q >= 0; --q) { const k = order[q]; if (to[k] >= 0) area[to[k]] += area[k]; }
    for (let q = 0; q < N; ++q) {   // from the outlets upward, so each cell cuts toward ground that has already moved
      const k = order[q], d = to[k]; if (d < 0 || K[k] >= 1) continue;
      const i = Math.floor(k / NY), j = k % NY, di = Math.floor(d / NY), dj = d % NY, len = ST * ((i !== di && j !== dj) ? 1.4142 : 1);
      const drop = H[k] - H[d]; if (drop <= 0) continue;
      const cut = Math.min(E.k * Math.max(0, Math.pow(area[k], E.m) - E.thresh) * drop / len * ST * 4, drop * 0.45);
      H[k] = Math.max(Math.min(H[k], floor[k]), H[k] - cut * EM[k]);
    }
    // scree slip: anything steeper than the talus angle sheds to its lowest neighbour (rock faces high up stand steeper)
    for (let pass = 0; pass < 2; ++pass) for (let i = 1; i < NX - 1; ++i) for (let j = 1; j < NY - 1; ++j) {
      const k = i * NY + j; if (EM[k] <= 0) continue;
      let lo = k, ll = 1, dm = 0; for (let a = -1; a <= 1; ++a) for (let b = -1; b <= 1; ++b) { if (!a && !b) continue; const n = (i + a) * NY + j + b, l = a && b ? 1.4142 : 1, d = (H[k] - H[n]) / l; if (d > dm) { dm = d; lo = n; ll = l; } }
      const tal = (CLIFFSIDE[k] ? E.talusCliff : H[k] > 25500 ? E.talusRock : E.talus) * ST * ll; const over = H[k] - H[lo] - tal;
      if (over > 0) { const mv = over * 0.35; H[k] -= mv * EM[k]; H[lo] += mv * EM[lo] * 0.5; }
    }
  }
}

stage('after erosion');
// ------------------------------------------------------------------ 5 finish
// needle tips: where a 4 m-sampled top stands 11 m over the ring 12 m out and 19 m over the ring 24 m out, blur it locally until it doesn't
{
  const ring = (i, j, r) => { let s = 0; for (let t = 0; t < 16; ++t) s += H[Math.round(i + r * Math.cos(t * Math.PI / 8)) * NY + Math.round(j + r * Math.sin(t * Math.PI / 8))]; return s / 16; };
  let fixed = 0;
  for (let round = 0; round < 40; ++round) {
    const tips = [];
    for (let i = 14; i < NX - 14; ++i) for (let j = 14; j < NY - 14; ++j) { const k = i * NY + j; if (K[k] > 0.5 || H[k] < 6000) continue; const z = H[k]; if (z - ring(i, j, 6) > 1130 && z - ring(i, j, 12) > 1900) { let top = true; for (let a = -2; a <= 2 && top; ++a) for (let b = -2; b <= 2; ++b) if (H[(i + a) * NY + j + b] > z) { top = false; break; } if (top) tips.push([i, j]); } }
    if (!tips.length) break; fixed = Math.max(fixed, tips.length);
    for (const [ti, tj] of tips) { const zt = H[ti * NY + tj], zc = zt - 1400; for (let a = -8; a <= 8; ++a) for (let b = -8; b <= 8; ++b) { const k = (ti + a) * NY + tj + b, w = 1 - sstep(5, 8.5, Math.hypot(a, b)); if (w > 0 && H[k] > zc && H[k] <= zt && K[k] < 1) H[k] = zc + (H[k] - zc) * (1 - 0.1 * w * (1 - K[k])); } }   // (the top 14 m squeezed by a tenth each round: lower, still a point)
  }
  console.log(`tips blunted: ${fixed}`);
}
stage('after blunting');
// closed hollows: free ground is raised to its spill level (plus a 2 mm/cell fall so water still finds a way)
{
  let n = 0, deep = 0;
  for (let pass = 0; pass < 3; ++pass) { const { F } = fillPits(H, 0.3, true); for (let k = 0; k < N; ++k) { const d = F[k] - H[k]; if (d > 0.5 && K[k] < 1) { if (d > 20 && !pass) { ++n; deep = Math.max(deep, d); } H[k] += d; } } }
  console.log(`hollows filled: ${n} cells, deepest ${(deep / 100).toFixed(1)} m`);
}
freeKept('way out (at the end)');
// never over the water, never changed where kept whole
let changed = 0, up = 0, down = 0, hi = -1e9, hiK = 0, vol = 0;
for (let k = 0; k < N; ++k) { if (K[k] >= 1) H[k] = base[k]; const d = H[k] - base[k]; if (Math.abs(d) > 1) { ++changed; up = Math.max(up, d); down = Math.min(down, d); vol += d * 4e-2; } if (H[k] > hi) { hi = H[k]; hiK = k; } }
// the world grid (4 m) moves by the same amount
const world2 = Float32Array.from(world);
for (let i = 0; i < wg.nx; ++i) for (let j = 0; j < wg.ny; ++j) {
  const gx = (wg.x0 + i * wg.step - g.x0) / ST, gy = (wg.y0 + j * wg.step - g.y0) / ST; if (gx < 0 || gy < 0 || gx > NX - 1.001 || gy > NY - 1.001) continue;
  const a = Math.floor(gx), b = Math.floor(gy), fx = gx - a, fy = gy - b, D = k => H[k] - base[k];
  world2[i * wg.ny + j] += (D(a * NY + b) * (1 - fx) + D((a + 1) * NY + b) * fx) * (1 - fy) + (D(a * NY + b + 1) * (1 - fx) + D((a + 1) * NY + b + 1) * fx) * fy;
}
const out = (n, buf) => fs.writeFileSync(path.join(DIR, TAG + '_' + n), buf);
out('mount.f32', Buffer.from(H.buffer)); out('world.f32', Buffer.from(world2.buffer)); out('water.u8', wet); out('meta.json', fs.readFileSync(path.join(DIR, SRC + '_meta.json')));
// the game's file: the mountain's heights as 16-bit, 1 cm steps from -100 m (little endian, row = i (north), column = j (east)); see Notes.md
if (!opts.nor16) { const r16 = Buffer.alloc(N * 2); for (let k = 0; k < N; ++k) r16.writeUInt16LE(Math.max(0, Math.min(65535, Math.round(H[k] + 10000))), k * 2); fs.writeFileSync(path.join(DIR, TAG + '_SilverSculpt.r16'), r16); }
let hash = 2166136261; for (let k = 0; k < N; ++k) { hash ^= Math.round(H[k]) & 0xffff; hash = Math.imul(hash, 16777619); hash ^= (Math.round(H[k]) >> 16) & 0xffff; hash = Math.imul(hash, 16777619); }
console.log(`bakeoff_claude ${TAG}: ${changed} cells changed (${(changed * 4 / 1e4).toFixed(1)} ha), up to +${(up / 100).toFixed(1)} / ${(down / 100).toFixed(1)} m, +${(vol / 1e6).toFixed(2)} million m3; highest ${(hi / 100).toFixed(1)} m at ${X(Math.floor(hiK / NY))} ${Y(hiK % NY)}; hash=${(hash >>> 0).toString(16)}`);
