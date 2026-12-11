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

## 5. Mouth pads: the ground sculpted at each mouth (2026-12-08, agent mouths)

Done as section 4 said: the ground itself is shaped, and the approach (trench of air, rock ramp, cut ground triangles) is gone.
- **`JeebTerrain::MouthPad`** (WorldTerrain.cpp, called last in `HeightAt`): in front of the Road, Foot and Summit mouths the ground is
  level at the floor (15 cm under it, so the rock floor overlaps the grass at the lip) across the frame's width and out to the pad's
  length, then rises or falls back to the land at 0.75 (cut) / 0.8 (fill), eased in over 3 m, faded out between 7 and 17 m. The cut keeps
  the frame's whole width clear (9 m); the fill only a way out as wide as the passage (5.2 m), so a pit beside the way is not filled into a
  terrace. Past the way out no more than 4.5 m is cut or filled (softly); the hill over the passage is never touched (logged: moved 0.00 m).
  Edges wander with noise. No pad at the two cliff mouths (they open onto a sheer face).
- **`SetPads`** (DeepCaves.cpp, end of `JeebDeep::Prepare`): the mouths are placed on the bare ground, then each pad's length (out to
  where the ground has come down to the floor; a hollow that rises again within 15 m is filled whole) and its tilt across (the ground's
  fall, at most 0.25; the Road Mouth's road keeps its grade) are measured and set. Everything built after (ladders, road houses, the
  ground's smoothing, every mesh, grass and tree) sees the new ground. Log `JEEBDEEP pad <mouth>` (length, width, cut, fill, hill moved)
  and `JEEBDEEP padmap before|after` (a 7 x 9 map of each apron in dm). `-NoMouthPads` (test builds) shows the bare ground.
- Trees and grass tufts keep off a 6 m trodden way out over each apron (`Covered`); the grass otherwise runs right up to the frame.
- **The pale slab** was picked (`JEEBEYEPICK ... DeepCaves ... M_Ground`, normal straight up, at the floor's height): the first 2.5 m of
  cave are drawn with the world's ground material, measured as a ball round a point 2 m over the floor; the walls lie outside that ball,
  but the floor cut it in a disc 3 m across, coloured as worn rock. A floor point from the frame's front in now takes the cave rock like
  the walls beside it (`MouthFloor`). Gone at all five mouths.
- Numbers: Road Mouth level 3.0 m out (cut up to 4.5 m, fill 2.2 m), Foot 2.5 m (cut 1.7, fill 2.8; tilt 0.25), Summit 6.5 m (cut 5.5,
  fill 5.6 past the way out; tilt -0.25). Plan hash unchanged `b5da5975`; pads `753649b7`; Deeps mesh `c536ab0e` (was `57cfe8af`);
  finished ground (JEEBOPEN) `efca45f8` (was `271112e4`), JEEBHILLS `600173d6` (was `74130da8`), JEEBSMOOTH Silver Point `5e0fe64f`.
- **Walk:** `-DeepWalk=3_4+1_2+2_0 -DeepWalkEnds=6`: **30 of 30 legs** into and out of all five mouths.
- Pictures: `caves_mouth_pads.jpg` (left the pictures of section 4, right the same views now), `caves_mouth_pads_10m_30m.jpg` (each mouth
  from about 10 m and 30 m). Test: `bash Tools/mouth_shots.sh shots|walk|cost`.
- Two rounds: first the Summit's apron had no cap and cut its hillside 14 m deep (stone walls); then a cap sagged the way out 40 cm into
  its hollow and the caves' hidden ground showed through as a dark shard (picked). Now the way out itself is never capped.

Still to judge: the Summit Mouth sits on a steep cross-slope; 30 m out the mountain's own stone walls stand to its left (they are there
without the pad too, `-NoMouthPads`; the 4.5 m cut makes them a little taller). A tree now stands about 10 m in front of the Foot Mouth
(the approach used to keep 10 m clear), so from 30 m it reads as a cave in the woods.

**Drip film (120 fps, HIGH, camera turning; `caves_drip_film.jpg`):** a falling drop is one crisp copy in every frame, no ghost or trail.

**Frame cost (solo, HIGH, 1920x1080, editor game build, `bash Tools/mouth_shots.sh cost`), frame / GPU ms:** Great cavern 6.4 / 5.2,
lit passage 7.3 / 4.8, Road Mouth from 10 m 5.5 / 4.1, Foot Mouth 6.3 / 5.4, Summit Mouth 6.3 / 4.3 (all well under the 7.1 ms of 140 fps).

**Server and player build the same world** (`bash Tools/map_net.sh 200`, hash values compared): pads `753649b7`, plan `b5da5975`,
Silver Point's pits `d3b170ee`, ladders `b4659634`, smoothing `5e0fe64f`, JEEBHILLS `600173d6`, JEEBOPEN `efca45f8`, Deeps mesh
`c536ab0e`, forest `cdf06a18` all equal on both builds of the player's machine (houses differ only because the server makes solids only).
It did not at first: a player's machine builds the world twice (behind the starting screen, then on joining), and the second build's plans
were worked out on ground that still held the first build's pads, smoothing and Silver Point pit fill. The pit search then found other
pits (player `4a64ece8`/`6749cfa4`, server `d3b170ee`) and the whole mountain, its ladders and the Deeps' rock differed from the
server's. That was there without the pads too (`-NoMouthPads`), from the pit fill. Now `BuildWorld` starts on the bare ground every time:
`JeebSmooth::Reset()` and no pads at its start, the pit grid cleared before its search, the same pads set again on a second build.

## Open

- See the pictures; owner to judge live.
- Section 5's two notes (the Summit Mouth's cross-slope walls, the tree before the Foot Mouth).

