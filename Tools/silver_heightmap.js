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
for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) {
  const x = (i - Half) * Cell, y = (j - Half) * Cell;
  const r = Math.hypot(x, y), phi = Math.atan2(y, x);           // phi 0 = toward the way in
  const roadW = 1 - smooth(80, 100, Math.abs(phi) * 180 / Math.PI);
  // (round 4, 2026-11-29: a second, finer wander of the foot off the road's side, so the plan is less of a circle)
  const run = (roadW * RoadRun + (1 - roadW) * SideRun) * (1 + 0.06 * vnoise(Math.cos(phi) * 1.7 + 3, Math.sin(phi) * 1.7 - 2, 11) + 0.035 * (1 - roadW) * vnoise(Math.cos(phi) * 4.3 - 1, Math.sin(phi) * 4.3 + 5, 17));
  let h = Top;
  if (r > Rs) {
    const t = (r - Rs) / run;
    h = Top * (1 - drop(t, roadW));
    // broad shoulders: three long soft spurs down the sides (never on the road side), a few metres each, fading at top and foot
    // (round 4: the spurs were 6 m on a 230 m peak and could not be seen. Off the road's side they are now 15 m, rise by a third of
    // the way down and run on past the foot as low ridges into the land, so the mountain's skirt is lobed; the road's side keeps 1.2 m)
    const bell = 4 * Math.min(t, 1) * (1 - Math.min(t, 1));
    const lobe = Math.pow(Math.max(0, Math.cos(3 * phi + 0.9 + 0.4 * t)), 3);
    const skirt = smooth(0.08, 0.45, t) * (1 - smooth(0.8, 1.1, t));
    h += bell * (0.2 * lobe * 600 + (1 - 0.8 * roadW) * 300 * vnoise(x / 6000, y / 6000, 5));
    if (t >= 1) h = Math.max(0, h * (1 - smooth(1, 1.15, t)));
    h += skirt * (1 - roadW) * (lobe * 1500 + 250 * vnoise(x / 3700, y / 3700, 23));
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
