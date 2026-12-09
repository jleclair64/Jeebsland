# Light and colour over the day (2026-12-08, agent light)

Owner: "Keep going to make it look AAA and more natural", "more like Skyrim for the nature stuff". The problem, after two rounds of
value tuning by eye: at the low sun the open meadows went flat sepia/mustard, with no green left (`forest_round2_after.jpg`, picture 3).
This time the colours were measured first, one candidate cause at a time.

## The colour meter

Two tools, both in this folder's project:

    bash Tools/daylight_shots.sh NAME board            the look board's 11 views x 5 times (noon 41 deg, 15 deg, 5 deg, -1 deg, night -7.6 deg)
    bash Tools/daylight_shots.sh NAME probe            the meadow at 15 deg and noon with one thing changed at a time (built-in list)
    bash Tools/daylight_shots.sh NAME FILE             probes from a file: name|view|phase|cmd~arg&cmd~arg|undo cmds (Saved/Light/probes_r*.txt)
    powershell -ExecutionPolicy Bypass -File Tools\LightMeasure.ps1 -Set NAME [-Compare OLDNAME] [-Csv]
    powershell -ExecutionPolicy Bypass -File Tools\LightMeasure.ps1 -Refs     the owner's reference pictures (Docs/TownLab/Refs)

One hidden Unreal run per set (queue slot `daylight`, clouds held at cover 1, no mountain storm); the tables land in
`Saved/Light/NAME_table.md`. Colours are CIE Lab/LCh from the picture's pixels. Hue h in degrees: red 30, orange 60, mustard 80-90,
yellow-green 100, grass green 110-135, cyan 200, sky blue 230-280. Columns:

| Column | Meaning |
|---|---|
| L | mean lightness of the ground (not the sky), 0-100 |
| Stops | contrast: log2 of the ground's 95th / 5th percentile luminance |
| Veg h / C | the plants' mean hue and chroma. Plants are the pixels that are green in the same eye's noon picture, so the low sun's picture is measured on exactly the same grass |
| Sun h / Shade h, dH | the brightest and darkest quarters of those plants, and shade minus sun. Natural light: the shade a little cooler (higher h) than the sun |
| Sky/Gnd | sky over ground luminance, stops; Sky h / C the sky's hue and chroma (sky = blue or white at noon, upper part) |
| Spread | the ground's hue spread (chroma-weighted circular deviation). A one-colour (sepia) picture is small |
| a, b | the whole picture's colour cast (b+ yellow, b- blue) |

Targets (from the references and nature): plants green at every daylight hour (sunlit h at least 95, about 100 at the golden hour),
shade cooler than sun but still green (h 120-150), a blue sky above a low sun, hue spread near noon's (about 40), noon unchanged
(the owner chose it), night moonlit and readable, not one flat blue.

References measured: plants h 98-129 (most 98-111), C 16-45, lightness 28-64, contrast 2.8-7.4 stops, sky 1.1-2.3 stops over the
ground, cast b 3-33 (`Saved/Light/refs_table.md`, regenerate with `-Refs`).

## The cause, found by probes (meadow, sun 15 degrees up, one change each)

| Probe (run `base`) | Veg h | Sun h | Shade h | Sky h | b |
|---|---|---|---|---|---|
| as it was | 84 | 78 | 122 | 81 | 22.9 |
| sunlight only (no sky light) | **73** | 73 | 78 | 81 | 22.7 |
| sky light only (no sun) | 132 | 130 | 134 | 83 | 8.6 |
| no low-sun exposure lift (LowLift 0) | 85 | 80 | 129 | 78 | 11.5 |
| no warm highlight grade | 84 | 78 | 123 | 81 | 22.9 |
| the whole look off (jeeb.Look 0) | 77 | 75 | 103 | 76 | 12.0 |
| GreenDry 0 | 82 | 75 | 121 | 82 | 22.9 |
| no haze colour / no fog / aerial 1 | 84-85 | 78 | 120-123 | 82 | 22.8-23.4 |
| no LowShade + LowFill | 82 | 78 | 109 | 82 | 23.0 |
| Palette saturation +0.5 | 90 | 83 | 123 | 83 | 23.9 |

