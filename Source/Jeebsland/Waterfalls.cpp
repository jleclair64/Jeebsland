#include "Waterfalls.h"
#include "WorldTerrain.h"
#include "WaterLook.h"
#include "Components/DecalComponent.h"
#include "Math/RandomStream.h"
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
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// The waterfalls (Waterfalls.h): where they are found and how each is built.
namespace
{
	TAutoConsoleVariable<int32> CVarFallShow(TEXT("jeeb.Fall.Show"), 1, TEXT("The waterfalls (the set piece east of Silver Point, Tools/fall_rock.py; Docs/Polish/Nature.md): 1 shown (default since 2026-12-08), 0 hidden. Live."), ECVF_Default);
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
		int32 Piece = 0;            // (2026-12-11) which set piece it gets: 0 the search's best (FallRock0), 1 the Frozen North's side fall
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
	const AActor* GFallSelf = nullptr;
	FString GFirstHit;
	float Surface(float X, float Y)
	{
		const float G = Ground(X, Y);
		if (!GFallWorld) return G;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebFall), true, GFallSelf);   // (never the set piece's own solid rock)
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

	// (2026-12-11, owner at the edge of THE FROZEN NORTH: "Can we add a waterfall here?") The second fall: a stream off the bare rock face
	// that stands 15-18 m straight out of the main river's east bank where the Frozen North begins (the river is the zone's edge there).
	// It is not found by the search above (the river never runs in under that face): it falls across the river, not down it, so its
	// frame's Down runs from the face to the river at a right angle to the current, and its Foot is the waterline at the face's foot.
	// Set piece 1 (Tools/fall_rock.py -- site 1). Worked out the same on every machine (the rock's solid is in the hash).
	const FVector2D SideFallNear(57900.f, 20000.f);
	bool SideFall(FCandidate& C)
	{
		using namespace JeebWorld;
		const TArray<FRiver>& Rs = Rivers();
		if (!Rs.Num()) return false;
		const TArray<FVector2D>& Pt = Rs[0].Pts;
		int32 Bi = 0; float Bd = 1.0e18f;
		for (int32 i = 0; i < Pt.Num(); ++i) { const float D = FVector2D::DistSquared(Pt[i], SideFallNear); if (D < Bd) { Bd = D; Bi = i; } }
		if (Bi < 1 || Bi + 1 >= Pt.Num()) return false;
		const FVector2D T = (Pt[Bi + 1] - Pt[Bi - 1]).GetSafeNormal(), Nl(-T.Y, T.X);
		const FVector2D A = Pt[Bi] + Nl * 2500.f, B = Pt[Bi] - Nl * 2500.f;
		const FVector2D Out = Ground(A.X, A.Y) > Ground(B.X, B.Y) ? Nl : -Nl;   // (toward the face)
		float D = 0.f;
		while (D < 4000.f) { const FVector2D Q = Pt[Bi] + Out * D; if (Surface(Q.X, Q.Y) >= RiverLevel + 30.f) break; D += 25.f; }
		C.River = 0; C.Along = Rs[0].Arc.IsValidIndex(Bi) ? Rs[0].Arc[Bi] : 0.f;
		C.Down = -Out; C.Foot = Pt[Bi] + Out * D;
		float H; RiverDistance(C.Foot.X, C.Foot.Y, H); C.Half = H;
		C.Piece = 1;
		Probe(C);
		return true;
	}

	// The set piece (2026-12-08, agent lights; Tools/fall_rock.py): a sculpted rock outcrop with a real channel the water runs down and
	// over, made once in Blender from the measured ground round the fall (-FallSite) and kept in Content/Data:
	//   FallRock<i>.bin  the rock: 'JFR1', vertex count, index count, then per vertex its place (cm, in the fall's frame: x along Down
	//                    from the foot, y across, z over the river), normal, rock amount (M_Ground's vertex green) and shade (UV2.x, no
	//                    sky light in the channel's clefts), then the triangles
	//   FallPiece<i>.csv the water laid on it: sheets (a path in the frame's x-z, a middle across, half widths at its ends, where it
	//                    lands), foam pads, spray rings and mist; and check points (the ground's height the rock was fitted to)
	struct FPieceSheet { float U = 0.f, Share = 0.9f, UOff = 0.f, Bow = 0.f, EndZ = 0.f, V0 = 0.f; TArray<FVector2D> P; TArray<float> PU, PW, PA; };   // (P: x, z; PU: across; PW: half width; PA: how much water there, times Share)
	struct FPiecePad { int32 Kind = 0; FVector At = FVector::ZeroVector; float A = 0.f, B = 0.f; };   // Kind 0 foam (A radius, B stretch downstream), 1 spray (A height, B radius), 2 mist (A radius)
	struct FPieceCheck { float X = 0.f, U = 0.f, Z = 0.f; };
	struct FPiece
	{
		TArray<FVector> V, N; TArray<float> Rock, Shade; TArray<int32> T;
		TArray<FPieceSheet> Sheets; TArray<FPiecePad> Pads; TArray<FPieceCheck> Checks;
	};
	bool LoadPiece(int32 Idx, FPiece& P)
	{
		const FString Dir = FPaths::ProjectContentDir() / TEXT("Data");
		TArray<uint8> B;
		if (!FFileHelper::LoadFileToArray(B, *(Dir / FString::Printf(TEXT("FallRock%d.bin"), Idx))) || B.Num() < 12 || FMemory::Memcmp(B.GetData(), "JFR1", 4) != 0) return false;
		int32 NV = 0, NI = 0;
		FMemory::Memcpy(&NV, B.GetData() + 4, 4); FMemory::Memcpy(&NI, B.GetData() + 8, 4);
		if (NV <= 0 || NI <= 0 || B.Num() != 12 + NV * 32 + NI * 4) return false;
		const float* F = reinterpret_cast<const float*>(B.GetData() + 12);
		P.V.SetNum(NV); P.N.SetNum(NV); P.Rock.SetNum(NV); P.Shade.SetNum(NV);
		for (int32 i = 0; i < NV; ++i, F += 8) { P.V[i] = FVector(F[0], F[1], F[2]); P.N[i] = FVector(F[3], F[4], F[5]); P.Rock[i] = F[6]; P.Shade[i] = F[7]; }
		P.T.SetNum(NI);
		FMemory::Memcpy(P.T.GetData(), B.GetData() + 12 + NV * 32, NI * 4);
		for (int32 t : P.T) if (t < 0 || t >= NV) return false;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(Dir / FString::Printf(TEXT("FallPiece%d.csv"), Idx)))) return false;
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("#"))) continue;
			TArray<FString> C; L.ParseIntoArray(C, TEXT(","));
			if (C.Num() < 2) continue;
			TArray<float> Nm; for (int32 k = 1; k < C.Num(); ++k) Nm.Add(FCString::Atof(*C[k]));
			if (C[0] == TEXT("sheet") && Nm.Num() >= 16)
			{
				FPieceSheet S; S.U = Nm[0]; S.Share = Nm[1]; S.UOff = Nm[2]; S.Bow = Nm[3]; S.EndZ = Nm[4]; S.V0 = Nm[5];
				for (int32 k = 6; k + 4 < Nm.Num(); k += 5) { S.P.Add(FVector2D(Nm[k], Nm[k + 2])); S.PU.Add(Nm[k + 1]); S.PW.Add(Nm[k + 3]); S.PA.Add(Nm[k + 4]); }
				if (S.P.Num() >= 2) P.Sheets.Add(MoveTemp(S));
			}
			else if ((C[0] == TEXT("foam") || C[0] == TEXT("spray") || C[0] == TEXT("mist")) && Nm.Num() >= 4)
			{
				FPiecePad D; D.Kind = C[0] == TEXT("foam") ? 0 : C[0] == TEXT("spray") ? 1 : 2;
				D.At = FVector(Nm[0], Nm[1], Nm[2]); D.A = Nm[3]; D.B = Nm.Num() > 4 ? Nm[4] : 0.f;
				P.Pads.Add(D);
			}
			else if (C[0] == TEXT("check") && Nm.Num() >= 3) P.Checks.Add({ Nm[0], Nm[1], Nm[2] });
		}
		return P.Sheets.Num() > 0;
	}
	// The rock's solid (2026-12-08, finish; Tools/fall_rock.py write_collision): FallCol<i>.bin, 'JFC1', vertex count, index count, the
	// places (cm, the fall's frame) and the triangles, wound as the drawn rock's
	bool LoadSolid(int32 Idx, TArray<FVector>& V, TArray<int32>& T)
	{
		TArray<uint8> B;
		if (!FFileHelper::LoadFileToArray(B, *(FPaths::ProjectContentDir() / TEXT("Data") / FString::Printf(TEXT("FallCol%d.bin"), Idx))) || B.Num() < 12 || FMemory::Memcmp(B.GetData(), "JFC1", 4) != 0) return false;
		int32 NV = 0, NI = 0;
		FMemory::Memcpy(&NV, B.GetData() + 4, 4); FMemory::Memcpy(&NI, B.GetData() + 8, 4);
		if (NV <= 0 || NI <= 0 || NI % 3 != 0 || B.Num() != 12 + NV * 12 + NI * 4) return false;
		const float* F = reinterpret_cast<const float*>(B.GetData() + 12);
		V.SetNum(NV);
		for (int32 i = 0; i < NV; ++i, F += 3) V[i] = FVector(F[0], F[1], F[2]);
		T.SetNum(NI);
		FMemory::Memcpy(T.GetData(), B.GetData() + 12 + NV * 12, NI * 4);
		for (int32 t : T) if (t < 0 || t >= NV) return false;
		return true;
	}
}

