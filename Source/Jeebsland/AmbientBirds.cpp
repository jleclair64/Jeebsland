#include "AmbientBirds.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "DayNight.h"
#include "Canopy.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "CollisionQueryParams.h"

// The ambient birds (AmbientBirds.h)
namespace
{
	TAutoConsoleVariable<int32> CVarBirds(TEXT("jeeb.Birds"), 1, TEXT("Small flocks of birds over the woods, meadows and towns by day (2026-12-08): 1 on, 0 none. Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarBirdSize(TEXT("jeeb.Birds.Size"), 1.f, TEXT("The birds' size, times their own (1: the crows about 34 cm long and 70 cm across the wings; the songbirds 0.55 of that). Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarBirdScare(TEXT("jeeb.Birds.Scare"), 12.f, TEXT("Metres: a flock on the ground or a roof bursts up and away when you (or the camera) come this near (0 never). Live."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarBirdLand(TEXT("jeeb.Birds.Land"), 1, TEXT("1: flocks come down now and then onto roofs, perches and open ground; 0: they only wheel. Live."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarBirdTest(TEXT("jeeb.Birds.Test"), 0, TEXT("Test pictures: 1 brings the first flock wheeling round a point 15 m in front of the camera, 3 m over it; 2 lands it 14 m ahead (then jeeb.Birds.Scare 20 scares it); 3 the model stand (a crow flying, one perched and a songbird, turning 1.7 m ahead). Live."), ECVF_Default);
	constexpr int32 FlockCount = 14;
	constexpr float Reach = 30000.f;   // flocks this near the camera are drawn and moved

	// the ground under a point as it is drawn and solid (the terrain's own mesh, a roof, a rock), or HeightAt where nothing is hit
	bool Trace(UWorld* W, const FVector2D& P, float FromZ, float ToZ, FHitResult& Hit)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebBirds), false);
		FCollisionObjectQueryParams O; O.AddObjectTypesToQuery(ECC_WorldStatic);
		return W && W->LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, FromZ), FVector(P.X, P.Y, ToZ), O, Q);
	}
}

TArray<FVector> AAmbientBirds::Homes;

