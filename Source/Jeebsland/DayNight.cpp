#include "DayNight.h"
#include "Caves.h"
#include "Palette.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/HitResult.h"
#include "CollisionQueryParams.h"
#include "GameFramework/Pawn.h"
#include "Components/SkyAtmosphereComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "OpenWorldActor.h"
#include "JeebTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Canopy.h"
#include "HAL/PlatformTime.h"
#include "WorldMap.h"
#include "Terrain.h"
#include "Engine/Texture2D.h"
#include "Async/ParallelFor.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// The LOW graphics setting's black sky (2026-11-28, owner: "a RuneScape-style black sky"): an opaque black dome round the camera
// hides the sky atmosphere, sun disc, moon and stars in the view, but the sky light's real-time capture only gathers the sky
// atmosphere (never ordinary meshes), so the world keeps its day and night ambient; the height fog turns dark and thicker so
// the land fades into the black before the dome. Set by ApplyGraphics; all live.
namespace JeebBlackSky
{
	static TAutoConsoleVariable<int32> On(TEXT("jeeb.Sky.Black"), 0, TEXT("1: black sky with dark haze over the far land (the LOW graphics setting sets it)"));
	static TAutoConsoleVariable<float> Radius(TEXT("jeeb.Sky.BlackRadius"), 700.f, TEXT("m: how far out the black dome sits (nothing past it is seen)"));
	static TAutoConsoleVariable<float> FogMul(TEXT("jeeb.Sky.BlackFog"), 10.f, TEXT("Height fog density times this under the black sky"));
	static TAutoConsoleVariable<float> HazeMul(TEXT("jeeb.Sky.BlackHaze"), 0.f, TEXT("The haze colour times this under the black sky: 0 the far land fades into black and the dome stays black (it takes the haze too); 0.3 a dark grey horizon"));
	static TAutoConsoleVariable<float> Falloff(TEXT("jeeb.Sky.BlackFalloff"), 0.02f, TEXT("Height fog fall-off under the black sky: small, so high far peaks fade into the black like the land"));
	static TAutoConsoleVariable<float> HazeStart(TEXT("jeeb.Sky.BlackStart"), 2000.f, TEXT("cm: where the haze starts under the black sky"));
}

// The picture's look (2026-11-12, owner: "more professional, Breath of the Wild meets Overwatch"). Console variables, so a
// test run can try other numbers with -ExecCmds="jeeb.Look.Sat 1.1" without a build; the defaults are the chosen look.
namespace JeebLook
{
	static TAutoConsoleVariable<int32> On(TEXT("jeeb.Look"), 1, TEXT("1: the 2026-11-12 grade, haze, AO and contact shadows; 0: the look before it (test pictures)"));
	static TAutoConsoleVariable<float> Sat(TEXT("jeeb.Look.Sat"), 1.2605f, TEXT("Overall colour saturation at noon (eases to 1.0 at the low sun, which is golden enough)"));
	static TAutoConsoleVariable<float> Contrast(TEXT("jeeb.Look.Contrast"), 1.0176f, TEXT("Overall contrast (the old painterly grade had 0.9)"));
	static TAutoConsoleVariable<float> Warm(TEXT("jeeb.Look.Warm"), 0.0941f, TEXT("Warmth in the highlights: red up and blue down by this much"));
	static TAutoConsoleVariable<float> ShadowCool(TEXT("jeeb.Look.ShadowCool"), 0.f, TEXT("How much the shadows are lifted, a little blue (0.012 was the old lift)"));
	static TAutoConsoleVariable<float> Bloom(TEXT("jeeb.Look.Bloom"), 0.9076f, TEXT("Bloom intensity (was 0.95 on every pixel)"));
	static TAutoConsoleVariable<float> BloomThreshold(TEXT("jeeb.Look.BloomThreshold"), -1.f, TEXT("Bloom threshold: -1 every pixel blooms a little; above 0 only what is brighter blooms"));
	static TAutoConsoleVariable<float> Aerial(TEXT("jeeb.Look.Aerial"), 24.f, TEXT("Sky atmosphere aerial perspective distance scale: far hills fade toward the sky's blue (engine default 1; 18.35 until 2026-12-08, raised with AerialStart so far autumn crowns calm with distance instead of reading as plastic)"));
	static TAutoConsoleVariable<float> HazeBlue(TEXT("jeeb.Look.HazeBlue"), 0.85f, TEXT("0: the old warm grey height fog; 1: a soft blue-grey haze at noon, a warm peach-lilac at the low sun"));
	static TAutoConsoleVariable<float> HazeStart(TEXT("jeeb.Look.HazeStart"), 1238.24f, TEXT("Height fog start distance in cm (was 600): the town around you stays clear"));
	// (2026-11-17, owner: "why does the distant horizon glow grey at sunset?") The height fog's colour glows by itself: it was the
	// same light at sunset as at noon, while the exposure lifts about 2.5 stops at sunset, so far hills and forest showed a pale
	// grey-white haze ~6x brighter than noon's over a dark land. Now it dims with the light on the land (and with the exposure
	// lift), and takes on the low sun's colour. Noon is unchanged.
	static TAutoConsoleVariable<float> HazeFollow(TEXT("jeeb.Look.HazeFollow"), 1.f, TEXT("How far the haze's brightness follows the daylight at the low sun and sunset: 0 the old fixed glow (pale grey at sunset), 1 dims with the light on the land. Noon is the same either way"));
	static TAutoConsoleVariable<float> HazeSunTint(TEXT("jeeb.Look.HazeSunTint"), 0.5f, TEXT("How much of the low sun's colour the haze takes near sunset (0 none, 1 all: deep orange)"));
	static TAutoConsoleVariable<float> SunGlow(TEXT("jeeb.Look.SunGlow"), 1.6303f, TEXT("The warm glow in the haze toward the sun (directional inscattering), strongest at the low sun"));
	static TAutoConsoleVariable<float> AO(TEXT("jeeb.Look.AO"), 0.6f, TEXT("Ambient occlusion strength (where it is on: r.AmbientOcclusionLevels, set by ApplyGraphics)"));
	static TAutoConsoleVariable<float> AORadius(TEXT("jeeb.Look.AORadius"), 100.f, TEXT("Ambient occlusion radius in cm"));
	static TAutoConsoleVariable<float> ShadowFar(TEXT("jeeb.Shadow.Far"), 0.f, TEXT("How far the sun's one far shadow cascade reaches, metres (0 none). Only what casts far shadows draws into it: the forest's stand-in crowns (jeeb.Forest.FarShade), so far trees and the ground under them stay shaded. Set by the graphics setting (2026-11-16). Live; looks only."));
	static TAutoConsoleVariable<float> SunStep(TEXT("jeeb.Sun.Step"), 0.f, TEXT("The sun's direction moves in steps of this many degrees (0: every frame), so cached sun shadows stay valid between steps. Live; looks only."));
	static TAutoConsoleVariable<float> ShadowDF(TEXT("jeeb.Shadow.DF"), 0.f, TEXT("Distance field sun shadows past the ordinary ones out to this many metres (0 off). Needs mesh distance fields (r.GenerateMeshDistanceFields, off in this project). Live; looks only."));
	static TAutoConsoleVariable<float> Contact(TEXT("jeeb.Look.Contact"), 0.f, TEXT("The sun's screen-space contact shadow length (share of the screen; 0 off: at 0.03 it cost 0.07 ms and barely showed, 2026-11-13)"));
	static TAutoConsoleVariable<float> AerialStart(TEXT("jeeb.Look.AerialStart"), 0.12f, TEXT("Where the aerial perspective haze begins, in km (engine default 0.1; 0.3 until 2026-12-08: woods 120-300 m off kept their full colour)"));
	static TAutoConsoleVariable<float> Exposure(TEXT("jeeb.Look.Exposure"), 0.1f, TEXT("Exposure bias at noon, in stops (0.35 until 2026-11-13, owner: \"the whole game lower by 15%\": about -0.19 stops gives 15% less light on screen, through the tone curve)"));
	// (2026-11-20, owner: "why does the game look so much lighter on the low setting?") Measured on one forest-edge view, LOW's land was
	// about 14% brighter than HIGH's at noon and 27% at the low sun: no far tree shadows (now given a shorter far cascade in ApplyGraphics),
	// one coarse cascade, no ambient occlusion, a coarser shadow filter and no cloud cover in the sky light. This trims LOW's exposure to match.
	static TAutoConsoleVariable<float> LowTrim(TEXT("jeeb.Look.LowTrim"), -0.25f, TEXT("Exposure change in stops on the LOW and MEDIUM graphics settings (no volumetric clouds; MEDIUM was called LOW until 2026-11-28; it lacks HIGH's ambient occlusion, cloud cover and finer shadows, so it read lighter); 0 the old LOW"));
	static TAutoConsoleVariable<float> LowLift(TEXT("jeeb.Look.LowLift"), 1.563f, TEXT("Extra exposure at the low sun, in stops, so the golden hour glows instead of going murky"));
	static TAutoConsoleVariable<float> Vignette(TEXT("jeeb.Look.Vignette"), 0.3496f, TEXT("Darkening toward the picture's corners (engine default 0.4)"));
	// (2026-11-14, the owner approved TownLab's new look: golden haze, stronger aerial perspective, lifted shadows, a warmer, softer
	// grade and gentle light shafts round the sun. Its numbers became the defaults above; the look before: Sat 1.1, Contrast 1, Warm
	// 0.04, ShadowCool 0.012, Bloom 0.8, Aerial 16, HazeBlue 1, HazeStart 2500, SunGlow 1, AerialStart 0.35, Exposure 0.16, LowLift
	// 0.8, Vignette 0.4, Shafts 0)
	// (2026-11-15, owner: the LOOK preset Save1_20261115 became the defaults: haze from 12.4 m (was 22), thin low clouds (density
	// 0.5, was 3; bottom 0.8 km, was 1.6), glossy rippled water (Ripple 1, Rough 0.02, no noon glow), grass tint 1.01 0.83 1.0 in
	// Palette.ini; the rest were within a hair of the old defaults. Its held sun, 0.49, was left out: the clock still moves the sun.)
	static TAutoConsoleVariable<int32> Shafts(TEXT("jeeb.Look.Shafts"), 1, TEXT("Gentle light shafts round the sun (bloom shafts only, no occlusion pass): 1 on, 0 off"));
	// (2026-12-08 forest polish) at the golden low sun the whole picture went one sepia: the shade now leans a touch cool (blue-green)
	// while the sunlit parts keep the warm gain, the warm-light / cool-shade split of a real evening. 0 off (the old look), 1 as set.
	static TAutoConsoleVariable<float> LowShade(TEXT("jeeb.Look.LowShade"), 0.f, TEXT("Cool shade at the low sun against the warm light (0 off, 1 as set, 2 twice). 0 since 2026-12-08: it made up for the orange sun (jeeb.Light.SunTemp); with the sky blue again it turned the shade teal. Live."));
	static TAutoConsoleVariable<float> LowFill(TEXT("jeeb.Look.LowFill"), 0.f, TEXT("A cooler, slightly stronger sky fill at the low sun (0 off: the fill before 2026-12-08, 1 as set, 2 twice). 0 since 2026-12-08: the sky light takes the blue sky now (jeeb.Light.SunTemp), so this pushed the shade teal. Live."));
	// (2026-12-08, agent light; Docs/Polish/Light.md) the cause of the mustard low sun, measured: the sun was given a hand-picked golden
	// colour (1, 0.62, 0.34 at the low sun) AND the sky atmosphere reddens the sun's light by itself (its transmittance, which the engine
	// multiplies into the sun's light on every surface), so the meadow got about 2400 K light and the green grass went mustard (hue 78
	// against noon's 107). The same golden light colour also lit the sky atmosphere, so the sky went yellow-grey too. Now the low sun
	// keeps the noon colour, the air alone reddens it, and a small capped nudge holds its light on the ground to jeeb.Light.SunKelvin.
	static TAutoConsoleVariable<int32> SunTempOn(TEXT("jeeb.Light.SunTemp"), 1, TEXT("1: the low sun keeps the noon colour and the sky atmosphere reddens it, nudged toward jeeb.Light.SunKelvin; 0: the hand-picked golden colours before 2026-12-08 (reddened by the air on top). Live."));
	static TAutoConsoleVariable<FString> SunKelvin(TEXT("jeeb.Light.SunKelvin"), TEXT("25:4500,15:3800,8:3200,3:2700,0:2300"), TEXT("The sun's light on the ground at the low sun as a colour temperature by its height: \"degrees:kelvin,...\" (straight lines between, the end values held past the ends; noon keeps its colour). Live."));
	static TAutoConsoleVariable<float> SunCap(TEXT("jeeb.Light.SunCap"), 1.6f, TEXT("How far the sun's colour may be nudged from the physical one toward jeeb.Light.SunKelvin, per channel (1: none, the air alone reddens it). Live."));
	static TAutoConsoleVariable<FString> NightSkyCol(TEXT("jeeb.Night.SkyColor"), TEXT("0.78 0.84 1.0"), TEXT("The sky light's colour at full night, \"r g b\" (the soft fill in the shade; 0.62 0.72 1.0 until 2026-12-08). Live."));
	static TAutoConsoleVariable<float> LowSat(TEXT("jeeb.Look.LowSat"), 1.0f, TEXT("Overall colour saturation at the low sun (jeeb.Look.Sat is noon's; was always 1.0). Live."));
	static TAutoConsoleVariable<float> LowWB(TEXT("jeeb.Look.LowWB"), 6500.f, TEXT("White balance at the low sun, kelvin (6500 none; lower takes some of the golden cast off everything, as the eye adapts). Live."));
	static TAutoConsoleVariable<float> LowWarm(TEXT("jeeb.Look.LowWarm"), 1.f, TEXT("The warm highlight grade (jeeb.Look.Warm) at the low sun, times this (1: the same as noon). Live."));
	static TAutoConsoleVariable<FString> LowSky(TEXT("jeeb.Light.LowSky"), TEXT("0.76 0.75 0.74"), TEXT("The sky light's colour at the low sun, \"r g b\" (noon's is 0.88 0.88 0.96; 0.66 0.66 0.86 until 2026-12-08). The sky light already takes the sky's own colour; a blue here cooled the old yellow sky and now turns the shade blue-grey. Live."));
	static TAutoConsoleVariable<float> SunsetLift(TEXT("jeeb.Look.SunsetLift"), 0.8f, TEXT("Extra exposure in stops while the sun is a few degrees up (most at 4 degrees, none above 12 or below the horizon, where jeeb.Night.Twilight and DuskLift take over): the meadow under a sun just over the hills went murky dark (2026-12-08). Live."));
	static TAutoConsoleVariable<float> Rayleigh(TEXT("jeeb.Sky.Rayleigh"), 1.f, TEXT("The sky atmosphere's Rayleigh scattering (the blue of the sky, the reddening of a low sun) times the map's own. Live."));
	static TAutoConsoleVariable<float> Mie(TEXT("jeeb.Sky.Mie"), 1.f, TEXT("The sky atmosphere's Mie scattering (the white-yellow haze round the sun) times the map's own. Live."));
	static TAutoConsoleVariable<float> MieAbsorb(TEXT("jeeb.Sky.MieAbsorb"), 1.f, TEXT("The sky atmosphere's Mie absorption times the map's own. Live."));
	static TAutoConsoleVariable<float> Ozone(TEXT("jeeb.Sky.Ozone"), 1.f, TEXT("The sky atmosphere's ozone absorption (keeps the sky blue overhead at sunset) times the map's own (a map with none: 2 is the engine default). Live."));
	// (2026-11-15, owner: "a slider for me to move the sun in the sky"; the LOOK tab's SKY + HAZE group. This machine's view only.)
	static TAutoConsoleVariable<float> SunPhase(TEXT("jeeb.Sun.Phase"), -1.f, TEXT("Holds the sun at a point of its daily loop: 0 noon (41 degrees up), 0.26 sunset glow (5 up), 0.29 sunset, 0.34 10 degrees down, 0.5 midnight (25 down), 0.71 sunrise; negative: the clock moves it"));
	// (2026-11-23, owner: a SKY + HAZE slider for the sun's speed, fastest a full day in 60 s.) This machine's view only: the extra time is added locally, so other players keep the normal sun.
	static TAutoConsoleVariable<float> SunSpeed(TEXT("jeeb.Sun.Speed"), 1.f, TEXT("How fast the sun moves on this machine: 1 normal (a day in 20 minutes), 20 a day in 60 seconds"));
	// (2026-11-15, owner: the silver armour "much too flat/grey ... reflective like a mirror": the sun's own shine is off for the whole world, so plate had no highlight at all)
	static TAutoConsoleVariable<float> SkyGround(TEXT("jeeb.Sky.Ground"), 0.f, TEXT("The sky light's colour from below the horizon, a meadow green-brown at this strength (0: the sky atmosphere's own, nearly black, as before 2026-11-15): what polished armour mirrors facing down"));
	static TAutoConsoleVariable<float> ArmourGlint(TEXT("jeeb.Armour.Glint"), 0.1345f, TEXT("The sun's glint on the knights' plate armour (shine only, lighting channel 1): 0 none, 1 as bright as the sun"));