// (2026-12-09, agent lights) What the set piece keeps clear (Waterfalls.h JeebFall). Read once, on first ask, from any thread (a function
// static: the forest's planners ask from their worker threads)
namespace
{
	struct FFallClear
	{
		bool bOn = false;
		FVector2D Foot = FVector2D::ZeroVector, Down = FVector2D(1.f, 0.f), Across = FVector2D(0.f, 1.f);
		float CX0 = 0.f, CU0 = 0.f, CStep = 50.f; int32 CNX = 0, CNU = 0; TArray<uint8> Cover;   // (the frame's 50 cm grid, u fastest)
		FBox2D CoverBox = FBox2D(ForceInit);
		FVector2D Eye[2], Target = FVector2D::ZeroVector;
		FBox2D LaneBox = FBox2D(ForceInit);
	};
	constexpr float LaneAlong = 6000.f;    // how far down the river the lanes start (cm along its line)
	constexpr float LaneBack = 350.f;      // the eye stands this far up the bank from the water's edge
	constexpr float LaneNear = 400.f, LaneFar = 900.f;   // the lane's half width at the eye and at the fall
	constexpr int32 NumPieces = 2;   // (2026-12-11: the Frozen North's side fall, FallPiece1.csv)
	const FFallClear& FallClear(int32 Piece = 0)
	{
		static const TArray<FFallClear> All = []()
		{
		TArray<FFallClear> Out;
		for (int32 Pi = 0; Pi < NumPieces; ++Pi)
		{
			FFallClear& R = Out.AddDefaulted_GetRef();
#if !UE_BUILD_SHIPPING
			if (FParse::Param(FCommandLine::Get(), TEXT("FallNoClear"))) continue;
#endif
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data") / FString::Printf(TEXT("FallPiece%d.csv"), Pi)))) continue;
			TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
			bool bFrame = false;
			for (const FString& L : Lines)
			{
				TArray<FString> P; L.ParseIntoArray(P, TEXT(","));
				if (P.Num() >= 6 && P[0] == TEXT("frame"))
				{
					R.Foot = FVector2D(FCString::Atof(*P[1]), FCString::Atof(*P[2]));
					R.Down = FVector2D(FCString::Atof(*P[3]), FCString::Atof(*P[4])).GetSafeNormal();
					R.Across = FVector2D(-R.Down.Y, R.Down.X);
					bFrame = true;
				}
				else if (P.Num() >= 7 && P[0] == TEXT("cover"))
				{
					R.CX0 = FCString::Atof(*P[1]); R.CU0 = FCString::Atof(*P[2]); R.CStep = FMath::Max(1.f, FCString::Atof(*P[3]));
					R.CNX = FCString::Atoi(*P[4]); R.CNU = FCString::Atoi(*P[5]);
					if (P[6].Len() == R.CNX * R.CNU) { R.Cover.SetNumUninitialized(P[6].Len()); for (int32 i = 0; i < P[6].Len(); ++i) R.Cover[i] = P[6][i] == TEXT('1') ? 1 : 0; }
					else R.CNX = R.CNU = 0;
				}
			}
			if (!bFrame) continue;
			R.bOn = true;
			auto W = [&](float X, float U) { return R.Foot + R.Down * X + R.Across * U; };
			if (R.CNX > 0)
			{
				R.CoverBox += W(R.CX0, R.CU0); R.CoverBox += W(R.CX0 + R.CNX * R.CStep, R.CU0); R.CoverBox += W(R.CX0, R.CU0 + R.CNU * R.CStep); R.CoverBox += W(R.CX0 + R.CNX * R.CStep, R.CU0 + R.CNU * R.CStep);
			}
			// the lanes: down the river's own line from the point nearest the foot (the way that runs with Down: away from the cliff), 60 m
			// of it; an eye on each bank there, LaneBack up from the water's edge; both look at the falls' middle (3.5 m out, 1.2 m across)
			R.Target = W(350.f, -120.f);
			const TArray<JeebWorld::FRiver>& Rs = JeebWorld::Rivers();
			int32 BestR = -1, BestI = 0; float BestD = 1.0e12f;
			for (int32 r = 0; r < Rs.Num(); ++r)
				for (int32 i = 0; i < Rs[r].Pts.Num(); ++i) { const float D = FVector2D::DistSquared(Rs[r].Pts[i], R.Foot); if (D < BestD) { BestD = D; BestR = r; BestI = i; } }
			if (BestR >= 0 && Rs[BestR].Pts.Num() > 2)
			{
				const TArray<FVector2D>& Pt = Rs[BestR].Pts;
				const int32 N = Pt.Num();
				const int32 S = FVector2D::DotProduct(Pt[FMath::Min(BestI + 1, N - 1)] - Pt[FMath::Max(BestI - 1, 0)], R.Down) >= 0.f ? 1 : -1;
				int32 i = BestI; float Along = 0.f;
				while (Along < LaneAlong && i + S >= 0 && i + S < N) { Along += FVector2D::Distance(Pt[i], Pt[i + S]); i += S; }
				const FVector2D T = (Pt[FMath::Clamp(i + S, 0, N - 1)] - Pt[FMath::Clamp(i - S, 0, N - 1)]).GetSafeNormal();
				const FVector2D Side(-T.Y, T.X);
				const float Half = Rs[BestR].Halfs.IsValidIndex(i) ? Rs[BestR].Halfs[i] : Rs[BestR].HalfWidth;
				R.Eye[0] = Pt[i] + Side * (Half + LaneBack);
				R.Eye[1] = Pt[i] - Side * (Half + LaneBack);
				// (2026-12-11) a side fall (set piece 1: it falls across the river) is seen from the far bank: one eye straight across, one
				// 30 m down the far bank
				const FVector2D Tb = (Pt[FMath::Min(BestI + 1, N - 1)] - Pt[FMath::Max(BestI - 1, 0)]).GetSafeNormal();
				if (FMath::Abs(FVector2D::DotProduct(Tb, R.Down)) < 0.5f)
				{
					const float Hb = Rs[BestR].Halfs.IsValidIndex(BestI) ? Rs[BestR].Halfs[BestI] : Rs[BestR].HalfWidth;
					const FVector2D Far = Pt[BestI] + R.Down * (Hb + LaneBack);
					R.Eye[0] = Far; R.Eye[1] = Far + Tb * 3000.f;
				}
				for (int32 e = 0; e < 2; ++e) { R.LaneBox += R.Eye[e]; }
				R.LaneBox += R.Target;
				R.LaneBox = R.LaneBox.ExpandBy(LaneFar * 1.3f);
			}
		}
		return Out;
		}();
		return All[FMath::Clamp(Piece, 0, NumPieces - 1)];
	}
}