AAmbientBirds::AAmbientBirds()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAmbientBirds::BeginPlay()
{
	Super::BeginPlay();
	if (IsNetMode(NM_DedicatedServer)) { SetActorTickEnabled(false); return; }
	using namespace JeebWorld;
	FlyMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Birds/SM_CrowFly.SM_CrowFly"));
	PerchMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Birds/SM_CrowPerch.SM_CrowPerch"));
	SongFlyMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Birds/SM_SongFly.SM_SongFly"));
	SongPerchMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Birds/SM_SongPerch.SM_SongPerch"));
	if (!FlyMesh || !PerchMesh || !SongFlyMesh || !SongPerchMesh) { UE_LOG(LogTemp, Warning, TEXT("JEEBBIRDS no /Game/Birds (run Tools/BuildBirds.ps1): no birds")); SetActorTickEnabled(false); return; }
	FRandomStream R(0xB1D5);
	Homes.Reset();
	auto AddFlock = [&](const FVector2D& H, bool bTown)
	{
		FFlock F;
		F.Home = H; F.bTown = bTown;
		F.Height = bTown ? R.FRandRange(900.f, 1500.f) : R.FRandRange(1200.f, 2600.f);
		F.R1 = bTown ? R.FRandRange(2500.f, 4000.f) : R.FRandRange(3500.f, 7000.f);
		F.R2 = bTown ? R.FRandRange(2000.f, 3500.f) : R.FRandRange(2500.f, 5000.f);
		const float W = R.FRandRange(0.02f, 0.035f);
		F.W = W * (R.FRand() < 0.5f ? -1.f : 1.f); F.Phase = R.FRandRange(0.f, 2.f * PI);
		F.bSmall = (Flocks.Num() % 2) == 1;
		F.Ground = JeebTerrain::HeightAt(H.X, H.Y);
		F.Rs.Initialize(int32(0x5EED + Flocks.Num() * 7919));
		F.Until = R.FRandRange(10.f, 50.f);
		const int32 Num = F.bSmall ? R.RandRange(6, 9) : R.RandRange(4, 7);
		F.First = Birds.Num(); F.Num = Num;
		for (int32 i = 0; i < Num; ++i)
		{
			FBird B;
			B.Radius = R.FRandRange(350.f, 900.f) * (F.bSmall ? 0.7f : 1.f);
			B.Speed = (F.W < 0.f ? -1.f : 1.f) * R.FRandRange(550.f, 750.f) / B.Radius;   // (about 6-7 m/s round the flock's middle)
			B.Phase = R.FRandRange(0.f, 2.f * PI);
			B.Bob = R.FRandRange(0.f, 2.f * PI);
			B.Tilt = R.FRandRange(-250.f, 250.f);
			B.FlapPhase = R.FRand();
			B.Rate = F.bSmall ? R.FRandRange(38.f, 46.f) : R.FRandRange(20.f, 26.f);
			B.bSong = F.bSmall;
			Birds.Add(B);
			UStaticMesh* const Fly = F.bSmall ? SongFlyMesh : FlyMesh;
			UMaterialInterface* const Base = Fly->GetMaterial(0);
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(GetRootComponent());
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Fly);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->bAffectDistanceFieldLighting = false;
			C->SetReceivesDecals(false);
			C->SetVisibility(false);
			C->RegisterComponent();
			UMaterialInstanceDynamic* M = nullptr;
			if (Base)
			{
				M = UMaterialInstanceDynamic::Create(Base, this);
				M->SetScalarParameterValue(TEXT("Phase"), B.FlapPhase * 6.2832f);
				M->SetScalarParameterValue(TEXT("Rate"), B.Rate);
				M->SetScalarParameterValue(TEXT("Amp"), 0.f);
				C->SetMaterial(0, M);
			}
			Bodies.Add(C); Mats.Add(M);
		}
		Homes.Add(FVector(H.X, H.Y, F.Ground + F.Height));
		UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS flock %d: %d %s round %.0f %.0f, %.0f m up%s"), Flocks.Num(), Num, F.bSmall ? TEXT("songbirds") : TEXT("crows"), H.X, H.Y, F.Height / 100.f, bTown ? TEXT(" (a town's)") : TEXT(""));
		Flocks.Add(F);
	};
	// Homes: a fixed seed, over land (not water, the sea or the high snow), at least 120 m apart
	TArray<FVector2D> Picked;
	for (int32 Try = 0; Try < 400 && Picked.Num() < FlockCount; ++Try)
	{
		const FVector2D H(R.FRandRange(MinX + 8000.f, MaxX - 8000.f), R.FRandRange(MinY + 8000.f, MaxY - 8000.f));
		if (WaterEdge(H.X, H.Y) < 1500.f || H.Y > CoastY(H.X) - 3000.f) continue;
		if (JeebTerrain::HeightAt(H.X, H.Y) > RiverLevel + 9000.f) continue;
		bool bNear = false;
		for (const FVector2D& P : Picked) if (FVector2D::Distance(P, H) < 12000.f) bNear = true;
		if (bNear) continue;
		Picked.Add(H);
	}
	for (const FVector2D& H : Picked) AddFlock(H, false);
	for (const FTown& T : Towns()) AddFlock(T.Pos, true);   // one at each town, low over the roofs
	UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS %d flocks, %d birds"), Flocks.Num(), Birds.Num());
}