	// The HIGH volumetric clouds (2026-11-13, owner: "clouds like this without taking up too much processing power")
	static TAutoConsoleVariable<float> CloudSamples(TEXT("jeeb.Cloud.Samples"), 1.f, TEXT("Volumetric cloud ray-march samples (ViewSampleCountScale, engine default 1): lower is cheaper and noisier. (2026-11-21, owner: thin cloud 'static/fuzzy') 0.6 left too few steps through thin cloud, a grain the cloud's own temporal pass can't hide; 120 fps films: 1 cuts the grain 15% still, 21% panning. TSR's rejection settings made no difference"));
	static TAutoConsoleVariable<float> CloudShadowSamples(TEXT("jeeb.Cloud.ShadowSamples"), 0.5f, TEXT("Samples toward the sun inside the clouds (ShadowViewSampleCountScale, engine default 1)"));
	static TAutoConsoleVariable<float> CloudTrace(TEXT("jeeb.Cloud.Trace"), 40.f, TEXT("How far the clouds are traced, km (was 60; 2026-11-15 the owner approved the cheaper clouds: Samples 0.6, ShadowSamples 0.5, Trace 40, were 1, 1, 60)"));
	static TAutoConsoleVariable<float> CloudBottom(TEXT("jeeb.Cloud.Bottom"), 2.9538f, TEXT("The cloud layer's bottom, km"));
	static TAutoConsoleVariable<float> CloudHeight(TEXT("jeeb.Cloud.Height"), 2.7395f, TEXT("The cloud layer's depth, km: deep layers tower up in heaps"));
	static TAutoConsoleVariable<float> CloudUnder(TEXT("jeeb.Cloud.Under"), 0.1933f, TEXT("How much sky light the undersides keep (SkyLightCloudBottomOcclusion, engine default 0.5; lower is darker, shapelier undersides)"));
	static TAutoConsoleVariable<float> CloudBounce(TEXT("jeeb.Cloud.Bounce"), 0.4748f, TEXT("Light bounced up from the ground into the undersides (GroundAlbedo grey level; warm-tinted above 0.3)"));
	static TAutoConsoleVariable<float> CloudScale(TEXT("jeeb.Cloud.Scale"), 0.7626f, TEXT("Size of the cloud pattern (multiplies the material's Layout_CloudGlobalScale): above 1 bigger heaps"));
	static TAutoConsoleVariable<float> CloudFill(TEXT("jeeb.Cloud.Fill"), 0.9076f, TEXT("Multiplies the material's FillScatterIntensity: light filling the shaded side"));
	static TAutoConsoleVariable<float> CloudWarm(TEXT("jeeb.Cloud.Warm"), 0.5f, TEXT("Warmth of the sunlight scattered in the clouds (the sun's cloud luminance tint: 0 white, 1 golden)"));
	static TAutoConsoleVariable<float> CloudDensity(TEXT("jeeb.Cloud.Density"), 1.6345f, TEXT("Multiplies the cloud material's density: higher reads as solid heaps with crisp edges and darker undersides, lower as mist"));
	static TAutoConsoleVariable<FString> CloudSet(TEXT("jeeb.Cloud.Set"), TEXT(""), TEXT("Test pictures: any of the cloud material's scalars, Name=Value;Name=Value (the names are logged as JEEBCLOUDPARAM at the start)"));
	static TAutoConsoleVariable<float> CloudCoverFix(TEXT("jeeb.Cloud.Cover"), -1.f, TEXT("Test pictures: hold the cloud cover (0 clear, 1 scattered, 1.5 heavy); -1 the weather decides"));
	static TAutoConsoleVariable<float> LowCloudBright(TEXT("jeeb.Cloud.LowBright"), 1.75f, TEXT("MEDIUM's painted cloud ring: brightness at noon (2.3 until 2026-11-14: the shaded bases burned out to white)"));
	static TAutoConsoleVariable<float> LowCloudHaze(TEXT("jeeb.Cloud.LowHaze"), 0.25f, TEXT("MEDIUM's painted cloud ring: share of the haze's colour mixed into it (it takes no fog itself)"));
	static TAutoConsoleVariable<float> LowCloudDusk(TEXT("jeeb.Cloud.LowDusk"), 0.18f, TEXT("MEDIUM's painted cloud ring at the low sun: share of its noon brightness"));

	// (-OldLook: the look before 2026-11-12 everywhere, also ApplyGraphics' settings, for before/after test pictures)
	bool Old()
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("OldLook"));
		return bOld || On.GetValueOnGameThread() == 0;
#endif
	}

	// (2026-12-08) "degrees:value,..." curves (jeeb.Light.SunKelvin): straight lines between, the end values held past the ends
	float CurveAt(const FString& S, float E, float Def)
	{
		static TMap<FString, TArray<FVector2f>> Cache;   // (a few curves, each parsed once)
		TArray<FVector2f>* Found = Cache.Find(S);
		if (!Found)
		{
			if (Cache.Num() > 32) Cache.Reset();   // (a slider being dragged makes many strings)
			TArray<FVector2f>& New = Cache.Add(S);
			TArray<FString> Items; S.ParseIntoArray(Items, TEXT(","));
			for (const FString& It : Items) { FString A, B; if (It.Split(TEXT(":"), &A, &B)) New.Add(FVector2f(FCString::Atof(*A), FCString::Atof(*B))); }
			New.Sort([](const FVector2f& X, const FVector2f& Y) { return X.X > Y.X; });
			Found = &New;
		}
		const TArray<FVector2f>& Pts = *Found;
		if (Pts.Num() == 0) return Def;
		if (E >= Pts[0].X) return Pts[0].Y;
		if (E <= Pts.Last().X) return Pts.Last().Y;
		for (int32 i = 1; i < Pts.Num(); ++i)
			if (E >= Pts[i].X) return FMath::Lerp(Pts[i].Y, Pts[i - 1].Y, (E - Pts[i].X) / FMath::Max(Pts[i - 1].X - Pts[i].X, 1e-3f));
		return Def;
	}
	// a colour temperature as a linear colour, brightest channel 1
	FLinearColor KelvinRgb(float K)
	{
		const FLinearColor C = FLinearColor::MakeFromColorTemperature(FMath::Clamp(K, 1000.f, 15000.f));
		const float M = FMath::Max3(C.R, C.G, C.B);
		return M > 1e-4f ? C / M : FLinearColor::White;
	}
	// (for the JEEBLIGHT log) the colour temperature nearest a colour, by its blue-to-red ratio, 1000-15000 K
	float KelvinOf(const FLinearColor& C)
	{
		const float Want = C.B / FMath::Max(C.R, 1e-4f);
		float Lo = 1000.f, Hi = 15000.f;
		for (int32 i = 0; i < 30; ++i)
		{
			const float Mid = 0.5f * (Lo + Hi);
			const FLinearColor M = KelvinRgb(Mid);
			if (M.B / FMath::Max(M.R, 1e-4f) < Want) Lo = Mid; else Hi = Mid;
		}
		return 0.5f * (Lo + Hi);
	}
}

// The night (2026-11-17, owner: "not pitch black when the sun goes down"). Like most stylised games (Zelda, Sea of Thieves,
// Fortnite) the night is a readable, moonlit blue rather than real darkness: a cool moonlight with its own shadows, a raised
// sky light, more exposure and a gentle blue, less colourful grade, all eased in with ADayNight::Night. Live; looks only.
namespace JeebNight
{
	static TAutoConsoleVariable<float> SunLow(TEXT("jeeb.Sun.Low"), -7.5882f, TEXT("The sun's height at midnight, degrees (negative: below the horizon). Noon stays 41; the loop grows, it is not shifted (11 until 2026-11-17: it never set)"));
	static TAutoConsoleVariable<float> Moon(TEXT("jeeb.Night.Moon"), 0.5f, TEXT("The moonlight's strength at full night (the sun is 6.2 at noon). It also lights the night sky and clouds"));
	static TAutoConsoleVariable<FString> MoonColor(TEXT("jeeb.Night.MoonColor"), TEXT("0.75 0.84 1"), TEXT("The moonlight's colour, \"r g b\" (a cool silver-blue; 0.5924 0.72 1 until 2026-12-08, which with the blue grade and sky light turned the meadow cyan)"));
	static TAutoConsoleVariable<int32> MoonShade(TEXT("jeeb.Night.MoonShade"), 1, TEXT("1: the hills and the mountain shade the moonlight at every distance (M_MoonShade, a map worked out at load), so trees on a slope turned from the moon are as dark as the slope; 0: only within the shadow maps' reach (120 m on HIGH, none on LOW); 2 (test runs): the moonlight at a quarter everywhere, to see the light function work. Live."));
	static TAutoConsoleVariable<int32> MoonShadows(TEXT("jeeb.Night.MoonShadows"), 1, TEXT("1: the moonlight casts shadows (it takes over the sun's, never both at once); 0 none"));
	static TAutoConsoleVariable<float> Ambient(TEXT("jeeb.Night.Ambient"), 1.9664f, TEXT("The sky light (the soft fill in the shade) times this at full night: lifts the night's floor so nothing goes black"));
	static TAutoConsoleVariable<float> Exposure(TEXT("jeeb.Night.Exposure"), 0.479f, TEXT("Extra exposure at full night, in stops, on top of jeeb.Look.Exposure and LowLift (the eye adapting to the dark)"));
	static TAutoConsoleVariable<float> Tint(TEXT("jeeb.Night.Tint"), 0.25f, TEXT("The night's blue grade: 0 none, 1 strong (blue up, red down, colours a little paler: the eye's night vision; 0.4979 until 2026-12-08)"));
	static TAutoConsoleVariable<float> ShadowLift(TEXT("jeeb.Night.ShadowLift"), 0.0113f, TEXT("A blue lift in the darkest shadows at full night (added to jeeb.Look.ShadowCool's)"));
	static TAutoConsoleVariable<float> Twilight(TEXT("jeeb.Night.Twilight"), 0.605f, TEXT("Extra exposure in stops right round sunset and sunrise (most with the sun on the horizon, none 7 degrees either side): the short handover, when neither the sun nor the moon lights the ground much, never sinks into a murky dip"));
	// (2026-11-20, owner: "the sun goes from normal, to almost set and it gets bright, then to just past set and it gets really dark, and
	// then to night time") Measured (a meadow and forest edge, HIGH and LOW, the sun from +12 to -25 degrees): the land's brightness fell
	// to under half between 0 and 3 degrees down, where the sun's light on the ground has gone (by 1 down) and the moonlight has barely
	// started (full by 8 down), then rose again into the moonlit night. Twilight's bump (none 7 degrees either side, a little below) could
	// not fill it. DuskLift is extra exposure over just that stretch, shaped by DuskShape to the measured shortfall, so the brightness runs
	// smoothly from the golden hour into the night at every sun angle
	static TAutoConsoleVariable<float> DuskLift(TEXT("jeeb.Night.DuskLift"), 2.0f, TEXT("Extra exposure in stops through the dark stretch just after sunset (and before sunrise), from the sun on the horizon until the moonlight takes over (most about 1-2 degrees down, shaped by jeeb.Night.DuskShape); 0: the dark dip before 2026-11-20"));
	static TAutoConsoleVariable<FString> DuskShape(TEXT("jeeb.Night.DuskShape"), TEXT("3:0,2:0.045,1:0.175,0:0.465,-1:1,-2:0.85,-3:0.36,-4:0.13,-5:0.03,-6:0"), TEXT("Where jeeb.Night.DuskLift applies: \"degrees:share,...\" (the sun's height, highest first, and the share of DuskLift there; straight lines between, 0 outside)"));
	float DuskShapeAt(float E)
	{
		static FString Cached; static TArray<FVector2f> Pts;
		const FString S = DuskShape.GetValueOnGameThread();
		if (S != Cached)
		{
			Cached = S; Pts.Reset();
			TArray<FString> Items; S.ParseIntoArray(Items, TEXT(","));
			for (const FString& It : Items) { FString A, B; if (It.Split(TEXT(":"), &A, &B)) Pts.Add(FVector2f(FCString::Atof(*A), FCString::Atof(*B))); }
			Pts.Sort([](const FVector2f& X, const FVector2f& Y) { return X.X > Y.X; });
		}
		if (Pts.Num() == 0 || E >= Pts[0].X || E <= Pts.Last().X) return 0.f;
		for (int32 i = 1; i < Pts.Num(); ++i)
			if (E >= Pts[i].X) return FMath::Lerp(Pts[i].Y, Pts[i - 1].Y, (E - Pts[i].X) / FMath::Max(Pts[i - 1].X - Pts[i].X, 1e-3f));
		return 0.f;
	}
	static TAutoConsoleVariable<float> Sky(TEXT("jeeb.Night.Sky"), 0.3025f, TEXT("The night sky's brightness (the sky atmosphere lit by the moon) times this at full night (1: as the moonlight lights it, a dim day-blue; lower is a deeper night blue where the stars show)"));

