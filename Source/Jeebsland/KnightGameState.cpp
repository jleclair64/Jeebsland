#include "KnightGameState.h"
#include "PitFight.h"
#include "RoadHouses.h"
#include "Outposts.h"
#include "HouseInterior.h"
#include "Palette.h"
#include "GameFramework/HUD.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "WaterLook.h"
#include "GameFramework/GameUserSettings.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "GearWall.h"
#include "FillerLineup.h"
#include "TreeGroves.h"
#include "TownLabLineup.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "UObject/UObjectIterator.h"
#include "HAL/IConsoleManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Camera/PlayerCameraManager.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GrassField.h"
#include "WorldTerrain.h"
#include "WorldEdge.h"
#include "WarFortLadders.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "Hills.h"
#include "OakHillTown.h"
#include "OakHillLife.h"
#include "OakHill.h"
#include "TownLab.h"
#include "TownLabTown.h"
#include "TownLabDirector.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Meadow.h"
#include "MiningRock.h"
#include "Inventory.h"
#include "ChoppableTree.h"
#include "Forest.h"
#include "AutumnDecor.h"
#include "OpenWorldActor.h"
#include "PvpSigns.h"
#include "Fill.h"
#include "StoneCircle.h"
#include "QuestPeople.h"
#include "NpcLife.h"
#include "Paths.h"
#include "RockSnow.h"
#include "RoadCheck.h"
#include "Village.h"
#include "PigPen.h"
#include "Moon.h"
#include "DayNight.h"
#include "JeebTuning.h"
#include "NightSky.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "BatSwarm.h"
#include "Cottage.h"
#include "Pond.h"
#include "TreeFort.h"
#include "Castle.h"
#include "Horse.h"
#include "SmokeCloud.h"
#include "OakHill.h"
#include "Cat.h"
#include "Fireflies.h"
#include "Frogs.h"
#include "KnightHUD.h"
#include "Terrain.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "DynamicRHI.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/TextRenderComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Net/UnrealNetwork.h"
#include "ResourceNode.h"
#include "Store.h"
#include "Combat.h"
#include "Scarecrow.h"
#include "FoeKnight.h"
#include "OakForest.h"
#include "SteeleCreekTown.h"
#include "ForestRuins.h"
#include "Bridge.h"
#include "FoeCamps.h"
#include "Guards.h"
#include "Goblins.h"
#include "TrollGuards.h"
#include "TrollBoss.h"
#include "Deer.h"
#include "FoeData.h"
#include "Bushes.h"
#include "ForestFloor.h"
#include "Waterfalls.h"
#include "AmbientBirds.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "SteeleDeep.h"
#include "JeebGameInstance.h"
#if !UE_BUILD_SHIPPING
namespace JeebPlayTest { void Tick(UWorld* W, float Dt); }
#endif


// (agent worldload) the map whose plans the last BuildWorld worked out with nothing built on them since; empty once anything is built
static FString GPreparedFor;
static const FName WorldPieceTag(TEXT("JeebWorldPiece"));
static TAutoConsoleVariable<float> CVarLoadFrameMs(TEXT("jeeb.Load.FrameMs"), 33.f, TEXT("A player's machine builds its world a few steps a frame until this many ms of the frame are used (at least one step a frame; agent worldload 2026-12-11)"));

AKnightGameState::AKnightGameState()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AKnightGameState::BeginPlay()
{
	Super::BeginPlay();
	JeebPalette::ApplyToWorld(GetWorld());   // the world palette's colours and knobs into this world's MPC_JeebPalette (Content/Data/Palette.ini)
	BuildWorld();
}


void AKnightGameState::BuildWorld()
{
	// Nothing on a dedicated server is ever seen: skip the purely visual sky and creatures there
	const bool bServerOnly = IsNetMode(NM_DedicatedServer);
	bBuildStarted = true;
	BuildStartTime = FPlatformTime::Seconds();

	// Always full screen (in a standalone or packaged game; the editor's own Play-in-Editor window keeps its own size)
	if (!GIsEditor && !bServerOnly)
	{
		if (UGameUserSettings* GS = UGameUserSettings::GetGameUserSettings())
		{
			GS->SetFullscreenMode(EWindowMode::WindowedFullscreen);   // a borderless window over the whole screen
			GS->SetScreenResolution(GS->GetDesktopResolution());       // at the monitor's own native resolution
			GS->ApplySettings(false);
		}
	}

	JeebTownLab::SetActive(GetWorld()->GetMapName().Contains(TEXT("TownLab")));   // (the TownLab test map: the rebuilt Oak Hill beside the real one, TownLab.h; Field never)
	UWorld* World = GetWorld();
	// (2026-12-11, agent worldload) The plans below (heights, caves, roads, pads, smoothing) are pure data kept between worlds. A test client
	// with -JeebAutoLogin worked them out twice: behind the starting screen, then again on joining (about 3 s more). When the starting
	// screen worked them out and nothing was built on them since (GPreparedFor), the joined world reuses them as they are.
	const double PrepStart = FPlatformTime::Seconds();
	const FString PrepKey = World->GetMapName() + (JeebTownLab::Active() ? TEXT("+TownLab") : TEXT(""));
	const bool bPrepReused = GPreparedFor == PrepKey;
	if (!bPrepReused)
	{
		JeebTerrain::ExtraLadders().Reset();   // (MoveLab adds its own below; none in the real world)
		JeebSculpt::Reset();   // (2026-12-11, agent mountain3) the mountain's sculpt off too until JeebSculpt::Prepare below
		JeebSmooth::Reset();   // (2026-12-08, agent mouths) the ground's smoothing off too until JeebSmooth::Prepare below: on a player's second build Silver Point's pit search saw the first build's smoothing and found other pits (client 6749cfa4, server d3b170ee), so the whole mountain differed
		JeebTerrain::SetMouthPads({});   // (2026-12-08, agent mouths) the Deeps' mouth pads off while the plans below are worked out from the bare ground; JeebDeep::Prepare sets them again (a client builds the world twice: the second build saw the first one's pads and its ground differed from the server's)
		JeebOpen::SilverReset();   // (2026-12-09, agent terrain) Silver Point's wear and pit fill off too: a second build starts from the same bare ground
		JeebOutposts::Reset();   // (2026-12-09, agent outposts) the outposts' pads off too while the plans below are worked out from the bare ground; JeebOutposts::Prepare puts them back
		JeebHills::Prepare();    // the forested hills round Oak Hill (Hills.h): worked out once, here on the game thread before anything asks for a height; logs JEEBHILLS
		JeebOpen::Prepare();     // the open world outside those hills (OpenWorld.h): the tall northern range, rolling country, the roads between the towns; logs JEEBOPEN
		JeebCaves::Prepare(World);   // (2026-11-27: then Silver Point's mountain road and summit rolls, OpenWorld.h, before any ground is built)
		JeebOpen::NorthPrepare();   // (2026-11-29: the northern range's ridges, clear of the caves just placed; before any ground is built)
		JeebOpen::SilverPrepare();
		JeebDeep::Prepare(World);   // (the Deeps, the cave maze inside Silver Point's mountain, DeepCaves.h: from the finished height, before any ground is built)
		JeebCaves::PrepareBoss();   // (2026-12-05b: Trollmaw Cave's long winding passage, clear of the Deeps just placed; its mouth was placed with the other caves)
		JeebOpen::SilverLadderPrepare();   // (2026-11-29: the ladders up the mountain's cliff, clear of the Deeps' mouths; before the ground, whose stone is left smooth behind them)
		JeebRoad::Prepare();   // (2026-11-28: the roadside houses and their pads, RoadHouses.h; after the mountain, before any ground is built)
		JeebOutposts::Prepare();   // (2026-12-09: the towers and forts in the PvP lands and their pads, Outposts.h; clear of the roadside houses, before the ground's smoothing and any ground)
		JeebSmooth::Prepare();   // (2026-12-05: the ground's sharp creases relaxed, GroundSmooth.h; after everything placed from the height, before any ground is built)
		JeebSculpt::Prepare();   // (2026-12-11, agent mountain3) Silver Point's mountain as sculpted offline; last, over the finished ground
		JeebDelve::Prepare(World);   // (2026-12-11, agent delve: the Delve under Steele Creek, SteeleDeep.h: from the finished height, before any ground is built)
		GPreparedFor = PrepKey;
	}
	LoadPlansNote = FString::Printf(TEXT("%s in %.0f ms"), bPrepReused ? TEXT("reused") : TEXT("worked out"), (FPlatformTime::Seconds() - PrepStart) * 1000.0);
	UE_LOG(LogTemp, Log, TEXT("JEEBLOAD plans %s%s"), *LoadPlansNote, bPrepReused ? TEXT(" (from the starting screen, nothing built on them since)") : TEXT(""));
	// the caves in the mountains and the sea cliffs (Caves.h, 2026-11-26): placed from the finished height; before anything asks for the ground's 2 m patches
#if !UE_BUILD_SHIPPING
	JeebHills::LogStats();   // (about 30 ms of checks: slopes, heights, the finished ground's hash)
	JeebOpen::LogStats();
	// (2026-12-08, agent caves: a test client with -JeebAutoLogin built the whole world twice, first as the starting screen's backdrop, which
	// it leaves on its first frame, then again on joining. With the switch the backdrop keeps only the plans above, which the joined world
	// reuses; nothing is spawned. Real players still see the backdrop.)
	// (-JeebFullMenu keeps the backdrop, to test a real player's path: the auto-login then waits for the backdrop to be whole, agent worldload)
	if (UJeebGameInstance::InMenu(this) && FCString::Strifind(FCommandLine::Get(), TEXT("JeebAutoLogin=")) && !FParse::Param(FCommandLine::Get(), TEXT("JeebFullMenu")))
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBWORLD starting screen skipped by -JeebAutoLogin: its backdrop world is not built"));
		return;
	}
