# The Deeps: AAA pass (2026-12-08, agent caves)

Owner: "Keep going to make it look AAA and more natural", "like Skyrim for the nature stuff". Code: `Source/Jeebsland/DeepCaves.cpp`;
material `/Game/Caves/M_DeepRock` (`Tools/deep_rock_material.py` via `Tools/BuildDeepRock.ps1`, editor closed).

## 1. The Mushroom cavern's roof specks: found and fixed at the source

Two earlier rounds chased lights, islands and cones. Measured this time (`pick=` and `hide=` on one eye): with the Deeps hidden, the
view up from the cavern shows the mountain's grass from underneath, the same yellow-green as the specks. The specks were **holes**: roof
quads wound the wrong way, so they were culled from below and the mountain's sunlit grass showed through (which is why they went only with
DirectionalLights off, and why lighting channels never helped). The builder judged each quad's turn from its first triangle's shape; on a
quad twisted by a thin fold that points the wrong way. The four cells round a grid edge already give the turn, so that is used now:
2601 quads were wrong (log `JEEBDEEP winding`). The mesh hash now covers the faces too, so server and players check the winding.

A second, smaller fault went with it: each point's normal is the field's slope over its 75 cm cell, which at thin folds disagrees with
its faces (a roof face got an "up" normal and the floor moss). The check (log `JEEBDEEP normals`) counts faces with a corner normal against
the face: 6274 before (1094 moss points on roofs), 1117 after the winding fix; those corners now take their faces' mean, are split per
side of the fold, or take the face's own normal: 0 after. Floor moss/silt also needs every face round a point to look up.
`-DeepOldNormals` (test runs) builds the old winding and normals for a before/after. Pictures: `caves_mushroom_specks_before_after.jpg`
(left before, right after; the road tunnel's blue shards in `caves_road_tunnel_before_after.jpg` were the same holes).

Crystals: deeper tint (colour raised to 1.6), glow 1.0 (was 2.5, it blew the colour to white), each crystal darker at the foot and bright at
the tip. `jeeb.Deep.CrystalGlow`.

## 2. Join time

Measured with `bash Tools/caves_net.sh TAG` (a world server and one `-JeebAutoLogin` player in the copy; from the player's Browse to its
world being built, the game thread busy throughout; the server drops a player silent for 60 s). Machine loaded by other agents both times.

| | before | after |
|---|---|---|
| player: browse to world built | 63.3 s, **timed out** (join failed) | 38.3 s, no time-out |
| player: Deeps rock | 24-27 s on the game thread, built 3 times | 12 s on worker threads, once, ready 46 s after browse |
| world server: Deeps rock | 169-186 s | 15.4 s |
| hashes | f44086a0 / e904e294 | same, server and player |

What changed:
- **AutoLogin built the world twice**: the starting screen loads the Field as a backdrop and builds the whole world behind it, then joining
  builds it again. With `-JeebAutoLogin` the backdrop world is now skipped (`JEEBWORLD starting screen skipped`), and the Deeps' rock is
  never built behind any starting screen (`JEEBDEEP menu`).
- **The player builds the rock after the join** on worker threads at low priority, a few blocks a frame into meshes (12 ms budget); if
  the player is near the caves (within 90 m of a mouth or underground inside them) it finishes at once (`JEEBDEEP rock: finished now`).
  Servers and standalone games build it before play as before. `jeeb.Deep.BuildLater 0` turns it off.
- **Sealing worked out once per grid column** (it only depends on X and Y): the same numbers, the same hash.
- **The server's rock used one thread**: a dedicated server runs `ParallelFor` single-threaded (`FApp::ShouldUseThreadingForPerformance`);
  the chunks are now shared over the task workers by hand.
- Not done: a disk cache of the mesh (not needed after the above; the hash would key it).

## 3. The look

- **Cave rock material** `M_DeepRock` (rock past the first 2.5 m inside; the mouths keep the world's ground material so they blend into the
  outside rock): the same rock as outside, plus vertex colour channels worked out per point: damp silt floors (R), wet rock (G: lake rims,
  under each drip, seeps on walls from noise) with a dark glossy sheen, crevices darker (B: rock close in front of the point), and warm
  torch bounce (A: falls off over 1.2-9.5 m from each torch). `jeeb.Deep.NewRock 0` shows the old rock, `jeeb.Deep.Wet`, `jeeb.Deep.Bounce`.
- **Haze round torches:** a soft warm glow sphere round each flame (additive, cheap). `jeeb.Deep.Haze`.
- **Drips:** water falls from stalactite tips and the roof along passages, a splash, then a wait; only the 10 lit drips nearest you move.
  `jeeb.Deep.Drips`.
- **Mouths:** stalactites and hanging roots in each mouth's first 18 m (41 of each).

## Open

- See the pictures below; owner to judge live.
