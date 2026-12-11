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
#include "GroundMask.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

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

	// (2026-12-08, agent forest) the litter skin and the small stones (ForestFloor.h)
	TAutoConsoleVariable<int32> CVarLitter(TEXT("jeeb.Floor.Litter"), 1,
		TEXT("The forest floor's litter (needles, leaves and moss on the ground under the trees): 1 on, 0 off. Live; looks only."), ECVF_Default);
	TAutoConsoleVariable<float> CVarLitterReach(TEXT("jeeb.Floor.LitterReach"), 90.f,
		TEXT("How far the litter is laid round the camera, metres (it shrinks away over the last 40%; LOW sets 55). Live."), ECVF_Default);
	TAutoConsoleVariable<FString> CVarLitterNeedle(TEXT("jeeb.Floor.LitterNeedle"), TEXT("0.36 0.37 0.32"),
		TEXT("The needle litter's colour under conifers, \"r g b\" times the pack's forest-floor photo. Live."), ECVF_Default);
	TAutoConsoleVariable<FString> CVarLitterLeaf(TEXT("jeeb.Floor.LitterLeaf"), TEXT("0.40 0.37 0.29"),
		TEXT("The leaf litter's colour under broadleaves, \"r g b\" times the pack's forest-floor photo. Live."), ECVF_Default);
	TAutoConsoleVariable<FString> CVarLitterLook(TEXT("jeeb.Floor.LitterLook"), TEXT("0.65 0.4 0.5 0.42 0.45"),
		TEXT("The litter: \"brightness moss leaves edge grey\" (brightness x; grey 0..1 pulls the colours toward grey; moss 0..1 share of moss patches; leaves 0..1 the fallen-leaf cards over broadleaf ground; edge: higher pulls the litter in toward the trunks). Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarStones(TEXT("jeeb.Floor.Stones"), 1.f,
		TEXT("Small mossy stones half sunk in the forest floor: 0 none, 1 as placed (2026-12-08), 2 twice as many. Rebuilds them live (clients only)."), ECVF_Default);

	TWeakObjectPtr<AForestFloor> GFloor;
	enum EFloor : uint8 { F_FernA, F_FernB, F_Stone, F_Num };
	const TCHAR* const Paths[F_Num] = { TEXT("/Game/Ferns/SM_FernA.SM_FernA"), TEXT("/Game/Ferns/SM_FernB.SM_FernB"), TEXT("/Game/TownDecor/SM_BoulderMossy.SM_BoulderMossy") };
	constexpr float Reach = 4000.f;   // cm, at jeeb.Floor.Reach 1
	constexpr float Cell = 250.f;     // four of them across one of JeebCanopy's 10 m cells
	constexpr int32 Sub = 4;

	float Perlin(float X, float Y, float Size, float Ox, float Oy) { return FMath::PerlinNoise2D(FVector2D(X / Size + Ox, Y / Size + Oy)); }

	// never here: water and its edge, roads, buildings and fill pieces, the towns, caves' rock frames, the stone circles, snow, the town sites
	uint64 GSkipCycles[8];   // (where the build time goes, for the JEEBFLOOR log: water, boxes and rings, ground cover, fill, sites, snow, roads)
	struct FTimed { int32 G; uint64 T; FTimed(int32 InG) : G(InG), T(FPlatformTime::Cycles64()) {} ~FTimed() { GSkipCycles[G] += FPlatformTime::Cycles64() - T; } };
	bool Skip(float X, float Y, bool bRoadsFar, float RoadGap = 140.f)
	{
		{ FTimed Tm(1); if (JeebOakHill::InBox(X, Y, 500.f) || JeebSteele::InBox(X, Y, -4000.f)) return true;
		  if (JeebCaves::CoveredSolid(X, Y) || JeebStones::KeepOut(X, Y, 400.f)) return true; }   // (Caves::Covered asks the Deeps' mouths too)
		{ FTimed Tm(4); for (const JeebOpen::FSite& S : JeebOpen::Sites()) if (FVector2D::DistSquared(FVector2D(X, Y), S.Pos) < FMath::Square(S.Radius)) return true; }
		{ FTimed Tm(0); if (JeebWorld::InWater(X, Y) || JeebWorld::NearRiver(X, Y, 200.f)) return true; }
		{ FTimed Tm(6); if (!bRoadsFar && JeebTerrain::PathClearance(X, Y) < RoadGap) return true; }
		{ FTimed Tm(5); if (JeebOpen::SnowOnGround(X, Y) > 0.25f) return true; }
		{ FTimed Tm(3); if (JeebFill::Covered(X, Y)) return true; }
		{ FTimed Tm(2); return JeebTerrain::NoGroundCover(X, Y); }
	}
}

