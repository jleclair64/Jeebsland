// Terrain shape check from numbers, not pictures (2026-12-08, agent terrain). Reads the ground heights Tools/mount_scan.sh dumped
// (Saved/MountScan/TAG_*) and writes Saved/MountScan/TAG_report.txt plus pictures:
//   TAG_sil.png    the mountain's silhouette from each viewpoint (black; grey: BEFORE's), with the village's level as a line
//   TAG_mount.png  Silver Point's mountain from above, north up: hillshade, road white, houses yellow, pits magenta, benches cyan
//   TAG_world.png  the whole map from above: plateaus cyan, same-size bump fields yellow, spires red, pits magenta
// Measures: per viewpoint the top's width (W90/W50: how much of the silhouette's width stays in its top tenth; a cone ~0.15-0.25,
// a dome ~0.4, a mesa 0.6+), the longest flat stretch of the skyline in the top fifth (m), the highest point over the village;
// over the mountain: flat area near the top, step banding (benches between sheer risers along radial profiles; how well bench heights
// line up round the cliff, 1 = random, big = rings), pits (closed hollows deeper than 0.3 m); over the map: raised flat plateaus,
// fields of same-size bumps, spires.
//   node Tools/mount_profile.js TAG [BEFORE_TAG] [--proto=peaks.json]
// --proto adds trial peaks (the same formula as SM::Peaks in OpenWorld.cpp, without its noise) to TAG's mountain before measuring.
'use strict';
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const DIR = path.join(__dirname, '..', 'Saved', 'MountScan');
const args = process.argv.slice(2).filter(a => !a.startsWith('--'));
const opts = Object.fromEntries(process.argv.slice(2).filter(a => a.startsWith('--')).map(a => { const [k, v] = a.slice(2).split('='); return [k, v ?? '1']; }));
const TAG = args[0] || 'scan', BEFORE = args[1];
const OUT = opts.out || TAG + (opts.proto ? '_proto' : '');

// ---------------------------------------------------------------- data
function load(tag) {
  const meta = JSON.parse(fs.readFileSync(path.join(DIR, tag + '_meta.json'), 'utf8'));
  const f32 = n => { const b = fs.readFileSync(path.join(DIR, tag + '_' + n + '.f32')); return new Float32Array(b.buffer, b.byteOffset, b.length / 4); };
  const D = { meta, world: f32('world'), mount: f32('mount'), wet: fs.readFileSync(path.join(DIR, tag + '_water.u8')) };
  D.mount = Float32Array.from(D.mount);
  return D;
}
function sampler(D) {
  const w = D.meta.world, m = D.meta.mount;
  const bil = (A, g, x, y) => {
    const gx = (x - g.x0) / g.step, gy = (y - g.y0) / g.step;
    if (gx < 0 || gy < 0 || gx > g.nx - 1.001 || gy > g.ny - 1.001) return NaN;
    const i = Math.floor(gx), j = Math.floor(gy), fx = gx - i, fy = gy - j;
    const a = A[i * g.ny + j], b = A[(i + 1) * g.ny + j], c = A[i * g.ny + j + 1], d = A[(i + 1) * g.ny + j + 1];
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
  };
  return (x, y) => { const v = bil(D.mount, m, x, y); return Number.isNaN(v) ? bil(D.world, w, x, y) : v; };
}
function wetAt(D, x, y) { const w = D.meta.world; const i = Math.round((x - w.x0) / w.step), j = Math.round((y - w.y0) / w.step); return i >= 0 && j >= 0 && i < w.nx && j < w.ny && D.wet[i * w.ny + j] === 1; }

// ---------------------------------------------------------------- trial peaks (the C++ formula, noise left out)
function applyProto(D, rows) {
  const m = D.meta.mount, [cx, cy] = D.meta.mid, top = D.meta.top, Rs = 7400;
  for (const p of rows) {
    const b = D.meta.wayIn + p.bearing * Math.PI / 180;
    const px = cx + Math.cos(b) * p.dist * 100, py = cy + Math.sin(b) * p.dist * 100;
    const Z = top + p.top * 100, Rb = p.base * 100, Drop = p.drop * 100;
    for (let i = 0; i < m.nx; ++i) for (let j = 0; j < m.ny; ++j) {
      const x = m.x0 + i * m.step, y = m.y0 + j * m.step, dx = x - px, dy = y - py;
      const d = Math.hypot(dx, dy); if (d > 40000) continue;
      const ridge = x => 1 - 2 * Math.abs(Math.sin(0.5 * x));
      const av = Math.atan2(dy, dx) - b + 0.3 * d / Rb;
      const lobe = Math.max(0.25, 1 - p.a1 * Math.cos(av) - p.a3 * ridge(3 * av + p.ph) - p.a5 * ridge(5 * av + 1.7 * p.ph));
      const de = d * lobe;
      const ex = de < Rb ? p.exp : (p.exp2 ?? p.exp); let h = Z - Drop * Math.pow(de / Rb, ex);
      const R = Math.hypot(x - cx, y - cy);
      h = Math.min(h, top + p.guard * Math.max(0, R - Rs - 600));
      const k = i * m.ny + j, g = D.mount[k], kk = 600; const sm = Math.min(1, Math.max(0, (R - Rs - 600) / 900)); D.mount[k] = Math.max(g, h) + sm * 0.25 * Math.max(kk - Math.abs(g - h), 0) ** 2 / kk;
    }
  }
}

