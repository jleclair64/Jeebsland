#include "GroundSmooth.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OpenWorld.h"
#include "OakForest.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "RoadHouses.h"
#include "Misc/CommandLine.h"

namespace
{
	constexpr float CreaseDeg = 16.f;     // a turn of the slope this sharp across a vertex (judged over 8 m, or 4 m on the 2 m grid) is relaxed
	// (KeepSteep: a side this steep is left as it is: 45 degrees in the world, a cliff or climb face, the knight walks up to 44.8; 58 on Silver Point, whose cliff side is held anyway and whose 52-degree road banks are relaxed)
	constexpr float MaxDown = 200.f, MaxUp = 200.f;   // cm: never more (the Deeps keep 6 m of rock over their roofs; the ground over the caves is held)

	struct FGridD
	{
		float X0 = 0.f, Y0 = 0.f, S = 800.f;
		int32 NX = 0, NY = 0;
		TArray<float> D;
		bool Inside(float X, float Y) const { return X >= X0 && Y >= Y0 && X <= X0 + (NX - 1) * S && Y <= Y0 + (NY - 1) * S; }
		float At(float X, float Y) const
		{
			const float GX = (X - X0) / S, GY = (Y - Y0) / S;
			const int32 i = FMath::Clamp(FMath::FloorToInt(GX), 0, NX - 2), j = FMath::Clamp(FMath::FloorToInt(GY), 0, NY - 2);
			const float Fx = FMath::Clamp(GX - i, 0.f, 1.f), Fy = FMath::Clamp(GY - j, 0.f, 1.f);
			const float* P = D.GetData();
			// (laid flat across the meshes' triangles, each cell split along its B-C diagonal, as the ground is drawn)
			const float A = P[i * NY + j], B = P[(i + 1) * NY + j], C = P[i * NY + j + 1];
			if (Fx + Fy <= 1.f) return A + (B - A) * Fx + (C - A) * Fy;
			const float Dd = P[(i + 1) * NY + j + 1];
			return Dd + (C - Dd) * (1.f - Fx) + (B - Dd) * (1.f - Fy);
		}
	};
	FGridD GGridWorld, GSilver;
	bool GReady = false;

	// held where something was placed from the height before this pass, or must keep its exact shape
	struct FHold
	{
		TArray<TPair<FVector2D, float>> Discs;   // centre, radius
		TSet<int64> Bench;                       // 2 m cells held: within 4-5 m of a road's middle (its level bench), over a cave
		FVector2D SilverMid;
		static int64 Key(float X, float Y) { return (int64(FMath::FloorToInt(X / 200.f)) << 32) ^ int64(uint32(FMath::FloorToInt(Y / 200.f))); }
		FHold()
		{
			for (const JeebOpen::FSite& S : JeebOpen::Sites()) Discs.Add({ S.Pos, S.Radius + 1500.f });
			for (const JeebTerrain::FBuildingPad& P : JeebTerrain::BuildingPads()) Discs.Add({ P.Mid, P.Reach + 400.f });
			// (the caves: their mouths, and the ground over every passage and chamber, which has as little as 3 m of rock over it)
			if (JeebCaves::On()) for (const JeebCaves::FCave& C : JeebCaves::All()) { Discs.Add({ C.Mouth, 3000.f }); for (int32 s = 0; s < C.St.Num(); s += 2) { const JeebCaves::FStation& St = C.St[s]; const int32 R = FMath::CeilToInt((St.HalfW + 1200.f) / 200.f); for (int32 a = -R; a <= R; ++a) for (int32 b = -R; b <= R; ++b) if (a * a + b * b <= R * R) Bench.Add(Key(St.P.X + a * 200.f, St.P.Y + b * 200.f)); } }
			for (const JeebDeep::FMouth& M : JeebDeep::Mouths()) Discs.Add({ FVector2D(M.At), M.Kind == 0 ? 1000.f : 2500.f });   // (2026-12-08: the Summit Mouth, in a steep snow slope, kept its jagged cliff facets inside the 25 m disc: only its pad (9 m) is held now)
			auto AddLine = [&](const TArray<FVector2D>& L, int32 R2)
			{
				for (int32 i = 0; i < L.Num(); i += 3)   // (every 1.8 m)
					for (int32 a = -3; a <= 3; ++a) for (int32 b = -3; b <= 3; ++b) if (a * a + b * b <= R2) Bench.Add(Key(L[i].X + a * 200.f, L[i].Y + b * 200.f));
			};
			for (const TArray<FVector2D>& L : JeebOpen::RoadLines()) AddLine(L, 6);   // (their level half width is 4 m)
			for (const TArray<FVector2D>& L : JeebOakForest::RoadLines()) AddLine(L, 6);
			AddLine(JeebOpen::SilverRoadLine(), 4);   // (its bench is 3 m each side: the banks past it are relaxed)
			SilverMid = JeebOpen::SilverMid();
		}
	};