AForestFloor::AForestFloor()
{
	PrimaryActorTick.bCanEverTick = true;    // (the litter round the camera, clients only; turned on in BeginPlay)
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.1f;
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
		CVarStones->SetOnChangedCallback(FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GFloor.IsValid()) GFloor->Rebuild(); }));
		for (IConsoleVariable* V : { CVarLitterNeedle.AsVariable(), CVarLitterLeaf.AsVariable(), CVarLitterLook.AsVariable(), CVarLitterReach.AsVariable() })
			V->OnChangedDelegate().AddLambda([](IConsoleVariable*) { if (GFloor.IsValid()) GFloor->ApplyLitterLook(); });
		CVarLitter->SetOnChangedCallback(FConsoleVariableDelegate::CreateLambda([](IConsoleVariable* V) { if (GFloor.IsValid() && V->GetInt() == 0) GFloor->ClearLitter(); }));
	}
	Rebuild();
	if (!IsNetMode(NM_DedicatedServer) && JeebOakHill::Enabled()) SetActorTickEnabled(true);
}

// ------------------------------------------------------------------ the litter (2026-12-08)
// 64 m pieces on a 2 m grid aligned with the world's 8 m ground mesh (and the 2 m meshes of the square and the fine patches), each grid
// square split along the same diagonal as the ground's own cells, so the skin lies on the drawn triangles exactly (3 cm up). Vertex colour:
// R the canopy's depth (0 where nothing may lie: water, roads, snow, towns, fill pieces), G the conifers' share. Only squares with some
// canopy get triangles. Deterministic and visual only.
namespace
{
	constexpr float LChunk = 3200.f, LStep = 200.f;
	// (2026-12-11) no litter vertex nearer a road's edge than one step and a bit: the sheet's cover fades over a whole step between
	// vertices, so at the ferns' 140 cm it reached 60 cm onto the road (-RoadCheck counted litter drawn over the ribbons inside their edge)
	constexpr float LRoadGap = LStep + 20.f;
	constexpr int32 LN = 16;   // squares across a piece (32 m pieces: about 1.5 ms each to build, so no hitch; 64 m pieces took 6 ms)
	FVector2D ChunkOrigin(const FIntPoint& K) { return FVector2D(JeebWorld::MinX + K.X * LChunk, JeebWorld::MinY + K.Y * LChunk); }
}

void AForestFloor::ClearLitter()
{
	for (TPair<FIntPoint, UProceduralMeshComponent*>& P : LitterChunks) if (P.Value) P.Value->DestroyComponent();
	LitterChunks.Reset();
	LitterEmpty.Reset();
}

void AForestFloor::ApplyLitterLook()
{
	if (!LitterMid) return;
	LitterMid->SetVectorParameterValue(TEXT("NeedleTint"), JeebTreeLook::ParseRGB(CVarLitterNeedle.GetValueOnGameThread(), FLinearColor(0.36f, 0.37f, 0.32f)));
	LitterMid->SetVectorParameterValue(TEXT("LeafTint"), JeebTreeLook::ParseRGB(CVarLitterLeaf.GetValueOnGameThread(), FLinearColor(0.40f, 0.37f, 0.29f)));
	TArray<FString> P; CVarLitterLook.GetValueOnGameThread().ParseIntoArrayWS(P);
	const float Def[5] = { 0.65f, 0.4f, 0.5f, 0.42f, 0.45f };
	float V[5];
	for (int32 i = 0; i < 5; ++i) V[i] = P.IsValidIndex(i) ? FCString::Atof(*P[i]) : Def[i];
	LitterMid->SetScalarParameterValue(TEXT("Bright"), V[0]);
	LitterMid->SetScalarParameterValue(TEXT("Moss"), V[1]);
	LitterMid->SetScalarParameterValue(TEXT("LeafCards"), V[2]);
	LitterMid->SetScalarParameterValue(TEXT("Edge"), V[3]);
	LitterMid->SetScalarParameterValue(TEXT("Desat"), V[4]);
	const float LReach = FMath::Max(10.f, CVarLitterReach.GetValueOnGameThread());
	LitterMid->SetScalarParameterValue(TEXT("FadeNear"), 0.6f * LReach);
	LitterMid->SetScalarParameterValue(TEXT("FadeFar"), LReach);
	for (TPair<FIntPoint, UProceduralMeshComponent*>& C : LitterChunks) if (C.Value) C.Value->SetCullDistance(LReach * 100.f + LChunk);
}