#endif

	// Cosy autumn evening: low golden sun, cool dusky shadows, soft haze
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		It->SetActorRotation(FRotator(-17.f, 215.f, 0.f)); // low in the sky
		Sun->SetLightColor(FLinearColor(1.0f, 0.62f, 0.34f));
		Sun->SetIntensity(3.5f);
		Sun->SpecularScale = 0.f; // no shiny sun glare on the grass
		Sun->MarkRenderStateDirty();
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		USkyLightComponent* Sky = It->GetLightComponent();
		Sky->SetLightColor(FLinearColor(0.66f, 0.66f, 0.86f));   // a little lighter and less blue, so shade is dim but not black
		Sky->SetIntensity(1.25f);
		Sky->RecaptureSky();
	}
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		UExponentialHeightFogComponent* Fog = It->GetComponent();
		Fog->SetFogInscatteringColor(FLinearColor(0.42f, 0.30f, 0.34f));
		Fog->SetFogDensity(0.026f);   // thick enough that the far hills and grass melt into haze
		Fog->SetStartDistance(600.f);
		FogActor = *It;
		Fog->FogCutoffDistance = 400000.f; // the faraway sky (about 5 km out) is not hidden by haze; the whole world is (since 2026-10-30)
	}

	// The MoveLab map (a copy of Field) is a small test area for working on moves: only a flat floor with a 1 m grid and two
	// training dummies, so Play starts in seconds. The knight is the same knight as in the game: nothing to carry over.
	if (World->GetMapName().Contains(TEXT("MoveLab")))
	{
		// (the sun and its light, as in the game, but three times as fast so the light can be judged quickly: owner, 2026-11-06)
		if (ADayNight* LabSun = World->SpawnActor<ADayNight>(FVector::ZeroVector, FRotator::ZeroRotator)) LabSun->ClockSpeed = 3.f;
		GPreparedFor.Empty();   // (things are built on the plans now: a later world works them out afresh)
		BuildMoveLab();
		JeebGrassLineup(World);   // (test only, -GrassLineup: the Fab grass packs' types in rows, Meadow.cpp)
		if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
		return;
	}

	// (2026-12-11, agent worldload) The rest of the world is a list of named steps, run in this order on every machine. A world server
	// (and a standalone test run) runs them all here at once, as before. A player's machine (online, or behind the starting screen)
	// runs them over its next frames instead (RunLoadSteps from Tick, a few steps per frame), behind a loading screen, so the
	// connection keeps talking to the server while the world is built (it once froze for 55-68 s in one frame, past the 60 s timeout).
	// The actors each step spawns are held still until the last step (PauseNewActors), so nothing ticks into a half-built world.
	GPreparedFor.Empty();   // (things are built on the plans from here on: a later world works them out afresh)
	LoadSteps.Reset();
	LoadNext = 0;
	auto Step = [this](const TCHAR* Name, TFunction<void()>&& Fn) { LoadSteps.Add({ Name, MoveTemp(Fn) }); };

	// The land (hills and grass)
	Step(TEXT("GrassField"), [World] { World->SpawnActor<AGrassField>(FVector::ZeroVector, FRotator::ZeroRotator); });
	Step(TEXT("Meadow"), [World] { World->SpawnActor<AMeadow>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the storybook-grass test plot
	Step(TEXT("WorldEdge"), [World] { World->SpawnActor<AWorldEdge>(FVector::ZeroVector, FRotator::ZeroRotator); });   // invisible pawn-only walls inside the map edge + server put-back for stray pawns (WorldEdge.h)
	// the whole world round it (WorldMap.h): mountains, rivers, coast, sea; in pieces (the 8 m land, each 2 m patch, then the arch, the
	// caves' shells and the water), the same pieces in the same order on every machine, so a player's machine never holds one long frame
	TSharedRef<TWeakObjectPtr<AWorldTerrain>> Terrain = MakeShared<TWeakObjectPtr<AWorldTerrain>>();
	Step(TEXT("WorldTerrain"), [World, Terrain]
	{
		AWorldTerrain* T = World->SpawnActorDeferred<AWorldTerrain>(AWorldTerrain::StaticClass(), FTransform::Identity);
		if (!T) return;
		T->bBuildInSteps = true;
		T->FinishSpawning(FTransform::Identity);
		*Terrain = T;
	});
	for (int32 i = 0; i < JeebTerrain::FinePatches().Num(); ++i)
		Step(TEXT("GroundPatch"), [Terrain, i] { if (AWorldTerrain* T = Terrain->Get()) T->BuildFinePatch(i); });
	Step(TEXT("GroundFinish"), [Terrain] { if (AWorldTerrain* T = Terrain->Get()) T->FinishSteps(); });
	Step(TEXT("Caves"), [World] { World->SpawnActor<ACaves>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the caves' crystals and lights, and this machine's camera inside one (Caves.h; the shells are the terrain's)
	Step(TEXT("SteeleDeep"), [World] { World->SpawnActor<ASteeleDeep>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the Delve under Steele Creek: its rock, mounds, torches, seams and miners (SteeleDeep.h)
#if !UE_BUILD_SHIPPING
	{   // (test pictures of the mining rocks: -MineLineup=X_Y, MiningRock.cpp)
		FString V; TArray<FString> P;
		if (FParse::Value(FCommandLine::Get(), TEXT("MineLineup="), V) && V.ParseIntoArray(P, TEXT("_")) >= 2)
		{
			const float Lx = FCString::Atof(*P[0]), Ly = FCString::Atof(*P[1]);
			Step(TEXT("MineLineup"), [World, Lx, Ly] { AMiningRock::SpawnLineup(World, Lx, Ly); });
		}
	}
#endif
	Step(TEXT("DeepCaves"), [World] { World->SpawnActor<ADeepCaves>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the Deeps' rock, torches, rooms and chests (DeepCaves.h)
	Step(TEXT("OakHillTown"), [World]
	{
		World->SpawnActor<AOakHillTown>(FVector::ZeroVector, FRotator::ZeroRotator);    // Oak Hill's plan checks (JEEBOAK), and the old town itself only with -OldOakHill or in TownLab (OakHill.h)
		if (JeebTownLab::RealTown())   // Oak Hill (2026-11-14): the rebuilt town at the real plaza (TownLab.h, TownLabTown.cpp)
			if (ATownLabTown* Town = World->SpawnActorDeferred<ATownLabTown>(ATownLabTown::StaticClass(), FTransform::Identity))
			{
				Town->bRealSite = true;
				Town->FinishSpawning(FTransform::Identity);
			}
	});
	Step(TEXT("OakHillLife"), [World]
	{
		if (JeebOakHill::Enabled()) World->SpawnActor<AOakHillLife>(FVector::ZeroVector, FRotator::ZeroRotator);   // chimney smoke, glow at the low sun, shop lamps (visual only; clients)
		if (JeebTownLab::Active())
		{
			World->SpawnActor<ATownLabTown>(FVector::ZeroVector, FRotator::ZeroRotator);   // (TownLab: the rebuilt Oak Hill 300 m east)
			World->SpawnActor<ATownLab>(FVector::ZeroVector, FRotator::ZeroRotator);       // (its switches and measuring tour)
		}
#if !UE_BUILD_SHIPPING
		else if (FCString::Strifind(FCommandLine::Get(), TEXT("LabTour")))
			World->SpawnActor<ATownLab>(FVector::ZeroVector, FRotator::ZeroRotator);   // (-LabTour in Field: the measuring tour of the real town, open land and the old village site)
#endif
	});

	// The cottage, with its door facing the starting point
	const FVector CottageSpot = JeebTerrain::CottagePos();
	Step(TEXT("Cottage"), [World, CottageSpot]
	{
		World->SpawnActor<ACottage>(
			FVector(CottageSpot.X, CottageSpot.Y, JeebTerrain::HeightAt(CottageSpot.X, CottageSpot.Y)),
			FRotator(0.f, (-CottageSpot).Rotation().Yaw, 0.f));
	});

	Step(TEXT("MiningRocks"), [World, CottageSpot]
	{
		// Every rock holds one kind of ore for good (2026-10-30, the tier redo). The mix is fixed and shuffled from a fixed seed,
		// so every machine builds the same world: lots of tin and iron, fewer silver and gold, and only a few gems.
		TArray<EItemType> OreMix;
		{
			auto Put = [&](EItemType T, int32 N) { for (int32 i = 0; i < N; ++i) OreMix.Add(T); };
			Put(EItemType::CopperOre, 12); Put(EItemType::TinOre, 12); Put(EItemType::Coal, 10); Put(EItemType::IronOre, 10);   // (copper and coal, 2026-11-27: bronze is copper + tin, steel iron + coal, silver silver + coal)
			Put(EItemType::SilverOre, 5); Put(EItemType::GoldOre, 3); Put(EItemType::Emerald, 2); Put(EItemType::Diamond, 1);
			FRandomStream Shuffle(777);
			for (int32 i = OreMix.Num() - 1; i > 0; --i) OreMix.Swap(i, Shuffle.RandRange(0, i));
			// the rare ones first: a few scatter spots get skipped (roads, fences), and those must never be the only gem rocks
			auto Rare = [](EItemType T) { return T == EItemType::SilverOre || T == EItemType::GoldOre || JeebItems::IsGem(T); };
			OreMix.StableSort([&](EItemType A, EItemType B) { return Rare(A) && !Rare(B); });
		}
		int32 NextOre = 0;
		auto SpawnRock = [&](float X, float Y, EItemType Ore)
		{
			// (its turn from its own spot, so every machine builds the same rock: the global random number differed per machine)
			const FTransform Xf(FRotator(0.f, FRandomStream(FMath::RoundToInt(X) * 7919 + FMath::RoundToInt(Y) * 104729).FRandRange(0.f, 360.f), 0.f), FVector(X, Y, JeebTerrain::HeightAt(X, Y) - 8.f));
			if (AMiningRock* Rock = World->SpawnActorDeferred<AMiningRock>(AMiningRock::StaticClass(), Xf))
			{
				Rock->SetOre(Ore);
				Rock->FinishSpawning(Xf);
			}
		};

		// A few tin and copper rocks near the starting point (what the starting kit's level needs)...
		SpawnRock(650.f, -100.f, EItemType::TinOre);
		SpawnRock(900.f, -300.f, EItemType::CopperOre);   // (a copper rock among them: bronze bars are copper + tin, 2026-11-27)
		SpawnRock(1150.f, 100.f, EItemType::TinOre);

		// ...and plenty more scattered around the hills
		FRandomStream Rand(4242);
		for (int32 i = 0; i < 50; ++i)   // (50 since 2026-11-27: two more ores share the spots)
		{
			const float Angle = Rand.FRandRange(0.f, 2.f * PI);
			const float Dist = FMath::Lerp(900.f, 8500.f, FMath::Sqrt(Rand.FRand()));
			const float X = FMath::Cos(Angle) * Dist;
			const float Y = FMath::Sin(Angle) * Dist;
			if (FVector2D::Distance(FVector2D(X, Y), FVector2D(CottageSpot.X, CottageSpot.Y)) < 800.f) continue;
			if (JeebTerrain::TreeBlocked(X, Y)) continue; // no rocks on roads, in the village or on hut plots
			if (JeebTerrain::PropBlocked(X, Y, 120.f)) continue; // nor against fences
			SpawnRock(X, Y, OreMix[NextOre++ % OreMix.Num()]);
		}

		// a rarer ore deep in some of the caves (Caves.h, 2026-11-26): on the chamber's floor, not the hill's height over it
		for (const JeebCaves::FCave& Cv : JeebCaves::All())
			if (Cv.Ore >= 0)
			{
				const FTransform Xf(FRotator(0.f, FRandomStream(FMath::RoundToInt(Cv.RockAt.X) * 7919 + FMath::RoundToInt(Cv.RockAt.Y) * 104729).FRandRange(0.f, 360.f), 0.f), Cv.RockAt);
				if (AMiningRock* Rock = World->SpawnActorDeferred<AMiningRock>(AMiningRock::StaticClass(), Xf)) { Rock->SetOre(EItemType(Cv.Ore)); Rock->FinishSpawning(Xf); TInlineComponentArray<UPrimitiveComponent*> Parts(Rock); for (UPrimitiveComponent* P : Parts) P->SetLightingChannels(true, true, false); }
			}
	});

	// Dirt roads and the walled village with its huts
	Step(TEXT("Paths"), [World] { World->SpawnActor<APaths>(FVector::ZeroVector, FRotator::ZeroRotator); });
	Step(TEXT("Village"), [World]
	{
		World->SpawnActor<AVillage>(FVector::ZeroVector, FRotator::ZeroRotator);
		World->SpawnActor<APigPen>(FVector::ZeroVector, FRotator::ZeroRotator);
	});
	Step(TEXT("Sky"), [World, bServerOnly]
	{
		World->SpawnActor<ADayNight>(FVector::ZeroVector, FRotator::ZeroRotator);   // the sun's daily round (drives the lights below)
		if (!bServerOnly) World->SpawnActor<AMoon>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (!bServerOnly) World->SpawnActor<ANightSky>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (!bServerOnly) World->SpawnActor<ABatSwarm>(FVector::ZeroVector, FRotator::ZeroRotator);
	});
	Step(TEXT("Fishing"), [World]
	{
		World->SpawnActor<AFishingPond>(FVector::ZeroVector, FRotator::ZeroRotator);
		AFishingSpot::SpawnRiverSpots(World);   // (2026-11-26: fishing in the rivers, Pond.cpp)
	});

	// The castle, with its moat, bridge and spire
	Step(TEXT("Castle"), [World] { if (ACastle* Keep = World->SpawnActor<ACastle>(FVector::ZeroVector, FRotator::ZeroRotator)) Keep->Build(); });

	// A fort up in the middle redwood of every grove
	Step(TEXT("Forts"), [World]
	{
		const TArray<JeebTerrain::FFort>& Forts = JeebTerrain::Forts();
		for (int32 i = 0; i < Forts.Num(); ++i)
			if (AFort* F = World->SpawnActor<AFort>(FVector::ZeroVector, FRotator::ZeroRotator)) F->Build(Forts[i]);
	});

	Step(TEXT("SmokeCloud"), [World]
	{
		const FVector2D HP(650.f, 420.f);
		// (the old test horse's spot)
		// A cloud of purple poison smoke a few metres from the horse, to see how a hazard looks and feels
		World->SpawnActor<ASmokeCloud>(FVector(HP.X + 380.f, HP.Y, JeebTerrain::HeightAt(HP.X + 380.f, HP.Y)), FRotator::ZeroRotator);
	});

	// The woods (thousands of trees, a redwood grove) plus a few trees close to the start
	Step(TEXT("Forest"), [World]
	{
		AForest* Forest = World->SpawnActor<AForest>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (Forest)
		{
			FRandomStream TreeRand(99);
			const FVector TreeSpots[] = { FVector(-500, -800, 0), FVector(400, 900, 0), FVector(1400, -600, 0) };
			for (const FVector& Spot : TreeSpots)
			{
				const float S = TreeRand.FRandRange(0.9f, 1.3f);
				Forest->AddTree(ETreeKind::Oak, FVector(Spot.X, Spot.Y, JeebTerrain::HeightAt(Spot.X, Spot.Y) - 20.f * S), S, TreeRand);
			}
		}
		JeebGroves::Build(World, Forest);   // GROVES (TEMPORARY test setting, 2026-11-15): sample tree groves east of Oak Hill; non-Shipping, `jeeb.Test.Groves 0` leaves them out (TreeGroves.h)
	});
	Step(TEXT("OakForest"), [World] { World->SpawnActor<AOakForest>(FVector::ZeroVector, FRotator::ZeroRotator); });   // Oak Hill's trees and the forest 500 m round it, with its roads, logs, stumps and boulders (OakForest.h; after AForest, which resets the canopy list; on every machine: the server builds the trunks' solids)
	Step(TEXT("Bridge"), [World] { if (JeebBridge::Enabled()) World->SpawnActor<ABridge>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the stone bridge over the river between the old village site and Oak Hill (Bridge.h; on every machine: the server builds its collision)
	Step(TEXT("ForestRuins"), [World] { World->SpawnActor<AForestRuins>(FVector::ZeroVector, FRotator::ZeroRotator); });   // about ten old stone ruins in that forest (ForestRuins.h; after AOakForest, whose solids they keep off; on every machine: the server builds their collision)
	Step(TEXT("SteeleCreek"), [World] { World->SpawnActor<ASteeleCreekTown>(FVector::ZeroVector, FRotator::ZeroRotator); });   // Steele Creek, the smithing town in the southwest forest: buildings, its ring of trees, the quarry's rocks and its people (SteeleCreek.h; before the fill, which keeps off its solids; on every machine)

	// Pumpkins, hay, scarecrows, lamps, a graveyard, floating candles and falling leaves
	Step(TEXT("AutumnDecor"), [World] { World->SpawnActor<AAutumnDecor>(FVector::ZeroVector, FRotator::ZeroRotator); });
	Step(TEXT("OpenWorld"), [World] { World->SpawnActor<AOpenWorld>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the placeholder houses of the towns still to be built (every machine: they are solid) and the snowfall (players only); OpenWorldActor.h
	Step(TEXT("PvpSigns"), [World] { World->SpawnActor<APvpSigns>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the warning signs along the PvP zones' edges (PvpSigns.h; players only)
	Step(TEXT("StoneCircles"), [World] { World->SpawnActor<AStoneCircles>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the standing-stone circles and their noon loot event (StoneCircle.h; on every machine: the server builds their solids and lays the loot)
	Step(TEXT("WorldFill"), [World] { World->SpawnActor<AWorldFill>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the filler props (Fill.h; after everything they keep clear of, on every machine: the server builds their solids)
	Step(TEXT("QuestPeople"), [World] { World->SpawnActor<AQuestPeople>(FVector::ZeroVector, FRotator::ZeroRotator); });   // Oak Hill's quest givers (QuestPeople.h; after the props, so they step around them the same way on every machine)
	Step(TEXT("TownLife"), [World] { World->SpawnActor<ATownLife>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the townsfolk's days: keepers at their counters, homes and errands, everyone on the clock (NpcLife.h; last of the towns, after the quest givers; on every machine)
	Step(TEXT("ServerFolk"), [World]
	{
		JeebGuards::SpawnAll(World);   // Oak Hill's town guards (Guards.h; the server only, replicated; after the town's people)
		JeebGoblins::SpawnBand(World);   // Steele Creek's goblin pickpockets (Goblins.h; the server only)
		ASteelePit::Spawn(World);   // Steele Creek's fighting ring, its queue and PvP matches (PitFight.h; the server spawns it, replicated; every machine builds the ring)
		ATrollBoss::Spawn(World);        // the cave troll in Trollmaw Cave near Oak Hill (TrollBoss.h; the server only)
		JeebTrollGuards::Spawn(World);   // Steele Creek's troll guards at its gates and on its lanes (TrollGuards.h; the server only)
	});
	Step(TEXT("FoeCamps"), [World] { World->SpawnActor<AFoeCamps>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the bandits' camps in the forest (FoeCamps.h, FoeCamps.csv / Foes.csv; after the forest and its ruins, which they keep off; on every machine: the server places the bandits)
	Step(TEXT("Outposts"), [World] { World->SpawnActor<AOutposts>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the towers and forts in the PvP lands (Outposts.h, Outposts.csv: every machine builds them, their doors and hoard chests; the server garrisons them)
	Step(TEXT("Stables"), [World]
	{
		for (const JeebHorse::FStableDef& D : JeebHorse::Stables())   // the stables and their wild horses (Horse.h, Stables.csv; after everything solid, which the yard keeps off; every machine builds the yard, the server keeps the horses)
			if (AStable* S = World->SpawnActorDeferred<AStable>(AStable::StaticClass(), FTransform::Identity)) { S->SetupStable(D); const FVector2D P = S->GetDef().Pos; S->FinishSpawning(FTransform(FRotator(0.f, S->GetDef().Yaw, 0.f), FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)))); }
#if !UE_BUILD_SHIPPING
		AHorse::BuildLab(World);   // (-HorseLab test pictures)
#endif
	});
	Step(TEXT("DeerHerds"), [World] { World->SpawnActor<ADeerHerds>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the stags' herds (Deer.h, Animals.csv / AnimalHerds.csv; after the camps and everything solid, which they keep off; the server places the animals, players' machines are sent them)
	Step(TEXT("Bushes"), [World] { World->SpawnActor<ABushes>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the wild bushes at forest edges and on banks (Bushes.h; visual only, after everything solid they keep off; clients)
	Step(TEXT("ForestFloor"), [World, bServerOnly]
	{
		if (!bServerOnly) World->SpawnActor<AForestFloor>(FVector::ZeroVector, FRotator::ZeroRotator);   // ferns in beds under the trees' canopies (ForestFloor.h; visual only, clients; after everything solid they keep off)
		if (!bServerOnly) World->SpawnActor<AFireflies>(FVector::ZeroVector, FRotator::ZeroRotator);   // swarms that drift in and out
		if (!bServerOnly) World->SpawnActor<AFrogs>(FVector::ZeroVector, FRotator::ZeroRotator);   // little green frogs on river banks and lily pads (Frogs.h; after the bushes, whose lily pads they sit on; clients)
	});
	Step(TEXT("Waterfalls"), [World] { World->SpawnActor<AWaterfalls>(FVector::ZeroVector, FRotator::ZeroRotator); });   // the waterfalls where a river runs in under high ground (Waterfalls.h; on every machine since 2026-12-08: the server builds the set piece's rock solid, players draw it too)
	Step(TEXT("Creatures"), [World, bServerOnly]
	{
		if (!bServerOnly) World->SpawnActor<AAmbientBirds>(FVector::ZeroVector, FRotator::ZeroRotator);   // small flocks of birds wheeling over the woods and meadows by day (AmbientBirds.h; visual only, clients)
		// (2026-12-09, owner: 30) the cats of the towns and caves (Cat.cpp; looks only, so not on a world server)
		if (!bServerOnly) ACat::SpawnAll(World);
	});

	Step(TEXT("Finish"), [this, World, bServerOnly]
	{
		// (2026-12-11) the rocks' snow follows the ground's at each rock (RockSnow.h): every boulder and stone now, and every 10 s any made since
		if (!bServerOnly)
		{
			JeebRockSnow::Apply(World, TEXT("built"), true);
			FTimerHandle RockSnowTimer;
			World->GetTimerManager().SetTimer(RockSnowTimer, FTimerDelegate::CreateWeakLambda(World, [World]() { JeebRockSnow::Apply(World, TEXT("later"), false); }), 10.f, true);
		}
		// (2026-12-11) -RoadCheck: side slopes, ground drawn over the road ribbons, grass on the roads (RoadCheck.h), after -RoadCheckDelay= s
		// (default 0 on a world server, 25 on a player's machine, so the meadow round him is built); -RoadCheckQuit quits afterwards
		if (FParse::Param(FCommandLine::Get(), TEXT("RoadCheck")))
		{
			float Delay = bServerOnly ? 0.1f : 25.f;
			FParse::Value(FCommandLine::Get(), TEXT("RoadCheckDelay="), Delay);
			FTimerHandle RoadCheckTimer;
			World->GetTimerManager().SetTimer(RoadCheckTimer, FTimerDelegate::CreateWeakLambda(World, [World]()
			{
				JeebRoadCheck::Run(World);
				JeebRockSnow::Apply(World, TEXT("check"), true);
				if (FParse::Param(FCommandLine::Get(), TEXT("RoadCheckQuit"))) FPlatformMisc::RequestExit(false);
			}), FMath::Max(0.1f, Delay), false);
		}
		SetupShotMode();
		// Game messages are drawn by the HUD; keep the engine's debug text off the screen
		if (GEngine) GEngine->bEnableOnScreenDebugMessages = false;
		// Online: the server's rock and tree counts may have arrived before the world was built
		if (!HasAuthority()) { OnRep_Nodes(); OnRep_Doors(); }
	});

	// A player's machine builds over its next frames (Tick); everything else builds now, all at once, as before
	bStagedLoad = (GetNetMode() == NM_Client || UJeebGameInstance::InMenu(this)) && !FParse::Param(FCommandLine::Get(), TEXT("JeebLoadAtOnce"));
	LoadStartTime = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Log, TEXT("JEEBLOAD %d steps queued, %s"), LoadSteps.Num(), bStagedLoad ? TEXT("built over the next frames behind the loading screen") : TEXT("built now in one go"));
	if (bStagedLoad)
	{
#if !UE_BUILD_SHIPPING
		int32 SplitAt = 0;   // (test, -JeebLoadSplitAt=N: the first N steps now, in this frame, as a world server does; the rest over frames)
		if (FParse::Value(FCommandLine::Get(), TEXT("JeebLoadSplitAt="), SplitAt) && SplitAt > 0) RunLoadSteps(TNumericLimits<double>::Max(), SplitAt);
#endif
		BeginStagedLoad();
	}
	else RunLoadSteps(TNumericLimits<double>::Max());
}

// ---------------------------------------------------------------------------------------------------
// (2026-12-11, agent worldload) The world built over several frames on a player's machine
// ---------------------------------------------------------------------------------------------------
bool AKnightGameState::WorldLoading(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return false;
	if (const AKnightGameState* GS = W->GetGameState<AKnightGameState>()) return GS->IsWorldLoading();
	return W->GetNetMode() == NM_Client;   // (online, before the server's GameState has arrived: nothing is built here yet)
}

bool AKnightGameState::IsWorldPiece(const AActor* A)
{
	return A && (A->HasAnyFlags(RF_WasLoaded) || A->Tags.Contains(WorldPieceTag));
}

void AKnightGameState::BeginStagedLoad()
{
	LoadBeginFrame = GFrameCounter;   // (the steps start on the next frame: this one already carried the plans)
	LoadLastTick = BuildStartTime;
	// nothing of the world is drawn until it is whole (the loading screen covers it, and drawing half a world only slows the build)
	if (UGameViewportClient* VP = GetWorld()->GetGameViewport()) VP->bDisableWorldRendering = true;
	HoldLocalKnights(true);
	HoldStillWhileLoading();
	// No physics frames run either until the world is whole: nothing falls through ground not built yet, and no time goes to it.
	bLoadPhysicsWas = GetWorld()->bShouldSimulatePhysics;
	GetWorld()->bShouldSimulatePhysics = false;
}

// Players' knights on this machine stand still while the ground under them is still being built: their movement does not run, so
// they neither fall through the missing ground nor send the server moves (the server keeps them where it put them).
void AKnightGameState::HoldLocalKnights(bool bHold)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ACharacter* Ch = PC && PC->IsLocalController() ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
		UCharacterMovementComponent* Cm = Ch ? Ch->GetCharacterMovement() : nullptr;
		if (!Cm) continue;
		if (bHold && Cm->IsComponentTickEnabled()) { Cm->SetComponentTickEnabled(false); HeldMovers.Add(Cm); }
	}
	if (!bHold)
	{
		for (const TWeakObjectPtr<UCharacterMovementComponent>& Cm : HeldMovers) if (Cm.IsValid()) Cm->SetComponentTickEnabled(true);
		HeldMovers.Reset();
	}
}

// (agent worldload) While a player's machine builds its world over frames, nothing in the world ticks: neither what the steps made nor
// what came meanwhile (players' knights, horses, birds the server sends). With the world built in one frame nothing had ticked before
// the last builder ran, and some builders read what ticking things leave behind (the first tries: the fill's and the townsfolk's
// hashes differed from the server's). Only this machine's own controller, camera and screen keep going. Each actor and part is put
// back to its own tick switch at the end (FinishStagedLoad).
void AKnightGameState::HoldStillWhileLoading()
{
	ULevel* Level = GetWorld() ? GetWorld()->PersistentLevel : nullptr;
	if (!Level) return;
	for (int32 i = 0; i < Level->Actors.Num(); ++i)
	{
		AActor* A = Level->Actors[i];
		if (!A || !IsValid(A) || A == this || LoadHeld.Contains(A) || A->IsA<APlayerController>() || A->IsA<APlayerCameraManager>() || A->IsA<AHUD>()) continue;
		LoadHeld.Add(A);
		LoadPaused.Add({ A, A->IsActorTickEnabled() });
		A->SetActorTickEnabled(false);
		for (UActorComponent* C : A->GetComponents())
			if (C && C->PrimaryComponentTick.bCanEverTick)
			{
				LoadPaused.Add({ C, C->IsComponentTickEnabled() });
				C->SetComponentTickEnabled(false);
			}
	}
}

void AKnightGameState::RunLoadSteps(double BudgetMs, int32 StopAt)
{
	UWorld* World = GetWorld();
	ULevel* Level = World->PersistentLevel;
	const double FrameStart = FPlatformTime::Seconds();
	while (LoadNext < LoadSteps.Num() && LoadNext < StopAt)
	{
#if !UE_BUILD_SHIPPING
		// (test, -JeebLoadDiag: what else is in the world before each step, by class, when it changes; R = sent by the server)
		static const bool bDiag = FParse::Param(FCommandLine::Get(), TEXT("JeebLoadDiag"));
		if (bDiag)
		{
			TMap<FString, int32> Cls;
			for (TActorIterator<AActor> It(World); It; ++It) if (!IsWorldPiece(*It)) ++Cls.FindOrAdd(It->GetClass()->GetName() + (It->GetIsReplicated() ? TEXT("(R)") : TEXT("")));
			Cls.KeySort([](const FString& A, const FString& B) { return A < B; });
			FString L; for (const TPair<FString, int32>& P : Cls) L += FString::Printf(TEXT(" %s:%d"), *P.Key, P.Value);
			static FString Last; if (L != Last) { Last = L; UE_LOG(LogTemp, Log, TEXT("JEEBLOADDIAG before %s:%s"), LoadSteps[LoadNext].Key, *L); }
		}
#endif
		const int32 ActorsBefore = Level ? Level->Actors.Num() : 0;
		const double T0 = FPlatformTime::Seconds();
#if WITH_EDITOR
		// From the fill on, the steps test buildings' collision. An editor run (the world servers, test clients) still prepares
		// meshes in the background for a few frames after they load, and a mesh not ready yet has no collision: the server, building
		// in one frame, saw almost none of the town's buildings while a client building over frames (or a packaged one, whose meshes
		// are always ready) saw them all, and their fills differed. Every mesh is finished first, so every machine sees the same.
		if (FCString::Strcmp(LoadSteps[LoadNext].Key, TEXT("WorldFill")) == 0) bFinishMeshes = true;
		if (bFinishMeshes && FStaticMeshCompilingManager::Get().GetNumRemainingMeshes() > 0)
		{
			const int32 N = FStaticMeshCompilingManager::Get().GetNumRemainingMeshes();
			const double C0 = FPlatformTime::Seconds();
			FStaticMeshCompilingManager::Get().FinishAllCompilation();
			UE_LOG(LogTemp, Log, TEXT("JEEBLOAD %d meshes still being prepared, finished before %s in %.0f ms"), N, LoadSteps[LoadNext].Key, (FPlatformTime::Seconds() - C0) * 1000.0);
		}
#endif
		// (everything the step spawns, however deep, is tagged a piece of the world: IsWorldPiece)
		const FDelegateHandle Tagger = World->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateLambda([](AActor* A) { if (A) A->Tags.AddUnique(WorldPieceTag); }));
		LoadSteps[LoadNext].Value();
		World->RemoveOnActorPreSpawnInitialization(Tagger);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		LoadStepsMs += Ms;
		if (Ms > LoadLongestMs) { LoadLongestMs = Ms; LoadLongestStep = LoadSteps[LoadNext].Key; }
		UE_LOG(LogTemp, Log, TEXT("JEEBLOAD step %2d %-13s %8.1f ms (frame %llu)"), LoadNext, LoadSteps[LoadNext].Key, Ms, (unsigned long long)GFrameCounter);
		// what the step spawned is held still until the whole world is built (HoldStillWhileLoading), as before, when everything was
		// built in one frame and ticked after
		if (bStagedLoad) HoldStillWhileLoading();
		++LoadNext;
		if ((FPlatformTime::Seconds() - FrameStart) * 1000.0 >= BudgetMs) break;
	}
	if (LoadNext < LoadSteps.Num()) return;
	if (bStagedLoad) FinishStagedLoad();
	else
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBLOAD done at once: %d steps in %.1f s (plans %s), longest step %s %.0f ms"), LoadSteps.Num(), LoadStepsMs / 1000.0, *LoadPlansNote, LoadLongestStep, LoadLongestMs);
		LoadSteps.Empty();
		LoadNext = 0;
	}
}

void AKnightGameState::FinishStagedLoad()
{
	for (const TPair<TWeakObjectPtr<UObject>, bool>& P : LoadPaused)
	{
		if (AActor* A = Cast<AActor>(P.Key.Get())) A->SetActorTickEnabled(P.Value);
		else if (UActorComponent* C = Cast<UActorComponent>(P.Key.Get())) C->SetComponentTickEnabled(P.Value);
	}
	LoadLongestFrameMs = FMath::Max(LoadLongestFrameMs, (FPlatformTime::Seconds() - LoadLastTick) * 1000.0);   // (this last frame so far)
	const int32 Held = LoadPaused.Num();
	{
		// (what came here meanwhile that is not part of the world but stands in it: the builders that look round the world leave it out)
		FString Foreign; int32 NF = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->GetIsReplicated() || IsWorldPiece(*It)) continue;
			TInlineComponentArray<UPrimitiveComponent*> Ps(*It);
			bool bSolid = false;
			for (const UPrimitiveComponent* P : Ps) if (P->IsCollisionEnabled() && P->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block) bSolid = true;
			if (!bSolid) continue;
			if (NF++ < 8) Foreign += FString::Printf(TEXT(" %s@%.0f,%.0f,%.0f"), *It->GetClass()->GetName(), It->GetActorLocation().X, It->GetActorLocation().Y, It->GetActorLocation().Z);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLOAD not of the world but solid here: %d%s"), NF, *Foreign);
	}
	LoadPaused.Reset();
	LoadHeld.Reset();
	HoldLocalKnights(false);
	if (UGameViewportClient* VP = GetWorld()->GetGameViewport()) VP->bDisableWorldRendering = false;
	GetWorld()->bShouldSimulatePhysics = bLoadPhysicsWas;
	UE_LOG(LogTemp, Log, TEXT("JEEBLOAD done: %d steps over %d frames, %.1f s from the start of the build to the first whole frame (steps %.1f s), longest step %s %.0f ms, longest frame %.0f ms (plans %s); %d actors and parts held still meanwhile"),
		LoadSteps.Num(), LoadFrames, FPlatformTime::Seconds() - BuildStartTime, LoadStepsMs / 1000.0, LoadLongestStep, LoadLongestMs, LoadLongestFrameMs, *LoadPlansNote, Held);
	LoadSteps.Empty();   // (the steps' captured state goes; IsWorldLoading is false from here on)
	LoadNext = 0;
}

// Test-only foliage mask for frame-cost runs (-ShotEyes' 7th field; foliage 2026-11-14): 1 hides the near trees (trunks, branches, leaves,
// needles), 2 the far stand-ins, 4 takes every tree's shadow away, 8 hides all the grass (meadow and the original square). 0 restores.
static void JeebFoliageMask(UWorld* W, int32 Mask)
{
	static TMap<TWeakObjectPtr<UPrimitiveComponent>, TPair<bool, bool>> Orig;   // (visible, casts shadow) as built
	for (TActorIterator<AForest> It(W); It; ++It)
	{
		TArray<UInstancedStaticMeshComponent*> Comps; It->GetComponents(Comps);
		for (UInstancedStaticMeshComponent* C : Comps)
		{
			if (!Orig.Contains(C)) Orig.Add(C, TPair<bool, bool>(C->IsVisible(), bool(C->CastShadow)));
			const TPair<bool, bool> O = Orig[C];
			const bool bFar = C->GetName().StartsWith(TEXT("Far"));
			C->SetVisibility(O.Key && !(Mask & (bFar ? 2 : 1)));
			C->SetCastShadow(O.Value && !(Mask & 4));
		}
	}
	for (TActorIterator<AMeadow> It(W); It; ++It) It->SetActorHiddenInGame((Mask & 8) != 0);
	for (TActorIterator<AGrassField> It(W); It; ++It) It->SetActorHiddenInGame((Mask & 8) != 0);
	// (32, read by the -ShotEyes code: the sun creeps on every frame, as in play)
	// 512: no cached sun shadows at all (r.Shadow.CSMCaching 0), to see what the cache saves
	if (IConsoleVariable* Cache = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.CSMCaching")))
		Cache->Set((Mask & 512) ? 0 : 1, ECVF_SetByConsole);
}

// (JEEBCENSUS, test only: the shown primitives within 300 m of a spot, by the class of what owns them, with how many cast shadows and
// how many instances: where a spot's draws come from)
static void JeebCensus(UWorld* W, const FVector& At)
{
	struct FRow { int32 N = 0, Shadow = 0; double Instances = 0; };
	TMap<FString, FRow> Rows;
	int32 Total = 0;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		UPrimitiveComponent* C = *It;
		if (C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || !C->SceneProxy) continue;
		const AActor* O = C->GetOwner();
		if (O && O->IsHidden()) continue;
		if (FVector::Dist(C->Bounds.Origin, At) - C->Bounds.SphereRadius > 30000.f) continue;
		FRow& R = Rows.FindOrAdd(FString::Printf(TEXT("%s/%s"), O ? *O->GetClass()->GetName() : TEXT("-"), *C->GetClass()->GetName()));
		++R.N; ++Total;
		if (C->CastShadow) ++R.Shadow;
		if (const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C)) R.Instances += I->GetInstanceCount();
	}
	Rows.ValueSort([](const FRow& A, const FRow& B) { return A.N > B.N; });
	FString Line;
	int32 k = 0;
	for (const TPair<FString, FRow>& P : Rows) { if (k++ >= 16) break; Line += FString::Printf(TEXT(" | %s %d (shadow %d, inst %.0f)"), *P.Key, P.Value.N, P.Value.Shadow, P.Value.Instances); }
	UE_LOG(LogTemp, Display, TEXT("JEEBCENSUS %d primitives within 300 m%s"), Total, *Line);
}

// Test screenshot mode: -JeebShot -ShotName=x -ShotPhase=0.2 -ShotPos=X,Y -ShotYaw=deg -ShotPitch=deg (-ShotMove=jab ...)
void AKnightGameState::SetupShotMode()
{
	// Where players appear is chosen by the game mode (AKnightGameMode::SpawnDefaultPawnFor); this only moves the camera's
	// knight for a test screenshot
	FVector2D Start(0.f, 0.f);
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Param(Cmd, TEXT("JeebShot"))) return;
	bShotMode = true;
	float Ph = -1.f, Yaw = 0.f, Pitch = -10.f;
	FParse::Value(Cmd, TEXT("ShotPhase="), Ph);
	FParse::Value(Cmd, TEXT("ShotYaw="), Yaw);
	FParse::Value(Cmd, TEXT("ShotPitch="), Pitch);
	FParse::Value(Cmd, TEXT("ShotName="), ShotName);
	FParse::Value(Cmd, TEXT("ShotMove="), ShotMove);
	FParse::Value(Cmd, TEXT("ShotFacing="), ShotFacing);
	FString PosS;
	if (FParse::Value(Cmd, TEXT("ShotPos="), PosS))
	{
		FString A, B;
		if (PosS.Split(TEXT(","), &A, &B)) Start = FVector2D(FCString::Atof(*A), FCString::Atof(*B));
	}
	ADayNight::FixedPhase = Ph;
	ShotRot = FRotator(Pitch, Yaw, 0.f);
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Player->SetActorLocation(FVector(Start.X, Start.Y, JeebTerrain::HeightAt(Start.X, Start.Y) + 130.f));
	}
}

// The MoveLab test area: a flat 40 x 40 m floor at the height of the game's starting point, with a darker line every metre
// and a bright one every 5 m (to judge steps and reach), a still sparring knight 3 m ahead and straw dummies 3 m to each side
void AKnightGameState::BuildMoveLab()
{
	UWorld* World = GetWorld();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const float Z = JeebTerrain::HeightAt(0.f, 0.f);
	AActor* Floor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector(0.f, 0.f, Z), FRotator::ZeroRotator);
	if (!Floor || !Cube) return;
	USceneComponent* Root = NewObject<USceneComponent>(Floor);
	Floor->SetRootComponent(Root);
	Root->RegisterComponent();
	auto Box = [&](const FVector& Centre, const FVector& Size, const FLinearColor& Col, bool bCollide)
	{
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(Floor);
		M->SetStaticMesh(Cube);
		M->SetupAttachment(Root);
		M->SetRelativeLocation(Centre);
		M->SetRelativeScale3D(Size / 100.f);   // (the basic cube is 1 m)
		M->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		M->SetCollisionResponseToAllChannels(ECR_Block);
		M->SetCastShadow(bCollide);
		M->RegisterComponent();
		if (Base)
			if (UMaterialInstanceDynamic* Mi = M->CreateDynamicMaterialInstance(0, Base)) Mi->SetVectorParameterValue(TEXT("Color"), Col);
	};
	Box(FVector(0.f, 0.f, -50.f), FVector(4000.f, 4000.f, 100.f), FLinearColor(0.32f, 0.34f, 0.30f), true);   // the floor (top at Z)
	for (int32 i = -20; i <= 20; ++i)
	{
		const bool bFive = (i % 5) == 0;
		const FLinearColor C = bFive ? FLinearColor(0.75f, 0.72f, 0.55f) : FLinearColor(0.18f, 0.19f, 0.17f);
		const float W = bFive ? 4.f : 2.f;
		Box(FVector(i * 100.f, 0.f, 0.3f), FVector(W, 4000.f, 0.6f), C, false);
		Box(FVector(0.f, i * 100.f, 0.3f), FVector(4000.f, W, 0.6f), C, false);
	}
	// A still sparring knight straight ahead of where you start (the pen knight's body, standing still: for hit boxes and hurt
	// boxes, HitBoxes.h), a second one 3.5 m to the right of him (as you look from the start) holding his shield up (the shield's
	// wedge, and its guard), both facing where you start, and a straw dummy to either side of the start
	if (World->GetNetMode() != NM_Client)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		float Ahead = 300.f;
		FParse::Value(FCommandLine::Get(), TEXT("LabKnight="), Ahead);   // (test pictures: -LabKnight=150 stands him within reach)
		const bool bGuardFirst = FParse::Param(FCommandLine::Get(), TEXT("LabGuardFirst"));   // (test pictures: the guarding one straight ahead)
		float KnightYaw = 180.f;
		FParse::Value(FCommandLine::Get(), TEXT("LabKnightYaw="), KnightYaw);   // (test pictures: 0 turns their backs to you)
		for (int32 g = 0; g < 2; ++g)
		{
			const float Y = ((g == 1) != bGuardFirst) ? 350.f : 0.f;
			const FTransform Xf(FRotator(0.f, KnightYaw, 0.f), FVector(Ahead, Y, Z + 97.f));
			if (AFoeKnight* K = World->SpawnActorDeferred<AFoeKnight>(AFoeKnight::StaticClass(), Xf))
			{
				K->bStill = true;
				K->bStillGuard = (g == 1);
				K->StillZ = Z + 97.f;   // (the flat test floor: the open world's ground under him is higher or lower)
				K->Setup(FVector2D(Ahead, Y), FVector2D(100.f, 100.f));
				K->FinishSpawning(Xf);
			}
		}
	}
	for (const FVector2D& P : { FVector2D(0.f, -300.f), FVector2D(0.f, 300.f) })
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("LabNoDummies"))) break;   // (test pictures: a clear run to either side)
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Xf(FRotator(0.f, (FVector(-P.X, -P.Y, 0.f)).Rotation().Yaw, 0.f), FVector(P.X, P.Y, Z));
		if (AScarecrow* D = World->SpawnActorDeferred<AScarecrow>(AScarecrow::StaticClass(), Xf))
		{
			D->bDummy = true;
			D->FinishSpawning(Xf);
		}
	}
	// A tree and a rock to work on, ahead of the start to either side (every machine builds its own, as in the real world)
	{
		FActorSpawnParameters SP;
		SP.bDeferConstruction = true;
		if (AForest* LabWoods = World->SpawnActor<AForest>(AForest::StaticClass(), FTransform::Identity, SP))
		{
			LabWoods->bNoWoods = true;
			LabWoods->FinishSpawning(FTransform::Identity);
			FRandomStream TreeRand(99);
			LabWoods->AddTree(ETreeKind::Oak, FVector(150.f, -800.f, Z - 20.f), 1.f, TreeRand);
		}
		const FTransform RockAt(FRotator(0.f, 40.f, 0.f), FVector(150.f, 800.f, Z - 8.f));
		if (AMiningRock* Rock = World->SpawnActorDeferred<AMiningRock>(AMiningRock::StaticClass(), RockAt))
		{
			Rock->SetOre(EItemType::TinOre);
			Rock->FinishSpawning(RockAt);
		}
	}
	// A ladder up a tower, and a pond to fish in (owner, 2026-11-06, for testing climbing and fishing). Both sit east of the gear
	// wall's far board, out past its ends (north +Y for the tower, south -Y for the pond), well clear of the X = 0 line the films run along.
	// They use the real mechanics: the climb code looks the ladder up in JeebTerrain::ExtraLadders (exact heights, since this floor is
	// not the open world's ground) and the pond is made of real AFishingSpot nodes, like the village pond.
	{
		const float TX = 1000.f, TY = 1650.f, TowerH = 360.f;   // the tower: 3 x 3 m, its deck TowerH up
		Box(FVector(TX, TY, TowerH * 0.5f), FVector(300.f, 300.f, TowerH), FLinearColor(0.45f, 0.42f, 0.38f), true);
		Box(FVector(TX, TY, TowerH + 4.f), FVector(316.f, 316.f, 8.f), FLinearColor(0.36f, 0.22f, 0.10f), true);   // a wooden deck cap
		const float LX = TX - 150.f - 5.f;   // the ladder stands against the tower's -X face (facing the start side), Out = -X
		for (int32 sd = -1; sd <= 1; sd += 2) Box(FVector(LX, TY + sd * 28.f, (TowerH + 30.f) * 0.5f), FVector(6.f, 6.f, TowerH + 30.f), FLinearColor(0.30f, 0.18f, 0.08f), false);
		for (float Rz = 30.f; Rz < TowerH + 10.f; Rz += 38.f) Box(FVector(LX, TY, Rz), FVector(6.f, 56.f, 5.f), FLinearColor(0.30f, 0.18f, 0.08f), false);
		JeebTerrain::FLadder L;
		L.Pos = FVector2D(LX, TY);
		L.Out = FVector2D(-1.f, 0.f);
		L.Top = Z + TowerH + 8.f;   // (the cap's top)
		L.Bottom = Z;
		L.bAbsolute = true;
		JeebTerrain::ExtraLadders().Add(L);

		// The pond: a stone rim and a disc of water on the floor (nothing to bump into), with fishing spots on it
		UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		const float PX = 1000.f, PY = -1600.f, PondR = 330.f;
		auto Disc = [&](float Radius, float Thick, float Zc, const FLinearColor& Col) -> UStaticMeshComponent*
		{
			if (!Cyl) return nullptr;
			UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(Floor);
			M->SetStaticMesh(Cyl);
			M->SetupAttachment(Root);
			M->SetRelativeLocation(FVector(PX, PY, Zc));
			M->SetRelativeScale3D(FVector(2.f * Radius / 100.f, 2.f * Radius / 100.f, Thick / 100.f));
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCastShadow(false);
			M->RegisterComponent();
			if (Base)
				if (UMaterialInstanceDynamic* Mi = M->CreateDynamicMaterialInstance(0, Base)) Mi->SetVectorParameterValue(TEXT("Color"), Col);
			return M;
		};
		Disc(PondR + 30.f, 2.f, 1.f, FLinearColor(0.40f, 0.38f, 0.34f));
		// (2026-11-13) the water is see-through now (WaterLook.h) and only a few centimetres deep here, so a dark pond bed under it
		Disc(PondR - 4.f, 1.f, 2.4f, FLinearColor(0.025f, 0.06f, 0.065f));
		if (UStaticMeshComponent* W = Disc(PondR, 3.f, 3.f, FLinearColor(0.06f, 0.24f, 0.36f))) JeebWaterLook::Apply(W, 0, FLinearColor(0.06f, 0.24f, 0.36f));
		FActorSpawnParameters FP;
		FP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 k = 0; k < 4; ++k)
		{
			const float A = FMath::DegreesToRadians(45.f + 90.f * k);
			World->SpawnActor<AFishingSpot>(FVector(PX + 200.f * FMath::Cos(A), PY + 200.f * FMath::Sin(A), Z + 5.f), FRotator::ZeroRotator, FP);
		}
		World->SpawnActor<AFishingSpot>(FVector(PX, PY, Z + 5.f), FRotator::ZeroRotator, FP);
	}
	// Climbing and the mantle (2026-11-12, KnightMovement.h): a rock to climb, east of the start between the pond and the knights, and two fences
	// and a stone block to mantle, south of the tower. The rock: a flat top 2.5 x 2.5 m, 5 m up; its west face (toward the start) sheer,
	// the south one 70 degrees, the north one 55, the east one 40 (a slope he can walk back down). Tagged JeebClimb; the fences and block JeebMantle.
	{
		const float RH = 500.f;
		const FVector T0(1150.f, -900.f, RH), T1(1400.f, -900.f, RH), T2(1400.f, -650.f, RH), T3(1150.f, -650.f, RH);
		const FVector B0(1150.f, -1082.f, 0.f), B1(1996.f, -1082.f, 0.f), B2(1996.f, -300.f, 0.f), B3(1150.f, -300.f, 0.f);
		const FVector Mid(1450.f, -700.f, 150.f);
		UProceduralMeshComponent* Rock = NewObject<UProceduralMeshComponent>(Floor);
		Rock->SetupAttachment(Root);
		Rock->bUseComplexAsSimpleCollision = true;
		Rock->RegisterComponent();
		const TArray<TArray<FVector>> Faces = { { T0, T1, T2, T3 }, { B0, T0, T3, B3 }, { B0, B1, T1, T0 }, { B1, B2, T2, T1 }, { B2, B3, T3, T2 } };
		for (int32 f = 0; f < Faces.Num(); ++f)
		{
			const TArray<FVector>& Q = Faces[f];
			const FVector C = (Q[0] + Q[1] + Q[2] + Q[3]) * 0.25f;
			FVector Nf = FVector::CrossProduct(Q[1] - Q[0], Q[2] - Q[0]).GetSafeNormal();
			if (FVector::DotProduct(Nf, C - Mid) < 0.f) Nf = -Nf;   // (outward)
			TArray<int32> Tri = { 0, 1, 2, 0, 2, 3 };
			// (front faces as Unreal counts them: the cross product points into the rock, as in WorldTerrain)
			if (FVector::DotProduct(FVector::CrossProduct(Q[1] - Q[0], Q[2] - Q[0]), Nf) > 0.f) { Swap(Tri[1], Tri[2]); Swap(Tri[4], Tri[5]); }
			TArray<FVector> Nm = { Nf, Nf, Nf, Nf };
			TArray<FVector2D> UV = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
			Rock->CreateMeshSection_LinearColor(f, Q, Tri, Nm, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), true);
			if (Base)
				if (UMaterialInstanceDynamic* Mi = Rock->CreateDynamicMaterialInstance(f, Base))
					Mi->SetVectorParameterValue(TEXT("Color"), f == 0 ? FLinearColor(0.30f, 0.40f, 0.22f) : FLinearColor(0.44f, 0.41f, 0.37f));
		}
		Rock->SetCollisionProfileName(TEXT("BlockAll"));
		Rock->ComponentTags.Add(FName(TEXT("JeebClimb")));

		// The fences: posts and two rails, with one thin solid board standing in for them (the mantle reads it), 1 m and 1.35 m tall
		auto Solid = [&](const FVector& Centre, const FVector& Size, bool bVisible, const FLinearColor& Col) -> UStaticMeshComponent*
		{
			UStaticMeshComponent* Mc = NewObject<UStaticMeshComponent>(Floor);
			Mc->SetStaticMesh(Cube);
			Mc->SetupAttachment(Root);
			Mc->SetRelativeLocation(Centre);
			Mc->SetRelativeScale3D(Size / 100.f);
			Mc->SetCollisionEnabled(bVisible ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
			Mc->SetCollisionResponseToAllChannels(ECR_Block);
			Mc->SetCastShadow(bVisible);
			Mc->SetVisibility(bVisible);
			Mc->RegisterComponent();
			if (bVisible && Base)
				if (UMaterialInstanceDynamic* Mi = Mc->CreateDynamicMaterialInstance(0, Base)) Mi->SetVectorParameterValue(TEXT("Color"), Col);
			return Mc;
		};
		const FLinearColor Wood(0.36f, 0.22f, 0.11f);
		for (const FVector& F : { FVector(300.f, 600.f, 100.f), FVector(620.f, 900.f, 135.f) })   // (from Y, to Y, height)
		{
			const float FX = 1000.f, Len = F.Y - F.X, H = F.Z;
			for (float Py = F.X; Py <= F.Y + 1.f; Py += Len / FMath::Max(1.f, FMath::RoundToFloat(Len / 150.f)))
				Solid(FVector(FX, Py, H * 0.5f), FVector(10.f, 10.f, H), true, Wood);
			for (const float Rz : { 0.42f, 0.88f })
				Solid(FVector(FX, (F.X + F.Y) * 0.5f, H * Rz), FVector(5.f, Len, 11.f), true, Wood);
			UStaticMeshComponent* Board = Solid(FVector(FX, (F.X + F.Y) * 0.5f, H * 0.5f), FVector(8.f, Len, H), false, Wood);
			Board->ComponentTags.Add(FName(TEXT("JeebMantle")));
		}
		// A stone block 1.2 m tall to mantle onto
		UStaticMeshComponent* Block = Solid(FVector(1000.f, 1150.f, 60.f), FVector(200.f, 200.f, 120.f), true, FLinearColor(0.50f, 0.48f, 0.44f));
		Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Block->ComponentTags.Add(FName(TEXT("JeebMantle")));
		// A low stone post 75 cm tall and 60 cm across, between the block and the tower, to vault (2026-11-18 night: like the bridge's parapet ends, the owner's low mantle)
		UStaticMeshComponent* Post = Solid(FVector(1000.f, 1380.f, 37.5f), FVector(60.f, 60.f, 75.f), true, FLinearColor(0.55f, 0.53f, 0.50f));
		Post->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Post->ComponentTags.Add(FName(TEXT("JeebMantle")));
	}
	// Oak Hill's test house in three versions, side by side on a patch of grass past the floor's +Y edge (to the right of the start, clear of the gear wall's
	// boards), doors toward the floor (owner, 2026-11-06: to compare them in the game; Tools\BuildBuildings.ps1). The models are 12 m long and drawn 1.2 times
	// that (14.4 m), so the door clears the knight (owner: at 12 m it looked short for him); a box stands in for the walls and a sign says which is which.
	{
		const float HouseScale = 1.2f;
		Box(FVector(0.f, 2900.f, -50.f), FVector(5000.f, 1800.f, 100.f), FLinearColor(0.20f, 0.30f, 0.14f), true);
		struct FHouse { const TCHAR* Name; const TCHAR* Sign; float X; };
		const FHouse Houses[] = {
			{ TEXT("OakHillHouse_Standard"), TEXT("STANDARD: 14,000 triangles"), -1700.f },
			{ TEXT("OakHillHouse_300k"), TEXT("REDUCED: 300,000, Nanite"), 0.f },
			{ TEXT("OakHillHouse_Detailed"), TEXT("DETAILED: 2.4 million, Nanite"), 1700.f },
		};
		for (const FHouse& H : Houses)
		{
			UStaticMesh* HouseMesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Buildings/SM_%s.SM_%s"), H.Name, H.Name));
			if (!HouseMesh) continue;
			UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(Floor);
			M->SetStaticMesh(HouseMesh);
			M->SetupAttachment(Root);
			M->SetRelativeLocation(FVector(H.X, 2700.f, 0.f));
			M->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));   // (the model's door side, its +Y, toward the floor)
			M->SetRelativeScale3D(FVector(HouseScale));          // (the wall box below follows)
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->RegisterComponent();
			UBoxComponent* Walls = NewObject<UBoxComponent>(Floor);
			Walls->SetupAttachment(M);
			Walls->SetRelativeLocation(FVector(-17.f, -53.f, 200.f));
			Walls->SetBoxExtent(FVector(580.f, 346.f, 200.f));
			Walls->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Walls->SetCollisionResponseToAllChannels(ECR_Block);
			Walls->RegisterComponent();
			UTextRenderComponent* Sign = NewObject<UTextRenderComponent>(Floor);
			Sign->SetupAttachment(Root);
			Sign->SetRelativeLocation(FVector(H.X, 2130.f, 1100.f));
			Sign->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
			Sign->SetHorizontalAlignment(EHTA_Center);
			Sign->SetWorldSize(70.f);
			Sign->SetTextRenderColor(FColor::White);
			Sign->SetText(FText::FromString(H.Sign));
			Sign->SetCastShadow(false);
			Sign->RegisterComponent();
		}
	}
	// Oak Hill's filler props in labelled rows on a grass yard past the floor's -Y edge, for the owner to look at (2026-11-13; FillerLineup.cpp, /Game/Filler)
	JeebFiller::BuildYard(World, Floor, Root, Z);
	// TownLab's two rebuilt buildings beside the originals (2026-11-14, test switch -TownLabBuildings; TownLabLineup.h)
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("TownLabBuildings"))) JeebTownLab::BuildLineup(World, Floor, Root, Z);
#endif
	// Imported meshes in a row past the floor's +X edge, for test pictures (-LabMeshes=/Game/a+/Game/b+...; static or skeletal; foliage 2026-11-15)
	{
		FString List;
		TArray<FString> Paths;
		if (FParse::Value(FCommandLine::Get(), TEXT("LabMeshes="), List, false) && List.ParseIntoArray(Paths, TEXT("+")) > 0)
		{
			float Gap = 1400.f, AtX = 3200.f;
			FParse::Value(FCommandLine::Get(), TEXT("LabMeshGap="), Gap);
			FParse::Value(FCommandLine::Get(), TEXT("LabMeshX="), AtX);
			for (int32 i = 0; i < Paths.Num(); ++i)
			{
				const FVector At(AtX, (i - (Paths.Num() - 1) * 0.5f) * Gap, -1.f);
				UObject* Asset = LoadObject<UObject>(nullptr, *Paths[i]);
				if (USkeletalMesh* Sk = Cast<USkeletalMesh>(Asset))
				{
					USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(Floor);
					C->SetSkeletalMeshAsset(Sk);
					C->SetupAttachment(Root);
					C->SetRelativeLocation(At);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->RegisterComponent();
				}
				else if (UStaticMesh* St = Cast<UStaticMesh>(Asset))
				{
					UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Floor);
					C->SetStaticMesh(St);
					C->SetupAttachment(Root);
					C->SetRelativeLocation(At);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->RegisterComponent();
				}
				UE_LOG(LogTemp, Display, TEXT("JEEBLABMESH %s %s at %s"), *Paths[i], Asset ? *Asset->GetClass()->GetName() : TEXT("MISSING"), *At.ToString());
			}
		}
	}
	// The gear wall behind the start (every machine builds its own; pegs go by number): every armour piece, shield and weapon, potion, ring, amulet and gatherable
	World->SpawnActor<AGearWall>(AGearWall::StaticClass(), FVector(-700.f, 0.f, Z), FRotator::ZeroRotator);
	SetupShotMode();
}

void AKnightGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AKnightGameState, NodeCharges);
	DOREPLIFETIME(AKnightGameState, Doors);
	DOREPLIFETIME(AKnightGameState, StoreHour);
	DOREPLIFETIME(AKnightGameState, StoreLeft);
	DOREPLIFETIME(AKnightGameState, StoneTestNoon);
	DOREPLIFETIME(AKnightGameState, StoneTestCircle);
}

void AKnightGameState::SetNodeCharges(const FVector& Loc, int32 Charges, int32 Max)
{
	if (!HasAuthority() || GetNetMode() == NM_Standalone) return;
	const FVector Q(FMath::RoundToFloat(Loc.X), FMath::RoundToFloat(Loc.Y), FMath::RoundToFloat(Loc.Z));
	const int32 Found = NodeCharges.IndexOfByPredicate([&](const FNodeCharge& N) { return FVector::DistSquared(N.Loc, Q) < 4.f; });
	if (Charges >= Max) { if (Found != INDEX_NONE) NodeCharges.RemoveAtSwap(Found); return; }
	if (Found != INDEX_NONE) NodeCharges[Found].Charges = Charges;
	else { FNodeCharge N; N.Loc = Q; N.Charges = Charges; NodeCharges.Add(N); }
}

void AKnightGameState::OnRep_Nodes()
{
	for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It)
	{
		const FVector L = It->GetActorLocation();
		int32 C = -1;   // -1: not listed, so full
		for (const FNodeCharge& N : NodeCharges) if (FVector::DistSquared2D(N.Loc, L) < 9.f && FMath::Abs(N.Loc.Z - L.Z) < 3.f) { C = N.Charges; break; }
		It->ApplyCharges(C);
	}
	// the forest's trees are lazy (no node actor until a player is near): they get their felled look from the list itself
	if (AOakForest* Forest = AOakForest::Instance(GetWorld())) Forest->SyncNodeCharges(NodeCharges);
}

void JeebCombat::SendToAll(const UWorld* World, const FVector& Loc, int32 Amount, int32 Type)
{
	if (AKnightGameState* GS = World ? World->GetGameState<AKnightGameState>() : nullptr) GS->MulticastNumber(Loc, Amount, static_cast<uint8>(Type));
}

void AKnightGameState::MulticastNumber_Implementation(FVector_NetQuantize Loc, int32 Amount, uint8 Type)
{
	if (!IsNetMode(NM_DedicatedServer)) JeebCombat::AddLocal(GetWorld(), Loc, Amount, Type);
}

void AKnightGameState::SyncDoor(ACottage* Hut)
{
	if (!Hut || !HasAuthority() || GetNetMode() == NM_Standalone) return;
	const FVector L = Hut->GetActorLocation();
	FDoorState* D = Doors.FindByPredicate([&](const FDoorState& S) { return FVector::DistSquared2D(S.Loc, L) < 9.f; });
	if (!D) { D = &Doors.AddDefaulted_GetRef(); D->Loc = L; }
	D->bOpen = Hut->IsDoorOpen();
	D->bLocked = Hut->IsLocked();
}

void AKnightGameState::SyncDoor(AHouseInterior* House)
{
	if (!House || !HasAuthority() || GetNetMode() == NM_Standalone) return;
	const FVector L = House->DoorKey();
	FDoorState* D = Doors.FindByPredicate([&](const FDoorState& S) { return FVector::DistSquared2D(S.Loc, L) < 9.f; });
	if (!D) { D = &Doors.AddDefaulted_GetRef(); D->Loc = L; }
	UE_LOG(LogTemp, Log, TEXT("JEEBDOOR server list: %s %s at %s (%d doors listed)"), *House->GetName(), House->IsDoorOpen() ? TEXT("open") : TEXT("shut"), *L.ToCompactString(), Doors.Num());
	D->bOpen = House->IsDoorOpen();
}

bool AKnightGameState::FindDoor(const FVector& Loc, bool& bOutOpen) const
{
	const FDoorState* D = Doors.FindByPredicate([&](const FDoorState& S) { return FVector::DistSquared2D(S.Loc, Loc) < 9.f; });
	if (D) bOutOpen = D->bOpen;
	return D != nullptr;
}

void AKnightGameState::OnRep_Doors()
{
	UE_LOG(LogTemp, Log, TEXT("JEEBDOOR list from the server: %d doors"), Doors.Num());
	OnRep_DoorsApply();
}

void AKnightGameState::OnRep_DoorsApply()
{
	for (const FDoorState& S : Doors)
	{
		bool bDone = false;
		for (TActorIterator<ACottage> It(GetWorld()); It; ++It)
			if (FVector::DistSquared2D(It->GetActorLocation(), S.Loc) < 9.f) { It->SetDoorState(S.bOpen, S.bLocked); bDone = true; break; }
		if (!bDone)
			for (TActorIterator<AHouseInterior> It(GetWorld()); It; ++It)
				if (FVector::DistSquared2D(It->DoorKey(), S.Loc) < 9.f) { It->SetDoorOpen(S.bOpen); bDone = true; break; }
		if (!bDone) UE_LOG(LogTemp, Log, TEXT("JEEBDOOR the server's door at %s matches nothing here"), *FVector(S.Loc).ToCompactString());
	}
}

void AKnightGameState::SyncStore()
{
	if (!HasAuthority()) return;
	const TArray<JeebStore::FWare>& W = JeebStore::Stock();
	StoreHour = JeebStore::HourNow();
	StoreLeft.SetNum(W.Num());
	for (int32 i = 0; i < W.Num(); ++i) StoreLeft[i] = W[i].Stock;
}

void AKnightGameState::ApplyStore(UWorld* World)
{
	const AKnightGameState* GS = World ? World->GetGameState<AKnightGameState>() : nullptr;
	if (!GS || GS->HasAuthority()) return;
	TArray<JeebStore::FWare>& W = JeebStore::Stock();
	if (GS->StoreHour != JeebStore::HourNow() || GS->StoreLeft.Num() != W.Num()) return;   // nobody has bought anything this hour
	for (int32 i = 0; i < W.Num(); ++i) W[i].Stock = GS->StoreLeft[i];
}

// (test pictures, 2026-12-07, agent knockdown: find what draws an unexplained speck or shape by hiding one kind of thing at a time, instead of
// guessing and retuning) -ShotEyesSet entries:
//   hide=<word|word..>  hides every drawn primitive whose owner class, component class or name, mesh name or first material (and its base
//                       material) contains one of the words (case ignored); logs how many and which kinds. hide=- shows them all again.
//   census=<cm>         logs every drawn primitive within that many cm of the knight (who stands under the eye): its owner, class, mesh,
//                       material, bounds and instance count (JEEBEYECENSUS lines).
//   exec=<command>      runs a console command, '~' for each space (exec=ShowFlag.Translucency~0).
static FString JeebEyeDesc(UPrimitiveComponent* C)
{
	const AActor* O = C->GetOwner();
	FString S = FString::Printf(TEXT("%s %s %s"), O ? *O->GetClass()->GetName() : TEXT("-"), *C->GetClass()->GetName(), *C->GetName());
	if (const UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C)) if (M->GetStaticMesh()) S += TEXT(" ") + M->GetStaticMesh()->GetName();
	if (C->GetNumMaterials() > 0) if (UMaterialInterface* Mt = C->GetMaterial(0))
	{
		S += TEXT(" ") + Mt->GetName();
		if (const UMaterial* B = Mt->GetMaterial()) if (B != Mt) S += TEXT(" ") + B->GetName();
	}
	return S;
}
static void JeebEyeTool(APlayerController* PC, int32 EyeIdx, const FString& Name, const FString& Val)
{
	static TArray<TWeakObjectPtr<UPrimitiveComponent>> Hidden;
	UWorld* W = PC ? PC->GetWorld() : nullptr;
	if (!W) return;
	if (Name == TEXT("exec"))
	{
		const FString Cmd = Val.Replace(TEXT("~"), TEXT(" "));
		PC->ConsoleCommand(Cmd);
		UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d exec %s"), EyeIdx, *Cmd);
		return;
	}
	if (Name == TEXT("hide"))
	{
		if (Val == TEXT("-"))
		{
			int32 N = 0;
			for (const TWeakObjectPtr<UPrimitiveComponent>& P : Hidden) if (P.IsValid()) { P->SetHiddenInGame(false); ++N; }
			Hidden.Reset();
			UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d hide - : %d shown again"), EyeIdx, N);
			return;
		}
		TArray<FString> Words; Val.Replace(TEXT("~"), TEXT(" ")).ParseIntoArray(Words, TEXT("|"));   // (~ for a space: "DeepCaves~ProceduralMesh")
		TMap<FString, int32> Kinds;
		int32 N = 0;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* C = *It;
			if (C->GetWorld() != W || !C->IsRegistered() || C->bHiddenInGame) continue;
			const FString D = JeebEyeDesc(C);
			for (const FString& Wd : Words)
				if (D.Contains(Wd))
				{
					C->SetHiddenInGame(true); Hidden.Add(C); ++N;
					Kinds.FindOrAdd(FString::Printf(TEXT("%s/%s"), C->GetOwner() ? *C->GetOwner()->GetClass()->GetName() : TEXT("-"), *C->GetClass()->GetName()))++;
					break;
				}
		}
		FString K; for (const TPair<FString, int32>& P : Kinds) K += FString::Printf(TEXT(" %s x%d"), *P.Key, P.Value);
		UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d hide %s: %d hidden:%s"), EyeIdx, *Val, N, *K);
		return;
	}
	// pick=<x>,<y>[,<x>,<y>...]: what lies under those pixels of the picture (the current camera, so set it on an eye that repeats the one
	// before: a new eye's sets run before its camera moves). The ray's first collision hit, then every drawn piece whose box (each instance's
	// box for instanced meshes) the ray passes through within 60 m, nearest first: JEEBEYEPICK lines. (2026-12-07, the cave specks: find the
	// source of a speck in a picture instead of hiding things in turn.)
	if (Name == TEXT("pick"))
	{
		TArray<FString> Ns; Val.ParseIntoArray(Ns, TEXT(","));
		FVector2D Vp(1280.f, 720.f);
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Vp);
		const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
		const FRotator CR = PC->PlayerCameraManager->GetCameraRotation();
		const float Tx = FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5f)), Ty = Tx * Vp.Y / FMath::Max(Vp.X, 1.f);
		const FVector Fw = CR.Vector(), Rt = FRotationMatrix(CR).GetUnitAxis(EAxis::Y), Upv = FRotationMatrix(CR).GetUnitAxis(EAxis::Z);
		for (int32 p = 0; p + 1 < Ns.Num(); p += 2)
		{
			const float Px = FCString::Atof(*Ns[p]), Py = FCString::Atof(*Ns[p + 1]);
			const FVector Dir = (Fw + Rt * ((2.f * Px / Vp.X - 1.f) * Tx) + Upv * ((1.f - 2.f * Py / Vp.Y) * Ty)).GetSafeNormal();
			const FVector End = Cam + Dir * 6000.f;
			FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(EyePick), true, PC->GetPawn());
			if (W->LineTraceSingleByChannel(H, Cam, End, ECC_Visibility, Q) && H.GetComponent())
				UE_LOG(LogTemp, Display, TEXT("JEEBEYEPICK eye %d pixel %.0f,%.0f (view %.0fx%.0f): trace hits %s at %.0f cm, point %s normal %s"), EyeIdx, Px, Py, Vp.X, Vp.Y, *JeebEyeDesc(H.GetComponent()), H.Distance, *H.ImpactPoint.ToCompactString(), *H.ImpactNormal.ToCompactString());
			struct FPick { float D; FString S; };
			TArray<FPick> Picks;
			auto Through = [&](const FBox& B, float& D) { FVector HitP, HitN; float T; if (B.IsInside(Cam)) { D = 0.f; return true; } if (FMath::LineExtentBoxIntersection(B, Cam, End, FVector::ZeroVector, HitP, HitN, T)) { D = T * 6000.f; return true; } return false; };
			for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
			{
				UPrimitiveComponent* C = *It;
				if (C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->SceneProxy) continue;
				if (C->GetOwner() && C->GetOwner()->IsHidden()) continue;
				float D;
				if (!Through(C->Bounds.GetBox(), D)) continue;
				if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C))
				{
					if (!I->GetStaticMesh()) continue;
					const FBox MB = I->GetStaticMesh()->GetBoundingBox();
					for (int32 k = 0; k < I->GetInstanceCount(); ++k)
					{
						FTransform Xf; I->GetInstanceTransform(k, Xf, true);
						if (Through(MB.TransformBy(Xf), D)) Picks.Add({ D, FString::Printf(TEXT("%s instance %d at %s scale %s"), *JeebEyeDesc(C), k, *Xf.GetLocation().ToCompactString(), *Xf.GetScale3D().ToCompactString()) });
					}
				}
				else Picks.Add({ D, FString::Printf(TEXT("%s box %s"), *JeebEyeDesc(C), *C->Bounds.GetBox().GetSize().ToCompactString()) });
			}
			Picks.Sort([](const FPick& A, const FPick& B) { return A.D < B.D; });
			for (int32 k = 0; k < FMath::Min(Picks.Num(), 25); ++k)
				UE_LOG(LogTemp, Display, TEXT("JEEBEYEPICK eye %d pixel %.0f,%.0f: %.0f cm %s"), EyeIdx, Px, Py, Picks[k].D, *Picks[k].S);
		}
		return;
	}
	if (Name == TEXT("census"))
	{
		const float R = FMath::Max(100.f, FCString::Atof(*Val));
		const FVector At = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : PC->PlayerCameraManager->GetCameraLocation();
		int32 N = 0;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* C = *It;
			if (C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame || !C->SceneProxy) continue;
			if (C->GetOwner() && C->GetOwner()->IsHidden()) continue;
			if (FVector::Dist(C->Bounds.Origin, At) - C->Bounds.SphereRadius > R) continue;
			if (++N > 400) continue;
			const UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C);
			UE_LOG(LogTemp, Display, TEXT("JEEBEYECENSUS eye %d %s | at %s radius %.0f inst %d"), EyeIdx, *JeebEyeDesc(C), *C->Bounds.Origin.ToCompactString(), C->Bounds.SphereRadius, I ? I->GetInstanceCount() : -1);
		}
		UE_LOG(LogTemp, Display, TEXT("JEEBEYECENSUS eye %d: %d drawn primitives within %.0f cm of %s"), EyeIdx, N, R, *At.ToCompactString());
	}
}