	bool Held(const FHold& K, float X, float Y, float Z)
	{
		using namespace JeebTerrain;
		if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < GroundHalf + 1600.f) return true;   // the original square
		if (JeebOakHill::InBox(X, Y, 1600.f) || JeebSteele::InBox(X, Y, 1600.f) || JeebBridge::InBox(X, Y)) return true;
		if (Z < JeebWorld::RiverLevel + 80.f || JeebWorld::WaterEdge(X, Y) < 400.f) return true;   // water, its edges and the beach
		if (K.Bench.Contains(FHold::Key(X, Y))) return true;
		if (JeebRoad::OnBuilding(X, Y, 8.f)) return true;
		const FVector2D P(X, Y);
		for (const TPair<FVector2D, float>& D : K.Discs) if (FVector2D::DistSquared(P, D.Key) < FMath::Square(D.Value)) return true;
		if (JeebOpen::SilverMountW(X, Y) > 0.f)
		{
			if (FVector2D::DistSquared(P, K.SilverMid) < FMath::Square(9000.f)) return true;   // the village on top, with its rolls
			if (JeebOpen::SilverOnPad(X, Y, 800.f) || JeebOpen::SilverLadderClear(X, Y) < 1200.f || JeebOpen::SilverWallsAt(X, Y)) return true;   // road houses' pads, the ladders, the cliff and its ledges
		}
		return false;
	}

	// relaxes one grid's creases; H the heights on its vertices (changed in place), Lock 1 where held. K: vertices each side a crease is
	// judged over; Grow: how far round a crease the relaxing reaches
	int32 Relax(TArray<float>& H, const TArray<uint8>& Lock, int32 NX, int32 NY, float S, int32 K, int32 Grow, int32 Passes, float KeepSteep)
	{
		const TArray<float> H0 = H;
		const float Tc = FMath::Tan(FMath::DegreesToRadians(KeepSteep));
		TArray<uint8> Mark, Wide; Mark.SetNumZeroed(NX * NY); Wide.SetNumZeroed(NX * NY);
		int32 First = 0;
		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			FMemory::Memzero(Mark.GetData(), Mark.Num());
			int32 N = 0;
			const float D = S * K, Dd = D * UE_SQRT_2;
			for (int32 i = K; i + K < NX; ++i)
				for (int32 j = K; j + K < NY; ++j)
				{
					const int32 k = i * NY + j;
					if (Lock[k]) continue;
					const float Z = H[k];
					bool bCrease = false, bSteep = false;
					auto Try = [&](float A, float C, float L)
					{
						const float S1 = (Z - A) / L, S2 = (C - Z) / L;
						if (FMath::Abs(S1) >= Tc || FMath::Abs(S2) >= Tc) { bSteep = true; return; }
						if (FMath::Abs(FMath::RadiansToDegrees(FMath::Atan(S1) - FMath::Atan(S2))) >= CreaseDeg) bCrease = true;
					};
					Try(H[k - K * NY], H[k + K * NY], D);
					Try(H[k - K], H[k + K], D);
					Try(H[k - K * NY + K], H[k + K * NY - K], Dd);
					Try(H[k - K * NY - K], H[k + K * NY + K], Dd);
					if (bCrease && !bSteep) { Mark[k] = 1; ++N; }
				}
			if (Pass == 0) First = N;
			if (N == 0) break;
			// the creases and Grow vertices round them
			FMemory::Memzero(Wide.GetData(), Wide.Num());
			for (int32 i = 0; i < NX; ++i)
				for (int32 j = 0; j < NY; ++j)
					if (Mark[i * NY + j])
						for (int32 a = FMath::Max(0, i - Grow); a <= FMath::Min(NX - 1, i + Grow); ++a)
							for (int32 b = FMath::Max(0, j - Grow); b <= FMath::Min(NY - 1, j + Grow); ++b) Wide[a * NY + b] = 1;
			// toward the 3x3 average (Jacobi: every vertex from the last pass's heights, the same on every machine)
			const TArray<float> Was = H;
			for (int32 i = 1; i + 1 < NX; ++i)
				for (int32 j = 1; j + 1 < NY; ++j)
				{
					const int32 k = i * NY + j;
					if (!Wide[k] || Lock[k]) continue;
					float Sum = 0.f, Wt = 0.f;
					for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) { if (a == 0 && b == 0) continue; const float W = (a == 0 || b == 0) ? 1.f : 0.7071f; Sum += Was[k + a * NY + b] * W; Wt += W; }
					// (never steeper than before toward a held or steep neighbour: the average only pulls the vertex between its neighbours)
					H[k] = FMath::Clamp(FMath::Lerp(Was[k], Sum / Wt, 0.6f), H0[k] - MaxDown, H0[k] + MaxUp);
				}
		}
		for (int32 k = 0; k < H.Num(); ++k) H[k] -= H0[k];   // (now the change)
		return First;
	}

	void Build(FGridD& G, const FHold& K, float X0, float Y0, int32 NX, int32 NY, float S, int32 Kc, int32 Grow, int32 Passes, float KeepSteep, int32 Edge, TFunctionRef<bool(float, float)> Skip, const TCHAR* Name)
	{
		G.X0 = X0; G.Y0 = Y0; G.S = S; G.NX = NX; G.NY = NY;
		TArray<float> H; H.SetNumUninitialized(NX * NY);
		TArray<uint8> Lock; Lock.SetNumZeroed(NX * NY);
		int32 NLock = 0;
		for (int32 i = 0; i < NX; ++i)
			for (int32 j = 0; j < NY; ++j)
			{
				const int32 k = i * NY + j;
				const float X = X0 + i * S, Y = Y0 + j * S;
				H[k] = JeebTerrain::HeightAt(X, Y);
				if (i < Edge || j < Edge || i >= NX - Edge || j >= NY - Edge || Skip(X, Y) || Held(K, X, Y, H[k])) { Lock[k] = 1; ++NLock; }
			}
		const int32 Found = Relax(H, Lock, NX, NY, S, Kc, Grow, Passes, KeepSteep);
		G.D = MoveTemp(H);
		float Lo = 0.f, Hi = 0.f; int32 Moved = 0;
		for (float V : G.D) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); if (FMath::Abs(V) > 10.f) ++Moved; }
		UE_LOG(LogTemp, Log, TEXT("JEEBSMOOTH %s: %dx%d at %.0f cm, %d held, %d creases found, %d vertices moved over 10 cm (%.0f to %.0f cm), hash=%08x"),
			Name, NX, NY, S, NLock, Found, Moved, Lo, Hi, FCrc::MemCrc32(G.D.GetData(), G.D.Num() * sizeof(float)));
	}
}

