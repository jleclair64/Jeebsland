#include "Waterfalls.h"
#include "WorldTerrain.h"
#include "WaterLook.h"
#include "Components/DecalComponent.h"
#include "Math/RandomStream.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "DayNight.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
	TAutoConsoleVariable<int32> CVarFallShow(TEXT("jeeb.Fall.Show"), 0, TEXT("The waterfalls (2026-12-08, water round 2: hidden by default, the curtain still reads as a striped panel at 20 m and the cleft stones as piled helmets; Docs/Polish/Nature.md): 1 shown, 0 hidden. Live."), ECVF_Default);
	TAutoConsoleVariable<float> CVarFallBright(TEXT("jeeb.Fall.Bright"), 1.15f, TEXT("How bright the falling water is (it is unlit: times the light of the hour). Live."), ECVF_Default);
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

	// Chiselled rocks for the waterfall's set piece (round 3): an ellipsoid cut by six planes at random (flat faces and crisp edges, as
	// Breath of the Wild's stone) and roughened a little, from one shared icosphere. M_Ground's rock (vertex green; up-facing tops take some
	// grass, as moss), its third UV the shade inside the spring's mouth (M_Ground: 1 takes no sky light). Front faces as the ground's: a
	// triangle's cross product points into the rock
	struct FRockBuilder
	{
		TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV0, UV2; TArray<FLinearColor> C;
		static void Sphere(TArray<FVector>& SV, TArray<int32>& ST)
		{
			static TArray<FVector> CV; static TArray<int32> CT;
			if (CV.Num() == 0)
			{
				const float P = (1.f + FMath::Sqrt(5.f)) * 0.5f;
				const FVector Base[12] = { FVector(-1, P, 0), FVector(1, P, 0), FVector(-1, -P, 0), FVector(1, -P, 0), FVector(0, -1, P), FVector(0, 1, P), FVector(0, -1, -P), FVector(0, 1, -P), FVector(P, 0, -1), FVector(P, 0, 1), FVector(-P, 0, -1), FVector(-P, 0, 1) };
				for (const FVector& B : Base) CV.Add(B.GetSafeNormal());
				CT = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
				for (int32 Lv = 0; Lv < 3; ++Lv)
				{
					TMap<uint64, int32> Midp; TArray<int32> NT;
					auto M = [&](int32 A, int32 B)
					{
						const uint64 K = (uint64(FMath::Min(A, B)) << 32) | uint64(FMath::Max(A, B));
						if (const int32* F = Midp.Find(K)) return *F;
						const int32 I = CV.Add(((CV[A] + CV[B]) * 0.5f).GetSafeNormal());
						Midp.Add(K, I);
						return I;
					};
					for (int32 t = 0; t + 2 < CT.Num(); t += 3)
					{
						const int32 A = CT[t], B = CT[t + 1], Cc = CT[t + 2], Ab = M(A, B), Bc = M(B, Cc), Ca = M(Cc, A);
						NT.Append({ A, Ab, Ca, B, Bc, Ab, Cc, Ca, Bc, Ab, Bc, Ca });
					}
					CT = MoveTemp(NT);
				}
				for (int32 t = 0; t + 2 < CT.Num(); t += 3)   // (wound so the cross product points in)
					if (FVector::DotProduct(FVector::CrossProduct(CV[CT[t + 1]] - CV[CT[t]], CV[CT[t + 2]] - CV[CT[t]]), CV[CT[t]] + CV[CT[t + 1]] + CV[CT[t + 2]]) > 0.f) Swap(CT[t + 1], CT[t + 2]);
			}
			SV = CV; ST = CT;
		}
		void Add(const FVector& Centre, const FVector& Ax, const FVector& Ac, const FVector& Up, const FVector& R, uint32 Seed, float Dark, const FVector& DarkDir)
		{
			FRandomStream Rs(int32(Seed & 0x7fffffff));
			TArray<FVector> SV; TArray<int32> ST; Sphere(SV, ST);
			FVector Pn[6]; float Po[6];
			for (int32 k = 0; k < 6; ++k) { Pn[k] = Rs.VRand(); Po[k] = Rs.FRandRange(0.62f, 0.9f); }
			const FVector Off(Rs.FRandRange(-60.f, 60.f), Rs.FRandRange(-60.f, 60.f), Rs.FRandRange(-60.f, 60.f));
			const int32 B = V.Num();
			for (const FVector& D : SV)
			{
				float Rr = 1.f;
				for (int32 k = 0; k < 6; ++k) { const float Dp = FVector::DotProduct(D, Pn[k]); if (Dp > 0.01f) Rr = FMath::Min(Rr, Po[k] / Dp); }
				Rr *= 1.f + 0.07f * FMath::PerlinNoise3D(D * 2.1f + Off) + 0.03f * FMath::PerlinNoise3D(D * 5.3f + Off * 1.7f);
				const FVector L = D * Rr * R;
				V.Add(Centre + Ax * L.X + Ac * L.Y + Up * L.Z);
			}
			for (int32 i : ST) T.Add(B + i);
			TArray<FVector> Nn; Nn.SetNumZeroed(SV.Num());
			for (int32 t = 0; t + 2 < ST.Num(); t += 3)
			{
				const FVector Cr = FVector::CrossProduct(V[B + ST[t + 1]] - V[B + ST[t]], V[B + ST[t + 2]] - V[B + ST[t]]);
				for (int32 q = 0; q < 3; ++q) Nn[ST[t + q]] -= Cr;
			}
			for (int32 i = 0; i < SV.Num(); ++i)
			{
				const FVector Nv = Nn[i].IsNearlyZero() ? FVector::UpVector : Nn[i].GetSafeNormal();
				N.Add(Nv);
				const float Moss = JeebWorld::Smooth01(0.55f, 0.9f, Nv.Z) * (0.5f + 0.5f * FMath::PerlinNoise3D(V[B + i] / 90.f + Off));
				C.Add(FLinearColor(0.f, 1.f - 0.6f * Moss, 0.f, 0.f));
				UV0.Add(FVector2D::ZeroVector);
				const float Dk = DarkDir.IsNearlyZero() ? Dark : Dark * JeebWorld::Smooth01(0.1f, 0.6f, FVector::DotProduct(Nv, DarkDir));
				UV2.Add(FVector2D(Dk, 0.f));
			}
		}
	};
}

