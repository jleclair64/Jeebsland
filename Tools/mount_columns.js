// Columns on Silver Point's mountain, measured (2026-12-09, agent terrain; 'the cliff's ragged ends stand up as columns'):
//   node Tools/mount_columns.js TAG [R m, default 10] [MIN m, default 8]     (TAG: a scan, bash Tools/mount_scan.sh TAG)
// The scan's 2 m heights less their morphological opening by a flat disc of R: what stands MIN or more over ground it is narrower than
// 2 R across: columns, fins, needles, and also real summits and the outer corners of cliff ledges (read the list by place). Before the
// wear (SilverShape.ini Wear): 204 within 330 m, 17,688 m2, the tallest 99 m.
'use strict';
const fs = require('fs'), path = require('path');
const DIR = path.join(__dirname, '..', 'Saved', 'MountScan');
const tag = process.argv[2], R = +(process.argv[3] || 10), MIN = +(process.argv[4] || 8);
const meta = JSON.parse(fs.readFileSync(path.join(DIR, tag + '_meta.json'), 'utf8'));
const b = fs.readFileSync(process.env.OVER || path.join(DIR, tag + '_mount.f32')); const A = new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length));
const g = meta.mount, N = g.nx, r = Math.round(R * 100 / g.step);
function morph(src, min) { // separable-ish disc approximated by two passes of a square would be a square; use true disc (slow but fine)
  const out = new Float32Array(N * N); const offs = []; for (let a = -r; a <= r; ++a) for (let c = -r; c <= r; ++c) if (a * a + c * c <= r * r) offs.push([a, c]);
  for (let i = 0; i < N; ++i) for (let j = 0; j < N; ++j) { let v = min ? 1e9 : -1e9; for (const [a, c] of offs) { const x = Math.min(N - 1, Math.max(0, i + a)), y = Math.min(N - 1, Math.max(0, j + c)); const s = src[x * N + y]; if (min ? s < v : s > v) v = s; } out[i * N + j] = v; }
  return out;
}
const op = morph(morph(A, true), false);
const [cx, cy] = meta.mid, PhiE = meta.wayIn; const angd = x => ((x + 180) % 360 + 360) % 360 - 180;
const seen = new Uint8Array(N * N); const list = []; let total = 0;
for (let k = 0; k < N * N; ++k) { if (seen[k] || A[k] - op[k] < MIN * 100) continue; const st = [k]; seen[k] = 1; let n = 0, mx = 0, mk = k;
  while (st.length) { const q = st.pop(); ++n; const e = A[q] - op[q]; if (e > mx) { mx = e; mk = q; } const i = Math.floor(q / N), j = q % N;
    for (const [a, c] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { const x = i + a, y = j + c; if (x < 0 || y < 0 || x >= N || y >= N) continue; const z = x * N + y; if (!seen[z] && A[z] - op[z] >= MIN * 100) { seen[z] = 1; st.push(z); } } }
  const x = g.x0 + Math.floor(mk / N) * g.step, y = g.y0 + (mk % N) * g.step; const rr = Math.hypot(x - cx, y - cy) / 100; if (rr > 330) continue;
  total += n; list.push({ x, y, z: A[mk] / 100, ex: mx / 100, n, r: rr, cl: angd((Math.atan2(y - cy, x - cx) - PhiE) * 180 / Math.PI - 180) }); }
list.sort((a, c) => c.ex - a.ex);
console.log(`COLUMNS ${tag}: stand over the ground opened by a ${R} m disc by ${MIN} m+: ${list.length} within 330 m, ${total * 4} m2; tallest:`);
for (const l of list.slice(0, +(process.env.TOP || 25))) console.log(`  ${l.x} ${l.y} z ${l.z.toFixed(0)} m, +${l.ex.toFixed(1)} m, ${l.n * 4} m2, ${l.r.toFixed(0)} m out, ${l.cl.toFixed(0)} deg from the cliff's middle`);
if (process.env.SAVE) fs.writeFileSync(process.env.SAVE, Buffer.from(op.buffer));
