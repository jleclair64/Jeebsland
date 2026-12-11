#include "OpenWorldActor.h"
#include "Caves.h"
#include "Broom.h"
#include "OpenWorld.h"
#include "SilverPoint.h"
#include "RoadHouses.h"
#include "SilverClock.h"
#include "HouseInterior.h"
#include "Npc.h"
#include "Engine/OverlapResult.h"
#include "Terrain.h"
#include "WorldTerrain.h"
#include "ProceduralMeshComponent.h"
#include "TownLabSwaps.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "DayNight.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"
#include "JeebTuning.h"
#include "UObject/UObjectIterator.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "WorldMap.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

float AOpenWorld::SnowNow = 0.f;
float AOpenWorld::StormNow = 0.f;
float AOpenWorld::SilverMistNow = 0.f;
float AOpenWorld::HighHazeNow = 0.f;
float AOpenWorld::HighHazeAlt = 0.f;

namespace
{
	TAutoConsoleVariable<float> CVarSnowForce(TEXT("jeeb.Weather.Force"), -1.f, TEXT("The mountain-top weather on this machine: -1 the shared weather (one per game day: a snowstorm or blue skies), 0 always blue skies, 1 always a snowstorm (anything between: that share). Looks only; the storm shows only above the storm height (Tuning.ini [Weather])."));
	TAutoConsoleVariable<float> CVarSilverFog(TEXT("jeeb.Silver.Fog"), 1.f, TEXT("Silver Point summit fog strength when its fog comes (1 as built, 0 none; live, looks only)"));
	TAutoConsoleVariable<float> CVarSilverForce(TEXT("jeeb.Silver.Weather"), -1.f, TEXT("Test: Silver Point summit weather, -1 the shared schedule, 0 clear, 1 fog, 2 snowfall"));
	TAutoConsoleVariable<float> CVarHighHaze(TEXT("jeeb.Weather.HighHaze"), -1.f, TEXT("The always-on haze from Silver Point's height up: -1 Tuning.ini [Weather] HighHaze, else that strength (0 none; 0.15 as tuned; its density is mixed in orders of magnitude from the valley haze to the storm's, 2026-12-07). Live, looks only."));
	TAutoConsoleVariable<float> CVarSnowAmount(TEXT("jeeb.Snow.Amount"), 1.f, TEXT("How many flakes fall when it snows (1 as built: about 3000 round the camera on the peaks; 0 none, 1.4 at most)"));
	TAutoConsoleVariable<float> CVarSnowSize(TEXT("jeeb.Snow.Size"), 1.8f, TEXT("Flake size (1.8 as built: 2.3 to 5 cm)"));

	TAutoConsoleVariable<float> CVarCandles(TEXT("jeeb.Candles"), 1.f, TEXT("The floating candles over Silver Point: 0 hides them, 1 as built (60; a looks-only switch)."));
	TAutoConsoleVariable<float> CVarCandleLight(TEXT("jeeb.Candles.Light"), 1.f, TEXT("The floating candles: strength of the few real lights on the candles nearest you (0 none)."));
	TAutoConsoleVariable<float> CVarCandleGlow(TEXT("jeeb.Candles.Glow"), 1.f, TEXT("The floating candles: brightness of the flames and halos (0 hides them)."));
	TAutoConsoleVariable<float> CVarCandleBy(TEXT("jeeb.Candles.Day"), 0.5f, TEXT("The floating candles: how bright the flames are in full daylight, against 1 at night."));
	constexpr int32 NumCandles = 60;
	constexpr int32 NumCandleLights = 6;
	constexpr float CandleSeeReach = 25000.f;   // (cm from the site's middle past which the candles are put away)

	constexpr int32 NumFlakes = 4400;          // (jeeb.Snow.Amount 1.4 shows them all)
	constexpr float BoxR = 1500.f;             // the flakes' box: 30 m square round a spot 5 m ahead of the camera,
	constexpr float BoxBelow = 500.f, BoxAbove = 1100.f;   // from 5 m under it to 11 m over it
	const FVector Wind(55.f, 24.f, 0.f);       // cm/s: a light steady drift

	// under a town roof (flakes are left out there, so it never snows indoors)
	bool UnderRoof(float X, float Y)
	{
		const FVector2D P(X, Y);
		if (JeebOakHill::Enabled() && JeebOakHill::InBox(X, Y) && JeebOakHill::OnBuilding(X, Y)) return true;
		if (JeebSteele::InBox(X, Y) && JeebSteele::OnBuilding(X, Y)) return true;
		if (JeebSilver::OnBuilding(X, Y)) return true;   // (Silver Point, 2026-11-26)
		if (JeebRoad::OnBuilding(X, Y)) return true;     // (the roadside houses, 2026-11-28)
		if (FMath::Abs(X) < 9000.f && FMath::Abs(Y) < 9000.f)
		{
			for (const FVector2D& S : JeebTerrain::HutSites()) if (FVector2D::DistSquared(P, S) < 480.f * 480.f) return true;
			for (const JeebTerrain::FHutDef& H : JeebTerrain::VillageHuts()) if (FVector2D::DistSquared(P, H.Pos) < 480.f * 480.f) return true;
			if (FVector2D::DistSquared(P, FVector2D(JeebTerrain::CottagePos().X, JeebTerrain::CottagePos().Y)) < 480.f * 480.f) return true;
		}
		return false;
	}
}

AOpenWorld::AOpenWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Static);   // (2026-12-09: its fixed pieces (walls, rocks, town names) are Static; a Movable root made the editor log 723 "is not static, cannot attach" warnings and leave them unattached. The actor never moves)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Plane.Plane"));   // (soft round flakes: camera-facing quads with M_Snowflake, 2026-11-26; they were cubes)
	Flakes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SnowFlakes"));
	Flakes->SetupAttachment(Root);
	Flakes->SetMobility(EComponentMobility::Movable);   // (the snowflakes follow the camera)
	Flakes->SetStaticMesh(Cube.Object);
	Flakes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flakes->SetCanEverAffectNavigation(false);
	Flakes->SetCastShadow(false);
	Flakes->bAffectDistanceFieldLighting = false;
	Rand.Initialize(4242);
}

// (2026-12-06, owner: "This house isn't sitting on flat ground") every building in the world, whoever placed it (Oak Hill, Steele Creek,
// Silver Point, the roadside and placeholder houses, the church): its base's corners and sides, 15% in from its mesh's box (past the
// eaves), against the drawn ground. Over 15 cm floating (with no foundation under that spot reaching the ground) or 15 cm sunk is logged
// JEEBHOUSECHECK BAD; then a summary. Runs once, 8 s into play, on every machine (a server reads the solids' meshes, a player the drawn ones).
static void JeebCheckBuildings(UWorld* World)
{
	if (!World) return;
	const bool bServer = World->GetNetMode() == NM_DedicatedServer;
	TArray<FTransform> Founds;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		if (It->GetWorld() == World && It->ComponentHasTag(FName(TEXT("JeebFoundation")))) Founds.Add(It->GetComponentTransform());
	if (FParse::Param(FCommandLine::Get(), TEXT("JeebShot"))) for (const FTransform& F : Founds) UE_LOG(LogTemp, Log, TEXT("JEEBFOUND foundation at %.0f %.0f %.0f"), F.GetLocation().X, F.GetLocation().Y, F.GetLocation().Z);   // (test pictures: where the stepped rubble stands)
	int32 Count = 0, Bad = 0; float WorstUp = 0.f, WorstDown = 0.f;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMeshComponent* C = *It;
		if (C->GetWorld() != World || !C->GetStaticMesh() || C->ComponentHasTag(FName(TEXT("JeebFoundation")))) continue;
		const FString Path = C->GetStaticMesh()->GetPathName(), Name = C->GetStaticMesh()->GetName();
		const bool bBuilding = (Name.StartsWith(TEXT("SM_TL_")) && !Name.StartsWith(TEXT("SM_TL_Boulder")) && !Name.Contains(TEXT("Palisade"))) || Path.StartsWith(TEXT("/Game/Buildings/"));
		if (!bBuilding || Name.EndsWith(TEXT("_Col")) != bServer) continue;
		TArray<FTransform> Xs;
		if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(C)) { for (int32 i = 0; i < I->GetInstanceCount(); ++i) { FTransform T; I->GetInstanceTransform(i, T, true); Xs.Add(T); } }
		else Xs.Add(C->GetComponentTransform());
		const FBox B = C->GetStaticMesh()->GetBoundingBox();
		const FVector Sz = B.GetSize();
		const float Zb = FMath::Clamp(0.f, float(B.Min.Z), float(B.Max.Z));
		for (const FTransform& T : Xs)
		{
			++Count;
			float Up = 0.f, Down = 0.f;
			for (int32 a = 0; a <= 2; ++a) for (int32 b = 0; b <= 2; ++b)
			{
				if (a == 1 && b == 1) continue;
				const FVector L(B.Min.X + Sz.X * (0.15f + 0.35f * a), B.Min.Y + Sz.Y * (0.15f + 0.35f * b), Zb);
				const FVector P = T.TransformPosition(L);
				const float G = JeebTerrain::DrawnHeight(float(P.X), float(P.Y));
				float Base = float(P.Z);
				for (const FTransform& F : Founds)
				{
					const FVector Lf = F.InverseTransformPosition(P);
					if (FMath::Abs(Lf.X) <= 50.f && FMath::Abs(Lf.Y) <= 50.f) Base = FMath::Min(Base, float(F.TransformPosition(FVector(0.f, 0.f, -50.f)).Z));
				}
				Up = FMath::Max(Up, Base - G); Down = FMath::Max(Down, G - float(P.Z));
			}
			WorstUp = FMath::Max(WorstUp, Up); WorstDown = FMath::Max(WorstDown, Down);
			if (Up > 15.f || Down > 15.f)
			{
				++Bad;
				UE_LOG(LogTemp, Warning, TEXT("JEEBHOUSECHECK BAD %s at %.0f %.0f %.0f: base up to %.0f cm over the ground, up to %.0f cm under it (%s)"), *Name, T.GetLocation().X, T.GetLocation().Y, T.GetLocation().Z, Up, Down, *C->GetOwner()->GetClass()->GetName());
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBHOUSECHECK %d buildings checked, %d off the ground by over 15 cm; worst floating %.0f cm, worst sunk %.0f cm (%d foundations)"), Count, Bad, WorstUp, WorstDown, Founds.Num());
}


// (2026-12-06, towns polish) people standing in walls or props: every ANpc's capsule, shrunk a little and lifted 40 cm off its feet (so
// the ground under it never counts), against everything solid to a walker. Logged JEEBNPCCHECK BAD <who> at <where> in <mesh> (<owner>),
// then a summary. Runs at several moments (folk walk their rounds), on any machine; a dedicated server reads the solids' meshes.
static void JeebCheckPeople(UWorld* World, int32 Pass)
{
	if (!World) return;
	int32 Count = 0, Bad = 0;
	for (TActorIterator<ANpc> It(World); It; ++It)
	{
		ANpc* N = *It;
		UCapsuleComponent* Cap = N->FindComponentByClass<UCapsuleComponent>();
		if (!Cap) continue;
		++Count;
		const float R = Cap->GetScaledCapsuleRadius() * 0.75f, H = Cap->GetScaledCapsuleHalfHeight();
		const FVector Feet = Cap->GetComponentLocation() - FVector(0.f, 0.f, H);
		const float Half = FMath::Max(H - 20.f, R + 1.f);
		const FVector Mid = Feet + FVector(0.f, 0.f, 40.f + Half);
		TArray<FOverlapResult> Hits;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebNpcCheck), false, N);
		World->OverlapMultiByObjectType(Hits, Mid, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllStaticObjects), FCollisionShape::MakeCapsule(R, Half), Q);
		for (const FOverlapResult& O : Hits)
		{
			UPrimitiveComponent* C = O.GetComponent();
			if (!C || C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block) continue;
			AActor* Ow = C->GetOwner();
			if (Ow && (Ow->IsA<APawn>() || Ow->IsA<ANpc>())) continue;
			const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
			const FString What = S && S->GetStaticMesh() ? S->GetStaticMesh()->GetName() : C->GetName();
			// (a keeper behind a stall's counter stands inside the stall's one solid box on purpose: counted apart, not as a fault)
			if (What.Contains(TEXT("Stall")) && N->OffersTrade()) { UE_LOG(LogTemp, Log, TEXT("JEEBNPCCHECK keeper %s inside %s (behind its counter, expected)"), *N->GetNpcName(), *What); break; }
			++Bad;
			UE_LOG(LogTemp, Warning, TEXT("JEEBNPCCHECK BAD pass %d: %s at %.0f %.0f %.0f stands in %s (%s)"), Pass, *N->GetNpcName(), Feet.X, Feet.Y, Feet.Z, *What, Ow ? *Ow->GetClass()->GetName() : TEXT("?"));
			break;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBNPCCHECK pass %d: %d people checked, %d in something solid"), Pass, Count, Bad);
}

