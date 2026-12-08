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

## 4. The mouths after the Silver Point terrain merge (main 614a9dda)

Checked by walking, not by pictures: `-DeepWalk=3_4+1_2+2_0 -DeepWalkEnds=6` walks only into and out of each mouth (30 legs, ~7 min).
Before: Foot Mouth had a 1.5 m pit in front of its lip (the rock's hidden ground lay 1.5 m under the real ground; now 35 cm by the
mouths). The Road Mouth was buried by a 2-3 m bank of hillside at its lip, and the Summit Mouth stood 3.7 m over a hollow in front (both
from the new terrain). Now each mouth has an **approach** (`Approach()` in DeepCaves.cpp): a trench of air from the floor through any
bank in front of the lip (ground triangles in it cut, `CutsTri`), a ramp falling to the ground 9 m out, and rock filling a hollow under
it. Hash `57cfe8af` (plan b5da5975). **All five mouths walk in and out: 30 of 30 legs.** Picture: `caves_mouths_after_merge.jpg`
(0 North Cliff, 2 South Cliff, 4 Road, 6 Foot, 10 Road close, 11 Summit close).

Still wrong to the eye (walkable, cosmetic):
- **Road Mouth** (4): a rock-faced cut shows in the hillside below the road, in front of the mouth.
- **Foot Mouth** (6): the rock spill over the pit is a dark tongue with jagged ground-cut edges.
- **Summit and cliff mouths** (11, 0, 2): a pale flat slab on the mouth floor (older than this pass).
Different approach next time (stop retuning the field): sculpt the ground itself at each mouth. Give WorldTerrain a small "mouth pad"
hook (flatten the terrain's own height to the floor in front of each lip, blended out over 10 m), so the grass, road and ground material
run into the mouth and the rock needs no trench, ramp or cuts. For the pale slab: pick it with `-ShotEyesSet pick=` to name the mesh first.

## Open

- See the pictures below; owner to judge live.
- Not run after the mouth fix (stopped by the coordinator): the 120 fps drip film, the solo frame cost on HIGH, and a server+player hash
  and join-time check on the final build (last checked before the merge: hashes matched, join 38.3 s).
- Mouth looks above (Road cut, Foot spill, pale slab).
