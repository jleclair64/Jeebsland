# Mountain bake-off: Claude's sculpt (2026-12-11)

Script: `Tools/bakeoff_claude.js` (Node only, about 20 s, same heights every run: hash `c497d604`).
Rebuild: `node Tools/bakeoff_claude.js` then `node Tools/mount_profile.js claude base` and
`node Tools/mount_render.js claude all --w=640 --out=claude`. Pictures and report are beside this file.
Nothing was run in Unreal; nothing of Codex's was looked at or asked (the comparison stays independent).

## The idea
The mesa is the village's own flat top (148 m wide, kept), seen from below with nothing over it: the old horn stood
behind it and showed only a 2 m tip from Oak Hill, and nothing at all from the road. No tuning of the dome can fix that.
So the mountain gets a real summit where the road and Oak Hill can see all of it: **south of the village**, on the right
of the skyline from Oak Hill, with the village on its shoulder (a peak with a shelf, not a table).

- **Main summit** 186 m from the middle, 119 degrees south of the way in, 320 m (the old horn was 322.4 m, so the
  mountain is no taller than today). Four aretes and ribs run down from it, the faces are ribbed with couloirs.
- **A col** between the summit and the village's shoulder: the Summit Mouth looks into it, and the old ground round
  the mouth is untouched out to 106 m from the middle.
- **The old north horn** (a 322 m needle, flagged as a spire) is squashed and rebuilt on the same spot as a second, blunter
  peak of 283 m with four ridges.

## Method, in plain words
1. **Keep map.** 1 where the ground must stay, easing to 0 over a blend band: village (whole to 79 m, blended to 97 m),
   the road and 30 m each side (blended to 47 m), the road houses, the cliff's ladder sector (all six ladders, both
   cliff mouths, the ledges), the other three mouths, water, the gorge under the cliff with its valley floor and way
   out, the pond hollow at the south foot, and everything past the mountain's reach.
2. **Ridge skeleton.** Each ridge is a line in space; the ground falls from it steeply at the crest and easing lower
   down. Lines are bent by noise, crests rise and dip, tops are rounded (16 m) so they are not needles. Ribs and
   couloirs radiate from each top, stronger where the new face stands high over the old ground.
3. **Joined, not laid over.** A smooth maximum with the old ground, only inside two sectors (south: between the road
   and the gorge's valley; north: between the road and the cliff), then held under slope caps that grow out from every
   kept cell (village 54 degrees, road 53, foot 47, col 66, pond 67, gorge 72), so no wall stands at a blend edge.
   Kept ground that the new ground would wall in gets a gully cut along its old drainage line (none was needed in the
   final layout).
4. **Water erosion** on the changed ground only: flow routed down the pit-filled surface, cut = k x area^0.42 x slope,
   at most 9 m deep, with a little scree slip. It gives the gullies and ties old and new ground together.
5. **Finish.** Hollows filled to their spill point, needle tips squeezed, the 4 m world grid moved by the same amount.

## Numbers (before -> after; pass = W90/W50 at most 0.30 and flat run under 10 m)
| View | W90/W50 | Flat run | Top |
|---|---|---|---|
| Oak Hill plaza, 665 m | 0.01 -> 0.11 | 0 -> 6 m | 321 (a 2 m tip) -> 319 m |
| Oak Hill road 300 m out | 0.03 -> 0.03 | 9 -> 9 m | 139 -> 139 m (unchanged: the eye is under a road bank) |
| **Oak Hill road 500 m out** | **0.67 -> 0.08** | **54 -> 9 m** | 205 -> 318 m |
| north 500 m | 0.11 -> 0.23 | 0 -> 6 m | 320 -> 281 m |
| east 740 m | 0.07 -> 0.07 | 6 -> 9 m | 322 -> 320 m |
| south 1300 m | 0.09 -> 0.14 | 0 -> 6 m | 320 -> 320 m |
| west 920 m | 0.09 -> 0.07 | 0 -> 9 m | 320 -> 320 m |

- Closed hollows on the mountain: 92 -> 25; none new and none deeper (checked cell by cell); the three big old ones
  (gorge 16.6 m, pond 6.4 m, the village's plaza 2.1 m) are kept as they were.
- Spires on the mountain: 5 -> 3 (the old horn and one on the south flank are gone; the three left are old: two
  445 m out at the south-east foot and one on the kept cliff).
- Step banding: flanks 2.50 benches / 5.52 risers per profile -> 1.37 / 2.93; road side unchanged; **cliff 2.48 / 4.87
  -> 2.77 / 5.09, bench heights line up 3.6x -> 3.7x: not improved** (see below).
- Changed: 20.3 ha, +5.9 million m3, up to +192 m / -51 m. Highest 320.1 m at 34250 64450. Nothing changed inside the
  village, within 30 m of the road, at the houses, within 26 m of a ladder's foot, within 19 m of a mouth, over water
  or past 465 m (all 0 cm, checked from the two height files). In the road's 30-47 m blend band the ground changes by
  up to 31 m at the band's outer edge.
- Ground steeper than 60 degrees: 6.3 ha -> 8.2 ha.

## What I would still improve, and what to know before choosing this
- **The cliff's terraces are untouched.** The ladders are found from the ledges at run time
  (`JeebOpen::SilverLadderPrepare`), so I kept the whole ladder sector as it is. De-banding it needs the ladder finder
  run in Unreal after each try, which this stage did not allow.
- **It is a steep mountain.** A 320 m top 186 m out with the foot at 35 m means about 50 degrees on average on the
  south side, and the east face falls about 65-70 degrees into the gorge's valley (the cliff carried on round to the
  summit). Those faces will show as rock, and the east face needs the cliff's wall treatment
  (`JeebOpen::SilverWallsAt`, the walled fine patch) or its triangles will look stretched.
- **The heights are balanced on a narrow window.** From the north the village's flat rim (kept) drops out of the
  skyline's top fifth only while the north peak is over about 278 m (tried: 272 m fails that view with a 57 m flat run, 279 m and 283 m
  pass); from east, west and south it must stay under nine tenths of the summit (288 m), and a top squeezed flat by
  the needle check fails too (285 m: 12 m). So a much lower, gentler summit would fail the north view.