TArray<FVector> AWaterfalls::Feet;
TArray<FVector> AWaterfalls::Lips;
TArray<FVector2D> AWaterfalls::Downs;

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
	Feet.Reset(); Lips.Reset(); Downs.Reset();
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
	UMaterialInterface* RockMat = AWorldTerrain::SharedGround(GetWorld());

	uint32 Hash = 0;
	for (int32 FallIdx = 0; FallIdx < Picked.Num(); ++FallIdx)
	{
		const FCandidate& C = Picked[FallIdx];
		const FVector2D Dn = C.Down, Across(-C.Down.Y, C.Down.X);
		const float W = FMath::Clamp(0.55f * C.Half, 250.f, 450.f);   // half the curtain's width at the mouth
		const FVector2D O = C.Foot - Dn * C.LipD;                      // the frame's origin: the top of the face; x runs downstream
		auto World = [&](float X, float U, float Z) { const FVector2D Q = O + Dn * X + Across * U; return FVector(Q.X, Q.Y, Z); };

		// 1. The face, measured: the drawn ground every 25 cm downstream, in columns 50 cm apart across; for each column and height (every
		// 25 cm) the face's front, the farthest point downstream where the ground still stands that high
		constexpr float DX = 25.f, DZ = 25.f, DU = 50.f;
		const float X0 = -800.f, X1 = C.LipD + 800.f;
		const int32 NXs = int32((X1 - X0) / DX) + 1;
		const float ZTop = C.LipZ + 300.f;
		const int32 NZ = int32((ZTop - RiverLevel) / DZ) + 1;
		const float UReach = W * 1.3f + 400.f;
		const int32 NU = 2 * int32(UReach / DU) + 1;
		TArray<float> Front; Front.Init(-1.0e9f, NU * NZ);   // [column * NZ + height]
		{
			TArray<float> S; S.SetNumUninitialized(NXs);
			for (int32 ui = 0; ui < NU; ++ui)
			{
				const float U = (ui - NU / 2) * DU;
				for (int32 xi = 0; xi < NXs; ++xi) { const FVector P = World(X0 + xi * DX, U, 0.f); S[xi] = Surface(P.X, P.Y); }
				for (int32 zi = 0; zi < NZ; ++zi)
				{
					const float Z = RiverLevel + zi * DZ;
					for (int32 xi = NXs - 1; xi >= 0; --xi) if (S[xi] >= Z) { Front[ui * NZ + zi] = X0 + xi * DX; break; }
				}
			}
		}
		// the face's front over a span of columns at a height (the most downstream of them)
		auto FrontAtLevel = [&](int32 zi, float ULo, float UHi)
		{
			zi = FMath::Clamp(zi, 0, NZ - 1);
			float Best = -1.0e9f;
			for (int32 ui = FMath::Max(0, FMath::FloorToInt(ULo / DU) + NU / 2); ui <= FMath::Min(NU - 1, FMath::CeilToInt(UHi / DU) + NU / 2); ++ui)
				Best = FMath::Max(Best, Front[ui * NZ + zi]);
			return Best;
		};
		auto FrontAt = [&](float Z, float ULo, float UHi)   // (between the measured heights, the nearer two blended: no 25 cm stairs)
		{
			const float Fz = FMath::Clamp((Z - RiverLevel) / DZ, 0.f, float(NZ - 1));
			const int32 z0 = FMath::FloorToInt(Fz);
			const float A = FrontAtLevel(z0, ULo, UHi), B = FrontAtLevel(z0 + 1, ULo, UHi);
			return (A < -1.0e8f || B < -1.0e8f) ? FMath::Max(A, B) : FMath::Lerp(A, B, Fz - z0);
		};
		if (bDump)
			for (float Z = RiverLevel; Z <= ZTop; Z += 200.f)
				UE_LOG(LogTemp, Log, TEXT("JEEBFALL face %.0f m up: front %.1f m (left edge %.1f, right edge %.1f)"), (Z - RiverLevel) / 100.f, FrontAt(Z, -W, W) / 100.f, FrontAt(Z, -W - 300.f, -W) / 100.f, FrontAt(Z, W, W + 300.f) / 100.f);

		// 2. The water's path down from a spring mouth at height ZE: in the mouth for 1.5 m, over the lip, then falling free at VH sideways;
		// wherever the face (plus Clear) stands further out the water is pushed out to clear it, and never moves back toward the rock
		constexpr float G = 980.f, Clear = 55.f;
		struct FPath { TArray<FVector2D> P; float Push = 0.f, MaxPush = 0.f; };   // (x, z)
		auto MakePath = [&](float ZE, float ULo, float UHi, float VH, float Back)
		{
			FPath R;
			const float XE = FrontAt(ZE, ULo, UHi);
			R.P.Add(FVector2D(XE - Back, ZE)); R.P.Add(FVector2D(XE + 30.f, ZE));
			float XPrev = XE + 30.f, Sum = 0.f; int32 N = 0;
			for (float Z = ZE - 10.f; Z > RiverLevel - 80.f; Z -= 10.f)
			{
				const float T = FMath::Sqrt(2.f * (ZE - Z) / G);
				const float Free = XE + 30.f + VH * T;
				// (the face a little above and below too, so one jutting cell never kinks the sheet)
				const float Need = Z > RiverLevel + 20.f ? FMath::Max3(FrontAt(Z, ULo, UHi), FrontAt(Z + 60.f, ULo, UHi), FrontAt(Z - 60.f, ULo, UHi)) + Clear : -1.0e9f;
				const float X = FMath::Max3(XPrev, Free, Need);
				const float Pushed = FMath::Max(0.f, Need - Free);   // (how far the face holds it out from a free fall)
				Sum += Pushed; ++N; R.MaxPush = FMath::Max(R.MaxPush, Pushed);
				R.P.Add(FVector2D(X, Z)); XPrev = X;
			}
			// smoothed (twice over 70 cm), never back toward the rock and never into it
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				TArray<FVector2D> Q = R.P;
				for (int32 i = 3; i + 3 < R.P.Num(); ++i) { float Sx = 0.f; for (int32 k = -3; k <= 3; ++k) Sx += Q[i + k].X; R.P[i].X = Sx / 7.f; }
			}
			for (int32 i = 2; i < R.P.Num(); ++i)
			{
				const float Z = R.P[i].Y;
				if (Z > RiverLevel + 20.f) R.P[i].X = FMath::Max(R.P[i].X, FrontAt(Z, ULo, UHi) + 0.6f * Clear);
				R.P[i].X = FMath::Max(R.P[i].X, R.P[i - 1].X);
			}
			R.Push = N ? Sum / N : 0.f;
			return R;
		};
		// the spring's height: the highest from which the water falls (almost) free; where the whole face leans back (today's fall: about 53
		// degrees all the way, so nothing falls free) the top, and the water comes down it as a cascade held just off the rock
		constexpr float VHMain = 240.f;
		const float ZMax = FMath::Min(C.LipZ - 40.f, RiverLevel + MaxDrop);
		float ZE = ZMax;
		bool bFree = false;
		for (float Z = ZMax; Z >= RiverLevel + 800.f; Z -= 50.f)
		{
			const FPath P = MakePath(Z, -W, W, VHMain, 150.f);
			if (P.Push <= 25.f && P.MaxPush <= 160.f) { ZE = Z; bFree = true; break; }
		}
		const FPath Main = MakePath(ZE, -W, W, VHMain, 150.f);
		const float XE = FrontAt(ZE, -W, W);
		UE_LOG(LogTemp, Log, TEXT("JEEBFALL spring %.1f m over the river (%s; face top %.1f m), %.1f m out from the top of the face; the face pushed the curtain %.0f cm on average, %.0f at most"),
			(ZE - RiverLevel) / 100.f, bFree ? TEXT("falls free") : TEXT("no height falls free: a cascade from the top"), (C.LipZ - RiverLevel) / 100.f, XE / 100.f, Main.Push, Main.MaxPush);

		// 3. A sheet along a path: rows every 35 cm of its length, columns across, bowed out in the middle, widening as it falls.
		// UV: U metres across (plus a per-layer offset), V metres along from the lip (negative in the mouth). Colour: R edge, G ends, B 1 = falling
		// water, A the layer's share
		auto Sheet = [&](const FPath& Pth, float UMid, float HalfW, float Out, float Widen, float Share, float UOff, float Bow)
		{
			// resample the path by its length
			TArray<FVector2D> Pts; TArray<float> Arc;
			float L = 0.f; Pts.Add(Pth.P[0]); Arc.Add(0.f);
			for (int32 i = 1; i < Pth.P.Num(); ++i)
			{
				const float Seg = FVector2D::Distance(Pth.P[i], Pth.P[i - 1]);
				float A0 = L; L += Seg;
				const float Next = Arc.Last() + 35.f;
				for (float S = Next; S <= L; S += 35.f) { const float T = (S - A0) / FMath::Max(Seg, 0.01f); Pts.Add(FMath::Lerp(Pth.P[i - 1], Pth.P[i], T)); Arc.Add(S); }
			}
			const float LipArc = FVector2D::Distance(Pth.P[0], Pth.P[1]);
			const float ZLip = Pth.P[0].Y, Fall = FMath::Max(ZLip - RiverLevel, 100.f);
			constexpr int32 NC = 11;
			TArray<FVector> V; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FVector> Nm;
			for (int32 r = 0; r < Pts.Num(); ++r)
			{
				const FVector2D Tn = (Pts[FMath::Min(r + 1, Pts.Num() - 1)] - Pts[FMath::Max(r - 1, 0)]).GetSafeNormal();
				const FVector2D Nrm(-Tn.Y, Tn.X);   // away from the rock (up on the lip, downstream on the fall)
				const float Fr = FMath::Clamp((ZLip - Pts[r].Y) / Fall, 0.f, 1.f);
				// (wider as it falls, and its sides wander a little at two lengths, so they are never ruler lines)
				const float HW = HalfW * (1.f + Widen * Fr) * (1.f + 0.07f * FMath::Sin(Arc[r] / 370.f + UOff) + 0.04f * FMath::Sin(Arc[r] / 130.f + 2.1f + 1.7f * UOff)) * FMath::Lerp(0.82f, 1.f, Smooth01(0.f, 400.f, Arc[r]));
				const float GEnd = Smooth01(0.f, 60.f, Arc[r]) * Smooth01(RiverLevel - 70.f, RiverLevel + 50.f, Pts[r].Y);
				for (int32 k = 0; k < NC; ++k)
				{
					const float Uc = -1.f + 2.f * k / (NC - 1);
					const float Bulge = Bow * (1.f - Uc * Uc) * Smooth01(0.f, 120.f, Arc[r]);
					const FVector2D Q = Pts[r] + Nrm * (Out + Bulge);
					V.Add(World(Q.X, UMid + Uc * HW, Q.Y));
					UV.Add(FVector2D((Uc * HW) / 100.f + UOff, (Arc[r] - LipArc) / 100.f));
					Col.Add(FLinearColor(1.f - Smooth01(0.55f, 1.f, FMath::Abs(Uc)), GEnd, 1.f, Share));
					Nm.Add(FVector(Dn * Nrm.X, Nrm.Y).GetSafeNormal());
				}
				if (r > 0)
				{
					const int32 B0 = (r - 1) * NC, B1 = r * NC;
					for (int32 k = 0; k + 1 < NC; ++k) Tri.Append({ B0 + k, B1 + k, B0 + k + 1, B0 + k + 1, B1 + k, B1 + k + 1 });
				}
			}
			UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
			PM->SetupAttachment(GetRootComponent());
			PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PM->SetCastShadow(false);
			PM->bAffectDistanceFieldLighting = false;
			PM->SetReceivesDecals(false);
			PM->RegisterComponent();
			PM->CreateMeshSection_LinearColor(0, V, Tri, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
			if (Mid) PM->SetMaterial(0, Mid);
			PM->SetCachedMaxDrawDistance(80000.f);
			Meshes.Add(PM);
			return Pts.Num();
		};
		const int32 Rows = Sheet(Main, 0.f, W, 0.f, 0.16f, 0.95f, 0.f, 35.f);
		Sheet(Main, 0.f, W * 1.06f, 32.f, 0.22f, 0.42f, 7.31f, 45.f);   // the veil, in front: thinner, wider, a different pattern
		// the side spill: out of a notch 2.5 m lower, beside the right cheek
		const float US = W + 115.f, ZS = ZE - 250.f;
		const FPath Spill = MakePath(ZS, US - 60.f, US + 60.f, 120.f, 60.f);
		Sheet(Spill, US, 48.f, 0.f, 0.5f, 0.8f, 3.77f, 8.f);

		// 4. Rocks: the spring's mouth (back wall in shade, lip slab, two cheeks, lintel), a few down the face's sides and round the pool
		FRockBuilder Rk;
		FRandomStream RS(0xFA11 + FallIdx * 977);
		const float MouthH = FMath::Max(W * 0.55f, 160.f) + 120.f;
		auto Frame = [&](float X, float U, float Z) { return World(X, U, Z); };
		const FVector Ax(Dn, 0.f), Ac(Across, 0.f), Up(0.f, 0.f, 1.f);
		auto Rock = [&](float X, float U, float Z, const FVector& R, float Dark, const FVector& DarkDir)
		{
			Rk.Add(Frame(X, U, Z), Ax, Ac, Up, R, RS.GetUnsignedInt(), Dark, DarkDir);
		};
		// (water round 2, 2026-12-08: the smooth procedural ovals read as eggs stuck on the face) The cheeks, the ribs down the face, the
		// spill's lip and the pool stones are the game's own mossy boulder (/Game/TownDecor/SM_BoulderMossy, as in the forest), each
		// turned and tipped at random and stretched to the size asked (R: half sizes along the fall's frame), with its middle where asked
		static UStaticMesh* BoulderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_BoulderMossy.SM_BoulderMossy"));
		UInstancedStaticMeshComponent* Bould = nullptr;
		if (BoulderMesh)
		{
			Bould = NewObject<UInstancedStaticMeshComponent>(this);
			Bould->SetupAttachment(GetRootComponent());
			Bould->SetStaticMesh(BoulderMesh);
			Bould->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Bould->SetCullDistances(0, 60000);
			Bould->RegisterComponent();
			Boulders.Add(Bould);
		}
		const FBox MB = BoulderMesh ? BoulderMesh->GetBoundingBox() : FBox(FVector(-50.f), FVector(50.f));
		const FMatrix Basis(Ax, Ac, Up, FVector::ZeroVector);
		auto Boulder = [&](float X, float U, float Z, const FVector& R)
		{
			if (!Bould) { Rock(X, U, Z, R, 0.f, FVector::ZeroVector); return; }
			const FQuat Q = Basis.ToQuat() * FRotator(RS.FRandRange(-12.f, 12.f), RS.FRandRange(0.f, 360.f), RS.FRandRange(-12.f, 12.f)).Quaternion();
			// (the turn about its own up mixes the half sizes: take the stretch along the turned axes, so it stays about the size asked)
			const FVector Ext = MB.GetExtent().ComponentMax(FVector(1.f));
			const FVector Sc(FMath::Max(R.X, R.Y) / Ext.X, FMath::Max(R.X, R.Y) / Ext.Y, R.Z / Ext.Z);
			const FVector C = Frame(X, U, Z);
			const FVector At = C - Q.RotateVector(Sc * MB.GetCenter());
			Bould->AddInstance(FTransform(Q, At - GetActorLocation(), Sc));
		};
		Rock(XE - 290.f, 0.f, ZE + 70.f, FVector(120.f, W + 110.f, MouthH * 0.75f), 0.6f, FVector::ZeroVector);           // back wall
		Rock(XE - 90.f, 0.f, ZE - 82.f, FVector(120.f, W + 50.f, 70.f), 0.f, FVector::ZeroVector);                          // lip slab
		// (round 3: no lintel; it read as a stone doorway. Two tall cheeks sunk into the slope make a cleft the spring comes out of)
		Boulder(XE - 110.f, -(W + 115.f), ZE + 60.f, FVector(190.f, 150.f, 170.f));                                       // left cheek, two stones
		Boulder(XE - 150.f, -(W + 95.f), ZE + 300.f, FVector(170.f, 140.f, 150.f));
		Boulder(XE - 130.f, W + 120.f, ZE + 90.f, FVector(180.f, 140.f, 160.f));                                          // right cheek
		Boulder(XE - 170.f, W + 100.f, ZE + 310.f, FVector(160.f, 130.f, 140.f));
		Boulder(XE - 40.f, W + 120.f, ZS - 70.f, FVector(110.f, 90.f, 70.f));                                             // the spill's lip
		// down the face either side of the curtain
		for (int32 s = 0; s < 2; ++s)
			for (int32 j = 0; j < 2; ++j)
			{
				const float Z = ZE - (ZE - RiverLevel) * (0.3f + 0.35f * j) + RS.FRandRange(-150.f, 150.f);
				const float Side = s == 0 ? -1.f : 1.f;
				const float U = Side * (W * (1.25f + 0.2f * j) + RS.FRandRange(90.f, 170.f)) + (s == 1 ? 60.f : 0.f);
				const float Fx = FrontAt(Z, U - 80.f, U + 80.f);
				if (Fx < -1.0e8f) continue;
				// (round 3: flat slabs read as shelf fungus; now upright ribs, mostly sunk into the face, as a cliff's rock shows)
				const float Rx = RS.FRandRange(150.f, 200.f);
				Boulder(Fx - 0.6f * Rx, U, Z, FVector(Rx, RS.FRandRange(120.f, 170.f), RS.FRandRange(150.f, 210.f)));
			}
		// round the pool (beside and behind where it lands, half under the water)
		const FVector2D LandXZ = Main.P.Last();
		float XLand = LandXZ.X;
		for (const FVector2D& P : Main.P) if (P.Y >= RiverLevel) XLand = P.X;
		for (int32 j = 0; j < 6; ++j)
		{
			const float A = (j % 2 ? 1.f : -1.f) * RS.FRandRange(55.f, 125.f) * PI / 180.f;
			const float D = W * RS.FRandRange(1.5f, 2.2f);
			const float R0 = RS.FRandRange(80.f, 160.f);
			Boulder(XLand + D * FMath::Cos(A), D * FMath::Sin(A), RiverLevel - 0.35f * R0, FVector(R0 * 1.2f, R0, R0 * 0.75f));
		}
		{
			UProceduralMeshComponent* RM = NewObject<UProceduralMeshComponent>(this);
			RM->SetupAttachment(GetRootComponent());
			RM->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // (clients only: a rock the server never built would fight its movement)
			RM->SetCastShadow(true);
			RM->bAffectDistanceFieldLighting = false;
			RM->RegisterComponent();
			RM->CreateMeshSection_LinearColor(0, Rk.V, Rk.T, Rk.N, Rk.UV0, Rk.UV0, Rk.UV2, TArray<FVector2D>(), Rk.C, TArray<FProcMeshTangent>(), false);
			if (RockMat) RM->SetMaterial(0, RockMat);
			RM->SetCachedMaxDrawDistance(90000.f);
			Rocks.Add(RM);
		}

		// 5. The pool: foam where it lands, streaming away downstream (an egg-shaped disc on the water, longer downstream). UV: U metres round,
		// V metres out; R fades to its rim; B 0 = pool
		const FVector2D LandP = O + Dn * (XLand + 40.f);
		{
			TArray<FVector> Vd; TArray<int32> Td; TArray<FVector2D> UVd; TArray<FLinearColor> Cd;
			constexpr int32 Ring = 9, Seg = 40;
			const float Rp = 1.7f * W;
			for (int32 ri = 0; ri < Ring; ++ri)
				for (int32 si = 0; si <= Seg; ++si)
				{
					const float A = 2.f * PI * si / Seg, Fr = float(ri) / (Ring - 1);
					const float Ca = FMath::Cos(A);   // 1 downstream
					const float Rr = Fr * Rp * (Ca > 0.f ? 1.f + 2.4f * Ca * Ca : 1.f - 0.35f * Ca * Ca);
					const FVector2D Q = LandP + (Dn * Ca + Across * FMath::Sin(A)) * Rr;
					Vd.Add(FVector(Q.X, Q.Y, RiverLevel + 3.f));
					UVd.Add(FVector2D(Rp * 2.f * PI / 100.f * si / Seg, Rr / 100.f));
					Cd.Add(FLinearColor(1.f - Smooth01(0.3f, 1.f, Fr), 1.f, 0.f, 0.9f));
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
			Pool->SetReceivesDecals(false);
			Pool->RegisterComponent();
			TArray<FVector> Nd; Nd.Init(FVector::UpVector, Vd.Num());
			Pool->CreateMeshSection_LinearColor(0, Vd, Td, Nd, UVd, Cd, TArray<FProcMeshTangent>(), false);
			if (Mid) Pool->SetMaterial(0, Mid);
			Pool->SetCachedMaxDrawDistance(60000.f);
			Meshes.Add(Pool);
		}
		// 6. Spray: a ring of soft upright sheets round where it lands, facing out (B 0.5 = spray; UV 0..1 across and up)
		{
			TArray<FVector> Vs; TArray<int32> Ts; TArray<FVector2D> UVs; TArray<FLinearColor> Cs; TArray<FVector> Ns;
			const float H = FMath::Clamp(0.22f * (ZE - RiverLevel), 450.f, 950.f);
			constexpr int32 NQ = 12;
			for (int32 q = 0; q < NQ; ++q)
			{
				const float A = 2.f * PI * (q + RS.FRandRange(-0.3f, 0.3f)) / NQ;
				const FVector2D Dir = Dn * FMath::Cos(A) + Across * FMath::Sin(A);
				const FVector2D Side(-Dir.Y, Dir.X);
				const FVector2D Cq = LandP + Dir * W * RS.FRandRange(0.35f, 0.75f);
				const float Hw = W * RS.FRandRange(0.55f, 0.85f), Hq = H * RS.FRandRange(0.7f, 1.1f), U0 = RS.FRand();
				const int32 B = Vs.Num();
				static const float Rv[3] = { 0.f, 0.3f, 1.f }, Gv[3] = { 0.45f, 1.f, 0.f };
				for (int32 r = 0; r < 3; ++r)
					for (int32 c = 0; c < 3; ++c)
					{
						const float Uc = c * 0.5f;
						const FVector2D P = Cq + Side * (Uc * 2.f - 1.f) * Hw;
						Vs.Add(FVector(P.X, P.Y, RiverLevel - 30.f + Rv[r] * Hq));
						UVs.Add(FVector2D(U0 + Uc * Hw / 300.f, Rv[r] * Hq / 300.f));
						Cs.Add(FLinearColor(c == 1 ? 1.f : 0.f, Gv[r], 0.5f, 0.55f));
						Ns.Add(FVector(Dir, 0.f));
					}
				for (int32 r = 0; r < 2; ++r)
					for (int32 c = 0; c < 2; ++c)
					{
						const int32 a = B + r * 3 + c, b = a + 1, d = a + 3, e = d + 1;
						Ts.Append({ a, d, b, b, d, e });
					}
			}
			UProceduralMeshComponent* Sp = NewObject<UProceduralMeshComponent>(this);
			Sp->SetupAttachment(GetRootComponent());
			Sp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Sp->SetCastShadow(false);
			Sp->bAffectDistanceFieldLighting = false;
			Sp->SetReceivesDecals(false);
			Sp->RegisterComponent();
			Sp->CreateMeshSection_LinearColor(0, Vs, Ts, Ns, UVs, Cs, TArray<FProcMeshTangent>(), false);
			if (Mid) Sp->SetMaterial(0, Mid);
			Sp->SetCachedMaxDrawDistance(40000.f);
			Meshes.Add(Sp);
		}
		// spray mist: a soft local fog round the foot
		{
			const float Rp = 1.7f * W;
			ULocalFogVolumeComponent* Mist = NewObject<ULocalFogVolumeComponent>(this);
			Mist->SetupAttachment(GetRootComponent());
			Mist->RegisterComponent();
			const float S = FMath::Max(1.3f * Rp, 700.f) / 500.f;   // (a unit sphere of 5 m)
			Mist->SetWorldLocation(FVector(LandP.X, LandP.Y, RiverLevel + 0.45f * S * 500.f));
			Mist->SetWorldScale3D(FVector(S, S, S));
			Mist->SetHeightFogExtinction(0.f);
			Mist->SetFogAlbedo(FLinearColor(0.88f, 0.91f, 0.95f));
			Mist->SetFogPhaseG(0.3f);
			Mist->SetRadialFogExtinction(0.f);
			Mist->SetVisibility(false);
			Mists.Add(Mist);
		}
		const FVector MouthW = World(XE, 0.f, ZE);
		Feet.Add(FVector(LandP.X, LandP.Y, RiverLevel));
		Lips.Add(MouthW);
		Downs.Add(Dn);
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(MouthW.X)) ^ (GetTypeHash(FMath::RoundToInt(MouthW.Y)) << 1) ^ GetTypeHash(FMath::RoundToInt(ZE)));
		UE_LOG(LogTemp, Log, TEXT("JEEBFALL fall on river %d: spring mouth at %.0f %.0f %.0f, lands at %.0f %.0f, drop %.1f m, %d rows, %.1f m wide, %d rock triangles"),
			C.River, MouthW.X, MouthW.Y, ZE, LandP.X, LandP.Y, (ZE - RiverLevel) / 100.f, Rows, 2.f * W / 100.f, Rk.T.Num() / 3);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBFALL built %d falls of %d candidates in %.2f s; hash=%08x (first drawn ground off the heights by over 1 m: %s)"), Picked.Num(), Cands.Num(), FPlatformTime::Seconds() - T0, Hash, GFirstHit.IsEmpty() ? TEXT("none") : *GFirstHit);
	GFallWorld = nullptr;

	// the rivers' and lake's wet bank band (WaterLook.cpp)
	JeebWaterLook::BuildShore(this, Shore);
}

void AWaterfalls::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const int32 Show = CVarFallShow.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Show != ShowNow)
	{
		ShowNow = Show;
		for (UProceduralMeshComponent* M : Meshes) if (M) M->SetVisibility(Show != 0);
		for (UProceduralMeshComponent* M : Rocks) if (M) M->SetVisibility(Show != 0);
		for (UInstancedStaticMeshComponent* M : Boulders) if (M) M->SetVisibility(Show != 0);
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