bool AForestFloor::BuildLitterChunk(const FIntPoint& K)
{
	const FVector2D O = ChunkOrigin(K);
	// (quick: no canopy anywhere on this piece)
	bool bAny = false;
	for (int32 gx = FMath::FloorToInt(O.X / JeebCanopy::GridCell); gx <= FMath::FloorToInt((O.X + LChunk) / JeebCanopy::GridCell) && !bAny; ++gx)
		for (int32 gy = FMath::FloorToInt(O.Y / JeebCanopy::GridCell); gy <= FMath::FloorToInt((O.Y + LChunk) / JeebCanopy::GridCell) && !bAny; ++gy)
			bAny = JeebCanopy::Grid().Contains(FIntPoint(gx, gy));
	if (!bAny) return false;
	constexpr int32 NV = LN + 1;
	TArray<float> Cov, Ndl;
	Cov.SetNumZeroed(NV * NV); Ndl.SetNumZeroed(NV * NV);
	// roads: one test per 8 m cell (a road's clearance changes at most a metre a metre: the cell's middle clear by its half diagonal and a margin means all of it is)
	bool RoadFar[LN / 4 + 1][LN / 4 + 1];
	for (int32 a = 0; a <= LN / 4; ++a)
		for (int32 b = 0; b <= LN / 4; ++b)
			RoadFar[a][b] = JeebTerrain::PathClearance(O.X + (a + 0.5f) * 4.f * LStep, O.Y + (b + 0.5f) * 4.f * LStep) > LRoadGap + 570.f + 250.f;
	TArray<float> GroundG; GroundG.Init(-1.f, (LN / 2 + 1) * (LN / 2 + 1));
	int32 Live = 0;
	for (int32 i = 0; i < NV; ++i)
		for (int32 j = 0; j < NV; ++j)
		{
			const float X = O.X + i * LStep, Y = O.Y + j * LStep;
			float N;
			const float C = JeebCanopy::CoverAndNeedles(X, Y, N);
			if (C < 0.03f) continue;
			if (Skip(X, Y, RoadFar[FMath::Min(i / 4, LN / 4)][FMath::Min(j / 4, LN / 4)], LRoadGap)) continue;
			// (round 2: none on bare rock, mud, sand, snow or a cliff face, where the grass does not grow either: litter lay orange on a rock slope)
			float& Gm = GroundG[(i / 2) * (LN / 2 + 1) + (j / 2)];   // (one mask per 4 m: the mask is the costly part of a piece)
			if (Gm < 0.f) Gm = JeebGround::GrassAmount(JeebGround::At(O.X + (i / 2) * 2 * LStep, O.Y + (j / 2) * 2 * LStep, false));
			const float G = Gm;
			if (G < 0.05f) continue;
			Cov[i * NV + j] = C * G; Ndl[i * NV + j] = N; ++Live;
		}
	if (Live == 0) return false;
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
	TArray<int32> Index; Index.Init(-1, NV * NV);
	TArray<FVector> V; TArray<FVector> Nrm; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan; TArray<int32> Tri;
	auto Vert = [&](int32 i, int32 j)
	{
		int32& Ix = Index[i * NV + j];
		if (Ix >= 0) return Ix;
		const float X = O.X + i * LStep, Y = O.Y + j * LStep;
		const float Z = Ground(X, Y);
		Ix = V.Add(FVector(X, Y, Z + 3.f));
		Nrm.Add(FVector(Ground(X - LStep, Y) - Ground(X + LStep, Y), Ground(X, Y - LStep) - Ground(X, Y + LStep), 2.f * LStep).GetSafeNormal());
		UV.Add(FVector2D(X / 100.f, Y / 100.f));
		Col.Add(FLinearColor(Cov[i * NV + j], Ndl[i * NV + j], 0.f, 1.f));
		Tan.Add(FProcMeshTangent(FVector(1.f, 0.f, 0.f), false));
		return Ix;
	};
	for (int32 i = 0; i < LN; ++i)
		for (int32 j = 0; j < LN; ++j)
		{
			const float M = FMath::Max(FMath::Max(Cov[i * NV + j], Cov[(i + 1) * NV + j]), FMath::Max(Cov[i * NV + j + 1], Cov[(i + 1) * NV + j + 1]));
			if (M < 0.08f) continue;
			// A (i,j), B (i+1,j), C (i,j+1), D (i+1,j+1): the ground's own split along B-C (WorldTerrain's order, facing up)
			const int32 A = Vert(i, j), B = Vert(i + 1, j), Cc = Vert(i, j + 1), D = Vert(i + 1, j + 1);
			Tri.Append({ A, Cc, B, B, Cc, D });
		}
	if (Tri.Num() == 0) return false;
	UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
	PM->SetupAttachment(GetRootComponent());
	PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PM->SetCanEverAffectNavigation(false);
	PM->SetCastShadow(false);
	PM->bAffectDistanceFieldLighting = false;
	PM->bAffectDynamicIndirectLighting = false;
	PM->RegisterComponent();
	PM->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FVector2D>(), Col, Tan, false, false);
	PM->SetMaterial(0, LitterMid);
	PM->SetCullDistance(FMath::Max(10.f, CVarLitterReach.GetValueOnGameThread()) * 100.f + LChunk);
	LitterChunks.Add(K, PM);
	LitterTris += Tri.Num() / 3;
	return true;
}

