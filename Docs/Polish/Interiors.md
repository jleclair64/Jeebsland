# Polish: rooms and caves (2026-12-06, agent knockdown)

Ranked by how much they break the picture. Status at the end of each line.

1. **Cave lights blow out "after killing the boss".** Reproduced the kill with `jeeb.Test.BossDo 5` inside the chamber (`kd_boss2` run, same eye before and after): the 14 lit lamps held 320-335 lm mean, 420-480 max, before and after he died, and the pictures matched. So the boss is not the cause. The real cause is the clock: the exposure's sky terms (low-sun lift 1.56, night 0.48, twilight 0.6, dusk lift 2.0 stops) applied underground too, about 4 stops (16x) at dusk, and a long fight easily runs into evening (a day is 20 minutes). **Fixed** in `Source/Jeebsland/DayNight.cpp`: inside a cave (`ACaves::CameraInside`, The Deeps included) those sky terms fade out; only the cave's own lift (`jeeb.Cave.Exposure`) applies. No light or frame cost change.
2. Thatched rooms' orange plaster: open (asset work, `Tools/interior_fix.py` PLASTER table, needs an editor run).
3. CLS1 window black grid cells: open.
4. Sword blade through the smithy counter: open (`Tools/interior_rooms.py` placement).
5. Beds half hidden in corner houses: open.
6. Dark corners and small hearth flames in wizard and troll rooms: open.
7. Blue circle on a wine rug in NL1, floating wood chips by a stump: open.
8. Cave specks, pale crystals: open.

The boss's own fill light (190 lm, `TrollBoss.cpp`) stays lit over the empty floor after he is gone; minor, left.