	FLinearColor Rgb(const FString& S, const FLinearColor& Def)
	{
		TArray<FString> P; S.ParseIntoArrayWS(P);
		return P.Num() >= 3 ? FLinearColor(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])) : Def;
	}
}

float ADayNight::Phase = 0.f;
float ADayNight::SunElevation = 54.f;
float ADayNight::Dusk = 0.f;
float ADayNight::Night = 0.f;
FLinearColor ADayNight::TrailLight = FLinearColor::White;
FVector ADayNight::SunDir = FVector::UpVector;
FVector ADayNight::MoonDir = FRotator(30.f, 205.f, 0.f).Vector();   // (15 degrees up until 2026-11-17; higher now it lights the night)
float ADayNight::FixedPhase = -1.f;
float ADayNight::IndoorBias = 0.f;
float ADayNight::IndoorShare = 0.f;
uint64 ADayNight::IndoorShareFrame = 0;
float ADayNight::Storm = 0.f;
float ADayNight::ValleyMist = 0.f;
float ADayNight::Glare = 0.f;

// (2026-12-08, agent lights; the owner's nature list: "valley morning mist" and "light shafts through the forest canopy at low sun")
namespace JeebNature
{
	// (2026-12-11, agent look; owner: the glare "only appears if the sun is actually on the screen ... when a player turns, I want it to
	// gradually wear off, not all at once") the sun's glare, M_SunGlare (TickGlare)
	static TAutoConsoleVariable<float> Glare(TEXT("jeeb.Look.Glare"), 1.f, TEXT("The sun's glare: a soft warm veil toward the sun that stays while the sun is just off the screen and fades with the view's angle and over a few seconds; strongest at a low sun, none at night, in caves, rooms or the mountain's storm. 0 off, 1 as set, 2 twice. Live."));
	static TAutoConsoleVariable<float> GlareStrength(TEXT("jeeb.Look.GlareStrength"), 0.2f, TEXT("The glare round the sun at full strength (a screen blend: 0.2 lifts the picture right by the sun by about a fifth toward the glare's colour). Live."));
	static TAutoConsoleVariable<float> GlareWidth(TEXT("jeeb.Look.GlareWidth"), 0.1f, TEXT("How far the glare spreads from the sun (in 1 - cos of the angle: 0.1 is down to a third at about 25 degrees, plus a fainter wide part four times as wide). Live."));
	static TAutoConsoleVariable<float> GlareVeil(TEXT("jeeb.Look.GlareVeil"), 0.03f, TEXT("The faint even veil over the whole picture while looking toward the sun. Live."));
	static TAutoConsoleVariable<float> GlareFade(TEXT("jeeb.Look.GlareFade"), 2.5f, TEXT("Seconds the glare takes to wear off after turning away from the sun (it comes back in about a quarter of a second). Live."));
	static TAutoConsoleVariable<float> CanopyShafts(TEXT("jeeb.Look.CanopyShafts"), 0.5f, TEXT("(2026-12-09, owner: glare reduced by 50%, was 1) Shafts of sunlight through the forest canopy at the low sun (looking toward the sun from under the trees): 0 none, 1 as set, 2 twice as strong. Live."));
	static TAutoConsoleVariable<float> ValleyMistHeld(TEXT("jeeb.Mist.Valley"), -1.f, TEXT("Morning mist in the valleys: negative by the clock (it gathers before dawn, is thickest round sunrise and burns off as the sun climbs past about 15 degrees), 0 never, 0..1 held at that much. Live."));
	static TAutoConsoleVariable<float> MistDensity(TEXT("jeeb.Mist.Density"), 0.12f, TEXT("The valley mist's thickness at its height (the height fog's second layer; the day's haze is about 0.01-0.03). Live."));
	static TAutoConsoleVariable<float> MistHeight(TEXT("jeeb.Mist.Height"), 4.f, TEXT("Metres over the rivers' surface where the valley mist has its full thickness (thicker below, thinning above). Live."));
	static TAutoConsoleVariable<float> MistFalloff(TEXT("jeeb.Mist.Falloff"), 1.f, TEXT("How fast the valley mist thins with height (1: to a third every 11 m; the height fog's fall-off units). Live."));
}

ADayNight::ADayNight()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADayNight::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		Sun = *It;
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			L->LightSourceAngle = 4.f;   // a bigger sun disc: shadow edges soften with distance from what casts them (branch shadows blur)
			L->ForwardShadingPriority = 1;   // (the one for water, glass and fog, ahead of the armour's glint light below)
			// (2026-11-22, owner: "a triangle of strobing snow") an 8 m ground triangle turned just away from a low sun shadowed itself in
			// stripes (shadow acne) that crawled as the sun moved; twice the engine's slope bias keeps a surface from shadowing itself at
			// grazing angles (the moon copies it)
			L->ShadowSlopeBias = FMath::Max(L->ShadowSlopeBias, 1.f);
			L->MarkRenderStateDirty();
			SunBaseDiffuse = L->DiffuseScale;
			SunBaseSpecular = L->SpecularScale;
			UE_LOG(LogTemp, Log, TEXT("JEEBSHADOW sun: mobility %d, shadow distance %.0f m (times r.Shadow.DistanceScale), %d cascades, distribution %.2f, far cascades %d to %.0f m"),
				int32(L->Mobility.GetValue()), L->DynamicShadowDistanceMovableLight / 100.f, L->DynamicShadowCascades, L->CascadeDistributionExponent, L->FarShadowCascadeCount, L->FarShadowDistance / 100.f);
		}
		break;
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		Sky = *It;
		bSkyRealTime = It->GetLightComponent()->bRealTimeCapture;
		bSkyLowerBlack = It->GetLightComponent()->bLowerHemisphereIsBlack;
		UE_LOG(LogTemp, Log, TEXT("JEEBSKY real-time capture %d, lower hemisphere black %d, source %d"), bSkyRealTime ? 1 : 0, It->GetLightComponent()->bLowerHemisphereIsBlack ? 1 : 0, int32(It->GetLightComponent()->SourceType));
		break;
	}
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		Fog = *It;
		const UExponentialHeightFogComponent* FC = It->GetComponent();
		OldDirGlow = FC->DirectionalInscatteringLuminance;
		OldDirExponent = FC->DirectionalInscatteringExponent;
		OldDirStart = FC->DirectionalInscatteringStartDistance;
		OldFalloff = FC->FogHeightFalloff;
		InitAmbient = FC->SkyAtmosphereAmbientContributionColorScale;
		InitSkyCapture = FC->SkyLightCaptureAffectsHeightFogStrength;
		break;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
		if (USkyAtmosphereComponent* SA = It->FindComponentByClass<USkyAtmosphereComponent>())
		{
			SA->SetMobility(EComponentMobility::Movable);   // (a static one would refuse the haze changes at run time)
			Atmosphere = SA;
			OldAerialStart = SA->AerialPerspectiveStartDepth;
			AtmoBase[0] = SA->RayleighScatteringScale; AtmoBase[1] = SA->MieScatteringScale; AtmoBase[2] = SA->MieAbsorptionScale; AtmoBase[3] = SA->OtherAbsorptionScale;
			UE_LOG(LogTemp, Log, TEXT("JEEBLIGHT sky atmosphere: Rayleigh %.4f x (%.3f %.3f %.3f) over %.1f km, Mie %.4f x (%.3f %.3f %.3f) absorption %.4f anisotropy %.2f over %.1f km, ozone %.5f x (%.3f %.3f %.3f), multi-scattering %.2f, ground albedo %s, luminance factor %s, transmittance min elevation %.1f"),
				SA->RayleighScatteringScale, SA->RayleighScattering.R, SA->RayleighScattering.G, SA->RayleighScattering.B, SA->RayleighExponentialDistribution, SA->MieScatteringScale, SA->MieScattering.R, SA->MieScattering.G, SA->MieScattering.B, SA->MieAbsorptionScale, SA->MieAnisotropy, SA->MieExponentialDistribution,
				SA->OtherAbsorptionScale, SA->OtherAbsorption.R, SA->OtherAbsorption.G, SA->OtherAbsorption.B, SA->MultiScatteringFactor, *SA->GroundAlbedo.ToString(), *SA->SkyAndAerialPerspectiveLuminanceFactor.ToString(), SA->TransmittanceMinLightElevationAngle);
			UE_LOG(LogTemp, Log, TEXT("JEEBLOOK sky atmosphere found, aerial perspective scale %.2f"), SA->AerialPespectiveViewDistanceScale);
			break;
		}

	// The sky's volumetric clouds: a lower, deeper layer, so they tower up in big billowing heaps lit by the sun
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UVolumetricCloudComponent* VC = It->FindComponentByClass<UVolumetricCloudComponent>())
		{
			CloudComp = VC;   // (its layer, tracing and lighting: ApplyCloudLook, from the jeeb.Cloud.* variables)
			if (UMaterialInterface* Parent = VC->GetMaterial())
			{
				CloudMat = UMaterialInstanceDynamic::Create(Parent, this);
				VC->SetMaterial(CloudMat);
				BaseCoverage = CloudMat->K2_GetScalarParameterValue(TEXT("Cloud_GlobalCoverage"));
				BaseDensity = CloudMat->K2_GetScalarParameterValue(TEXT("Cloud_GlobalDensity"));
				float V = 0.f;
				if (CloudMat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Layout_CloudGlobalScale")), V)) CloudBaseScale = V;
				if (CloudMat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("FillScatterIntensity")), V)) CloudBaseFill = V;
				UE_LOG(LogTemp, Log, TEXT("Clouds: base coverage %.3f, density %.3f, pattern scale %.3f, fill scatter %.3f"), BaseCoverage, BaseDensity, CloudBaseScale, CloudBaseFill);
#if !UE_BUILD_SHIPPING
				TArray<FMaterialParameterInfo> Infos; TArray<FGuid> Ids;
				CloudMat->GetAllScalarParameterInfo(Infos, Ids);
				for (const FMaterialParameterInfo& I : Infos) { float PV = 0.f; CloudMat->GetScalarParameterValue(I, PV); UE_LOG(LogTemp, Log, TEXT("JEEBCLOUDPARAM %s = %g"), *I.Name.ToString(), PV); }
#endif
			}
			ApplyCloudLook();
			WeatherRand.Initialize(FMath::RandRange(1, 1000000));
			break;
		}
	}

	if (World->GetNetMode() != NM_DedicatedServer) BuildLowClouds();

	// One unbounded post-process volume: the whole land a touch brighter
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Post = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
	if (Post)
	{
		Post->bUnbound = true;
		Post->Priority = 10.f;
		Post->Settings.bOverride_AutoExposureBias = true;
		Post->Settings.AutoExposureBias = 0.35f;
		Post->Settings.bOverride_BloomIntensity = true;   // a gentle glow round bright edges: softer, cosier light
		Post->Settings.BloomIntensity = 0.95f;
		// A painterly grade: a little less contrast, and shadows lifted a touch (barely cool) instead of falling to black
		Post->Settings.bOverride_ColorContrast = true;
		Post->Settings.ColorContrast = FVector4(0.9f, 0.9f, 0.9f, 1.f);
		Post->Settings.bOverride_ColorOffsetShadows = true;
		Post->Settings.ColorOffsetShadows = FVector4(0.012f, 0.012f, 0.016f, 0.f);
	}
}

void ADayNight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// (2026-11-15) the server's clock, so every player online sees the sun in the same place (each machine kept its own until then)
	const AGameStateBase* GS = GetWorld()->GetGameState();
	// jeeb.Sun.Speed: extra local time builds up while it is above 1, so moving the slider never makes the sun jump
	SunSpeedExtra += DeltaSeconds * ClockSpeed * (FMath::Clamp(JeebLook::SunSpeed.GetValueOnGameThread(), 0.f, 20.f) - 1.f);
	Clock = GS ? float(GS->GetServerWorldTimeSeconds()) * ClockSpeed : Clock + DeltaSeconds * ClockSpeed;
	Clock += SunSpeedExtra;
	Storm = FMath::FInterpConstantTo(Storm, AOpenWorld::StormNow, DeltaSeconds, 0.5f);   // (the storm comes in over 2 s at most, however fast the camera climbs: a teleport never pops)
	TickClouds(DeltaSeconds);
#if !UE_BUILD_SHIPPING
	{
		static float LogAge = 0.f; LogAge += DeltaSeconds;
		if (LogAge > 4.f && (Storm > 0.001f || AOpenWorld::StormNow > 0.001f)) { LogAge = 0.f; if (const UExponentialHeightFogComponent* F = Fog.IsValid() ? Fog->GetComponent() : nullptr) UE_LOG(LogTemp, Log, TEXT("JEEBSTORM storm %.2f (target %.2f) fog density %.3f falloff %.3f start %.0f maxopacity %.2f"), Storm, AOpenWorld::StormNow, F->FogDensity, F->FogHeightFalloff, F->StartDistance, F->FogMaxOpacity); }
	}