bool JeebFall::Covered(float X, float Y)
{
	for (int32 Pi = 0; Pi < NumPieces; ++Pi)
	{
		const FFallClear& C = FallClear(Pi);
		if (!C.bOn || C.CNX <= 0 || !C.CoverBox.IsInside(FVector2D(X, Y))) continue;
		const FVector2D Q = FVector2D(X, Y) - C.Foot;
		const int32 I = FMath::FloorToInt((FVector2D::DotProduct(Q, C.Down) - C.CX0) / C.CStep), J = FMath::FloorToInt((FVector2D::DotProduct(Q, C.Across) - C.CU0) / C.CStep);
		if (I >= 0 && J >= 0 && I < C.CNX && J < C.CNU && C.Cover[I * C.CNU + J] != 0) return true;
	}
	return false;
}

namespace
{
	bool InLane(const FFallClear& C, const FVector2D& P)
	{
		// (the edges wander +-20% at 7 m and +-8% at 2.3 m, so the lane reads as a glade's ragged edge, not a cut)
		const float Rag = 1.f + 0.2f * FMath::PerlinNoise2D(P / 700.f + FVector2D(3.7f, 1.1f)) + 0.08f * FMath::PerlinNoise2D(P / 230.f + FVector2D(9.3f, 5.2f));
		for (int32 e = 0; e < 2; ++e)
		{
			const FVector2D A = C.Eye[e], AB = C.Target - A;
			const float L2 = AB.SizeSquared();
			if (L2 < 1.f) continue;
			const float T = FVector2D::DotProduct(P - A, AB) / L2;
			if (T < -0.03f || T > 0.95f) continue;
			const float D = FVector2D::Distance(P, A + AB * FMath::Clamp(T, 0.f, 1.f));
			if (D < FMath::Lerp(LaneNear, LaneFar, FMath::Clamp(T, 0.f, 1.f)) * Rag) return true;
		}
		return false;
	}
}

