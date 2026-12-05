// Prints shell variables with -ShotEyes eyes for the boss cave, read from a log's JEEBCAVE 7 / JEEBCAVE eyes 7 / JEEBBOSS spawned lines: node Tools/boss_eyes.js <log>
const s = require('fs').readFileSync(process.argv[2], 'utf8');
const m = s.match(/JEEBCAVE 7 [^:]*: mouth (-?\d+) (-?\d+) floor (-?\d+) heading (-?\d+)/), b = s.match(/JEEBBOSS spawned .* at (-?\d+) (-?\d+) (-?\d+) in .*chamber middle (-?\d+) (-?\d+)/), e = s.match(/JEEBCAVE eyes 7: near \S+ mid \S+ passage (\S+) chamber (\S+)/);
if (!m || !b || !e) { console.error('boss_eyes: lines not found'); process.exit(1); }
const M = [+m[1], +m[2]], H = [+b[1], +b[2]], Z = +b[3], C = [+b[4], +b[5]];
let d = [H[0] - C[0], H[1] - C[1]]; const n = Math.hypot(d[0], d[1]); d = [d[0] / n, d[1] / n]; const l = [-d[1], d[0]];
const yin = Math.atan2(d[1], d[0]) * 180 / Math.PI;
const hs = s.match(/JEEBCAVE search Trollmaw Cave:.*heading (-?[\d.]+)/); const ym = hs ? +hs[1] : +m[4];
const dm = [Math.cos(ym * Math.PI / 180), Math.sin(ym * Math.PI / 180)], lm = [-dm[1], dm[0]];
const at = (P, a, b2, v, w) => [P[0] + a * v[0] + b2 * w[0], P[1] + a * v[1] + b2 * w[1]];
const eye = (P, z, yaw, pitch) => `${Math.round(P[0])}_${Math.round(P[1])}_${z}_${yaw.toFixed(1)}_${pitch}_0`;
const A = z => 'A' + Math.round(Z + z);
const out = {
  NEAR: eye(at(M, -1400, 0, dm, lm), 220, ym, -3), MID: eye(at(M, -4000, 0, dm, lm), 700, ym, -6), FAR: eye(at(M, -9000, 0, dm, lm), 1500, ym, -5),
  MOUTH: eye(at(M, -650, 0, dm, lm), 250, ym, 2), MSIDE: eye(at(M, -900, 1000, dm, lm), 350, ym - 48, -3), MTOP: eye(at(M, 300, -900, dm, lm), 1500, ym + 80, -50),
  PASSAGE: e[1], CHAMBER: e[2],
  WIDE: eye(at(C, -850, 0, d, l), A(300), yin, -5), HIGHV: eye(at(C, -600, 0, d, l), A(850), yin, -32),
  FRONT: eye(at(H, -900, 0, d, l), A(300), yin, 0), SIDE: eye(at(H, 0, 900, d, l), A(300), yin - 90, 0), OTHER: eye(at(H, 0, -900, d, l), A(300), yin + 90, 0),
  BACK: eye(at(H, 450, 0, d, l), A(330), yin + 180, 0), FACE: eye(at(H, -420, 0, d, l), A(450), yin, 3),
  CLUBF: eye(at(H, -380, -220, d, l), A(230), yin, -8), CLUBS: eye(at(H, -60, -560, d, l), A(230), yin + 90, -8), CLUBB: eye(at(H, 330, -260, d, l), A(260), yin + 180, -12),
  WATCH: eye(at(H, -350, 1150, d, l), A(380), yin - 90, -10), DOOR: eye(at(C, 300, 0, d, l), A(260), yin + 180, 0),
};
for (const k in out) console.log(`${k}="${out[k]}"`);