#endif
	const float HeldPhase = JeebLook::SunPhase.GetValueOnGameThread();
	Phase = HeldPhase >= 0.f ? FMath::Fmod(HeldPhase, 1.f) : FixedPhase >= 0.f ? FixedPhase : FMath::Fmod(Clock / (2.f * HalfLoopSeconds), 1.f);

	// The sun circles the whole sky once a loop, high at noon (phase 0) and lowest at midnight (phase 0.5). 2026-11-17 (owner:
	// "the lowest about 25 degrees below the horizon ... the sun loop to get bigger instead of shifting"): noon stays 41 degrees and
	// the loop's swing grows (15 to 33 degrees), so it sets at about phase 0.29 and rises at 0.71: 11.6 minutes of day and 8.4 of
	// night in the 20-minute loop. Until then it was a midnight sun (26 +- 15: 41 to 11 degrees) that never set.
	const float A = 2.f * PI * Phase;
	const float Noon = 41.f, Low = FMath::Clamp(JeebNight::SunLow.GetValueOnGameThread(), -60.f, 30.f);
	SunElevation = 0.5f * (Noon + Low) + 0.5f * (Noon - Low) * FMath::Cos(A);   // 8 + 33 cos: 41 at noon, -25 at midnight
	const float Azimuth = 35.f + 360.f * (Phase - 0.5f);   // at the low point it sits opposite the moon
	SunDir = FRotator(SunElevation, Azimuth, 0.f).Vector();

	const float E = SunElevation;
	const float High = FMath::SmoothStep(14.f, 41.f, E);   // 0 at the golden low sun (and all night), 1 at noon
	Dusk = 1.f - FMath::SmoothStep(13.f, 24.f, E);        // 1 while the sun is near the horizon or below it (lamps, lit windows)
	// The handover (2026-11-17): the sun's light on the ground fades out as it crosses the horizon (gone 1 degree down), and only
	// then does the moonlight fade in (full by 8 degrees down) and take over the shadows: no pop, never two shadow casters.
	// The sun itself stays the sky atmosphere's light until 16 degrees down, so the twilight glow in the sky lasts.
	const float SunGround = FMath::SmoothStep(-1.f, 4.f, E);
	const float SunSky = FMath::SmoothStep(-16.f, -8.f, E);
	const float MoonW = 1.f - FMath::SmoothStep(-8.f, -1.f, E);
	Night = 1.f - FMath::SmoothStep(-6.f, 8.f, E);        // the night's exposure and ambient: a little from the golden hour (so sunset never sinks into a murky dip), full by 6 down
	// The trails are drawn with their own light, so in the low sun they glowed against the darker world (owner, 2026-11-01): they
	// follow the sunlight instead, about 40% as bright and a soft gold at the low point, full white at noon
	TrailLight = FMath::Lerp(FMath::Lerp(FLinearColor(0.42f, 0.34f, 0.27f), FLinearColor(0.30f, 0.34f, 0.44f), Night), FLinearColor::White, High);   // (a moonlit blue-grey at night)

	TickMoon(MoonW);
	if (ADirectionalLight* S = Sun.Get())
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(S->GetLightComponent());
		// (2026-11-16) one far shadow cascade past the ordinary ones, drawn only by what casts far shadows (the forest's stand-in crowns)
		const float FarM = FMath::Max(0.f, JeebLook::ShadowFar.GetValueOnGameThread());
		if (L && FarM != FarNow)
		{
			FarNow = FarM;
			L->FarShadowCascadeCount = FarM > 0.f ? 1 : 0;
			L->FarShadowDistance = FMath::Max(FarM, 1.f) * 100.f;
			L->MarkRenderStateDirty();
			UE_LOG(LogTemp, Log, TEXT("JEEBSHADOW far cascade %s, %.0f m"), FarM > 0.f ? TEXT("on") : TEXT("off"), FarM);
		}
		// (jeeb.Sun.Step, 2026-11-16: the sun's direction moves in small steps instead of every frame, so cached shadows (CSM caching,
		// virtual shadow maps) stay valid between steps; its colour and the sky still change smoothly)
		const float Step = FMath::Max(0.f, JeebLook::SunStep.GetValueOnGameThread());
		const float Es = Step > 0.f ? FMath::GridSnap(E, Step) : E, As = Step > 0.f ? FMath::GridSnap(Azimuth, Step) : Azimuth;
		if (Step <= 0.f || !S->GetActorRotation().Equals(FRotator(-Es, As + 180.f, 0.f), 0.001f)) S->SetActorRotation(FRotator(-Es, As + 180.f, 0.f));
		const float DfM = FMath::Max(0.f, JeebLook::ShadowDF.GetValueOnGameThread());
		if (L && DfM != DfNow)
		{
			DfNow = DfM;
			L->bUseRayTracedDistanceFieldShadows = DfM > 0.f;
			L->DistanceFieldShadowDistance = FMath::Max(DfM, 1.f) * 100.f;
			L->MarkRenderStateDirty();
			UE_LOG(LogTemp, Log, TEXT("JEEBSHADOW distance field shadows %s, %.0f m"), DfM > 0.f ? TEXT("on") : TEXT("off"), DfM);
		}
		const FLinearColor Ember(1.0f, 0.50f, 0.26f), Golden(1.0f, 0.62f, 0.34f), NoonCol(1.0f, 0.94f, 0.84f);
		const FLinearColor LowCol = FMath::Lerp(Ember, Golden, FMath::SmoothStep(11.f, 20.f, E));   // a little redder right down by the horizon
		L->SetIntensity((3.5f + 2.7f * High) * SunSky);   // 6.2 at noon: bright, but not glaring (fades out in the late twilight, 8 to 16 degrees down)
		// (2026-12-08, jeeb.Light.SunTemp) the atmosphere's reddening toward the sun, as the engine applies it to the sun's light on the
		// ground; worked out again only when the sun has moved a quarter of a degree
		if (USkyAtmosphereComponent* SA = Atmosphere.Get())
			if (FMath::Abs(E - TransAt) > 0.25f) { TransAt = E; SunTrans = SA->GetAtmosphereTransmitanceOnGroundAtPlanetTop(L); }
		const float TMax = FMath::Max3(SunTrans.R, SunTrans.G, SunTrans.B);
		const FLinearColor TN = TMax > 1e-4f ? SunTrans / TMax : FLinearColor::White;
		FLinearColor SunCol = FMath::Lerp(LowCol, NoonCol, High);
		if (JeebLook::SunTempOn.GetValueOnGameThread() != 0)
		{
			// The physical sun is the noon colour all day, reddened by the air on its way down (P). The wanted colour on the ground (K, a
			// colour temperature by height) differs from it a little; the light is nudged by K / P, each channel at most jeeb.Light.SunCap
			// either way, because the same light colour also lights the sky atmosphere: a big nudge turns the sky green or violet. Once
			// the sun is under the horizon it lights only the sky, so the nudge fades out with its light on the ground. Noon is unchanged.
			const FLinearColor K = JeebLook::KelvinRgb(JeebLook::CurveAt(JeebLook::SunKelvin.GetValueOnGameThread(), E, 4700.f));
			const FLinearColor P = NoonCol * TN;
			FLinearColor R(K.R / FMath::Max(P.R, 1e-3f), K.G / FMath::Max(P.G, 1e-3f), K.B / FMath::Max(P.B, 1e-3f));
			R /= FMath::Max(R.R, 1e-3f);
			const float Cap = FMath::Clamp(JeebLook::SunCap.GetValueOnGameThread(), 1.f, 4.f);
			R = FLinearColor(1.f, FMath::Clamp(R.G, 1.f / Cap, Cap), FMath::Clamp(R.B, 1.f / Cap, Cap));
			R = FMath::Lerp(FLinearColor::White, R, SunGround);
			FLinearColor C = NoonCol * R;
			C /= FMath::Max3(C.R, C.G, C.B);
			SunCol = FMath::Lerp(C, NoonCol, High);
		}
		L->SetLightColor(SunCol);
#if !UE_BUILD_SHIPPING
		{
			static double LightLogAt = 0.0;
			if (FPlatformTime::Seconds() - LightLogAt > 2.0)
			{
				LightLogAt = FPlatformTime::Seconds();
				const FLinearColor G = SunCol * TN; const float Gm = FMath::Max3(G.R, G.G, G.B);
				const FLinearColor Gn = Gm > 1e-4f ? G / Gm : G;
				UE_LOG(LogTemp, Log, TEXT("JEEBLIGHT sun %.1f deg phase %.3f: colour set %.2f %.2f %.2f, atmosphere reddening %.2f %.2f %.2f, on the ground %.2f %.2f %.2f (about %.0f K), intensity %.2f, exposure bias %.2f"),
					E, Phase, SunCol.R, SunCol.G, SunCol.B, TN.R, TN.G, TN.B, Gn.R, Gn.G, Gn.B, JeebLook::KelvinOf(Gn), L->Intensity, Post ? Post->Settings.AutoExposureBias : 0.f);
			}
		}
#endif
		// (2026-11-17) below the horizon the sun lights only the sky: its light on the ground is faded through the horizon, and its
		// shadows stop once that is out (the moon's start there); in deep night the light is hidden altogether (no light pass)
		// (in steps of 1/20: each change rebuilds the light's render state, so it happens about 20 times a sunset, not every frame)
		const float Sg = FMath::RoundToFloat(SunGround * 20.f) / 20.f;
		L->SetDiffuseScale(SunBaseDiffuse * Sg);
		L->SetSpecularScale(SunBaseSpecular * Sg);
		const int32 SunShadow = Sg > 0.f ? 1 : 0;
		if (SunShadow != SunShadowNow) { SunShadowNow = SunShadow; L->SetCastShadows(SunShadow != 0); }
		const int32 SunShown = SunSky > 0.f ? 1 : 0;
		if (SunShown != SunShownNow) { SunShownNow = SunShown; L->SetVisibility(SunShown != 0); }
		// The glint follows the sun exactly; only its shine reaches the plate (DiffuseScale 0), so the armour's look in the shade is unchanged
		const float G = JeebLook::ArmourGlint.GetValueOnGameThread();
		if (!Glint && G > 0.f)
		{
			Glint = NewObject<UDirectionalLightComponent>(this, TEXT("ArmourGlint"));
			Glint->SetMobility(EComponentMobility::Movable);
			Glint->SetupAttachment(GetRootComponent());
			Glint->SetUsingAbsoluteRotation(true);
			Glint->SetCastShadows(false);
			Glint->SetAtmosphereSunLight(false);
			Glint->bAffectTranslucentLighting = false;
			Glint->SetVolumetricScatteringIntensity(0.f);
			Glint->LightSourceAngle = 0.6f;   // (the real sun's size: a small crisp highlight; the world's sun is 4 degrees for soft shadows)
			Glint->SetDiffuseScale(0.f);
			Glint->SetLightingChannels(false, true, false);
			Glint->RegisterComponent();
		}
		if (Glint)
		{
			// (2026-11-17) at night it follows the moonlight instead (the sun's glint is gone with its light on the ground)
			const bool bMoonGlint = MoonW > 0.f && Moonlight;
			// (2026-12-09, agent banker: the glint lights lighting channel 1, which the caves' rock, crystals and props are on too, for their
			// torches; shadowless and shine-only, it drew thin pale lines of "sun" across every cave floor deep underground. It now fades out
			// as this machine's camera goes into a cave (ACaves::CameraInside, in tenths so the light's state is not rebuilt every frame).)
			const float Out = FMath::RoundToFloat((1.f - FMath::Clamp(ACaves::CameraInside, 0.f, 1.f)) * 10.f) / 10.f;
			const float Gc = G * Out;
			Glint->SetVisibility(Gc > 0.f);
			Glint->SetWorldRotation(bMoonGlint ? Moonlight->GetComponentRotation() : S->GetActorRotation());
			Glint->SetIntensity(bMoonGlint ? Moonlight->Intensity : (3.5f + 2.7f * High) * SunGround);
			Glint->SetLightColor(bMoonGlint ? Moonlight->GetLightColor() : L->GetLightColor());
			Glint->SetSpecularScale(Gc);
		}
	}

	if (ASkyLight* SL = Sky.Get())
	{
		USkyLightComponent* C = SL->GetLightComponent();
		const float LF = FMath::Clamp(JeebLook::LowFill.GetValueOnGameThread(), 0.f, 2.f) * (1.f - Night) * (1.f - Storm);   // (jeeb.Look.LowFill, 2026-12-08)
		const FLinearColor SkyCol = FMath::Lerp(FMath::Lerp(JeebNight::Rgb(JeebLook::LowSky.GetValueOnGameThread(), FLinearColor(0.76f, 0.75f, 0.74f)), FLinearColor(0.50f, 0.64f, 1.0f), FMath::Min(LF, 1.f)), FLinearColor(0.88f, 0.88f, 0.96f), High);
		C->SetLightColor(FMath::Lerp(SkyCol, JeebNight::Rgb(JeebLook::NightSkyCol.GetValueOnGameThread(), FLinearColor(0.78f, 0.84f, 1.0f)), Night * Night));   // (a moonlit blue at night)
		// generous sky light: shade stays soft and readable, never black; at night times jeeb.Night.Ambient (the night's floor)
		C->SetIntensity((1.7f + 0.5f * High) * (1.f + 0.18f * LF * (1.f - High)) * FMath::Lerp(1.f, FMath::Max(0.f, JeebNight::Ambient.GetValueOnGameThread()), Night) * FMath::Lerp(1.f, JeebCaves::SkyKeep(), ACaves::CameraInside));   // (inside a cave, Caves.h: the sky does not reach)
		{   // (2026-11-15) what the sky light gives from below the horizon: black left polished plate mirroring black wherever it faced down
			// (the map's sky light takes the sky atmosphere's own planet ground below the horizon, nearly black: jeeb.Sky.Ground > 0 puts a meadow colour there instead)
			const float Gd = FMath::Max(JeebLook::SkyGround.GetValueOnGameThread(), 0.f);
			if (Gd != SkyGroundNow)
			{
				SkyGroundNow = Gd;
				C->bLowerHemisphereIsBlack = Gd > 0.f ? true : bSkyLowerBlack;
				C->SetLowerHemisphereColor(FLinearColor(0.11f, 0.13f, 0.07f) * Gd);
				C->MarkRenderStateDirty();
				C->RecaptureSky();
			}
		}
		if (!bSkyRealTime)
		{
			RecaptureTimer += DeltaSeconds;
			if (RecaptureTimer > 1.f) { RecaptureTimer = 0.f; C->RecaptureSky(); }
		}
	}

	TickLook(High);
	TickCanopyShafts(DeltaSeconds);
	TickGlare(DeltaSeconds);
	TickValleyMist(DeltaSeconds);
	ApplyCloudLook();
	TickLowClouds(High);
	TickBlackSky();
}

