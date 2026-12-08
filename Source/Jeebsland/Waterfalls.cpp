#include "Waterfalls.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "DayNight.h"
#include "ProceduralMeshComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Algo/Reverse.h"
#include "CollisionQueryParams.h"

// The waterfalls (Waterfalls.h): where they are found and how each is built.
namespace
{
	TAutoConsoleVariable<int32> CVarFallShow(TEXT("jeeb.Fall.Show"), 0, TEXT("The waterfalls (2026-12-08): 0 hidden (the default: after two rounds the curtain still ran into the rock in places and read as flat white panels; Docs/Polish/Nature.md), 1 shown. Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarFallBright(TEXT("jeeb.Fall.Bright"), 1.4f, TEXT("How bright the falling water is (it is unlit: times the light of the hour). Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarFallMist(TEXT("jeeb.Fall.Mist"), 1.f, TEXT("The spray mist at each waterfall's foot: 0 none, 1 as built. Live."), ECVF_Default);

	constexpr float MinDrop = 600.f;     // the least height a fall drops (cm)
	constexpr float MinSteep = 0.7f;     // the least it rises a metre, on average from the water's edge to the lip
	constexpr float Spread = 15000.f;    // falls at least this far apart
	constexpr int32 MaxFalls = 2;
	constexpr float MaxDrop = 4000.f;    // the tallest fall (cm)

	struct FCandidate
	{
		int32 River = 0;
		float Along = 0.f;          // cm from the river's start
		FVector2D Foot, Down;       // the first open spot below the high ground, and the way the water runs
		float Half = 600.f;
		float LipD = 0.f, EdgeD = 0.f, LipZ = 0.f;   // cm upstream from Foot: the lip and the water's edge; the lip's height
		float Drop = 0.f, Steep = 0.f;
		bool bValid = false;
	};

	float Ground(float X, float Y)
	{
		return JeebTerrain::DrawnHeightWith(X, Y, [](float A, float B) { return JeebTerrain::HeightAt(A, B); });
	}
	// The top of the ground as it is drawn (round 2). The terrain's heights (HeightAt, read on the drawn grid) miss what the cliff patches
	// do to a wall: their snapping moves wall points sideways, so a drawn cliff can stand metres in front of where the heights put it, and
	// the first two falls ran inside the rock with only a stub showing. So: straight down from 80 m over the heights onto the terrain's own
	// meshes (procedural mesh, solid on every machine), the highest hit; the heights where none is hit
	UWorld* GFallWorld = nullptr;
	FString GFirstHit;
	float Surface(float X, float Y)
	{
		const float G = Ground(X, Y);
		if (!GFallWorld) return G;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebFall), true);
		FCollisionObjectQueryParams O; O.AddObjectTypesToQuery(ECC_WorldStatic);
		for (int32 Try = 0; Try < 4; ++Try)   // (anything else in the way, a trunk or a prop, is skipped)
		{
			FHitResult Hit;
			if (!GFallWorld->LineTraceSingleByObjectType(Hit, FVector(X, Y, G + 8000.f), FVector(X, Y, G - 100.f), O, Q)) break;
			if (Cast<UProceduralMeshComponent>(Hit.GetComponent()))
			{
				if (GFirstHit.IsEmpty() && FMath::Abs(Hit.ImpactPoint.Z - G) > 100.f && Hit.GetActor())
					GFirstHit = FString::Printf(TEXT("%s %.0f cm off the heights at %.0f %.0f"), *Hit.GetActor()->GetName(), Hit.ImpactPoint.Z - G, X, Y);
				return Hit.ImpactPoint.Z;
			}
			if (!Hit.GetComponent()) break;
			Q.AddIgnoredComponent(Hit.GetComponent());
		}
		return G;
	}