Only the sunlight moves the hue: alone it turns the grass orange (h 73; noon's sunlight alone gives 100). The exposure, grade, haze,
fog, aerial perspective, grass material and palette barely touch it. The JEEBLIGHT log line (new) showed why: the sun was given a
hand-picked golden colour (1, 0.62, 0.34) at the low sun, and the sky atmosphere ALSO reddens the sun's light by itself (its
transmittance toward the sun, 1, 0.71, 0.39 at 15 degrees, which the engine multiplies into the sun's light on every surface). Twice
reddened, the meadow got about 2400 K light (on the ground 1, 0.44, 0.13). The same golden light colour lights the sky atmosphere,
so the sky went yellow-grey too (h 82 instead of blue). The atmosphere itself is the engine's default (Rayleigh, Mie, ozone all
default); changing ozone or Mie moved nothing.

## The fix (DayNight.cpp)

- **The low sun keeps the noon colour and the air alone reddens it** (`jeeb.Light.SunTemp` 1; 0 = the old colours to compare). A
  small nudge, at most `jeeb.Light.SunCap` 1.6x per channel, holds its light on the ground to a colour temperature by height
  (`jeeb.Light.SunKelvin` "25:4500,15:3800,8:3200,3:2700,0:2300"); the cap keeps the sky natural (a full correction lit the sky green
  at 5 degrees). The nudge fades out as the sun's light leaves the ground (under the horizon it lights only the sky). Noon is exactly
  as before (same colour set, same numbers in every noon view).
- **The low-sun fixes that made up for the orange sun are off** (`jeeb.Look.LowShade` 0, `jeeb.Look.LowFill` 0): with a blue sky
  again they turned the shade teal (shade h 182 with them, 150 without).
- **The low-sun sky light is neutral** (`jeeb.Light.LowSky` 0.76 0.75 0.74, was a fixed blue 0.66 0.66 0.86): the sky light already takes
  the sky's own colour, so the blue tint on top turned shaded grass blue-grey once the sky was blue (probe run `r4`: at 5 degrees
  plants h 159 > 134, C 7 > 10; at 15 degrees shade h 142 > 130, as at noon).
- **The sun a few degrees up was murky** (ground lightness 11 at 5 degrees): `jeeb.Look.SunsetLift` 0.8 stops, most at 4 degrees,
  none above 12 or under the horizon (where `jeeb.Night.Twilight` and `DuskLift` already lift).
- **Night less cyan**: `jeeb.Night.Tint` 0.25 (was 0.498), `jeeb.Night.MoonColor` 0.75 0.84 1 (was 0.59 0.72 1), and the night sky
  light `jeeb.Night.SkyColor` 0.78 0.84 1 (was 0.62 0.72 1, a fixed number until now). The meadow at night read cyan (plants h 190,
  shade 255); now blue-green moonlight (h 152, shade 231).