// The picture's look, each frame (2026-11-12): one colour grade over everything, a haze that turns far hills soft blue (the
// sky atmosphere's aerial perspective plus a cooler height fog that starts further out), a warm glow in the haze toward a low
// sun, ambient occlusion's strength and the sun's contact shadows. -OldLook / jeeb.Look 0 gives the look before it.
void ADayNight::TickLook(float High)
{
	using namespace JeebLook;
	const bool bOld = Old();
	UExponentialHeightFogComponent* FC = Fog.IsValid() ? Fog->GetComponent() : nullptr;
	const FLinearColor OldHaze = FMath::Lerp(FLinearColor(0.42f, 0.30f, 0.34f), FLinearColor(0.60f, 0.57f, 0.58f), High);
	if (bOld)
	{
		if (FC) { FC->SetFogInscatteringColor(OldHaze); FC->SetStartDistance(600.f); FC->SetDirectionalInscatteringColor(OldDirGlow); FC->SetDirectionalInscatteringExponent(OldDirExponent); FC->SetDirectionalInscatteringStartDistance(OldDirStart); }
		if (USkyAtmosphereComponent* SA = Atmosphere.Get()) { SA->SetAerialPespectiveViewDistanceScale(1.f); SA->SetAerialPerspectiveStartDepth(OldAerialStart); }
		if (Post)
		{
			FPostProcessSettings& S = Post->Settings;
			S.BloomIntensity = 0.95f;
			S.bOverride_BloomThreshold = false;
			S.ColorContrast = FVector4(0.9f, 0.9f, 0.9f, 1.f);
			S.ColorOffsetShadows = FVector4(0.012f, 0.012f, 0.016f, 0.f);
			S.bOverride_ColorSaturation = S.bOverride_ColorGainHighlights = S.bOverride_ColorGain = S.bOverride_ColorGainShadows = false;
			S.bOverride_AmbientOcclusionIntensity = S.bOverride_AmbientOcclusionRadius = false;
			S.AutoExposureBias = 0.35f;
			S.bOverride_VignetteIntensity = false;
		}
		if (ContactNow != 0.f) if (ADirectionalLight* SL = Sun.Get()) if (ULightComponent* L = SL->GetLightComponent()) { L->ContactShadowLength = 0.f; L->MarkRenderStateDirty(); ContactNow = 0.f; }
		SetShafts(0);
		return;
	}

	if (FC)
	{
		// Noon: a light, only slightly cool grey leaning to the sky, so far hills fade toward the sky; the low sun: a warm peach-lilac that sits under the gold
		static const FName HazeLowKey(TEXT("HazeLow")), HazeNoonKey(TEXT("HazeNoon"));
		const FLinearColor NewHaze = FMath::Lerp(JeebPalette::Graded(HazeLowKey), JeebPalette::Graded(HazeNoonKey), High);   // (the world palette's, Palette.ini: 0.60, 0.46, 0.40 and 0.54, 0.58, 0.66)
		FLinearColor DayHaze = FMath::Lerp(OldHaze, NewHaze, FMath::Clamp(HazeBlue.GetValueOnGameThread(), 0.f, 1.f));
		// (2026-11-17, jeeb.Look.HazeFollow) the haze dims with the light on the land (the sun's on the ground plus the sky's, as a
		// share of noon's), as the land does, instead of glowing at noon's strength under the sunset's lifted exposure
		FLinearColor SunNow = FLinearColor::White;
		if (ADirectionalLight* SL = Sun.Get()) SunNow = SL->GetLightComponent()->GetLightColor();
		{
			auto LandLight = [](float El, float Hi)
			{
				const float SunTerm = (3.5f + 2.7f * Hi) * FMath::SmoothStep(-1.f, 4.f, El) * FMath::Sin(FMath::DegreesToRadians(FMath::Max(El, 0.f)));
				const float SkyTerm = 0.6f * (1.7f + 0.5f * Hi) * FMath::Lerp(0.15f, 1.f, FMath::SmoothStep(-8.f, 10.f, El));
				return SunTerm + SkyTerm;
			};
			const float Light = FMath::Clamp(LandLight(SunElevation, High) / LandLight(41.f, 1.f), 0.f, 1.f);
			DayHaze *= FMath::Lerp(1.f, Light, FMath::Clamp(HazeFollow.GetValueOnGameThread(), 0.f, 1.f));
			// near sunset it takes on the low sun's colour (the light reaching the far air is the sunset's)
			const float Tw = Dusk * FMath::Clamp(HazeSunTint.GetValueOnGameThread(), 0.f, 1.f);
			const float Mx = FMath::Max3(SunNow.R, SunNow.G, SunNow.B);
			if (Mx > 1e-4f) DayHaze *= FMath::Lerp(FLinearColor::White, SunNow / Mx, Tw);
		}
		// (2026-11-17) the haze glows by itself, so at night it is a dim moonlit blue: the same on screen whatever the exposure (it is divided by it)
		const float NightBias = Exposure.GetValueOnGameThread() + LowLift.GetValueOnGameThread() + JeebNight::Exposure.GetValueOnGameThread();
		const FLinearColor NightHaze = FLinearColor(0.16f, 0.21f, 0.34f) * FMath::Exp2(-NightBias);
		// (2026-11-26) the mountain-top snowstorm (Tuning.ini [Weather]): the haze goes flat grey, starts at the camera and the fall-off with height
		// is nearly gone, so up there nothing is clear past about 50 m (the density itself is set in AKnightGameState with the other fog changes)
		{
			FLinearColor Haze = FMath::Lerp(DayHaze, NightHaze, Night * Night);
			const float L = Haze.GetLuminance();
			Haze = FMath::Lerp(Haze, FLinearColor(L * 0.95f, L, L * 1.06f), Storm * FMath::Clamp(JeebTune::V().FogGrey, 0.f, 1.f));
			// (2026-12-02, owner: "all of the sky to look white and none to look red") in Silver Point's fog or snowfall, or a storm up
			// there, the haze is a plain white-grey at any hour (dimmer at night), takes none of the sky's or the low sun's colour, and
			// covers the sky too: the height fog's 4 km cutoff, which keeps the far sky clear of haze, is off while it lasts
			const float White = FMath::Clamp(FMath::Max(Storm, AOpenWorld::SilverMistNow), 0.f, 1.f);
			Haze = FMath::Lerp(Haze, FLinearColor(L, L, L * 1.03f), White);
			WhiteNow = White;
			FC->SetFogInscatteringColor(Haze * (1.f - 0.97f * ACaves::CameraInside));   // (0.85 until 2026-11-28: the Deeps' dark passages showed a blue haze)   // (inside a cave the air between is dark, Caves.h)
			const float Mist = FMath::Max3(Storm, 0.7f * AOpenWorld::SilverMistNow, AOpenWorld::HighHazeAlt);   // (2026-12-07: the high haze lies even through its whole height; its thickness is mixed in KnightGameState)   // (2026-12-02: and the always-on haze from Silver Point's height up)   // (2026-11-28: Silver Point's summit fog, the same air, a little thinner)
			FC->SetFogHeightFalloff(FMath::Lerp(OldFalloff, JeebTune::V().FogFalloff, Mist));
			FC->SetStartDistance(FMath::Lerp(HazeStart.GetValueOnGameThread(), 0.f, Mist));
		}
		// Looking toward the sun the haze takes on its colour, most at the low sun (the golden hour)
		const FLinearColor SunCol = SunNow;
		FC->SetDirectionalInscatteringColor(SunCol * (SunGlow.GetValueOnGameThread() * FMath::Lerp(0.3f, 0.1f, High) * (1.f - Night * Night) * (1.f - 0.8f * Storm) * (1.f - WhiteNow) * (1.f - ACaves::CameraInside)));   // (none at night, little in a storm, none in a cave or Silver Point's white fog)
		FC->SetDirectionalInscatteringExponent(6.f);
		FC->SetDirectionalInscatteringStartDistance(4000.f);
		{
			static IConsoleVariable* BlackOn = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Sky.Black"));
			const bool bBlack = BlackOn && BlackOn->GetInt() != 0;
			const float Cut = WhiteNow > 0.02f ? 0.f : 400000.f;   // (0: no cutoff, the sky behind is fogged too)
			bool bDirty = false;
			if (FC->FogCutoffDistance != Cut) { FC->FogCutoffDistance = Cut; bDirty = true; }
			if (!bBlack)   // (LOW's black sky sets these itself, TickBlackSky)
			{
				const FLinearColor Amb = FMath::Lerp(InitAmbient, FLinearColor::Black, WhiteNow);
				const float Cap = InitSkyCapture * (1.f - WhiteNow);
				if (!FC->SkyAtmosphereAmbientContributionColorScale.Equals(Amb, 0.01f)) { FC->SkyAtmosphereAmbientContributionColorScale = Amb; bDirty = true; }
				if (!FMath::IsNearlyEqual(FC->SkyLightCaptureAffectsHeightFogStrength, Cap, 0.01f)) { FC->SkyLightCaptureAffectsHeightFogStrength = Cap; bDirty = true; }
			}
			if (bDirty) FC->MarkRenderStateDirty();
		}
	}
	if (USkyAtmosphereComponent* SA = Atmosphere.Get())
	{
		SA->SetAerialPespectiveViewDistanceScale(Aerial.GetValueOnGameThread());
		SA->SetAerialPerspectiveStartDepth(AerialStart.GetValueOnGameThread());
		{   // (2026-12-08, jeeb.Sky.Rayleigh/Mie/MieAbsorb/Ozone: the air itself, times the map's own; sent only when changed)
			const float M[4] = { Rayleigh.GetValueOnGameThread(), Mie.GetValueOnGameThread(), MieAbsorb.GetValueOnGameThread(), Ozone.GetValueOnGameThread() };
			if (M[0] != AtmoSent[0]) SA->SetRayleighScatteringScale(AtmoBase[0] * FMath::Max(0.f, M[0]));
			if (M[1] != AtmoSent[1]) SA->SetMieScatteringScale(AtmoBase[1] * FMath::Max(0.f, M[1]));
			if (M[2] != AtmoSent[2]) SA->SetMieAbsorptionScale(AtmoBase[2] * FMath::Max(0.f, M[2]));
			if (M[3] != AtmoSent[3]) SA->SetOtherAbsorptionScale(AtmoBase[3] > 0.f ? AtmoBase[3] * FMath::Max(0.f, M[3]) : 0.001881f * FMath::Max(0.f, M[3] - 1.f));   // (a map with no ozone: 2 gives the engine's default ozone)
			if (M[0] != AtmoSent[0] || M[1] != AtmoSent[1] || M[2] != AtmoSent[2] || M[3] != AtmoSent[3]) { TransAt = -999.f; for (int32 k = 0; k < 4; ++k) AtmoSent[k] = M[k]; }
		}
		// (jeeb.Night.Sky: the moonlit night sky brighter or darker; in steps of 0.02, sent only when it changes, 1 = untouched)
		const float SkyF = FMath::RoundToFloat(FMath::Lerp(1.f, FMath::Max(0.f, JeebNight::Sky.GetValueOnGameThread()), Night) * 50.f) / 50.f;
		if (!FMath::IsNearlyEqual(SA->SkyLuminanceFactor.R, SkyF, 0.001f)) SA->SetSkyLuminanceFactor(FLinearColor(SkyF, SkyF, SkyF));
	}

	if (Post)
	{
		FPostProcessSettings& S = Post->Settings;
		// (2026-11-17) the night's grade, eased in with Night: a blue shift and paler colours (jeeb.Night.Tint, the eye's night
		// vision, as in Ghost of Tsushima's Purkinje shift), no warm highlights, and a blue lift in the darkest shadows
		const float Nt = Night * Night * FMath::Clamp(JeebNight::Tint.GetValueOnGameThread(), 0.f, 2.f);
		const float Sa = FMath::Lerp(LowSat.GetValueOnGameThread(), Sat.GetValueOnGameThread(), High) * (1.f - 0.3f * Nt) * (1.f - 0.35f * Storm);   // (a storm greys the colours)
		const float Co = Contrast.GetValueOnGameThread(), Sh = ShadowCool.GetValueOnGameThread();
		const float Wa = Warm.GetValueOnGameThread() * FMath::Lerp(FMath::Max(0.f, LowWarm.GetValueOnGameThread()), 1.f, High) * (1.f - Night * Night);
		{   // (2026-12-08, jeeb.Look.LowWB) white balance at the low sun: the eye adapts to the golden light a little
			const float Wb = FMath::Lerp(FMath::Clamp(LowWB.GetValueOnGameThread(), 2000.f, 12000.f), 6500.f, FMath::Max(High, Night));
			S.bOverride_WhiteTemp = !FMath::IsNearlyEqual(Wb, 6500.f, 1.f);
			S.WhiteTemp = Wb;
		}
		const float NL = Night * FMath::Max(0.f, JeebNight::ShadowLift.GetValueOnGameThread());
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(1.f, 1.f, 1.f, Sa);
		S.ColorContrast = FVector4(Co, Co, Co, 1.f);
		S.ColorOffsetShadows = FVector4(Sh * 0.9f + NL * 0.6f, Sh + NL * 0.8f, Sh * 1.4f + NL * 1.4f, 0.f);
		S.bOverride_ColorGainHighlights = true;
		S.ColorGainHighlights = FVector4(1.f + Wa, 1.f + 0.3f * Wa, 1.f - Wa, 1.f);
		S.bOverride_ColorGain = true;
		S.ColorGain = FVector4(1.f - 0.28f * Nt, 1.f - 0.08f * Nt, 1.f + 0.18f * Nt, 1.f);
		// (jeeb.Look.LowShade) the shade a touch blue-green at the low sun, so the golden light reads against cooler shadow
		const float LS = FMath::Clamp(LowShade.GetValueOnGameThread(), 0.f, 2.f) * (1.f - High) * (1.f - Night) * (1.f - Storm);
		S.bOverride_ColorGainShadows = LS > 0.f;
		S.ColorGainShadows = FVector4(1.f - 0.10f * LS, 1.f + 0.03f * LS, 1.f + 0.10f * LS, 1.f);   // (round 2: the shade keeps some green, was 0.94 0.99 1.08)
		S.BloomIntensity = Bloom.GetValueOnGameThread();
		const float Th = BloomThreshold.GetValueOnGameThread();
		S.bOverride_BloomThreshold = Th >= 0.f;
		S.BloomThreshold = Th;
		S.bOverride_AmbientOcclusionIntensity = S.bOverride_AmbientOcclusionRadius = true;
		S.AmbientOcclusionIntensity = AO.GetValueOnGameThread();
		S.AmbientOcclusionRadius = AORadius.GetValueOnGameThread();
		// (2026-12-06 polish: the sky's lifts (low sun, night, twilight, the dusk lift, the storm) followed the clock underground too, up to
		// about 4 stops at dusk, so a cave's torches blew out bright whenever evening came round, e.g. after a long boss fight. Inside a
		// cave only the cave's own lift applies.)
		// (2026-12-09, agent lights: the same inside a room. Measured in a Silver Point wizard home: these lifts added about 2 stops all night
		// and up to about 4 round dusk, so the candle-lit rooms blew out to pastel whenever the sun was low; the room's own exposure,
		// jeeb.Interior.Exposure, applies there instead. IndoorShare counts only while a room still writes it, so nothing is left stale.)
		const float InRoom = GFrameCounter <= IndoorShareFrame + 2 ? FMath::Clamp(IndoorShare, 0.f, 1.f) : 0.f;
		const float SkyShare = 1.f - FMath::Max(FMath::Clamp(ACaves::CameraInside, 0.f, 1.f), InRoom);
		S.AutoExposureBias = Exposure.GetValueOnGameThread() + SkyShare * (LowLift.GetValueOnGameThread() * (1.f - High) + JeebNight::Exposure.GetValueOnGameThread() * Night
			+ JeebNight::Twilight.GetValueOnGameThread() * (1.f - FMath::SmoothStep(0.f, 7.f, FMath::Abs(SunElevation)))
			+ FMath::Max(0.f, JeebNight::DuskLift.GetValueOnGameThread()) * JeebNight::DuskShapeAt(SunElevation) - 0.3f * Storm
			+ FMath::Max(0.f, SunsetLift.GetValueOnGameThread()) * CurveAt(TEXT("12:0,8:0.55,4:1,1:0.4,-1:0"), SunElevation, 0.f)) + IndoorBias + JeebCaves::ExposureLift() * ACaves::CameraInside;   // (a storm is a little darker)
		{   // (LOW is the level without volumetric clouds, set by ApplyGraphics)
			static IConsoleVariable* VC = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud"));
			if (VC && VC->GetInt() == 0) S.AutoExposureBias += LowTrim.GetValueOnGameThread();
		}
		S.bOverride_VignetteIntensity = true;
		S.VignetteIntensity = Vignette.GetValueOnGameThread();
	}

	SetShafts(Shafts.GetValueOnGameThread() != 0 ? 1 : 0);
	const float C = Contact.GetValueOnGameThread();
	if (C != ContactNow)
		if (ADirectionalLight* SL = Sun.Get())
			if (ULightComponent* L = SL->GetLightComponent()) { L->ContactShadowLength = C; L->MarkRenderStateDirty(); ContactNow = C; }
}