	// Up the ground from a river's first open spot: where the water's edge is, where the steep face ends (the lip) and how steep it is
	void Probe(FCandidate& C)
	{
		using namespace JeebWorld;
		constexpr float Step = 50.f, Reach = 5000.f;
		const int32 N = int32(Reach / Step) + 1;
		TArray<float> H; H.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) { const FVector2D Q = C.Foot - C.Down * (i * Step); H[i] = Surface(Q.X, Q.Y); }
		int32 Edge = 0;
		while (Edge < N - 1 && H[Edge] < RiverLevel + 100.f) ++Edge;   // (the water's edge, under the face)
		// climb while it is steep: the lip is where the slope (over 2 m) stays under 0.35 for 3 m running
		int32 Lip = Edge, Flat = 0;
		for (int32 i = Edge; i + 4 < N; ++i)
		{
			const float Sl = (H[i + 4] - H[i]) / (4.f * Step);
			if (Sl >= 0.35f) { Flat = 0; Lip = i + 4; }
			else if (++Flat >= 6) break;
		}
		// (round 2) a face still climbing at the probe's reach, or taller than MaxDrop: the water comes out of the face at MaxDrop over the
		// river (a spring high in the cliff), not from its top
		if (H[Lip] - RiverLevel > MaxDrop)
			for (int32 i = Edge; i <= Lip; ++i) if (H[i] - RiverLevel >= MaxDrop) { Lip = i; break; }
		C.EdgeD = Edge * Step; C.LipD = Lip * Step; C.LipZ = H[Lip];
		C.Drop = H[Lip] - RiverLevel;
		C.Steep = C.Drop / FMath::Max(C.LipD - C.EdgeD, Step);
		C.bValid = C.Drop >= MinDrop && C.Steep >= MinSteep;
	}
}

TArray<FVector> AWaterfalls::Feet;
TArray<FVector> AWaterfalls::Lips;

AWaterfalls::AWaterfalls()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWaterfalls::BeginPlay()
{
	Super::BeginPlay();
	if (IsNetMode(NM_DedicatedServer)) { SetActorTickEnabled(false); return; }
	Build();
}