void AForestFloor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (CVarLitter.GetValueOnGameThread() == 0) return;
	if (!LitterMid)
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ForestFloor/M_ForestLitter.M_ForestLitter"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!M) { if (!bLitterWarned) { bLitterWarned = true; UE_LOG(LogTemp, Warning, TEXT("JEEBFLOOR no /Game/ForestFloor/M_ForestLitter (run Tools/build_forest_litter.py): no litter")); } return; }
		LitterMid = UMaterialInstanceDynamic::Create(M, this);
		ApplyLitterLook();
	}
	// the camera (this machine's own view: a local visual)
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float LReach = FMath::Max(10.f, CVarLitterReach.GetValueOnGameThread()) * 100.f;
	const float Keep = LReach + 0.75f * LChunk, Drop = LReach + 1.5f * LChunk;   // (a piece's middle within Keep is wanted; past Drop it goes)
	// drop the far pieces
	for (auto It = LitterChunks.CreateIterator(); It; ++It)
		if (FVector2D::Distance(ChunkOrigin(It.Key()) + FVector2D(0.5f * LChunk), FVector2D(Cam)) > Drop) { if (It.Value()) It.Value()->DestroyComponent(); It.RemoveCurrent(); }
	for (auto It = LitterEmpty.CreateIterator(); It; ++It)
		if (FVector2D::Distance(ChunkOrigin(*It) + FVector2D(0.5f * LChunk), FVector2D(Cam)) > Drop) It.RemoveCurrent();
	// the wanted pieces not built yet, nearest first, within a few ms a tick
	const int32 I0 = FMath::FloorToInt((Cam.X - Keep - JeebWorld::MinX) / LChunk), I1 = FMath::FloorToInt((Cam.X + Keep - JeebWorld::MinX) / LChunk);
	const int32 J0 = FMath::FloorToInt((Cam.Y - Keep - JeebWorld::MinY) / LChunk), J1 = FMath::FloorToInt((Cam.Y + Keep - JeebWorld::MinY) / LChunk);
	TArray<TPair<float, FIntPoint>> Want;
	for (int32 i = I0; i <= I1; ++i)
		for (int32 j = J0; j <= J1; ++j)
		{
			const FIntPoint K(i, j);
			if (LitterChunks.Contains(K) || LitterEmpty.Contains(K)) continue;
			const float D = FVector2D::Distance(ChunkOrigin(K) + FVector2D(0.5f * LChunk), FVector2D(Cam));
			if (D <= Keep) Want.Add({ D, K });
		}
	if (Want.Num() == 0) return;
	Want.Sort([](const TPair<float, FIntPoint>& A, const TPair<float, FIntPoint>& B) { return A.Key < B.Key; });
	const double T0 = FPlatformTime::Seconds();
	for (const TPair<float, FIntPoint>& Wk : Want)
	{
		if (!BuildLitterChunk(Wk.Value)) LitterEmpty.Add(Wk.Value);
		++LitterBuilt;
		if (FPlatformTime::Seconds() - T0 > 0.0025) break;   // (2.5 ms a tick at most)
	}
	LitterMs += (FPlatformTime::Seconds() - T0) * 1000.0;
#if !UE_BUILD_SHIPPING
	static int32 Logged = 0;
	if ((LitterBuilt % 40) < 2 && Logged != LitterBuilt) { Logged = LitterBuilt; UE_LOG(LogTemp, Log, TEXT("JEEBFLOOR litter: %d pieces looked at, %d drawn now, %d triangles laid in all, %.0f ms in all (%.1f ms a piece)"), LitterBuilt, LitterChunks.Num(), LitterTris, LitterMs, LitterMs / FMath::Max(1, LitterBuilt)); }