// The moonlight (2026-11-17): MoonW is 0 while the sun lights the ground and eases to 1 by the time it is 8 degrees down. It
// shines from the moon (MoonDir), a cool blue, is the sky atmosphere's second light (the night sky and clouds glow faintly
// with it, and the sky light gathers that), and takes over the sun's shadows: the sun's stop exactly where the moon's start,
// 1 degree below the horizon, where both lights are dark. Hidden by day, so it costs nothing then.
void ADayNight::TickMoon(float MoonW)
{
	const bool bOn = MoonW > 0.f && !JeebLook::Old() && GetWorld()->GetNetMode() != NM_DedicatedServer;
	if (!bMoonShadeTried && GetWorld()->GetNetMode() != NM_DedicatedServer) BakeMoonShade();   // (once, on the first frame: at load, not at dusk)
	if (!Moonlight && bOn)
	{
		Moonlight = NewObject<UDirectionalLightComponent>(this, TEXT("Moonlight"));
		Moonlight->SetMobility(EComponentMobility::Movable);
		Moonlight->SetupAttachment(GetRootComponent());
		Moonlight->SetUsingAbsoluteRotation(true);
		Moonlight->SetAtmosphereSunLight(true);
		Moonlight->SetAtmosphereSunLightIndex(1);
		Moonlight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);   // (no second sun disc: the moon is AMoon's picture)
		// (2026-11-22, owner: the knight's shadow on snow at night "pixely/fuzzy/static") the moon's long low shadows reached the soft
		// filter's widest search almost everywhere, and on bright snow its per-pixel sample scatter showed as grain: the real moon's
		// half a degree keeps its shadows crisp with a small soft edge (was 1.5)
		Moonlight->LightSourceAngle = 0.5f;
		Moonlight->ForwardShadingPriority = 2;   // (water, glass and fog take the moon at night; it is hidden by day)
		Moonlight->SetVolumetricScatteringIntensity(0.f);
		if (ADirectionalLight* S = Sun.Get())
			if (const UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(S->GetLightComponent()))
			{   // the same shadow reach and cascades as the sun's (no far cascade: the forest's far shadows are a daytime touch)
				Moonlight->DynamicShadowDistanceMovableLight = L->DynamicShadowDistanceMovableLight;
				Moonlight->DynamicShadowCascades = L->DynamicShadowCascades;
				Moonlight->CascadeDistributionExponent = L->CascadeDistributionExponent;
				Moonlight->CascadeTransitionFraction = L->CascadeTransitionFraction;
				Moonlight->ShadowDistanceFadeoutFraction = L->ShadowDistanceFadeoutFraction;
				Moonlight->ShadowBias = L->ShadowBias;
				Moonlight->ShadowSlopeBias = L->ShadowSlopeBias;
				Moonlight->LightingChannels = L->LightingChannels;
			}
		Moonlight->SetCastShadows(false);
		Moonlight->SetWorldRotation((-MoonDir).Rotation());
		Moonlight->RegisterComponent();
		Moonlight->SetLightFunctionFadeDistance(1.0e7f);   // (the engine fades a light function out by 1 km: never here)
		Moonlight->SetLightFunctionDisabledBrightness(1.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBNIGHT moonlight made: shadow distance %.0f m, %d cascades"), Moonlight->DynamicShadowDistanceMovableLight / 100.f, Moonlight->DynamicShadowCascades);
	}
	if (!Moonlight) return;
	if (Moonlight->IsVisible() != bOn) Moonlight->SetVisibility(bOn);
	if (!bOn) return;
	Moonlight->SetIntensity(FMath::Max(0.f, JeebNight::Moon.GetValueOnGameThread()) * MoonW);
	Moonlight->SetLightColor(JeebNight::Rgb(JeebNight::MoonColor.GetValueOnGameThread(), FLinearColor(0.75f, 0.84f, 1.f)));
	const int32 Sh = JeebNight::MoonShadows.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Sh != MoonShadowNow) { MoonShadowNow = Sh; Moonlight->SetCastShadows(Sh != 0); }
	if (MoonShadeMat)
	{
		// the map gives way to the moon's own shadow maps near the camera (from 60% to 85% of their reach: 200 m times
		// r.Shadow.DistanceScale, 0.6 on HIGH); with no shadow maps (LOW, or jeeb.Night.MoonShadows 0) the map is used everywhere
		const int32 On = FMath::Clamp(JeebNight::MoonShade.GetValueOnGameThread(), 0, 2);
		if (On != MoonShadeOnSent) { MoonShadeOnSent = On; Moonlight->SetLightFunctionMaterial(On == 2 && MoonShadeTestMat ? MoonShadeTestMat : On ? MoonShadeMat : nullptr); UE_LOG(LogTemp, Log, TEXT("JEEBMOONSHADE light function %d"), On); }
		static IConsoleVariable* DS = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.DistanceScale"));
		static IConsoleVariable* SQ = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ShadowQuality"));
		const bool bMaps = Sh != 0 && (!SQ || SQ->GetInt() > 0);
		const float Reach = bMaps ? Moonlight->DynamicShadowDistanceMovableLight * (DS ? FMath::Max(0.f, DS->GetFloat()) : 1.f) : 0.f;
		if (Reach != MoonShadeNearSent)
		{
			MoonShadeNearSent = Reach;
			MoonShadeMat->SetScalarParameterValue(TEXT("NearStart"), Reach * 0.6f);
			MoonShadeMat->SetScalarParameterValue(TEXT("NearEnd"), Reach * 0.85f);
		}
	}
}

// The land's shadow in the moonlight at every distance (2026-12-11, agent look; owner, picture of Silver Point's cliff at night: "Why are
// these trees in the shade so bright? Please fix them to gradually change to darker when it's night time"). Measured (Docs/Polish/Light.md "Moon shade"):
// the bright trees were moonlit, not sky-lit (sky light off: still bright; moon off: dark), and only past the moon's shadow maps' reach
// (120 m on HIGH, 100 on MEDIUM, none on LOW): there the cliff, turned from the moon, was dark by its own angle, while the trees on it,
// whose needles face every way, took the full moonlight through the mountain. The moon never moves (MoonDir), so this works out once,
// at load, where the land hides it: a top-down map of the world in 8 m cells, each cell's look toward the moon over the land's heights
// (from 3 m over the ground, about a tree's middle, out to 1.5 km), softened with distance like a real penumbra. The moon's light
// function (M_MoonShade, Tools/moonshade_material.py) multiplies the moonlight by it, so the cliff's shadow falls on its trees at any
// distance and on LOW too; near the camera the real shadow maps take over. Looks only, this machine's; no server.
void ADayNight::BakeMoonShade()
{
	bMoonShadeTried = true;
	if (MoonShadeMat || MoonDir.Z <= 0.05f) return;
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_MoonShade.M_MoonShade"));
	if (!M) { UE_LOG(LogTemp, Warning, TEXT("JEEBMOONSHADE /Game/Effects/M_MoonShade missing (Tools/GlareMaterial.ps1): no far moon shadows")); return; }
	const double T0 = FPlatformTime::Seconds();
	constexpr float Cell = 800.f;
	const float X0 = JeebWorld::MinX, Y0 = JeebWorld::MinY;
	const int32 NX = FMath::CeilToInt((JeebWorld::MaxX - X0) / Cell) + 1, NY = FMath::CeilToInt((JeebWorld::MaxY - Y0) / Cell) + 1;
	TArray<float> H; H.SetNumUninitialized(NX * NY);
	for (int32 j = 0; j < NY; ++j)
		for (int32 i = 0; i < NX; ++i)
			H[j * NX + i] = FMath::Max(JeebTerrain::HeightAt(X0 + i * Cell, Y0 + j * Cell), JeebWorld::SeaLevel);
	const double T1 = FPlatformTime::Seconds();
	auto HAt = [&](float X, float Y)
	{
		const float Fx = FMath::Clamp((X - X0) / Cell, 0.f, float(NX - 1) - 0.001f), Fy = FMath::Clamp((Y - Y0) / Cell, 0.f, float(NY - 1) - 0.001f);
		const int32 i = int32(Fx), j = int32(Fy);
		const float A = Fx - i, B = Fy - j;
		const float* R0 = &H[j * NX + i];
		const float* R1 = R0 + NX;
		return FMath::Lerp(FMath::Lerp(R0[0], R0[1], A), FMath::Lerp(R1[0], R1[1], A), B);
	};
	const FVector2D D2 = FVector2D(MoonDir.X, MoonDir.Y).GetSafeNormal();
	const float Rise = MoonDir.Z / FMath::Max(0.05f, FVector2D(MoonDir.X, MoonDir.Y).Size());   // (height gained per cm toward the moon)
	TArray<FColor> Px; Px.SetNumUninitialized(NX * NY);
	int32 Dark = 0;
	ParallelFor(NY, [&](int32 j)
	{
		for (int32 i = 0; i < NX; ++i)
		{
			const float X = X0 + i * Cell, Y = Y0 + j * Cell, Z = H[j * NX + i] + 300.f;
			float V = 1.f;
			for (float T = 400.f; T < 150000.f && V > 0.f; T += 400.f + T * 0.02f)
			{
				const float Over = Z + T * Rise - HAt(X + D2.X * T, Y + D2.Y * T);   // (the ray's height over the land there)
				V = FMath::Min(V, FMath::Clamp(0.5f + Over / (300.f + 0.05f * T), 0.f, 1.f));   // (a soft edge, wider further from what casts it)
			}
			const uint8 B = uint8(FMath::RoundToInt(V * 255.f));
			Px[j * NX + i] = FColor(B, B, B, 255);
		}
	});
	for (const FColor& C : Px) Dark += C.R < 128 ? 1 : 0;
	UTexture2D* Tx = UTexture2D::CreateTransient(NX, NY, PF_B8G8R8A8, TEXT("MoonShade"));
	if (!Tx) return;
	Tx->SRGB = false;
	Tx->Filter = TF_Bilinear;
	Tx->AddressX = Tx->AddressY = TA_Clamp;
	Tx->NeverStream = true;
	void* Data = Tx->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
	Tx->GetPlatformData()->Mips[0].BulkData.Unlock();
	Tx->UpdateResource();
	MoonShadeTex = Tx;
	MoonShadeMat = UMaterialInstanceDynamic::Create(M, this);
	MoonShadeMat->SetTextureParameterValue(TEXT("Shade"), Tx);
	MoonShadeMat->SetVectorParameterValue(TEXT("Box"), FLinearColor(X0 - Cell * 0.5f, Y0 - Cell * 0.5f, 1.f / (NX * Cell), 1.f / (NY * Cell)));
#if !UE_BUILD_SHIPPING
	if (UTexture2D* TestTx = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8, TEXT("MoonShadeTest")))
	{
		TestTx->SRGB = false;
		*static_cast<FColor*>(TestTx->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE)) = FColor(64, 64, 64, 255);
		TestTx->GetPlatformData()->Mips[0].BulkData.Unlock();
		TestTx->UpdateResource();
		MoonShadeTestMat = UMaterialInstanceDynamic::Create(M, this);
		MoonShadeTestMat->SetTextureParameterValue(TEXT("Shade"), TestTx);
		MoonShadeTestMat->SetVectorParameterValue(TEXT("Box"), FLinearColor(-1.0e9f, -1.0e9f, 1.0e-10f, 1.0e-10f));
		MoonShadeTestMat->SetScalarParameterValue(TEXT("NearEnd"), 0.f);
	}
	{   // (test runs: the map's values on a line north from Silver Point's middle, over its cliff, and -MoonShadeDump writes the map)
		FString Line;
		for (int32 k = 0; k <= 30; ++k)
		{
			const int32 i = FMath::RoundToInt((51050.f - X0) / Cell), j = FMath::RoundToInt((56250.f + k * 1000.f - Y0) / Cell);
			if (i >= 0 && i < NX && j >= 0 && j < NY) Line += FString::Printf(TEXT(" %d:%d"), k * 10, int32(Px[j * NX + i].R));
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBMOONSHADE north of Silver Point (m:value 0-255):%s"), *Line);
		if (FParse::Param(FCommandLine::Get(), TEXT("MoonShadeDump")))
		{
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(NX, NY, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("MoonShade.png")));
		}
	}
#endif
	MoonShadeOnSent = -1; MoonShadeNearSent = -1.f;
	UE_LOG(LogTemp, Log, TEXT("JEEBMOONSHADE %dx%d cells of 8 m, %.1f%% of the world in the land's moon shadow; heights %.0f ms, looks %.0f ms"),
		NX, NY, 100.f * Dark / FMath::Max(1, Px.Num()), (T1 - T0) * 1000.0, (FPlatformTime::Seconds() - T1) * 1000.0);
}

// Gentle light shafts round the sun (TownLab's new look, 2026-11-14): bloom shafts only; the occlusion pass is left off, it costs and darkens
void ADayNight::SetShafts(int32 On)
{
	if (On == ShaftsNow) return;
	ADirectionalLight* SL = Sun.Get();
	UDirectionalLightComponent* L = SL ? Cast<UDirectionalLightComponent>(SL->GetLightComponent()) : nullptr;
	if (!L) return;
	L->bEnableLightShaftBloom = On != 0;
	L->BloomScale = 0.12f;
	L->BloomThreshold = 0.35f;
	L->BloomMaxBrightness = 4.f;
	L->BloomTint = FColor(255, 214, 160);
	L->bEnableLightShaftOcclusion = false;
	L->MarkRenderStateDirty();
	ShaftsNow = On;
	CanopyShaftSent = -1.f;   // (the canopy shafts are sent again on top)
}