void AOpenWorld::BeginPlay()
{
	Super::BeginPlay();
	if (!GetActorLocation().IsNearlyZero()) SetActorLocation(FVector::ZeroVector);   // (its root is Static: moving it after spawning would warn; it is spawned at the origin)
	BuildHouses();
	{ FTimerHandle H; GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { JeebCheckBuildings(GetWorld()); }), 8.f, false); }
	if (FParse::Param(FCommandLine::Get(), TEXT("NpcCheck"))) for (int32 k = 0; k < 6; ++k) { FTimerHandle H; GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, k]() { JeebCheckPeople(GetWorld(), k); }), 12.f + 25.f * k, false); }   // (towns polish: -NpcCheck, JEEBNPCCHECK)
	// (the broom stall on the plaza went 2026-11-27: the wizard's shop is at the broom shop now, JeebBroom::StallSpot)
	BuildSilverGround();
	if (IsNetMode(NM_DedicatedServer)) return;   // (no snow to draw on a server)
	BuildSilverLadders();
	BuildCandles();
	UMaterialInterface* FlakeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Snowflake.M_Snowflake"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (!FlakeMat) UE_LOG(LogTemp, Warning, TEXT("JEEBSNOW M_Snowflake missing (run Tools/BuildSnowflake.ps1): flakes fall back to plain squares"));
	if (UMaterialInterface* Base = FlakeMat ? FlakeMat : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color")))
		if (UMaterialInstanceDynamic* M = Flakes->CreateDynamicMaterialInstance(0, Base)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.5f, 1.52f, 1.58f));
	TArray<FTransform> X;
	Flake.SetNum(NumFlakes); NewT.SetNum(NumFlakes); PrevT.SetNum(NumFlakes); Seen.SetNumZeroed(NumFlakes);
	for (int32 i = 0; i < NumFlakes; ++i)
	{
		FFlake& F = Flake[i];
		F.Pos = FVector(Rand.FRandRange(-BoxR, BoxR), Rand.FRandRange(-BoxR, BoxR), Rand.FRandRange(-BoxBelow, BoxAbove));
		F.Fall = Rand.FRandRange(90.f, 170.f);
		F.Phase = Rand.FRandRange(0.f, 6.28f);
		F.Size = Rand.FRandRange(0.013f, 0.028f);
		F.Spin = Rand.FRandRange(0.5f, 1.6f);
		F.bUnderRoof = false;
		X.Add(FTransform(FQuat::Identity, FVector(0.f, 0.f, -100000.f), FVector(0.001f)));
		NewT[i] = PrevT[i] = X.Last();
	}
	Flakes->AddInstances(X, false, true, false);
	Flakes->SetHasPerInstancePrevTransforms(true);   // motion vectors for TSR: no ghost trails
	SetActorTickEnabled(true);
}