// ---------------------------------------------------------------- PNG
const CRC = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; ++n) { let c = n; for (let k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
function crc32(b) { let c = 0xffffffff; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; }
function png(file, W, H, rgb) {
  const raw = Buffer.alloc((W * 3 + 1) * H);
  for (let y = 0; y < H; ++y) { raw[y * (W * 3 + 1)] = 0; rgb.copy ? rgb.copy(raw, y * (W * 3 + 1) + 1, y * W * 3, (y + 1) * W * 3) : raw.set(rgb.subarray(y * W * 3, (y + 1) * W * 3), y * (W * 3 + 1) + 1); }
  const chunk = (type, data) => { const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([len, td, c]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(W, 0); ihdr.writeUInt32BE(H, 4); ihdr[8] = 8; ihdr[9] = 2;
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
}
function canvas(W, H, bg = 255) { const b = Buffer.alloc(W * H * 3, bg); return { W, H, b, set(x, y, r, g, bl) { x = Math.round(x); y = Math.round(y); if (x < 0 || y < 0 || x >= W || y >= H) return; const k = (y * W + x) * 3; b[k] = r; b[k + 1] = g; b[k + 2] = bl; } }; }

// ---------------------------------------------------------------- measures
function slopeGrid(A, g) {
  const S = new Float32Array(g.nx * g.ny);
  for (let i = 1; i < g.nx - 1; ++i) for (let j = 1; j < g.ny - 1; ++j) {
    const gx = (A[(i + 1) * g.ny + j] - A[(i - 1) * g.ny + j]) / (2 * g.step), gy = (A[i * g.ny + j + 1] - A[i * g.ny + j - 1]) / (2 * g.step);
    S[i * g.ny + j] = Math.atan(Math.hypot(gx, gy)) * 180 / Math.PI;
  }
  return S;
}
// closed hollows: priority flood, then group the raised cells
function pits(A, g, skip, minDepth = 30) {
  const N = g.nx * g.ny, F = Float32Array.from(A), done = new Uint8Array(N);
  const heap = []; const push = (k, h) => { heap.push([h, k]); let i = heap.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (heap[p][0] <= heap[i][0]) break; [heap[p], heap[i]] = [heap[i], heap[p]]; i = p; } };
  const pop = () => { const t = heap[0], l = heap.pop(); if (heap.length) { heap[0] = l; let i = 0; for (;;) { const a = 2 * i + 1, b = a + 1; let s = i; if (a < heap.length && heap[a][0] < heap[s][0]) s = a; if (b < heap.length && heap[b][0] < heap[s][0]) s = b; if (s === i) break; [heap[s], heap[i]] = [heap[i], heap[s]]; i = s; } } return t; };
  for (let i = 0; i < g.nx; ++i) for (let j = 0; j < g.ny; ++j) { const k = i * g.ny + j; if (i === 0 || j === 0 || i === g.nx - 1 || j === g.ny - 1 || skip(k)) { done[k] = 1; push(k, F[k]); } }
  while (heap.length) {
    const [h, k] = pop(); const i = Math.floor(k / g.ny), j = k % g.ny;
    for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const a = i + di, b = j + dj; if (a < 0 || b < 0 || a >= g.nx || b >= g.ny) continue;
      const n = a * g.ny + b; if (done[n]) continue; done[n] = 1;
      if (F[n] < h) F[n] = h; push(n, F[n]);
    }
  }
  const seen = new Uint8Array(N), out = [];
  for (let k = 0; k < N; ++k) {
    if (seen[k] || F[k] - A[k] < minDepth) continue;
    const st = [k]; seen[k] = 1; let n = 0, dmax = 0, kx = k, sx = 0, sy = 0;
    while (st.length) { const c = st.pop(); ++n; const dd = F[c] - A[c]; if (dd > dmax) { dmax = dd; kx = c; } const i = Math.floor(c / g.ny), j = c % g.ny; sx += i; sy += j;
      for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { const a = i + di, b = j + dj; if (a < 0 || b < 0 || a >= g.nx || b >= g.ny) continue; const q = a * g.ny + b; if (!seen[q] && F[q] - A[q] >= minDepth) { seen[q] = 1; st.push(q); } } }
    out.push({ k: kx, n, area: n * g.step * g.step / 1e4, depth: dmax, x: g.x0 + Math.floor(kx / g.ny) * g.step, y: g.y0 + (kx % g.ny) * g.step, z: A[kx] });
  }
  out.sort((a, b) => b.depth * Math.sqrt(b.area) - a.depth * Math.sqrt(a.area));
  return { list: out, fill: F };
}

function silhouette(D, H, eye, opts2 = {}) {
  const [cx, cy] = D.meta.mid, reach = D.meta.reach;
  const ez = H(eye[0], eye[1]) + (eye[2] ?? 170);
  const dist = Math.hypot(cx - eye[0], cy - eye[1]), az0 = Math.atan2(cy - eye[1], cx - eye[0]);
  const half = Math.asin(Math.min(1, reach / dist)) + 0.02, dA = 0.0008;
  const out = [];
  for (let a = -half; a <= half; a += dA) {
    const az = az0 + a, ux = Math.cos(az), uy = Math.sin(az);
    let best = -1e9, bestM = -1e9, inM = false, bx = 0, bz = 0;
    for (let r = 3000; r < dist + reach + 2000; r += r < dist - reach ? 600 : 200) {
      const x = eye[0] + ux * r, y = eye[1] + uy * r, z = H(x, y); if (Number.isNaN(z)) break;
      const t = (z - ez) / r;
      if (Math.hypot(x - cx, y - cy) < reach) { inM = true; if (t > bestM) { bestM = t; bx = r * Math.sin(a); bz = z; } }
      else if (t > best) best = t;
    }
    if (inM) out.push({ a, own: bestM, hid: best > bestM, bx, bz });
  }
  // the skyline's own points: sideways offset and true height
  const pts = out.map(p => ({ x: p.bx, y: p.bz, hid: p.hid }));
  return { pts, dist, ez };
}
function silMeasures(S, top) {
  const P = S.pts; if (!P.length) return null;
  const ys = P.map(p => p.y), hi = Math.max(...ys), base = Math.min(ys[0], ys[ys.length - 1]);
  const width = f => { const t = base + f * (hi - base); const ins = P.filter(p => p.y >= t); return ins.length ? ins[ins.length - 1].x - ins[0].x : 0; };
  const w90 = width(0.9), w50 = width(0.5);
  // the longest stretch of the skyline in its top fifth under 10 degrees (the skyline binned to 3 m, slopes over 6 m: the rays' 2 m steps jitter it)
  const bins = new Map(); for (const p of P) { const k = Math.round(p.x / 300); bins.set(k, Math.max(bins.get(k) ?? -1e9, p.y)); }
  const ks = [...bins.keys()].sort((u, v) => u - v); let run = 0, best = 0;
  for (let i = 2; i < ks.length; ++i) {
    const y0 = bins.get(ks[i - 2]), y1 = bins.get(ks[i]), dx = (ks[i] - ks[i - 2]) * 300;
    if (ks[i] - ks[i - 2] === 2 && y1 > base + 0.8 * (hi - base) && y0 > base + 0.8 * (hi - base) && Math.atan2(Math.abs(y1 - y0), dx) * 180 / Math.PI < 10) { run += 300; best = Math.max(best, run + 300); } else run = 0;
  }
  // (2026-12-11, agent mountain3) the village's table: the longest skyline stretch under 10 deg within 25 m below to 15 m over the village
  // (the peak now tops the skyline, so flatRun no longer sees the flat snowy shelf the village stands on, which read as a mesa)
  let srun = 0, shelf = 0;
  for (let i = 2; i < ks.length; ++i) {
    const y0 = bins.get(ks[i - 2]), y1 = bins.get(ks[i]), dx = (ks[i] - ks[i - 2]) * 300, inb = y => y > top - 2500 && y < top + 1500;
    if (ks[i] - ks[i - 2] === 2 && inb(y0) && inb(y1) && Math.atan2(Math.abs(y1 - y0), dx) * 180 / Math.PI < 10) { srun += 300; shelf = Math.max(shelf, srun + 300); } else srun = 0;
  }
  const hidden = P.filter(p => p.hid).length / P.length;
  return { shelfRun: shelf / 100, hi: hi / 100, base: base / 100, overVillage: (hi - top) / 100, w90: w90 / 100, w50: w50 / 100, ratio: w50 > 0 ? w90 / w50 : 0, flatRun: best / 100, hidden };
}

// radial profiles: benches between sheer risers
function banding(D, H) {
  const [cx, cy] = D.meta.mid, cliffMid = D.meta.wayIn + Math.PI;
  const res = { cliff: [], flank: [], road: [] }, benchZ = [];
  for (let deg = 0; deg < 360; deg += 0.5) {
    const ph = D.meta.wayIn + deg * Math.PI / 180, ux = Math.cos(ph), uy = Math.sin(ph);
    const dc = Math.abs(((ph - cliffMid) * 180 / Math.PI % 360 + 540) % 360 - 180);
    const zone = dc < 50 ? 'cliff' : (Math.abs(((deg + 180) % 360) - 180) < 70 ? 'road' : 'flank');
    const z = []; for (let r = 6000; r < 46000; r += 100) z.push(H(cx + ux * r, cy + uy * r));
    const sl = []; for (let i = 0; i + 1 < z.length; ++i) sl.push(Math.atan((z[i] - z[i + 1]) / 100) * 180 / Math.PI);   // falling outward: positive
    // risers: runs over 55 deg dropping 6 m or more; benches: 3 m or more under 25 deg between two risers
    const risers = []; let i = 0;
    while (i < sl.length) { if (sl[i] > 55) { let j = i; while (j < sl.length && sl[j] > 45) ++j; const drop = z[i] - z[j]; if (drop >= 600) risers.push([i, j, drop]); i = j; } else ++i; }
    let benches = 0;
    for (let k = 0; k + 1 < risers.length; ++k) {
      const a = risers[k][1], b = risers[k + 1][0]; let flat = 0; for (let q = a; q < b; ++q) if (Math.abs(sl[q]) < 25) ++flat;
      if (flat >= 3) { ++benches; if (zone === 'cliff') benchZ.push(z[a]); }
    }
    const drops = risers.map(r => r[2]); const mean = drops.reduce((s, v) => s + v, 0) / Math.max(1, drops.length);
    const cv = drops.length > 1 ? Math.sqrt(drops.reduce((s, v) => s + (v - mean) ** 2, 0) / drops.length) / mean : 0;
    res[zone].push({ deg, benches, risers: risers.length, cv });
  }
  const sum = z => { const L = res[z]; return { n: L.length, benches: L.reduce((s, p) => s + p.benches, 0) / Math.max(1, L.length), risers: L.reduce((s, p) => s + p.risers, 0) / Math.max(1, L.length), cv: L.filter(p => p.risers > 1).reduce((s, p) => s + p.cv, 0) / Math.max(1, L.filter(p => p.risers > 1).length) }; };
  // how well the benches' heights line up all round the cliff (rings): 1 m bins, sum of squared shares x number of bins used
  const bins = new Map(); for (const z of benchZ) { const b = Math.round(z / 100); bins.set(b, (bins.get(b) || 0) + 1); }
  let align = 0; const lo = Math.min(...benchZ) / 100, hi = Math.max(...benchZ) / 100, nb = Math.max(1, hi - lo + 1);
  for (const c of bins.values()) align += (c / benchZ.length) ** 2; align *= nb;
  return { cliff: sum('cliff'), flank: sum('flank'), road: sum('road'), align: benchZ.length ? align : 0, nbench: benchZ.length };
}

function worldPass(D) {
  const g = D.meta.world, A = D.world, S = slopeGrid(A, g), N = g.nx * g.ny, [cx, cy] = D.meta.mid;
  const towns = D.meta.towns;
  const nearTown = (x, y) => towns.some(t => Math.hypot(x - t.x, y - t.y) < Math.max(t.flat, 6000) + 4000) || Math.hypot(x, y) < 20000;
  const roadCells = new Uint8Array(N);
  for (const L of D.meta.roads.concat([D.meta.silverRoad])) for (const [x, y] of L) { const i0 = Math.round((x - g.x0) / g.step), j0 = Math.round((y - g.y0) / g.step); for (let a = -4; a <= 4; ++a) for (let b = -4; b <= 4; ++b) { const i = i0 + a, j = j0 + b; if (i >= 0 && j >= 0 && i < g.nx && j < g.ny) roadCells[i * g.ny + j] = 1; } }
  // the lowest ground within 150 m (a raised plateau stands well over it)
  const R = 38, minR = new Float32Array(N), tmp = new Float32Array(N);
  for (let i = 0; i < g.nx; ++i) for (let j = 0; j < g.ny; ++j) { let m = 1e9; for (let b = Math.max(0, j - R); b <= Math.min(g.ny - 1, j + R); ++b) m = Math.min(m, A[i * g.ny + b]); tmp[i * g.ny + j] = m; }
  for (let i = 0; i < g.nx; ++i) for (let j = 0; j < g.ny; ++j) { let m = 1e9; for (let a = Math.max(0, i - R); a <= Math.min(g.nx - 1, i + R); ++a) m = Math.min(m, tmp[a * g.ny + j]); minR[i * g.ny + j] = m; }
  const flat = new Uint8Array(N);
  for (let i = 2; i < g.nx - 2; ++i) for (let j = 2; j < g.ny - 2; ++j) { const k = i * g.ny + j, x = g.x0 + i * g.step, y = g.y0 + j * g.step; if (S[k] < 2.5 && !D.wet[k] && !roadCells[k] && A[k] - minR[k] > 1200 && !nearTown(x, y)) flat[k] = 1; }
  const plateaus = []; const seen = new Uint8Array(N);
  for (let k = 0; k < N; ++k) { if (!flat[k] || seen[k]) continue; const st = [k]; seen[k] = 1; let n = 0, sx = 0, sy = 0, sz = 0; while (st.length) { const c = st.pop(); ++n; const i = Math.floor(c / g.ny), j = c % g.ny; sx += i; sy += j; sz += A[c]; for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { const q = (i + di) * g.ny + j + dj; if (flat[q] && !seen[q]) { seen[q] = 1; st.push(q); } } }
    const area = n * g.step * g.step / 1e4; if (area >= 3000) plateaus.push({ area, x: g.x0 + sx / n * g.step, y: g.y0 + sy / n * g.step, z: sz / n / 100 }); }
  plateaus.sort((a, b) => b.area - a.area);
  // bumps: local tops over a 28 m window standing 1.5-20 m over the ring 24 m out; fields where their sizes and spacing barely vary
  const ring = (i, j, r) => { let s = 0, n = 0; for (let t = 0; t < 16; ++t) { const a = Math.round(i + r * Math.cos(t * Math.PI / 8)), b = Math.round(j + r * Math.sin(t * Math.PI / 8)); if (a >= 0 && b >= 0 && a < g.nx && b < g.ny) { s += A[a * g.ny + b]; ++n; } } return s / n; };
  const bumps = [], spires = [];
  for (let i = 6; i < g.nx - 6; ++i) for (let j = 6; j < g.ny - 6; ++j) {
    const k = i * g.ny + j, z = A[k]; if (D.wet[k]) continue; let top = true;
    for (let a = -3; a <= 3 && top; ++a) for (let b = -3; b <= 3; ++b) if ((a || b) && A[(i + a) * g.ny + j + b] >= z) { top = false; break; }
    if (!top) continue;
    const p6 = z - ring(i, j, 6), p3 = z - ring(i, j, 3);
    const x = g.x0 + i * g.step, y = g.y0 + j * g.step;
    if (p3 > 1200 && p6 > 2000) spires.push({ x, y, z: z / 100, p3: p3 / 100, p6: p6 / 100, inMount: Math.hypot(x - cx, y - cy) < D.meta.reach });
    else if (p6 > 150 && p6 < 2000) bumps.push({ x, y, p: p6 });
  }
  // bump fields: 240 m cells with 6+ bumps; how alike their sizes (CV of prominence) and spacing (CV of nearest-neighbour distance)
  const cells = new Map(); for (const b of bumps) { const key = Math.floor(b.x / 24000) + ',' + Math.floor(b.y / 24000); if (!cells.has(key)) cells.set(key, []); cells.get(key).push(b); }
  const fields = [];
  for (const [key, L] of cells) {
    if (L.length < 6) continue;
    const ps = L.map(b => b.p), mp = ps.reduce((s, v) => s + v, 0) / ps.length, cvp = Math.sqrt(ps.reduce((s, v) => s + (v - mp) ** 2, 0) / ps.length) / mp;
    const nn = L.map(b => Math.min(...L.filter(o => o !== b).map(o => Math.hypot(o.x - b.x, o.y - b.y)))), mn = nn.reduce((s, v) => s + v, 0) / nn.length, cvn = Math.sqrt(nn.reduce((s, v) => s + (v - mn) ** 2, 0) / nn.length) / mn;
    const x = L.reduce((s, b) => s + b.x, 0) / L.length, y = L.reduce((s, b) => s + b.y, 0) / L.length;
    fields.push({ x, y, n: L.length, meanP: mp / 100, cvp, spacing: mn / 100, cvn, alike: L.length * (1 - Math.min(cvp, 1)) * (1 - Math.min(cvn, 1)) });
  }
  fields.sort((a, b) => b.alike - a.alike);
  const pitsW = pits(A, g, k => D.wet[k] || A[k] < D.meta.riverLevel + 300, 50);
  return { S, flat, plateaus, bumps, spires, fields, pits: pitsW.list };
}

// ---------------------------------------------------------------- run
const D = load(TAG);
if (opts.proto) applyProto(D, JSON.parse(fs.readFileSync(opts.proto, 'utf8')));
const H = sampler(D);
const B = BEFORE ? load(BEFORE) : null, HB = B ? sampler(B) : null;
const [cx, cy] = D.meta.mid, top = D.meta.top, reach = D.meta.reach;
const lines = [];
const say = s => { lines.push(s); console.log(s); };
say(`mount_profile ${OUT}${BEFORE ? ' (before: ' + BEFORE + ')' : ''}: middle ${cx} ${cy}, village ${top / 100} m, way in ${(D.meta.wayIn * 180 / Math.PI).toFixed(0)} deg`);

// viewpoints
const oak = D.meta.towns.find(t => t.name === 'Oak Hill');
const views = [{ name: 'Oak Hill plaza', p: [oak.x, oak.y] }];
// along the Silver road: the roads' points 700 m and 1100 m out from the middle, the nearest to the way in
const allRoad = D.meta.roads.flat();
for (const want of [30000, 50000]) { let best = null, bd = 1e18; for (const [x, y] of allRoad) { const d = Math.abs(Math.hypot(x - cx, y - cy) - want); const off = Math.abs(((Math.atan2(y - cy, x - cx) - D.meta.wayIn) * 180 / Math.PI % 360 + 540) % 360 - 180); if (off < 50 && d < bd) { bd = d; best = [x, y]; } } if (best) views.push({ name: `Oak Hill road ${want / 100} m out`, p: best }); }
// the river: the water point 500-1200 m out with the most of the mountain in sight
{
  const w = D.meta.world; let best = null, bs = -1;
  for (let i = 0; i < w.nx; i += 5) for (let j = 0; j < w.ny; j += 5) { if (!D.wet[i * w.ny + j]) continue; const x = w.x0 + i * w.step, y = w.y0 + j * w.step, d = Math.hypot(x - cx, y - cy); if (d < 55000 || d > 120000) continue; const z = H(x, y); if (z > D.meta.riverLevel + 300) continue;
    let vis = 0; const ez = z + 170; for (const f of [0.3, 0.6, 0.9]) { const tx = cx, ty = cy, tz = top * f; let ok = true; for (let s = 0.05; s < 0.95 && ok; s += 0.05) { const qx = x + (tx - x) * s, qy = y + (ty - y) * s; if (H(qx, qy) > ez + (tz - ez) * s) ok = false; } vis += ok; }
    const score = vis * 1e6 - d; if (score > bs) { bs = score; best = [x, y]; } }
  if (best) views.push({ name: 'the river', p: best });
}
for (const [nm, a] of [['north', 0], ['east', 90], ['south', 180], ['west', 270]]) {
  const w = D.meta.world; let r = 130000; const ux = Math.cos(a * Math.PI / 180), uy = Math.sin(a * Math.PI / 180);
  while (r > 50000 && Number.isNaN(H(cx + ux * r, cy + uy * r)) || (r > 50000 && (cx + ux * r > w.x0 + (w.nx - 1) * w.step - 3000 || cy + uy * r > w.y0 + (w.ny - 1) * w.step - 3000))) r -= 2000;
  views.push({ name: nm + ' ' + (r / 100).toFixed(0) + ' m', p: [cx + ux * r, cy + uy * r] }); }

// (2026-12-11, agent mountain3) the two Tools/mount_render.js eyes that showed the snowy table as a mesa ('road', 120 m up, and 'far')
{ const pol = (b, r, up) => [cx + Math.cos(D.meta.wayIn + b) * r, cy + Math.sin(D.meta.wayIn + b) * r, up];
  views.push({ name: 'render road (120 m up)', p: pol(0.25, 58000, 12000) }, { name: 'render far', p: pol(-0.5, 92000, 2500) }); }
say('\nSILHOUETTES (metres at the mountain\'s distance; ratio = W90/W50: cone ~0.2, dome ~0.4, mesa 0.6+; flatRun = longest skyline stretch in the top fifth under 10 deg)');
const sils = [];
for (const v of views) {
  const S = silhouette(D, H, v.p), M = silMeasures(S, top);
  const SB = B ? silhouette(B, HB, v.p) : null, MB = SB ? silMeasures(SB, B.meta.top) : null;
  sils.push({ v, S, SB });
  const f = m => m ? `top ${m.hi.toFixed(0)} m (${m.overVillage >= 0 ? '+' : ''}${m.overVillage.toFixed(0)} over village), W90 ${m.w90.toFixed(0)} / W50 ${m.w50.toFixed(0)} = ${m.ratio.toFixed(2)}, flatRun ${m.flatRun.toFixed(0)} m, shelfRun ${m.shelfRun.toFixed(0)} m, hidden ${(m.hidden * 100).toFixed(0)}%` : '-';
  say(`  ${v.name.padEnd(26)} ${(S.dist / 100).toFixed(0).padStart(5)} m  ${f(M)}${MB ? '\n  ' + ' '.repeat(33) + 'before: ' + f(MB) : ''}`);
}
// silhouette picture: one strip per view, 2 m a pixel, the middle of the mountain at the strip's middle; black now, red line BEFORE
{
  const W = 900, Hh = 200, cv = canvas(W, Hh * sils.length), mpp = 200;
  sils.forEach((s, n) => {
    const col = P => { const c = new Float64Array(W).fill(-1e9); for (const p of P) { const x = Math.round(W / 2 + p.x / mpp); if (x >= 0 && x < W) c[x] = Math.max(c[x], p.y); } return c; };
    const Y = y => n * Hh + Hh - 6 - (y - 0) / mpp;
    for (let x = 0; x < W; ++x) cv.set(x, n * Hh, 0, 0, 0);
    for (let x = 0; x < W; x += 3) cv.set(x, Y(top), 80, 140, 255);
    const c = col(s.S.pts);
    for (let x = 0; x < W; ++x) if (c[x] > -1e8) for (let y = Math.max(Y(c[x]), n * Hh + 1); y < n * Hh + Hh - 6; ++y) cv.set(x, y, 40, 40, 40);
    if (s.SB) { const cb = col(s.SB.pts); for (let x = 0; x < W; ++x) if (cb[x] > -1e8) { cv.set(x, Y(cb[x]), 255, 60, 60); cv.set(x, Y(cb[x]) + 1, 255, 60, 60); } }
  });
  png(path.join(DIR, OUT + '_sil.png'), W, Hh * sils.length, cv.b);
}

// over the mountain
const m = D.meta.mount, MS = slopeGrid(D.mount, m);
let flatTop = 0, flatTopOut = 0;
for (let i = 0; i < m.nx; ++i) for (let j = 0; j < m.ny; ++j) { const k = i * m.ny + j; if (D.mount[k] > top - 1500 && MS[k] < 10) { flatTop += 4; const x = m.x0 + i * m.step, y = m.y0 + j * m.step; if (Math.hypot(x - cx, y - cy) > 7400) flatTopOut += 4; } }
say(`\nTOP: ground within 15 m of the village's level and under 10 deg: ${flatTop.toFixed(0)} m2 (${flatTopOut.toFixed(0)} m2 of it outside the village's 74 m level disc)`);
const band = banding(D, H), bandB = B ? banding(B, HB) : null;
const fb = b => `cliff ${b.cliff.benches.toFixed(2)} benches / ${b.cliff.risers.toFixed(2)} risers per profile (drop CV ${b.cliff.cv.toFixed(2)}), flanks ${b.flank.benches.toFixed(2)}/${b.flank.risers.toFixed(2)}, road side ${b.road.benches.toFixed(2)}/${b.road.risers.toFixed(2)}; bench heights line up ${b.align.toFixed(1)}x (of ${b.nbench})`;
say(`BANDING: ${fb(band)}${bandB ? '\n   before: ' + fb(bandB) : ''}`);
const mountWet = k => { const i = Math.floor(k / m.ny), j = k % m.ny; const x = m.x0 + i * m.step, y = m.y0 + j * m.step; return D.mount[k] < D.meta.riverLevel + 300 || Math.hypot(x - cx, y - cy) > reach - 400 || (wetAt(D, x, y) && D.mount[k] < 1500); };
const P = pits(D.mount, m, mountWet, 30);
const road = D.meta.silverRoad;
const roadD = (x, y) => Math.min(...road.map(([a, b]) => Math.hypot(a - x, b - y)));
say(`PITS on the mountain (closed hollows deeper than 0.3 m): ${P.list.length}; deepest:`);
for (const p of P.list.slice(0, 12)) { const br = (((Math.atan2(p.y - cy, p.x - cx) - D.meta.wayIn) * 180 / Math.PI) % 360 + 540) % 360 - 180; say(`   ${(p.depth / 100).toFixed(1).padStart(5)} m deep, ${p.area.toFixed(0).padStart(5)} m2 at ${p.x.toFixed(0)} ${p.y.toFixed(0)} (z ${(p.z / 100).toFixed(1)}), ${(Math.hypot(p.x - cx, p.y - cy) / 100).toFixed(0)} m out at ${br.toFixed(0)} deg from the way in, ${(roadD(p.x, p.y) / 100).toFixed(0)} m from the road`); }
if (B) { const PB = pits(B.mount, B.meta.mount, mountWet, 30); say(`   before: ${PB.list.length} pits, deepest ${PB.list.length ? (PB.list[0].depth / 100).toFixed(1) : 0} m`); }
// steepest and highest
let hiZ = -1e9, hiAt = null; for (let k = 0; k < D.mount.length; ++k) if (D.mount[k] > hiZ) { hiZ = D.mount[k]; hiAt = k; }
say(`HIGHEST: ${(hiZ / 100).toFixed(1)} m at ${m.x0 + Math.floor(hiAt / m.ny) * m.step} ${m.y0 + (hiAt % m.ny) * m.step}`);

// mountain picture
{
  const cv = canvas(m.ny, m.nx);
  for (let i = 0; i < m.nx; ++i) for (let j = 0; j < m.ny; ++j) {
    const k = i * m.ny + j; if (i < 1 || j < 1 || i >= m.nx - 1 || j >= m.ny - 1) continue;
    const gx = (D.mount[(i + 1) * m.ny + j] - D.mount[(i - 1) * m.ny + j]) / (2 * m.step), gy = (D.mount[k + 1] - D.mount[k - 1]) / (2 * m.step);
    const nx = -gx, ny = -gy, nz = 1, l = Math.hypot(nx, ny, nz), sh = Math.max(0, (nx * 0.5 + ny * -0.5 + nz * 0.7) / l / 1.0);   // (light from the north-west)
    const hz = Math.min(1, Math.max(0, D.mount[k] / (top * 1.5)));
    let r = 60 + 170 * sh, g = r, b = r; r = r * (0.8 + 0.2 * hz); g = g * (0.85 + 0.15 * (1 - hz)); b = b * (0.75 + 0.25 * hz);
    if (MS[k] > 60) { b = Math.min(255, b + 40); }
    const fill = P.fill[k] - D.mount[k]; if (fill >= 30) { r = 255; g = 0; b = 255; }
    cv.set(j, m.nx - 1 - i, r, g, b);
  }
  const W2 = (x, y, c) => cv.set((y - m.y0) / m.step, m.nx - 1 - (x - m.x0) / m.step, ...c);
  for (const [x, y] of road) W2(x, y, [255, 255, 255]);
  for (const [x, y, r] of D.meta.houses) for (let t = 0; t < 40; ++t) W2(x + Math.cos(t / 6.4) * r, y + Math.sin(t / 6.4) * r, [255, 220, 0]);
  png(path.join(DIR, OUT + '_mount.png'), m.ny, m.nx, cv.b);
}

// the whole map
if (!opts.noworld) {
  const Wp = worldPass(D), g = D.meta.world;
  say(`\nWORLD: raised flat plateaus (under 2.5 deg, 12 m+ over the lowest ground within 150 m, off towns, roads and water, 3000 m2+): ${Wp.plateaus.length}`);
  for (const p of Wp.plateaus.slice(0, 10)) say(`   ${p.area.toFixed(0).padStart(6)} m2 at ${p.x.toFixed(0)} ${p.y.toFixed(0)}, ${p.z.toFixed(1)} m up`);
  say(`WORLD: spires (12 m+ over the ground 12 m round, 20 m+ over 24 m round): ${Wp.spires.length}`);
  for (const s of Wp.spires.slice(0, 15)) say(`   at ${s.x.toFixed(0)} ${s.y.toFixed(0)}, ${s.z.toFixed(1)} m up, +${s.p3.toFixed(1)} / +${s.p6.toFixed(1)} m${s.inMount ? ' (Silver Point)' : ''}`);
  say(`WORLD: bumps (1.5-20 m tops): ${Wp.bumps.length}; most alike fields (240 m cells: count, mean height, size CV, spacing, spacing CV):`);
  for (const f of Wp.fields.slice(0, 10)) say(`   ${f.n.toString().padStart(3)} bumps at ${f.x.toFixed(0)} ${f.y.toFixed(0)}: ${f.meanP.toFixed(1)} m, CV ${f.cvp.toFixed(2)}, every ${f.spacing.toFixed(0)} m, CV ${f.cvn.toFixed(2)}`);
  say(`WORLD: pits off the water (0.5 m+): ${Wp.pits.length}; deepest:`);
  for (const p of Wp.pits.slice(0, 10)) say(`   ${(p.depth / 100).toFixed(1).padStart(5)} m deep, ${p.area.toFixed(0).padStart(6)} m2 at ${p.x.toFixed(0)} ${p.y.toFixed(0)} (z ${(p.z / 100).toFixed(1)})`);
  const cv = canvas(g.ny, g.nx), A = D.world;
  for (let i = 1; i < g.nx - 1; ++i) for (let j = 1; j < g.ny - 1; ++j) {
    const k = i * g.ny + j, gx = (A[(i + 1) * g.ny + j] - A[(i - 1) * g.ny + j]) / (2 * g.step), gy = (A[k + 1] - A[k - 1]) / (2 * g.step);
    const l = Math.hypot(gx, gy, 1), sh = Math.max(0, (-gx * 0.5 + gy * 0.5 + 0.7) / l);
    let c = [60 + 170 * sh, 60 + 170 * sh, 60 + 170 * sh]; if (D.wet[k]) c = [40, 70, 130]; if (Wp.flat[k]) c = [0, 220, 220];
    cv.set(j, g.nx - 1 - i, ...c);
  }
  const W2 = (x, y, c, r = 0) => { for (let a = -r; a <= r; ++a) for (let b = -r; b <= r; ++b) cv.set((y - g.y0) / g.step + b, g.nx - 1 - (x - g.x0) / g.step + a, ...c); };
  for (const f of Wp.fields.slice(0, 10)) W2(f.x, f.y, [255, 220, 0], 3);
  for (const s of Wp.spires) W2(s.x, s.y, [255, 0, 0], 2);
  for (const p of Wp.pits) W2(p.x, p.y, [255, 0, 255], 1);
  png(path.join(DIR, OUT + '_world.png'), g.ny, g.nx, cv.b);
}
fs.writeFileSync(path.join(DIR, OUT + '_report.txt'), lines.join('\n') + '\n');
