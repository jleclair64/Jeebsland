#include "ForestFloor.h"
#include "Canopy.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OakHill.h"
#include "SteeleCreek.h"
#include "Fill.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "StoneCircle.h"
#include "OpenWorld.h"
#include "TreeLook.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"

// The forest floor (ForestFloor.h): where the ferns grow, how many and which.
namespace
{
	TAutoConsoleVariable<float> CVarFloorDensity(TEXT("jeeb.Floor.Density"), 1.f,
		TEXT("How many ferns grow under the trees: 0 none, 1 as placed (2026-12-07), 2 twice as many. Rebuilds them live (clients only)."), ECVF_Default);
	TAutoConsoleVariable<float> CVarFloorReach(TEXT("jeeb.Floor.Reach"), 1.f,
		TEXT("Draw distance of the ferns, times 40 m (LOW sets 0.6). Live."), ECVF_Default);
	TAutoConsoleVariable<FString> CVarFernTint(TEXT("jeeb.Floor.FernTint"), TEXT("0.80 0.60 0.26"),
		TEXT("The lady ferns' colour, \"r g b\" (times the frond picture, then the palette's plant grade). Live."), ECVF_Default);
	TAutoConsoleVariable<FString> CVarFernTintB(TEXT("jeeb.Floor.FernTintB"), TEXT("0.70 0.58 0.30"),
		TEXT("The shield ferns' colour, \"r g b\" (their picture is darker already). Live."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarFloorShadows(TEXT("jeeb.Floor.Shadows"), 0,
		TEXT("Shadows from the ferns: 0 none (they stand in the trees' shade), 1 on. Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarFloorWindReach(TEXT("jeeb.Floor.WindReach"), 0.f,
		TEXT("Ferns sway in the breeze only this near (cm; 0 at every distance): past it they stand still and draw cheaper. Live."), ECVF_Default);
	TAutoConsoleVariable<int32> CVarFloorForceLod(TEXT("jeeb.Floor.ForceLod"), 0,
		TEXT("Test: 0 the ferns pick their model by size on screen, 1 always the full model, 2 always the simple far model. Live."), ECVF_Default);

	TWeakObjectPtr<AForestFloor> GFloor;
	enum EFloor : uint8 { F_FernA, F_FernB, F_Num };
	const TCHAR* const Paths[F_Num] = { TEXT("/Game/Ferns/SM_FernA.SM_FernA"), TEXT("/Game/Ferns/SM_FernB.SM_FernB") };
	constexpr float Reach = 4000.f;   // cm, at jeeb.Floor.Reach 1
	constexpr float Cell = 250.f;     // four of them across one of JeebCanopy's 10 m cells
	constexpr int32 Sub = 4;

	float Perlin(float X, float Y, float Size, float Ox, float Oy) { return FMath::PerlinNoise2D(FVector2D(X / Size + Ox, Y / Size + Oy)); }

	// never here: water and its edge, roads, buildings and fill pieces, the towns, caves' rock frames, the stone circles, snow, the town sites
	uint64 GSkipCycles[8];   // (where the build time goes, for the JEEBFLOOR log: water, boxes and rings, ground cover, fill, sites, snow, roads)
	struct FTimed { int32 G; uint64 T; FTimed(int32 InG) : G(InG), T(FPlatformTime::Cycles64()) {} ~FTimed() { GSkipCycles[G] += FPlatformTime::Cycles64() - T; } };
	bool Skip(float X, float Y, bool bRoadsFar)
	{
		{ FTimed Tm(1); if (JeebOakHill::InBox(X, Y, 500.f) || JeebSteele::InBox(X, Y, -4000.f)) return true;
		  if (JeebCaves::Covered(X, Y) || JeebStones::KeepOut(X, Y, 400.f)) return true; }   // (Caves::Covered asks the Deeps' mouths too)
		{ FTimed Tm(4); for (const JeebOpen::FSite& S : JeebOpen::Sites()) if (FVector2D::DistSquared(FVector2D(X, Y), S.Pos) < FMath::Square(S.Radius)) return true; }
		{ FTimed Tm(0); if (JeebWorld::InWater(X, Y) || JeebWorld::NearRiver(X, Y, 200.f)) return true; }
		{ FTimed Tm(6); if (!bRoadsFar && JeebTerrain::PathClearance(X, Y) < 140.f) return true; }
		{ FTimed Tm(5); if (JeebOpen::SnowOnGround(X, Y) > 0.25f) return true; }
		{ FTimed Tm(3); if (JeebFill::Covered(X, Y)) return true; }
		{ FTimed Tm(2); return JeebTerrain::NoGroundCover(X, Y); }
	}
}

AForestFloor::AForestFloor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void AForestFloor::BeginPlay()
{
	Super::BeginPlay();
	if (!GetActorLocation().IsNearlyZero()) SetActorLocation(FVector::ZeroVector);
	GFloor = this;
	static bool bHooked = false;
	if (!bHooked)
	{
		bHooked = true;
		CVarFloorDensity->SetOnChangedCallback(FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GFloor.IsValid()) GFloor->Rebuild(); }));
		for (IConsoleVariable* V : { CVarFloorReach.AsVariable(), CVarFernTint.AsVariable(), CVarFernTintB.AsVariable(), CVarFloorShadows.AsVariable(), CVarFloorWindReach.AsVariable(), CVarFloorForceLod.AsVariable() })
			V->OnChangedDelegate().AddLambda([](IConsoleVariable*) { if (GFloor.IsValid()) GFloor->ApplyLook(); });
		JeebTreeLook::OnChanged().AddLambda([]() { if (GFloor.IsValid()) GFloor->ApplyLook(); });
	}
	Rebuild();
}

