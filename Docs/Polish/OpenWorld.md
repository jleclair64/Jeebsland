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
   blotchy cell shape still shows; a real fix is a new ripple normal (two finer scrolling normals) in the water material. Open.
6. **Snow**: was blown-out paper white with grass blades standing through it. FIXED: Snow colour 0.82/0.85/0.90 -> 0.68/0.71/0.77
   with soft light/shade drifts in M_Ground; grass now thins ahead of the snow and is gone before it reads white (GroundMask
   GrassAmount 0.04-0.38, was 0.2-0.75).
7. **Flat stretched triangle on a rock spire** north-east of the cliff (`ow_cliff_facet.jpg`, eye 75000_80000_2000_186_-22):
   one big flat light face folded off a pinnacle. Located, not fixed (it is in the spire/wall mesh generator; needs its own look).
8. **Aerial (200 m up) white-out** in the height fog. Broom cap is 80 m, low priority. Open.
9. **Sunset sepia**: left to the owner's sliders.
10. Night: fine.