- **From the west (the road's own side) the village's flat top still shows between the two peaks.** It is kept
  ground; only the houses on it can break that line. It reads as a saddle between peaks, not a mesa.
- **"Summit at most 175 m over the slopes' foot":** I read this as "no taller than today" (today's horn is 322 m with
  the foot at about 35-55 m, already more than 175 m). If it means 230 m absolute, no peak over the village is possible.
- **Mouths and the Deeps.** The mouths are searched for on the ground at run time (`FindSlopeMouth` in
  DeepCaves.cpp). The ground at today's five mouths is unchanged, but the new slopes may score better and move the
  Summit Mouth, and the Deeps are laid out again from the new shape, as after every mountain change. Check
  `JEEBDEEP mouth` lines in the first scan; pin the mouth's spot if it moves. Old ground is lowered at the old horn (by up to
  51 m, all above 232 m, far over the Deeps' top level) and by erosion gullies of at most 9 m on the changed ground.
- Rills on the big faces run fairly straight; a few more erosion passes with wider channels, or the game's own fine
  noise, would break them. The south foot's last 40 m meets the old ground along a fairly even line.

## What the game would need to load it
- File: `Docs/Bakeoff/claude/SilverSculpt.r16` (copy to `Content/Data/`): 481 x 481 unsigned 16-bit little endian,
  the FINISHED ground height in cm + 10000 (so -100 m = 0), cell (i, j) at world X = 3050 + 200 i, Y = 8250 + 200 j,
  index i * 481 + j: the same grid and order as the scan's `mount.f32`.
- Code: `JeebOpen::SilverMount` in OpenWorld.cpp (namespace `SM`, where `Data/SilverMount.r16` and
  `Data/SilverPeaks.r16` are loaded now). Simplest and safest: write the file as a **difference** from today's ground
  (the script has both: `H - base`) and add it, bilinear, as the last step of `SM::Shape`'s result, after the peak
  overlay and the road banks. The difference is exactly 0 on every kept cell, so the road, village, ladders and mouths
  keep their heights to the cm and every older hash outside the mountain stays. (An absolute map would also work but
  would replace the analytic road banks by 2 m samples.) Then one `Tools/mount_scan.sh` run to confirm the scan matches
  `claude_mount.f32`, and the usual checks: ladders (`JEEBMOUNT ladder`, six), mouths, `map_net.sh` hashes (they will
  change on the mountain), the road walk, tree and snow lines on the new peak.