// (test pictures, 2026-11-15: -ShotEyesSet=<eye>:<cvar>=<value>;...: a console variable set as that eye of -ShotEyes starts, to try placements
// and looks in one run; <eye> '*' is set once at the start, in a film too. wear=<tier> puts on a full suit of that tier. Log JEEBEYESET.)
static void ShotEyesSet(APlayerController* PC, int32 EyeIdx)
{
	static TArray<FString> Sets;
	static const bool bSets = []() { FString V; if (!FParse::Value(FCommandLine::Get(), TEXT("ShotEyesSet="), V, false)) return false; V.ParseIntoArray(Sets, TEXT(";")); return true; }();
	(void)bSets;
	for (const FString& Set : Sets)
	{
		FString Eye, Rest, Name, Val;
		if (!Set.Split(TEXT(":"), &Eye, &Rest) || !Rest.Split(TEXT("="), &Name, &Val)) continue;
		if (EyeIdx < 0 ? Eye != TEXT("*") : (Eye == TEXT("*") || FCString::Atoi(*Eye) != EyeIdx)) continue;
		if (Name == TEXT("hide") || Name == TEXT("census") || Name == TEXT("exec") || Name == TEXT("pick")) { JeebEyeTool(PC, EyeIdx, Name, Val); continue; }   // (2026-12-07, above)
		if (Name == TEXT("shield"))   // (2026-11-17: shield=<0 kite, 1 round, 2 tower> wears that style, keeping the worn tier)
		{
			AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr);
			if (USkillComponent* S = K ? K->GetSkills() : nullptr)
			{
				const int32 Sh = S->Worn[JeebItems::K_Shield];
				const int32 Tier = JeebItems::IsGear(Sh) && JeebItems::KindOf(Sh) == JeebItems::K_Shield ? JeebItems::VariantOf(Sh) : 0;
				S->Worn[JeebItems::K_Shield] = JeebItems::ShieldId(FMath::Clamp(FCString::Atoi(*Val), 0, 2), Tier);
				S->OnGearChanged.Broadcast();
				UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d shield style %s tier %d"), EyeIdx, *Val, Tier);
			}
			continue;
		}
		if (Name == TEXT("offhand"))   // (2026-11-22: offhand=<0 book, 1 crystal ball, 2 pipe, -1 none> in the wizard's book slot, tin)
		{
			AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr);
			if (USkillComponent* S = K ? K->GetSkills() : nullptr)
			{
				const int32 St = FCString::Atoi(*Val);
				S->Worn[JeebItems::K_Book] = St < 0 ? 0 : JeebItems::WizOffId(FMath::Clamp(St, 0, JeebItems::NumWizOffStyles - 1), 0);
				S->OnGearChanged.Broadcast();
				UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d offhand %s"), EyeIdx, *Val);
			}
			continue;
		}
		if (Name == TEXT("wear"))
		{
			AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr);
			if (USkillComponent* S = K ? K->GetSkills() : nullptr)
			{
				for (int32 Kd = JeebItems::K_Helmet; Kd <= JeebItems::K_Boots; ++Kd) S->Worn[Kd] = JeebItems::ArmourId(Kd, 0, FMath::Clamp(FCString::Atoi(*Val), 0, JeebItems::NumTiers - 1));
				// (2026-11-17: a worn shield takes the same tier, keeping its style, so one run shows a shield at every tier)
				const int32 Sh = S->Worn[JeebItems::K_Shield];
				if (JeebItems::IsGear(Sh) && JeebItems::KindOf(Sh) == JeebItems::K_Shield)
					S->Worn[JeebItems::K_Shield] = JeebItems::ShieldId(JeebItems::StyleOf(Sh), FMath::Clamp(FCString::Atoi(*Val), 0, JeebItems::NumTiers - 1));
				S->OnGearChanged.Broadcast();
				UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d wear tier %s"), EyeIdx, *Val);
			}
			continue;
		}
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Name)) { V->Set(*Val, ECVF_SetByConsole); UE_LOG(LogTemp, Display, TEXT("JEEBEYESET eye %d %s = %s"), EyeIdx, *Name, *Val); }
		else UE_LOG(LogTemp, Warning, TEXT("JEEBEYESET no console variable %s"), *Name);
	}
}