void JeebSmooth::Reset()
{
	GReady = false;
	GGridWorld = FGridD(); GSilver = FGridD();
}

void JeebSmooth::Prepare()
{
	GReady = false;
	GGridWorld = FGridD(); GSilver = FGridD();
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NoGroundSmooth"));
	if (bOff || !JeebOakHill::Enabled()) return;   // (the real world only: MoveLab and the labs keep their ground)
	const double T0 = FPlatformTime::Seconds();
	const FHold K;
	using namespace JeebTerrain;
	// the world's 8 m mesh: not inside the 2 m patches (one vertex round them held, so their edges still meet it)
	const float S = JeebWorld::WorldStep;
	Build(GGridWorld, K, JeebWorld::MinX, JeebWorld::MinY, FMath::RoundToInt((JeebWorld::MaxX - JeebWorld::MinX) / S) + 1, FMath::RoundToInt((JeebWorld::MaxY - JeebWorld::MinY) / S) + 1, S, 1, 1, 10, 45.f, 1,
		[S](float X, float Y) { for (const FFinePatch& P : FinePatches()) if (X > P.X0 - S - 1.f && X < P.X1 + S + 1.f && Y > P.Y0 - S - 1.f && Y < P.Y1 + S + 1.f) return true; return false; }, TEXT("world"));
	// Silver Point's mountain on its own 2 m ground (its outer 8 m held, so it meets the world's mesh)
	const FVector2D M = K.SilverMid;
	for (const FFinePatch& P : FinePatches())
		if (P.bWalls && M.X > P.X0 && M.X < P.X1 && M.Y > P.Y0 && M.Y < P.Y1)
			Build(GSilver, K, P.X0, P.Y0, FMath::RoundToInt((P.X1 - P.X0) / FineStep) + 1, FMath::RoundToInt((P.Y1 - P.Y0) / FineStep) + 1, FineStep, 2, 2, 30, 58.f, 4,
				[](float, float) { return false; }, TEXT("Silver Point"));
	GReady = true;
	UE_LOG(LogTemp, Log, TEXT("JEEBSMOOTH ready in %.0f ms"), (FPlatformTime::Seconds() - T0) * 1000.0);
}

float JeebSmooth::Delta(float X, float Y)
{
	if (!GReady) return 0.f;
	if (GSilver.NX > 0 && GSilver.Inside(X, Y)) return GSilver.At(X, Y);
	if (GGridWorld.NX > 0 && GGridWorld.Inside(X, Y)) return GGridWorld.At(X, Y);
	return 0.f;
}