// A placeholder house at each town still to be built: the rebuilt Oak Hill house and its collision model (Steele Creek's houses are the
// same pair), on the site's level ground, its door toward the middle of the site
void AOpenWorld::BuildHouses()
{
	const JeebOakHill::FModel* HouseModel = JeebOakHill::FindModel(TEXT("OakHillHouse"));
	const TCHAR* MeshPath = nullptr;
	for (const JeebTownLab::FLabSwap& S : JeebTownLab::ModelSwaps) if (FCString::Strcmp(S.Model, TEXT("OakHillHouse")) == 0) MeshPath = S.Mesh;
	if (!HouseModel || !MeshPath) { UE_LOG(LogTemp, Warning, TEXT("JEEBOPEN no house model: the town sites stay empty")); return; }
	const bool bServer = IsNetMode(NM_DedicatedServer);
	struct FKit { const JeebOakHill::FModel* Model = nullptr; UStaticMesh* Mesh = nullptr; UInstancedStaticMeshComponent* Solid = nullptr; };
	auto Load = [&](const JeebOakHill::FModel* M, const FString& Path) -> FKit
	{
		FKit K; K.Model = M;
		const FString Name = FPaths::GetBaseFilename(Path);
		K.Mesh = bServer ? nullptr : LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, *Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
		UStaticMesh* Col = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s_Col.%s_Col"), *Path, *Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (Col)
		{
			K.Solid = NewObject<UInstancedStaticMeshComponent>(this);
			K.Solid->SetStaticMesh(Col);
			K.Solid->SetupAttachment(GetRootComponent());
			K.Solid->SetMobility(EComponentMobility::Static);
			K.Solid->SetVisibility(false);
			K.Solid->SetHiddenInGame(true);
			K.Solid->SetCastShadow(false);
			K.Solid->SetCollisionProfileName(TEXT("BlockAll"));
			K.Solid->SetCanEverAffectNavigation(false);
			K.Solid->RegisterComponent();
		}
		return K;
	};
	const FKit House = Load(HouseModel, FString(MeshPath));
	uint32 Hash = 2166136261u;
	auto HashIn = [&](float V) { const int32 Q = FMath::RoundToInt(V * 10.f); for (int32 b = 0; b < 4; ++b) { Hash ^= uint32((Q >> (8 * b)) & 0xFF); Hash *= 16777619u; } };
	int32 Placed = 0;
	FTransform LastPut;   // (the last building's drawn transform: a walk-in room is placed in it, AHouseInterior::SpawnWalkIn)
	auto Put = [&](const FKit& K, const FVector2D& At, float Yaw, const TCHAR* What, float ScaleOver = 0.f, float ZOver = -1.0e9f)
	{
		const JeebOakHill::FModel* Model = K.Model;
		UStaticMesh* Mesh = K.Mesh;
		UInstancedStaticMeshComponent* Solid = K.Solid;
		const float Sc = ScaleOver > 0.f ? ScaleOver : Model->Scale;   // (the roadside houses' own scale, 2026-11-28)
		const float ScaleZ = ScaleOver > 0.f ? ScaleOver : Model->ScaleZ > 0.f ? Model->ScaleZ : Model->Scale;
		// (2026-12-06, owner: "This house isn't sitting on flat ground") every house is seated on the drawn ground round its walls, not on
		// the height at its middle: at most SinkMax into the highest ground, and where the ground still falls away below it, a stone
		// foundation from under its floor down into the lowest ground (solid on every machine; pure function of the fixed ground)
		FVector2D WLo(Model->WX0 * Sc, -Model->WY1 * Sc), WHi(Model->WX1 * Sc, -Model->WY0 * Sc);
		// (and the mesh's own box, 15% in from each side as the building check measures it: some models' wall numbers are smaller than the model)
		if (UStaticMesh* Sm = Mesh ? Mesh : Solid ? Solid->GetStaticMesh().Get() : nullptr)
		{
			const FBox Bx = Sm->GetBoundingBox(); const FVector Sz = Bx.GetSize();
			WLo = FVector2D(FMath::Min(WLo.X, float(Bx.Min.X + 0.15f * Sz.X) * Sc), FMath::Min(WLo.Y, float(Bx.Min.Y + 0.15f * Sz.Y) * Sc));
			WHi = FVector2D(FMath::Max(WHi.X, float(Bx.Max.X - 0.15f * Sz.X) * Sc), FMath::Max(WHi.Y, float(Bx.Max.Y - 0.15f * Sz.Y) * Sc));
		}
		const FVector2D Ax(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), Ay(-Ax.Y, Ax.X);
		float GLo = 1.0e9f, GHi = -1.0e9f;
		for (int32 a = 0; a <= 8; ++a) for (int32 b = 0; b <= 8; ++b)
		{
			// (2026-12-06, towns polish: the whole footprint, not just its edge: a rise inside the walls sank one Silver Point home 16 cm)
			const FVector2D W = At + Ax * FMath::Lerp(WLo.X, WHi.X, a / 8.f) + Ay * FMath::Lerp(WLo.Y, WHi.Y, b / 8.f);
			const float G = JeebTerrain::DrawnHeight(W.X, W.Y); GLo = FMath::Min(GLo, G); GHi = FMath::Max(GHi, G);
		}
		constexpr float SinkMax = 12.f;   // (3 cm under the check's 15: the server's collision box and the drawn ground differ by a centimetre or two)
		bool bOldSeat = false;
#if !UE_BUILD_SHIPPING
		bOldSeat = FParse::Param(FCommandLine::Get(), TEXT("OldHouseSeat"));   // (test builds: the old seat, for before-and-after numbers)
#endif
		const float Z = bOldSeat ? (ZOver > -1.0e8f ? ZOver : JeebTerrain::HeightAt(At.X, At.Y)) : FMath::Max(GLo - 3.f, GHi - SinkMax);   // (the roadside houses too: their own seat sank the high side up to 29 cm)
		if (!bOldSeat && Z - GLo > 10.f && WHi.X > WLo.X)
		{
			const float Top = Z + 8.f, Bottom = GLo - 40.f;   // (its top just under the walls' own stone base; its foot well into the ground)
			const FVector2D Mid = (WLo + WHi) * 0.5f, Half = (WHi - WLo) * 0.5f + FVector2D(12.f, 12.f);
			const FVector2D C = At + Ax * Mid.X + Ay * Mid.Y;
			// (2026-12-06b, coordinator: no plain grey box) stepped rubble courses, 55 cm each, every course down a little wider and turned
			// and set off by a hand's width (fixed by the course number and the house's place, so every machine builds the same)
			const int32 Courses = FMath::Max(1, FMath::CeilToInt((Top - Bottom) / 55.f));
			const float Ch = (Top - Bottom) / Courses;
			for (int32 k = 0; k < Courses; ++k)
			{
				const float Seed = FMath::Frac(FMath::Sin(At.X * 0.0131f + At.Y * 0.0077f + k * 1.7f) * 43758.5f);
				const FVector2D Hk = Half + FVector2D(16.f, 16.f) * k + FVector2D(6.f, -6.f) * (Seed - 0.5f);
				const FVector2D Ck = C + (Ax * (Seed - 0.5f) + Ay * (0.5f - FMath::Frac(Seed * 7.3f))) * 10.f * FMath::Min(k, 1);
				const float Zk = Top - Ch * (k + 0.5f);
				const FTransform Fx(FRotator(0.f, Yaw + (k ? (Seed - 0.5f) * 3.f : 0.f), 0.f), FVector(Ck.X, Ck.Y, Zk), FVector(Hk.X / 50.f, Hk.Y / 50.f, (Ch + 4.f) / 100.f));
				UStaticMeshComponent* F = NewObject<UStaticMeshComponent>(this);
				F->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				F->SetupAttachment(GetRootComponent());
				F->SetMobility(EComponentMobility::Static);
				F->SetWorldTransform(Fx);
				F->SetCollisionProfileName(TEXT("BlockAll"));
				F->SetCanEverAffectNavigation(false);
				F->ComponentTags.Add(FName(TEXT("JeebFoundation")));
				if (!bServer) { if (UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Stone.M_Stone"))) F->SetMaterial(0, Stone); }
				else F->SetVisibility(false);
				F->RegisterComponent();
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBHOUSE %s: foundation %.0f cm deep under its low side (ground under its walls %.0f to %.0f, floor %.0f)"), What, Top - Bottom, GLo, GHi, Z);
		}
		const FTransform Xf(FRotator(0.f, Yaw, 0.f), FVector(At.X, At.Y, Z), FVector(Sc, Sc, ScaleZ));
		LastPut = Xf;
		if (Mesh)
		{
			UStaticMeshComponent* B = NewObject<UStaticMeshComponent>(this);
			B->SetStaticMesh(Mesh);
			B->SetupAttachment(GetRootComponent());
			B->SetMobility(EComponentMobility::Static);
			B->SetWorldTransform(Xf);
			B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			B->SetCustomPrimitiveDataFloat(0, FMath::Frac(0.37f * (Placed + 1)));
			// (2026-11-27: the windows light at dusk, as Oak Hill's: one dynamic copy per building material, its Night set from ADayNight::Dusk in Tick)
			// (2026-12-06, towns polish: no snow on Silver Point's roofs) a house standing in the snow gets copies with M_TL_Building's Snow set
			// (up-facing faces, ragged by noise: Tools/roof_snow_material.py), as deep as the ground's snow round it, in quarter steps so
			// buildings share copies. The buildings are Nanite, which draws no overlay material, so the snow is in their own material.
			float SnowAmt = 0.f;
			if (!bServer && !FParse::Param(FCommandLine::Get(), TEXT("NoRoofSnow")))
			{
				const float SnowHere = JeebOpen::Snow(At.X, At.Y, Z, 1.f);
				SnowAmt = FMath::RoundToFloat(FMath::Clamp((SnowHere - 0.1f) / 0.5f, 0.f, 1.f) * 4.f) / 4.f;
				if (SnowAmt > 0.f) UE_LOG(LogTemp, Log, TEXT("JEEBROOFSNOW %s ground snow %.2f, roof snow %.2f"), What, SnowHere, SnowAmt);
			}
			if (!bServer) for (int32 i = 0; i < B->GetNumMaterials(); ++i)
				if (UMaterialInterface* M = B->GetMaterial(i))
				{
					int32 Got = INDEX_NONE;
					for (int32 k = 0; k < GlowMats.Num(); ++k) if (GlowMats[k] == M && GlowSnow[k] == SnowAmt) { Got = k; break; }
					if (Got == INDEX_NONE)
					{
						GlowMats.Add(M); GlowSnow.Add(SnowAmt);
						UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(M, this);
						if (SnowAmt > 0.f) Mid->SetScalarParameterValue(TEXT("Snow"), SnowAmt);
						GlowMids.Add(Mid); GlowBase.Add(Mid->K2_GetScalarParameterValue(TEXT("GlowStrength"))); Got = GlowMids.Num() - 1;
					}
					B->SetMaterial(i, GlowMids[Got]);
				}
			B->RegisterComponent();
		}
		if (Solid) Solid->AddInstance(Xf, true);
		else
		{
			// (no collision model: a box over the walls. Unreal mirrors Blender's Y: the walls run from (WX0, -WY1) to (WX1, -WY0))
			const FVector2D Lo(Model->WX0 * Model->Scale, -Model->WY1 * Model->Scale), Hi(Model->WX1 * Model->Scale, -Model->WY0 * Model->Scale);
			const FVector2D M = (Lo + Hi) * 0.5f, Half = (Hi - Lo) * 0.5f;
			UBoxComponent* Walls = NewObject<UBoxComponent>(this);
			Walls->SetupAttachment(GetRootComponent());
			Walls->SetBoxExtent(FVector(Half.X, Half.Y, 300.f));
			Walls->SetWorldLocationAndRotation(Xf.TransformPositionNoScale(FVector(M.X, M.Y, 300.f)), FRotator(0.f, Yaw, 0.f));
			Walls->SetCollisionProfileName(TEXT("BlockAll"));
			Walls->SetMobility(EComponentMobility::Static);
			Walls->SetCanEverAffectNavigation(false);
			Walls->RegisterComponent();
		}
		// (2026-12-08, agent mouths: the server and the player logged different house hashes for every check although every position matched to the
		// cm. Logged in full precision: x, y, yaw and every pad wall are bit-identical; only Z differs, by up to 0.7 mm, because the seat reads the
		// mesh's own box and the server holds the collision model, a slightly different mesh. Z is a pure function of the ground and the mesh box, so
		// it is left out of the hash)
		HashIn(At.X); HashIn(At.Y); HashIn(Yaw);
		++Placed;
		UE_LOG(LogTemp, Log, TEXT("JEEBOPEN %s at %.0f %.0f %.0f yaw %.0f (%s, %s%s)"), What, At.X, At.Y, Z, Yaw, Model->Name, Solid ? TEXT("its collision model") : TEXT("a box over the walls"), Mesh || bServer ? TEXT("") : TEXT(", NO MESH"));
	};
	// Silver Point (2026-11-26): the wizard village (SilverPoint.h) in place of the placeholder house
	TMap<FString, FKit> SilverKits;
	TSet<FString> SilverOpen;   // (the designs drawn cut open, with a walk-in room)
	auto HasRoomsFor = [](const TCHAR* Kind) { return FCString::Strcmp(Kind, TEXT("Home")) == 0 ? AHouseInterior::HasRoom(TEXT("WizHomeW_A")) : AHouseInterior::HasRoom(*(FString(TEXT("SP_W_")) + Kind)); };
	auto SilverPath = [&](const TCHAR* Kind, const TCHAR* ModelName) -> FString
	{
		const FString Closed = FString::Printf(TEXT("/Game/TownLab/Silver/SM_TL_SP%s"), Kind);
		const FString Open = AHouseInterior::WalkInMesh(ModelName);
		if (Open.IsEmpty() || !HasRoomsFor(Kind)) return Closed;
		const FString Name = FPaths::GetBaseFilename(Open);
		if (!LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s_Col.%s_Col"), *Open, *Name), nullptr, LOAD_Quiet | LOAD_NoWarn))
		{
			UE_LOG(LogTemp, Warning, TEXT("JEEBOPEN %s has a fitted room but no cut-open model %s (Tools/BuildWalkIn.ps1): a step-through room"), ModelName, *Open);
			return Closed;
		}
		SilverOpen.Add(Kind);
		return Open;
	};
	for (const JeebSilver::FPlot& P : JeebSilver::Plots())
	{
		FKit* K = SilverKits.Find(P.Kind);
		if (!K) K = &SilverKits.Add(P.Kind, Load(JeebOakHill::FindModel(P.Model), SilverPath(P.Kind, P.Model)));
		Put(*K, P.Centre, P.Yaw, *FString::Printf(TEXT("Silver Point %s"), P.Id));
		// (2026-12-06, step-through rooms: Docs/InteriorsPlan.md phases 3 and 4) the homes by their design pool, the shops each their own.
		// (2026-12-09, agent banker: Docs/Interiors/WalkIn.md) a design with a room fitted in its shell (InteriorFits.csv) is drawn cut open and
		// gets its room behind the door, as Oak Hill's house; the rest (the smithy's open forge, the wand shop's cluttered nook) keep the step-through
		const bool bHome = FCString::Strcmp(P.Kind, TEXT("Home")) == 0;
		if (SilverOpen.Contains(P.Kind)) AHouseInterior::SpawnWalkIn(this, FString(TEXT("SP_")) + P.Id, bHome ? FString(TEXT("WizHomeW_*")) : FString(TEXT("SP_W_")) + P.Id, P.Model, LastPut);
		else AHouseInterior::SpawnPortal(this, FString(TEXT("SP_")) + P.Id, bHome ? FString(TEXT("WizHome_*")) : FString(TEXT("SP_")) + P.Id, P.Model, P.Centre, P.Yaw, K->Model->Scale);
		if (!bServer && FCString::Strcmp(P.Kind, TEXT("TownHall")) == 0)   // (its working clock on Central time: SilverClock.h, 2026-11-27)
			ASilverClock::PlaceOn(GetWorld(), FVector(P.Centre.X, P.Centre.Y, JeebTerrain::HeightAt(P.Centre.X, P.Centre.Y)), P.Yaw);
	}
	{
		// (a check: walls of two buildings within 1.5 m of each other, a building on a road, a building off the level ground)
		const TArray<JeebSilver::FPlot>& Ps = JeebSilver::Plots();
		const JeebOpen::FSite* Site = JeebSilver::Site();
		for (int32 i = 0; i < Ps.Num(); ++i)
		{
			const FVector2D Ax = JeebSilver::Dir(Ps[i].Yaw), Ay = JeebSilver::Dir(Ps[i].Yaw + 90.f);
			float Road = 1.0e9f, Far = 0.f;
			for (int32 a = 0; a <= 8; ++a) for (int32 b = 0; b <= 8; ++b)
			{
				const FVector2D L(FMath::Lerp(Ps[i].WallLo.X, Ps[i].WallHi.X, a / 8.f), FMath::Lerp(Ps[i].WallLo.Y, Ps[i].WallHi.Y, b / 8.f));
				const FVector2D W = Ps[i].Centre + Ax * L.X + Ay * L.Y;
				Road = FMath::Min(Road, JeebTerrain::PathClearance(W.X, W.Y));
				if (Site) Far = FMath::Max(Far, float(FVector2D::Distance(W, Site->Pos)));
				for (int32 j = 0; j < Ps.Num(); ++j)
					if (j != i && JeebSilver::WallSD(Ps[j], W.X, W.Y) < 150.f) { UE_LOG(LogTemp, Warning, TEXT("JEEBSILVER %s is within 1.5 m of %s"), Ps[i].Id, Ps[j].Id); a = b = 99; break; }
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBSILVER plot %s (%s) at %.0f %.0f yaw %.0f door %.0f: road %.0f cm off, walls reach %.0f m from the middle"), Ps[i].Id, Ps[i].Kind, Ps[i].Centre.X, Ps[i].Centre.Y, Ps[i].Yaw, Ps[i].DoorYaw, Road, Far / 100.f);
		}
	}
	{
		// (2026-11-28, owner) houses along Silver Point's mountain road: thatched Oak Hill houses and wizard homes on level pads, doors to the road
		TArray<JeebOpen::FSilverHouse> RoadHouses;
		JeebOpen::SilverRoadHouses(RoadHouses);
		const JeebOakHill::FModel* WizModel = JeebOakHill::FindModel(TEXT("SilverHome"));
		FKit* Wiz = WizModel ? SilverKits.Find(TEXT("Home")) : nullptr;
		FKit WizOwn;
		if (WizModel && !Wiz) { WizOwn = Load(WizModel, SilverPath(TEXT("Home"), TEXT("SilverHome"))); Wiz = &WizOwn; }
		for (int32 i = 0; i < RoadHouses.Num(); ++i)
		{
			const JeebOpen::FSilverHouse& Hs = RoadHouses[i];
			const FKit& K = (Hs.bWizard && Wiz) ? *Wiz : House;
			Put(K, Hs.Pos, FRotator::NormalizeAxis(Hs.FaceYaw - K.Model->DoorYaw), *FString::Printf(TEXT("Silver Point road house %d"), i + 1));
			if (Hs.bWizard && Wiz && SilverOpen.Contains(TEXT("Home"))) AHouseInterior::SpawnWalkIn(this, FString::Printf(TEXT("SPM%d"), i + 1), TEXT("WizHomeW_*"), K.Model->Name, LastPut);   // (the same cut-open home: its room too)
			else if (Hs.bWizard) AHouseInterior::SpawnPortal(this, FString::Printf(TEXT("SPM%d"), i + 1), TEXT("WizHome_*"), K.Model->Name, Hs.Pos, FRotator::NormalizeAxis(Hs.FaceYaw - K.Model->DoorYaw), K.Model->Scale);
		}
		// (2026-12-07, towns polish) the low dry-stone walls on the pads' falling edges (JeebOpen::SilverPadWalls): drawn with TownDecor's
		// stone wall, solid on every machine as plain hidden boxes the wall's size
		TArray<FTransform> PadWalls;
		JeebOpen::SilverPadWalls(PadWalls);
		if (PadWalls.Num())
		{
			auto MakeSet = [&](UStaticMesh* M, bool bSolid)
			{
				UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
				I->SetStaticMesh(M); I->SetupAttachment(GetRootComponent()); I->SetMobility(EComponentMobility::Static); I->SetCanEverAffectNavigation(false);
				if (bSolid) { I->SetHiddenInGame(true); I->SetCastShadow(false); I->SetCollisionProfileName(TEXT("BlockAll")); }
				else { I->SetCollisionEnabled(ECollisionEnabled::NoCollision); I->SetCullDistances(14000, 16000); }
				I->RegisterComponent();
				return I;
			};
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			UStaticMesh* Wall = bServer ? nullptr : LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_WallStone.SM_WallStone"), nullptr, LOAD_Quiet | LOAD_NoWarn);
			UInstancedStaticMeshComponent* Solids = Cube ? MakeSet(Cube, true) : nullptr;
			UInstancedStaticMeshComponent* Looks = Wall ? MakeSet(Wall, false) : nullptr;
			for (const FTransform& Xf : PadWalls)
			{
				if (Looks) Looks->AddInstance(Xf, true);
				const FVector S = Xf.GetScale3D();
				if (Solids) Solids->AddInstance(FTransform(Xf.GetRotation(), Xf.GetLocation() + FVector(0.f, 0.f, 60.f * S.Z), FVector(2.27f * S.X, 0.7f, 1.2f * S.Z)), true);
				HashIn(Xf.GetLocation().X); HashIn(Xf.GetLocation().Y); HashIn(Xf.GetLocation().Z);
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT padwall %d pieces%s"), PadWalls.Num(), Looks || bServer ? TEXT("") : TEXT(", NO MESH (SM_WallStone)"));
		}
	}
	// the roadside houses (RoadHouses.h, 2026-11-28): wizard and thatched houses on the Silver road, thatched and troll houses on the Steele
	// road, each on its level pad (a little sunk, so no corner shows a gap), with the drawn ground round its walls checked
	{
		TMap<FString, FKit> RoadKits;
		float WorstGap = 0.f, WorstSunk = 0.f;
		for (const JeebRoad::FHouse& H : JeebRoad::Houses())
		{
			// (2026-12-11, agent rooms2: the roadside houses get a real inside behind their own door too. A wizard home or troll hut with a
			// room fitted in its shell is drawn cut open (as Silver Point's); a thatched house is drawn as Oak Hill's open house and
			// borrows one of the ten Oak Hill rooms by its id. -PortalRooms: as before)
			FString UseMesh(H.Mesh), WalkFile, HouseRoom;
			if (AHouseInterior::UseWalkIn())
			{
				auto HasSolid = [](const FString& Path) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s_Col.%s_Col"), *Path, *FPaths::GetBaseFilename(Path)), nullptr, LOAD_Quiet | LOAD_NoWarn) != nullptr; };
				const JeebOakHill::FModel* Md = JeebOakHill::FindModel(H.Model);
				const float Sc = H.Scale > 0.f ? H.Scale : Md ? Md->Scale : 1.f;
				const TCHAR* Pool = H.Kind == JeebRoad::Wizard ? TEXT("WizHomeW_") : FCString::Strcmp(H.Model, TEXT("TrollHut")) == 0 ? TEXT("TrollHutW_") : nullptr;
				const FString Open = Pool ? AHouseInterior::WalkInMesh(H.Model, Sc) : FString();
				if (!Open.IsEmpty() && Open == UseMesh + TEXT("Open") && AHouseInterior::HasRoom(*(FString(Pool) + TEXT("A"))) && HasSolid(Open)) { UseMesh = Open; WalkFile = FString(Pool) + TEXT("*"); }
				else if (FCString::Strcmp(H.Model, TEXT("OakHillHouse")) == 0 && UseMesh.EndsWith(TEXT("SM_TL_House")) && Md && FMath::IsNearlyEqual(Sc, Md->Scale, 0.001f) && HasSolid(UseMesh + TEXT("Open")))
				{
					static const TCHAR* Rooms[] = { TEXT("House_SE1"), TEXT("House_SE2"), TEXT("House_SE3"), TEXT("House_SE4"), TEXT("House_NL1"), TEXT("House_FL1"), TEXT("House_CLN2"), TEXT("House_CLS1"), TEXT("House_CLS2"), TEXT("House_SW2") };
					const TCHAR* Pick = Rooms[FCrc::StrCrc32(*H.Id) % UE_ARRAY_COUNT(Rooms)];
					if (AHouseInterior::HasRoom(Pick)) { UseMesh += TEXT("Open"); HouseRoom = Pick; }
				}
			}
			FKit* K = RoadKits.Find(UseMesh);
			if (!K) K = &RoadKits.Add(UseMesh, Load(JeebOakHill::FindModel(H.Model), UseMesh));
			if (!K->Model) continue;
			const FVector2D Ax = JeebSilver::Dir(H.Yaw), Ay = JeebSilver::Dir(H.Yaw + 90.f);
			// (on the lowest drawn ground round its walls, less 3 cm: no corner floats; the plinth takes the rest)
			TArray<float> Gs;
			for (int32 a = 0; a <= 10; ++a) for (int32 b = 0; b <= 10; ++b)
			{
				if (a != 0 && a != 10 && b != 0 && b != 10) continue;   // (round the walls)
				const FVector2D W = H.Centre + Ax * FMath::Lerp(H.WallLo.X, H.WallHi.X, a / 10.f) + Ay * FMath::Lerp(H.WallLo.Y, H.WallHi.Y, b / 10.f);
				Gs.Add(JeebTerrain::DrawnHeight(W.X, W.Y));
			}
			float GLo = H.Level; for (float G : Gs) GLo = FMath::Min(GLo, G);
			const float Z = GLo - 3.f;
			float Gap = 0.f, Sunk = 0.f;
			for (float G : Gs) { Gap = FMath::Max(Gap, Z - G); Sunk = FMath::Max(Sunk, G - Z); }
			WorstGap = FMath::Max(WorstGap, Gap); WorstSunk = FMath::Max(WorstSunk, Sunk);
			Put(*K, H.Centre, H.Yaw, *FString::Printf(TEXT("roadside %s"), *H.Id), H.Scale, Z);
			if (!WalkFile.IsEmpty()) AHouseInterior::SpawnWalkIn(this, H.Id, WalkFile, H.Model, LastPut);
			else if (!HouseRoom.IsEmpty())
			{
				const FTransform RoomXf(LastPut.GetRotation(), LastPut.GetLocation());
				if (AHouseInterior* Room = GetWorld()->SpawnActorDeferred<AHouseInterior>(AHouseInterior::StaticClass(), RoomXf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				{
					Room->PlotId = H.Id; Room->RoomFile = HouseRoom;
					Room->FinishSpawning(RoomXf);
					UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE %s: an open thatched house with the room %s"), *H.Id, *HouseRoom);
				}
			}
			else if (H.Kind == JeebRoad::Wizard) AHouseInterior::SpawnPortal(this, H.Id, TEXT("WizHome_*"), H.Model, H.Centre, H.Yaw, H.Scale);
			else if (H.Kind == JeebRoad::Troll) AHouseInterior::SpawnPortal(this, H.Id, FCString::Strcmp(H.Model, TEXT("TrollBrewHut")) == 0 ? TEXT("SC_BrewHut") : TEXT("TrollHut_*"), H.Model, H.Centre, H.Yaw, H.Scale);
			UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE %s seated: walls up to %.0f cm over the drawn ground, up to %.0f cm into it"), *H.Id, Gap, Sunk);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE seated %d: worst gap under a wall %.0f cm, worst sunk %.0f cm"), JeebRoad::Houses().Num(), WorstGap, WorstSunk);
	}
	for (const JeebOpen::FSite& S : JeebOpen::Sites())
	{
		if (FCString::Strcmp(S.Name, TEXT("Silver Point")) == 0 && JeebSilver::Plots().Num() > 0) continue;
		Put(House, S.House, FRotator::NormalizeAxis(S.HouseYaw - HouseModel->DoorYaw), *FString::Printf(TEXT("house for %s"), S.Name));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBOPEN houses: %d buildings (Silver Point's village and the placeholder houses); hash=%08x%s"), Placed, Hash, bServer ? TEXT(" (server: solids only)") : TEXT(""));
}

// The candles: laid out from a fixed seed on the first site (Silver Point), over the open ground round the middle and round the
// placeholder house (never inside it), 2.5 to 6 m up. Every machine gets the same layout; the bobbing is local.
void AOpenWorld::BuildCandles()
{
	const TArray<JeebOpen::FSite>& Sites = JeebOpen::Sites();
	if (Sites.Num() == 0) return;
	const JeebOpen::FSite& S = Sites[0];
	CandleSite = S.Pos;
	FRandomStream R(51515);
	const float Reach = JeebSilver::Plots().Num() > 0 ? JeebSilver::PlazaR - 150.f : S.Radius * 0.7f + 300.f;   // (2026-11-26: over the wizard village's plaza)   // (over the middle and the green round it; the edge stays open)
	int32 Tries = 0;
	while (Candle.Num() < NumCandles && Tries++ < 2000)
	{
		const float A = R.FRandRange(0.f, 6.2832f), D = Reach * FMath::Sqrt(R.FRand());
		const FVector2D P = S.Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D;
		if (FVector2D::Distance(P, S.House) < 1100.f) continue;   // (the house is about 9 m across; keep clear of it and its eaves)
		if (JeebSilver::OnBuilding(P.X, P.Y, 1.5f)) continue;   // (and the village's buildings and eaves, 2026-11-26)
		const float Z = JeebTerrain::HeightAt(P.X, P.Y);
		FCandle C;
		C.Height = R.FRandRange(250.f, 600.f);
		C.Home = FVector(P.X, P.Y, Z + C.Height);
		C.Bob = R.FRandRange(8.f, 22.f); C.BobRate = R.FRandRange(0.9f, 1.8f); C.BobPhase = R.FRandRange(0.f, 6.2832f);
		C.Drift = R.FRandRange(15.f, 45.f); C.DriftRate = R.FRandRange(0.2f, 0.5f); C.DriftPhase = R.FRandRange(0.f, 6.2832f);
		C.Phase = R.FRandRange(0.f, 6.2832f);
		C.Lean = R.FRandRange(-4.f, 4.f);
		Candle.Add(C);
	}
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	UMaterialInterface* HaloMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Flame.M_Flame"));
	auto Make = [this](UStaticMesh* M)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(GetRootComponent());
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetCullDistances(0, 9000);
		C->RegisterComponent();
		C->SetWorldTransform(FTransform::Identity);
		return C;
	};
	if (!Cyl || !Cone || !Ball || Candle.Num() == 0) return;
	CandleBody = Make(Cyl); CandleFlame = Make(Cone); CandleHalo = Make(Ball);
	if (ColorMat)
	{
		if (UMaterialInstanceDynamic* M = CandleBody->CreateDynamicMaterialInstance(0, ColorMat)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.74f, 0.52f));
		if (UMaterialInstanceDynamic* M = CandleFlame->CreateDynamicMaterialInstance(0, ColorMat)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(5.f, 1.9f, 0.3f));
	}
	if (HaloMat) if (UMaterialInstanceDynamic* M = CandleHalo->CreateDynamicMaterialInstance(0, HaloMat)) { M->SetScalarParameterValue(TEXT("Intensity"), 0.3f); M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, 0.5f, 0.14f)); }
	TArray<FTransform> X;
	for (int32 i = 0; i < Candle.Num(); ++i) X.Add(FTransform(FQuat::Identity, Candle[i].Home, FVector(0.001f)));
	UInstancedStaticMeshComponent* Parts[3] = { CandleBody, CandleFlame, CandleHalo };
	for (int32 k = 0; k < 3; ++k)
	{
		Parts[k]->AddInstances(X, false, true, false);
		Parts[k]->SetHasPerInstancePrevTransforms(true);   // motion vectors for TSR: no smears while they bob
		CandleNow[k] = X; CandlePrev[k] = X;
	}
	for (int32 i = 0; i < NumCandleLights; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(GetRootComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetCastShadows(false);
		L->SetLightColor(FLinearColor(1.f, 0.62f, 0.28f));
		L->SetAttenuationRadius(900.f);
		L->SetSourceRadius(2.f);
		L->SetIntensity(0.f);
		L->SetVisibility(false);
		L->RegisterComponent();
		CandleLights.Add(L);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCANDLES %d floating candles over %s at %.0f %.0f"), Candle.Num(), S.Name, S.Pos.X, S.Pos.Y);
}

void AOpenWorld::TickCandles(float Dt, const FVector& Cam)
{
	if (!CandleBody) return;
	const float On = CVarCandles.GetValueOnGameThread();
	const bool bNear = On > 0.f && FVector2D::Distance(FVector2D(Cam.X, Cam.Y), CandleSite) < CandleSeeReach;
	if (!bNear)
	{
		CandleBody->SetVisibility(false); CandleFlame->SetVisibility(false); CandleHalo->SetVisibility(false);
		for (UPointLightComponent* L : CandleLights) L->SetVisibility(false);
		bCandleSeen = false;
		return;
	}
	CandleBody->SetVisibility(true); CandleFlame->SetVisibility(true); CandleHalo->SetVisibility(true);
	// lit by the night: dim flames by day, full from the dusk on (ADayNight::Night is 0 with the sun up, 1 from ten degrees under)
	const float Dark = JeebWorld::Smooth(0.f, 0.6f, ADayNight::Night);
	const float Lit = FMath::Lerp(FMath::Clamp(CVarCandleBy.GetValueOnGameThread(), 0.f, 1.f), 1.f, Dark) * FMath::Max(0.f, CVarCandleGlow.GetValueOnGameThread());
	const float T = Time;
	TArray<TPair<float, int32>, TInlineAllocator<64>> Near;
	const int32 N = Candle.Num();
	for (int32 i = 0; i < N; ++i)
	{
		const FCandle& C = Candle[i];
		const float Bob = C.Bob * FMath::Sin(T * C.BobRate + C.BobPhase);
		const FVector P = C.Home + FVector(C.Drift * FMath::Sin(T * C.DriftRate + C.DriftPhase), C.Drift * FMath::Cos(T * C.DriftRate * 0.83f + C.DriftPhase * 1.7f), Bob);
		// the flame: a soft quick waver and now and then a little gutter, each its own
		const float Waver = 0.07f * FMath::Sin(T * 8.3f + C.Phase) + 0.05f * FMath::Sin(T * 13.7f + 1.7f * C.Phase) + 0.05f * FMath::PerlinNoise1D(T * 5.f + C.Phase * 9.f);
		const float Gust = FMath::Clamp((FMath::PerlinNoise1D(T * 0.55f + C.Phase * 13.f) - 0.25f) * 4.f, 0.f, 1.f);
		const float B = FMath::Max(0.45f, 0.97f + Waver - 0.3f * Gust);
		const FQuat Q = FRotator(C.Lean * FMath::Sin(T * 0.6f + C.Phase), 0.f, C.Lean * FMath::Cos(T * 0.5f + C.Phase)).Quaternion();
		const float BodyH = 34.f, BodyR = 3.4f;
		// (cylinder: 100 cm tall and across, centred; cone: 100 tall, tip up, centred; sphere 100 across)
		const FVector Top = P + Q.RotateVector(FVector(0.f, 0.f, BodyH * 0.5f));
		const float Show = FMath::Min(Lit, 1.f);
		const float FlameH = 11.f * B * Show, FlameW = 3.4f * Show * (0.9f + 0.1f * B);
		CandleNow[0][i] = FTransform(Q, P, FVector(BodyR * 2.f, BodyR * 2.f, BodyH) * 0.01f);
		CandleNow[1][i] = FTransform(Q, Top + Q.RotateVector(FVector(0.f, 0.f, FlameH * 0.5f + 0.5f)), FVector(FMath::Max(FlameW, 0.001f), FMath::Max(FlameW, 0.001f), FMath::Max(FlameH, 0.001f)) * 0.01f);
		CandleNow[2][i] = FTransform(Q, Top + Q.RotateVector(FVector(0.f, 0.f, 4.f)), FVector(FMath::Max(FMath::Min(40.f * (0.7f + 0.3f * B), 80.f) * Show, 0.01f)) * 0.01f);
		Near.Emplace(float(FVector::DistSquared(Top, Cam)), i);
	}
	if (!bCandleSeen) { for (int32 k = 0; k < 3; ++k) CandlePrev[k] = CandleNow[k]; bCandleSeen = true; }
	UInstancedStaticMeshComponent* Parts[3] = { CandleBody, CandleFlame, CandleHalo };
	for (int32 k = 0; k < 3; ++k)
	{
		Parts[k]->BatchUpdateInstancesTransforms(0, CandleNow[k], CandlePrev[k], true, false, true);
		CandlePrev[k] = CandleNow[k];
	}
	// the real lights: the nearest few candles, faded out with distance so none pops on
	Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	const float LightK = FMath::Max(0.f, CVarCandleLight.GetValueOnGameThread());
	for (int32 l = 0; l < CandleLights.Num(); ++l)
	{
		UPointLightComponent* L = CandleLights[l];
		if (!Near.IsValidIndex(l) || LightK <= 0.f) { L->SetVisibility(false); continue; }
		const float Dist = FMath::Sqrt(Near[l].Key);
		const float Fade = 1.f - JeebWorld::Smooth(2500.f, 4500.f, Dist);
		const FCandle& C = Candle[Near[l].Value];
		const float Flick = 0.85f + 0.1f * FMath::Sin(T * 9.f + C.Phase) + 0.07f * FMath::PerlinNoise1D(T * 4.f + C.Phase * 5.f);
		L->SetVisibility(Fade > 0.01f);
		L->SetWorldLocation(CandleNow[1][Near[l].Value].GetLocation());
		L->SetIntensity(120.f * LightK * Lit * Flick * Fade * FMath::Lerp(0.5f, 1.f, Dark));
	}
}

void AOpenWorld::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickRoadWalk(DeltaSeconds);
	TickSinkScan();
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;   // (this machine's own view: looks only)
	if (!PC || !PC->PlayerCameraManager || !Flakes || Flake.Num() == 0) return;
	Time += DeltaSeconds;
	TickCandles(DeltaSeconds, PC->PlayerCameraManager->GetCameraLocation());
	if (SilverGroundMid) AWorldTerrain::SetUnderGrass(SilverGroundMid, AWorldTerrain::LowSunFill());   // (the cobbles' dusk fill, as Oak Hill's ground)
	if (FMath::Abs(ADayNight::Dusk - LastDusk) > 0.005f)   // (the village's windows: dark by day, amber at dusk, as ATownLabTown::Tick)
	{
		LastDusk = ADayNight::Dusk;
		for (int32 i = 0; i < GlowMids.Num(); ++i)
		{
			if (GlowBase[i] > 0.f) GlowMids[i]->SetScalarParameterValue(TEXT("GlowStrength"), GlowBase[i] * FMath::Lerp(0.9f, 1.35f, LastDusk));
			GlowMids[i]->SetScalarParameterValue(TEXT("Night"), LastDusk);
		}
	}
	const AGameStateBase* GS = W->GetGameState();
	const double Clock = GS ? GS->GetServerWorldTimeSeconds() : double(W->GetTimeSeconds());
	const float Force = CVarSnowForce.GetValueOnGameThread();
	SnowNow = Force >= 0.f ? FMath::Min(Force, 1.f) : JeebOpen::Snowing(Clock);
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float RoomUp = JeebWorld::Smooth(JeebOpen::SilverTop + 30000.f, JeebOpen::SilverTop + 15000.f, Cam.Z);   // (2026-12-06: 0 in the step-through rooms, which float 600 m up: no storm, haze, mist or snow in them)
	{
		const float HazeSet = CVarHighHaze.GetValueOnGameThread() >= 0.f ? CVarHighHaze.GetValueOnGameThread() : JeebTune::V().HighHaze;
		HighHazeAlt = (HazeSet > 0.f ? 1.f : 0.f) * JeebOpen::StormAlt(Cam.Z) * RoomUp * (1.f - ACaves::CameraInside);
		HighHazeNow = FMath::Clamp(HazeSet, 0.f, 1.f) * HighHazeAlt;
	}   // (2026-12-02, owner: the view-limiting fog only from Silver Point's height, but always there)
	StormNow = SnowNow * JeebOpen::StormAlt(Cam.Z) * RoomUp * (1.f - ACaves::CameraInside);   // (none inside a cave)   // (the storm where the camera is: ADayNight thickens the fog with it)
	// (2026-11-22, owner: "Why is it snowing in Oak hill? Snow only supposed to fall in snowy areas") the flakes show only where snow lies on
	// the ground round the camera (JeebOpen's snow map, sampled at five spots 25 m apart twice a second), fading in over the snow's edge
	CoverAge += DeltaSeconds;
	if (CoverAge > 0.5f)
	{
		CoverAge = 0.f;
		float Sum = 0.f;
		for (const FVector2D& O : { FVector2D(0.f, 0.f), FVector2D(2500.f, 0.f), FVector2D(-2500.f, 0.f), FVector2D(0.f, 2500.f), FVector2D(0.f, -2500.f) })
			Sum += JeebOpen::SnowOnGround(Cam.X + O.X, Cam.Y + O.Y);
		CoverWant = JeebWorld::Smooth(0.05f, 0.45f, Sum / 5.f) * (1.f - ACaves::CameraInside);   // (no snow falls in a cave, Caves.h)
	}
	CoverNow = FMath::FInterpConstantTo(CoverNow, CoverWant, DeltaSeconds, ACaves::CameraInside > 0.05f ? 3.f : 0.25f);   // (2026-11-26: gone at once on stepping into a cave; flakes hung in the Storm Peak passage)
	TickSilverWeather(DeltaSeconds, Clock, Cam);
#if !UE_BUILD_SHIPPING
	if (!bLaddersChecked && GetWorld()->GetTimeSeconds() > 8.f) { bLaddersChecked = true; CheckSilverLadders(); }
#endif
	const float Amount = FMath::Max(CoverNow * SnowNow * RoomUp * JeebWorld::Smooth(JeebTune::V().FlakeFromM * 100.f, FMath::Max(JeebTune::V().FlakeFromM * 100.f + 100.f, JeebTune::V().FlakeToM * 100.f), Cam.Z), SilverSnowNow) * FMath::Clamp(CVarSnowAmount.GetValueOnGameThread(), 0.f, 2.f);
	const int32 Want = FMath::Clamp(FMath::RoundToInt(NumFlakes * Amount), 0, NumFlakes);
	if (Want == 0 && Shown == 0) return;
	const float SizeK = FMath::Clamp(CVarSnowSize.GetValueOnGameThread(), 0.2f, 4.f);
	const FVector C = Cam + FVector(Fwd.X, Fwd.Y, 0.f).GetSafeNormal() * 500.f;
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FQuat Face = FRotationMatrix::MakeFromZX(-CamRot.Vector(), FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y)).ToQuat();
	const int32 Upto = FMath::Max(Want, Shown);
	// (2026-12-11, owner: "Why is it snowing in the cave?" -CaveCheck: under the old inside test 16 of 58 mouth points could show snow. The flakes fall in a box from 5 m under the camera to 11 m
	// over it, so near or in a cave they fell on through the hill into the passage under it, where nothing hid them. Each flake now knows the
	// ground's height over it (looked up again every half second or so as it drifts) and is not drawn under it: under the ground is the rock or
	// a cave, every cave, whatever the camera's own under-rock share is.)
	for (int32 n = FMath::Max(1, Upto / 24); n > 0 && Upto > 0; --n)
	{
		GroundNext = GroundNext % Upto;
		FFlake& F = Flake[GroundNext++];
		F.Ground = JeebTerrain::HeightAt(F.Pos.X, F.Pos.Y);
	}
	for (int32 i = 0; i < Upto; ++i)
	{
		FFlake& F = Flake[i];
		if (i >= Want)   // (the snow is easing off: this one is put away)
		{
			NewT[i] = FTransform(FQuat::Identity, FVector(C.X, C.Y, -100000.f), FVector(0.001f));
			PrevT[i] = NewT[i]; Seen[i] = 0;
			continue;
		}
		bool bJumped = !Seen[i];
		F.Pos += (Wind + FVector(32.f * FMath::Sin(Time * 0.8f + F.Phase), 32.f * FMath::Cos(Time * 0.65f + F.Phase * 1.7f), -F.Fall)) * DeltaSeconds;
		// kept inside the box round the camera: a flake that leaves one side comes back in on the other
		FVector Rel = F.Pos - C;
		if (FMath::Abs(Rel.X) > BoxR) { Rel.X = FMath::Fmod(FMath::Fmod(Rel.X + BoxR, 2.f * BoxR) + 2.f * BoxR, 2.f * BoxR) - BoxR; bJumped = true; }
		if (FMath::Abs(Rel.Y) > BoxR) { Rel.Y = FMath::Fmod(FMath::Fmod(Rel.Y + BoxR, 2.f * BoxR) + 2.f * BoxR, 2.f * BoxR) - BoxR; bJumped = true; }
		if (Rel.Z < -BoxBelow || Rel.Z > BoxAbove) { const float Hgt = BoxBelow + BoxAbove; Rel.Z = FMath::Fmod(FMath::Fmod(Rel.Z + BoxBelow, Hgt) + Hgt, Hgt) - BoxBelow; bJumped = true; }
		if (bJumped) { F.Pos = C + Rel; F.bUnderRoof = UnderRoof(F.Pos.X, F.Pos.Y); F.Ground = JeebTerrain::HeightAt(F.Pos.X, F.Pos.Y); }
		// (never in the camera's face: a flake within a couple of metres of it shrinks away, or it reads as a white block)
		const float S = (F.bUnderRoof || JeebCaves::UnderGround(F.Pos, F.Ground)) ? 0.001f : F.Size * SizeK * FMath::Max(0.03f, JeebWorld::Smooth(120.f, 320.f, float(FVector::Dist(F.Pos, Cam))));
		const FTransform Now(Face, F.Pos, FVector(S * 1.25f));   // (a round flake faces the camera; its spin would not show)
		PrevT[i] = bJumped ? Now : NewT[i];
		NewT[i] = Now;
		Seen[i] = 1;
	}
	if (Upto > 0)
	{
		const TArray<FTransform> N(NewT.GetData(), Upto), P(PrevT.GetData(), Upto);
		Flakes->BatchUpdateInstancesTransforms(0, N, P, true, false, true);
	}
	Shown = Want;
}

// (2026-11-27, owner: "some fog near the top of the mountain that comes and goes, and snow that comes and goes but not at the same time as
// the fog") Silver Point's summit weather from JeebOpen::SilverWeather (the shared clock, so every player sees the same): a local fog
// volume round the top, and the flakes (Tick) falling round the camera while it is up there. The day's storm, when it reaches the top,
// keeps the fog away too. Looks only, this machine's own view.
void AOpenWorld::TickSilverWeather(float Dt, double Clock, const FVector& Cam)
{
	float Fog = 0.f, Snow = 0.f;
	JeebOpen::SilverWeather(Clock, Fog, Snow);
	if (const float Fw = CVarSilverForce.GetValueOnGameThread(); Fw >= 0.f) { Fog = FMath::IsNearlyEqual(Fw, 1.f) ? 1.f : 0.f; Snow = FMath::IsNearlyEqual(Fw, 2.f) ? 1.f : 0.f; }
	const FVector2D Mid = JeebOpen::SilverMid();
	const float D = float(FVector2D::Distance(FVector2D(Cam.X, Cam.Y), Mid));
	Fog *= JeebWorld::Smooth(JeebOpen::SilverTop + 30000.f, JeebOpen::SilverTop + 15000.f, Cam.Z); Snow *= JeebWorld::Smooth(JeebOpen::SilverTop + 30000.f, JeebOpen::SilverTop + 15000.f, Cam.Z);   // (2026-12-06: the step-through rooms float 600 m up, over the summit: no mist or snow inside them)

	Fog *= 1.f - FMath::Clamp(SnowNow * JeebOpen::StormAlt(JeebOpen::SilverTop), 0.f, 1.f);
	// the snowfall: only with the camera on the top or its upper slopes
	const float Near = JeebWorld::Smooth(17000.f, 10000.f, D) * JeebWorld::Smooth(JeebOpen::SilverTop - 4500.f, JeebOpen::SilverTop - 1500.f, Cam.Z) * (1.f - ACaves::CameraInside);
	SilverSnowNow = FMath::FInterpConstantTo(SilverSnowNow, Snow * Near * 0.85f, Dt, 0.3f);
	if (Mid.X > 1.0e8f) return;
	// (round 2) the mist banks, and the height fog thickened while the camera is in the fog on the top or its upper slopes
	TickSilverMist(Fog * FMath::Clamp(CVarSilverFog.GetValueOnGameThread(), 0.f, 2.f), Cam);
	SilverMistNow = Fog * JeebWorld::Smooth(20000.f, 12000.f, D) * JeebWorld::Smooth(JeebOpen::SilverTop - 6000.f, JeebOpen::SilverTop - 2000.f, Cam.Z) * (1.f - ACaves::CameraInside) * FMath::Clamp(CVarSilverFog.GetValueOnGameThread(), 0.f, 1.5f);
	SilverMistNow = FMath::Max(SilverMistNow, FMath::Clamp(SilverSnowNow / 0.85f, 0.f, 1.f));   // (2026-12-02, owner: in the summit snowfall too the whole sky is fog white, DayNight)
	if (!SilverFog)
	{
		SilverFog = NewObject<ULocalFogVolumeComponent>(this, TEXT("SilverFog"));
		SilverFog->SetupAttachment(GetRootComponent());
		SilverFog->RegisterComponent();
		SilverFog->SetWorldLocation(FVector(Mid.X, Mid.Y, JeebOpen::SilverTop + 1500.f));
		SilverFog->SetWorldScale3D(FVector(26.f, 26.f, 12.f));   // (a unit sphere of 5 m: about 130 m across the top, 60 m high)
		SilverFog->SetHeightFogExtinction(0.f);
		SilverFog->SetFogAlbedo(FLinearColor(0.86f, 0.88f, 0.92f));
		SilverFog->SetFogPhaseG(0.2f);
		SilverFog->SetRadialFogExtinction(0.f);
		SilverFog->SetVisibility(false);
	}
	const float Want = Fog * FMath::Clamp(CVarSilverFog.GetValueOnGameThread(), 0.f, 4.f);
	if (FMath::Abs(Want - SilverFogNow) > 0.002f)
	{
		SilverFogNow = Want;
		SilverFog->SetRadialFogExtinction(1.6f * Want);
		SilverFog->SetVisibility(Want > 0.002f);
	}
}


// (round 2, 2026-11-28) the summit fog's banks of mist: 40 soft cloud cards from a fixed seed (the same on every machine; the fog's
// coming and going is the shared schedule), lying round the upper slopes from just under the top to 25 m over it and a few drifting over
// the village. Each turns to face the camera every frame and drifts slowly round the peak; a card the camera comes close to shrinks away
// so none is seen edge on or from inside. Lit like LOW's cloud ring (ADayNight::TrailLight: white at noon, warm and dim at the low sun).
// One mesh, one draw; it is rebuilt only while the fog shows. Looks only.
void AOpenWorld::TickSilverMist(float Fog, const FVector& Cam)
{
	const FVector2D Mid = JeebOpen::SilverMid();
	if (!SilverMist)
	{
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Cumulus.M_Cumulus"));
		if (!Mat) { UE_LOG(LogTemp, Warning, TEXT("JEEBMOUNT M_Cumulus is missing: no summit mist")); MistShown = 0.f; return; }
		SilverMist = NewObject<UProceduralMeshComponent>(this, TEXT("SilverMist"));
		SilverMist->SetupAttachment(GetRootComponent());
		SilverMist->SetUsingAbsoluteLocation(true);
		SilverMist->SetUsingAbsoluteRotation(true);
		SilverMist->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SilverMist->SetCastShadow(false);
		SilverMist->bAffectDistanceFieldLighting = false;
		SilverMist->SetVisibleInRayTracing(false);
		SilverMist->RegisterComponent();
		SilverMist->SetWorldLocation(FVector::ZeroVector);
		SilverMistMid = UMaterialInstanceDynamic::Create(Mat, this);
		SilverMist->SetMaterial(0, SilverMistMid);
		FRandomStream R(6161);
		for (int32 i = 0; i < 40; ++i)
		{
			FMistCard M;
			M.Phi = R.FRandRange(0.f, 2.f * PI);
			const bool bOver = i < 6;   // (a few over the village itself)
			M.R = bOver ? R.FRandRange(1000.f, 6500.f) : R.FRandRange(8000.f, 19000.f);
			const FVector2D P = Mid + FVector2D(FMath::Cos(M.Phi), FMath::Sin(M.Phi)) * M.R;
			M.Z = FMath::Max(JeebTerrain::HeightAt(P.X, P.Y), JeebOpen::SilverTop - 4500.f) + R.FRandRange(bOver ? 600.f : -300.f, bOver ? 2500.f : 1500.f);
			M.Size = bOver ? R.FRandRange(2500.f, 4000.f) : R.FRandRange(5000.f, 9500.f);   // (round 2: big and soft, a cloud cap round the top, not stickers)
			M.Speed = R.FRandRange(0.004f, 0.011f) * (R.FRand() < 0.5f ? -1.f : 1.f);
			M.Phase = R.FRandRange(0.f, 2.f * PI);
			M.Tile = R.RandRange(0, 3);
			M.bFlip = R.FRand() < 0.5f;
			MistCards.Add(M);
		}
		TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
		for (int32 i = 0; i < MistCards.Num(); ++i)
		{
			const FMistCard& M = MistCards[i];
			const float U0 = (M.Tile % 2) * 0.5f, V0 = (M.Tile / 2) * 0.5f, Ul = M.bFlip ? U0 + 0.5f : U0, Ur = M.bFlip ? U0 : U0 + 0.5f;
			for (int32 k = 0; k < 4; ++k) { V.Add(FVector::ZeroVector); N.Add(FVector::UpVector); C.Add(FLinearColor::White); }
			UV.Append({ FVector2D(Ul, V0 + 0.5f), FVector2D(Ur, V0 + 0.5f), FVector2D(Ur, V0), FVector2D(Ul, V0) });
			const int32 F = i * 4;
			T.Append({ F, F + 2, F + 1, F, F + 3, F + 2 });
		}
		SilverMist->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
		SilverMist->SetVisibility(false);
		MistShown = 0.f;
	}
	const float Show = Fog > 0.01f && FVector2D::Distance(FVector2D(Cam.X, Cam.Y), Mid) < 260000.f ? Fog : 0.f;
	if (Show <= 0.f) { if (MistShown > 0.f) { SilverMist->SetVisibility(false); MistShown = 0.f; } return; }
	if (MistShown <= 0.f) SilverMist->SetVisibility(true);
	MistShown = Show;
	const float Tm = Time;
	TArray<FVector> V; V.Reserve(MistCards.Num() * 4);
	TArray<FVector> N; N.Reserve(MistCards.Num() * 4);
	for (const FMistCard& M : MistCards)
	{
		const float Phi = M.Phi + M.Speed * Tm * 0.25f + 0.05f * FMath::Sin(Tm * 0.02f + M.Phase);
		const FVector Ctr(Mid.X + FMath::Cos(Phi) * M.R, Mid.Y + FMath::Sin(Phi) * M.R, M.Z + 250.f * FMath::Sin(Tm * 0.031f + M.Phase));
		FVector To = Cam - Ctr; const float Dist = To.Size(); To /= FMath::Max(Dist, 1.f);
		FVector Side = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal();
		if (Side.IsNearlyZero()) Side = FVector::ForwardVector;
		const FVector Upv = FVector::CrossProduct(To, Side);
		const float S = M.Size * JeebWorld::Smooth(M.Size * 0.5f, M.Size * 1.4f, Dist) * (1.f + 0.06f * FMath::Sin(Tm * 0.05f + M.Phase * 3.f));
		const FVector Base = Ctr - Upv * S * 0.79f;   // (the heap's flat base, as LOW's ring)
		V.Append({ Base - Side * S * 0.5f, Base + Side * S * 0.5f, Base + Side * S * 0.5f + Upv * S, Base - Side * S * 0.5f + Upv * S });
		for (int32 k = 0; k < 4; ++k) N.Add(To);
	}
	SilverMist->UpdateMeshSection(0, V, N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
	const FLinearColor L = ADayNight::TrailLight;
	SilverMistMid->SetVectorParameterValue(TEXT("Lit"), FMath::Lerp(L, FLinearColor(0.95f, 0.96f, 1.f), 0.35f));
	SilverMistMid->SetVectorParameterValue(TEXT("Shade"), FMath::Lerp(L, FLinearColor(0.62f, 0.68f, 0.8f), 0.55f));
	SilverMistMid->SetScalarParameterValue(TEXT("Bright"), 1.5f * FMath::Lerp(1.f, 0.2f, ADayNight::Night));
	SilverMistMid->SetScalarParameterValue(TEXT("Opacity"), 0.6f * FMath::Clamp(Show, 0.f, 1.f));
}
// -SilverRoadWalk (test builds, single player): the knight is stood at the mountain road's foot and runs it to the village, steering a
// few metres ahead along its line; -SilverRoadWalkShare=0.4 walks. Logs JEEBROADWALK once a second (along, height, speed) and quits at
// the top or after 12 minutes.
void AOpenWorld::TickRoadWalk(float Dt)
{
#if !UE_BUILD_SHIPPING
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("SilverRoadWalk"));
	if (!bOn) return;
	static float Clock = 0.f, Acc = 0.f, Share = -1.f, Along = 0.f, MaxV = 0.f, MinRun = 1.0e9f;
	static int32 I = 0, Stuck = 0;
	static FVector Last = FVector::ZeroVector;
	if (Share < 0.f) { Share = 1.f; FParse::Value(FCommandLine::Get(), TEXT("SilverRoadWalkShare="), Share); }
	Clock += Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* P = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const TArray<FVector2D>& L = JeebOpen::SilverRoadLine();
	if (!P || L.Num() < 20) return;
	if (Clock < 4.f) return;
	const float Half = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (I == 0)
	{
		I = 1;
		const FVector2D S = L[0], Dir = (L[10] - L[0]).GetSafeNormal();
		P->SetActorLocationAndRotation(FVector(S.X, S.Y, JeebTerrain::HeightAt(S.X, S.Y) + Half + 5.f), FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Last = P->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("JEEBROADWALK start at %.0f %.0f, %d points, share %.2f"), S.X, S.Y, L.Num(), Share);
		return;
	}
	const FVector Loc = P->GetActorLocation();
	const FVector2D Me(Loc.X, Loc.Y);
	for (int32 k = I; k < FMath::Min(I + 60, L.Num()); ++k) if (FVector2D::DistSquared(L[k], Me) < FVector2D::DistSquared(L[I], Me)) I = k;
	const int32 T = FMath::Min(I + 8, L.Num() - 1);
	const FVector2D To = (L[T] - Me).GetSafeNormal();
	P->AddMovementInput(FVector(To.X, To.Y, 0.f), Share);
	PC->SetControlRotation(FRotator(-10.f, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), 0.f));
	Acc += Dt;
	if (Acc < 1.f) return;
	const float Moved = FVector::Dist2D(Loc, Last) / Acc;
	Along += FVector::Dist2D(Loc, Last);
	Last = Loc; Acc = 0.f;
	const FVector V = P->GetVelocity();
	MaxV = FMath::Max(MaxV, V.Z); if (Clock > 8.f) MinRun = FMath::Min(MinRun, Moved);
	Stuck = Moved < 100.f ? Stuck + 1 : 0;
	const float Off = FVector2D::Distance(Me, L[I]);
	const float Top = FVector2D::Distance(Me, JeebOpen::SilverMid());
	UE_LOG(LogTemp, Display, TEXT("JEEBROADWALK t %.0f point %d/%d along %.0f m feet %.1f m ground %.1f m speed %.0f cm/s vz %.0f off the line %.0f cm, %.0f m from the middle"),
		Clock, I, L.Num(), Along / 100.f, (Loc.Z - Half) / 100.f, JeebTerrain::HeightAt(Loc.X, Loc.Y) / 100.f, Moved, V.Z, Off, Top / 100.f);
	if (Top < 4000.f || Clock > 720.f || Stuck > 8)
	{
		UE_LOG(LogTemp, Display, TEXT("JEEBROADWALK %s after %.0f s, %.0f m; slowest second %.0f cm/s"), Top < 4000.f ? TEXT("PASS reached the village") : (Stuck > 8 ? TEXT("FAIL stuck") : TEXT("FAIL out of time")), Clock, Along / 100.f, MinRun);
		PC->ConsoleCommand(TEXT("quit"));
	}
#endif
}

#if !UE_BUILD_SHIPPING
// Test only (single player, or a listen server's own knight): jeeb.Test.GoTown N puts your knight at a town site (1 Silver Point,
// 2 Anchorage, 3 Birch Grove, 4 Palmer Square: the order of JeebOpen::Sites), 12 m short of its middle so the name shows on walking in;
// jeeb.Test.GoPeak puts him on a snowy shoulder of the northern range, looking south over the map
namespace
{
	void GoTo(UWorld* W, const FVector2D& At, float Yaw)
	{
		if (!W) return;
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
				if (APawn* P = PC->GetPawn())
					if (P->HasAuthority())
					{
						P->TeleportTo(FVector(At.X, At.Y, JeebTerrain::HeightAt(At.X, At.Y) + 130.f), FRotator(0.f, Yaw, 0.f));
						PC->SetControlRotation(FRotator(-8.f, Yaw, 0.f));
					}
	}
	FAutoConsoleCommandWithWorldAndArgs GoTown(TEXT("jeeb.Test.GoTown"), TEXT("Test: jeeb.Test.GoTown N puts your knight at a town site still to be built (1 Silver Point, 2 Anchorage, 3 Birch Grove, 4 Palmer Square; single player)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
		{
			const TArray<JeebOpen::FSite>& S = JeebOpen::Sites();
			const int32 N = Args.Num() ? FCString::Atoi(*Args[0]) - 1 : 0;
			if (!S.IsValidIndex(N)) return;
			const FVector2D Out = (S[N].Pos - S[N].House).GetSafeNormal();   // (away from the house, on the far side of the middle)
			const FVector2D At = (Args.Num() > 1 && Args[1] == TEXT("in")) ? S[N].Pos + Out * 300.f : S[N].Pos + Out * (S[N].Radius + 1200.f);   // ("in": 3 m from the middle, on its ground; 2026-12-06)
			UE_LOG(LogTemp, Display, TEXT("JEEBGOTOWN %d: site middle %.0f %.0f, knight at %.0f %.0f"), N + 1, S[N].Pos.X, S[N].Pos.Y, At.X, At.Y);   // (for -ShotEyes coordinates)
			GoTo(W, At, FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X)));
		}));
	FAutoConsoleCommandWithWorld GoPeak(TEXT("jeeb.Test.GoPeak"), TEXT("Test: puts your knight high on the northern range, looking south over the map (single player)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
		{
			// the highest ground on a coarse sweep of the range
			FVector2D Best(88000.f, 20000.f); float Top = -1.0e9f;
			for (float X = 62000.f; X < JeebWorld::MaxX - 6000.f; X += 1600.f)
				for (float Y = JeebWorld::MinY + 8000.f; Y < 84000.f; Y += 1600.f) { const float Z = JeebTerrain::HeightAt(X, Y); if (Z > Top) { Top = Z; Best = FVector2D(X, Y); } }
			GoTo(W, Best, 180.f);
		}));
}
#endif

// Silver Point's cobbles (2026-11-27, agent silverpt; owner: "cobbled plaza and streets ... no visible tiling"): one 1 m grid over the
// village (64 m round the middle) drawn with Oak Hill's own ground material, M_TL_Ground, which paints mossy flagstone cobbles, worn
// earth, moss at the walls' feet and grass from the vertex colours (R the street, G worn earth, B a wall's foot; ATownLabTown::BuildGround):
// two samplings of the cobbles at unrelated sizes swapped in 10 m patches, fading to their average far off, so no repeat lines up.
// The grid sits 8 cm over the world's own ground (above the dirt road's ribbon, which it covers in the village) and has no collision:
// players and people walk on the world's ground as before. Grass, flowers and snow keep off the cobbles (JeebSilverOnBuilding).
// Clients only; the same on every machine (fixed numbers).
// (2026-11-29, owner: "ladders ... so players can climb between platforms on the steep face") the ladders up the mountain's cliff
// (JeebOpen::SilverLadders, climbed by the knight's ladder code): two timber rails leaning against the lip of the ledge above, from 3 m out
// on the ledge below to a metre past the top, rungs every 32 cm. Instanced, no collision.
// CheckSilverLadders (first seconds of play, clients) traces the real ground along each one and logs whether any of it is inside the stone.
void AOpenWorld::BuildSilverLadders()
{
	const TArray<JeebTerrain::FLadder>& Ls = JeebOpen::SilverLadders();
	UStaticMesh* Cube = Ls.Num() ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")) : nullptr;
	UMaterialInterface* Base = Cube ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color")) : nullptr;
	if (!Cube || !Base) return;
	auto Set = [&](const FLinearColor& C) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetStaticMesh(Cube);
		I->SetupAttachment(GetRootComponent());
		I->SetMobility(EComponentMobility::Static);
		I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		I->SetCanEverAffectNavigation(false);
		I->SetCullDistances(0, 40000);
		if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this)) { M->SetVectorParameterValue(TEXT("Color"), C); I->SetMaterial(0, M); }
		I->RegisterComponent();
		return I;
	};
	UInstancedStaticMeshComponent* Wood = Set(FLinearColor(0.34f, 0.2f, 0.1f));   // (pale new timber: the cliff faces away from the sun, and the forts' dark brown could not be seen on it)
	int32 Rungs = 0;
	for (const JeebTerrain::FLadder& L : Ls)
	{
		const FVector Out(L.Out.X, L.Out.Y, 0.f), Side(-L.Out.Y, L.Out.X, 0.f);
		const FVector Foot(L.Pos.X, L.Pos.Y, L.Bottom - 20.f);
		const FVector Run = FVector(-L.Out.X * L.Lean, -L.Out.Y * L.Lean, L.Top - L.Bottom);   // (foot to the upper ledge's level)
		const FVector Along = Run.GetSafeNormal();
		const float Len = Run.Size() + 20.f + 100.f;   // (20 cm into the ledge below, a metre past the ledge above: a handhold)
		const FQuat Q = FRotationMatrix::MakeFromZX(Along, Out).ToQuat();   // (Z up the ladder, X out from the wall)
		for (int32 Sd = -1; Sd <= 1; Sd += 2)
			Wood->AddInstance(FTransform(Q, Foot + Along * (Len * 0.5f) + Side * (Sd * 27.f), FVector(0.11f, 0.09f, Len / 100.f)), true);
		for (float D = 50.f; D < Len - 25.f; D += 32.f, ++Rungs)
			Wood->AddInstance(FTransform(Q, Foot + Along * D, FVector(0.06f, 0.6f, 0.06f)), true);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBSILVER ladders: %d on the cliff, %d rungs"), Ls.Num(), Rungs);
}

