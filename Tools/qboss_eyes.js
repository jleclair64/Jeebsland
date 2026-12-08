// Prints shell variables with -ShotEyes eyes for the quest bosses' rooms (QuestBoss.cpp, 2026-12-07), read from a log's
// "JEEBQBOSS spawned <name> (<Kind>) in the <Room> at X Y Z, home X Y, floor Z" lines: node Tools/qboss_eyes.js <log>
// Per kind (W Warden, C Construct, G Goblin): _FRONT (across the room at his home), _SIDE, _CLOSE (his upper body), _HIGH (over the room), _WATCH (a wide side view for moves)
const s = require('fs').readFileSync(process.argv[2], 'utf8');
const re = /JEEBQBOSS spawned .*? \((\w+)\) in the \w+ at (-?\d+) (-?\d+) (-?\d+), home (-?\d+) (-?\d+), floor (-?\d+)/g;
let m, n = 0;
const eye = (P, z, yaw, pitch) => `${Math.round(P[0])}_${Math.round(P[1])}_A${Math.round(z)}_${yaw.toFixed(1)}_${pitch}_0`;
while ((m = re.exec(s))) {
  const K = { Warden: 'W', Construct: 'C', Goblin: 'G' }[m[1]]; if (!K) continue;
  const C = [+m[2], +m[3]], H = [+m[5], +m[6]], Z = +m[7];
  let d = [H[0] - C[0], H[1] - C[1]]; const len = Math.hypot(d[0], d[1]);
  d = len > 50 ? [d[0] / len, d[1] / len] : [1, 0];
  const l = [-d[1], d[0]];
  const at = (P, a, b) => [P[0] + a * d[0] + b * l[0], P[1] + a * d[1] + b * l[1]];
  const yawTo = (F, T) => Math.atan2(T[1] - F[1], T[0] - F[0]) * 180 / Math.PI;
  const F = at(H, -900, 0), S = at(H, -200, 800), Cl = at(H, -380, 120), Hi = at(H, -750, 0), Wt = at(H, -500, -850);
  console.log(`${K}_FRONT="${eye(F, Z + 260, yawTo(F, H), -4)}"`);
  console.log(`${K}_SIDE="${eye(S, Z + 260, yawTo(S, H), -4)}"`);
  console.log(`${K}_CLOSE="${eye(Cl, Z + 300, yawTo(Cl, H), -2)}"`);
  console.log(`${K}_HIGH="${eye(Hi, Z + 520, yawTo(Hi, H), -32)}"`);
  console.log(`${K}_WATCH="${eye(Wt, Z + 330, yawTo(Wt, at(H, -250, 0)), -14)}"`);
  n++;
}
if (!n) { console.error('qboss_eyes: no JEEBQBOSS spawned lines'); process.exit(1); }
// the Tusk Crown on the Lair's floor, close up from four sides facing the room (CROWN_A..D): its model checked in the game's light
{
  const c = s.match(/find prop SM_TuskCrown at (-?\d+),(-?\d+),(-?\d+)/), g = s.match(/JEEBQBOSS spawned .*? \(Goblin\) in the \w+ at (-?\d+) (-?\d+) (-?\d+)/);
  if (c && g) {
    const P = [+c[1], +c[2]], Z = +c[3], M = [+g[1], +g[2]];
    const base = Math.atan2(M[1] - P[1], M[0] - P[0]);
    ['A', 'B', 'C', 'D'].forEach((k, i) => {
      const a = base + (i - 1.5) * 0.6, E = [P[0] + 110 * Math.cos(a), P[1] + 110 * Math.sin(a)];
      const yaw = Math.atan2(P[1] - E[1], P[0] - E[0]) * 180 / Math.PI;
      console.log(`CROWN_${k}="${Math.round(E[0])}_${Math.round(E[1])}_A${Math.round(Z + (i % 2 ? 55 : 95))}_${yaw.toFixed(1)}_${i % 2 ? -18 : -38}_0"`);
    });
  }
}
