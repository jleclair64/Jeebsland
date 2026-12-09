// Waterfall test eyes from the set piece's own frame (Tools/fall_rock.py): node Tools/fall_eyes.js "ex,eu,ez>tx,tu,tz[@sun]" ...
// (metres: x along the river's down from the fall's foot, u across, z over the river) -> -ShotEyes entries (absolute heights).
const m = require('../Art/Waterfall/site0.json');
const out = process.argv.slice(2).map(a => {
  const [eye, rest] = a.split('>'); const [tgt, sun] = rest.split('@');
  const [ex, eu, ez] = eye.split(',').map(Number), [tx, tu, tz] = tgt.split(',').map(Number);
  const W = (x, u) => [m.foot[0] + (m.down[0] * x + m.across[0] * u) * 100, m.foot[1] + (m.down[1] * x + m.across[1] * u) * 100];
  const [X, Y] = W(ex, eu), [TX, TY] = W(tx, tu);
  const yaw = Math.atan2(TY - Y, TX - X) * 180 / Math.PI, pitch = Math.atan2((tz - ez) * 100, Math.hypot(TX - X, TY - Y)) * 180 / Math.PI;
  return `${X.toFixed(0)}_${Y.toFixed(0)}_A${(m.river + ez * 100).toFixed(0)}_${yaw.toFixed(1)}_${pitch.toFixed(1)}_${sun || 0}`;
});
console.log(out.join('+'));
