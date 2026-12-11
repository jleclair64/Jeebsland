#include "MountSculpt.h"
#include "Terrain.h"
#include "OpenWorld.h"
#include "DeepCaves.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"

namespace
{
	struct FSculpt { int32 NX = 0, NY = 0; float X0 = 0.f, Y0 = 0.f, S = 200.f; TArray<float> D; uint32 Hash = 0; };
	const FSculpt& Grid()
	{
		static const FSculpt G = []()
		{
			FSculpt R; TArray<uint8> B;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data/SilverSculpt.bin");
			if (!FFileHelper::LoadFileToArray(B, *Path) || B.Num() < 24 || FMemory::Memcmp(B.GetData(), "SSC1", 4) != 0)
			{ UE_LOG(LogTemp, Error, TEXT("JEEBSCULPT %s missing or bad: Silver Point's mountain keeps its plain shape"), *Path); return R; }
			int32 N[2]; float F[3];
			FMemory::Memcpy(N, B.GetData() + 4, 8); FMemory::Memcpy(F, B.GetData() + 12, 12);
			if (N[0] < 2 || N[1] < 2 || B.Num() < 24 + N[0] * N[1] * 4) { UE_LOG(LogTemp, Error, TEXT("JEEBSCULPT %s is short"), *Path); return R; }
			R.NX = N[0]; R.NY = N[1]; R.X0 = F[0]; R.Y0 = F[1]; R.S = F[2];
			R.D.SetNumUninitialized(R.NX * R.NY);
			FMemory::Memcpy(R.D.GetData(), B.GetData() + 24, R.D.Num() * 4);
			R.Hash = FCrc::MemCrc32(B.GetData(), B.Num());
			return R;
		}();
		return G;
	}
	bool GReady = false;

	// rock over the Deeps' passages (as DeepCaves' own check, away from the mouths' frames): least, and how many points under 3.5 m
	void Cover(float& Least, int32& Thin, FVector& At)
	{
		Least = 1.0e9f; Thin = 0;
		for (const JeebDeep::FTunnel& T : JeebDeep::Tunnels())
			for (int32 i = 0; i < T.P.Num(); ++i)
			{
				bool bNearMouth = false;
				for (const JeebDeep::FMouth& M : JeebDeep::Mouths()) bNearMouth |= M.Box.ExpandBy(400.f).IsInside(T.P[i]);
				if (bNearMouth) continue;
				const FVector A = T.P[FMath::Max(i - 1, 0)], B = T.P[FMath::Min(i + 1, T.P.Num() - 1)];
				const FVector2D Tg = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal(), Lat(-Tg.Y, Tg.X);
				float C = 1.0e9f;
				for (const float X : { -1.f, 0.f, 1.f })
				{
					const FVector2D Q = FVector2D(T.P[i].X, T.P[i].Y) + Lat * (X * (T.W + 60.f));
					C = FMath::Min(C, JeebTerrain::HeightAt(Q.X, Q.Y) - (T.P[i].Z + T.Ht));
				}
				if (C < 350.f) ++Thin;
				if (C < Least) { Least = C; At = T.P[i]; }
			}
	}
}

void JeebSculpt::Reset() { GReady = false; }

void JeebSculpt::Prepare()
{
	GReady = false;
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NoSculpt"));
	if (bOff || !JeebOakHill::Enabled()) { UE_LOG(LogTemp, Log, TEXT("JEEBSCULPT off")); return; }   // (the real world only)
	const FSculpt& G = Grid();
	if (G.NX < 2) return;
#if !UE_BUILD_SHIPPING
	// before and after: the rock over the Deeps, and how far the ground moved at the ladders' ends and the mouths (all should stay put)
	float L0 = 0.f; int32 T0 = 0; FVector A0;
	Cover(L0, T0, A0);
#endif
	GReady = true;
#if !UE_BUILD_SHIPPING
	float L1 = 0.f; int32 T1 = 0; FVector A1;
	Cover(L1, T1, A1);
	float LadderMove = 0.f, MouthMove = 0.f;
	for (const JeebTerrain::FLadder& La : JeebOpen::SilverLadders())
		for (const FVector2D& P : { La.Pos, La.Pos + La.Out * 300.f, La.Pos - La.Out * 300.f }) LadderMove = FMath::Max(LadderMove, FMath::Abs(Delta(P.X, P.Y)));
	for (const JeebDeep::FMouth& M : JeebDeep::Mouths())
		for (float s = -4.f; s <= 12.f; s += 2.f) { const FVector2D P = FVector2D(M.At.X, M.At.Y) - M.D * (s * 100.f); MouthMove = FMath::Max(MouthMove, FMath::Abs(Delta(P.X, P.Y))); }
	float RoadMove = 0.f; for (const FVector2D& P : JeebOpen::SilverRoadLine()) RoadMove = FMath::Max(RoadMove, FMath::Abs(Delta(P.X, P.Y)));
	float Lo = 0.f, Hi = 0.f; for (const float V : G.D) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
	UE_LOG(LogTemp, Log, TEXT("JEEBSCULPT on: %dx%d at %.0f cm, %.1f to +%.1f m; the Deeps' least rock over a roof %.1f m (was %.1f; %d points under 3.5 m, were %d) at %.0f %.0f %.0f; moved on the road %.0f cm, at the ladders %.0f cm, at the mouths %.0f cm; hash=%08x"),
		G.NX, G.NY, G.S, Lo / 100.f, Hi / 100.f, L1 / 100.f, L0 / 100.f, T1, T0, A1.X, A1.Y, A1.Z, RoadMove, LadderMove, MouthMove, G.Hash);
#endif
}

float JeebSculpt::Delta(float X, float Y)
{
	if (!GReady) return 0.f;
	const FSculpt& G = Grid();
	const float Gx = (X - G.X0) / G.S, Gy = (Y - G.Y0) / G.S;
	if (Gx < 0.f || Gy < 0.f || Gx >= G.NX - 1 || Gy >= G.NY - 1) return 0.f;
	const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
	const float Fx = Gx - I, Fy = Gy - J;
	const float* D = G.D.GetData(); const int32 N = G.NY;
	return FMath::Lerp(FMath::Lerp(D[I * N + J], D[(I + 1) * N + J], Fx), FMath::Lerp(D[I * N + J + 1], D[(I + 1) * N + J + 1], Fx), Fy);
}