void AWaterfalls::Build()
{
	using namespace JeebWorld;
	const double T0 = FPlatformTime::Seconds();
	Feet.Reset(); Lips.Reset();
#if !UE_BUILD_SHIPPING
	const bool bDump = FParse::Param(FCommandLine::Get(), TEXT("FallDump"));
#else
	const bool bDump = false;
#endif
	GFallWorld = GetWorld(); GFirstHit.Reset();
	// Walk each river (not the split) in 2 m steps, downstream and then upstream: a spot whose middle is open water after high ground is a
	// candidate (downstream: where it comes out from under a hill; upstream: where it runs in under one, so the face stands over the water
	// looking downstream, and the fall comes down it toward the current: round 2, that cliff is the taller and steeper)
	TArray<FCandidate> Cands;
	const TArray<FRiver>& Rs = Rivers();
	for (int32 rr = 0; rr < 2 * FMath::Min(3, Rs.Num()); ++rr)
	{
		const int32 r = rr / 2;
		TArray<FVector2D> P = Rs[r].Pts;
		if (rr % 2 == 1) Algo::Reverse(P);
		bool bCovered = rr % 2 == 0;   // (a river's very start counts as coming out from under the ground: its spring)
		float Along = 0.f, LastDump = -1.0e9f;
		for (int32 s = 0; s + 1 < P.Num(); ++s)
		{
			const FVector2D A = P[s], AB = P[s + 1] - A;
			const float L = AB.Size();
			if (L < 1.f) continue;
			const FVector2D Dir = AB / L;
			for (float d = 0.f; d < L; d += 200.f)
			{
				const FVector2D Q = A + Dir * d;
				const float G = Ground(Q.X, Q.Y);
				if (bDump && rr % 2 == 0 && Along + d - LastDump >= 2000.f) { LastDump = Along + d; UE_LOG(LogTemp, Log, TEXT("JEEBFALL dump river %d along %.0f at %.0f %.0f ground %.0f (water %.0f)"), r, Along + d, Q.X, Q.Y, G, RiverLevel); }
				if (G > RiverLevel + 400.f) bCovered = true;
				else if (G < RiverLevel + 150.f && bCovered)
				{
					bCovered = false;
					FCandidate C;
					C.River = r; C.Along = Along + d; C.Foot = Q; C.Down = Dir;
					float H; RiverDistance(Q.X, Q.Y, H); C.Half = H;
					Probe(C);
					// (round 2) where a river comes OUT from under a hill, a rock dome stands over its mouth (drawn, but neither in the terrain's
					// heights nor solid), and the first fall ran inside it with only its top showing: only where a river runs IN under a hill
					// (the face open over the water) or at a spring
					if (rr % 2 == 0 && C.Along > 0.f) C.bValid = false;
					UE_LOG(LogTemp, Log, TEXT("JEEBFALL candidate river %d (%s) %.0f m along at %.0f %.0f: drop %.1f m, lip %.1f m back (water's edge %.1f m), steep %.2f%s"),
						r, rr % 2 ? TEXT("upstream") : TEXT("downstream"), C.Along / 100.f, Q.X, Q.Y, C.Drop / 100.f, C.LipD / 100.f, C.EdgeD / 100.f, C.Steep, C.bValid ? TEXT(" ok") : TEXT(""));
					if (C.bValid) Cands.Add(C);
				}
			}
			Along += L;
		}
	}
	// the best: tall and steep (drop times steepness, the steepness capped at 2), far enough apart
	auto Score = [](const FCandidate& A) { return A.Drop * FMath::Min(A.Steep, 2.f); };
	Cands.Sort([&](const FCandidate& A, const FCandidate& B) { return Score(A) != Score(B) ? Score(A) > Score(B) : A.Along < B.Along; });
	TArray<FCandidate> Picked;
	for (const FCandidate& C : Cands)
	{
		bool bNear = false;
		for (const FCandidate& Q : Picked) if (FVector2D::Distance(Q.Foot, C.Foot) < Spread) bNear = true;
		if (!bNear) Picked.Add(C);
		if (Picked.Num() >= MaxFalls) break;
	}

	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Waterfall.M_Waterfall"));
	if (Base) Mid = UMaterialInstanceDynamic::Create(Base, this);
	else UE_LOG(LogTemp, Warning, TEXT("JEEBFALL no /Game/M_Waterfall (run Tools/BuildWater.ps1): falls not drawn"));

	uint32 Hash = 0;
	for (const FCandidate& C : Picked)
	{
		const FVector2D Up = -C.Down, Across(-C.Down.Y, C.Down.X);
		const float W = FMath::Clamp(0.5f * C.Half, 220.f, 420.f);   // half the curtain's width
		const FVector2D LipP = C.Foot + Up * C.LipD;
		// The curtain: it leaves the lip at 1.5 m/s and falls under gravity, never inside the rock (20 cm off the face where the face is
		// less steep than its fall), down to 60 cm under the water. Rows every 40 cm along it (marched in 5 cm steps), 7 columns across.
		constexpr float V0 = 150.f, Grav = 980.f, Off = 20.f;
		static const float Us[7] = { -1.f, -0.66f, -0.33f, 0.f, 0.33f, 0.66f, 1.f };
		static const float Rs7[7] = { 0.f, 0.6f, 0.95f, 1.f, 0.95f, 0.6f, 0.f };
		auto ZAt = [&](float X, float Uc)
		{
			const FVector2D Q = LipP + C.Down * X + Across * (Uc * W);
			const float Tf = FMath::Max(X, 0.f) / V0;
			const float Top = Surface(Q.X, Q.Y) + Off;
			return FVector(Q.X, Q.Y, X < 0.f ? Top : FMath::Max(C.LipZ + Off - 0.5f * Grav * Tf * Tf, Top));   // (before the lip: running over the top to it)
		};
		TArray<FVector> V; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FLinearColor> Col;
		float Arc = 0.f, SinceRow = 1.0e9f;
		constexpr float Before = 300.f;   // (it starts 3 m back from the lip, running over the top to it, so it never begins in thin air)
		FVector Prev = ZAt(-Before, 0.f);
		FVector2D Land = C.Foot;
		const float XMax = C.LipD + 400.f;
		int32 Rows = 0;
		for (float X = -Before; X <= XMax; X += 5.f)
		{
			const FVector Cc = ZAt(X, 0.f);
			Arc += FVector::Dist(Cc, Prev); SinceRow += FVector::Dist(Cc, Prev); Prev = Cc;
			const bool bEnd = Cc.Z < RiverLevel - 60.f || X + 5.f > XMax;
			if (SinceRow < 40.f && !bEnd) continue;
			SinceRow = 0.f;
			const float Top = Smooth01(0.f, 150.f, Arc);   // (it appears over the lip's first 1.5 m)
			for (int32 k = 0; k < 7; ++k)
			{
				V.Add(ZAt(X, Us[k]));
				UV.Add(FVector2D(Us[k] * W / 100.f, Arc / 100.f));
				Col.Add(FLinearColor(Rs7[k], Top, 1.f, 0.9f));
			}
			if (Rows > 0)
			{
				const int32 B0 = (Rows - 1) * 7, B1 = Rows * 7;
				for (int32 k = 0; k < 6; ++k) Tri.Append({ B0 + k, B1 + k, B0 + k + 1, B0 + k + 1, B1 + k, B1 + k + 1 });
			}
			++Rows;
			if (Cc.Z > RiverLevel) Land = FVector2D(Cc.X, Cc.Y);
			if (bEnd) break;
		}
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(GetRootComponent());
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		PM->bAffectDistanceFieldLighting = false;
		PM->RegisterComponent();
		TArray<FVector> Nm; Nm.Init(FVector(C.Down, 0.f).GetSafeNormal(), V.Num());
		PM->CreateMeshSection_LinearColor(0, V, Tri, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
		if (Mid) PM->SetMaterial(0, Mid);
		PM->SetCachedMaxDrawDistance(70000.f);
		Meshes.Add(PM);

		// The white water round its foot: a disc on the river, its foam streaming outward slowly (B 0.15), fading out to its rim
		{
			const float Rp = 1.7f * W;
			const FVector2D Cp = Land + C.Down * 60.f;
			TArray<FVector> Vd; TArray<int32> Td; TArray<FVector2D> UVd; TArray<FLinearColor> Cd;
			static const float Rings[7] = { 0.f, 0.12f, 0.27f, 0.45f, 0.63f, 0.82f, 1.f };
			constexpr int32 Seg = 32;
			for (int32 ri = 0; ri < 7; ++ri)
				for (int32 si = 0; si <= Seg; ++si)
				{
					const float A = 2.f * PI * si / Seg, Rr = Rings[ri] * Rp;
					Vd.Add(FVector(Cp.X + Rr * FMath::Cos(A), Cp.Y + Rr * FMath::Sin(A), RiverLevel + 3.f));
					UVd.Add(FVector2D(19.2f * si / Seg, Rr / 100.f));
					Cd.Add(FLinearColor(1.f - Smooth01(0.4f, 1.f, Rings[ri]), 1.f, 0.15f, 0.85f));
					if (ri > 0 && si > 0)
					{
						const int32 a = (ri - 1) * (Seg + 1) + si - 1, b = a + 1, c = ri * (Seg + 1) + si - 1, d = c + 1;
						Td.Append({ a, c, b, b, c, d });
					}
				}
			UProceduralMeshComponent* Pool = NewObject<UProceduralMeshComponent>(this);
			Pool->SetupAttachment(GetRootComponent());
			Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Pool->SetCastShadow(false);
			Pool->bAffectDistanceFieldLighting = false;
			Pool->RegisterComponent();
			TArray<FVector> Nd; Nd.Init(FVector::UpVector, Vd.Num());
			Pool->CreateMeshSection_LinearColor(0, Vd, Td, Nd, UVd, Cd, TArray<FProcMeshTangent>(), false);
			if (Mid) Pool->SetMaterial(0, Mid);
			Pool->SetCachedMaxDrawDistance(50000.f);
			Meshes.Add(Pool);

			// spray: a soft local fog round the foot
			ULocalFogVolumeComponent* Mist = NewObject<ULocalFogVolumeComponent>(this);
			Mist->SetupAttachment(GetRootComponent());
			Mist->RegisterComponent();
			const float S = FMath::Max(1.2f * Rp, 600.f) / 500.f;   // (a unit sphere of 5 m)
			Mist->SetWorldLocation(FVector(Cp.X, Cp.Y, RiverLevel + 0.5f * S * 500.f));
			Mist->SetWorldScale3D(FVector(S, S, S));
			Mist->SetHeightFogExtinction(0.f);
			Mist->SetFogAlbedo(FLinearColor(0.88f, 0.91f, 0.95f));
			Mist->SetFogPhaseG(0.3f);
			Mist->SetRadialFogExtinction(0.f);
			Mist->SetVisibility(false);
			Mists.Add(Mist);
			Feet.Add(FVector(Cp.X, Cp.Y, RiverLevel));
			Lips.Add(FVector(LipP.X, LipP.Y, C.LipZ));
		}
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(C.Foot.X)) ^ (GetTypeHash(FMath::RoundToInt(C.Foot.Y)) << 1) ^ GetTypeHash(FMath::RoundToInt(C.LipZ)));
		UE_LOG(LogTemp, Log, TEXT("JEEBFALL fall on river %d at %.0f %.0f: drop %.1f m, lip at %.0f %.0f %.0f, %d rows, %.1f m long, %.1f m wide"),
			C.River, C.Foot.X, C.Foot.Y, C.Drop / 100.f, LipP.X, LipP.Y, C.LipZ, Rows, Arc / 100.f, 2.f * W / 100.f);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBFALL built %d falls of %d candidates in %.2f s; hash=%08x (first drawn ground off the heights by over 1 m: %s)"), Picked.Num(), Cands.Num(), FPlatformTime::Seconds() - T0, Hash, GFirstHit.IsEmpty() ? TEXT("none") : *GFirstHit);
	GFallWorld = nullptr;
}