- New live knobs, off by default: `jeeb.Look.LowSat` (saturation at the low sun; 1.0 as always), `jeeb.Look.LowWB` (white balance
  at the low sun, kelvin; 6500 none), `jeeb.Look.LowWarm` (the warm highlight grade at the low sun, times this), `jeeb.Sky.Rayleigh`,
  `jeeb.Sky.Mie`, `jeeb.Sky.MieAbsorb`, `jeeb.Sky.Ozone` (the air, times the map's own).
- Log: `JEEBLIGHT` (non-Shipping, every 2 s): the sun's height, the colour set, the atmosphere's reddening, the colour on the
  ground with its colour temperature, intensity and exposure; at start the sky atmosphere's settings.

## Before and after (the board, same eyes; run `base` against run `final`)

| View | Time | Veg h | Sun h | Shade h | Veg C | L | Sky h | Spread | b |
|---|---|---|---|---|---|---|---|---|---|
| Meadow, river valley | noon | 111 > 111 | 107 > 107 | 131 > 131 | 33 > 33 | 36 > 36 | 253 > 253 | 41 > 41 | 14.9 > 14.9 |
| Meadow, river valley | 15 deg | 85 > 106 | 78 > 101 | 125 > 130 | 24 > 22 | 30 > 35 | 82 > 260 | 21 > 38 | 22.7 > 15.1 |
| Meadow to forest edge | 15 deg | 88 > 109 | 79 > 101 | 122 > 131 | 25 > 23 | 26 > 31 | - | 24 > 32 | 22.5 > 18.1 |
| Oak Hill street | 15 deg | 95 > 111 | 81 > 100 | 123 > 124 | 21 > 20 | 26 > 31 | - | 22 > 35 | 19.8 > 14.3 |
| River and bank | 15 deg | 77 > 97 | 76 > 95 | 90 > 104 | 30 > 27 | 28 > 34 | - | 20 > 40 | 21.3 > 14.4 |
| Far hills | 15 deg | 83 > 105 | 75 > 98 | 106 > 116 | 17 > 14 | 25 > 30 | - | 22 > 38 | 18.4 > 9.7 |
| Sky and clouds | 15 deg | - | - | - | - | - | 73 > 273 | 21 > 66 | 11.2 > -9.2 |
| Meadow, river valley | 5 deg | 100 > 133 | 96 > 137 | 101 > 129 | 7 > 11 | 11 > 22 | 65 > 269 | 26 > 61 | 11.3 > 4.7 |
| Meadow, river valley | -1 deg | 42 > 66 | 65 > 82 | 24 > 56 | 10 > 9 | 18 > 23 | 43 > 31 | 28 > 33 | 10.7 > 7.9 |
| Meadow, river valley | night | 190 > 153 | 175 > 144 | 255 > 228 | 10 > 11 | 14 > 16 | 277 > 272 | 67 > 102 | -6.5 > -1.4 |

Every noon view measured the same before and after (`Saved/Light/final_table.md`). Towns at noon are not washed out: Oak Hill plaza
lightness 43, street 39, building close-up 44, contrast 5.6-6.1 stops, nothing clipped, against the references' 28-64 and 2.8-7.4.

Pictures: `light_lowsun_before_after.jpg` (left before, right after, sun 15 degrees up: the meadow, the wood's edge, Oak Hill's street,
the sky) and `light_dusk_night_before_after.jpg` (sun 5 degrees up, the river at 5 degrees, 1 degree down, midnight).

## Open

- The plants' chroma at 15 degrees is a touch lower (24 to 22; noon 33): the old number was orange. `jeeb.Look.LowSat 1.12` lifts it
  (probe: C +3, hue unchanged) if the owner wants richer evenings.
- At 5 degrees up the meadow is mostly in shade, lit by the sky: plants h 133, C 11, lightness 22 (was 11): readable, cool-green.
- ~~The ferns glow a vivid unlit green at dusk~~ FIXED 2026-12-08 (agent dusk): M_Fern had a 3% emissive (colour x 0.03, not light-dependent) that the night exposure lifted to neon; probes with the sun off and with the sky off left it unchanged. M_Fern now has no emissive; `Tools/fern_material.py` rebuilds just the material. Noon unchanged. `light_ferns_dusk_before_after.jpg` (top: close, -1 degree; bottom: the wood edge, left before).
  pictures, before and after alike).
- The sunset sky: the old golden colour also made the evening sky orange overhead; now the overhead sky stays blue and the colour
  is at the horizon and in the clouds, as in nature. If the owner misses the orange evening sky, `jeeb.Light.SunTemp 0` shows the old.
- Not judged live by the owner yet. Frame cost: unchanged by design (colours, exposure and one transmittance query when the sun
  has moved a quarter of a degree), not measured.
