# Loot chest (2026-12-11)

The community Ironbound Treasure Chest (`/Game/Community/TreasureChest/SM_TreasureChest`, 110 x 75 x 90 cm, origin at the middle of the foot) is now the one loot chest model.
Drawn at 0.8 (88 x 60 x 72 cm; the old chest was 95 x 77 x 55), set by `JeebHouseLoot::LootChestMesh()` / `LootChestScale` in `HouseLoot.h`.

Where: house and shop rooms (every `SM_Int_Chest` and `SM_Chest_001` row in `Interior_*.csv` is swapped when the room is built, in `HouseInterior.cpp`; the CSVs are untouched, scale in the row is multiplied by 0.8),
Trollmaw cave (`Caves.cpp`), the Deeps (`DeepCaves.cpp`), the Delve (`SteeleDeepDress.cpp`), the outposts' hoards (`Outposts.cpp`, `Outposts.csv` ChestModel line).
Quest and boss chests do not exist separately (bosses drop to the pack). Same foot placement as the old chests (their pivot was also the foot).

No lid animation: chests have no opened state (a search empties the box on the server and nothing is replicated), so the lid stays part of the mesh.
If chests ever get an opened look, cut the lid out in Blender with a hinge pivot and turn it on the client from the replicated state.

Pictures: `lootchest_fort_trollmaw.jpg` (fort hoard from three sides, Trollmaw), `lootchest_delve_deeps.jpg`, `lootchest_houses.jpg`.