void AForestFloor::Rebuild()
{
	const double T0 = FPlatformTime::Seconds();
	for (UHierarchicalInstancedStaticMeshComponent* C : Sets) if (C) C->DestroyComponent();
	Sets.Reset(); SetKind.Reset();
	UWorld* World = GetWorld();
	if (!World || IsNetMode(NM_DedicatedServer) || !JeebOakHill::Enabled()) return;   // (visual only: never on a server)
	const float Density = FMath::Clamp(CVarFloorDensity.GetValueOnGameThread(), 0.f, 3.f);
	UStaticMesh* Meshes[F_Num] = {};
	for (int32 k = 0; k < F_Num; ++k)
	{
		Meshes[k] = LoadObject<UStaticMesh>(nullptr, Paths[k], nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!Meshes[k]) UE_LOG(LogTemp, Warning, TEXT("JEEBFLOOR missing %s (run Tools/BuildFerns.ps1): left out"), Paths[k]);
	}
	TArray<FTransform> Xf[F_Num];
	int32 Cells = 0, Tried = 0, Kept = 0;
	uint64 SkipCycles = 0;
	TArray<FVector> Spots;   // (test eyes: the hearts of some fern beds under deep canopy)

	// only the 10 m cells some canopy reaches, in a fixed order
	TArray<FIntPoint> Keys;
	JeebCanopy::Grid().GetKeys(Keys);
	Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	static_assert(JeebCanopy::GridCell == Cell * Sub, "four fern cells across a canopy cell");
	FMemory::Memzero(GSkipCycles, sizeof(GSkipCycles));
	int32 RoadKeys = 0;
	TMap<uint64, float> GridZ;
	auto Ground = [&GridZ](float X, float Y)
	{
		return JeebTerrain::DrawnHeightWith(X, Y, [&GridZ](float A, float B)
		{
			const uint64 Kz = (uint64(uint32(FMath::RoundToInt(A))) << 32) | uint64(uint32(FMath::RoundToInt(B)));
			if (const float* H = GridZ.Find(Kz)) return *H;
			return GridZ.Add(Kz, JeebTerrain::HeightAt(A, B));
		});
	};
	for (const FIntPoint& K : Keys)
	{
		// (a road's clearance changes by at most a metre a metre: if this 10 m cell's middle is clear of every road by its half diagonal and
		// a margin for the road's width changing, the whole cell is; only cells by a road ask at each fern, which halves the build time)
		int32 RoadsFar = -1;
		// (the ground as drawn, JeebTerrain::DrawnHeight, with its meshes' grid points cached for this cell as the grass does: the ferns' heights
		// were two thirds of the build time)
		GridZ.Reset();
		for (int32 a = 0; a < Sub && Density > 0.f; ++a)
			for (int32 b = 0; b < Sub; ++b)
			{
				const int32 i = K.X * Sub + a, j = K.Y * Sub + b;
				const float X0 = i * Cell, Y0 = j * Cell, Cx = X0 + 0.5f * Cell, Cy = Y0 + 0.5f * Cell;
				const float C = JeebCanopy::Cover(Cx, Cy);
				if (C < 0.2f) continue;
				++Cells;
				// fern beds: two noises at unrelated sizes (26 m and 8.3 m, the second turned by its own offset), so no two beds match
				const float BedN = Perlin(Cx, Cy, 2600.f, 7.3f, -1.9f) + 0.45f * Perlin(Cy, Cx, 830.f, -4.4f, 9.1f);
				const float Bed = JeebWorld::Smooth(-0.05f, 0.35f, BedN);
				const float Shade = FMath::Pow(FMath::Clamp((C - 0.2f) / 0.6f, 0.f, 1.f), 0.8f);
				const float Want = Density * Shade * (0.06f + 0.94f * Bed);
				FRandomStream R(int32(HashCombine(GetTypeHash(i * 7907 + 31), GetTypeHash(j * 104723 + 5))) ^ 0x0F3E);
				const int32 N = FMath::FloorToInt(Want * 3.6f + R.FRand());
				for (int32 n = 0; n < 5; ++n)
				{
					const float Jx = R.FRand(), Jy = R.FRand(), Pick = R.FRand(), Sc = R.FRand(), Yaw = R.FRandRange(0.f, 360.f), Tx = R.FRandRange(-7.f, 7.f), Ty = R.FRandRange(-7.f, 7.f);
					if (n >= N) continue;
					const float X = X0 + Jx * Cell, Y = Y0 + Jy * Cell;
					++Tried;
					const uint64 Ts = FPlatformTime::Cycles64();
					const float Ci = JeebCanopy::Cover(X, Y);
					if (RoadsFar < 0) { FTimed Tm(6); RoadsFar = JeebTerrain::PathClearance((K.X + 0.5f) * JeebCanopy::GridCell, (K.Y + 0.5f) * JeebCanopy::GridCell) > 140.f + 710.f + 250.f ? 1 : 0; RoadKeys += 1 - RoadsFar; }
					const bool bSkip = Ci < 0.15f || Skip(X, Y, RoadsFar == 1);
					SkipCycles += FPlatformTime::Cycles64() - Ts;
					if (bSkip) continue;
					float Z, Slope;
					{ FTimed Tm(7); Z = Ground(X, Y); Slope = FVector2D(Ground(X + 60.f, Y) - Z, Ground(X, Y + 60.f) - Z).Size() / 60.f; }
					if (Slope > 0.8f) continue;
					// the darker shield fern deeper in the shade and in its own patches (15 m)
					const int32 Kind = Pick < 0.3f + 0.45f * Perlin(X, Y, 1500.f, 2.2f, 5.5f) + 0.35f * (Ci - 0.6f) ? F_FernB : F_FernA;
					if (!Meshes[Kind]) continue;
					const float Scale = FMath::Lerp(0.8f, 1.35f, Sc) * FMath::Lerp(0.85f, 1.1f, Bed);
					Xf[Kind].Add(FTransform(FRotator(Tx, Yaw, Ty), FVector(X, Y, Z - 4.f - Slope * 25.f), FVector(Scale, Scale, Scale * FMath::Lerp(0.9f, 1.15f, Jx))));
					++Kept;
					if (Bed > 0.9f && Ci > 0.8f && n == 0 && Spots.Num() < 400 && (Kept % 61) == 0) Spots.Add(FVector(X, Y, Z));
				}
			}
	}

	const double TPlace = FPlatformTime::Seconds();
	int32 Total = 0;
	FString List;
	for (int32 k = 0; k < F_Num; ++k)
	{
		if (!Meshes[k] || Xf[k].Num() == 0) continue;
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Ferns_%d"), k));
		C->SetStaticMesh(Meshes[k]);
		C->SetupAttachment(GetRootComponent());
		C->SetMobility(EComponentMobility::Static);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->SetCastShadow(false);
		C->RegisterComponent();
		C->AddInstances(Xf[k], false, true, false);
		Sets.Add(C); SetKind.Add(k);
		Total += Xf[k].Num();
		List += FString::Printf(TEXT(" %s %d"), k == F_FernA ? TEXT("lady") : TEXT("shield"), Xf[k].Num());
	}
	ApplyLook();
	UE_LOG(LogTemp, Log, TEXT("JEEBFLOOR ferns: %d (%s) from %d canopy cells of 2.5 m, %d tried; density %.2f, %.0f ms (placing %.0f, of it the keep-offs %.0f; drawn sets %.0f)"), Total, *List, Cells, Tried, Density, (FPlatformTime::Seconds() - T0) * 1000.0, (TPlace - T0) * 1000.0, FPlatformTime::ToMilliseconds64(SkipCycles), (FPlatformTime::Seconds() - TPlace) * 1000.0);
	UE_LOG(LogTemp, Log, TEXT("JEEBFLOOR time (ms): water %.0f, boxes and rings %.0f, ground cover %.0f, fill %.0f, sites %.0f, snow %.0f, roads %.0f (%d of %d cells by a road), heights %.0f"), FPlatformTime::ToMilliseconds64(GSkipCycles[0]), FPlatformTime::ToMilliseconds64(GSkipCycles[1]), FPlatformTime::ToMilliseconds64(GSkipCycles[2]), FPlatformTime::ToMilliseconds64(GSkipCycles[3]), FPlatformTime::ToMilliseconds64(GSkipCycles[4]), FPlatformTime::ToMilliseconds64(GSkipCycles[5]), FPlatformTime::ToMilliseconds64(GSkipCycles[6]), RoadKeys, Keys.Num(), FPlatformTime::ToMilliseconds64(GSkipCycles[7]));
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("JeebShot")))
		for (int32 s = 0; s < FMath::Min(10, Spots.Num()); ++s)
		{
			const FVector& P = Spots[(s * 37 + 5) % Spots.Num()];
			UE_LOG(LogTemp, Log, TEXT("JEEBFLOOR spot %.0f %.0f ground %.0f (eye from 6 m south: %.0f_%.0f_170_0_-12_0)"), P.X, P.Y, P.Z, P.X - 600.f, P.Y);
		}
