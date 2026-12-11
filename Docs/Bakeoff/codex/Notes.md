# Silver Point mountain

The main summit is visible from the Oak Hill approach, with broken ribs running out of it into lower slopes. A lower divide backs the village. The protected switchbacks still read as horizontal bands, especially in the elevated road view. The close cliff view also retains a broad, steep face around the ladders.

## Sculpt

I drew a single height surface from points along the ridges, gullies and fans. I rounded the crests, cut branching snow gullies, and let the ends of the cliff ledges grade into the new slopes. The smaller north spur follows a continuous falling ridge. I blended into fixed ground around the village, the road and its houses, and the ladder and cave approaches. I traced water out of the hollows, cut spillways where the new slopes dammed old ones, and graded the larger fills into their outlets.

## Shared measurements

| View | W90/W50 before → after | Flat run before → after |
| --- | ---: | ---: |
| Oak Hill plaza | 0.01 → 0.11 | 0 → 0 m |
| Oak Hill road 300 m out | 0.03 → 0.03 | 9 → 9 m |
| Oak Hill road 500 m out | **0.67 → 0.17** | **54 → 9 m** |
| North 500 m | 0.11 → 0.298 | 0 → 6 m |
| East 740 m | 0.07 → 0.11 | 6 → 9 m |
| South 1300 m | 0.09 → 0.15 | 0 → 6 m |
| West 920 m | 0.09 → 0.11 | 0 → 9 m |

The shared report labels the priority Oak Hill sample “500 m out” and gives its actual distance as 406 m. All seven sampled views meet both skyline targets.

| Measure | Base | Sculpt |
| --- | ---: | ---: |
| Highest ground above world datum | 322.4 m | 296.7 m |
| Cliff benches / risers per profile | 2.48 / 4.87 | 2.21 / 4.16 |
| Samples counted as cliff benches | 494 | 440 |
| Alignment of cliff bench heights | 3.6× | 3.9× |
| Closed hollows over 0.3 m | 92 | 23 |
| Deepest closed hollow | 16.6 m | 7.6 m |
| Spires within 465 m, on the 4 m scan | 6 | 2 |

The pit comparison uses the separately generated base report because the shared comparison report applies the current scan's low-ground mask to both fields. A second flood using the water mask and outer boundary found zero new cells deeper than 0.3 m and zero already-deep cells deepened by more than 1 cm. The two remaining spires match base features by the bottom ladder and near the outer edge.

Both grids preserve every mapped wet sample. The furthest changed sample is at 462.0 m on the fine grid and 463.9 m on the world grid. Sampled ground was identical across the 74 m village disc, within 30 m of the road centreline, around all seven road-house pads, and within 15 m of the cliff mouths and 20 m of the other three mouths. A height-only check found identical wall and landing profiles at candidate bearings for each of the six ladders. The mesh fit and actual climbing still require a game run.

## Remaining work

The 175 m rise cap conflicts with the protected starting terrain. The approach foot is 19.9 m and the village is 230.0 m, a rise of 210.1 m before any summit rises above it. I preserved the village and road elevations. From that foot the sculpt rises 276.8 m, compared with 302.5 m in the base. The cliff has fewer ledges in the profiles, and their heights still align well above the near-random target. I would next soften the long rock faces and the bands between the switchbacks in the game materials, and review the protected ladder slabs under front lighting before changing any more ground there.

## Loading in the game

Add a float-grid loader and sampler beside `JeebOpen::SilverMount()` in `Source/Jeebsland/OpenWorld.cpp`. `codex_mount.f32` contains the finished terrain sampled in centimetres. `codex_meta.json` gives the origin, 200 cm spacing and 481 × 481 dimensions. Its float32 values are little-endian, with index `ix * ny + iy`. For integration, generate the runtime grid by subtracting `base_mount.f32` from `codex_mount.f32` at matching indices. Stage that delta under `Content/Data`, load it once on server and client, then add the bilinearly sampled delta to the finished full-world query in `JeebTerrain::HeightAt` in `Terrain.h`, after `JeebSmooth::Delta` and `MouthPad`. That placement matches the scan and keeps the underlying sub-grid detail where the delta is zero. Keep the existing `SilverMount()` shape for base preparation and its associated wall and road queries. Recheck wall masks against the new flanks, compare the five mouth placements and ladder traces, and run `-CliffLadderTest=5`, `-SilverRoadWalk` and `Tools/map_net.sh` before merge.

## Reproduce

```text
node Tools/mount_profile.js base
node Tools/bakeoff_codex.js
node Tools/mount_profile.js codex base
node Tools/mount_render.js codex all --w=640 --out=codex
```

The four scan files in this folder can also be copied to `Saved/MountScan` and opened by the shared profiler and renderer directly.