bool JeebFall::ViewLane(float X, float Y)
{
	const FVector2D P(X, Y);
	for (int32 Pi = 0; Pi < NumPieces; ++Pi)
	{
		const FFallClear& C = FallClear(Pi);
		if (C.bOn && C.LaneBox.bIsValid && C.LaneBox.IsInside(P) && InLane(C, P)) return true;
	}
	return false;
}

void JeebFall::Views(TArray<FVector2D>& Eyes, FVector2D& Target)
{
	const FFallClear& C = FallClear();
	Eyes.Reset();
	if (C.bOn && C.LaneBox.bIsValid) { Eyes.Add(C.Eye[0]); Eyes.Add(C.Eye[1]); }
	Target = C.Target;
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
	const bool bServer = IsNetMode(NM_DedicatedServer);
	if (bServer) SetActorTickEnabled(false);
	Build(!bServer);   // (the server too since 2026-12-08: the rock's solid)
}

void AWaterfalls::Build(bool bVisual)
{
	using namespace JeebWorld;
	const double T0 = FPlatformTime::Seconds();
	Feet.Reset(); Lips.Reset(); Downs.Reset();
#if !UE_BUILD_SHIPPING
	const bool bDump = FParse::Param(FCommandLine::Get(), TEXT("FallDump"));
#else
	const bool bDump = false;
#endif
	GFallWorld = GetWorld(); GFallSelf = this; GFirstHit.Reset();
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
	// (2026-12-11) the search's best keeps set piece 0; the second is always the Frozen North's side fall (set piece 1)
	if (Picked.Num() > 1) Picked.SetNum(1);
	for (FCandidate& Pk : Picked) Pk.Piece = 0;
	// Each set piece stands in the frame it was made in (FallPiece<i>.csv), when the fall found today is within 30 m of it: the search
	// finds a foot where the ground over the river first drops under 1.5 m, and on a gentle run a few centimetres of change anywhere
	// up the river (a road's bank moved by the rivers' new banks, 2026-12-11) slid that point 7 to 12 m and the rock off its cliff
	auto Pin = [&](FCandidate& C)
	{
		const FFallClear& K = FallClear(C.Piece);
		if (!K.bOn || FVector2D::Distance(K.Foot, C.Foot) > 3000.f || FParse::Param(FCommandLine::Get(), TEXT("FallSite"))) return;   // (-FallSite: the site as found, to fit a new rock to)
		C.Foot = K.Foot; C.Down = K.Down;
		float H; RiverDistance(C.Foot.X, C.Foot.Y, H); C.Half = H;
		Probe(C);
	};
	for (FCandidate& Pk : Picked) Pin(Pk);
	{
		FCandidate Sf;
		if (SideFall(Sf))
		{
			Pin(Sf);
			UE_LOG(LogTemp, Log, TEXT("JEEBFALL side fall (set piece 1) at the foot %.0f %.0f, down %.3f %.3f: drop %.1f m, lip %.1f m back (water's edge %.1f m), steep %.2f"),
				Sf.Foot.X, Sf.Foot.Y, Sf.Down.X, Sf.Down.Y, Sf.Drop / 100.f, Sf.LipD / 100.f, Sf.EdgeD / 100.f, Sf.Steep);
			Picked.Add(Sf);
		}
	}

	UMaterialInterface* Base = bVisual ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Waterfall.M_Waterfall")) : nullptr;
	if (!Base && bVisual) UE_LOG(LogTemp, Warning, TEXT("JEEBFALL no /Game/M_Waterfall (run Tools/BuildWater.ps1): falls not drawn"));
	UMaterialInterface* RockMat = bVisual ? AWorldTerrain::SharedGround(GetWorld()) : nullptr;
	// one material instance per height the water lands at (its churning white foam is over the last 3.5 m above PoolZ)
	TMap<int32, UMaterialInstanceDynamic*> MidAt;
	auto MidFor = [&](float PoolZ) -> UMaterialInstanceDynamic*
	{
		if (!Base) return nullptr;
		const int32 Key = FMath::RoundToInt(PoolZ / 10.f);
		if (UMaterialInstanceDynamic** Found = MidAt.Find(Key)) return *Found;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetScalarParameterValue(TEXT("PoolZ"), PoolZ);
		MidAt.Add(Key, M); Mids.Add(M);
		return M;
	};
	auto NewMesh = [&](bool bShadow) -> UProceduralMeshComponent*
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(GetRootComponent());
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // (clients only: a rock the server never built would fight its movement)
		PM->SetCastShadow(bShadow);
		PM->bAffectDistanceFieldLighting = false;
		PM->SetReceivesDecals(false);
		PM->RegisterComponent();
		return PM;
	};

	uint32 Hash = 0;
	for (int32 PickIdx = 0; PickIdx < Picked.Num(); ++PickIdx)
	{
		const FCandidate& C = Picked[PickIdx];
		const int32 FallIdx = C.Piece;   // (the set piece's number: its files, its seed)
		const FVector2D Dn = C.Down, Across(-C.Down.Y, C.Down.X);
		// the set piece's frame: x along Down (away from the face, over the open river) from the foot, y across, z over the river
		auto World = [&](float X, float U, float Z) { const FVector2D Q = C.Foot + Dn * X + Across * U; return FVector(Q.X, Q.Y, RiverLevel + Z); };
#if !UE_BUILD_SHIPPING
		// (-FallSite, set piece 2026-12-08: the drawn ground round the fall in its own frame, for Tools/fall_rock.py to fit the rock to:
		// Saved/FallSite/site<i>.f32, heights over the river in cm, x (along Dn, from the foot) major, 25 cm; site<i>.u8 1 where it is
		// river; site<i>.json the frame)
		if (FParse::Param(FCommandLine::Get(), TEXT("FallSite")))
		{
			constexpr float SX0 = -4500.f, SX1 = 3000.f, SY = 3000.f, SS = 25.f;
			const int32 SNX = int32((SX1 - SX0) / SS) + 1, SNY = int32(2.f * SY / SS) + 1;
			TArray<float> Hs; Hs.SetNumUninitialized(SNX * SNY);
			TArray<uint8> Wet; Wet.SetNumZeroed(SNX * SNY);
			for (int32 i = 0; i < SNX; ++i)
				for (int32 j = 0; j < SNY; ++j)
				{
					const FVector2D Q = C.Foot + Dn * (SX0 + i * SS) + Across * (-SY + j * SS);
					Hs[i * SNY + j] = Surface(Q.X, Q.Y) - RiverLevel;
					Wet[i * SNY + j] = WaterEdge(Q.X, Q.Y) < 0.f ? 1 : 0;
				}
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("FallSite");
			TArray<uint8> B; B.SetNumUninitialized(Hs.Num() * sizeof(float)); FMemory::Memcpy(B.GetData(), Hs.GetData(), B.Num());
			FFileHelper::SaveArrayToFile(B, *(Dir / FString::Printf(TEXT("site%d.f32"), FallIdx)));
			FFileHelper::SaveArrayToFile(Wet, *(Dir / FString::Printf(TEXT("site%d.u8"), FallIdx)));
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"foot\":[%.1f,%.1f],\"down\":[%.6f,%.6f],\"across\":[%.6f,%.6f],\"river\":%.1f,\"half\":%.1f,\"x0\":%.0f,\"y0\":%.0f,\"step\":%.0f,\"nx\":%d,\"ny\":%d,\"lipd\":%.1f,\"lipz\":%.1f}\n"),
				C.Foot.X, C.Foot.Y, Dn.X, Dn.Y, Across.X, Across.Y, RiverLevel, C.Half, SX0, -SY, SS, SNX, SNY, C.LipD, C.LipZ - RiverLevel), *(Dir / FString::Printf(TEXT("site%d.json"), FallIdx)));
			UE_LOG(LogTemp, Log, TEXT("JEEBFALL site %d dumped: %dx%d at 25 cm"), FallIdx, SNX, SNY);
		}
