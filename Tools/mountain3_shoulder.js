// The village's shoulders (2026-12-11, agent mountain3), called by Tools/mountain3_sculpt.js on the bake-off sculpt (heights in cm).
// From the Oak Hill road Silver Point's level snowy top read as a mesa: a round dome falling away on every side. The village's walls,
// lanes and plaza, the road and 30 m round it, its houses, the Deeps' mouths and the cliff's ladders stay exactly as they are; round them,
// in the free flanks, the dome gives way to natural shoulders: a crest rising from the village's edge across the saddle into the summit's
// ridge (the village sits on the peak's shoulder), a rocky knob on the far side running on into the lower ridge, a rib down the round
// flank, and gullies notched between them. Ribs are laid on by a soft maximum, gullies cut, both faded by how free the ground is; then
// any new closed hollow is filled. Shapes are placed in the mountain's own polar frame: bearing in degrees
// from the way in (0 = toward the road's arrival, the cliff at 180), distance in metres from the middle. Deterministic (no randomness).
'use strict';
module.exports = function shoulder(meta, base, out) {
  const fs = require('fs'), path = require('path');
  const lib = fs.readFileSync(path.join(__dirname, 'mount_profile.js'), 'utf8').split('// ---------------------------------------------------------------- run')[0];
  const L = {}; new Function('require', 'process', '__dirname', 'L', lib + ';L.pits=pits;')(require, { argv: [] }, __dirname, L);
  const g = meta.mount, N = g.ny, count = g.nx * N, [cx, cy] = meta.mid, wi = meta.wayIn, S = g.step / 100;
  const X = k => g.x0 + Math.floor(k / N) * g.step, Y = k => g.y0 + (k % N) * g.step;
  const clip = t => Math.max(0, Math.min(1, t)), ease = (a, b, v) => { const t = clip((v - a) / (b - a)); return t * t * (3 - 2 * t); };
  const P = (bDeg, r) => [cx + Math.cos(wi + bDeg * Math.PI / 180) * r * 100, cy + Math.sin(wi + bDeg * Math.PI / 180) * r * 100];
  const segD = (px, py, ax, ay, bx, by) => { const dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = l2 ? clip(((px - ax) * dx + (py - ay) * dy) / l2) : 0; return [Math.hypot(px - ax - t * dx, py - ay - t * dy), t]; };
  const kMid = Math.round((cx - g.x0) / g.step) * N + Math.round((cy - g.y0) / g.step), Zv = base[kMid] / 100;   // the village's level (m)

  // ------------------------------------------------ how free each point is (0 kept exactly .. 1 free), in metres
  const free = new Float32Array(count).fill(1);
  const hold = (k, v) => { if (v < free[k]) free[k] = v; };
  // a capsule A..B (cm): held within In m, free from Out m; the loop only visits its box
  function capsule(ax, ay, bx, by, In, Out) {
    const R = Out * 100, i0 = Math.max(0, Math.floor((Math.min(ax, bx) - R - g.x0) / g.step)), i1 = Math.min(g.nx - 1, Math.ceil((Math.max(ax, bx) + R - g.x0) / g.step));
    const j0 = Math.max(0, Math.floor((Math.min(ay, by) - R - g.y0) / g.step)), j1 = Math.min(N - 1, Math.ceil((Math.max(ay, by) + R - g.y0) / g.step));
    for (let i = i0; i <= i1; i++) for (let j = j0; j <= j1; j++) { const k = i * N + j; hold(k, ease(In, Out, segD(X(k), Y(k), ax, ay, bx, by)[0] / 100)); }
  }
  // village walls (a quad each: held 10 m round, free by 24 m), lanes (4 / 14 m past their edge), the plaza
  for (const q of meta.plots || []) for (let c = 0; c < 4; c++) capsule(q[2 * c], q[2 * c + 1], q[(2 * c + 2) % 8], q[(2 * c + 3) % 8], 10, 24);
  for (const q of meta.plots || []) { const mx = (q[0] + q[4]) / 2, my = (q[1] + q[5]) / 2; capsule(mx, my, mx, my, Math.hypot(q[0] - q[4], q[1] - q[5]) / 200 + 10, Math.hypot(q[0] - q[4], q[1] - q[5]) / 200 + 24); }
  for (const l of meta.lanes || []) for (let i = 1; i < l.pts.length; i++) capsule(...l.pts[i - 1], ...l.pts[i], l.w / 200 + 4, l.w / 200 + 14);
  capsule(cx, cy, cx, cy, (meta.plazaR || 1250) / 100 + 4, (meta.plazaR || 1250) / 100 + 14);
  // the road (its bench, banks and 30 m round it) and the other roads, the road houses, the Deeps' mouths, the cliff's ladders
  // (the mountain road: its 6 m bench and banks held 12 m either side of its line, free by 25 m: the bake-off kept 30 m, which held the
  // whole round face below the village, the dome's edge seen from Oak Hill; the other roads keep 30 m)
  for (let i = 1; i < meta.silverRoad.length; i++) capsule(...meta.silverRoad[i - 1], ...meta.silverRoad[i], 12, 25);
  const far = ([x, y]) => Math.hypot(x - cx, y - cy) > 26000;   // (the roads' list holds the mountain road too: there it keeps the mountain road's margin)
  for (const line of meta.roads) for (let i = 1; i < line.length; i++) if (far(line[i - 1]) || far(line[i])) capsule(...line[i - 1], ...line[i], 30, 48);
  for (const [x, y, r] of meta.houses) capsule(x, y, x, y, r / 100 + 20, r / 100 + 36);
  for (const m of meta.mouths || []) capsule(m[0], m[1], m[0] + m[3] * 3000, m[1] + m[4] * 3000, 25, 45);
  for (const l of meta.ladders || []) capsule(l[0] - l[2] * 1500, l[1] - l[3] * 1500, l[0] + l[2] * 1500, l[1] + l[3] * 1500, 25, 45);
  // the cliff's face and ledges (bearings 150..210, the bake-off's cliff keep), and anything past 250 m: Codex's sculpt as it is
  for (let k = 0; k < count; k++) {
    const dx = (X(k) - cx) / 100, dy = (Y(k) - cy) / 100, r = Math.hypot(dx, dy);
    let b = (Math.atan2(dy, dx) - wi) * 180 / Math.PI; b = ((b % 360) + 540) % 360 - 180;
    hold(k, Math.min(1 - ease(180 - 34, 180 - 24, Math.abs(b)) * (1 - ease(150, 175, r)), 1 - ease(230, 260, r)));
  }

  if (process.env.M3_PROBE) for (const [b, r] of JSON.parse(process.env.M3_PROBE)) { const [x, y] = P(b, r); const k = Math.round((x - g.x0) / g.step) * N + Math.round((y - g.y0) / g.step); console.log(`free at ${b}/${r}: ${free[k].toFixed(2)} ground ${(out[k] / 100).toFixed(1)}`); }
  // ------------------------------------------------ shapes
  const h = Float64Array.from(out, z => z / 100);
  const before = h.slice();
  // a small deterministic value noise (m), for crests that wander and break
  const hash = (i, j, s) => { let n = (i * 374761393 + j * 668265263 + s * 2147483647) | 0; n = Math.imul(n ^ (n >>> 13), 1274126177); return ((n ^ (n >>> 16)) >>> 0) / 4294967296; };
  const vnoise = (x, y, s) => { const i = Math.floor(x), j = Math.floor(y), fx = x - i, fy = y - j, u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    return (hash(i, j, s) * (1 - u) + hash(i + 1, j, s) * u) * (1 - v) + (hash(i, j + 1, s) * (1 - u) + hash(i + 1, j + 1, s) * u) * v; };
  const fbm = (x, y, s) => vnoise(x, y, s) * 0.55 + vnoise(x * 2.03 + 17, y * 2.03 - 9, s + 1) * 0.3 + vnoise(x * 4.1 - 3, y * 4.1 + 21, s + 2) * 0.15;
  const smax = (a, b, k) => { const t = clip(0.5 + 0.5 * (b - a) / k); return a + (b - a) * t + k * t * (1 - t); };

  // Ribs: a crest line through points [bearing, r, height over the ground under the crest (m)], side slopes Side (tan), rounded within Round m of the crest.
  // The rib is laid on by a soft maximum, so it rises out of the ground where its surface is higher and leaves the ground alone elsewhere.
  // (Codex's summit stands at about -100 degrees, 200 m out; its lower ridge at +105, 140-200 m out; the road holds -62..+61)
  const ribs = [
    // the peak's shoulder: from the village's edge a crest rising across the saddle into the summit's ridge, so the village sits on it
    { pts: [[-93, 52, 0], [-95, 72, 4], [-99, 95, 10], [-102, 118, 16], [-101, 142, 12], [-100, 168, 2]], side: 1.1, round: 6, seed: 11 },
    // the far shoulder: from the village's other side up to a rocky knob, then on into the lower ridge
    { pts: [[88, 52, 0], [90, 72, 8], [93, 92, 22], [96, 110, 40], [97, 116, 24], [99, 124, 30], [101, 134, 12], [104, 150, 0]], side: 1.25, round: 3, seed: 12 },
    // a rocky knoll on the rim below the village's side, between the top two legs: the near edge seen from Oak Hill
    { pts: [[-20, 84, 2], [-28, 90, 12], [-33, 93, 22], [-38, 96, 9], [-44, 97, 17], [-52, 99, 3]], side: 1.25, round: 3, seed: 15 },
    // and small ribs down the round face between the legs
    { pts: [[22, 96, 3], [24, 104, 6], [26, 112, 2]], side: 1.1, round: 3, seed: 16 },
    { pts: [[-12, 126, 3], [-14, 134, 7], [-16, 142, 2]], side: 1.1, round: 3, seed: 17 },
    { pts: [[36, 124, 3], [38, 132, 6], [40, 140, 2]], side: 1.1, round: 3, seed: 18 },
    // a smaller rib down the round flank beside the road
    { pts: [[80, 100, 6], [80, 130, 12], [79, 170, 8], [78, 215, 0]], side: 1.05, round: 5, seed: 13 },
  ];
  const cuts = [
    // gullies notched into the rounded rim between the ribs, running out down the flank
    { pts: [[86, 92, 0], [86, 118, 7], [85, 160, 6], [84, 200, 0]], w: 9, seed: 21 },
    { pts: [[-82, 98, 0], [-81, 128, 6], [-80, 170, 0]], w: 9, seed: 22 },
    { pts: [[112, 120, 0], [113, 150, 7], [114, 190, 0]], w: 10, seed: 23 },
  ];
  const G = (x, y) => { const gx = (x - g.x0) / g.step, gy = (y - g.y0) / g.step, I = Math.floor(gx), J = Math.floor(gy), fx = gx - I, fy = gy - J;   // the sculpt's ground (m), bilinear
    return (before[I * N + J] * (1 - fx) + before[(I + 1) * N + J] * fx) * (1 - fy) + (before[I * N + J + 1] * (1 - fx) + before[(I + 1) * N + J + 1] * fx) * fy; };
  const along = (pts, k) => {   // nearest point on a polyline: [distance m, its value (3rd column) interpolated, the ground under that point (m)]
    let best = 1e9, val = 0, under = 0;
    for (let i = 1; i < pts.length; i++) {
      const A = P(pts[i - 1][0], pts[i - 1][1]), B = P(pts[i][0], pts[i][1]);
      const [d, t] = segD(X(k), Y(k), A[0], A[1], B[0], B[1]);
      if (d < best) { best = d; val = pts[i - 1][2] + t * (pts[i][2] - pts[i - 1][2]); under = G(A[0] + t * (B[0] - A[0]), A[1] + t * (B[1] - A[1])); }
    }
    return [best / 100, val, under];
  };
  for (const rb of ribs) for (let k = 0; k < count; k++) {
    if (free[k] <= 0) continue;
    const [d, lift, under] = along(rb.pts, k); if (d > 80) continue;
    const x = X(k) / 100, y = Y(k) / 100;
    const crest = under + lift + (fbm(x / 23, y / 23, rb.seed) - 0.5) * 6;   // the crest's height wanders 3 m up and down
    const side = rb.side * (0.8 + 0.4 * fbm(x / 31, y / 31, rb.seed + 5));  // and its flanks are steeper here, gentler there
    const surf = crest - (d < rb.round ? d * d / (2 * rb.round) * side : (d - rb.round / 2) * side);
    const nh = Math.min(smax(h[k], surf, 3), h[k] + Math.max(lift, 0) + 3);   // (never more than the rib's own lift: over a steep fall it must not fill the valley)
    h[k] += (nh - h[k]) * free[k];
  }
  for (const c of cuts) for (let k = 0; k < count; k++) {
    if (free[k] <= 0) continue;
    const [d, depth] = along(c.pts, k); if (d > c.w * 1.6) continue;
    const x = X(k) / 100, y = Y(k) / 100;
    const w = c.w * (0.8 + 0.4 * fbm(x / 19, y / 19, c.seed));
    const t = clip(1 - d / w), prof = t * t * (3 - 2 * t);
    h[k] -= depth * prof * free[k];
  }
  // a light break-up over the changed ground (ridged 9 m and 4 m noise, up to a metre), so no surface is smooth as a pour
  for (let k = 0; k < count; k++) {
    const ch = Math.abs(h[k] - before[k]); if (ch < 0.05) continue;
    const x = X(k) / 100, y = Y(k) / 100, a = clip(ch / 4) * free[k];
    h[k] += a * ((1 - Math.abs(2 * fbm(x / 9, y / 9, 31) - 1)) * 1.2 + (fbm(x / 4, y / 4, 33) - 0.5) * 0.6 - 0.6);
  }

  // ------------------------------------------------ no new closed hollows: fill those the shapes made (only where the ground changed)
  const cm = Float32Array.from(h, z => z * 100);
  const skip = k => free[k] <= 0;
  // (over the whole sculpt, against today's bare ground: the bake-off's change laid on ground that has moved since, e.g. the road's banks
  // re-traced after the river work, can close a hollow too; a hollow today's ground already has, or ground the sculpt leaves alone, stays)
  const flood = L.pits(cm, g, () => false, 1), was = L.pits(base, g, () => false, 1);
  let filled = 0;
  for (let k = 0; k < count; k++) if (Math.abs(cm[k] - base[k]) > 1 && flood.fill[k] > cm[k] + 1 && was.fill[k] <= base[k] + 1) { cm[k] = flood.fill[k] + 2; ++filled; }
  let moved = 0, most = 0, heldMoved = 0, mk = 0;
  for (let k = 0; k < count; k++) { const d = cm[k] - out[k]; if (Math.abs(d) > 5) ++moved; if (Math.abs(d) > most) { most = Math.abs(d); mk = k; } if (free[k] <= 0 && Math.abs(d) > 0.5) ++heldMoved; out[k] = cm[k]; }
  console.log(`shoulder: village level ${Zv.toFixed(1)} m; ${moved} cells moved (${(moved * S * S / 1e4).toFixed(2)} ha), most ${(most / 100).toFixed(1)} m at r ${(Math.hypot(X(mk) - cx, Y(mk) - cy) / 100).toFixed(0)} b ${((((Math.atan2(Y(mk) - cy, X(mk) - cx) - wi) * 180 / Math.PI) % 360 + 540) % 360 - 180).toFixed(0)}, ${filled} cells filled, held cells moved: ${heldMoved}`);
  if (process.env.M3_FREEPNG) {   // the free mask over the top 500 m (white free, black held), for checking the keep
    const W = 250, cv = L.canvas ? null : null; const buf = Buffer.alloc(W * W * 3);
    const i0 = Math.round((cx - 25000 - g.x0) / g.step), j0 = Math.round((cy - 25000 - g.y0) / g.step);
    for (let a = 0; a < W; a++) for (let b = 0; b < W; b++) { const k = (i0 + a) * N + (j0 + (W - 1 - b)); const v = Math.round(255 * free[k]); const c = Math.round(cm[k] - before[k] * 100); const p = (b * W + a) * 3; buf[p] = v; buf[p + 1] = c > 50 ? 255 : v; buf[p + 2] = c < -50 ? 255 : v; }
    new Function('require', 'process', '__dirname', 'L', lib + ';L.png=png;')(require, { argv: [] }, __dirname, L); L.png(process.env.M3_FREEPNG, W, W, buf);
  }
};
