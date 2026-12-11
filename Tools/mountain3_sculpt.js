// Silver Point's mountain sculpt for the game (2026-12-11, agent mountain3): writes Content/Data/SilverSculpt.bin, the change in height
// over the game's own finished ground that JeebSculpt (MountSculpt.cpp) adds last in JeebTerrain::HeightAt.
//   node Tools/mountain3_sculpt.js [--noshoulder]
// Reads Saved/MountScan/base_* (today's game ground with no sculpt: bash Tools/mount_scan.sh base -NoSculpt) and the bake-off's winning sculpt as a
// change over the ground it was made on (Docs/Bakeoff/codex/codex_mount.f32 minus Docs/Bakeoff/base/base_mount.f32, Tools/bakeoff_codex.js), adds the village's shoulders (below) and writes the scan-format tag m3
// (Saved/MountScan/m3_*) so Tools/mount_profile.js and mount_render.js measure and draw it offline. Deterministic: no randomness.
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..'), DIR = path.join(ROOT, 'Saved', 'MountScan');
const opts = new Set(process.argv.slice(2));
const f32 = p => { const b = fs.readFileSync(p); return Float32Array.from(new Float32Array(b.buffer, b.byteOffset, b.length / 4)); };
const meta = JSON.parse(fs.readFileSync(path.join(DIR, 'base_meta.json'), 'utf8'));
const base = f32(path.join(DIR, 'base_mount.f32'));
const codex = f32(path.join(ROOT, 'Docs', 'Bakeoff', 'codex', 'codex_mount.f32')), bake = f32(path.join(ROOT, 'Docs', 'Bakeoff', 'base', 'base_mount.f32'));
const g = meta.mount, N = g.ny, count = g.nx * N;
if (base.length !== count || codex.length !== count || bake.length !== count) throw new Error('grid size mismatch');
// (where today's ground moved since the bake-off, e.g. a mouth refitted, the protected ground keeps today's height: only the sculpt's change is carried)
const out = Float32Array.from(base, (z, k) => z + (codex[k] - bake[k]));   // cm

// ---------------------------------------------------------------- the village's shoulders (step 2)
if (!opts.has('--noshoulder') && (meta.plots || process.env.M3_FORCE)) require('./mountain3_shoulder.js')(meta, base, out);

// ---------------------------------------------------------------- write
const delta = Float32Array.from(out, (z, k) => z - base[k]);
const head = Buffer.alloc(24); head.write('SSC1', 0, 'ascii'); head.writeInt32LE(g.nx, 4); head.writeInt32LE(g.ny, 8);
head.writeFloatLE(g.x0, 12); head.writeFloatLE(g.y0, 16); head.writeFloatLE(g.step, 20);
fs.writeFileSync(path.join(ROOT, 'Content', 'Data', 'SilverSculpt.bin'), Buffer.concat([head, Buffer.from(delta.buffer)]));
fs.writeFileSync(path.join(DIR, 'm3_mount.f32'), Buffer.from(out.buffer));
// the 4 m world grid: the change resampled onto it (bilinear), the rest as base
const bw = f32(path.join(DIR, 'base_world.f32')), w = meta.world;
for (let i = 0; i < w.nx; i++) for (let j = 0; j < w.ny; j++) {
  const gx = (w.x0 + i * w.step - g.x0) / g.step, gy = (w.y0 + j * w.step - g.y0) / g.step;
  if (gx < 0 || gy < 0 || gx >= g.nx - 1 || gy >= g.ny - 1) continue;
  const I = Math.floor(gx), J = Math.floor(gy), fx = gx - I, fy = gy - J, d = delta;
  bw[i * w.ny + j] += (d[I * N + J] * (1 - fx) + d[(I + 1) * N + J] * fx) * (1 - fy) + (d[I * N + J + 1] * (1 - fx) + d[(I + 1) * N + J + 1] * fx) * fy;
}
fs.writeFileSync(path.join(DIR, 'm3_world.f32'), Buffer.from(bw.buffer));
for (const f of ['meta.json', 'water.u8']) fs.copyFileSync(path.join(DIR, 'base_' + f), path.join(DIR, 'm3_' + f));
let lo = 0, hi = 0; for (const v of delta) { lo = Math.min(lo, v); hi = Math.max(hi, v); }
console.log(`SilverSculpt.bin ${g.nx}x${g.ny} at ${g.step} cm, ${(lo / 100).toFixed(1)} to +${(hi / 100).toFixed(1)} m`);