void AWaterfalls::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const int32 Show = CVarFallShow.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Show != ShowNow)
	{
		ShowNow = Show;
		for (UProceduralMeshComponent* M : Meshes) if (M) M->SetVisibility(Show != 0);
		MistNow = -1.f;
	}
	if (!Show) { for (ULocalFogVolumeComponent* M : Mists) if (M && M->IsVisible()) M->SetVisibility(false); return; }
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Light"), ADayNight::TrailLight);
		Mid->SetScalarParameterValue(TEXT("Bright"), FMath::Max(0.f, CVarFallBright.GetValueOnGameThread()) * FMath::Lerp(1.f, 0.25f, ADayNight::Night));
	}
	// the spray mist only near (within 250 m of the camera), and thinner at night
	FVector Cam = FVector(1.0e9f);
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float Want = FMath::Clamp(CVarFallMist.GetValueOnGameThread(), 0.f, 4.f) * FMath::Lerp(1.f, 0.4f, ADayNight::Night);
	for (int32 i = 0; i < Mists.Num(); ++i)
	{
		ULocalFogVolumeComponent* M = Mists[i];
		if (!M) continue;
		const bool bNear = i < Feet.Num() && FVector::DistSquared(Cam, Feet[i]) < FMath::Square(25000.f);
		const bool bOn = bNear && Want > 0.01f;
		if (bOn && (!M->IsVisible() || !FMath::IsNearlyEqual(Want, MistNow, 0.01f))) M->SetRadialFogExtinction(0.35f * Want);
		if (bOn != M->IsVisible()) M->SetVisibility(bOn);
	}
	MistNow = Want;
}
