# Open world polish pass (2026-12-06, agent lights)

Survey: 11 views (meadow, forest edge, river by Oak Hill, far hills, Silver Point from the road foot, from 30 m up, its cliff from
the north-east, the road side from above, the lake, the sky, a 200 m aerial) at noon, sunset (0.26) and midnight (0.5).
Contact sheets: `ow_survey_noon.jpg`, `ow_survey_dusk.jpg`, `ow_survey_night.jpg` (left to right, top to bottom, in that order).

## Ranked list of unnatural things

1. **Pale stone sheets on Silver Point's road side** (`ow_before_5.jpg`): steep slopes draw as large smooth beige patches with soft
   blob outlines, like stains, not rock. Seen twice before (owner round 4). FIXED (new method, see below).
2. **Same-size pale tan blobs scattered over the mountain grass** (`ow_before_7.jpg`, 30 m up). NOT the stone layer: gating M_Ground's stone noise behind the rock mask changed nothing, so that edit was reverted. Likely the ground grass picture (T_GrassGround) or the dry-patch term in grass_field.py; next step: render M_Ground with each term off. Open.
   alone grow stone on any steepish slope, even where the ground's mask says grass. FIXED.
3. **Trees on the mountain's open slopes stand evenly spaced, like an orchard** (`ow_before_5.jpg`): no clumping, glades or
   size grouping. Open (OakForest.cpp stream 9899 spacing; would want clustered stands with gaps).
4. **Lake and river surface too busy**: high-frequency choppy sparkle over the whole sheet at noon; at sunset it reads as dark brown
   noise. Open (water material normal scale/strength; needs a smear film after any change).
5. **Cliff foot has a flat, sharp-edged stone slab** (north-east cliff view, lower left): one big flat triangle facet catching light. Open.
6. **Aerial (200 m up) is a white-out**: the height fog swallows everything. Players' broom cap is 80 m, so low priority. Open.
7. **Hard snow edge with grass cards poking through** on the mountain's upper slopes (from the air). Open (grass should thin before
   the snow starts; GroundMask's snow band).
8. **Sunset is strongly sepia**: every colour pushed to one orange; tree trunks glow orange. Matter of taste; open for the owner
   (night/sun sliders).
9. Night: fine overall (moonlight, warm windows, stars). No action.

## Fixed in this pass

- **Stone on the mountain as fall-line ribs, not sheets** (GroundMask.h, the Silver Point branch of the rock mask): steep slopes now
  show stone only in streaks that run straight downhill (noise in the mountain's polar frame, ~9 m across and ~45 m long, plus a second
  size), with turf gullies between; past ~65 degrees it stays stone whatever the ribs say (the cliff is unchanged).

Before/after: `ow_before_5.jpg` / `ow_after_5.jpg` (road side). Round 1 (straight ribs) read as a comb at the cliff end; round 2 wavers the ribs with the slope noise and thins them. The stone that is left still reads a little beige: its colour is the rock picture in M_Ground (next: a cooler grey for the mountain's stone).

