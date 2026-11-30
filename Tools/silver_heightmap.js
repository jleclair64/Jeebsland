// Silver Point's mountain as a painted height map (2026-11-28, owner: "hand-sculpted", no side knolls, smooth shoulders to a rounded top).
// Writes Content/Data/SilverMount.r16: a 16-bit little-endian grid (cm over the slopes' foot Hb), N x N cells of Cell cm, centred on the
// village, in the mountain's own frame: +X points along the way in (the road's bearing), +Y 90 degrees anticlockwise from it.
// OpenWorld.cpp (SM::MapAt) samples it bilinearly; the cliff, road bench, small crags and the village's rolls are still added in code.
// Shape it here, then rerun:  node Tools/silver_heightmap.js
// Header (16 bytes): 'SMH1', int32 N, int32 Cell (cm), int32 Top (cm over Hb). Then N*N uint16, row = X index, column = Y index.
const fs = require('fs'), path = require('path');
const N = 471, Cell = 200, Half = (N - 1) / 2;
const Top = 23000 - 200;          // SilverTop - Hb
const Rs = 7400;                  // the village's level top
const RoadRun = 29600, SideRun = 31500;   // (230 m peak at the 175 m peak's slopes: the road side reaches about 370 m, inside the Oak Hill road's start at about 413 m)

// a small deterministic value noise (no engine noise needed: the map is the truth)
function hash(i, j, s) { let h = (i * 374761393 + j * 668265263 + s * 2147483647) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967295; }
function vnoise(x, y, s) {
  const i = Math.floor(x), j = Math.floor(y), fx = x - i, fy = y - j;
  const u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
  const a = hash(i, j, s), b = hash(i + 1, j, s), c = hash(i, j + 1, s), d = hash(i + 1, j + 1, s);
  return 2 * ((a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v) - 1;
}
const smooth = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };

// the profile: 0 at the village's edge, 1 at the foot. A dome: no slope at the top, steepest about half way, easing out at the foot.
function dome(t) { t = Math.min(1, Math.max(0, t)); return 0.55 * (t * t * (3 - 2 * t)) + 0.45 * Math.pow(t, 1.6); }
// the road side stays nearly a straight slope (rounded over at the top) so the legs of the road keep apart and their banks never meet
function ramp(t) { t = Math.min(1, Math.max(0, t)); const k = Math.sqrt(1 + 0.0225) - 0.15; return (Math.sqrt(t * t + 0.0225) - 0.15) / k; }
function drop(t, roadW) { const d = dome(t), r = 0.2 * d + 0.8 * ramp(t); return roadW * r + (1 - roadW) * d; }

const buf = Buffer.alloc(16 + N * N * 2);
buf.write('SMH1', 0, 'ascii'); buf.writeInt32LE(N, 4); buf.writeInt32LE(Cell, 8); buf.writeInt32LE(Top, 12);
let maxSlope = 0;
const H = new Float64Array(N * N);
// (round 5, 2026-11-29, owner's pictures of alpine peaks: "less perfectly round and more ridges") an irregular massif. Ridges radiate
// from the top at uneven bearings, each with its own width and reach, wandering a little on the way down, with gullies between; a
// ridge is where the slope runs further out and a gully where it stops short, so the foot's outline is lobed and no two sides match.
// Crests are sharp high up (a tent) and round off lower down (forest ridges); smaller ridgelines fork in below the shoulders. One
// flank is a long shoulder, the other short and steep. On the road's side (within 60 degrees of the way in: the legs turn at 58) the ridges are kept to
// what the road's legs and banks can cross: the legs wind round their noses. Angles in degrees from the way in, + anticlockwise.
const RIDGES = [
  { a: -40, w: 16, amp: 0.11, tw: 5 }, { a: -2, w: 15, amp: 0.09, tw: -4 }, { a: 36, w: 17, amp: 0.12, tw: 5 },   // (the road's side: no more than this. At 0.18 the road came out 22 degrees steep and 6 m off its ground, at 0.26 48 degrees and 20 m)
  { a: 72, w: 12, amp: 0.40, tw: 9 }, { a: 98, w: 14, amp: 0.50, tw: -8 }, { a: 119, w: 11, amp: 0.34, tw: 10 }, { a: 141, w: 16, amp: 0.28, tw: -7 },
  { a: -70, w: 11, amp: 0.36, tw: -9 }, { a: -93, w: 13, amp: 0.46, tw: 9 }, { a: -114, w: 11, amp: 0.36, tw: -10 }, { a: -136, w: 18, amp: 0.28, tw: 8 }];
