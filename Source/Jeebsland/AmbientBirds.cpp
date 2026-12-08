#include "AmbientBirds.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "DayNight.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"

// The ambient birds (AmbientBirds.h)
namespace
{
	TAutoConsoleVariable<int32> CVarBirds(TEXT("jeeb.Birds"), 1, TEXT("Small flocks of birds over the woods and meadows by day (2026-12-08): 1 on, 0 none. Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarBirdSize(TEXT("jeeb.Birds.Size"), 0.28f, TEXT("The birds' size, times the eagle's (0.28: about 55 cm across the wings, a crow). Live."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarBirdTest(TEXT("jeeb.Birds.Test"), 0, TEXT("Test pictures: 1 brings the first flock round a point 15 m in front of the camera, 3 m over it. Live."), ECVF_Default);
	constexpr int32 FlockCount = 14;
	constexpr float Reach = 30000.f;   // flocks this near the camera are drawn and moved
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
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Animals/SM_EagleFly.SM_EagleFly"));
	if (!Mesh) { UE_LOG(LogTemp, Warning, TEXT("JEEBBIRDS no /Game/Animals/SM_EagleFly: no birds")); SetActorTickEnabled(false); return; }
	UMaterialInterface* Base = Mesh->GetMaterial(0);
	// Homes: a fixed seed, over land (not water, the sea or the high snow), at least 120 m apart
	FRandomStream R(0xB1D5);
	Homes.Reset();
	for (int32 Try = 0; Try < 400 && Flocks.Num() < FlockCount; ++Try)
	{
		const FVector2D H(R.FRandRange(MinX + 8000.f, MaxX - 8000.f), R.FRandRange(MinY + 8000.f, MaxY - 8000.f));
		const float Height = R.FRandRange(1200.f, 2600.f), R1 = R.FRandRange(3500.f, 7000.f), R2 = R.FRandRange(2500.f, 5000.f), W = R.FRandRange(0.02f, 0.035f), Ph = R.FRandRange(0.f, 2.f * PI);
		const int32 Num = R.RandRange(5, 8);
		if (WaterEdge(H.X, H.Y) < 1500.f || H.Y > CoastY(H.X) - 3000.f) continue;
		const float G = JeebTerrain::HeightAt(H.X, H.Y);
		if (G > RiverLevel + 9000.f) continue;
		bool bNear = false;
		for (const FFlock& F : Flocks) if (FVector2D::Distance(F.Home, H) < 12000.f) bNear = true;
		if (bNear) continue;
		FFlock F;
		F.Home = H; F.Height = Height; F.Ground = G; F.R1 = R1; F.R2 = R2; F.W = W * (R.FRand() < 0.5f ? -1.f : 1.f); F.Phase = Ph;
		F.First = Birds.Num(); F.Num = Num;
		for (int32 i = 0; i < Num; ++i)
		{
			FBird B;
			B.Radius = R.FRandRange(350.f, 900.f);
			B.Speed = (F.W < 0.f ? -1.f : 1.f) * R.FRandRange(550.f, 750.f) / B.Radius;   // (about 6-7 m/s round the flock's middle)
			B.Phase = R.FRandRange(0.f, 2.f * PI);
			B.Bob = R.FRandRange(0.f, 2.f * PI);
			B.Tilt = R.FRandRange(-250.f, 250.f);
			B.FlapPhase = R.FRand();
			Birds.Add(B);
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(GetRootComponent());
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->bAffectDistanceFieldLighting = false;
			C->SetVisibility(false);
			C->RegisterComponent();
			UMaterialInstanceDynamic* M = nullptr;
			if (Base)
			{
				M = UMaterialInstanceDynamic::Create(Base, this);
				M->SetScalarParameterValue(TEXT("Phase"), B.FlapPhase * 6.2832f);
				M->SetScalarParameterValue(TEXT("Rate"), 26.f);
				M->SetScalarParameterValue(TEXT("Amp"), 0.f);
				C->SetMaterial(0, M);
			}
			Bodies.Add(C); Mats.Add(M);
		}
		Flocks.Add(F);
		Homes.Add(FVector(H.X, H.Y, G + Height));
		UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS flock %d of %d birds round %.0f %.0f, %.0f m up"), Flocks.Num() - 1, Num, H.X, H.Y, Height / 100.f);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBBIRDS %d flocks, %d birds"), Flocks.Num(), Birds.Num());
}

void AAmbientBirds::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Dt <= 0.f) return;
	FVector Cam(1.0e9f);
	FRotator CamRot = FRotator::ZeroRotator;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->PlayerCameraManager) { Cam = PC->PlayerCameraManager->GetCameraLocation(); CamRot = PC->PlayerCameraManager->GetCameraRotation(); }
	const bool bTest = CVarBirdTest.GetValueOnGameThread() != 0 && Cam.X < 1.0e8f;
	const bool bAll = CVarBirds.GetValueOnGameThread() != 0 && ADayNight::Night < 0.6f;
	const float Size = FMath::Clamp(CVarBirdSize.GetValueOnGameThread(), 0.02f, 2.f);
	static IConsoleVariable* MeshYawVar = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Eagle.MeshYaw"));
	const float MeshYaw = MeshYawVar ? MeshYawVar->GetFloat() : 0.f;
	const float T = GetWorld()->GetTimeSeconds();
	for (int32 f = 0; f < Flocks.Num(); ++f)
	{
		FFlock& F = Flocks[f];
		const bool bTestFlock = bTest && f == 0;
		const bool bOn = bAll && (bTestFlock || FVector2D::Distance(FVector2D(Cam), F.Home) < Reach);
		if (bOn != F.bOn)
		{
			F.bOn = bOn;
			for (int32 i = 0; i < F.Num; ++i) { Bodies[F.First + i]->SetVisibility(bOn); Birds[F.First + i].bFresh = true; }
		}
		if (!bOn) continue;
		// the flock's middle: a slow loop round its home, kept 15 m clear of the ground under it
		const float A = F.Phase + F.W * T;
		FVector2D Mid = F.Home + FVector2D(F.R1 * FMath::Cos(A), F.R2 * FMath::Sin(1.37f * A));
		const float Under = JeebTerrain::HeightAt(Mid.X, Mid.Y);
		float Z = FMath::Max(F.Ground + F.Height, Under + 1500.f);
		if (bTestFlock) { Mid = FVector2D(Cam) + FVector2D(FRotator(0.f, CamRot.Yaw, 0.f).Vector()) * 1500.f; Z = Cam.Z + 300.f; }
		for (int32 i = 0; i < F.Num; ++i)
		{
			FBird& B = Birds[F.First + i];
			const float Ab = B.Phase + B.Speed * T;
			const FVector P(Mid.X + B.Radius * FMath::Cos(Ab), Mid.Y + B.Radius * FMath::Sin(Ab), Z + B.Tilt * FMath::Sin(Ab + B.Bob) + 120.f * FMath::Sin(0.7f * T + B.Bob));
			// heading from the circle's own tangent (plus the flock's drift), so it is exact from the first frame
			const FVector2D Tan = FVector2D(-FMath::Sin(Ab), FMath::Cos(Ab)) * (B.Speed * B.Radius);
			const FVector2D Drift = FVector2D(-F.R1 * FMath::Sin(A), 1.37f * F.R2 * FMath::Cos(1.37f * A)) * F.W;
			const FVector2D Vh = Tan + Drift;
			const float Vz = B.Tilt * FMath::Cos(Ab + B.Bob) * B.Speed;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Vh.Y, Vh.X));
			const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Vz, FMath::Max(Vh.Size(), 100.f))), -25.f, 25.f);
			const float WantBank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(FMath::Square(B.Speed * B.Radius) / (B.Radius * 980.f))), 0.f, 45.f) * (B.Speed > 0.f ? 1.f : -1.f);   // (into the turn, as the eagle banks: + with the yaw turning +)
			B.Bank = B.bFresh ? WantBank : FMath::FInterpTo(B.Bank, WantBank, Dt, 2.f);
			// wings: short bursts of beats between glides
			const float X = FMath::Frac(T / 3.1f + B.FlapPhase);
			const float Want = FMath::SmoothStep(0.f, 0.06f, X) * (1.f - FMath::SmoothStep(0.42f, 0.5f, X));
			B.Flap = B.bFresh ? Want : FMath::FInterpTo(B.Flap, Want, Dt, 6.f);
			B.bFresh = false;
			UStaticMeshComponent* C = Bodies[F.First + i];
			C->SetWorldLocationAndRotation(P, FRotator(Pitch, Yaw + MeshYaw, B.Bank));
			C->SetWorldScale3D(FVector(Size));
			if (Mats[F.First + i]) Mats[F.First + i]->SetScalarParameterValue(TEXT("Amp"), 40.f * B.Flap);
		}
	}
}