## 6. Mouths finished (2026-12-08, agent mouths, second pass)

Picture `caves_mouths_finish.jpg` (left: section 5, right: now; each mouth from about 10 m and 30 m).
- **Green floors inside the mouths:** picked (`pick=`): the first 2.5 m of floor at every mouth is DeepCaves' own mesh on the world's ground
  material, drawn with its floor moss (a flat green carpet), and the cave rock's own moss took over near the mouths. Now `MouthGrass()` fades
  the apron's grass out of the floor from the frame's front to 2 m in (none at the two cliff mouths, which have no apron), and the cave rock's
  floor moss only starts about 3.5 m in. The floor in the mouth is bare cave rock.
- **Summit Mouth's stone walls:** picked: not Silver Point's pad walls but WorldTerrain's own steep faces (chunk of the mountain), long
  jagged triangles. Two causes: the ground smoothing holds a 25 m disc round every Deeps mouth, so the mountain's cliff facets stayed unrelaxed
  there (now 10 m at the Summit Mouth only, `GroundSmooth.cpp`); and the pad's cut was capped at 4.5 m and faded out over 10 m. The Summit pad
  now has `Soft` (Terrain.h): a gentler cut (0.5), reach 42 m, cap 14 m, fade from 9 m (cut up to 13.2 m, fill 7.4 m).