#endif
}

// Each kind's colour (its own Tint, through the palette's plant grade in M_Fern), draw distance and shadows, live
void AForestFloor::ApplyLook()
{
	if (IsNetMode(NM_DedicatedServer)) return;
	const FLinearColor Def[F_Num] = { FLinearColor(0.80f, 0.60f, 0.26f), FLinearColor(0.70f, 0.58f, 0.30f) };
	const FString Str[F_Num] = { CVarFernTint.GetValueOnGameThread(), CVarFernTintB.GetValueOnGameThread() };
	const float End = Reach * FMath::Max(0.1f, CVarFloorReach.GetValueOnGameThread());
	for (int32 s = 0; s < Sets.Num(); ++s)
	{
		UHierarchicalInstancedStaticMeshComponent* C = Sets[s];
		if (!C) continue;
		const int32 k = SetKind[s];
		UMaterialInterface* M = C->GetMaterial(0);
		UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M);
		if (!D && M) { D = UMaterialInstanceDynamic::Create(M, this); Mids.Add(D); C->SetMaterial(0, D); }
		if (D) D->SetVectorParameterValue(TEXT("Tint"), JeebTreeLook::Saturate(JeebTreeLook::ParseRGB(Str[k], Def[k])));
		C->SetCullDistances(int32(End * 0.8f), int32(End));
		C->SetCastShadow(CVarFloorShadows.GetValueOnGameThread() != 0);
		C->SetWorldPositionOffsetDisableDistance(FMath::Max(0, FMath::RoundToInt(CVarFloorWindReach.GetValueOnGameThread())));
		C->SetForcedLodModel(FMath::Clamp(CVarFloorForceLod.GetValueOnGameThread(), 0, 2));
	}
}
