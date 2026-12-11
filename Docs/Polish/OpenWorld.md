# Open world polish pass (2026-12-06, agent lights)

Survey: 11 views (meadow, forest edge, river by Oak Hill, far hills, Silver Point from the road foot, from 30 m up, its cliff from
the north-east, the road side from above, the lake, the sky, a 200 m aerial) at noon, sunset (0.26) and midnight (0.5).
Contact sheets: `ow_survey_noon.jpg`, `ow_survey_dusk.jpg`, `ow_survey_night.jpg` (left to right, top to bottom, in that order).

## Ranked list and status

1. **Pale stone sheets on Silver Point's road side** (`ow_before_5.jpg` -> `ow_after_5.jpg`). FIXED, new method: stone on the
   mountain's steep slopes comes as wavering ribs running downhill with grass between (GroundMask.h, noise in the mountain's polar
   frame), not whole sheets; past ~65 degrees it stays solid stone (cliff unchanged).
2. **Same-size pale blobs on grass all over the world** (`ow_before_7.jpg` -> `ow_after_7.jpg`). FIXED at the source. Found with a
   false-colour build of M_Ground (`JEEB_GROUND_DEBUG=1 Tools\BuildWorldMaterial.ps1`, kept in world_material.py for next time):
   in three layers (sand, the moor's tawny/heather grass, stone) the edge noise alone could pass the layer's threshold, so every
   meadow, Oak Hill's included, grew small sand, tawny and stone specks with no mask asking for them. Each layer's noise now only
   roughs an edge its mask has started. Also: no moor colour on Silver Point's mountain (WorldTerrain.cpp).
3. **Stone read beige.** FIXED: the rock picture is greyed more and cooled (ROCK_PHOTO_GAIN, desat 0.92), RockFar a cool grey
   (Palette.ini). World-wide: every slope and cliff's stone is now grey (`ow_after_cliff.jpg`).
4. **Orchard-spaced trees on the mountain** (`ow_before_5.jpg`). FIXED: the stand noise alone decides stand or glade (dense stands,
   only a few lone trees in the glades; OakForest.cpp stream 9899). The forest hash changes (same on every machine).
5. **Busy water** (`ow_before_water_snow.jpg` row 2 -> `ow_after_water.jpg`). PARTLY: ripple 1.0 -> 0.5 and near roughness
   0.02 -> 0.07 (WaterLook.cpp defaults; LOOK tab sliders still work). Calmer, softer glints, but the ripple normal picture's
   blotchy cell shape still shows. DONE 2026-12-09 (`water_ripples.jpg`: near, river mid, 60 m pool; left before, right after):
   a new ripple normal. Tools/water_textures.py version 3 paints both pictures from a peaked wave spectrum (no long-wave lumps, so
   no cells): T_WaterN (peak 11 waves a tile) at 2.9 m and a new T_WaterN2 (peak 17) at 1.17 m turned 63 degrees, scrolling in
   different directions, plus a gentle swell from T_WaterN at 8.3 m turned -24 degrees (was a 29 m swell weighted 0.45, the main
   blotch source). Weights 0.46 / 0.36 / 0.22; same sample count. Ripple, Roughness and RoughnessFar keep their names, so the LOOK tab
   sliders and `jeeb.Water.Ripple` / `jeeb.Water.Rough` still work. Checked near, 20-60 m and from 75 m above: no repeat or cells.
   Smear film (HIGH, 120 fps, moving camera, river near and mid): crisp, no ghost copies. Cost (solo, HIGH, GPU, interleaved old/new twice, river by the bridge): 5.89 vs 5.97 ms, +0.08 ms.
6. **Snow**: was blown-out paper white with grass blades standing through it. FIXED: Snow colour 0.82/0.85/0.90 -> 0.68/0.71/0.77
   with soft light/shade drifts in M_Ground; grass now thins ahead of the snow and is gone before it reads white (GroundMask
   GrassAmount 0.04-0.38, was 0.2-0.75).
7. **Flat stretched triangle on a rock spire** north-east of the cliff (`ow_cliff_facet.jpg`, eye 75000_80000_2000_186_-22):
   one big flat light face folded off a pinnacle. Located, not fixed (it is in the spire/wall mesh generator; needs its own look).
8. **Aerial (200 m up) white-out** in the height fog. Broom cap is 80 m, low priority. Open.
9. **Sunset sepia**: left to the owner's sliders.
10. Night: fine.

## Silver Point's mountain: a real peak instead of a mesa (2026-12-08, agent `terrain`)

Problems: the mountain read as a flat-topped mesa from far, its cliff looked terraced, and there was talk of a pit below road leg 2.
The method changed (the horn and cliff had been retuned before): measure, then build the peak a different way.

- **Measure:** `-MountScan` (MountScan.cpp) dumps the finished ground; `Tools/mount_profile.js` reports the skyline from Oak Hill, the
  road and four far views, the flat top, the cliff's banding, closed pits and the world's plateaus and spires; `Tools/mount_render.js`
  draws views offline (see HowToTest).
- **Peak:** `Tools/silver_peaks.js` sculpts a summit (bearing 106 from the way in, 150 m out, 92 m over the village), a shoulder
  (124) and a small tooth (-112) with uneven arêtes and a ridged-noise face, lays them onto a scan of the mountain without peaks,
  then wears them with 70,000 simulated raindrops (gullies, crests, scree) and fills any hollow it closes. The result is
  `Content/Data/SilverPeaks.r16`, laid over the ground in OpenWorld.cpp (`PeakMap = 1` in SilverShape.ini). Kept off the village, the
  road's side, 28-42 m round the road, 45-70 m round its houses, the ladders' stretch of cliff (within 25-33 degrees of its middle),
  low ground on the cliff's side (its foot trench drains) and the ground in front of the Deeps' mouths.
  The first try, analytic cones in SilverShape.ini (still there with `PeakMap = 0`), drew smooth towers on sheer walls.
- **Cliff:** its five ledges now tilt along the face (CliffDip), vary their drops (CliffDropVar) and pinch out away from the ladders
  (CliffPinch), and fall outward a little; the stone has upright joints and buttresses instead of horizontal 2 m beds (WallBed 0.25,
  WallJoint 1.2; `JeebOpen::SilverWallRough`). All six ladders are still found.
- **Pits:** a priority flood at start fills closed hollows on the mountain up to 40 m (PitFill; log `JEEBMOUNT pits`). No closed hollow
  lies within 30 m of the road: the "pit below leg 2" is most likely the steep ravine between the road's foot and the river (eye 7 of `Saved/eyes_all.txt`), unchanged: the owner to point it out.

| Measured | Before | After |
|---|---|---|
| Skyline from Oak Hill plaza: top over the village, W90/W50, flat run | +3 m, 0.54, 33 m | +90 m, 0.01, 0 m |
| Far views (N, E, S, W): top over the village, flat run | +42 m, 48-90 m | +88 to +91 m, 0-6 m |
| Cliff banding: benches / risers per profile | 3.83 / 6.99 | 3.03 / 6.37 |
| Closed pits on the mountain (deepest off the sea) | 262 (57.9 m) | 197, mostly shallow (6.7 m) |
| Stone wall triangles (rounded) | 1.03 M | 1.36 M |
| Frame cost, 4 views (editor, solo, `Tools/mountain_cost.sh`): GPU ms, triangles drawn | 4.7-5.7, 5.4-5.8 M | 4.9-5.9 (+0.1-0.2), 6.3-6.9 M |

Pictures (before left, after right): `mtn_road.jpg` (from above the road), `mtn_east.jpg` (from the east), `mtn_far.jpg` (from the
river), `mtn_cliff.jpg` (the cliff close). Open: the cliff's ragged ends still stand up as columns (spires up to +78 m at 42800 64000,
JEEBMOUNT world list), the flat top's area is unchanged (it is the village), and the Deeps' cliff mouths moved with the new ledges
(caves agent told).

