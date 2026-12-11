#include "Fireflies.h"
#include "JeebTuning.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "GroundMask.h"
#include "DayNight.h"
#include "Fill.h"
#include "OakHill.h"
#include "SteeleCreek.h"
#include "Caves.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"

// jeeb.Critters: 1 the fireflies and the frogs (Frogs.cpp) are there, 0 neither
TAutoConsoleVariable<int32> CVarCritters(TEXT("jeeb.Critters"), 1, TEXT("1: night fireflies and the frogs on the river banks and lily pads; 0: neither (to compare frame times)"));
static TAutoConsoleVariable<float> CVarFireflyDensity(TEXT("jeeb.Firefly.Density"), 1.f, TEXT("Fireflies against the usual spread (0 none, 1 as placed, 2 twice as many; live, squares are worked out again)"));
static TAutoConsoleVariable<float> CVarFireflySize(TEXT("jeeb.Firefly.Size"), 1.f, TEXT("Firefly glow size scale (live)"));

AFireflies::AFireflies()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Bugs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bugs"));
	Bugs->SetupAttachment(RootComponent);
	Bugs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bugs->SetCastShadow(false);
	Bugs->bAffectDynamicIndirectLighting = false;
	Bugs->bAffectDistanceFieldLighting = false;
	ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Ball.Succeeded()) Bugs->SetStaticMesh(Ball.Object);
}

void AFireflies::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Flame.M_Flame")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat, this);
		M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.75f, 1.0f, 0.25f));   // a yellow-green glow
		M->SetScalarParameterValue(TEXT("Intensity"), JeebTune::V().FireflyGlow);   // (2026-12-06, owner: 50% dimmer; was 12)
		Bugs->SetMaterial(0, M);
	}
	else UE_LOG(LogTemp, Warning, TEXT("M_Flame is missing: run Tools/BuildMaterials.ps1. Fireflies will not glow."));
	for (int32 i = 0; i < MaxBugs; ++i) Bugs->AddInstance(FTransform(FQuat::Identity, FVector(0, 0, -9000.f), FVector(0.001f)));
	Bugs->SetHasPerInstancePrevTransforms(true);   // motion vectors: a drifting, resizing additive glow smeared under TSR without them
	NowT.Init(FTransform(FQuat::Identity, FVector(0, 0, -9000.f), FVector(0.001f)), MaxBugs); PrevT = NowT; SlotId.Init(0, MaxBugs);
	Bugs->SetVisibility(false);
}

// Grass or woods only: not snow, sand, rock, mud, water, roads, roofs or the towns
bool AFireflies::GoodGround(float X, float Y, float& OutZ)
{
	if (X < JeebWorld::MinX || X > JeebWorld::MaxX || Y < JeebWorld::MinY || Y > JeebWorld::MaxY) return false;
	if (JeebTerrain::NoGroundCover(X, Y) || JeebWorld::NearRiver(X, Y, 400.f) || Y - JeebWorld::CoastY(X) > -600.f) return false;
	if (JeebTerrain::PathClearance(X, Y) < 250.f || JeebTerrain::BuildingNearness(X, Y) > 0.f) return false;
	if (JeebOakHill::Enabled() && JeebOakHill::InBox(X, Y, 0.f)) return false;   // (the town is lit by its lamps)
	if (JeebSteele::InBox(X, Y, 0.f)) return false;
	const float Z = JeebTerrain::DrawnHeight(X, Y);
	const JeebGround::FMask M = JeebGround::At(X, Y, Z, JeebGround::Upness(X, Y), false);
	if (M.Rock > 0.2f || M.Sand > 0.12f || M.Mud > 0.25f || M.Snow > 0.02f || M.Worn > 0.3f) return false;
	if (JeebFill::Covered(X, Y)) return false;
	OutZ = Z;
	return true;
}