void AAmbientBirds::SetPerched(int32 i, bool bPerched)
{
	FBird& B = Birds[i];
	if (B.bPerched == bPerched) return;
	B.bPerched = bPerched;
	UStaticMesh* const Mesh = B.bSong ? (bPerched ? SongPerchMesh : SongFlyMesh) : (bPerched ? PerchMesh : FlyMesh);
	if (Bodies[i]) Bodies[i]->SetStaticMesh(Mesh);
	// (each body has its own painted texture: the bird's material instance takes the new body's)
	UTexture* Tex = nullptr;
	if (Mats.IsValidIndex(i) && Mats[i] && Mesh && Mesh->GetMaterial(0) && Mesh->GetMaterial(0)->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Tex")), Tex) && Tex)
		Mats[i]->SetTextureParameterValue(TEXT("Tex"), Tex);
}

// Where a flock comes down: a roof or other high perch now and then (towns more often), else open level ground (a road or path first,
// where the grass is short), away from water and from under the trees; each bird its own spot round it, each traced onto what is there
bool AAmbientBirds::ChooseSpot(FFlock& F, const FVector& Mid, const FVector& Cam, const FRotator& CamRot, bool bTestSpot)
{
	using namespace JeebWorld;
	UWorld* W = GetWorld();
	FHitResult Hit;
	bool bFound = false;
	F.bRoof = false;
	if (bTestSpot)
	{
		FVector2D P = FVector2D(Cam) + FVector2D(FRotator(0.f, CamRot.Yaw, 0.f).Vector()) * 1400.f;
		// (on the nearest road or path within 6 m of that, where the grass is short, as the real choice prefers)
		float BestD = 1.0e9f; FVector2D BestP = P;
		for (float Dx = -600.f; Dx <= 600.f; Dx += 100.f)
			for (float Dy = -600.f; Dy <= 600.f; Dy += 100.f)
				if (JeebTerrain::PathClearance(P.X + Dx, P.Y + Dy) < 80.f && Dx * Dx + Dy * Dy < BestD) { BestD = Dx * Dx + Dy * Dy; BestP = P + FVector2D(Dx, Dy); }
		P = BestP;
		const float G = JeebTerrain::HeightAt(P.X, P.Y);
		F.Spot = Trace(W, P, G + 3000.f, G - 300.f, Hit) ? Hit.ImpactPoint : FVector(P.X, P.Y, G);
		bFound = true;
	}
	if (!bFound && F.Rs.FRand() < (F.bTown ? 0.7f : 0.3f))
		for (int32 Try = 0; Try < 14 && !bFound; ++Try)
		{
			const FVector2D P = FVector2D(Mid) + FVector2D(F.Rs.FRandRange(-4500.f, 4500.f), F.Rs.FRandRange(-4500.f, 4500.f));
			const float G = JeebTerrain::HeightAt(P.X, P.Y);
			if (!Trace(W, P, G + 4000.f, G - 200.f, Hit) || !Hit.GetComponent()) continue;
			if (Cast<UProceduralMeshComponent>(Hit.GetComponent())) continue;   // (the terrain itself: that is ground, not a perch)
			if (Hit.ImpactPoint.Z < G + 250.f || Hit.ImpactNormal.Z < 0.55f) continue;
			F.Spot = Hit.ImpactPoint; F.bRoof = true; bFound = true;
		}
	for (int32 Pass = 0; Pass < 2 && !bFound; ++Pass)
		for (int32 Try = 0; Try < 24 && !bFound; ++Try)
		{
			const FVector2D P = FVector2D(Mid) + FVector2D(F.Rs.FRandRange(-5000.f, 5000.f), F.Rs.FRandRange(-5000.f, 5000.f));
			if (WaterEdge(P.X, P.Y) < 600.f || JeebCanopy::Cover(P.X, P.Y) > 0.15f) continue;
			if (Pass == 0 && JeebTerrain::PathClearance(P.X, P.Y) > 250.f) continue;   // (first try the roads and paths)
			const float G = JeebTerrain::HeightAt(P.X, P.Y);
			if (FMath::Abs(JeebTerrain::HeightAt(P.X + 200.f, P.Y) - G) > 70.f || FMath::Abs(JeebTerrain::HeightAt(P.X, P.Y + 200.f) - G) > 70.f) continue;
			if (!Trace(W, P, G + 600.f, G - 300.f, Hit) || !Cast<UProceduralMeshComponent>(Hit.GetComponent())) continue;   // (the ground, nothing over it)
			F.Spot = Hit.ImpactPoint; bFound = true;
		}
	if (!bFound) return false;
	// each bird's own spot, traced onto what is there (on a roof, one that would fall off its edge stands nearer the middle)
	const float Spread = F.bRoof ? 110.f : (F.bSmall ? 160.f : 260.f);
	for (int32 i = 0; i < F.Num; ++i)
	{
		FBird& B = Birds[F.First + i];
		const FVector2D P = FVector2D(F.Spot) + FVector2D(F.Rs.FRandRange(-Spread, Spread), F.Rs.FRandRange(-Spread, Spread));
		if (Trace(W, P, F.Spot.Z + 250.f, F.Spot.Z - 250.f, Hit) && FMath::Abs(Hit.ImpactPoint.Z - F.Spot.Z) < 60.f && Hit.ImpactNormal.Z > 0.5f) B.Slot = Hit.ImpactPoint;
		else B.Slot = F.Spot + FVector(F.Rs.FRandRange(-30.f, 30.f), F.Rs.FRandRange(-30.f, 30.f), 0.f);
		B.NextAct = 0.f;
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS flock %d comes down %s at %.0f %.0f %.0f"), int32(&F - Flocks.GetData()), F.bRoof ? TEXT("on a perch") : TEXT("on the ground"), F.Spot.X, F.Spot.Y, F.Spot.Z);
	return true;
}

void AAmbientBirds::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Dt <= 0.f) return;
	Dt = FMath::Min(Dt, 0.1f);
	FVector Cam(1.0e9f), PawnAt(1.0e9f);
	FRotator CamRot = FRotator::ZeroRotator;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())   // (looks only: this machine's own view and pawn)
	{
		if (PC->PlayerCameraManager) { Cam = PC->PlayerCameraManager->GetCameraLocation(); CamRot = PC->PlayerCameraManager->GetCameraRotation(); }
		if (const APawn* P = PC->GetPawn()) PawnAt = P->GetActorLocation();
	}
	const int32 Test = Cam.X < 1.0e8f ? CVarBirdTest.GetValueOnGameThread() : 0;
	const bool bAll = CVarBirds.GetValueOnGameThread() != 0 && ADayNight::Night < 0.6f;
	const float Size = FMath::Clamp(CVarBirdSize.GetValueOnGameThread(), 0.05f, 4.f);
	const float Scare = FMath::Max(0.f, CVarBirdScare.GetValueOnGameThread()) * 100.f;
	const bool bLand = CVarBirdLand.GetValueOnGameThread() != 0;
	const float T = GetWorld()->GetTimeSeconds();
	const bool bTestLand = Test == 2 && LastTest != 2;
	const bool bLeftStand = LastTest == 3 && Test != 3;   // (off the model stand: the two flocks start afresh)
	LastTest = Test;
	for (int32 f = 0; f < Flocks.Num(); ++f)
	{
		FFlock& F = Flocks[f];
		if (Test == 3 && f <= 1)   // (test pictures, the model stand: a crow flying and one perched, and a songbird, turning slowly 1.7 m ahead)
		{
			const FRotator YawR(0.f, CamRot.Yaw, 0.f);
			const FVector At = Cam + YawR.Vector() * 170.f - FVector(0.f, 0.f, 35.f), Rt = FRotationMatrix(YawR).GetUnitAxis(EAxis::Y);
			const float SizeF = Size * (F.bSmall ? 0.55f : 1.f);
			F.bOn = true;
			for (int32 i = 0; i < F.Num; ++i)
			{
				UStaticMeshComponent* C = Bodies[F.First + i];
				const bool bShow = i < (f == 0 ? 2 : 1);
				C->SetVisibility(bShow);
				if (!bShow) continue;
				const bool bFlyer = f == 0 && i == 0;
				SetPerched(F.First + i, !bFlyer);
				const FVector P = bFlyer ? At - Rt * 50.f + FVector(0.f, 0.f, 25.f) : At + Rt * (f == 0 ? 5.f : 50.f) - FVector(0.f, 0.f, 20.f);
				C->SetWorldLocationAndRotation(P, FRotator(0.f, T * 40.f + 90.f * (i + 2 * f), 0.f));
				C->SetWorldScale3D(FVector(SizeF));
				if (UMaterialInstanceDynamic* M = Mats[F.First + i]) M->SetScalarParameterValue(TEXT("Amp"), bFlyer ? 22.f : 0.f);
			}
			continue;
		}
		const bool bTestFlock = Test != 0 && f == 0;
		const bool bOn = bAll && (bTestFlock || FVector2D::Distance(FVector2D(Cam), F.Home) < Reach);
		if (bLeftStand && f <= 1) F.bOn = !bOn;
		if (bOn != F.bOn)
		{
			F.bOn = bOn;
			for (int32 i = 0; i < F.Num; ++i) { Bodies[F.First + i]->SetVisibility(bOn); Birds[F.First + i].bFresh = true; SetPerched(F.First + i, false); }
			F.State = EState::Fly; F.Until = T + F.Rs.FRandRange(15.f, 45.f);
		}
		if (!bOn) continue;
		// the flock's middle (2026-12-09): flown like a bird, not drawn round a loop. Its heading wanders; now and then it holds a turn
		// (the flock wheels, a turn or two) or swerves hard for a second or two (the whole flock leans over together, the outer birds
		// catching up); past its range from home it is turned back. Kept 15 m clear of the ground under it, rising and falling slowly.
		if (!F.bMidSet) { F.bMidSet = true; F.Mid = F.Home + FVector2D(FMath::Cos(F.Phase), FMath::Sin(F.Phase)) * F.R2 * 0.5f; F.Head = F.Phase + 1.6f; F.NextTurn = 0.f; }
		const float FlockSpeed = F.bSmall ? 760.f : 640.f;
		if (T > F.NextTurn)
		{
			const float Roll = F.Rs.FRand(), Side = F.Rs.FRand() < 0.5f ? -1.f : 1.f;
			if (Roll < 0.22f) { F.TurnWant = Side * F.Rs.FRandRange(1.0f, 1.6f); F.NextTurn = T + F.Rs.FRandRange(0.9f, 2.0f); }          // a swerve
			else if (Roll < 0.45f) { F.TurnWant = Side * F.Rs.FRandRange(0.4f, 0.7f); F.NextTurn = T + F.Rs.FRandRange(7.f, 16.f); }     // a wheel
			else { F.TurnWant = Side * F.Rs.FRandRange(0.f, 0.3f); F.NextTurn = T + F.Rs.FRandRange(2.f, 6.f); }                        // on, bending a little
		}
		{
			float Want = F.TurnWant;
			const FVector2D ToHome = F.Home - F.Mid;
			if (ToHome.SizeSquared() > FMath::Square(F.R1))   // (at the edge of its range: round toward home, however it was turning)
			{
				const float Ang = FMath::FindDeltaAngleRadians(F.Head, FMath::Atan2(ToHome.Y, ToHome.X));
				Want = FMath::Clamp(Ang * 1.2f, -1.1f, 1.1f);
				if (FMath::Abs(Ang) < 0.3f) F.NextTurn = FMath::Min(F.NextTurn, T + 1.5f);
			}
			F.TurnRate = FMath::FInterpTo(F.TurnRate, Want, Dt, 2.2f);
			F.Head = FMath::UnwindRadians(F.Head + F.TurnRate * Dt);
			F.Wave += Dt;
		}
		FVector2D MidV = FVector2D(FMath::Cos(F.Head), FMath::Sin(F.Head)) * FlockSpeed;
		F.Mid += MidV * Dt;
		FVector2D Mid2 = F.Mid;
		float Z = FMath::Max(F.Ground + F.Height + 350.f * FMath::Sin(0.17f * F.Wave + F.Phase) + 180.f * FMath::Sin(0.41f * F.Wave), JeebTerrain::HeightAt(Mid2.X, Mid2.Y) + (F.bTown ? 900.f : 1500.f));
		if (bTestFlock && Test == 1)   // (test pictures: the flock wheels round a point 15 m in front of the camera)
		{
			const float Aw = 0.7f * T;
			Mid2 = FVector2D(Cam) + FVector2D(FRotator(0.f, CamRot.Yaw, 0.f).Vector()) * 1500.f + FVector2D(FMath::Cos(Aw), FMath::Sin(Aw)) * 900.f;
			MidV = FVector2D(-FMath::Sin(Aw), FMath::Cos(Aw)) * 630.f; Z = Cam.Z + 300.f;
			F.Mid = Mid2; F.Head = FMath::UnwindRadians(Aw + 0.5f * PI); F.TurnRate = 0.7f;
		}
		const FVector Mid(Mid2.X, Mid2.Y, Z);
		if (bTestFlock && Test == 1)   // (test pictures: birds far from the wheel are put on it at once instead of flying half a minute in)
			for (int32 i = 0; i < F.Num; ++i) if (FVector::DistSquared(Birds[F.First + i].Pos, Mid) > FMath::Square(6000.f)) Birds[F.First + i].bFresh = true;

		if (bTestFlock && FMath::FloorToInt(T) != FMath::FloorToInt(T - Dt))   // (test pictures: where the test flock is, once a second)
		{
			const FBird& B0 = Birds[F.First];
			UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS test flock: state %d, camera %.0f %.0f %.0f, middle %.0f %.0f %.0f, first bird %.0f %.0f %.0f (%.1f m from the camera, %s, %s)"),
				int32(F.State), Cam.X, Cam.Y, Cam.Z, Mid.X, Mid.Y, Mid.Z, B0.Pos.X, B0.Pos.Y, B0.Pos.Z, FVector::Dist(B0.Pos, Cam) / 100.f,
				Bodies[F.First]->IsVisible() ? TEXT("shown") : TEXT("hidden"), B0.bPerched ? TEXT("perched") : TEXT("flying"));
		}
		// what the flock does next
		if (bTestFlock && bTestLand) { if (ChooseSpot(F, Mid, Cam, CamRot, true)) { F.State = EState::Land; F.Until = T + 1.0e6f; } }
		switch (F.State)
		{
		case EState::Fly:
			if (T > F.Until && !(bTestFlock && Test == 1))
			{
				if (bLand && ChooseSpot(F, Mid, Cam, CamRot, false)) { F.State = EState::Land; F.Until = T + 40.f; }
				else F.Until = T + F.Rs.FRandRange(20.f, 40.f);
			}
			break;
		case EState::Land:
		{
			int32 Down = 0;
			for (int32 i = 0; i < F.Num; ++i) Down += Birds[F.First + i].bPerched ? 1 : 0;
			if (Down == F.Num) { F.State = EState::Ground; F.Until = bTestFlock && Test == 2 ? T + 1.0e6f : T + F.Rs.FRandRange(14.f, 32.f); }
			else if (T > F.Until) { F.State = EState::Fly; F.Until = T + F.Rs.FRandRange(30.f, 60.f); for (int32 i = 0; i < F.Num; ++i) SetPerched(F.First + i, false); }
			break;
		}
		case EState::Ground:
			if (T > F.Until)
			{
				F.State = EState::Fly; F.Until = T + F.Rs.FRandRange(30.f, 70.f);
				for (int32 i = 0; i < F.Num; ++i) { FBird& B = Birds[F.First + i]; SetPerched(F.First + i, false); B.Vel = FRotator(0.f, B.Yaw, 0.f).Vector() * 200.f + FVector(0.f, 0.f, 350.f); }
			}
			break;
		case EState::Scatter:
			if (T > F.Until) { F.State = EState::Fly; F.Until = T + F.Rs.FRandRange(35.f, 70.f); }
			break;
		}
		// scared: a walker (or the camera) near a flock that is down or coming down
		if ((F.State == EState::Ground || F.State == EState::Land) && Scare > 0.f)
		{
			const float D = FMath::Min(FVector::Dist(Cam, F.Spot), FVector::Dist(PawnAt, F.Spot));
			if (D < Scare)
			{
				const FVector From = FVector::Dist(Cam, F.Spot) < FVector::Dist(PawnAt, F.Spot) ? Cam : PawnAt;
				F.Away = FVector(FVector2D(F.Spot - From).GetSafeNormal(), 0.f);
				if (F.Away.IsNearlyZero()) F.Away = FVector(1.f, 0.f, 0.f);
				F.State = EState::Scatter; F.Until = T + 4.5f;
				for (int32 i = 0; i < F.Num; ++i)
				{
					FBird& B = Birds[F.First + i];
					SetPerched(F.First + i, false);
					B.Vel = (F.Away * F.Rs.FRandRange(250.f, 450.f) + FVector(F.Rs.FRandRange(-150.f, 150.f), F.Rs.FRandRange(-150.f, 150.f), F.Rs.FRandRange(350.f, 550.f)));
				}
				UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS flock %d scared up at %.1f m"), f, D / 100.f);
			}
		}

		const float SizeF = Size * (F.bSmall ? 0.55f : 1.f);
		for (int32 i = 0; i < F.Num; ++i)
		{
			FBird& B = Birds[F.First + i];
			UStaticMeshComponent* C = Bodies[F.First + i];
			UMaterialInstanceDynamic* M = Mats[F.First + i];
			// where the flock wants this bird (2026-12-09): its own place in the flock, carried along and turned with the flock's heading
			// (so a swerve swings the whole flock round), drifting slowly within it; no loops of its own any more. In a turn the flock
			// tips: the birds on the outside ride higher.
			const float Ab = B.Phase + 0.12f * B.Speed * T;
			const FVector2D Fw2(FMath::Cos(F.Head), FMath::Sin(F.Head)), Rt2(-Fw2.Y, Fw2.X);
			const float OffF = B.Radius * FMath::Cos(Ab) * 1.25f, OffR = B.Radius * FMath::Sin(Ab) * 0.8f;
			const FVector2D Slot2 = Mid2 + Fw2 * OffF + Rt2 * OffR;
			const FVector WheelP(Slot2.X, Slot2.Y, Mid.Z + 0.6f * B.Tilt * FMath::Sin(Ab + B.Bob) + 90.f * FMath::Sin(0.7f * T + B.Bob) - OffR * FMath::Clamp(F.TurnRate * 0.45f, -0.5f, 0.5f));
			// (its place moves with the middle, and round it as the flock turns)
			const FVector WheelV(MidV + (Fw2 * -OffR + Rt2 * OffF) * F.TurnRate, 0.f);
			if (B.bFresh) { B.Pos = WheelP; B.Vel = WheelV; B.Yaw = FMath::RadiansToDegrees(FMath::Atan2(WheelV.Y, WheelV.X)); }

			if (B.bPerched)
			{
				// on the ground or a roof: now and then a hop, a peck or a turn
				if (T >= B.NextAct && B.ActT < 0.f)
				{
					const float Roll = F.Rs.FRand();
					B.Act = Roll < 0.35f ? 1 : (Roll < 0.8f ? 2 : 3);   // hop, peck, turn
					B.ActT = 0.f; B.ActLen = B.Act == 1 ? 0.28f : (B.Act == 2 ? 0.35f : 0.2f);
					B.HopFrom = B.Pos;
					const float Hy = B.Yaw + F.Rs.FRandRange(-70.f, 70.f);
					FVector To = B.Slot + FRotator(0.f, Hy, 0.f).Vector() * (F.bRoof ? 0.f : 18.f * SizeF);
					if (B.Act == 1 && !F.bRoof) { FHitResult H; if (Trace(GetWorld(), FVector2D(To), To.Z + 100.f, To.Z - 100.f, H)) To.Z = H.ImpactPoint.Z; B.Slot = To; }
					B.HopTo = B.Act == 1 ? B.Slot : B.Pos;
					if (B.Act != 2) B.Yaw = Hy;
					B.NextAct = T + F.Rs.FRandRange(1.2f, 4.5f);
				}
				float PeckPitch = 0.f, HopZ = 0.f;
				if (B.ActT >= 0.f)
				{
					B.ActT += Dt;
					const float K = FMath::Clamp(B.ActT / B.ActLen, 0.f, 1.f);
					if (B.Act == 1) { B.Pos = FMath::Lerp(B.HopFrom, B.HopTo, K); HopZ = 10.f * SizeF * FMath::Sin(PI * K); }
					if (B.Act == 2) PeckPitch = -38.f * FMath::Sin(PI * K);
					if (K >= 1.f) B.ActT = -1.f;
				}
				C->SetWorldLocationAndRotation(B.Pos + FVector(0.f, 0.f, HopZ), FRotator(PeckPitch, B.Yaw, 0.f));
				C->SetWorldScale3D(FVector(SizeF));
				if (M) M->SetScalarParameterValue(TEXT("Amp"), 0.f);
				B.bFresh = false;
				continue;
			}

			// steering: a wanted velocity, reached with a limited turn of speed
			FVector Want; float Accel = 1600.f;
			float FlapWant = 0.f;
			if (F.State == EState::Fly)
			{
				Want = WheelV + (WheelP - B.Pos) * 1.2f;
				const float X = FMath::Frac(T / (4.4f + 1.6f * B.FlapPhase) + B.FlapPhase);   // wings (2026-12-09, owner): beating 75% of the time, then a glide of 1.1-1.5 s
				FlapWant = FMath::SmoothStep(0.f, 0.04f, X) * (1.f - FMath::SmoothStep(0.72f, 0.76f, X));
				if (B.Vel.Z > 150.f) FlapWant = 1.f;
			}
			else if (F.State == EState::Land)
			{
				const FVector D = B.Slot - B.Pos;
				const float Dist = D.Size();
				const FVector Aim = B.Slot + FVector(0.f, 0.f, FMath::Min(0.3f * Dist, 400.f));
				const float Sp = FMath::Min(850.f, 0.9f * Dist + 40.f);
				Want = (Aim - B.Pos).GetSafeNormal() * Sp;
				Accel = Dist < 400.f ? 2600.f : 1600.f;
				FlapWant = Dist < 350.f ? 1.f : (B.Vel.Z > 0.f ? 1.f : 0.f);   // (glides in, beats to brake at the end)
				if (Dist < 35.f && B.Vel.Size() < 300.f)
				{
					SetPerched(F.First + i, true);
					B.Pos = B.Slot; B.Vel = FVector::ZeroVector; B.NextAct = T + F.Rs.FRandRange(0.5f, 2.f); B.ActT = -1.f;
					continue;
				}
			}
			else   // scattering: up and away from what scared it, beating hard
			{
				Want = F.Away * 900.f + FVector(0.f, 0.f, 450.f) + FVector(FMath::Cos(B.Phase), FMath::Sin(B.Phase), 0.f) * 200.f;
				Accel = 2200.f;
				FlapWant = 1.f;
			}
			const FVector DV = Want - B.Vel;
			B.Vel += DV.GetClampedToMaxSize(Accel * Dt);
			B.Vel = B.Vel.GetClampedToMaxSize(1400.f);
			B.Pos += B.Vel * Dt;
			if (F.State != EState::Land) B.Pos.Z = FMath::Max(B.Pos.Z, JeebTerrain::HeightAt(B.Pos.X, B.Pos.Y) + 150.f);
			// facing the way it flies, banking into its turns
			const float Hs = FVector2D(B.Vel).Size();
			float YawRate = 0.f;
			if (Hs > 40.f)
			{
				const float NewYaw = FMath::RadiansToDegrees(FMath::Atan2(B.Vel.Y, B.Vel.X));
				YawRate = FMath::FindDeltaAngleDegrees(B.Yaw, NewYaw) / Dt;
				B.Yaw = B.bFresh ? NewYaw : B.Yaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(B.Yaw, NewYaw), -400.f * Dt, 400.f * Dt);
			}
			const float WantPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(B.Vel.Z, FMath::Max(Hs, 100.f))), -30.f, 35.f);
			const float WantBank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(FMath::DegreesToRadians(YawRate) * Hs / 980.f)), -50.f, 50.f);   // (tan(bank) = turn rate x speed / g)
			B.Pitch = B.bFresh ? WantPitch : FMath::FInterpTo(B.Pitch, WantPitch, Dt, 4.f);
			B.Bank = B.bFresh ? WantBank : FMath::FInterpTo(B.Bank, WantBank, Dt, 3.f);
			B.Flap = B.bFresh ? FlapWant : FMath::FInterpTo(B.Flap, FlapWant, Dt, 7.f);
			B.bFresh = false;
			C->SetWorldLocationAndRotation(B.Pos, FRotator(B.Pitch, B.Yaw, B.Bank));
			C->SetWorldScale3D(FVector(SizeF));
			if (M) M->SetScalarParameterValue(TEXT("Amp"), 22.f * B.Flap);   // (the rate stays: changing it mid-beat would jump the wings)
		}
	}
}