## Silver Point's mountain: columns, the Summit Mouth, white shards (2026-12-09, agent `terrain`)

The owner: "keep going to make it look AAA and more natural". Three things, each measured before it was changed.

| | before | after |
|---|---|---|
| columns round the mountain (`node Tools/mount_columns.js`: standing 8 m+ over the ground opened by a 10 m disc) | 204, 17,688 m2, tallest +99.5 m and +88 m (42450 64450) | 128, 7,352 m2; the tall ones left are the ladder stretch's own steps and the tooth's crags |
| closed pits on the mountain | 196 | 92 |
| cliff benches / risers per profile | 3.03 / 6.37 | 2.48 / 4.87 |
| Oak Hill skyline: top over the village, W90/W50 | +90 m, 0.01 | +91 m, 0.01 |
| ladders | 6 (hash b4659634) | 6 (hash b4659634, the same) |
| Summit Mouth | 59350 58400, 217.8 m, at the foot of a 65 degree faceted wall | 43000 57800, 222.6 m, frame 15 m, in a 37 degree snow slope on the tooth's side |
| The Deeps | 10 rooms, 401 passages | 10 rooms, 398 passages (laid out anew) |

- **Columns** had two causes, found by scanning each layer alone: the cliff ends' blend noise, and the peak map cut off by raw ground
  height along noisy ledges. New "wear" stage in `SilverPrepare` (OpenWorld.cpp; `Wear = slope, radius, passes, degrees` in
  SilverShape.ini): a morphological opening (the higher of a flat 12 m disc and a 62 degree cone), then the closing, then ten talus
  passes at 50 degrees where it changed the ground; only on the cliff's half, never on the ladders' stretch, the village, the road, pads
  or water. The peak tool (`Tools/silver_peaks.js`) now masks by ground blurred over 12 m and lets a peak rise at most 3 m per m in from
  its cliff-side edge, and wears its own fins (not the summit ridge).