// Shafts of sunlight through the canopy (2026-12-08, agent lights). The sun's bloom shafts (above) are gentle and see through everything.
// Under the trees at the low sun they now take the occlusion pass, so the trunks and leaves cut them into beams through the gaps, and
// they grow stronger: the Skyrim forest look, seen looking toward the sun. Strength: how much canopy is over the camera (JeebCanopy, five
// spots 8 m apart) times the low sun (from 2 to 22 degrees up), eased over about a second; it is sent to the light only in steps of 0.04.
// The occlusion pass darkens what the trees hide only a little (to 75% at full strength), so the beams stand out. This machine's
// view only; jeeb.Look.CanopyShafts (0 none, 2 twice as strong).
void ADayNight::TickCanopyShafts(float Dt)
{
	if (IsNetMode(NM_DedicatedServer) || ShaftsNow != 1) return;
	ADirectionalLight* SL = Sun.Get();
	UDirectionalLightComponent* L = SL ? Cast<UDirectionalLightComponent>(SL->GetLightComponent()) : nullptr;
	if (!L) return;
	FVector Cam(1.0e9f);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	float Cover = 0.f;
	if (Cam.X < 1.0e8f)
	{
		static const FVector2D Off[5] = { {0.f, 0.f}, {800.f, 0.f}, {-800.f, 0.f}, {0.f, 800.f}, {0.f, -800.f} };
		for (const FVector2D& O : Off) Cover += JeebCanopy::Cover(Cam.X + O.X, Cam.Y + O.Y) / 5.f;
	}
	const float LowSun = FMath::SmoothStep(1.f, 5.f, SunElevation) * (1.f - FMath::SmoothStep(16.f, 26.f, SunElevation));
	const float Want = FMath::Clamp(JeebNature::CanopyShafts.GetValueOnGameThread(), 0.f, 2.f) * FMath::SmoothStep(0.15f, 0.55f, Cover) * LowSun
		* (1.f - Storm) * (1.f - ACaves::CameraInside) * (JeebLook::Old() ? 0.f : 1.f);
	CanopyShaftNow = FMath::FInterpTo(CanopyShaftNow, Want, Dt, 3.f);
	const float Q = FMath::RoundToFloat(CanopyShaftNow * 25.f) / 25.f;
	if (Q == CanopyShaftSent) return;
	CanopyShaftSent = Q;
	// (round 2: at 0.5 bloom and no darkening the beams barely showed against the bright sky through the crowns; now stronger, and the
	// occlusion pass darkens what the trees hide a little, 25% at full strength, so the beams stand out from the shade between them)
	L->bEnableLightShaftOcclusion = Q > 0.f;
	L->OcclusionMaskDarkness = FMath::Lerp(1.f, 0.75f, FMath::Min(Q, 1.f));
	L->BloomScale = FMath::Lerp(0.12f, 1.1f, FMath::Min(Q, 1.f)) * FMath::Max(1.f, Q);
	L->BloomThreshold = FMath::Lerp(0.35f, 0.08f, FMath::Min(Q, 1.f));
	L->BloomMaxBrightness = FMath::Lerp(4.f, 12.f, FMath::Min(Q, 1.f));
	L->MarkRenderStateDirty();
	UE_LOG(LogTemp, Log, TEXT("JEEBSHAFT canopy shafts %.2f (canopy over the camera %.2f, sun %.1f degrees up)"), Q, Cover, SunElevation);
}

// The sun's glare (2026-12-11, agent look; owner: "I also need it to exist when a player is looking somewhat in the direction of the sun
// but the sun isn't on the screen ... when a player turns, I want it to gradually wear off, not all at once"). The engine's light shafts
// are drawn round the sun's point on the screen, so they go when the sun leaves it. M_SunGlare (Tools/glare_material.py) adds a soft warm
// veil toward the sun, strongest round it and fading with each pixel's angle from it (so it still shows at the edge nearest an off-screen
// sun), plus a faint even veil, screen-blended after the tonemapper: one tiny full-screen pass, skipped when the glare is 0.
// Its strength: the view's angle from the sun (full within 30 degrees, none past 80), the sun's height (full from 2 to 20 degrees up,
// 45% at noon, none below the horizon), how much of the sun the camera sees (a look toward it every 0.1 s past hills, buildings and
// cave roofs, eased), none in a cave, a room, the mountain's storm or white fog. It rises in about a quarter of a second and wears off
// over jeeb.Look.GlareFade (2.5 s). This machine's view only.
void ADayNight::TickGlare(float Dt)
{
	if (IsNetMode(NM_DedicatedServer) || !Post) return;
	ADirectionalLight* SL = Sun.Get();
	ULightComponent* L = SL ? SL->GetLightComponent() : nullptr;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();   // (this machine's camera; looks only)
	if (!L || !PC || !PC->PlayerCameraManager) return;
	if (!bGlareTried)
	{
		bGlareTried = true;
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_SunGlare.M_SunGlare")))
		{
			GlareMat = UMaterialInstanceDynamic::Create(M, this);
			Post->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, GlareMat));
			GlareWeightSent = 0.f;
		}
		else UE_LOG(LogTemp, Warning, TEXT("JEEBGLARE /Game/Effects/M_SunGlare missing (Tools/GlareMaterial.ps1): no glare"));
	}
	if (!GlareMat) return;
	using namespace JeebNature;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Away = L->GetDirection();   // (the way the sunlight travels)
	const FVector ToSun = -Away;
	// how much of the sun the camera sees: a look toward it every 0.1 s (hills, buildings, cave roofs; leaves have no collision, so the
	// glare stays under the canopy, as the owner liked it), eased over about half a second so a passing trunk only dims it a little
	GlareTraceT += Dt;
	if (GlareTraceT > 0.1f && SunElevation > -1.f)
	{
		GlareTraceT = 0.f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebGlare), false);
		if (const APawn* Me = PC->GetPawn()) Q.AddIgnoredActor(Me);
		FHitResult Hit;
		GlareSeenWant = GetWorld()->LineTraceSingleByChannel(Hit, Cam, Cam + ToSun * 1.0e6f, ECC_Visibility, Q) ? 0.f : 1.f;
	}
	GlareSeen = FMath::FInterpTo(GlareSeen, GlareSeenWant, Dt, 2.f);
	const float Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Fwd, ToSun), -1.f, 1.f)));
	const float View = 1.f - FMath::SmoothStep(30.f, 80.f, Ang);
	const float Day = FMath::SmoothStep(-0.5f, 2.f, SunElevation) * FMath::Lerp(1.f, 0.45f, FMath::SmoothStep(20.f, 34.f, SunElevation));
	const float InRoom = GFrameCounter <= IndoorShareFrame + 2 ? FMath::Clamp(IndoorShare, 0.f, 1.f) : 0.f;
	const float Env = (1.f - Storm) * (1.f - WhiteNow) * (1.f - FMath::Clamp(ACaves::CameraInside, 0.f, 1.f)) * (1.f - InRoom) * (JeebLook::Old() ? 0.f : 1.f);
	const float Want = FMath::Clamp(JeebNature::Glare.GetValueOnGameThread(), 0.f, 3.f) * View * Day * GlareSeen * Env;
	// up in about a quarter of a second, down over jeeb.Look.GlareFade
	GlareNow = Want > GlareNow ? FMath::FInterpTo(GlareNow, Want, Dt, 8.f) : FMath::FInterpTo(GlareNow, Want, Dt, 2.5f / FMath::Max(0.2f, GlareFade.GetValueOnGameThread()));
	if (GlareNow < 0.002f && Want <= 0.f) GlareNow = 0.f;
	if (JeebNature::Glare.GetValueOnGameThread() <= 0.f) GlareNow = 0.f;   // (switched off: at once)
	Glare = GlareNow;
	const float W = GlareNow > 0.f ? 1.f : 0.f;
	if (W != GlareWeightSent)
	{
		GlareWeightSent = W;
		for (FWeightedBlendable& B : Post->Settings.WeightedBlendables.Array) if (B.Object == GlareMat) B.Weight = W;
	}
	if (W <= 0.f) return;
	// the glare's colour: the sun's own (the sky atmosphere reddens a low sun), a warm gold at the low sun, paler toward noon
	const FLinearColor Sc = L->GetLightColor();
	const FLinearColor Warm = FMath::Lerp(FLinearColor(1.f, 0.74f, 0.46f), FLinearColor(1.f, 0.9f, 0.76f), FMath::SmoothStep(8.f, 30.f, SunElevation));
	FLinearColor T = Warm * FLinearColor(FMath::Lerp(1.f, Sc.R, 0.5f), FMath::Lerp(1.f, Sc.G, 0.5f), FMath::Lerp(1.f, Sc.B, 0.5f));
	const float Mx = FMath::Max3(T.R, T.G, T.B);
	if (Mx > 0.01f) { T /= Mx; T.A = 1.f; }
	GlareMat->SetVectorParameterValue(TEXT("SunAway"), FLinearColor(Away.X, Away.Y, Away.Z, 0.f));
	GlareMat->SetVectorParameterValue(TEXT("Tint"), T);
	GlareMat->SetScalarParameterValue(TEXT("Strength"), GlareNow * FMath::Max(0.f, GlareStrength.GetValueOnGameThread()));
	GlareMat->SetScalarParameterValue(TEXT("Width"), FMath::Max(0.005f, GlareWidth.GetValueOnGameThread()));
	GlareMat->SetScalarParameterValue(TEXT("Veil"), GlareNow * FMath::Max(0.f, GlareVeil.GetValueOnGameThread()));
	static float LoggedAt = -1.f;   // (JEEBGLARE in tenths, for test runs)
	const float Tenth = FMath::RoundToFloat(GlareNow * 10.f) / 10.f;
	if (Tenth != LoggedAt) { LoggedAt = Tenth; UE_LOG(LogTemp, Log, TEXT("JEEBGLARE %.1f (view %.0f degrees from the sun, sun %.1f up, seen %.2f)"), Tenth, Ang, SunElevation, GlareSeen); }
}

// The morning mist in the valleys (2026-12-08, agent lights). The height fog's second layer (the first is the day's haze): thick at
// jeeb.Mist.Height over the rivers, thinning fast above, so it lies in the river valleys and low ground while the hills and the mountain
// stand clear over it. By the clock (the same sun every player sees): it gathers before dawn, is thickest from sunrise until the sun is
// about 7 degrees up and burns off by about 17 degrees, only in the morning (after midnight); none in the mountain's storm or white fog,
// or in a cave. Sent to the fog only when it changes by a step (0.002). jeeb.Mist.* (Valley, Density, Height, Falloff).
void ADayNight::TickValleyMist(float Dt)
{
	if (IsNetMode(NM_DedicatedServer)) return;
	UExponentialHeightFogComponent* FC = Fog.IsValid() ? Fog->GetComponent() : nullptr;
	if (!FC) return;
	const float Held = JeebNature::ValleyMistHeld.GetValueOnGameThread();
	float M = Held >= 0.f ? FMath::Clamp(Held, 0.f, 1.f)
		: (Phase > 0.5f ? FMath::SmoothStep(-6.5f, -1.5f, SunElevation) * (1.f - FMath::SmoothStep(7.f, 17.f, SunElevation)) : 0.f);
	M *= (1.f - Storm) * (1.f - WhiteNow) * (1.f - ACaves::CameraInside) * (JeebLook::Old() ? 0.f : 1.f);
	ValleyMist = M;
	const float D = FMath::RoundToFloat(M * FMath::Max(0.f, JeebNature::MistDensity.GetValueOnGameThread()) * 500.f) / 500.f;
	const float Fall = FMath::Max(0.001f, JeebNature::MistFalloff.GetValueOnGameThread());
	const float Off = JeebWorld::RiverLevel + 100.f * JeebNature::MistHeight.GetValueOnGameThread() - FC->GetComponentLocation().Z;
	if (D == ValleyMistSent && FC->SecondFogData.FogHeightFalloff == Fall && FMath::IsNearlyEqual(FC->SecondFogData.FogHeightOffset, Off, 1.f)) return;
	ValleyMistSent = D;
	FC->SecondFogData.FogDensity = D;
	FC->SecondFogData.FogHeightFalloff = Fall;
	FC->SecondFogData.FogHeightOffset = Off;
	FC->MarkRenderStateDirty();
	static double MistLogAt = 0.0;
	if (FPlatformTime::Seconds() - MistLogAt > 5.0) { MistLogAt = FPlatformTime::Seconds(); UE_LOG(LogTemp, Log, TEXT("JEEBMIST valley mist %.2f (density %.3f, %.0f m over the rivers; sun %.1f degrees, phase %.2f)"), M, D, JeebNature::MistHeight.GetValueOnGameThread(), SunElevation, Phase); }
}

// The clouds drift slowly overhead, and the weather changes every few minutes: sometimes a clear sky, sometimes about
// 50% more cloud than the old fixed look, and sometimes something in between. Changes ease in over about a minute.
void ADayNight::TickClouds(float DeltaSeconds)
{
	if (!CloudMat) return;

	// A steady breeze moves the whole cloud pattern (the direction wanders a little over the minutes)
	const float Heading = 0.6f + 0.4f * FMath::Sin(Clock * 0.003f);
	CloudMat->SetVectorParameterValue(TEXT("WindVelocity"), FLinearColor(FMath::Cos(Heading), FMath::Sin(Heading), 0.f, 1.f));
	CloudMat->SetScalarParameterValue(TEXT("WindMultiplier"), CloudWindSpeed);

	CloudHold -= DeltaSeconds;
	if (CloudHold <= 0.f)
	{
		const float Pick = WeatherRand.FRand();
		if (Pick < 0.28f)      CloudTarget = WeatherRand.FRandRange(0.f, 0.12f);    // a clear sky
		else if (Pick < 0.64f) CloudTarget = WeatherRand.FRandRange(0.5f, 1.1f);    // scattered cloud, about the old look
		else                   CloudTarget = WeatherRand.FRandRange(1.35f, 1.5f);   // heavy: about 50% more cloud
		CloudHold = WeatherRand.FRandRange(90.f, 210.f);
	}
	CloudCover = FMath::FInterpTo(CloudCover, CloudTarget, DeltaSeconds, 0.04f);
	if (JeebLook::CloudCoverFix.GetValueOnGameThread() >= 0.f) CloudCover = JeebLook::CloudCoverFix.GetValueOnGameThread();   // (test pictures)

	// Cover moves the amount of sky the clouds fill; density thins them to wisps (and nothing) toward a clear sky
	const float CoverUse = FMath::Lerp(CloudCover, 2.6f, Storm);   // (a storm: the sky is solid cloud)
	CloudMat->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), BaseCoverage + 0.5f * (CoverUse - 1.f));
	CloudMat->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), BaseDensity * JeebLook::CloudDensity.GetValueOnGameThread() * FMath::Clamp(0.15f + 0.85f * CoverUse, 0.f, 1.3f));
#if !UE_BUILD_SHIPPING
	// (test pictures: jeeb.Cloud.Set="Name=Value;Name=Value" sets any of the material's scalars each frame)
	const FString Set = JeebLook::CloudSet.GetValueOnGameThread();
	if (!Set.IsEmpty())
	{
		TArray<FString> Parts; Set.ParseIntoArray(Parts, TEXT(";"));
		for (const FString& P : Parts) { FString K, Val; if (P.Split(TEXT("="), &K, &Val)) CloudMat->SetScalarParameterValue(FName(*K.TrimStartAndEnd()), FCString::Atof(*Val)); }
	}
#endif
}