void AFireflies::WorkOutCell(int32 I, int32 J)
{
	const int64 Key = (int64(I) << 32) ^ int64(uint32(J));
	TArray<FBug>& List = Cells.Add(Key);
	FRandomStream R(int32(HashCombine(GetTypeHash(I * 7919 + 13), GetTypeHash(J * 104729 + 5))) ^ 0x1F1E);
	const float Dens = CVarFireflyDensity.GetValueOnGameThread();
	const float X0 = I * CellSize, Y0 = J * CellSize;
	// the clump's heart: anywhere in the middle 70% of the square (so it never spills into a neighbour), from the fixed hash, on good ground
	float Cx = 0.f, Cy = 0.f, Cz = 0.f;
	const float Roll = R.FRand();
	bool bFound = false;
	for (int32 Try = 0; Try < 6 && !bFound; ++Try)
	{
		Cx = X0 + CellSize * R.FRandRange(0.15f, 0.85f); Cy = Y0 + CellSize * R.FRandRange(0.15f, 0.85f);
		bFound = GoodGround(Cx, Cy, Cz);
	}
	if (!bFound) return;
	const float Wood = JeebTerrain::WoodsDensity(Cx, Cy);
	// a clump in about one square in three over open fields, more than one in two in the woods
	const float Chance = (0.30f + 0.32f * FMath::Clamp((Wood - 0.3f) / 0.5f, 0.f, 1.f)) * Dens * JeebTune::V().FireflyClumpChance;
	if (Roll >= Chance) return;
	const float Spread = R.FRandRange(800.f, 1800.f);   // cm: how wide this clump sits
	const int32 Count = FMath::RoundToInt(R.FRandRange(50.f, 110.f) * FMath::Min(Dens, 3.f));
	for (int32 n = 0; n < Count; ++n)
	{
		const float Ang = R.FRandRange(0.f, 2.f * PI), Rad = Spread * FMath::Sqrt(R.FRand());
		const float X = Cx + FMath::Cos(Ang) * Rad, Y = Cy + FMath::Sin(Ang) * Rad;
		float Z;
		if (!GoodGround(X, Y, Z)) continue;
		FBug B;
		B.Rise = R.FRandRange(70.f, 260.f);
		B.Home = FVector(X, Y, Z);
		B.Phase = R.FRandRange(0.f, 2.f * PI);
		B.Rate = R.FRandRange(0.18f, 0.42f);
		B.Blink = R.FRandRange(0.8f, 4.f);   // (seconds dark between flashes)
		B.Radius = R.FRandRange(40.f, 130.f);
		List.Add(B);
	}
}