- **Trees before the Foot Mouth:** `JeebDeep::Apron` (the apron's length plus 3 m, 8 m each side, wobbled edge) via `JeebCaves::CoveredSolid`
  keeps trees, bushes and stones off every mouth's apron (OakForest, Bushes, ForestFloor). Grass is unaffected.
- **Houses hash:** logged every hashed value in full precision on both sides: x, y, yaw and all pad walls are bit-identical; only Z differs,
  by at most 0.07 cm, because the seat reads the mesh's own box (the server holds the collision model, a slightly different mesh). Z is no
  longer hashed (it follows from the ground and mesh). House hashes now match.

## 7. Finishing pass (2026-12-09, agent banker)

Picture `caves_finish2.jpg` (left before, right after: the Road Mouth from 10 m and close, the Foot Mouth, a lit passage, the Mushroom cavern, both
Crystal grottos), `caves_finish2_close.jpg` (after: mushrooms close, the Construct's shards, the violet grotto's crystals, the Foot Mouth from 30 m). Mesh hash unchanged (74caf48e), plan hash unchanged (b5da5975).
- **Pale slab on the mouth floors (Road, Foot, Summit, both cliff mouths):** picked: the DeepCaves mesh's floor on `M_DeepRock` (section
  1) from the frame in. The floor colour (vertex red) was held off for the first 1-4 m (to stop section 6's green carpet), so the floor
  showed the rock's own top: the pale hill rock seen from above, lit by the sky. Now the floor colour runs from the frame in, and
  `M_DeepRock` makes a mouth's floor trodden earth (dark brown with grit, a few ragged moss patches where daylight reaches, breaking the line
  where the apron's grass stops), turning to the damp silt deeper in (`Tools/deep_rock_material.py`). Vertex colours only: no hash change.
- **Road Mouth cut below the road and the Foot Mouth's dark tongue:** gone already since section 5 (the mouth pads); checked again from
  30 m (`svA_12`, `svA_13` in the survey): grass and road run to the frames, no rock cut, no tongue.
- **Thin pale lines across every passage floor (and the "steps" on ramps):** found by switching one thing per eye on the same view
  (`exec=viewmode~unlit`, `ShowFlag.Specular~0`, SSR, reflection captures, point lights, then `jeeb.Armour.Glint=0`): they are the armour
  glint, a shine-only directional "sun" on lighting channel 1, the channel the caves' rock, crystals and props are on for their torches.
  Shadowless, it shone on every floor deep underground; it also made the white rim round drip puddles. The glint now fades out as this
  machine's camera goes into a cave (`ACaves::CameraInside`, DayNight.cpp). The mesh's floors were measured smooth (a 58-point height
  profile down a passage with `pick=`), so the field and mesh were left as they were (an attempt at exact floor crossings changed nothing
  and was taken out).
- **Mushrooms:** were an engine cylinder under a squashed engine sphere. Now turned meshes built on players' machines (`AddShroom`): a
  stem that flares at its foot and bows, a domed cap with a wavering rolled rim, glowing spots on a darker crown and the rim brightest,
  fine glowing gills under it, and 1-4 small ones round each big one (57 mushrooms, 59.5k triangles, 3 meshes). Colours between the soft
  cap colour and its pure tint (rich, not neon). The planner's draws are unchanged, so everything placed after keeps its place, and the
  tall ones keep their old collision ball, unseen (`hidden`): the server's world is unchanged.
- **Crystals:** a new opaque material `/Game/Caves/M_DeepGem` (built with M_DeepRock): a deep saturated body, the facets' edges glowing
  more than their faces, each facet its own brightness, a pale hot core only at the tip, glassy (roughness 0.1). Each crystal is an uneven
  six-sided prism, narrower at the top, its point off-centre. The Shardheart Construct's shards (QuestBoss.cpp) use it too, with the same
  deepened tint: they read blue and violet instead of pale pink and white. `jeeb.Deep.CrystalGlow` still sets their glow.
- **Yellow specks in the Mushroom cavern:** none seen in this pass from the room's eye or looking up; the glint's lines were the last
  thing lighting the rock from a "sun" down there.
- **Frame cost** (one solo window, HIGH 1920x1080, `bash Tools/caves_finish.sh cost`): Mushroom cavern 5.79 / 5.72 ms frame (GPU
  4.37 / 4.35) with the new mushrooms and crystals, 5.57 (GPU 4.39) with all 27 gem meshes hidden: no GPU cost. Road Mouth from 10 m
  5.53 ms (GPU 4.15), as before (5.5 / 4.1 in section 5). The mushrooms add 59.5k triangles (3.73 M in the cavern's view).
- **Still wrong:** the Summit Mouth's floor still reads grey under snow and fog (it is the weather, not the slab); the mushroom caps
  are smooth, with no fine surface texture up close.

## 8. Snow in the caves, light through the rock, mouth colour (2026-12-11, agent caves)

Measured with a new check, `-CaveCheck` (test builds, `CaveCheck.cpp`, about 4 s once the rock is made, `JEEBCAVECHECK` lines): every
cave's rock (205 meshes, 1.25 M triangles), sampled every 3 m along every passage and room of The Deeps and the eight older caves.
- **Snow inside (owner picture 68):** the flakes fall in a 30 m box round the camera and were hidden only under town roofs, so near a
  mouth, and wherever the old inside test (`JeebCaves::InsideAt`, distance to the mouth) was low, they fell through the hill into the
  passage. Old test: 7 of 5837 passage points read "outside", 16 of 58 mouth-frame points could show snow. Fix at the source: one
  under-rock test, `JeebCaves::Underground` (the old test, or 1.2-4 m of ground over the point), drives `ACaves::CameraInside` and so
  every sky effect (snow, storm, fog, fireflies, glint, mist); and each flake is hidden when it is under the ground at its own spot
  (`JeebCaves::UnderGround`). Now 2 points low, 0 can show snow. `caves_snow_inside.jpg`: Storm Peak Cave, left old (flakes), right new.
  `jeeb.Test.OldUnderRock 1` brings the old test back for comparing.
- **Holes (owner picture 69):** 247,590 rays out of 5,895 points: 0 leave through the ground away from a mouth; 3 rays see a face from
  behind, in 2 places deep in The Deeps (62294 64091 3800, 42381 48486 3694; not the picture's place). Open edges: 9 cracks, all
  40-47 cm under the ground (unseen). No holes to fix.
- **The light was the lights:** none of the 751 cave lights cast shadows, so each lit any rock facing it within its reach, through
  rock: 658 lights lit 69,447 hidden faces (brightest 4.4, where 1 = the light itself at 2 m). Most (67,092 faces) are round a bend
  of the light's own passage; 93 lights reach another passage (689 faces). The carried light is the worst: the Glimmer reaches 22 m
  (12-09) and the torch 11.5 m, so a sharp crescent shows on rock round a bend ahead: the picture. Fix: your own torch or Glimmer
  casts shadows while you are underground (`jeeb.Light.CarryShadows`, channel 1 only then, so the open ground never draws into it);
  all the rock now casts shadows (deep rock is on lighting channel 1 only, and the engine pairs a light and a caster only on a shared
  channel, so the sun's shadow maps are unchanged). Cost, measured (solo, editor, 1280x720, two passages): +4.0 to 4.3 ms frame
  (+3.1 ms GPU, +510 draws) while you carry a light underground; `jeeb.Light.CarryShadows 0` takes it away. Worth a performance review.
- **Shadowed wall torches, measured and left off:** one shadowed pool torch costs about 4.4 ms frame (3.1 ms GPU, +500 draws) at a lit
  passage, six cost 4-22 ms, and wall-mounted torches throw hard faceted shadows from the wall's own bumps
  (`caves_torch_shadows_option.jpg`: left off, right on). Kept as options: `jeeb.Deep.Shadows N` (the N nearest Deeps torches and
  glows), `jeeb.Cave.Shadows 3` with `jeeb.Cave.ShadowNear N` (the older caves' lights).
- **Mouth colour (owner picture 61):** `-CaveCheck`'s `mouth-look` lines compare what the world's ground material gets on a frame and on
  the hillside round it: the same vertex colour (rock), normals (0 corners against their face) and snow; only the second UV's V
  differed: the world's cliff walls carry 1 + paleness there, the frames 0 (the unlit view showed the frame's base colour itself dark,
  so not light or shadow). Frame points now take what the ground gives at that spot (steep: the walls' V and capped snow; flatter: the
  moor's). `caves_mouth_colour.jpg`: the two cliff mouths at the low sun, left before, right after. Vertex data only: mesh hash unchanged.
- **Still wrong:** the protruding frame's rim edges stay darker than the cliff face; other players' carried lights stay shadowless
  (cost); the Deeps' "Warm" bounce colour is by distance only (no line of sight). Codex's second look on the mouths was not had:
  its plan's usage limit was reached.

## 9. The carried light's shadows for under 0.5 ms (2026-12-11, agent caves, second pass)

Section 8's fix (your own torch or Glimmer casts shadows underground) cost +3.1 ms GPU and +3.4 to 4.1 ms frame. Measured, not guessed
(editor, solo, 1280x720, your torch, two Deeps passages; frame / GPU ms):
- **Where the 4 ms went (ProfileGPU):** the torch's cube shadow took 3.02 ms, of which **2.91 ms was "Nanite Cubemap"**: the engine runs
  Nanite's whole culling and drawing once per cube face (6 x about 0.48 ms) for every shadowed point light, whatever is near it; the cave
  rock itself took 0.11 ms. There is no switch per light (ShadowDepthRendering.cpp), so shorter reach, lower resolution (0.5: no gain),
  a spot light (still one Nanite pass, about 0.5 ms) or leaving the knight's own body out (15 draws) could not fix it.
- **The fix:** while your own carried light casts shadows deep inside a cave, Nanite meshes are left out of the shadow maps
  (`r.Shadow.Nanite 0`, set by `ACaves::Tick`, put back the moment the light stops, you leave, or the level ends; `JEEBCAVE Nanite shadows
  off/back` in the log). Nothing Nanite in the caves casts shadows, and "deep inside" (`ACaves::bDeepInside`: under rock and 10 m or more in
  from a mouth) keeps the open land and the sun's shadows out of sight; carried lights cast shadows only there (before: from 2 m of rock over
  you). Result, no carried shadows / carried shadows from the drawn rock: passage 1 7.11 / 6.82 frame, 4.93 / 4.67 GPU; passage 2 7.42 / 7.25,
  5.66 / 4.91. It is cheaper than no shadows at all, because the sun's own Nanite shadow pass (0.3-0.6 ms) stops too; against no shadows
  with Nanite also out it costs +0.2 to +0.3 ms GPU. At Glimmer's 22 m reach (the torch set to 2200 for a run): 7.46 / 7.45 and 7.35 / 7.42
  frame, 4.94 / 4.69 and 5.68 / 4.91 GPU.
- **Tried and dropped: a hidden shadow shell** (the cave field's surface 60 cm into the rock on a 1.5 m grid, 199 meshes, 367k triangles,
  1.5 s more building, drawn only into shadows). Once Nanite was out it cost the same as the drawn rock, and the check below found it blocks
  only 13% of a carried torch's lit-through light (67% of a Glimmer's): most of it is hidden by rock shallower than the shell. Kept for
  comparing: start with `-dpcvars=jeeb.Deep.ProxyDepth=60`, then `jeeb.Light.CarryShadows 2`.
- **Check tool:** `-CaveCheck` now also logs `JEEBCAVECHECK shell <kind>` lines (with a shell built): carried torches and Glimmers at every
  8th Deeps passage point, the share of their lit-through light the shell blocks and of their true light it wrongly darkens (0.00%).
- **Settings:** `jeeb.Light.CarryShadows` 1 (default: from the drawn rock, deep inside), 2 (the shell, if built), 0 off;
  `jeeb.Cave.NaniteShadowsOff 0` keeps Nanite in (the old 4 ms); `jeeb.Light.CarryShadowRes` (shadow resolution, x).
- `caves_carry_shadow.jpg`: your torch at the Deeps' worst wall-torch leak, left shadowless, right shadowed by the drawn rock (the
  shell looked the same). The wall shows no false dark patches; your knight now throws his own shadow on the wall.
- **Still wrong:** within 10 m of a mouth your light casts no shadow (Nanite would cost the 4 ms there, and the sun's tree shadows outside
  would vanish); other players' carried lights stay shadowless; wall torches stay shadowless by default (`jeeb.Deep.Shadows N` now cheap
  only while your own light is shadowed); not yet tried in a package or on a second machine.
- **Codex (--eyes, both pictures):** the shadowed torch looks plausible (no banding, not too dark) but a still cannot show contact
  shadows or a bend while moving; it warned that `r.Shadow.Nanite 0` is global (checked: every Nanite mesh in the caves casts no shadow
  anyway, and the open land is out of sight while it is off). Mouth rims: still darker; it suggests the unlit view again after the UV fix
  and with `jeeb.Look.AO 0`: if the seam goes only with AO off, cut the frame's overlap with the cliff, else blend the rim normals toward
  the cliff's. Not done yet.