// The HIGH volumetric clouds' layer, sampling and light, from the jeeb.Cloud.* variables (re-sent only when one changes)
void ADayNight::ApplyCloudLook()
{
	using namespace JeebLook;
	UVolumetricCloudComponent* VC = CloudComp.Get();
	if (!VC) return;
	const float Sm = CloudSamples.GetValueOnGameThread(), Sh = CloudShadowSamples.GetValueOnGameThread(), Tr = CloudTrace.GetValueOnGameThread();
	const float Bo = CloudBottom.GetValueOnGameThread(), He = CloudHeight.GetValueOnGameThread(), Un = CloudUnder.GetValueOnGameThread();
	const float Bn = CloudBounce.GetValueOnGameThread(), Sc = CloudScale.GetValueOnGameThread(), Fi = CloudFill.GetValueOnGameThread(), Wa = CloudWarm.GetValueOnGameThread();
	const FString Now = FString::Printf(TEXT("%g %g %g %g %g %g %g %g %g %g"), Sm, Sh, Tr, Bo, He, Un, Bn, Sc, Fi, Wa);
	if (Now == CloudSent) return;
	CloudSent = Now;
	VC->SetLayerBottomAltitude(Bo);
	VC->SetLayerHeight(He);
	VC->SetTracingMaxDistance(Tr);
	VC->SetViewSampleCountScale(Sm);
	VC->SetReflectionViewSampleCountScale(Sm);   // (the sky light's capture of the clouds too)
	VC->SetShadowViewSampleCountScale(Sh);
	VC->SetShadowReflectionViewSampleCountScale(Sh);
	VC->SetSkyLightCloudBottomOcclusion(Un);
	// light bounced up off sunny grass and earth: a warm grey (the engine's own is a plain 0.3 grey)
	const float W = FMath::Clamp((Bn - 0.3f) / 0.3f, 0.f, 1.f);
	VC->SetGroundAlbedo(FLinearColor(Bn * (1.f + 0.10f * W), Bn, Bn * (1.f - 0.20f * W)).ToFColor(true));
	if (CloudMat && CloudBaseScale != 0.f) CloudMat->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), CloudBaseScale * Sc);
	if (CloudMat && CloudBaseFill != 0.f) CloudMat->SetScalarParameterValue(TEXT("FillScatterIntensity"), CloudBaseFill * Fi);
	if (ADirectionalLight* S = Sun.Get())
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(S->GetLightComponent()))
		{
			L->CloudScatteredLuminanceScale = FLinearColor(1.f, 1.f - 0.10f * Wa, 1.f - 0.28f * Wa);   // golden light through the heaps
			L->MarkRenderStateDirty();
		}
	UE_LOG(LogTemp, Log, TEXT("JEEBCLOUD samples %.2f shadow %.2f trace %.0f km layer %.1f + %.1f km under %.2f bounce %.2f scale x%.2f fill x%.2f warm %.2f"), Sm, Sh, Tr, Bo, He, Un, Bn, Sc, Fi, Wa);
}

// LOW's sky (2026-11-13): no volumetric clouds there, so a ring of painted cumulus cards (T_Cumulus's four heaps, M_Cumulus)
// stands far out round the camera, low over the horizon like distant fair-weather heaps. All in one mesh: one draw, a few
// dozen triangles. It moves with the camera (never comes closer), and hides while the volumetric clouds are on.
namespace
{
	constexpr float LowCloudRing = 300000.f;   // 3 km out: behind every hill of the 2.3 x 1.7 km world
}

void ADayNight::BuildLowClouds()
{
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Cumulus.M_Cumulus"));
	if (!Mat) { UE_LOG(LogTemp, Warning, TEXT("M_Cumulus is missing: run Tools/BuildMaterials.ps1. LOW's sky stays clear.")); return; }
	LowClouds = NewObject<UProceduralMeshComponent>(this, TEXT("LowClouds"));
	LowClouds->SetupAttachment(GetRootComponent());
	LowClouds->SetUsingAbsoluteLocation(true);
	LowClouds->SetUsingAbsoluteRotation(true);
	LowClouds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LowClouds->SetCastShadow(false);
	LowClouds->bAffectDistanceFieldLighting = false;
	LowClouds->SetVisibleInRayTracing(false);
	LowClouds->RegisterComponent();

	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	FRandomStream R(9127);   // (the same sky on every machine and every run)
	const int32 Count = 26;
	for (int32 i = 0; i < Count; ++i)
	{
		const float Yaw = (i + R.FRandRange(-0.35f, 0.35f)) * 2.f * PI / Count;
		if (R.FRand() < 0.18f) continue;   // a few gaps of open sky
		const float Dist = LowCloudRing * R.FRandRange(0.85f, 1.1f);
		const float Size = R.FRandRange(90000.f, 170000.f);           // 0.9 to 1.7 km across
		const float Base = Dist * FMath::Tan(FMath::DegreesToRadians(R.FRandRange(1.5f, 5.5f)));   // the flat base a few degrees up
		const FVector Out(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f), Side(-Out.Y, Out.X, 0.f);
		const FVector Mid = Out * Dist;
		// the tile's flat base sits at 0.79 of its height: put that on Base
		const float Bottom = Base - Size * (1.f - 0.79f);
		const int32 Tile = R.RandRange(0, 3);
		const float U0 = (Tile % 2) * 0.5f, V0 = (Tile / 2) * 0.5f;
		const bool bFlip = R.FRand() < 0.5f;
		const int32 First = V.Num();
		const FVector P[4] = { Mid - Side * Size * 0.5f + FVector(0, 0, Bottom), Mid + Side * Size * 0.5f + FVector(0, 0, Bottom),
		                       Mid + Side * Size * 0.5f + FVector(0, 0, Bottom + Size), Mid - Side * Size * 0.5f + FVector(0, 0, Bottom + Size) };
		const float Ul = bFlip ? U0 + 0.5f : U0, Ur = bFlip ? U0 : U0 + 0.5f;
		const FVector2D Q[4] = { FVector2D(Ul, V0 + 0.5f), FVector2D(Ur, V0 + 0.5f), FVector2D(Ur, V0), FVector2D(Ul, V0) };
		for (int32 k = 0; k < 4; ++k) { V.Add(P[k]); N.Add(-Out); UV.Add(Q[k]); C.Add(FLinearColor::White); }
		T.Append({ First, First + 2, First + 1, First, First + 3, First + 2 });   // (M_Cumulus is two-sided: seen from the middle either way)
	}
	LowClouds->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
	LowCloudMat = UMaterialInstanceDynamic::Create(Mat, this);
	LowCloudMat->SetScalarParameterValue(TEXT("Opacity"), 1.f);   // (solid in the middle: at 0.95 the sun disc behind showed through as a white ball)
	LowClouds->SetMaterial(0, LowCloudMat);
	LowClouds->SetVisibility(false);
}

void ADayNight::TickLowClouds(float High)
{
	if (!LowClouds || !LowCloudMat) return;
	static IConsoleVariable* VolCloud = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud"));
	const bool bShow = VolCloud && VolCloud->GetInt() == 0 && JeebBlackSky::On.GetValueOnGameThread() == 0;   // (none under LOW's black sky)
	if (LowClouds->IsVisible() != bShow) LowClouds->SetVisibility(bShow);
	if (!bShow) return;
	// (purely a look on this machine: the local camera, null-checked)
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) LowClouds->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation());
	// lit sides take the sun's colour, shaded sides the sky's blue-grey (warmer and dimmer at the low sun)
	FLinearColor SunCol = FLinearColor::White;
	if (ADirectionalLight* S = Sun.Get()) SunCol = S->GetLightComponent()->GetLightColor();
	// (at the low sun the sky behind them is a deep dusky brown: the heaps go dim, amber on top and dusky mauve below, like HIGH's)
	// (M_Cumulus takes no fog, so a share of the haze's own colour is mixed in here: far heaps sit in the same air as the hills)
	FLinearColor Haze(0.6f, 0.62f, 0.68f);
	if (UExponentialHeightFogComponent* FC = Fog.IsValid() ? Fog->GetComponent() : nullptr) Haze = FC->FogInscatteringLuminance;
	// (second review, 2026-11-14: at the low sun the heaps read as cold lavender stickers on the orange sky. Now their lit
	// side is the sun's colour pulled toward a warm cream-peach, their base a muted warm brown-pink, and more of the sky's
	// own orange haze goes in as the sun sinks; noon is as before)
	const float HazeShare = FMath::Lerp(JeebLook::LowCloudHaze.GetValueOnGameThread() + 0.1f, JeebLook::LowCloudHaze.GetValueOnGameThread(), High);
	const FLinearColor LitLow = FMath::Lerp(SunCol, FLinearColor(1.f, 0.84f, 0.66f), 0.4f);
	const FLinearColor LitHigh = FMath::Lerp(SunCol, FLinearColor(1.f, 0.98f, 0.94f), 0.5f);
	LowCloudMat->SetVectorParameterValue(TEXT("Lit"), FMath::Lerp(FMath::Lerp(LitLow, LitHigh, High), Haze, HazeShare));
	LowCloudMat->SetVectorParameterValue(TEXT("Shade"), FMath::Lerp(FMath::Lerp(FLinearColor(0.52f, 0.36f, 0.30f), FLinearColor(0.58f, 0.64f, 0.76f), High), Haze, HazeShare));
	LowCloudMat->SetScalarParameterValue(TEXT("Bright"), JeebLook::LowCloudBright.GetValueOnGameThread() * FMath::Lerp(JeebLook::LowCloudDusk.GetValueOnGameThread(), 1.f, High) * FMath::Lerp(1.f, 0.25f, Night));   // (dimmer at night: 2026-11-17)
}

void ADayNight::TickBlackSky()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const bool bOn = JeebBlackSky::On.GetValueOnGameThread() != 0 && !JeebLook::Old();
	if (bOn && !BlackSky)
	{
		// (opaque unlit black, Tools/black_sky_material.py: no sky light or shine turns it navy, and the black haze over it keeps it black.
		// A see-through unlit no-fog material crashed the GPU skinning, 2026-11-28; M_Color, lit, came out dark navy)
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_BlackSky.M_BlackSky"));
		if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		if (!Base) { UE_LOG(LogTemp, Warning, TEXT("JEEBSKY black sky: material missing")); return; }
		// a 1 m sphere, every triangle both ways round (an engine sphere scaled by minus stays culled from inside)
		BlackSky = NewObject<UProceduralMeshComponent>(this, TEXT("BlackSky"));
		{
			TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
			const int32 Rings = 16, Segs = 32;
			for (int32 r = 0; r <= Rings; ++r)
				for (int32 s = 0; s <= Segs; ++s)
				{
					const float Th = PI * r / Rings, Ph = 2.f * PI * s / Segs;
					const FVector P(FMath::Sin(Th) * FMath::Cos(Ph), FMath::Sin(Th) * FMath::Sin(Ph), FMath::Cos(Th));
					V.Add(P * 100.f); N.Add(-P); UV.Add(FVector2D(float(s) / Segs, float(r) / Rings));
				}
			for (int32 r = 0; r < Rings; ++r)
				for (int32 s = 0; s < Segs; ++s)
				{
					const int32 A = r * (Segs + 1) + s, B = A + Segs + 1;
					T.Append({ A, B, A + 1, A + 1, B, B + 1, A, A + 1, B, A + 1, B + 1, B });
				}
			BlackSky->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
		}
		BlackSky->SetMobility(EComponentMobility::Movable);
		BlackSky->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BlackSky->SetCastShadow(false);
		BlackSky->bAffectDistanceFieldLighting = false;
		BlackSky->bNeverDistanceCull = true;
		BlackSky->SetVisibleInRayTracing(false);
		BlackSky->bVisibleInReflectionCaptures = false;
		BlackSky->bVisibleInRealTimeSkyCaptures = false;   // (the sky light keeps gathering the real sky: the world stays lit)
		if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this)) { D->SetVectorParameterValue(TEXT("Color"), FLinearColor::Black); BlackSky->SetMaterial(0, D); }
		BlackSky->RegisterComponent();
		UE_LOG(LogTemp, Log, TEXT("JEEBSKY black sky dome on, radius %.0f m"), JeebBlackSky::Radius.GetValueOnGameThread());
	}
	if (!BlackSky) return;
	if (BlackSky->IsVisible() != bOn) BlackSky->SetVisibility(bOn);
	// (2026-11-28, second pass: the haze still took the sky atmosphere's and sky light's blue, so the dome came out dark navy, and the
	// fog thinned with height, so the snowy far range stood out bright above it. Under the black sky the haze gets none of the sky's
	// colour and hardly thins with height; both are put back when LOW is left)
	static FLinearColor SavedAmbient(1.f, 1.f, 1.f); static float SavedSkyCapture = 1.f, SavedMaxOpacity = 1.f; static bool bSaved = false;
	UExponentialHeightFogComponent* FogC = Fog.IsValid() ? Fog->GetComponent() : nullptr;
	if (FogC && bOn && !bSaved)
	{
		bSaved = true; SavedAmbient = FogC->SkyAtmosphereAmbientContributionColorScale; SavedSkyCapture = FogC->SkyLightCaptureAffectsHeightFogStrength; SavedMaxOpacity = FogC->FogMaxOpacity;
		FogC->SetSkyAtmosphereAmbientContributionColorScale(FLinearColor::Black);
		FogC->SkyLightCaptureAffectsHeightFogStrength = 0.f;
		FogC->SetFogMaxOpacity(1.f);
		FogC->MarkRenderStateDirty();
	}
	else if (FogC && !bOn && bSaved)
	{
		bSaved = false;
		FogC->SetSkyAtmosphereAmbientContributionColorScale(SavedAmbient);
		FogC->SkyLightCaptureAffectsHeightFogStrength = SavedSkyCapture;
		FogC->SetFogMaxOpacity(SavedMaxOpacity);
		FogC->MarkRenderStateDirty();
	}
	if (!bOn) return;
	if (FogC && Storm < 0.01f && AOpenWorld::SilverMistNow < 0.01f) FogC->SetFogHeightFalloff(FMath::Max(0.0001f, JeebBlackSky::Falloff.GetValueOnGameThread()));
	// (purely a look on this machine: the local camera, null-checked) the engine sphere is 1 m across; the dome is 1 m across, scaled out to the radius
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) BlackSky->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation());
	const float S = FMath::Max(200.f, JeebBlackSky::Radius.GetValueOnGameThread());
	if (!BlackSky->GetComponentScale().Equals(FVector(S), 0.5f)) BlackSky->SetWorldScale3D(FVector(S));
	// the haze: darker (it blends into the black) and starting close by; no sky-blue aerial perspective on the dome
	if (UExponentialHeightFogComponent* FC = Fog.IsValid() ? Fog->GetComponent() : nullptr)
	{
		FC->SetFogInscatteringColor(FC->FogInscatteringLuminance * FMath::Lerp(FMath::Clamp(JeebBlackSky::HazeMul.GetValueOnGameThread(), 0.f, 1.f), 1.f, WhiteNow));   // (2026-12-02: Silver Point's white fog stays white under the black sky)
		FC->SetDirectionalInscatteringColor(FC->DirectionalInscatteringLuminance * FMath::Clamp(JeebBlackSky::HazeMul.GetValueOnGameThread(), 0.f, 1.f));
		if (Storm < 0.01f && AOpenWorld::SilverMistNow < 0.01f) FC->SetStartDistance(JeebBlackSky::HazeStart.GetValueOnGameThread());
	}
	if (USkyAtmosphereComponent* SA = Atmosphere.Get()) SA->SetAerialPespectiveViewDistanceScale(0.f);
}