void AFireflies::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bOn = CVarCritters.GetValueOnGameThread() != 0 && CVarFireflyDensity.GetValueOnGameThread() > 0.f;
	const float Target = bOn ? FMath::Clamp((ADayNight::Night - 0.35f) / 0.4f, 0.f, 1.f) * (1.f - FMath::Clamp(ACaves::CameraInside, 0.f, 1.f)) : 0.f;   // (2026-12-11: none with the camera under rock, Caves.h Underground)
	Fade = FMath::FInterpTo(Fade, Target, DeltaSeconds, 0.5f);
	if (Fade <= 0.002f)
	{
		if (bShown) { bShown = false; Bugs->SetVisibility(false); }
		return;
	}
	APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!P) return;
	if (!bShown) { bShown = true; Bugs->SetVisibility(true); }
	const FVector Pl = P->GetActorLocation();
	if (LastDensity != CVarFireflyDensity.GetValueOnGameThread()) { LastDensity = CVarFireflyDensity.GetValueOnGameThread(); Cells.Reset(); }

	// the squares round the player (a few new ones a frame at most), and forget the far ones
	const int32 I0 = FMath::FloorToInt((Pl.X - Reach) / CellSize), I1 = FMath::FloorToInt((Pl.X + Reach) / CellSize);
	const int32 J0 = FMath::FloorToInt((Pl.Y - Reach) / CellSize), J1 = FMath::FloorToInt((Pl.Y + Reach) / CellSize);
	int32 Budget = 2;   // (a clump is up to 110 ground checks: two squares a frame at most)
	for (int32 i = I0; i <= I1 && Budget > 0; ++i)
		for (int32 j = J0; j <= J1 && Budget > 0; ++j)
			if (!Cells.Contains((int64(i) << 32) ^ int64(uint32(j)))) { WorkOutCell(i, j); --Budget; }
	CellTimer += DeltaSeconds;
	if (CellTimer > 10.f)
	{
		CellTimer = 0.f;
		for (auto It = Cells.CreateIterator(); It; ++It)
		{
			const int32 I = int32(It.Key() >> 32), J = int32(uint32(It.Key() & 0xffffffff));
			if (FMath::Abs((I + 0.5f) * CellSize - Pl.X) > Reach * 2.f || FMath::Abs((J + 0.5f) * CellSize - Pl.Y) > Reach * 2.f) It.RemoveCurrent();
		}
	}

	// draw the lit fireflies within reach (a dark one takes no instance); the ones near its edge fade out with distance
	const float T = GetWorld()->GetTimeSeconds();
	const float Size0 = 0.11f * CVarFireflySize.GetValueOnGameThread();
	int32 Used = 0;
	for (int32 i = I0; i <= I1; ++i)
		for (int32 j = J0; j <= J1; ++j)
		{
			const TArray<FBug>* L = Cells.Find((int64(i) << 32) ^ int64(uint32(j)));
			if (!L) continue;
			int32 Idx = 0;
			for (const FBug& B : *L)
			{
				const uint32 Id = HashCombine(GetTypeHash(i * 7919 + j), GetTypeHash(Idx++)) | 1u;
				// (2026-12-05, owner: "flicker on and off like actual lightning bugs") a glow of half a second, then dark for a while, each bug on its own beat
				// (2026-12-09, owner: "blinking way too fast ... 80% slower") the whole beat stretched by FireflySlow (5): a 2.5 s glow, 4-20 s dark
				const float Slow = FMath::Max(0.1f, JeebTune::V().FireflySlow);
				const float Glow = 0.5f * Slow, Cycle = Glow + B.Blink * Slow;
				const float Tc = FMath::Fmod(T + B.Phase * Cycle, Cycle);
				if (Tc >= Glow) continue;
				if (Used >= MaxBugs) break;
				const float D = FVector2D::Distance(FVector2D(B.Home), FVector2D(Pl));
				if (D > Reach) continue;
				const float Near = 1.f - FMath::Clamp((D - Reach * 0.6f) / (Reach * 0.4f), 0.f, 1.f);
				const float A = T * B.Rate + B.Phase;
				const FVector Pos(B.Home.X + FMath::Cos(A) * B.Radius, B.Home.Y + FMath::Sin(A * 1.3f) * B.Radius, B.Home.Z + B.Rise + 30.f * FMath::Sin(A * 0.9f + B.Phase));
				const float Pulse = FMath::Square(FMath::Sin(PI * Tc / Glow));
				const float Size = Size0 * (1.f + D / 1000.f) * Fade * Near * Pulse;   // (bigger with distance, so far ones still read as a glow)
				const FTransform Cur = FTransform(FQuat::Identity, Pos, FVector(FMath::Max(Size, 0.001f)));
				PrevT[Used] = (SlotId[Used] == Id) ? NowT[Used] : Cur;
				SlotId[Used] = Id;
				NowT[Used++] = Cur;
			}
		}
	for (int32 k = Used; k < MaxBugs; ++k) { PrevT[k] = NowT[k] = FTransform(FQuat::Identity, FVector(0, 0, -9000.f), FVector(0.001f)); SlotId[k] = 0; }
	Bugs->BatchUpdateInstancesTransforms(0, NowT, PrevT, true, false, true);
#if !UE_BUILD_SHIPPING
	static float LogT = 0.f; LogT += DeltaSeconds;
	if (LogT > 4.f && FParse::Param(FCommandLine::Get(), TEXT("JeebShot")))
	{
		LogT = 0.f; int32 Total = 0, Clumps = 0; float BestD = 1e12f; FVector2D Best(0, 0);
		for (const TPair<int64, TArray<FBug>>& KV : Cells)
		{
			if (KV.Value.Num() == 0) continue;
			FVector2D C(0, 0); for (const FBug& B : KV.Value) C += FVector2D(B.Home); C /= KV.Value.Num();
			Total += KV.Value.Num(); ++Clumps;
			const float D = FVector2D::DistSquared(C, FVector2D(Pl)); if (D < BestD) { BestD = D; Best = C; }
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBFIREFLY %d drawn, fade %.2f, %d squares worked out, %d clumps holding %d bugs, nearest clump heart %.0f %.0f, player %.0f %.0f"), Used, Fade, Cells.Num(), Clumps, Total, Best.X, Best.Y, Pl.X, Pl.Y);
	}
#endif
}