// Each ladder against the ground as built (its collision): rays from 6 m out to points every 2 m up the ladder's line. A ray that stops
// short found stone in front of the ladder there. Logs JEEBSILVER ladder check, once.
void AOpenWorld::CheckSilverLadders()
{
	const TArray<JeebTerrain::FLadder>& Ls = JeebOpen::SilverLadders();
	int32 Bad = 0;
	for (int32 n = 0; n < Ls.Num(); ++n)
	{
		const JeebTerrain::FLadder& L = Ls[n];
		const FVector Out(L.Out.X, L.Out.Y, 0.f);
		int32 Hidden = 0, Rays = 0; float Least = 1.0e9f, Most = 0.f;
		for (float Z = L.Bottom + 100.f; Z < L.Top - 60.f; Z += 200.f, ++Rays)
		{
			const float Up = (Z - L.Bottom) / FMath::Max(L.Top - L.Bottom, 1.f);
			const FVector On = FVector(L.Pos.X, L.Pos.Y, Z) - Out * (L.Lean * Up);
			FHitResult Hit;
			FCollisionQueryParams Par(FName(TEXT("JeebLadderCheck")), true);
			// (only the ground counts, the components tagged JeebClimb: a pine on the ledge or a climber stands in the ray's way too)
			if (GetWorld()->LineTraceSingleByChannel(Hit, On + Out * 600.f, On, ECC_WorldStatic, Par) && Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(FName(TEXT("JeebClimb")))) { ++Hidden; continue; }
			// (and how far behind it the stone is)
			if (GetWorld()->LineTraceSingleByChannel(Hit, On, On - Out * 600.f, ECC_WorldStatic, Par)) { Least = FMath::Min(Least, Hit.Distance); Most = FMath::Max(Most, Hit.Distance); }
		}
		if (Hidden) ++Bad;
		UE_LOG(LogTemp, Log, TEXT("JEEBSILVER ladder check %d: %s, %d of %d points behind stone; the stone is %.0f to %.0f cm behind it"), n + 1, Hidden ? TEXT("FAIL") : TEXT("PASS clear of the stone"), Hidden, Rays, Least > 1.0e8f ? -1.f : Least, Most);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBSILVER ladder check: %d ladders, %d with stone in front"), Ls.Num(), Bad);
}

void AOpenWorld::BuildSilverGround()
{
	const JeebOpen::FSite* S = JeebSilver::Site();
	if (!S || JeebSilver::Plots().Num() == 0 || IsNetMode(NM_DedicatedServer)) return;
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("NoSilverDisc"))) return;   // (test pictures: the world ground alone under the village)
#endif
	// (2026-12-02, owner: "Why is the troll sinking into the ground at Silver Point? The NPCs are sinking too": feet stand on the solid
	// world ground, and the cobbles were drawn 14 cm over it, so every boot sank 14 cm. Now the disc's 1 m grid is laid on the 2 m
	// ground's own grid points with the same diagonal, so each of its triangles lies in the ground's plane, and it needs only 3 cm.)
	const float Step = 100.f, Half = 6400.f, Lift = 3.f;   // (14 until 2026-12-02: over the knolls the 2 m triangles poked through 8 cm, the disc being off their grid)
	const int32 N = FMath::RoundToInt(2.f * Half / Step) + 2;
	FVector2D O = S->Pos - FVector2D(Half, Half);
	if (const JeebTerrain::FFinePatch* Fp = JeebTerrain::FinePatchAt(S->Pos.X, S->Pos.Y))   // (on the 2 m grid)
		O = FVector2D(Fp->X0 + FMath::FloorToFloat((O.X - Fp->X0) / JeebTerrain::FineStep) * JeebTerrain::FineStep, Fp->Y0 + FMath::FloorToFloat((O.Y - Fp->Y0) / JeebTerrain::FineStep) * JeebTerrain::FineStep);
	TArray<FVector> V, Nrm; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<int32> Tri;
	const int32 W = N + 1;
	V.Reserve(W * W); Nrm.Reserve(W * W); UV.Reserve(W * W); Col.Reserve(W * W);
	TArray<FVector2D> Doors;
	for (const JeebSilver::FPlot& P : JeebSilver::Plots()) Doors.Add(JeebSilver::DoorSpot(P, 60.f));
	for (int32 i = 0; i <= N; ++i)
		for (int32 j = 0; j <= N; ++j)
		{
			const float X = O.X + i * Step, Y = O.Y + j * Step;
			const float Z = JeebTerrain::DrawnHeight(X, Y);
			{
				// (2026-11-29: the rim stepped in 1 m squares; the points past it are pulled in onto the circle, so its edge is smooth)
				FVector2D Pv(X, Y); const float Dv = float(FVector2D::Distance(Pv, S->Pos));
				if (Dv > Half) Pv = S->Pos + (Pv - S->Pos) * (Half / Dv);
				V.Add(FVector(Pv.X, Pv.Y, JeebTerrain::DrawnHeight(Pv.X, Pv.Y) + Lift));
			}
			const float DX = (JeebTerrain::DrawnHeight(X + 50.f, Y) - JeebTerrain::DrawnHeight(X - 50.f, Y)) / 100.f;
			const float DY = (JeebTerrain::DrawnHeight(X, Y + 50.f) - JeebTerrain::DrawnHeight(X, Y - 50.f)) / 100.f;
			Nrm.Add(FVector(-DX, -DY, 1.f).GetSafeNormal());
			UV.Add(FVector2D(X / 1000.f, Y / 1000.f));
			const float Clear = JeebSilver::StreetClearance(X, Y);
			// (2026-12-06, towns polish: the mountain road ran on through the village as a strip of bare brown earth, no snow, across the cobbles
			// and the snowy yards) inside the village the road is a cobbled lane like the others, swept of snow; only in the last 8-25 m to
			// the disc's rim does it turn to packed earth and meet the dirt road. -OldSilverRoad: the old strip.
			static const bool bOldRoad = FParse::Param(FCommandLine::Get(), TEXT("OldSilverRoad"));
			const float RoadHere = 1.f - JeebWorld::Smooth(-60.f, 120.f, JeebTerrain::PathClearance(X, Y));
			const float RoadRim = bOldRoad ? 1.f : JeebWorld::Smooth(Half - 2500.f, Half - 800.f, float(FVector2D::Distance(FVector2D(X, Y), S->Pos)));
			const float Street = FMath::Max(FMath::Clamp((120.f - Clear) / 295.f, 0.f, 1.f), bOldRoad ? 0.f : 0.9f * RoadHere * (1.f - RoadRim));   // (as Oak Hill's: 1 down the middle, ~0.4 at the edge)
			float Worn = 0.55f * (1.f - JeebWorld::Smooth(-20.f, 140.f, Clear));    // (a fringe of packed earth along the cobbles)
			for (const FVector2D& D : Doors) Worn = FMath::Max(Worn, 1.f - JeebWorld::Smooth(60.f, 220.f, float(FVector2D::Distance(D, FVector2D(X, Y)))));
			Worn = FMath::Max(Worn, RoadHere * RoadRim);   // (the dirt road, where it runs on past the cobbles)
			float WallD = 1.0e9f;
			for (const JeebSilver::FPlot& P : JeebSilver::Plots())
				if (FVector2D::DistSquared(P.Centre, FVector2D(X, Y)) < FMath::Square(P.Reach + 400.f)) WallD = FMath::Min(WallD, JeebSilver::WallSD(P, X, Y));
			const float Wall = 1.f - JeebWorld::Smooth(0.f, 260.f, FMath::Max(WallD, 0.f));
			// (2026-11-27, the mountain; owner: "the summit to be mostly grey cobblestone and snow", "snow between the cobbles") grey stones
			// (CobbleGrey) paved over most of the top between the lanes too, with a few ragged gaps, easing into the snow at the rim; the
			// alpha is the snow: whole off the stones, in the joints and patches over the stones on the lanes, thinner where feet wear it
			const FVector2D Pq(X, Y);
			const float Dm = float(FVector2D::Distance(Pq, S->Pos));
			// (2026-11-29, owner: "a lot of repeating patterns": the gaps were same-size round blobs dotted evenly, the snow one even mottle,
			// the rim a hard band) the paving's gaps from noises at three unrelated sizes (two turned), their threshold drifting with a fourth
			// so some gaps are a stride across and some twenty metres; the rim wanders 10 m in and out
			const FVector2D Qa(X * 0.809f - Y * 0.588f, X * 0.588f + Y * 0.809f), Qb(X * 0.259f + Y * 0.966f, -X * 0.966f + Y * 0.259f);
			const float Big = FMath::PerlinNoise2D(Pq / 5200.f + FVector2D(-6.1f, 2.4f));
			const float Gap = FMath::PerlinNoise2D(Qa / 2300.f + FVector2D(3.3f, 1.2f)) + 0.5f * FMath::PerlinNoise2D(Pq / 830.f + FVector2D(-2.1f, 5.7f)) + 0.3f * FMath::PerlinNoise2D(Qb / 310.f + FVector2D(7.7f, -0.6f));
			const float Th = -0.5f + 0.3f * Big;
			const float Rim = Dm + 700.f * FMath::PerlinNoise2D(Qb / 1500.f + FVector2D(1.9f, 4.1f)) + 250.f * FMath::PerlinNoise2D(Pq / 470.f + FVector2D(-3.6f, -8.2f));
			const float Fill = JeebWorld::Smooth(Th - 0.12f, Th + 0.2f, Gap) * JeebWorld::Smooth(6300.f, 5000.f, Rim);
			// (2026-12-06, towns polish: every lane had a 2-3 m strip of bare brown earth along its edge, no snow, where Street fell from 0.4 to 0:
			// half paved, half swept. A snowy town's lanes are stone to their edge and the swept snow lies banked beside them) the stones run to
			// the lane's edge and the swept middle is narrower, so the edge is snow, not mud. -OldSilverLanes: the old edge.
			static const bool bOldLanes = FParse::Param(FCommandLine::Get(), TEXT("OldSilverLanes"));
			const float Lane = bOldLanes ? FMath::Clamp(Street * 2.f, 0.f, 1.f) : JeebWorld::Smooth(0.3f, 0.6f, Street);
			const float Paved = FMath::Max(bOldLanes ? Street : JeebWorld::Smooth(0.12f, 0.35f, Street), 0.95f * JeebWorld::Smooth(0.25f, 0.55f, Fill));   // (2026-11-29: stones or snow, no wide half-paved band of bare earth)
			// drifts tens of metres across: deeper in the dips (the ground's curve over 6 m), thin on the crowns and steep ground, broken at
			// three more unrelated sizes; on the stones it runs from the joints only to nearly whole
			const float Hc = JeebTerrain::DrawnHeight(X, Y);
			const float Curve = (0.25f * (JeebTerrain::DrawnHeight(X + 600.f, Y) + JeebTerrain::DrawnHeight(X - 600.f, Y) + JeebTerrain::DrawnHeight(X, Y + 600.f) + JeebTerrain::DrawnHeight(X, Y - 600.f)) - Hc) / 60.f;   // (+ in a hollow)
			const float Steep = FMath::Sqrt(DX * DX + DY * DY);
			const float Drift = 0.32f * FMath::PerlinNoise2D(Qa / 3100.f + FVector2D(5.5f, 0.7f)) + 0.18f * FMath::PerlinNoise2D(Pq / 1150.f + FVector2D(-4.2f, 9.1f)) + 0.08f * FMath::PerlinNoise2D(Qb / 260.f + FVector2D(2.2f, 3.3f))
				+ 0.35f * FMath::Clamp(Curve, -1.f, 1.f) - 0.8f * FMath::Max(Steep - 0.12f, 0.f);
			// (2026-11-29, round 3: a snow depth, not a share. The lanes are swept nearly clean (0.1-0.25: bare stones, snow only where a
			// drift crosses); the paved yards between lie under snow (about 0.6) with bare patches where the drift field dips; the material
			// turns the depth into whole patches, M_TL_Ground)
			float Snow = FMath::Min(FMath::Lerp(1.f, 0.6f + 1.2f * Drift, Fill), FMath::Lerp(1.f, 0.17f + 0.25f * Drift, Lane)) - 0.15f * Worn;
			Snow = FMath::Clamp(Snow, 0.05f, 1.f);
			Col.Add(FLinearColor(Paved, FMath::Clamp(Worn, 0.f, 1.f), Wall, Snow));
		}
	int32 Cells = 0;
	for (int32 i = 0; i < N; ++i)
		for (int32 j = 0; j < N; ++j)
		{
			const float CX = O.X + (i + 0.5f) * Step, CY = O.Y + (j + 0.5f) * Step;
			if (FVector2D::DistSquared(S->Pos, FVector2D(CX, CY)) > FMath::Square(Half + 75.f)) continue;   // (a disc: its rim is grass on grass)
			// (2026-11-29: every cell of the disc is drawn. Round 2 drew only cells with stones, but the town site's own ground carries no snow,
			// so the left-out cells showed bare brown earth; off the stones the disc's snow is whole)
			bool bInside = true;   // (a cell wholly inside a building's walls is never seen)
			for (const FVector2D& Q : { FVector2D(CX - 50.f, CY - 50.f), FVector2D(CX + 50.f, CY + 50.f), FVector2D(CX - 50.f, CY + 50.f), FVector2D(CX + 50.f, CY - 50.f) })
				if (!JeebSilver::OnBuilding(Q.X, Q.Y, -0.6f)) { bInside = false; break; }
			if (bInside) continue;
			const int32 A = i * W + j, B = A + W, C = A + 1, D = B + 1;
			Tri.Append({ A, C, B, B, C, D });
			++Cells;
		}
	if (Tri.Num() >= 3)   // (face up as Unreal counts it, as ATownLabTown::BuildGround)
	{
		const FVector Fn = FVector::CrossProduct(V[Tri[1]] - V[Tri[0]], V[Tri[2]] - V[Tri[0]]);
		if (Fn.Z > 0.f) for (int32 t = 0; t < Tri.Num(); t += 3) Swap(Tri[t + 1], Tri[t + 2]);
	}
	SilverGround = NewObject<UProceduralMeshComponent>(this, TEXT("SilverGround"));
	SilverGround->SetupAttachment(GetRootComponent());
	SilverGround->RegisterComponent();
	SilverGround->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, Col, TArray<FProcMeshTangent>(), false);
	SilverGround->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SilverGround->SetCastShadow(false);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/TownLab/M_TL_Ground.M_TL_Ground")))
	{
		SilverGroundMid = UMaterialInstanceDynamic::Create(Mat, this);
		SilverGround->SetMaterial(0, SilverGroundMid);
		SilverGroundMid->SetScalarParameterValue(TEXT("CobbleGrey"), 1.f);   // (2026-11-27: grey stones on the summit, Tools/townlab_build.py)
	}
	else UE_LOG(LogTemp, Warning, TEXT("JEEBSILVER missing /Game/TownLab/M_TL_Ground: no cobbles"));
	UE_LOG(LogTemp, Log, TEXT("JEEBSILVER cobbles: %d cells, %d triangles"), Cells, Tri.Num() / 3);
}