// Light haze everywhere, a little thicker among dense trees and over the graveyard
void AKnightGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// (agent worldload) a player's machine still building its world: a few more steps this frame, and nothing else here until it is whole
	if (bStagedLoad && LoadNext < LoadSteps.Num())
	{
		const double Now = FPlatformTime::Seconds();
		LoadLongestFrameMs = FMath::Max(LoadLongestFrameMs, (Now - LoadLastTick) * 1000.0);
		LoadLastTick = Now;
		++LoadFrames;
		HoldStillWhileLoading();   // (anything the server sent since the last frame)
		if (GFrameCounter > LoadBeginFrame) { HoldLocalKnights(true); RunLoadSteps(CVarLoadFrameMs.GetValueOnGameThread()); }
		if (IsWorldLoading()) return;
	}
#if !UE_BUILD_SHIPPING
	JeebPlayTest::Tick(GetWorld(), DeltaSeconds);   // (-PlayTest=TrollQuest: the bot playtest, PlayTest.cpp)
#endif

	// Test screenshots (launch with -JeebShot): aim the camera, wait for things to settle, save, quit
	if (bShotMode)
	{
		ShotClock += DeltaSeconds;
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		static const bool bHouseWalk = FParse::Param(FCommandLine::Get(), TEXT("OpenHouseWalk"));   // (the open house's walk test steers its own camera: HouseInterior.cpp)
		if (PC && !bHouseWalk) PC->SetControlRotation(ShotRot);
		{ static bool bStarSets = false; if (!bStarSets && ShotClock > 1.f) { bStarSets = true; ShotEyesSet(PC, -1); } }   // (-ShotEyesSet's '*' entries)
		// (-FortLadderTest=N with -SuitClimbUp, single player: at 5 s he stands at the foot of Oak Hill fort ladder N, walks into it,
		// climbs and steps off; JEEBFORTLADDER lines log the climb, where he ends and whether he stands on the walk, 2026-11-20)
		{
			static int32 LadderN = -1;
			static const bool bLadder = FParse::Value(FCommandLine::Get(), TEXT("FortLadderTest="), LadderN) && JeebWarFort::Ladders().IsValidIndex(LadderN);
			static int32 Stage = 0; static float StageT = 0.f;
			ACharacter* Ch = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
			if (bLadder && Ch && GetNetMode() == NM_Standalone)
			{
				const JeebTerrain::FLadder& L = JeebWarFort::Ladders()[LadderN];
				UCharacterMovementComponent* Cm = Ch->GetCharacterMovement();
				if (Stage == 0 && ShotClock > 5.f)
				{
					const FVector2D F = L.Pos + L.Out * 110.f;
					Ch->SetActorLocation(FVector(F.X, F.Y, L.Bottom + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
					Stage = 1; StageT = ShotClock;
					UE_LOG(LogTemp, Display, TEXT("JEEBFORTLADDER %d: at its foot %.0f %.0f, bottom %.0f, walk %.0f"), LadderN, F.X, F.Y, L.Bottom, L.Top);
				}
				else if (Stage == 1)
				{
					Ch->AddMovementInput(FVector(-L.Out.X, -L.Out.Y, 0.f), 1.f);
					if (Cm->MovementMode == MOVE_None) { Stage = 2; UE_LOG(LogTemp, Display, TEXT("JEEBFORTLADDER %d: on the ladder after %.1f s at z %.0f"), LadderN, ShotClock - StageT, Ch->GetActorLocation().Z); }
					else if (ShotClock - StageT > 4.f) { Stage = 9; UE_LOG(LogTemp, Display, TEXT("JEEBFORTLADDER %d: FAIL never got on (at %s)"), LadderN, *Ch->GetActorLocation().ToCompactString()); }
				}
				else if (Stage == 2 && Cm->MovementMode != MOVE_None) { Stage = 3; StageT = ShotClock; UE_LOG(LogTemp, Display, TEXT("JEEBFORTLADDER %d: off the ladder at %s"), LadderN, *Ch->GetActorLocation().ToCompactString()); }
				else if (Stage == 3 && ShotClock - StageT > 1.5f)
				{
					Stage = 4;
					const float Feet = Ch->GetActorLocation().Z - Ch->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
					const bool bOk = Cm->IsMovingOnGround() && FMath::Abs(Feet - L.Top) < 30.f;
					UE_LOG(LogTemp, Display, TEXT("JEEBFORTLADDER %d: %s, feet at %.0f against the walk's %.0f, %s"), LadderN, bOk ? TEXT("PASS standing on the walk") : TEXT("FAIL"), Feet, L.Top, Cm->IsMovingOnGround() ? TEXT("on ground") : TEXT("falling"));
				}
			}
		}
		// (-CliffLadderTest=N with -SuitClimbUp, single player, 2026-11-29: from 6 s he climbs the mountain cliff's ladders one after
		// another, from ladder N (5 is the lowest, at the scree) up to ladder 0 and the top: stood at each one's foot, he walks into it,
		// climbs and steps off; JEEBCLIFFLADDER lines say whether he stands on the ledge above each time)
		{
			static int32 LadderN = -1;
			static const bool bLadder = FParse::Value(FCommandLine::Get(), TEXT("CliffLadderTest="), LadderN);
			static int32 Stage = 0; static float StageT = 0.f;
			ACharacter* Ch = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
			if (bLadder && Ch && GetNetMode() == NM_Standalone && JeebOpen::SilverLadders().IsValidIndex(LadderN))
			{
				const JeebTerrain::FLadder& L = JeebOpen::SilverLadders()[LadderN];
				UCharacterMovementComponent* Cm = Ch->GetCharacterMovement();
				if (Stage == 0 && ShotClock > 6.f)
				{
					const FVector2D F = L.Pos + L.Out * 110.f;
					Ch->SetActorLocation(FVector(F.X, F.Y, JeebTerrain::DrawnHeight(F.X, F.Y) + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
					Stage = 1; StageT = ShotClock;
					UE_LOG(LogTemp, Display, TEXT("JEEBCLIFFLADDER %d: at its foot %.0f %.0f at %.2f s, bottom %.0f, top %.0f"), LadderN, F.X, F.Y, ShotClock, L.Bottom, L.Top);
				}
				else if (Stage == 1)
				{
					if (ShotClock - StageT > 0.8f) Ch->AddMovementInput(FVector(-L.Out.X, -L.Out.Y, 0.f), 1.f);
					if (Cm->MovementMode == MOVE_None) { Stage = 2; UE_LOG(LogTemp, Display, TEXT("JEEBCLIFFLADDER %d: on the ladder after %.1f s at z %.0f"), LadderN, ShotClock - StageT, Ch->GetActorLocation().Z); }
					else if (ShotClock - StageT > 5.f) { Stage = 9; UE_LOG(LogTemp, Display, TEXT("JEEBCLIFFLADDER %d: FAIL never got on (at %s)"), LadderN, *Ch->GetActorLocation().ToCompactString()); }
				}
				else if (Stage == 2 && Cm->MovementMode != MOVE_None) { Stage = 3; StageT = ShotClock; UE_LOG(LogTemp, Display, TEXT("JEEBCLIFFLADDER %d: off the ladder at %s"), LadderN, *Ch->GetActorLocation().ToCompactString()); }
				else if (Stage == 3 && ShotClock - StageT > 1.5f)
				{
					const float Feet = Ch->GetActorLocation().Z - Ch->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
					const bool bOk = Cm->IsMovingOnGround() && FMath::Abs(Feet - L.Top) < 60.f;
					UE_LOG(LogTemp, Display, TEXT("JEEBCLIFFLADDER %d: %s, feet at %.0f against the ledge's %.0f, %s"), LadderN, bOk ? TEXT("PASS standing on the ledge above") : TEXT("FAIL"), Feet, L.Top, Cm->IsMovingOnGround() ? TEXT("on ground") : TEXT("falling"));
					if (bOk && LadderN > 0) { --LadderN; Stage = 0; } else Stage = 4;
				}
			}
		}
		// (test pictures, where -ShotPos doesn't move him: -ShotAt=X,Y stands him there once the world has settled, on the ground, or on the floor's height in MoveLab)
		static bool bShotAtDone = false;
		FString ShotAt, ShotAtX, ShotAtY;
		if (!bShotAtDone && ShotClock > 2.f && FParse::Value(FCommandLine::Get(), TEXT("ShotAt="), ShotAt, false) && ShotAt.Split(TEXT(","), &ShotAtX, &ShotAtY))
		{
			bShotAtDone = true;
			const float AtX = FCString::Atof(*ShotAtX), AtY = FCString::Atof(*ShotAtY);
			const bool bLab = GetWorld()->GetMapName().Contains(TEXT("MoveLab"));
			if (APawn* P = PC ? PC->GetPawn() : nullptr) P->SetActorLocation(FVector(AtX, AtY, (bLab ? JeebTerrain::HeightAt(0.f, 0.f) : JeebTerrain::HeightAt(AtX, AtY)) + 100.f));
		}
		// (-ShotMount: at 3.5 s the test horse is brought beside him and he mounts it, for riding pictures; log JEEBHORSE)
		static bool bShotMountDone = false;
		if (!bShotMountDone && ShotClock > 3.5f && FParse::Param(FCommandLine::Get(), TEXT("ShotMount")))
		{
			bShotMountDone = true;
			AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
			AHorse* Mount = nullptr;
			for (TActorIterator<AHorse> It(GetWorld()); It; ++It) { Mount = *It; break; }
			if (Me && Mount)
			{
				Mount->SetActorLocation(Me->GetActorLocation() + FVector(0.f, 0.f, -96.f));
				Me->MountHorse(Mount);
			}
			UE_LOG(LogTemp, Display, TEXT("JEEBHORSE ShotMount: knight %d horse %d mounted %d"), Me ? 1 : 0, Mount ? 1 : 0, Me && Me->IsMounted() ? 1 : 0);
		}
		// (-ShotMount -ShotDismount=6.6: a whole ride, logged as JEEBHORSE lines, 2026-11-16. Strafe off, he walks north (1.2-2.8 s) and
		// his facing is logged; strafe on (the default) for the mount at 3.5 s; he rides forward (3.7 s) and gallops (5 s), the top
		// speed logged; he gets off at the given time, strafe off, and walks north, east, south and west, 0.9 s each from 7 s, his
		// facing logged at the end of each. Facing and walking direction should match before and after the ride.)
		float DismountAt = 0.f;
		if (FParse::Param(FCommandLine::Get(), TEXT("ShotMount")) && FParse::Value(FCommandLine::Get(), TEXT("ShotDismount="), DismountAt))
		if (AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr)
		{
			static int32 Logged = 0;   // a bit per logged step
			static float TopSpeed = 0.f;
			auto Report = [&](int32 Bit, const TCHAR* What, float WantYaw)
			{
				if (Logged & Bit) return;
				Logged |= Bit;
				const FVector V = Me->GetVelocity();
				const float VelYaw = V.Rotation().Yaw;
				UE_LOG(LogTemp, Display, TEXT("JEEBHORSE %s: walking toward %.0f, moving %.0f at %.0f cm/s, facing %.1f (off by %.1f), turns to movement %d, mounted %d"),
					What, WantYaw, VelYaw, V.Size2D(), Me->GetActorRotation().Yaw, FMath::Abs(FMath::FindDeltaAngleDegrees(Me->GetActorRotation().Yaw, VelYaw)), Me->OrientsToMovement() ? 1 : 0, Me->IsMounted() ? 1 : 0);
			};
			const float T = ShotClock;
			if (T > 1.f && T < 3.f) Me->SetStrafeForTest(false);
			if (T > 1.2f && T < 2.8f) Me->AddMovementInput(FVector(1.f, 0.f, 0.f), 1.f);
			if (T >= 2.75f) Report(1, TEXT("before the ride"), 0.f);
			if (T > 3.f && T < 3.2f) Me->SetStrafeForTest(true);
			if (Me->IsMounted() && T > 3.7f && T < DismountAt)
			{
				if (T > 5.f) Me->SprintForTest(true);
				Me->DoMove(0.f, 1.f);
				TopSpeed = FMath::Max(TopSpeed, float(Me->GetVelocity().Size2D()));
				if (T > 4.9f && !(Logged & 2)) { Logged |= 2; UE_LOG(LogTemp, Display, TEXT("JEEBHORSE riding: %.0f cm/s (top so far %.0f), max %.0f"), Me->GetVelocity().Size2D(), TopSpeed, Me->GetCharacterMovement()->MaxWalkSpeed); }
			}
			if (T >= DismountAt && Me->IsMounted())
			{
				UE_LOG(LogTemp, Display, TEXT("JEEBHORSE galloping: %.0f cm/s (top %.0f), max %.0f; getting off"), Me->GetVelocity().Size2D(), TopSpeed, Me->GetCharacterMovement()->MaxWalkSpeed);
				Me->SprintForTest(false);
				Me->DismountHorse();
			}
			if (T > DismountAt + 0.1f) Me->SetStrafeForTest(false);
			static const float Dirs[4] = { 0.f, 90.f, 180.f, -90.f };
			static const TCHAR* Names[4] = { TEXT("after the ride, north"), TEXT("after the ride, east"), TEXT("after the ride, south"), TEXT("after the ride, west") };
			for (int32 i = 0; i < 4; ++i)
			{
				const float From = 7.f + 0.9f * i;
				if (T > From && T < From + 0.9f)
				{
					Me->AddMovementInput(FRotator(0.f, Dirs[i], 0.f).Vector(), 1.f);
					if (T > From + 0.85f) Report(4 << i, Names[i], Dirs[i]);
				}
			}
		}
		// (-ShotCmds=a~1;b~2: console commands at 3 s, after the graphics settings are applied ('~' a space, ';' between), so a film
		// can be taken with one setting changed; shadow check 2026-11-15)
		static bool bShotCmdsDone = false;
		FString ShotCmds;
		// (-ShotCmdsAt=S runs them at S seconds instead, e.g. memory reports once the world has streamed in; 2026-11-29)
		static const float ShotCmdsAt = [] { float S = 3.f; FParse::Value(FCommandLine::Get(), TEXT("ShotCmdsAt="), S); return S; }();
		if (!bShotCmdsDone && ShotClock > ShotCmdsAt && FParse::Value(FCommandLine::Get(), TEXT("ShotCmds="), ShotCmds, false))
		{
			bShotCmdsDone = true;
			TArray<FString> Cmds; ShotCmds.Replace(TEXT("~"), TEXT(" ")).ParseIntoArray(Cmds, TEXT(";"));
			for (const FString& C : Cmds) { GEngine->Exec(GetWorld(), *C); UE_LOG(LogTemp, Display, TEXT("JEEBSHOTCMD %s"), *C); }
		}
		// (-ShotEye=X_Y_Z: a free camera there, looking along -ShotYaw / -ShotPitch, for pictures from the air: Oak Hill, 2026-11-11)
		static bool bShotEyeDone = false;
		FString ShotEye;
		if (!bShotEyeDone && ShotClock > 2.f && PC && FParse::Value(FCommandLine::Get(), TEXT("ShotEye="), ShotEye, false))
		{
			bShotEyeDone = true;
			TArray<FString> Parts;
			ShotEye.ParseIntoArray(Parts, TEXT("_"));
			if (Parts.Num() == 3)
				if (ACameraActor* Eye = GetWorld()->SpawnActor<ACameraActor>(FVector(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2])), ShotRot))
				{
					float Fov = 70.f;
					FParse::Value(FCommandLine::Get(), TEXT("ShotFov="), Fov);
					Eye->GetCameraComponent()->SetFieldOfView(Fov);
					Eye->GetCameraComponent()->bConstrainAspectRatio = false;
					PC->SetViewTarget(Eye);
					if (FParse::Param(FCommandLine::Get(), TEXT("ShotNoHud")) && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;   // (-ShotNoHud: close-ups with nothing over them)
				}
		}
		if (!ShotMove.IsEmpty())
		{
			// A move, picture by picture
			AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr);
			if (K && ShotClock > 7.f && ShotMoveClock < 0.f)
			{
				ShotMoveClock = 0.f; K->ShotPlayMove(ShotMove, ShotRot.Yaw + ShotFacing);
				if (FParse::Param(FCommandLine::Get(), TEXT("ShotNoHud")) && PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;   // (a film with nothing over him)
			}
			// (with -ShotEyes too, 2026-11-15: the move only sets him up, e.g. -ShotMove=bowidle for the bow in hand, and the eyes take the pictures)
			// (-ShotCamTurn=<deg/s>, 2026-11-23: the camera turns round him while the move plays, for smear films: a moving camera and a moving weapon)
			static float CamTurn = 0.f; static const bool bCamTurn = FParse::Value(FCommandLine::Get(), TEXT("ShotCamTurn="), CamTurn);
			if (bCamTurn && ShotMoveClock >= 0.f) ShotRot.Yaw += CamTurn * DeltaSeconds;
			static const bool bEyesToo = FCString::Strifind(FCommandLine::Get(), TEXT("ShotEyes=")) != nullptr;
			if (ShotMoveClock >= 0.f && !bEyesToo)
			{
				ShotMoveClock += DeltaSeconds;
				static float ShotSeconds = 2.6f;   // (-ShotSeconds=6: a longer series, for a chain of moves)
				static const bool bReadSeconds = FParse::Value(FCommandLine::Get(), TEXT("ShotSeconds="), ShotSeconds);
				static const int32 ShotEvery = []() { int32 V = 2; FParse::Value(FCommandLine::Get(), TEXT("ShotEvery="), V); return FMath::Max(V, 1); }();   // (-ShotEvery=1: every frame, for a quick move)
				if (ShotMoveClock < ShotSeconds && (ShotFrame++ % ShotEvery) == 0)
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%03d.png"), *ShotName, (ShotFrame - 1) / ShotEvery), false, false);   // (numbered in order: with -ShotEvery=1 every frame is its own picture)
				if (ShotMoveClock > ShotSeconds + 0.2f && PC) PC->ConsoleCommand(TEXT("quit"));
			}
		}

		// (test pictures: -ShotWear=5 puts on a full suit of that tier, -ShotPanel opens the Tab windows; JEEBWEIGHT logs the slow)
		static const bool bShotPanel = FParse::Param(FCommandLine::Get(), TEXT("ShotPanel"));
		static int32 ShotWear = -1;
		static bool bShotDressed = false;
		if (!bShotDressed && ShotClock > 6.f)
			if (AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr))
			{
				bShotDressed = true;
				USkillComponent* S = K->GetSkills();
				// (-ShotStyle=0/1/2 picks classic, light or heavy for that suit; -ShotMix wears one of each style across the slots;
				// -ShotBare takes the armour off, showing the chain mail)
				int32 ShotStyle = 0;
				FParse::Value(FCommandLine::Get(), TEXT("ShotStyle="), ShotStyle);
				const bool bMix = FParse::Param(FCommandLine::Get(), TEXT("ShotMix"));
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotWear="), ShotWear))
					for (int32 Kd = JeebItems::K_Helmet; Kd <= JeebItems::K_Boots; ++Kd)
						S->Worn[Kd] = JeebItems::ArmourId(Kd, bMix ? (Kd - JeebItems::K_Helmet) % JeebItems::NumArmourStyles : ShotStyle, FMath::Clamp(ShotWear, 0, JeebItems::NumTiers - 1));
				if (S && FParse::Param(FCommandLine::Get(), TEXT("ShotBare")))
					for (int32 Kd = JeebItems::K_Helmet; Kd <= JeebItems::K_Boots; ++Kd) S->Worn[Kd] = 0;
				FString ShotOff;   // (-ShotOff=<digits> takes pieces off, counting from the helmet: 0 helmet, 1 chest, 2 shoulders, 3 gauntlets, 4 boots; -ShotOff=12 takes two. To see a cut edge or a gap)
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotOff="), ShotOff))
					for (const TCHAR C : ShotOff)
						if (C >= TEXT('0') && JeebItems::K_Helmet + (C - TEXT('0')) <= JeebItems::K_Boots) S->Worn[JeebItems::K_Helmet + (C - TEXT('0'))] = 0;
				int32 ShotShield = -1;   // (-ShotShield=<0 kite, 1 round, 2 tower>)
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotShield="), ShotShield) && ShotShield >= 0) S->Worn[JeebItems::K_Shield] = JeebItems::ShieldId(ShotShield, FMath::Max(ShotWear, 0));
				int32 ShotAmulet = -1;   // (-ShotAmulet=<row among the amulets in Accessories.csv>: wears it, on its chain)
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotAmulet="), ShotAmulet) && ShotAmulet >= 0) S->Worn[JeebItems::K_Amulet] = JeebItems::GearId(JeebItems::K_Amulet, ShotAmulet);
				int32 ShotRing = -1, ShotRingB = -1;   // (-ShotRing=<row among the rings in Accessories.csv> wears it on his right hand, -ShotRingB= another on the left)
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotRing="), ShotRing) && ShotRing >= 0) S->Worn[JeebItems::K_Ring] = JeebItems::GearId(JeebItems::K_Ring, ShotRing);
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotRingB="), ShotRingB) && ShotRingB >= 0) S->RingB = JeebItems::GearId(JeebItems::K_Ring, ShotRingB);
				if (S) S->OnGearChanged.Broadcast();   // (the knight redraws its armour)
				if (bShotPanel) K->SetPanelCursor(true);
				// (2026-11-22: -ShotSpellBook opens the wizard's spell book tab, with -ShotPanel; -ShotSpell=<F slot> picks the spell cast next)
				if (FParse::Param(FCommandLine::Get(), TEXT("ShotSpellBook")))
					if (APlayerController* SPC = Cast<APlayerController>(K->GetController()))
						if (AKnightHUD* H = Cast<AKnightHUD>(SPC->GetHUD())) H->ShotOpenSpellBook();
				int32 ShotSpell = -1;
				if (S && FParse::Value(FCommandLine::Get(), TEXT("ShotSpell="), ShotSpell)) { S->EnsureStarterSpells(); S->SetSpellCell(1, 2); S->SetSpellCell(3, 2); S->PickSpellRow(ShotSpell); }   // (Fire Bolt in row 1 slot 2 and row 2 slot 1)
				if (S) UE_LOG(LogTemp, Display, TEXT("JEEBWEIGHT kg=%.2f speed x%.3f"), JeebItems::TotalWeight(S), JeebItems::WeightSpeedMul(S));
			}
#if !UE_BUILD_SHIPPING
		{   // (-ShotLookPanel: opens the Escape screen on the LOOK tab at 6.5 s; the tab then moves a slider and saves and loads a preset itself, log JEEBLOOK)
			static const bool bShotLookPanel = FParse::Param(FCommandLine::Get(), TEXT("ShotLookPanel"));
			static bool bLookOpened = false;
			if (bShotLookPanel && !bLookOpened && ShotClock > 6.5f)
				if (AKnightCharacter* K = Cast<AKnightCharacter>(PC ? PC->GetPawn() : nullptr))
				{
					bLookOpened = true;
					K->ToggleSettings();
					if (AKnightHUD* H = Cast<AKnightHUD>(PC->GetHUD())) H->ShotOpenLook();
				}
		}
#endif
		if (bShotDressed && ShotClock > 8.f && ShotClock < 8.1f)
			if (ACharacter* C = Cast<ACharacter>(PC ? PC->GetPawn() : nullptr))
				UE_LOG(LogTemp, Display, TEXT("JEEBWEIGHT MaxWalkSpeed=%.1f"), C->GetCharacterMovement()->MaxWalkSpeed);
		// (JEEBGPU, 2026-11-14: a still's median GPU and whole-frame time from 4.5 to 8.8 s, after the view has moved and before the
		// screenshot's hitch, so a before/after frame-cost check needs no profiler: compare runs of the same view in the same copy)
		if (ShotMove.IsEmpty())
		{
			static TArray<float> GpuMs, FrameMs, Draws, Prims;   // (draws and triangles drawn per frame: GNumDrawCallsRHI, 2026-11-14)
			static bool bGpuLogged = false;
			if (ShotClock > 4.5f && ShotClock < 8.8f)
			{
				GpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
				FrameMs.Add(DeltaSeconds * 1000.f);
				Draws.Add(float(GNumDrawCallsRHI[0])); Prims.Add(float(GNumPrimitivesDrawnRHI[0]));
			}
			else if (ShotClock >= 8.8f && !bGpuLogged && GpuMs.Num() > 0)
			{
				bGpuLogged = true;
				GpuMs.Sort(); FrameMs.Sort(); Draws.Sort(); Prims.Sort();
				UE_LOG(LogTemp, Display, TEXT("JEEBGPU gpu %.2f ms, frame %.2f ms, draws %.0f, triangles %.0f (medians of %d frames)"), GpuMs[GpuMs.Num() / 2], FrameMs[FrameMs.Num() / 2], Draws[Draws.Num() / 2], Prims[Prims.Num() / 2], GpuMs.Num());
			}
		}
		// (-ShotEyes=X_Y_Z_Yaw_Pitch+X_Y_Z_Yaw_Pitch+...: several free-camera stills in one run, <ShotName>_<n>.png, 2 s apart from
		// 9 s on, then quit; TownLab buildings 2026-11-14: one run instead of one per view)
		static TArray<FString> ShotEyes;
		static const bool bEyes = []() { FString V; if (!FParse::Value(FCommandLine::Get(), TEXT("ShotEyes="), V, false)) return false; V.ParseIntoArray(ShotEyes, TEXT("+")); return ShotEyes.Num() > 0; }();
		if (bEyes && PC)
		{
			bShotTaken = true;   // (no single still, and the quit below waits for the last)
			static int32 EyeIdx = -1;
			static ACameraActor* EyeCam = nullptr;
			static bool EyeFollowOn = false;
			static FVector EyeFollowOffset = FVector::ZeroVector;
			static int32 ShotIdx = -1;
			static uint64 EyeMovedFrame = 0;
			// (-ShotEyesStart / -ShotEyesGap: when the first eye goes and how long each stays; 2 and 8 keep one eye through JEEBGPU's 4.5-8.8 s)
			static float EyeStart = 7.f, EyeGap = 2.f;
			static const bool bEyeTimes = []() { FParse::Value(FCommandLine::Get(), TEXT("ShotEyesStart="), EyeStart); FParse::Value(FCommandLine::Get(), TEXT("ShotEyesGap="), EyeGap); EyeGap = FMath::Max(EyeGap, 1.6f); return true; }();
			(void)bEyeTimes;
			const int32 Want = ShotClock < EyeStart ? -1 : FMath::FloorToInt((ShotClock - EyeStart) / EyeGap);
			// (JEEBEYE, foliage 2026-11-14: each eye's medians of frame, game, render thread, GPU, draws and triangles, from 2 s after the move
			// to the end of its turn, so one run measures many spots; -ShotEyesNoPics takes no pictures)
			static TArray<float> EF, EGm, ER, EGpu, ED, EP;
			static float EyeSunBase = -1.f;
			static const bool bNoPics = FParse::Param(FCommandLine::Get(), TEXT("ShotEyesNoPics"));
			const float InEye = ShotClock - EyeStart - EyeGap * EyeIdx;
			if (EyeIdx >= 0 && EyeIdx < ShotEyes.Num() && InEye > 2.0f && InEye < EyeGap - 0.15f)
			{
				EF.Add(DeltaSeconds * 1000.f); EGm.Add(FPlatformTime::ToMilliseconds(GGameThreadTime)); ER.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
				EGpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())); ED.Add(float(GNumDrawCallsRHI[0])); EP.Add(float(GNumPrimitivesDrawnRHI[0]));
			}
			if (Want > EyeIdx && EyeIdx >= 0 && EF.Num() > 0)
			{
				if (FParse::Param(FCommandLine::Get(), TEXT("ShotCensus")) && EyeCam) JeebCensus(GetWorld(), EyeCam->GetActorLocation());
				auto Med = [](TArray<float>& A) { A.Sort(); return A[A.Num() / 2]; };
				UE_LOG(LogTemp, Display, TEXT("JEEBEYE %d %s frame %.2f game %.2f render %.2f gpu %.2f draws %.0f tris %.0f (%d frames)"), EyeIdx, EyeIdx < ShotEyes.Num() ? *ShotEyes[EyeIdx] : TEXT("?"),
					Med(EF), Med(EGm), Med(ER), Med(EGpu), Med(ED), Med(EP), EF.Num());
				EF.Reset(); EGm.Reset(); ER.Reset(); EGpu.Reset(); ED.Reset(); EP.Reset();
			}
			// (mask 32: the sun creeps on every frame, as in play: a frozen sun lets the cached sun shadows skip redrawing what stands still,
			// which makes shadows look almost free in a test still)
			if (EyeSunBase >= 0.f) { static uint32 Tick32 = 0; ADayNight::FixedPhase = EyeSunBase + 0.00004f * float(++Tick32 % 64); }
			if (EyeCam && EyeFollowOn) if (const APawn* Me = PC->GetPawn()) EyeCam->SetActorLocation(Me->GetActorLocation() + EyeFollowOffset);   // (a close-up keeps up with him: jeeb.Test.Walk)
			// (water ghost check, 2026-11-17: -ShotEyesMove=<yaw deg/s>_<sideways cm/s>_<forward cm/s> keeps every eye's camera turning and
			// sliding, as a player's camera does, and -ShotEyesFilm=<from s>_<frames> films that many frames in a row from that time into
			// each eye, <ShotName>_<eye>_<NNN>.png; with -benchmark -fps=N every frame moves the camera by the same step)
			static FVector EyeMove = FVector::ZeroVector;
			static const bool bEyeMove = []() { FString V; TArray<FString> P; if (!FParse::Value(FCommandLine::Get(), TEXT("ShotEyesMove="), V, false)) return false; V.ParseIntoArray(P, TEXT("_")); for (int32 i = 0; i < FMath::Min(P.Num(), 3); ++i) EyeMove[i] = FCString::Atof(*P[i]); return true; }();
			if (bEyeMove && EyeCam && EyeIdx >= 0 && EyeIdx < ShotEyes.Num() && GFrameCounter > EyeMovedFrame)
			{
				FRotator R = EyeCam->GetActorRotation();
				R.Yaw += EyeMove.X * DeltaSeconds;
				const FVector Fw = FRotator(0.f, R.Yaw, 0.f).Vector(), Rt = FRotator(0.f, R.Yaw + 90.f, 0.f).Vector();
				EyeCam->SetActorLocationAndRotation(EyeCam->GetActorLocation() + (Rt * EyeMove.Y + Fw * EyeMove.Z) * DeltaSeconds, R);
			}
			static float FilmFrom = -1.f; static int32 FilmFrames = 0;
			static const bool bFilm = []() { FString V; TArray<FString> P; if (!FParse::Value(FCommandLine::Get(), TEXT("ShotEyesFilm="), V, false)) return false; V.ParseIntoArray(P, TEXT("_")); if (P.Num() < 2) return false; FilmFrom = FCString::Atof(*P[0]); FilmFrames = FCString::Atoi(*P[1]); return true; }();
			static int32 FilmEye = -1, FilmIdx = 0;
			if (bFilm && EyeIdx >= 0 && EyeIdx < ShotEyes.Num() && ShotClock - EyeStart - EyeGap * EyeIdx > FilmFrom)
			{
				// (-ShotEyesFilmEvery=N, 2026-11-24: only every Nth frame is kept, for a frame sheet of a move instead of a smear film)
				static int32 FilmEvery = 1, FilmTick = 0;
				static const bool bFilmEvery = FParse::Value(FCommandLine::Get(), TEXT("ShotEyesFilmEvery="), FilmEvery);
				(void)bFilmEvery;
				if (FilmEye != EyeIdx) { FilmEye = EyeIdx; FilmIdx = 0; FilmTick = 0; }
				if ((FilmTick++ % FMath::Max(FilmEvery, 1)) == 0 && FilmIdx < FilmFrames)
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%d_%03d.png"), *ShotName, EyeIdx, FilmIdx++), false, false);
			}
			if (!bNoPics && EyeIdx >= 0 && EyeIdx < ShotEyes.Num() && ShotIdx < EyeIdx && ShotClock - EyeStart - EyeGap * EyeIdx > 1.4f && GFrameCounter > EyeMovedFrame + 30)   // (1.4 s and 30 frames after the move: settled, even after a long frame regrowing the grass)
			{
				ShotIdx = EyeIdx;
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%d.png"), *ShotName, EyeIdx), true, false);
			}
			// (-ShotEyesFrames=N, cloud blinking 2026-11-17: N consecutive frames per eye, <ShotName>_<eye>_<nnn>.png, from the same settled
			// moment as the still, for flicker that only shows from frame to frame; eye mask 2048 pans the eye at -ShotEyesPan= deg/s (20)
			// from 1 s into its turn, so a film shows a turning camera as well as a still one)
			static int32 CloudFilmFrames = 0;
			static const bool bCloudFilm = FParse::Value(FCommandLine::Get(), TEXT("ShotEyesFrames="), CloudFilmFrames) && CloudFilmFrames > 0;
			static float FilmPan = 20.f;
			static const bool bFilmPanRead = FParse::Value(FCommandLine::Get(), TEXT("ShotEyesPan="), FilmPan);
			(void)bFilmPanRead;
			static int32 CloudFilmEye = -1, CloudFilmIdx = 0;
			static bool bPanEye = false;
			if (bCloudFilm && EyeCam && EyeIdx >= 0 && EyeIdx < ShotEyes.Num())
			{
				if (bPanEye && InEye > 1.0f) EyeCam->AddActorWorldRotation(FRotator(0.f, FilmPan * DeltaSeconds, 0.f));
				if (CloudFilmEye != EyeIdx && InEye > 1.4f && GFrameCounter > EyeMovedFrame + 30) { CloudFilmEye = EyeIdx; CloudFilmIdx = 0; }
				if (CloudFilmEye == EyeIdx && CloudFilmIdx < CloudFilmFrames)
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%d_%03d.png"), *ShotName, EyeIdx, CloudFilmIdx++), false, false);
			}
			if (Want > EyeIdx)
			{
				EyeIdx = Want;
				EyeMovedFrame = GFrameCounter;
				TArray<FString> P;
				if (EyeIdx < ShotEyes.Num()) ShotEyes[EyeIdx].ParseIntoArray(P, TEXT("_"));
				if (P.Num() >= 5)
				{
					// (optional 6th: the sun's phase there, 0 noon, 0.5 the low sun; 7th: a test mask, see JeebFoliageMask)
					if (P.Num() >= 6) ADayNight::FixedPhase = FCString::Atof(*P[5]);
					// (8th, 2026-11-15: the meadow's grass for this eye, jeeb.Grass.Pack 0 ours, 1 Grass Library, 2 Open World Foliage)
					if (P.Num() >= 8 && FCString::Atoi(*P[7]) >= 0)   // (-1: leave it)
						if (IConsoleVariable* Pack = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Grass.Pack")))
							Pack->Set(FCString::Atoi(*P[7]), ECVF_SetByConsole);
					// (9th, shadow check 2026-11-15: console commands for this eye, ';' between commands and '~' for a space, e.g.
					// r.Shadow.FilterMethod~0;r.ScreenPercentage~100; they stay set for later eyes, so each eye names every toggle it relies on)
					if (P.Num() >= 9)
					{
						TArray<FString> Cmds; P[8].Replace(TEXT("~"), TEXT(" ")).ParseIntoArray(Cmds, TEXT(";"));
						for (const FString& Cmd : Cmds) { GEngine->Exec(GetWorld(), *Cmd); UE_LOG(LogTemp, Display, TEXT("JEEBEYECMD %d %s"), EyeIdx, *Cmd); }
					}
					JeebFoliageMask(GetWorld(), P.Num() >= 7 ? FCString::Atoi(*P[6]) : 0);
					bPanEye = P.Num() >= 7 && (FCString::Atoi(*P[6]) & 2048);
					EyeSunBase = ((P.Num() >= 7 ? FCString::Atoi(*P[6]) : 0) & 32) ? ADayNight::FixedPhase : -1.f;
					const float Ex = FCString::Atof(*P[0]), Ey = FCString::Atof(*P[1]);   // (Z: above the ground there, or above the floor in MoveLab)
					FVector L(Ex, Ey, FCString::Atof(*P[2]) + (GetWorld()->GetMapName().Contains(TEXT("MoveLab")) ? JeebTerrain::HeightAt(0.f, 0.f) : JeebTerrain::HeightAt(Ex, Ey)));
					if (P[2].StartsWith(TEXT("A"))) L.Z = FCString::Atof(*P[2].Mid(1));   // (2026-11-26: A<z> is an absolute height, for eyes inside a cave under the hill)
					const FRotator R(FCString::Atof(*P[4]), FCString::Atof(*P[3]), 0.f);
					static const bool bKeepPawn = FCString::Strifind(FCommandLine::Get(), TEXT("WalkInTour")) != nullptr;   // (-WalkInTour walks him itself: the eyes only watch, 2026-12-11)
					if (APawn* Me = bKeepPawn ? nullptr : PC->GetPawn())   // (he stands under the eye, hidden, so the grass grows round the view as round a player there)
					{
						// (mask 1024, 2026-11-15: he stands in view instead, 3.5 m ahead of the eye with his back to it, for a third-person look)
						const bool bShow = P.Num() >= 7 && (FCString::Atoi(*P[6]) & 1024);
						// (9th and 10th, 2026-11-15: he turns that many degrees from the eye's way (0 his back to it, 180 facing it, 90 his right side to it),
						// and stands that many cm ahead (350); for close-ups of his gear)
						const float Turn = P.Num() >= 9 ? FCString::Atof(*P[8]) : 0.f;
						const float Ahead = P.Num() >= 10 ? FCString::Atof(*P[9]) : 350.f;
						const FVector Fw = FRotator(0.f, R.Yaw, 0.f).Vector();
						const float Ax = bShow ? Ex + Fw.X * Ahead : Ex, Ay = bShow ? Ey + Fw.Y * Ahead : Ey;
						Me->SetActorHiddenInGame(!bShow);
						float Gz = GetWorld()->GetMapName().Contains(TEXT("MoveLab")) ? L.Z - FCString::Atof(*P[2]) : JeebTerrain::HeightAt(Ax, Ay);
						const bool bAbs = P[2].StartsWith(TEXT("A"));
						if (bAbs)   // (2026-11-27, agent light: an absolute eye inside a cave: he stands on the floor under it, found by a trace, not on the hill above)
						{
							FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(EyeFloor), false, Me);
							Gz = GetWorld()->LineTraceSingleByChannel(Hit, FVector(Ax, Ay, L.Z + 30.f), FVector(Ax, Ay, L.Z - 2000.f), ECC_Visibility, Q) ? Hit.ImpactPoint.Z : L.Z - 170.f;
						}
						if (bShow && P.Num() >= 10 && !bAbs) L.Z = Gz + FCString::Atof(*P[2]);   // (a close-up: the eye's height is above his ground, not its own)
						Me->SetActorLocation(FVector(Ax, Ay, Gz + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
						EyeFollowOn = bShow && P.Num() >= 10;
						EyeFollowOffset = L - Me->GetActorLocation();
						if (bShow)
						{
							const FRotator Face(0.f, R.Yaw + Turn, 0.f);
							Me->SetActorRotation(Face);
							ShotRot.Yaw = Face.Yaw;   // (the control rotation, set every frame above, agrees, so he doesn't turn back)
							if (AController* Ctl = Me->GetController()) Ctl->SetControlRotation(Face);
							if (AKnightCharacter* K = Cast<AKnightCharacter>(Me)) K->ShotFaceYaw = Face.Yaw;
						}
					}
					ShotEyesSet(PC, EyeIdx);
					if (!EyeCam) EyeCam = GetWorld()->SpawnActor<ACameraActor>(L, R);
					if (EyeCam)
					{
						EyeCam->SetActorLocationAndRotation(L, R);
						float Fov = 70.f;
						FParse::Value(FCommandLine::Get(), TEXT("ShotFov="), Fov);
						EyeCam->GetCameraComponent()->SetFieldOfView(Fov);
						EyeCam->GetCameraComponent()->bConstrainAspectRatio = false;
						PC->SetViewTarget(EyeCam);
						if (PC->GetHUD() && !FParse::Param(FCommandLine::Get(), TEXT("ShotEyesHud"))) PC->GetHUD()->bShowHUD = false;   // (-ShotEyesHud: keep the HUD, for HUD pictures)
					}
				}
			}
			if (EyeIdx > ShotEyes.Num()) PC->ConsoleCommand(TEXT("quit"));
		}
		else if (ShotMove.IsEmpty() && ShotClock > 9.f && !bShotTaken && !FCString::Strifind(FCommandLine::Get(), TEXT("LabTour")))
		{
			bShotTaken = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / (ShotName + TEXT(".png")), true, false);
		}
		if (ShotMove.IsEmpty() && ShotClock > 11.f && PC && !bEyes && !FCString::Strifind(FCommandLine::Get(), TEXT("WalkInTour")) && !FParse::Param(FCommandLine::Get(), TEXT("BridgeWalkTest")) && !FCString::Strifind(FCommandLine::Get(), TEXT("BroomShot=tilt")) && !FParse::Param(FCommandLine::Get(), TEXT("JeebStealthTest")) && !FParse::Param(FCommandLine::Get(), TEXT("OpenHouseWalk")) && !FParse::Param(FCommandLine::Get(), TEXT("LootShot")) && !FParse::Param(FCommandLine::Get(), TEXT("ShotUI")) && !FParse::Param(FCommandLine::Get(), TEXT("ShotQuestHUD")) && !FParse::Param(FCommandLine::Get(), TEXT("ShotProgress")) && !FParse::Param(FCommandLine::Get(), TEXT("ShotDeeds")) && !FParse::Param(FCommandLine::Get(), TEXT("ShotLevelFx")) && !FCString::Strifind(FCommandLine::Get(), TEXT("LabTour")) && !FCString::Strifind(FCommandLine::Get(), TEXT("DeepWalk=")) && !FCString::Strifind(FCommandLine::Get(), TEXT("MapWalk=")) && !FParse::Param(FCommandLine::Get(), TEXT("SilverRoadWalk")))   // (TownLab's tour quits by itself)   // (a film quits by its own clock, above, so a long -ShotSeconds is not cut off)
		{
			UE_LOG(LogTemp, Log, TEXT("JEEBSUN phase %.3f after %.1f s"), ADayNight::Phase, ShotClock);   // (how far the sun went: phase 1 is a whole loop)
			if (const APawn* Me = PC->GetPawn()) UE_LOG(LogTemp, Log, TEXT("JEEBSHOT knight at %.1f %.1f %.1f"), Me->GetActorLocation().X, Me->GetActorLocation().Y, Me->GetActorLocation().Z);   // (where -ShotAt left him, e.g. how close walls let him stand)
			PC->ConsoleCommand(TEXT("quit"));
		}
	}

	if (!FogActor.IsValid()) return;
	APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P) return;
	const FVector L = P->GetActorLocation();
	const float Woods = FMath::Clamp((JeebTerrain::WoodsDensity(L.X, L.Y) - 0.45f) / 0.4f, 0.f, 1.f);
	const float Grave = 1.f - FMath::Clamp(FVector2D::Distance(FVector2D(L.X, L.Y), FVector2D(JeebTerrain::GraveyardPos())) / 1100.f, 0.f, 1.f);
	const float Target = 0.010f + 0.007f * Woods + 0.016f * Grave;
	FogNow = FMath::FInterpTo(FogNow, Target, DeltaSeconds, 0.6f);
	static IConsoleVariable* BlackSky = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Sky.Black"));
	static IConsoleVariable* BlackFog = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Sky.BlackFog"));
	// (LOW graphics' black sky: thicker haze over the far land, DayNight.cpp. 2026-11-28: the full thickness straight from the first
	// frames crashed the engine every time (SkeletalRenderGPUSkin.cpp:336 "Index == 1", morph buffers); 4x from the start and easing up
	// to the full thickness from 5 s on ran clean, so it eases in over 5-10 s after LOW comes on)
	static float LowFogClock = 0.f;
	const bool bLowSky = BlackSky && BlackSky->GetInt() != 0 && BlackFog;
	LowFogClock = bLowSky ? LowFogClock + DeltaSeconds : 0.f;
	const float LowFogFull = bLowSky ? FMath::Max(0.f, BlackFog->GetFloat()) : 1.f;
	const float LowFog = bLowSky ? FMath::Lerp(FMath::Min(LowFogFull, 4.f), LowFogFull, FMath::Clamp((LowFogClock - 5.f) / 5.f, 0.f, 1.f)) : 1.f;
	// (2026-12-07, agent lights: from 200 m up the land was a white wall.) The haze from Silver Point's height up mixed its density in a
	// straight line, 0.15 of the way to the storm's: ten times the valley haze, and with its fog laid even it whited out the whole view down.
	// It mixes in orders of magnitude now (0.15: about twice the valley haze, laid even), so far land fades out past a kilometre or two
	// but the valleys below still show. Storm and summit fog as before. jeeb.Weather.HighHaze tries other strengths live.
	const float BaseFog = FogNow * FogScale * LowFog, StormFog = JeebTune::V().FogDensity;
	const float HazeFog = AOpenWorld::HighHazeNow > 0.f ? BaseFog * FMath::Pow(FMath::Max(StormFog, BaseFog) / FMath::Max(BaseFog, 1.0e-4f), AOpenWorld::HighHazeNow) : 0.f;
	FogActor->GetComponent()->SetFogDensity(FMath::Max(HazeFog, FMath::Lerp(BaseFog, StormFog, FMath::Max(ADayNight::Storm, 0.7f * AOpenWorld::SilverMistNow))) * (1.f - 0.92f * ACaves::CameraInside));   // (2026-11-28: almost none inside a cave: the Deeps showed the storm's haze down their passages)   // (and Silver Point's summit fog, 2026-11-28)   // (a mountain-top snowstorm: thick fog, ADayNight::Storm)
}