const MINOR = [-58, -21, 17, 55, 85, 108, 129, -81, -103, -124, 160].map((a, i) => ({ a, w: 6 + (i % 3) * 2, amp: 0.05 + 0.03 * (i % 2) }));
const angd = x => ((x + 180) % 360 + 360) % 360 - 180;
function ridgeSum(deg, t) {
  let s = 0;
  const sharp = 1 - smooth(0.2, 0.65, t), fork = smooth(0.28, 0.6, t);
  RIDGES.forEach((R, i) => {
    // (each spur bends on its way down and stands higher and lower along its crest: knobs and saddles, never a straight chute beside it)
    const off = Math.abs(R.a) > 60 ? 1 : 0;
    const d = angd(deg - R.a - R.tw * t - (6 + 7 * off) * vnoise(t * (2.3 + 1.6 * off) + i * 3.1, i * 1.7, 31)) / R.w;
    if (Math.abs(d) >= 1) return;
    const tent = 1 - Math.abs(d), soft = (1 - d * d) * (1 - d * d);
    s += R.amp * (1 + 0.4 * off * vnoise(t * 5.1 + i * 1.9, i * 4.3, 43)) * (sharp * Math.pow(tent, 1.15) + (1 - sharp) * soft);
  });
  MINOR.forEach((R, i) => {
    const d = angd(deg - R.a - 5 * vnoise(t * 3.1 + i * 2.3, i * 0.9, 37)) / R.w;
    if (Math.abs(d) < 1) s += fork * R.amp * (1 - d * d) * (1 - d * d);
  });
  return s;
}
// off the road's side: steep from the village's edge, steepest half way, flaring out at the foot
function alp(t) { t = Math.min(1, Math.max(0, t)); return 0.25 * (t * t * (3 - 2 * t)) + 0.75 * (1 - Math.pow(1 - t, 1.9)); }
for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
  const x = (i - Half) * Cell, y = (j - Half) * Cell;
  const r = Math.hypot(x, y), phi = Math.atan2(y, x), deg = phi * 180 / Math.PI;           // phi 0 = toward the way in
  const roadW = 1 - smooth(60, 76, Math.abs(deg));
  let h = Top;
  if (r > Rs) {
    const base = roadW * RoadRun + (1 - roadW) * SideRun;
    const t0 = Math.min(1.2, (r - Rs) / base);
    // the long shoulder (+) and the short steep flank (-), the gullies' baseline, the ridges, a little wander
    const lf = (1 - roadW) * (0.10 * Math.cos((deg - 100) * Math.PI / 180) - 0.06 * Math.pow(Math.max(0, Math.cos((deg + 100) * Math.PI / 180)), 2));
    // (the cliff's middle, where its ladders stand, keeps the round shoulder at its lip: a walkable top to step off onto)
    const cliffW = smooth(140, 156, Math.abs(deg));
    const gully = roadW * 0.07 + (1 - roadW) * (0.22 - 0.12 * cliffW);
    let run = base * (1 + lf - gully + (1 - 0.8 * cliffW) * ridgeSum(deg, t0) + 0.03 * vnoise(Math.cos(phi) * 1.7 + 3, Math.sin(phi) * 1.7 - 2, 11));
    run = Math.min(run, roadW * 33700 + (1 - roadW) * 35200);   // (the road side inside the Oak Hill road's start, the rest inside the 2 m ground's patch)
    const t = (r - Rs) / run;
    const d = dome(t), rd = 0.2 * d + 0.8 * ramp(t);
    h = Top * (1 - (roadW * rd + (1 - roadW) * (cliffW * d + (1 - cliffW) * alp(t))));
    const bell = 4 * Math.min(t, 1) * (1 - Math.min(t, 1));
    h += bell * (1 - 0.8 * roadW) * 300 * vnoise(x / 6000, y / 6000, 5);
    // (round 5, second pass: scaling each bearing's slope in and out left flat chutes between the spurs and a smooth crown. Over it,
    // arêtes: a ridged noise laid out round the peak (a crest about every 18 degrees, each wandering as it runs down) with a finer one
    // on its flanks, sharp-crested, up to 35 m of relief off the road's side from just under the village to the foot; a fifth of that
    // on the road's side, where the legs must cross it)
    const wAr = smooth(0.04, 0.32, t) * (1 - smooth(0.78, 1.02, t)) * (1 - roadW) * (1 - cliffW);
    if (wAr > 0) {
      const u = deg / 9 + 1.1 * vnoise(t * 3.1 + 5, deg / 37, 51);
      const c1 = 1 - Math.abs(vnoise(u, t * 1.4 + 2, 61)), c2 = 1 - Math.abs(vnoise(u * 2.3 + 7, t * 3.3 - 4, 67));
      h += Top * wAr * (0.17 * (Math.pow(c1, 1.6) - 0.42) + 0.07 * smooth(0.15, 0.45, t) * (Math.pow(c2, 1.4) - 0.45) * (0.3 + 0.7 * c1));
    }
    if (t >= 1) h = 0;
  }
  H[i * N + j] = Math.max(0, h);
}
for (let i = 1; i < N - 1; ++i) for (let j = 1; j < N - 1; ++j) {
  const gx = (H[(i + 1) * N + j] - H[(i - 1) * N + j]) / (2 * Cell), gy = (H[i * N + j + 1] - H[i * N + j - 1]) / (2 * Cell);
  maxSlope = Math.max(maxSlope, Math.atan(Math.hypot(gx, gy)) * 180 / Math.PI);
}
for (let k = 0; k < N * N; ++k) buf.writeUInt16LE(Math.round(Math.min(65535, H[k])), 16 + 2 * k);
const out = path.join(__dirname, '..', 'Content', 'Data', 'SilverMount.r16');
fs.writeFileSync(out, buf);
console.log(`SilverMount.r16: ${N}x${N} at ${Cell / 100} m, top ${(Top / 100).toFixed(0)} m over the foot, steepest ${maxSlope.toFixed(1)} deg`);
