# Towns polish (2026-12-06, agent banker)

Survey this round was by the automated checks only (hidden server on Field, `bash Tools/rock_check.sh TAG -FloatScan`), no street pictures yet.

## Found, ranked
1. **Silver Point Home1 (53504 56049) sunk 16 cm** (`JEEBHOUSECHECK BAD`). The seat in `AOpenWorld` (OpenWorldActor.cpp `Put`) sampled only the footprint's edge, and its 15 cm cap equalled the check's limit with no margin. **Fixed:** the seat samples the whole footprint and sinks at most 12 cm. After: `JEEBHOUSECHECK 107 buildings, 0 off by over 15 cm; worst floating 11, worst sunk 13 (17 foundations, was 13)`.
2. **WorldFill props:** `JEEBFLOAT placed WorldFill` 301 of 722 over 8 cm off the drawn ground (worst 194 cm). Per ProjectNotes that count is against each mesh's median sink, which varies on purpose; the meaningful "at HeightAt" count is 2. Needs a picture pass to tell real floaters from intended sinks. Left.
3. **Fill "Cube" pieces:** 4 of 33 with a corner over 10 cm off the ground (worst 16 cm at -3520 18300 684). Left (small).
4. **Not checked this round (needs a street picture pass, noon and dusk):** NPCs standing in walls or props, lamps at dusk, snow on Silver Point roofs (open item), grass bank under road house 7, Steele Creek and Blackrock props.

## Suggested next step
An `NPCCHECK` like `JEEBHOUSECHECK`: overlap each town NPC's capsule with building and fill solids 8 s into play, log BAD lines. That catches people in walls without pictures.