- **Summit Mouth:** the first 24 m of the peaks' guard round the village is a walkable snow slope, so the mouth sits in smooth snow.
  This moved the mouth across the top (the search takes the steepest rise by the village). One cliff mouth moved 16 m (55878 63607 to
  55978 63481, 140.6 m); Road, Foot and the middle cliff mouth did not move.
- **White shards on rock** (the worst remaining thing from every view): single ground triangles on a rock face took full snow. The snow
  weight now gives way to the stone weight (WorldTerrain.cpp; `-OldRockSnow` shows the old look).
- **DeepCaves.cpp** (needed by the moved ground): a piece of a level's grid with no mouth or spiral on it was never walked, which lost
  90 points and two rooms of level 1; every piece of 3+ points is now walked and joined (search widened from 90 m to 160 and 260 m).

Hashes that changed: wear e946c0f8 (new), pits 1e1fd307, peaks abc72993, smoothing 0e86a56e, Deeps 06173486. Pictures (before left,
after right): `mtn_columns.jpg`, `mtn_summit_mouth.jpg`. Still open: small teeth along the cliff's top lip; at the cliff's west end some
narrow ledges wore into one steep slope with pines standing on it; a few brown slab facets below the new Summit Mouth; the ladder
stretch keeps its own columns (+55 m at 50050 69850, in front of ladder 6); the peak's rock is now plain (no snow streaks).

Frame cost (one solo window, 8 views, 1280x720, before = main's shape data and `-OldRockSnow`): GPU 5.54 ms before, 5.44 after;
frame 6.49 before, 6.69 after (two late views read 0.7 ms more game-thread time with the GPU no higher; triangles drawn fell 12%).
World build: the wear stage adds about 0.9 s. Server and client: `Tools/map_net.sh`, all 34 server hashes found on the client.

## Snowy rocks on green grass; roads on steep hillsides (2026-12-11, agent `terrain`)

**Snowy rocks.** M_Boulder and M_Stone painted snow by height (38-48 m) past X 290 m, so high green land east of Oak Hill had white
rocks. Fixed at the source: each rock now carries the ground's own snow at its foot (`JeebOpen::SnowOnGround`, 0 inside caves) in
per-instance custom data 0 (single meshes: custom primitive data 0), set by `JeebRockSnow::Apply` (RockSnow.cpp) after the world is
built and every 10 s for pieces built later. The materials turn it into connected snow caps on up-facing faces with steep sides mostly bare (Codex: the first try,
with a strong fine noise, read as mottled camouflage), broken by one large noise; moss fades
under snow. Measured over 11 900 rocks: the old rule painted about 350 white on bare ground, none bare in deep snow; now 0 rocks whose
snow differs from the ground's (`JEEBROCKSNOW check`, runs with every world build: PASS). About 80 rocks are snowy, 50 in deep snow.
Pictures: `terrain_rocks.jpg` (left before, right after).

**Roads on steep hillsides.** The open-road router (OpenWorld.cpp FRouter) and the forest road walker (OakForest.cpp RoadLines) only
weighed climb, so roads ran along a hill's flank, cut in with a high bank. Both now pay for side slope squared (`RoadSideK`, 40).
The Silver Point roads keep their old routes (the mountain is shaped from the line its road comes in on; JEEBMOUNT hashes unchanged).
The road from Birch Grove north to the east branch tries turned headings until its far bank is reachable (the reroute had lost it).
The road ribbon's cell middles are lifted where the ground bulged above them (Paths.cpp), and forest litter keeps a full vertex step
off road edges (ForestFloor.cpp; its fade reached 60 cm onto the road).

Measured by `-RoadCheck` (RoadCheck.cpp), other roads (6.1 km), before -> after: side slope past 15 degrees 931 -> 357 m, past 20
286 -> 70 m (all on the kept Silver Point forest road, 25.5 degrees), steepest 25.5 (the same spot); ribbon points with something drawn
over them 824 -> 0 (GrassField folds 105 -> 0, litter 719 -> 0); meadow tufts more than 40 cm inside a road's edge 0 -> 0.
Pictures: `terrain_roads.jpg`.

**Open (Silver Point bake-off, not touched here):** its road and mountain (3.4 km) has 3100 m past 20 degrees across, steepest 46, and
1670 ribbon points with something drawn over them (1100 by more than 5 cm, worst 147 cm at 43988 30013 on road leg 2: the 8 m world
mesh drawn over a stretch where `DrawnHeight` expects a fine patch). The forest road to Silver Point (X 280-340 m, Y 190 m) still runs
along a 25 degree flank; it can move only with the mountain.
