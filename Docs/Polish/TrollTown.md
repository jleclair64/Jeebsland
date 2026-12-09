# Troll town polish (2026-12-08, agent terrain)
See `Docs/TrollTownPlan.md` "Pit dug in, watchtower door, frame cost". Pictures: `trolltown_pit_before_after.jpg`, `trolltown_watchtower_door.jpg`.

## Watchtower door reads as wood (2026-12-09, agent creatures)
Picture: `trolltown_door_light.jpg` (left before, right after; noon from the lane, noon close, dusk 0.31).
- **Cause:** the door was plank boxes with no UVs of their own, so they sampled a dark corner of the tower's baked texture: near black in day and dusk.
- **Fix (`Tools/troll_tower_door.py`):** the door is rebuilt as real joinery (a back board, 6 planks with 3.5 mm gaps and a little depth jitter, two
  battens, a diagonal brace, a lintel and two posts) and every piece now samples its own hand-painted wood strip (grain, knots, darker posts),
  added under the tower's texture (2048 x 2048 -> 2048 x 2560; the old pixels and UVs map exactly, so the rest of the tower is unchanged). The
  wood colour is the tower's own mean wood (0.28, 0.22, 0.19) lifted 1.45x with its colour doubled (a first try at 1.55 / 2.8 read orange).
- **Checks:** same triangle count in view (2.28 M), the same draws; no shattering on the planks' edges at noon or dusk. No lantern: the Steele
  Creek fill is at its 16-light cap, and in the dusk picture the door already reads as warm wood. World hash unchanged (the plot did not move).
- **Still:** the close-ups under the door were blocked by the test troll (the door edges were checked in the noon close-up instead).