// -SilverSinkScan (test builds, 2026-12-02, owner: "Why is the troll sinking into the ground at Silver Point? The NPCs are sinking too"):
// at 20 s and 45 s, traces straight down over the village and the mountain's upper slopes (2 m grid, 140 m round the middle) and
// compares the solid ground hit with the drawn ground (DrawnHeight) and the height function; then every character within 300 m:
// where his feet are, the solid under him, the drawn ground there and the lowest point of his drawn mesh. Logs JEEBSINK.
void AOpenWorld::TickSinkScan()
{
#if !UE_BUILD_SHIPPING
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("SilverSinkScan"));
	static int32 Done = 0;
	if (!bOn || Done >= 2) return;
	const float T = GetWorld()->GetTimeSeconds();
	static bool bMoved = false;
	if (!bMoved && T > 12.f) { bMoved = true; const FVector2D M = JeebOpen::SilverMid(); if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) if (APawn* P = PC->GetPawn()) P->TeleportTo(FVector(M.X + 1500.f, M.Y + 300.f, JeebTerrain::HeightAt(M.X + 1500.f, M.Y + 300.f) + 300.f), FRotator::ZeroRotator); }
	if (T < (Done == 0 ? 20.f : 45.f)) return;
	++Done;
	const FVector2D Mid = JeebOpen::SilverMid();
	UWorld* W = GetWorld();
	FCollisionQueryParams Q(TEXT("JeebSink"), true);
	for (TActorIterator<APawn> It(W); It; ++It) Q.AddIgnoredActor(*It);
	int32 N = 0, Miss = 0, Over10 = 0, Over30 = 0, Over100 = 0, Under10 = 0, HOver30 = 0;
	double Sum = 0.0;
	struct FBad { float D; FVector P; FString What; };
	TArray<FBad> Worst;
	TMap<FString, int32> Hits;
	int32 VilN = 0, VilOver = 0, VilOver30 = 0, VilUnder = 0; double VilSum = 0.0; float VilMin = 0.f; FVector VilMinAt = FVector::ZeroVector;
	for (float X = Mid.X - 14000.f; X <= Mid.X + 14000.f; X += 200.f)
		for (float Y = Mid.Y - 14000.f; Y <= Mid.Y + 14000.f; Y += 200.f)
		{
			if (FVector2D::DistSquared(FVector2D(X, Y), Mid) > FMath::Square(14000.f)) continue;
			const float Hd = JeebTerrain::DrawnHeight(X, Y), Hh = JeebTerrain::HeightAt(X, Y);
			FHitResult H;
			if (!W->LineTraceSingleByChannel(H, FVector(X, Y, Hh + 4000.f), FVector(X, Y, Hh - 6000.f), ECC_Pawn, Q)) { ++Miss; continue; }
			++N;
			const FString What = H.GetComponent() ? FString::Printf(TEXT("%s.%s"), *GetNameSafe(H.GetActor()), *H.GetComponent()->GetName()) : TEXT("?");
			Hits.FindOrAdd(FString::Printf(TEXT("%s/%s"), H.GetActor() ? *H.GetActor()->GetClass()->GetName() : TEXT("?"), H.GetComponent() ? *H.GetComponent()->GetClass()->GetName() : TEXT("?")))++;
			const float D = Hd - H.ImpactPoint.Z;   // + : the solid lies under the drawn ground (feet sink)
			Sum += D;
			if (D > 10.f) ++Over10; if (D > 30.f) ++Over30; if (D > 100.f) ++Over100; if (D < -10.f) ++Under10;
			if (Hh - H.ImpactPoint.Z > 30.f) ++HOver30;
			const float Rm = FVector2D::Distance(FVector2D(X, Y), Mid) / 100.f;
			if (Rm < 75.f) { ++VilN; VilSum += D; if (D < -10.f) ++VilOver; if (D < -30.f) ++VilOver30; if (D > 10.f) ++VilUnder; if (D < VilMin) { VilMin = D; VilMinAt = H.ImpactPoint; } }
			if (D > 10.f) { Worst.Add({ D, H.ImpactPoint, What }); }   // (only where the solid is under the drawn ground: the cliff's moved wall points stand out the other way and are expected)
		}
	Worst.Sort([](const FBad& A, const FBad& B) { return A.D > B.D; });
	UE_LOG(LogTemp, Display, TEXT("JEEBSINK middle %.0f %.0f, top %.0f"), Mid.X, Mid.Y, JeebOpen::SilverTop);
	UE_LOG(LogTemp, Display, TEXT("JEEBSINK village (75 m): %d points, drawn minus solid mean %.1f cm; solid over DrawnHeight by >10 cm %d, >30 cm %d; under by >10 cm %d; most over %.0f cm at %.0f %.0f %.0f"), VilN, VilN ? VilSum / VilN : 0.0, VilOver, VilOver30, VilUnder, VilMin, VilMinAt.X, VilMinAt.Y, VilMinAt.Z);
	UE_LOG(LogTemp, Display, TEXT("JEEBSINK ground scan at %.0f s: %d points (%d missed), drawn minus solid mean %.1f cm; solid under drawn by >10 cm %d, >30 cm %d, >1 m %d; over drawn by >10 cm %d; HeightAt over solid by >30 cm %d"),
		T, N, Miss, N ? Sum / N : 0.0, Over10, Over30, Over100, Under10, HOver30);
	for (const TPair<FString, int32>& P : Hits) UE_LOG(LogTemp, Display, TEXT("JEEBSINK hit %s x%d"), *P.Key, P.Value);
	for (int32 i = 0; i < FMath::Min(15, Worst.Num()); ++i)
		UE_LOG(LogTemp, Display, TEXT("JEEBSINK worst %.0f cm at %.0f %.0f %.0f (%.0f m from the middle) on %s"), Worst[i].D, Worst[i].P.X, Worst[i].P.Y, Worst[i].P.Z, FVector2D::Distance(FVector2D(Worst[i].P), Mid) / 100.f, *Worst[i].What);
	for (TActorIterator<ACharacter> It(W); It; ++It)
	{
		ACharacter* C = *It;
		const FVector L = C->GetActorLocation();
		if (FVector2D::Distance(FVector2D(L), Mid) > 30000.f) continue;
		const float Half = C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		FCollisionQueryParams Q2(TEXT("JeebSink2"), true, C);
		FHitResult H;
		const bool bHit = W->LineTraceSingleByChannel(H, L, L - FVector(0.f, 0.f, Half + 3000.f), ECC_Pawn, Q2);
		float MeshLow = 0.f;
		if (C->GetMesh()) MeshLow = C->GetMesh()->Bounds.GetBox().Min.Z;
		UE_LOG(LogTemp, Display, TEXT("JEEBSINK char %s at %.0f %.0f: feet %.0f, solid %s, drawn %.0f (feet minus drawn %.0f cm), mesh origin %.0f cm over feet, mesh bounds low %.0f cm over feet, moving %d"),
			*C->GetName(), L.X, L.Y, L.Z - Half, bHit ? *FString::Printf(TEXT("%.0f"), H.ImpactPoint.Z) : TEXT("none"), JeebTerrain::DrawnHeight(L.X, L.Y), L.Z - Half - JeebTerrain::DrawnHeight(L.X, L.Y),
			C->GetMesh() ? C->GetMesh()->GetComponentLocation().Z - (L.Z - Half) : 0.f, MeshLow - (L.Z - Half), C->GetCharacterMovement() ? int32(C->GetCharacterMovement()->MovementMode) : -1);
	}
	int32 NpcN = 0;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		AActor* A = *It;
		if (A->IsA<ACharacter>() || !A->GetClass()->GetName().Contains(TEXT("Npc"))) continue;
		const FVector L = A->GetActorLocation();
		if (FVector2D::Distance(FVector2D(L), Mid) > 9000.f || ++NpcN > 25) continue;
		FCollisionQueryParams Q2(TEXT("JeebSink3"), true, A);
		FHitResult H;
		const bool bHit = W->LineTraceSingleByChannel(H, L + FVector(0.f, 0.f, 300.f), L - FVector(0.f, 0.f, 3000.f), ECC_Pawn, Q2);
		const FBox B = A->GetComponentsBoundingBox(false);
		UE_LOG(LogTemp, Display, TEXT("JEEBSINK npc %s at %.0f %.0f: actor z %.0f, solid %s (actor minus solid %.0f cm), drawn %.0f, body bounds low %.0f"),
			*A->GetName(), L.X, L.Y, L.Z, bHit ? *FString::Printf(TEXT("%.0f"), H.ImpactPoint.Z) : TEXT("none"), bHit ? L.Z - H.ImpactPoint.Z : 0.f, JeebTerrain::DrawnHeight(L.X, L.Y), B.IsValid ? B.Min.Z : 0.f);
	}
#endif
}
