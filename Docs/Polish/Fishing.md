# Fishing: the cast, aiming and frog bait (2026-12-09/11, agent `fishing`)

Owner's request: the pole is cast, not swung; hold to cast further; aim where the float lands; frogs as bait, each good for a few fish.

## What changed
- **Hold left click** to wind up (about 1.2 s to full); a ring on the water shows where the float will land (gold: fish near, pale: no fish, red: dry ground). **Let go** to cast: a tap lands about 3 m out, a full hold about 14 m (+1 m per pole tier). The server caps the charge by its own clock.
- **Frogs** hop near water; E catches one. With frogs in the pack a chip sits right of the pole's bar slot; a cast near fish hooks one, good for 3 to 5 fish (green pips), bites come sooner and rare fish more often.
- **Pole direction** is set by measured angles (`jeeb.Fish.BackUp` 40, `CastUp` 40, `RestUp` 22, `HoldUp` 0.5) instead of following the borrowed throw clip, which dropped the pole to his belt.

## Pictures
- `fishing_cast_before_after.jpg`: left the first version (side view: the pole ends at his belt), right now (back over the shoulder, up and out ahead as the float leaves, held up while the line is out; the last two frames are the cancel on dry ground).
- `fishing_hud_aim_and_bait.jpg`: left the aim ring on the pond at full charge with the frog chip beside the pole slot; right the line out.

## Checks
- Motion review: round 1 FAIL (pole to the belt, float not seen leaving, whip a snap); round 2 PASS.
- Smear film (120 fps, HIGH, camera turning, frames around the release): no ghost copies of the pole, float or line.
- Online (2026-12-11, after the pole and water-rule change): `Tools/fishcast_net.sh` 6 passed, 0 failed (frog refused from too far then caught, hooked for 3 fish, line out 8 cm from the ripples, a fish takes one use; the second machine sees every cast phase and float); `Tools/fishsize_net.sh` 10 passed, 0 failed.

## Still wrong / next
- The torso stays square through the cast: no lean back in the wind-up and forward at release, no weight onto the front foot (reviewer's note; about 5-8 degrees of chest turn and lean would help).
- Borrowed clips: a real Mixamo "Fishing Cast", "Fishing Idle" and "Reeling" would read better than the troll throw.
- Others see the cast through `RepFish`, but the line's sag and float bob are each machine's own.
- **Codex's second opinion (2026-12-11, `--eyes` on both sheets): not yet a convincing overhead cast.** The pole moves but the knight looks planted and the hand stays low. Its fixes: raise the casting hand 15-25 cm and about 10 cm behind the shoulder in the wind-up (elbow bent, out from the body) and drive it to chest height at release; turn the chest 15-20 degrees back on the wind-up and forward through release, hips 5-10 cm onto the front foot; `CastUp` 50-55 and `RestUp` 30-35 with an eased stop. Not done here: it would be a third review round, and Codex leads animation, so it is the next step for Codex (`CastUp`/`RestUp` can be tried live in the console now).