#endif
}

void AForestFloor::Rebuild()
{
	const double T0 = FPlatformTime::Seconds();
	for (UHierarchicalInstancedStaticMeshComponent* C : Sets) if (C) C->DestroyComponent();
	Sets.Reset(); SetKind.Reset();
	UWorld* World = GetWorld();
	if (!World || IsNetMode(NM_DedicatedServer) || !JeebOakHill::Enabled()) return;   // (visual only: never on a server)
	const float Density = FMath::Clamp(CVarFloorDensity.GetValueOnGameThread(), 0.f, 3.f);
	const float StoneDensity = FMath::Clamp(CVarStones.GetValueOnGameThread(), 0.f, 3.f);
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
				// (2026-12-08) small mossy stones in little clusters, from this cell's own second stream (the ferns above never move): more where a
				// 19 m noise says the ground is stony, none on open ground; 15-55 cm across, half sunk, tipped with the ground
				if (StoneDensity > 0.f && Meshes[F_Stone])
				{
					FRandomStream S(int32(HashCombine(GetTypeHash(i * 6131 + 7), GetTypeHash(j * 92867 + 11))) ^ 0x5701);
					const float Roll = S.FRand();
					const float Stony = JeebWorld::Smooth(-0.1f, 0.35f, Perlin(Cx, Cy, 1900.f, -6.2f, 3.4f) + 0.3f * Perlin(Cy, Cx, 610.f, 2.9f, -7.3f));
					const int32 Ns = S.RandRange(1, 4);
					if (Roll < StoneDensity * Shade * (0.012f + 0.11f * Stony))
						for (int32 n = 0; n < Ns; ++n)
						{
							const float Jx = S.FRand(), Jy = S.FRand(), Sc = S.FRand(), Yaw = S.FRandRange(0.f, 360.f), Sq = S.FRandRange(0.5f, 0.85f), Sx = S.FRandRange(0.85f, 1.3f);
							const float X = X0 + Jx * Cell, Y = Y0 + Jy * Cell;
							if (JeebCanopy::Cover(X, Y) < 0.15f || Skip(X, Y, RoadsFar == 1)) continue;
							float Z, Slope;
							Z = Ground(X, Y); Slope = FVector2D(Ground(X + 60.f, Y) - Z, Ground(X, Y + 60.f) - Z).Size() / 60.f;
							if (Slope > 0.9f) continue;
							const float Sz = (n == 0 ? FMath::Lerp(0.16f, 0.32f, Sc) : FMath::Lerp(0.07f, 0.18f, Sc));   // (the boulder is about 2.4 m across at 1)
							const FVector Up = FVector(-(Ground(X + 50.f, Y) - Ground(X - 50.f, Y)) / 100.f, -(Ground(X, Y + 50.f) - Ground(X, Y - 50.f)) / 100.f, 1.f).GetSafeNormal();
							const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
							Xf[F_Stone].Add(FTransform(Q, FVector(X, Y, Z - 0.35f * Sq * Sz * 100.f), FVector(Sz * Sx, Sz, Sz * Sq)));
							if (Xf[F_Stone].Num() % 1500 == 1) UE_LOG(LogTemp, Log, TEXT("JEEBFLOOR stone %.0f %.0f size %.2f (eye 2.5 m west: %.0f_%.0f_110_0_-22_0)"), X, Y, Sz, X - 250.f, Y);
						}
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
		List += FString::Printf(TEXT(" %s %d"), k == F_FernA ? TEXT("lady") : k == F_FernB ? TEXT("shield") : TEXT("stones"), Xf[k].Num());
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
	const FLinearColor Def[2] = { FLinearColor(0.80f, 0.60f, 0.26f), FLinearColor(0.70f, 0.58f, 0.30f) };
	const FString Str[2] = { CVarFernTint.GetValueOnGameThread(), CVarFernTintB.GetValueOnGameThread() };
	const float End = Reach * FMath::Max(0.1f, CVarFloorReach.GetValueOnGameThread());
	for (int32 s = 0; s < Sets.Num(); ++s)
	{
		UHierarchicalInstancedStaticMeshComponent* C = Sets[s];
		if (!C) continue;
		const int32 k = SetKind[s];
		if (k == F_Stone)   // (the stones: the boulder's own material, drawn a little further, never a forced LOD)
		{
			C->SetCullDistances(int32(End * 0.9f), int32(End * 1.1f));
			C->SetCastShadow(CVarFloorShadows.GetValueOnGameThread() != 0);
			continue;
		}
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