#endif
		FPiece Pc;
		if (!LoadPiece(FallIdx, Pc)) { UE_LOG(LogTemp, Warning, TEXT("JEEBFALL no set piece for fall %d (Content/Data/FallRock%d.bin, FallPiece%d.csv; Tools/fall_rock.py): not drawn"), FallIdx, FallIdx, FallIdx); continue; }
		// the ground the rock was fitted to, checked: if the land here changes, the rock must be made again (Tools/fall_rock.py)
		float Off = 0.f;
		for (const FPieceCheck& K : Pc.Checks) { const FVector Q = World(K.X, K.U, 0.f); Off = FMath::Max(Off, FMath::Abs(Surface(Q.X, Q.Y) - RiverLevel - K.Z)); }
		if (Off > 60.f) UE_LOG(LogTemp, Warning, TEXT("JEEBFALL the ground under fall %d's set piece moved by up to %.0f cm since its rock was made: run Tools/fall_rock.py again (Docs/Polish/Nature.md)"), FallIdx, Off);

		// 0. The rock's solid (2026-12-08, finish), on every machine: the reduced copy of the rock (FallCol<i>.bin), never drawn, so a player
		// stands on its ledges and walks into its faces the same on the server and on his own machine. Its places, rounded to the
		// centimetre, go into the hash (compare the server's and a player's "JEEBFALL solid" lines)
		{
			TArray<FVector> SV; TArray<int32> ST;
			if (!LoadSolid(FallIdx, SV, ST))
			{
				UE_LOG(LogTemp, Warning, TEXT("JEEBFALL no solid for fall %d (Content/Data/FallCol%d.bin; Tools/fall_rock.py -- colonly): its rock can be walked through"), FallIdx, FallIdx);
			}
			else
			{
				TArray<int32> Cm; Cm.Reserve(SV.Num() * 3);
				for (FVector& P : SV) { P = World(P.X, P.Y, P.Z); Cm.Append({ int32(FMath::RoundToInt(P.X)), int32(FMath::RoundToInt(P.Y)), int32(FMath::RoundToInt(P.Z)) }); }
				UProceduralMeshComponent* S = NewObject<UProceduralMeshComponent>(this);
				S->SetupAttachment(GetRootComponent());
				S->bUseAsyncCooking = false;   // (solid at once: nothing may stand on it before it is)
				S->SetCastShadow(false);
				S->bAffectDistanceFieldLighting = false;
				S->SetReceivesDecals(false);
				S->SetVisibility(false);
				S->SetHiddenInGame(true);
				S->RegisterComponent();
				S->CreateMeshSection(0, SV, ST, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
				S->SetCollisionProfileName(TEXT("BlockAll"));
				S->ComponentTags.Add(FName(TEXT("JeebClimb")));   // (rock: climbable where too steep to walk, as the cliff round it; swimmers climb out on it too)
				Solids.Add(S);
				const uint32 SolidHash = FCrc::MemCrc32(Cm.GetData(), Cm.Num() * sizeof(int32));
				Hash = HashCombine(Hash, SolidHash);
				UE_LOG(LogTemp, Log, TEXT("JEEBFALL solid for fall %d: %d triangles, %d places; hash=%08x"), FallIdx, ST.Num() / 3, SV.Num(), SolidHash);
			}
		}
		Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(C.Foot.X)) ^ (GetTypeHash(FMath::RoundToInt(C.Foot.Y)) << 1) ^ GetTypeHash(Pc.V.Num()));
		if (!bVisual)
		{
			UE_LOG(LogTemp, Log, TEXT("JEEBFALL set piece on river %d at the foot %.0f %.0f: solid only (a server); the ground is within %.0f cm of what the rock was fitted to"), C.River, C.Foot.X, C.Foot.Y, Off);
			continue;
		}

		// 1. The rock (M_Ground: the cliff's own stone, painted in world space, so it runs on into the drawn cliff without a seam)
		{
			TArray<FVector> V; V.Reserve(Pc.V.Num());
			TArray<FVector> Nm; Nm.Reserve(Pc.V.Num());
			TArray<FLinearColor> Col; TArray<FVector2D> UV0, UV2;
			for (int32 i = 0; i < Pc.V.Num(); ++i)
			{
				V.Add(World(Pc.V[i].X, Pc.V[i].Y, Pc.V[i].Z));
				Nm.Add((FVector(Dn, 0.f) * Pc.N[i].X + FVector(Across, 0.f) * Pc.N[i].Y + FVector::UpVector * Pc.N[i].Z).GetSafeNormal());
				Col.Add(FLinearColor(0.f, Pc.Rock[i], 0.f, 0.f));
				UV0.Add(FVector2D::ZeroVector);
				UV2.Add(FVector2D(Pc.Shade[i], 0.f));
			}
			UProceduralMeshComponent* RM = NewMesh(true);
			RM->CreateMeshSection_LinearColor(0, V, Pc.T, Nm, UV0, UV0, UV2, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
			if (RockMat) RM->SetMaterial(0, RockMat);
			RM->SetCachedMaxDrawDistance(120000.f);
			Rocks.Add(RM);
		}

		// 2. The water: each sheet along its path, columns across, bowed out a little in the middle, its sides wandering. UV: U metres
		// across (plus a per-sheet offset), V metres along from where it leaves its lip (negative before). Colour: R edge, G ends, B 1 =
		// falling water, A the sheet's share times the point's (thin glassy water in the chute, more where it falls)
		int32 Rows = 0;
		for (const FPieceSheet& S : Pc.Sheets)
		{
			// (resampled every 30 cm of its length, the middle across and the half width carried along)
			TArray<FVector2D> Pts; TArray<float> Arc, PU, PW, PA;
			float L = 0.f; Pts.Add(S.P[0]); Arc.Add(0.f); PU.Add(S.PU[0]); PW.Add(S.PW[0]); PA.Add(S.PA[0]);
			for (int32 i = 1; i < S.P.Num(); ++i)
			{
				const float Seg = FVector2D::Distance(S.P[i], S.P[i - 1]);
				const float A0 = L; L += Seg;
				for (float Sd = Arc.Last() + 30.f; Sd <= L; Sd += 30.f)
				{
					const float T = (Sd - A0) / FMath::Max(Seg, 0.01f);
					Pts.Add(FMath::Lerp(S.P[i - 1], S.P[i], T)); Arc.Add(Sd); PU.Add(FMath::Lerp(S.PU[i - 1], S.PU[i], T)); PW.Add(FMath::Lerp(S.PW[i - 1], S.PW[i], T)); PA.Add(FMath::Lerp(S.PA[i - 1], S.PA[i], T));
				}
			}
			if (Arc.Last() < L - 5.f) { Pts.Add(S.P.Last()); Arc.Add(L); PU.Add(S.PU.Last()); PW.Add(S.PW.Last()); PA.Add(S.PA.Last()); }
			constexpr int32 NC = 9;
			TArray<FVector> V; TArray<int32> Tri; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FVector> Nm;
			// (2026-12-08, finish) the path at any arc (the rows are 30 cm apart), for the lip's rounded edge below
			auto At = [&](float A, FVector2D& Q, FVector2D& Tq, float& Aq)
			{
				A = FMath::Clamp(A, 0.f, Arc.Last());
				int32 i = FMath::Clamp(int32(A / 30.f), 0, Pts.Num() - 2);
				while (i > 0 && Arc[i] > A) --i;
				while (i < Pts.Num() - 2 && Arc[i + 1] < A) ++i;
				const float T = FMath::Clamp((A - Arc[i]) / FMath::Max(Arc[i + 1] - Arc[i], 0.01f), 0.f, 1.f);
				Q = FMath::Lerp(Pts[i], Pts[i + 1], T);
				Tq = (Pts[FMath::Min(i + 2, Pts.Num() - 1)] - Pts[FMath::Max(i - 1, 0)]).GetSafeNormal();
				Aq = FMath::Lerp(PA[i], PA[i + 1], T);
			};
			for (int32 r = 0; r < Pts.Num(); ++r)
			{
				// (2026-12-09: both sides used to swell together by up to 13% here, on top of the file's own wander, and the upper fall read as a
				// narrow neck stepping out to boxy shoulders at 20 m; each side now wanders on its own, by about 8%)
				const float HWl = PW[r] * (1.f + 0.05f * FMath::Sin(Arc[r] / 230.f + S.UOff) + 0.03f * FMath::Sin(Arc[r] / 71.f + 2.1f + 1.7f * S.UOff));
				const float HWr = PW[r] * (1.f + 0.05f * FMath::Sin(Arc[r] / 190.f + 1.3f * S.UOff + 2.4f) + 0.03f * FMath::Sin(Arc[r] / 83.f + 0.6f + 1.1f * S.UOff));
				const float GBot = Smooth01(S.EndZ - 40.f, S.EndZ + 40.f, Pts[r].Y);
				// (2026-12-08, finish: the upper fall's top edge was a ruler line) Round the lip the water pours over it as over the rock's own
				// rounded lip: the sides reach the edge first (the rock's lip curves back at its ends), so near the lip each column is laid a
				// little further along its path the further out it is (24 cm at the sides, give or take 7 by column): the crest is rounded,
				// thick in the middle, the sides already curling down, unevenly. The sides also thin out there. In the chute the water lies
				// nearly flat in its bed (a 15% bow; it bowed 32 cm up in the middle, a pale ridge seen from above). (Round 2: laid along the
				// path alone, the sides moved out toward the viewer, not down, and the fade-in at a sheet's top was one straight row: the sides
				// now also drop 20 cm, give or take 6, at the lip, and each column fades in at its own place, the middle first.)
				const float LipW = Smooth01(S.V0 - 90.f, S.V0 - 10.f, Arc[r]) * (1.f - Smooth01(S.V0 + 60.f, S.V0 + 220.f, Arc[r]));
				const float BowMul = S.V0 > 100.f ? FMath::Lerp(0.15f, 1.f, Smooth01(S.V0 - 80.f, S.V0 + 20.f, Arc[r])) : 1.f;
				for (int32 k = 0; k < NC; ++k)
				{
					const float Uc = -1.f + 2.f * k / (NC - 1);
					const float HW = Uc < 0.f ? HWl : HWr;
					const float Ak = Arc[r] + LipW * (24.f * Uc * Uc + 7.f * FMath::Sin(1.9f * k + 3.1f * S.UOff) * FMath::Abs(Uc));
					FVector2D Pk, Tn; float PAk;
					At(Ak, Pk, Tn, PAk);
					const FVector2D Nrm(-Tn.Y, Tn.X);
					const float Bulge = S.Bow * BowMul * (1.f - Uc * Uc) * Smooth01(0.f, 80.f, Ak);
					const float Droop = LipW * Smooth01(S.V0 - 20.f, S.V0 + 30.f, Arc[r]) * (20.f * Uc * Uc + 6.f * FMath::Sin(2.7f * k + 1.3f * S.UOff) * FMath::Abs(Uc));
					const FVector2D Q = Pk + Nrm * Bulge - FVector2D(0.f, Droop);
					const float J = 18.f * Uc * Uc + 8.f * (0.5f + 0.5f * FMath::Sin(2.3f * k + 4.1f * S.UOff));
					const float GEnd = Smooth01(J, 45.f + J, Arc[r]) * GBot;
					V.Add(World(Q.X, PU[r] + Uc * HW, Q.Y));
					UV.Add(FVector2D((Uc * HW) / 100.f + S.UOff, (Ak - S.V0) / 100.f));
					Col.Add(FLinearColor(1.f - Smooth01(FMath::Lerp(0.5f, 0.2f, LipW), 1.f, FMath::Abs(Uc)), GEnd, 1.f, S.Share * PAk * (1.f - 0.35f * LipW * Uc * Uc)));
					Nm.Add((FVector(Dn, 0.f) * Nrm.X + FVector::UpVector * Nrm.Y).GetSafeNormal());
				}
				if (r > 0)
				{
					const int32 B0 = (r - 1) * NC, B1 = r * NC;
					for (int32 k = 0; k + 1 < NC; ++k) Tri.Append({ B0 + k, B1 + k, B0 + k + 1, B0 + k + 1, B1 + k, B1 + k + 1 });
				}
			}
			UProceduralMeshComponent* PM = NewMesh(false);
			PM->CreateMeshSection_LinearColor(0, V, Tri, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
			if (UMaterialInstanceDynamic* M = MidFor(RiverLevel + S.EndZ)) PM->SetMaterial(0, M);
			PM->SetCachedMaxDrawDistance(100000.f);
			Meshes.Add(PM);
			Rows += Pts.Num();
		}

		// 3. Where it lands: foam pads (an egg-shaped disc on the water, longer downstream; UV U metres round, V metres out; R fades to its
		// rim; B 0 = pool), spray rings (soft upright sheets facing out; B 0.5 = spray) and the mist (a soft local fog, only within 250 m)
		FRandomStream RS(0xFA11 + FallIdx * 977);
		FVector FootW = World(600.f, 0.f, 0.f);
		for (const FPiecePad& D : Pc.Pads)
		{
			const FVector2D LandP(World(D.At.X, D.At.Y, 0.f));
			const float Z = RiverLevel + D.At.Z;
			if (D.Kind == 0)
			{
				TArray<FVector> Vd; TArray<int32> Td; TArray<FVector2D> UVd; TArray<FLinearColor> Cd;
				constexpr int32 Ring = 7, Seg = 32;
				const float Rp = D.A;
				for (int32 ri = 0; ri < Ring; ++ri)
					for (int32 si = 0; si <= Seg; ++si)
					{
						const float A = 2.f * PI * si / Seg, Fr = float(ri) / (Ring - 1);
						const float Ca = FMath::Cos(A);   // 1 downstream
						const float Rr = Fr * Rp * (Ca > 0.f ? 1.f + D.B * Ca * Ca : 1.f - 0.35f * Ca * Ca);
						const FVector2D Q = LandP + (Dn * Ca + Across * FMath::Sin(A)) * Rr;
						Vd.Add(FVector(Q.X, Q.Y, Z + 3.f));
						UVd.Add(FVector2D(Rp * 2.f * PI / 100.f * si / Seg, Rr / 100.f));
						Cd.Add(FLinearColor(1.f - Smooth01(0.3f, 1.f, Fr), 1.f, 0.f, 0.9f));
						if (ri > 0 && si > 0)
						{
							const int32 a = (ri - 1) * (Seg + 1) + si - 1, b = a + 1, c = ri * (Seg + 1) + si - 1, d = c + 1;
							Td.Append({ a, c, b, b, c, d });
						}
					}
				TArray<FVector> Nd; Nd.Init(FVector::UpVector, Vd.Num());
				UProceduralMeshComponent* Pool = NewMesh(false);
				Pool->CreateMeshSection_LinearColor(0, Vd, Td, Nd, UVd, Cd, TArray<FProcMeshTangent>(), false);
				if (UMaterialInstanceDynamic* M = MidFor(Z)) Pool->SetMaterial(0, M);
				Pool->SetCachedMaxDrawDistance(60000.f);
				Meshes.Add(Pool);
				if (D.At.Z < 50.f) FootW = FVector(LandP.X, LandP.Y, Z);
			}
			else if (D.Kind == 1)
			{
				TArray<FVector> Vs; TArray<int32> Ts; TArray<FVector2D> UVs; TArray<FLinearColor> Cs; TArray<FVector> Ns;
				const float H = D.A, W = D.B;
				constexpr int32 NQ = 9;
				for (int32 q = 0; q < NQ; ++q)
				{
					const float A = 2.f * PI * (q + RS.FRandRange(-0.3f, 0.3f)) / NQ;
					const FVector2D Dir = Dn * FMath::Cos(A) + Across * FMath::Sin(A);
					const FVector2D Side(-Dir.Y, Dir.X);
					const FVector2D Cq = LandP + Dir * W * RS.FRandRange(0.3f, 0.7f);
					const float Hw = W * RS.FRandRange(0.5f, 0.8f), Hq = H * RS.FRandRange(0.7f, 1.1f), U0 = RS.FRand();
					const int32 B = Vs.Num();
					static const float Rv[3] = { 0.f, 0.3f, 1.f }, Gv[3] = { 0.45f, 1.f, 0.f };
					for (int32 r = 0; r < 3; ++r)
						for (int32 c = 0; c < 3; ++c)
						{
							const float Uc = c * 0.5f;
							const FVector2D P = Cq + Side * (Uc * 2.f - 1.f) * Hw;
							Vs.Add(FVector(P.X, P.Y, Z - 30.f + Rv[r] * Hq));
							UVs.Add(FVector2D(U0 + Uc * Hw / 300.f, Rv[r] * Hq / 300.f));
							Cs.Add(FLinearColor(c == 1 ? 1.f : 0.f, Gv[r], 0.5f, 0.5f));
							Ns.Add(FVector(Dir, 0.f));
						}
					for (int32 r = 0; r < 2; ++r)
						for (int32 c = 0; c < 2; ++c)
						{
							const int32 a = B + r * 3 + c, b = a + 1, d = a + 3, e = d + 1;
							Ts.Append({ a, d, b, b, d, e });
						}
				}
				UProceduralMeshComponent* Sp = NewMesh(false);
				Sp->CreateMeshSection_LinearColor(0, Vs, Ts, Ns, UVs, Cs, TArray<FProcMeshTangent>(), false);
				if (UMaterialInstanceDynamic* M = MidFor(Z)) Sp->SetMaterial(0, M);
				Sp->SetCachedMaxDrawDistance(40000.f);
				Meshes.Add(Sp);
			}
			else
			{
				ULocalFogVolumeComponent* Mist = NewObject<ULocalFogVolumeComponent>(this);
				Mist->SetupAttachment(GetRootComponent());
				Mist->RegisterComponent();
				const float S = FMath::Max(D.A, 300.f) / 500.f;   // (a unit sphere of 5 m)
				Mist->SetWorldLocation(FVector(LandP.X, LandP.Y, Z + 0.45f * S * 500.f));
				Mist->SetWorldScale3D(FVector(S, S, S));
				Mist->SetHeightFogExtinction(0.f);
				Mist->SetFogAlbedo(FLinearColor(0.88f, 0.91f, 0.95f));
				Mist->SetFogPhaseG(0.3f);
				Mist->SetRadialFogExtinction(0.f);
				Mist->SetVisibility(false);
				Mists.Add(Mist);
				MistAt.Add(FVector(LandP.X, LandP.Y, Z));
			}
		}
		// (for test pictures) the foot and the top of the water
		FVector Top = FootW; float TopZ = -1.0e9f;
		for (const FPieceSheet& S : Pc.Sheets) if (S.P[0].Y > TopZ) { TopZ = S.P[0].Y; Top = World(S.P[0].X, S.PU[0], S.P[0].Y); }
		Feet.Add(FootW);
		Lips.Add(Top);
		Downs.Add(Dn);
		UE_LOG(LogTemp, Log, TEXT("JEEBFALL set piece on river %d at the foot %.0f %.0f: %d rock triangles, %d water sheets (%d rows), %d pads; the ground is within %.0f cm of what the rock was fitted to"),
			C.River, C.Foot.X, C.Foot.Y, Pc.T.Num() / 3, Pc.Sheets.Num(), Rows, Pc.Pads.Num(), Off);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBFALL built %d falls of %d candidates in %.2f s; hash=%08x (first drawn ground off the heights by over 1 m: %s)"), Picked.Num(), Cands.Num(), FPlatformTime::Seconds() - T0, Hash, GFirstHit.IsEmpty() ? TEXT("none") : *GFirstHit);
	// (2026-12-09) the ground kept clear round the set piece (JeebFall, read by the forest before this): where it is, and a warning if the
	// fall found today stands away from the frame the rock and the clearing were made in
	{
		TArray<FVector2D> Eyes; FVector2D Tgt;
		JeebFall::Views(Eyes, Tgt);
		FString E; for (const FVector2D& Q : Eyes) E += FString::Printf(TEXT(" %.0f %.0f"), Q.X, Q.Y);
		UE_LOG(LogTemp, Log, TEXT("JEEBFALL keep clear: view lanes from%s to %.0f %.0f%s"), Eyes.Num() ? *E : TEXT(" (none)"), Tgt.X, Tgt.Y,
			Picked.Num() && Eyes.Num() && FVector2D::Distance(Picked[0].Foot, Tgt) > 1500.f ? TEXT(" -- WARNING: the fall found today is not where FallPiece0.csv's frame says: run Tools/fall_rock.py again") : TEXT(""));
	}
	GFallWorld = nullptr; GFallSelf = nullptr;

	// the rivers' and lake's wet bank band (WaterLook.cpp; players only)
	if (bVisual) JeebWaterLook::BuildShore(this, Shore);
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
		MistNow = -1.f;
	}
	if (!Show) { for (ULocalFogVolumeComponent* M : Mists) if (M && M->IsVisible()) M->SetVisibility(false); return; }
	for (UMaterialInstanceDynamic* M : Mids)
		if (M)
		{
			M->SetVectorParameterValue(TEXT("Light"), ADayNight::TrailLight);
			M->SetScalarParameterValue(TEXT("Bright"), FMath::Max(0.f, CVarFallBright.GetValueOnGameThread()) * FMath::Lerp(1.f, 0.25f, ADayNight::Night));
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
		const bool bNear = i < MistAt.Num() && FVector::DistSquared(Cam, MistAt[i]) < FMath::Square(25000.f);
		const bool bOn = bNear && Want > 0.01f;
		if (bOn && (!M->IsVisible() || !FMath::IsNearlyEqual(Want, MistNow, 0.01f))) M->SetRadialFogExtinction(0.35f * Want);
		if (bOn != M->IsVisible()) M->SetVisibility(bOn);
	}
	MistNow = Want;
}
