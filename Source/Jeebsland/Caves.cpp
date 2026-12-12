#include "Caves.h"
#include "JeebTuning.h"
#include "DeepCaves.h"
#include "Waterfalls.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "MapRework.h"
#include "GroundMask.h"
#include "OpenWorld.h"
#include "SkillComponent.h"
#include "OakHill.h"
#include "FoeData.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HouseLoot.h"
#include "NpcBody.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"

// Docs/CavesPlan.md. Every number that decides where a cave is and what shape it has is here, and nothing in it reads anything but the
// finished height (JeebTerrain::HeightAt) and fixed numbers: the same caves on the server and every player's machine.

namespace
{
	TAutoConsoleVariable<float> CVarCaveSky(TEXT("jeeb.Cave.Sky"), 0.08f, TEXT("Caves: the share of the sky light kept with the camera all the way inside (1 none taken; the rock has no sky light of its own inside either way)."));
	TAutoConsoleVariable<float> CVarCaveExposure(TEXT("jeeb.Cave.Exposure"), 0.4f, TEXT("Caves: stops of exposure added with the camera all the way inside (0: as dark as it really is)."));
	TAutoConsoleVariable<float> CVarCaveGlow(TEXT("jeeb.Cave.Glow"), 2.5f, TEXT("Caves: the crystals' own glow (M_CaveCrystal Glow)."));
	TAutoConsoleVariable<float> CVarCaveLight(TEXT("jeeb.Cave.Light"), 225.f, TEXT("Caves: each light's mean strength (lumens; 450 until 2026-12-06, owner: 50% less)."));
	TAutoConsoleVariable<float> CVarCaveReach(TEXT("jeeb.Cave.Reach"), 1100.f, TEXT("Caves: each crystal light's reach (cm)."));
	TAutoConsoleVariable<int32> CVarCaveChannel(TEXT("jeeb.Cave.Channel"), 1, TEXT("Caves: 1 the crystal lights light only the cave shells, crystals, ore rocks and people (lighting channel 1), so they cannot shine through the rock onto the hillside; 0 everything."));
	TAutoConsoleVariable<int32> CVarCaveShadows(TEXT("jeeb.Cave.Shadows"), 0, TEXT("Caves: lights casting shadows: 0 none (their light shines through the rock onto the next stretch or round a bend), 1 one per cave, 2 all (each costs the scene drawn six times), 3 the jeeb.Cave.ShadowNear lit lights nearest the camera (2026-12-11)."));
	TAutoConsoleVariable<int32> CVarCaveShadowNear(TEXT("jeeb.Cave.ShadowNear"), 6, TEXT("Caves, jeeb.Cave.Shadows 3: how many of the lit lights nearest the camera cast shadows."));
	TAutoConsoleVariable<float> CVarCaveNear(TEXT("jeeb.Cave.LightsNear"), 1500.f, TEXT("Caves: a cave's lights are on while the camera is this near its mouth (cm), or inside it."));

	bool GPrepared = false;
	TArray<JeebCaves::FCave> GCaves;
	TArray<FBox2D> GFine;
	uint32 GHash = 0;

	inline float Sm(float A, float B, float X) { return JeebWorld::Smooth01(A, B, X); }
	inline float H(float X, float Y) { return JeebTerrain::HeightAt(X, Y); }
	inline float H(const FVector2D& P) { return JeebTerrain::HeightAt(P.X, P.Y); }

	// The passage's shape along it (cm from the mouth): two bends of opposite hand, a pinch, then the chamber, which closes in a round end
	constexpr float Len = 5900.f;
	// (the boss cave, 2026-12-05: a troll-sized mouth, 23 m of passage dropping about 3.5 m, then a chamber about 30 m wide and 11.5 m high)
	void BossShape(float A, float Floor0, float& Floor, float& HalfW, float& Height)
	{
		const float Ch = Sm(2300.f, 3300.f, A), Cl = Sm(5000.f, 5860.f, A);
		HalfW = FMath::Lerp(FMath::Lerp(FMath::Lerp(320.f, 290.f, Sm(0.f, 600.f, A)), 1500.f, Ch), 60.f, Cl);
		Height = FMath::Lerp(FMath::Lerp(FMath::Lerp(540.f, 500.f, Sm(0.f, 600.f, A)), 1150.f, Ch), 90.f, Cl);
		Floor = Floor0 - 150.f * Sm(0.f, 800.f, A) - 0.12f * FMath::Max(0.f, FMath::Min(A, 2500.f) - 800.f);
	}
	void Shape(bool bSea, float A, float Floor0, float& Floor, float& HalfW, float& Height)
	{
		HalfW = FMath::Lerp(270.f, 220.f, Sm(0.f, 600.f, A)) - 50.f * Sm(2400.f, 2700.f, A) * (1.f - Sm(2900.f, 3200.f, A));
		Height = bSea ? FMath::Lerp(560.f, 430.f, Sm(0.f, 1200.f, A)) : FMath::Lerp(470.f, 420.f, Sm(0.f, 600.f, A));
		Height -= 70.f * Sm(2400.f, 2700.f, A) * (1.f - Sm(2900.f, 3200.f, A));
		const float Ch = Sm(3900.f, 4700.f, A), Cl = Sm(5150.f, 5880.f, A);
		HalfW = FMath::Lerp(FMath::Lerp(HalfW, 700.f, Ch), 55.f, Cl);
		Height = FMath::Lerp(FMath::Lerp(Height, 760.f, Ch), 80.f, Cl);
		if (bSea) Floor = FMath::Lerp(JeebWorld::SeaLevel - 170.f, JeebWorld::SeaLevel + 30.f, Sm(0.f, 1400.f, A)) + 0.03f * FMath::Max(0.f, FMath::Min(A, 4300.f) - 1400.f);
		else Floor = Floor0 - 150.f * Sm(0.f, 800.f, A) - 0.05f * FMath::Max(0.f, FMath::Min(A, 4300.f) - 800.f);   // (down 1.5 m over the first 8 m: under the hill sooner)
		Floor -= 12.f * Ch * (1.f - Cl);   // (a shallow bowl in the chamber)
	}
	float Heading(float A, int32 Turn)
	{
		return Turn * FMath::DegreesToRadians(32.f * Sm(1500.f, 2400.f, A) - 64.f * Sm(2600.f, 3600.f, A) + 20.f * Sm(3900.f, 4900.f, A));
	}
	// ---- (2026-12-05b) the long Trollmaw: the owner, "make the cave about 20 times longer with twists and turns". The old cave's first
	// 25 m stay exactly as they were (its mouth, frame and cut ground cells); then a winding passage of about 420 m with slopes up and
	// down and three side rooms, then the boss chamber as before. The plan comes from a numbered seed; the first seed whose cave passes
	// every test (rock over it, clear of itself, other caves, The Deeps and water) is taken: the same on every machine.
	struct FBossPlan
	{
		int32 Seed = -1;
		float Lp = 0.f;                       // where the chamber starts (cm from the mouth)
		TArray<FVector3f> Turns;              // start, end, heading change (radians)
		TArray<FVector3f> Slopes;             // start, end, rise per cm
		TArray<FVector2f> Rooms;              // start, end
		float Len() const { return Lp + 3600.f; }
	};
	FBossPlan GPlan;   // (Seed < 0: the old short cave)
	FBossPlan MakePlan(int32 Seed, float Lp, int32 Turn)
	{
		FBossPlan P; P.Seed = Seed; P.Lp = Lp;
		FRandomStream R(7100 + Seed * 7919);
		P.Turns.Add(FVector3f(700.f, 1900.f, Turn * FMath::DegreesToRadians(35.f)));   // (the old cave's bend)
		P.Slopes.Add(FVector3f(800.f, 2500.f, -0.12f));                                  // (... and its drop)
		float A = 2500.f, Sign = float(-Turn), LastRoom = 2500.f;
		const float End = Lp - 3000.f;   // (the last 30 m run straight at the chamber)
		static const float SlopeSet[] = { -0.12f, -0.09f, -0.06f, -0.04f, -0.02f, 0.f, 0.03f, 0.06f };
		while (A < End - 1500.f)
		{
			const bool bRoomDue = P.Rooms.Num() < 3 && A > 6000.f && A + 2600.f < End && (A - LastRoom > (Lp - 6000.f) / 4.3f || (A - LastRoom > 7000.f && R.FRand() < 0.25f));
			if (bRoomDue)
			{
				P.Rooms.Add(FVector2f(A + 200.f, A + 2400.f));   // (straight and level through a room)
				A += 2600.f; LastRoom = A;
				continue;
			}
			const float L = FMath::Min(R.FRandRange(1800.f, 4200.f), End - A);
			if (R.FRand() < 0.72f) Sign = -Sign;
			P.Turns.Add(FVector3f(A, A + L, Sign * FMath::DegreesToRadians(R.FRandRange(25.f, 80.f))));
			P.Slopes.Add(FVector3f(A, A + L, SlopeSet[R.RandRange(0, UE_ARRAY_COUNT(SlopeSet) - 1)]));
			A += L;
		}
		return P;
	}
	float PlanHeading(const FBossPlan& P, float A)
	{
		float Hd = 0.f;
		for (const FVector3f& T : P.Turns) Hd += T.Z * Sm(T.X, T.Y, A);
		return Hd;
	}
	void PlanShape(const FBossPlan& P, float A, float Floor0, float& Floor, float& HalfW, float& Height)
	{
		const float Var = Sm(2500.f, 3500.f, A);
		HalfW = FMath::Lerp(320.f, 290.f, Sm(0.f, 600.f, A)) + Var * (30.f + 45.f * FMath::Sin(A / 1900.f + P.Seed));
		Height = FMath::Lerp(540.f, 500.f, Sm(0.f, 600.f, A)) + Var * (20.f + 55.f * FMath::Sin(A / 2700.f + 1.3f * P.Seed));
		for (const FVector2f& Rm : P.Rooms)
		{
			const float B = Sm(Rm.X, Rm.X + 600.f, A) * (1.f - Sm(Rm.Y - 600.f, Rm.Y, A));
			HalfW += 480.f * B; Height += 230.f * B;
		}
		const float Ch = Sm(P.Lp, P.Lp + 1000.f, A), Cl = Sm(P.Lp + 2700.f, P.Lp + 3560.f, A);
		HalfW = FMath::Lerp(FMath::Lerp(HalfW, 1500.f, Ch), 60.f, Cl);
		Height = FMath::Lerp(FMath::Lerp(Height, 1150.f, Ch), 90.f, Cl);
		Floor = Floor0 - 150.f * Sm(0.f, 800.f, A);
		for (const FVector3f& S : P.Slopes) Floor += S.Z * FMath::Clamp(A - S.X, 0.f, S.Y - S.X);
	}

	void BuildStations(JeebCaves::FCave& C)
	{
		C.St.Reset();
		FVector2D P = C.Mouth;
		const float Base = FMath::Atan2(C.D.Y, C.D.X);
		if (C.bBoss && GPlan.Seed >= 0)
		{
			for (float A = 0.f; A <= GPlan.Len() - 40.f; A += JeebCaves::Step)
			{
				JeebCaves::FStation S;
				S.A = A; S.P = P;
				const float Hd = Base + PlanHeading(GPlan, A);
				S.Dir = FVector2D(FMath::Cos(Hd), FMath::Sin(Hd));
				PlanShape(GPlan, A, C.Floor0, S.Floor, S.HalfW, S.Height);
				C.St.Add(S);
				const float Hn = Base + PlanHeading(GPlan, A + 0.5f * JeebCaves::Step);
				P += FVector2D(FMath::Cos(Hn), FMath::Sin(Hn)) * JeebCaves::Step;
			}
			C.Length = GPlan.Len();
			return;
		}
		C.Length = Len;
		for (float A = 0.f; A <= Len - 40.f; A += JeebCaves::Step)
		{
			JeebCaves::FStation S;
			S.A = A; S.P = P;
			const float Hd = Base + (C.bBoss ? C.Turn * FMath::DegreesToRadians(35.f * Sm(700.f, 1900.f, A)) : Heading(A, C.Turn));
			S.Dir = FVector2D(FMath::Cos(Hd), FMath::Sin(Hd));
			if (C.bBoss) BossShape(A, C.Floor0, S.Floor, S.HalfW, S.Height); else Shape(C.bSea, A, C.Floor0, S.Floor, S.HalfW, S.Height);
			C.St.Add(S);
			const float Hn = Base + (C.bBoss ? C.Turn * FMath::DegreesToRadians(35.f * Sm(700.f, 1900.f, A + 0.5f * JeebCaves::Step)) : Heading(A + 0.5f * JeebCaves::Step, C.Turn));
			P += FVector2D(FMath::Cos(Hn), FMath::Sin(Hn)) * JeebCaves::Step;
		}
	}
	// The least rock (cm) over the roof anywhere past the mouth, or a large negative number as soon as it is under MinWant
	float Cover(const JeebCaves::FCave& C, float MinWant)
	{
		float Least = 1.0e9f;
		for (const JeebCaves::FStation& S : C.St)
		{
			if (S.A < 1300.f) continue;   // (nearer the mouth the frame and the cut cells take care of it)
			const float Want = (S.A > 3900.f ? MinWant + 50.f : MinWant) + (C.bBoss && GPlan.Seed >= 0 && S.A > 2500.f ? 50.f : 0.f);   // (the long Trollmaw: 4 m of rock over the winding passage)
			for (const float X : { -1.f, -0.5f, 0.f, 0.5f, 1.f })
			if (C.bBoss || (X != 0.5f && X != -0.5f))   // (the boss chamber is 30 m wide: its roof is checked at five points across; the other caves as before)
			{
				const FVector2D Q = S.P + S.Lat() * (X * S.HalfW);
				const float Over = H(Q) - (S.Floor + S.Height);
				if (Over < Want) return -1.0e9f;
				Least = FMath::Min(Least, Over - (Want - MinWant));
			}
		}
		return Least;
	}
	float RoadDist(const FVector2D& P)
	{
		float Best = 1.0e9f;
		for (const TArray<FVector2D>& L : JeebOpen::RoadLines())
			for (int32 i = 0; i < L.Num(); i += 10) Best = FMath::Min(Best, float(FVector2D::DistSquared(P, L[i])));
		return FMath::Sqrt(Best);
	}
	bool Clear(const FVector2D& M)
	{
		if (M.X < JeebWorld::MinX + 9000.f || M.X > JeebWorld::MaxX - 9000.f || M.Y < JeebWorld::MinY + 9000.f || M.Y > JeebWorld::MaxY - 9000.f) return false;   // (well inside the map's edge walls)
		if (JeebWorld::WaterEdge(M.X, M.Y) < 2500.f) return false;
		for (const JeebOpen::FSite& S : JeebOpen::Sites()) if (FVector2D::Distance(M, S.Pos) < S.Radius + 6000.f) return false;
		if (FVector2D::Distance(M, JeebOpen::SilverMid()) < 46000.f) return false;   // (never on Silver Point's mountain, 2026-11-27; 460 m since the 230 m peak)
		return RoadDist(M) > 4000.f;
	}

	// A mountain cave: the best mouth in a box (a spot at the foot of a rise, gentle and dry in front, enough rock over the whole passage)
	bool FindMountain(JeebCaves::FCave& Out, const FBox2D& Box, float MinZ, float MaxZ, int32 Turn, float HighBonus)
	{
		struct FCand { FVector2D M, D; float Score; };
		TArray<FCand> Cands;
		int32 Rej[6] = { 0, 0, 0, 0, 0, 0 };
		for (float X = Box.Min.X; X <= Box.Max.X; X += 500.f)
			for (float Y = Box.Min.Y; Y <= Box.Max.Y; Y += 500.f)
			{
				const FVector2D M(X, Y);
				const float F = H(M);
				++Rej[0]; if (F < MinZ || F > MaxZ) continue; ++Rej[1];
				for (int32 k = 0; k < 16; ++k)
				{
					const float Ang = 2.f * PI * k / 16.f;
					const FVector2D D(FMath::Cos(Ang), FMath::Sin(Ang)), L(-D.Y, D.X);
					const float Back = H(M + D * 500.f) - F;
					if (Back < 200.f) continue; ++Rej[2];
					const float F1 = H(M - D * 300.f), F2 = H(M - D * 700.f);
					if (F1 < F - 200.f || F1 > F + 40.f || F2 < F - 450.f || F2 > F + 60.f) continue; ++Rej[3];
					const float L1 = H(M + L * 400.f), L2 = H(M - L * 400.f);
					if (L1 < F - 200.f || L1 > F + 300.f || L2 < F - 200.f || L2 > F + 300.f) continue; ++Rej[4];
					JeebCaves::FCave C; C.Mouth = M; C.D = D; C.Floor0 = F - 5.f; C.Turn = Turn;
					BuildStations(C);
					const float Cv = Cover(C, 300.f);
					if (Cv < 0.f) continue; ++Rej[5];
					Cands.Add({ M, D, FMath::Min(Cv, 1200.f) + 1.5f * FMath::Min(Back, 800.f) - 2.f * FMath::Abs(F - F1) + HighBonus * F });
				}
			}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		for (const FCand& Cd : Cands)
		{
			bool bFar = true;
			for (const JeebCaves::FCave& O : GCaves) bFar &= FVector2D::Distance(O.Mouth, Cd.M) > 15000.f;   // (no two caves within 150 m)
			if (!bFar || !Clear(Cd.M)) continue;
			Out.Mouth = Cd.M; Out.D = Cd.D; Out.Floor0 = H(Cd.M) - 5.f; Out.Turn = Turn; Out.Score = Cd.Score;
			BuildStations(Out);
			Out.MinCover = Cover(Out, 300.f);
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVE search %s: %d mouths with rock enough, best %.0f %.0f heading %.0f, ground %.1f m, score %.0f"), *Out.Name, Cands.Num(), Cd.M.X, Cd.M.Y, FMath::RadiansToDegrees(FMath::Atan2(Cd.D.Y, Cd.D.X)), H(Cd.M) / 100.f, Cd.Score);
			return true;
		}
		UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE search %s: no mouth in X %.0f..%.0f Y %.0f..%.0f (%d with rock enough, none clear of roads and water; spots %d, in height %d, dirs rising behind %d, gentle in front %d, level beside %d; ground at the box middle %.0f)"), *Out.Name, Box.Min.X, Box.Max.X, Box.Min.Y, Box.Max.Y, Cands.Num(), Rej[0], Rej[1], Rej[2], Rej[3], Rej[4], H(Box.GetCenter()));
		return false;
	}

	// The boss cave (2026-12-05, Docs/TrollBossPlan.md): the nearest good mouth to Oak Hill's plaza at the foot of one of the forest hills'
	// rock faces, 150-520 m out, with rock over the whole big chamber. The same tests as a mountain cave; its own clearances (the forest's
	// roads 40 m, water 25 m, Oak Hill's box, the old square, Steele Creek).
	const bool GBossPin = true;
	float GBossBack3 = 330.f, GBossBack6 = 560.f;
	bool FindBoss(JeebCaves::FCave& Out)
	{
		const FVector2D Plaza(JeebOakHill::PosX, JeebOakHill::PosY);
		auto ForestRoad = [](const FVector2D& P)
		{
			float Best = 1.0e18f;
			for (const TArray<FVector2D>& L : JeebOakForest::RoadLines()) for (int32 i = 0; i < L.Num(); i += 4) Best = FMath::Min(Best, float(FVector2D::DistSquared(P, L[i])));
			return FMath::Sqrt(Best);
		};
		struct FCand { FVector2D M, D; float Score; int32 Turn; };
		TArray<FCand> Cands;
		int32 Rej[6] = { 0, 0, 0, 0, 0, 0 };
		// (the search below takes about 5 s, on every machine at every start. The spot it found on 2026-12-05 is tried first, alone, with the
		// same tests; only if the land there has changed so that it fails does the whole search run again. Same answer on every machine.)
		for (int32 Pass = GBossPin ? 0 : 1; Pass < 2 && Cands.Num() == 0; ++Pass)
		for (float X = Pass == 0 ? 23250.f : Plaza.X - 52000.f; X <= (Pass == 0 ? 23250.f : Plaza.X + 52000.f); X += 400.f)
			for (float Y = Pass == 0 ? 44690.f : Plaza.Y - 52000.f; Y <= (Pass == 0 ? 44690.f : Plaza.Y + 52000.f); Y += 400.f)
			{
				const FVector2D M(X, Y);
				const float Dp = FVector2D::Distance(M, Plaza);
				++Rej[0]; if (Dp < 15000.f || Dp > 52000.f) continue;
				if (FMath::Abs(X) < 22000.f && FMath::Abs(Y) < 22000.f) continue;   // (the old square)
				if (JeebFoes::InTown(X, Y, 6000.f) || JeebWorld::WaterEdge(X, Y) < 2500.f) continue;
				++Rej[1];
				const float F = H(M);
				for (int32 k = Pass == 0 ? 3 : 0; k < (Pass == 0 ? 4 : 16); ++k)
				{
					const float Ang = 2.f * PI * k / 16.f;
					const FVector2D D(FMath::Cos(Ang), FMath::Sin(Ang)), L(-D.Y, D.X);
					// (a real face behind the mouth, as tall as the mouth within 6 m: on a gentle slope the frame stands free of the hill like a hoop)
					const float Back3 = H(M + D * 300.f) - F, Back = H(M + D * 600.f) - F;
					if (Back3 < GBossBack3 || Back < GBossBack6) continue; ++Rej[2];
					const float F1 = H(M - D * 300.f), F2 = H(M - D * 700.f);
					if (F1 < F - 200.f || F1 > F + 40.f || F2 < F - 450.f || F2 > F + 60.f) continue; ++Rej[3];
					const float L1 = H(M + L * 400.f), L2 = H(M - L * 400.f);
					if (L1 < F - 220.f || L1 > F + 320.f || L2 < F - 220.f || L2 > F + 320.f) continue; ++Rej[4];
					for (int32 Turn = -1; Turn <= 1; Turn += 2)
					{
						JeebCaves::FCave C; C.bBoss = true; C.Mouth = M; C.D = D; C.Floor0 = F - 5.f; C.Turn = Turn;
						BuildStations(C);
						const float Cv = Cover(C, 300.f);
						if (Cv < 0.f) continue;
						// (the whole of it clear of the forest's roads and of water, not only the mouth)
						bool bOk = ForestRoad(M - D * 600.f) > 4000.f;
						for (int32 i = 0; i < C.St.Num() && bOk; i += 4) bOk = ForestRoad(C.St[i].P) > 2500.f && JeebWorld::WaterEdge(C.St[i].P.X, C.St[i].P.Y) > 2000.f && !JeebFoes::InTown(C.St[i].P.X, C.St[i].P.Y, 3000.f);
						if (!bOk) continue;
						++Rej[5];
						Cands.Add({ M, D, FMath::Min(Cv, 1000.f) + 2.f * FMath::Min(Back3, 600.f) + FMath::Min(Back, 900.f) - 2.f * FMath::Abs(F - F1) - 0.012f * Dp, Turn });
					}
				}
			}
		if (Cands.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE search %s: no mouth within 520 m of Oak Hill (spots %d, clear %d, rising behind %d, gentle in front %d, level beside %d, rock enough %d)"), *Out.Name, Rej[0], Rej[1], Rej[2], Rej[3], Rej[4], Rej[5]);
			return false;
		}
		Cands.StableSort([](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		const FCand& Cd = Cands[0];
		Out.bBoss = true; Out.Mouth = Cd.M; Out.D = Cd.D; Out.Floor0 = H(Cd.M) - 5.f; Out.Turn = Cd.Turn; Out.Score = Cd.Score;
		BuildStations(Out);
		Out.MinCover = Cover(Out, 300.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVE search %s: %d mouths with rock enough, best %.0f %.0f heading %.1f turn %d (%.0f m from Oak Hill's plaza, road %.0f m), ground %.1f m, rise behind %.0f cm in 3 m and %.0f in 6 m, score %.0f"), *Out.Name, Cands.Num(), Cd.M.X, Cd.M.Y,
			FMath::RadiansToDegrees(FMath::Atan2(Cd.D.Y, Cd.D.X)), Cd.Turn, FVector2D::Distance(Cd.M, Plaza) / 100.f, ForestRoad(Cd.M) / 100.f, H(Cd.M) / 100.f, H(Cd.M + Cd.D * 300.f) - H(Cd.M), H(Cd.M + Cd.D * 600.f) - H(Cd.M), Cd.Score);
		return true;
	}

	// A sea cave: a sheer, beachless stretch of the north-east wall, the mouth at the wall's foot in deep water
	bool FindSea(JeebCaves::FCave& Out, float X0, float X1, int32 Turn)
	{
		if (!JeebRework::On()) return false;
		float Best = -1.0e9f; JeebCaves::FCave Pick;
		int32 Rs[6] = { 0, 0, 0, 0, 0, 0 };
		for (float X = X0; X <= X1; X += 500.f)
		{
			const JeebRework::FSeaCliff Cl = JeebRework::SeaCliffAt(X);
			++Rs[0]; if (Cl.Top < 2200.f || Cl.Beach > 0.15f) continue; ++Rs[1];
			bool bNear = false;
			for (const float Cx : JeebRework::CoveX) bNear |= FMath::Abs(X - Cx) < 5000.f;
			for (const JeebRework::FStack& K : JeebRework::Stacks()) bNear |= FMath::Abs(X - K.X) < K.R * 1.5f + 800.f;
			if (bNear) continue; ++Rs[2];
			const float Ya = JeebWorld::CoastY(X - 1000.f), Yb = JeebWorld::CoastY(X + 1000.f);
			if (FMath::Abs(Yb - Ya) > 1200.f) continue;   // (not where the line turns sharply: an inlet or a headland's nose)
			FVector2D D = FVector2D(Ya - Yb, 2000.f).GetSafeNormal();   // (perpendicular to the coast, toward the land: -Y)
			if (D.Y > 0.f) D = -D;
			const FVector2D Sea(X, JeebWorld::CoastY(X) + 2500.f);
			float Wall = -1.f;
			for (float S = 0.f; S < 9000.f; S += 50.f) if (H(Sea + D * S) > JeebWorld::SeaLevel + 300.f) { Wall = S; break; }
			if (Wall < 0.f) continue; ++Rs[3];
			const FVector2D M = Sea + D * (Wall - 100.f);
			if (FVector2D::Distance(M, JeebOpen::SilverMid()) < 36000.f) continue;   // (clear of Silver Point's mountain: the cliff side ends about 250 m out, so the sea wall 400 m north stays its own)
			if (H(M - D * 400.f) > JeebWorld::SeaLevel - 150.f) continue;   // &
			++Rs[4];
			if (H(M + D * 900.f) < JeebWorld::SeaLevel + 1800.f) continue;
			JeebCaves::FCave C; C.bSea = true; C.Mouth = M; C.D = D; C.Floor0 = JeebWorld::SeaLevel - 170.f; C.Turn = Turn;
			BuildStations(C);
			const float Cv = Cover(C, 300.f);
			if (Cv < 0.f) continue;
			const float Score = FMath::Min(Cv, 1500.f) + 0.2f * Cl.Top;
			if (Score > Best) { Best = Score; Pick = C; Pick.Score = Score; Pick.MinCover = Cv; }
		}
		if (Best < -1.0e8f) { UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE search %s: no sea mouth in X %.0f..%.0f (spots %d, sheer %d, clear %d, wall %d, deep %d)"), *Out.Name, X0, X1, Rs[0], Rs[1], Rs[2], Rs[3], Rs[4]); return false; }
		const FString Name = Out.Name;
		Out = Pick; Out.Name = Name;
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVE search %s: best %.0f %.0f heading %.0f, wall top %.1f m, score %.0f"), *Out.Name, Out.Mouth.X, Out.Mouth.Y, FMath::RadiansToDegrees(FMath::Atan2(Out.D.Y, Out.D.X)), H(Out.Mouth + Out.D * 900.f) / 100.f, Out.Score);
		return true;
	}

	// The 2 m ground cells left out at a mouth: any of whose corners or middle lies inside the passage's width + 1 m and under its roof + 1.5 m,
	// within the first 15 m (the frame covers where they were; deeper in the hill is over the roof)
	void FindHoles(JeebCaves::FCave& C)
	{
		C.Holes.Reset();
		const FVector2D M = C.Mouth;
		for (float X0 = FMath::FloorToFloat((M.X - 2200.f) / 200.f) * 200.f; X0 < M.X + 2200.f; X0 += 200.f)
			for (float Y0 = FMath::FloorToFloat((M.Y - 2200.f) / 200.f) * 200.f; Y0 < M.Y + 2200.f; Y0 += 200.f)
			{
				bool bCut = false;
				for (const FVector2D& Q : { FVector2D(X0, Y0), FVector2D(X0 + 200.f, Y0), FVector2D(X0, Y0 + 200.f), FVector2D(X0 + 200.f, Y0 + 200.f), FVector2D(X0 + 100.f, Y0 + 100.f) })
				{
					int32 Bi = 0; float Bd = 1.0e18f;
					for (int32 i = 0; i < C.St.Num() && C.St[i].A <= 1600.f; ++i) { const float Dd = FVector2D::DistSquared(Q, C.St[i].P); if (Dd < Bd) { Bd = Dd; Bi = i; } }
					const JeebCaves::FStation& S = C.St[Bi];
					const float Along = S.A + FVector2D::DotProduct(Q - S.P, S.Dir), Lat = FVector2D::DotProduct(Q - S.P, S.Lat());
					if (Along < -60.f || Along > 1500.f || FMath::Abs(Lat) > S.HalfW + 100.f) continue;
					if (H(Q) > S.Floor + S.Height + 150.f) continue;
					bCut = true; break;
				}
				if (bCut) C.Holes.Add(JeebCaves::CellKey(X0, Y0));
			}
	}

	void PlaceInside(JeebCaves::FCave& C, int32 Index)
	{
		C.Crystals.Reset(); C.Lights.Reset(); C.Torches.Reset(); C.Fills.Reset();
		if (C.bBoss)
		{
			// wall torches (SM_TorchWall: its back plate at its origin, standing out along +Y, the flame about 1 m up), 2.3 m over the floor:
			// one wall then the other along the passage, ten round the chamber; each with its light a little out from the wall
			auto Torch = [&](int32 Si, bool bLeft)
			{
				const JeebCaves::FStation& S = C.St[Si];
				// the ring point on that side nearest 2.3 m over the floor
				int32 Bk = JeebCaves::FloorN; float Bd = 1.0e9f;
				for (int32 k = JeebCaves::FloorN; k < JeebCaves::RingN; ++k)
				{
					const FVector W = JeebCaves::RingPoint(C, Si, k);
					const float Lat = FVector2D::DotProduct(FVector2D(W.X, W.Y) - S.P, S.Lat());
					if ((Lat > 0.f) != bLeft) continue;
					const float Dz = FMath::Abs(W.Z - (S.Floor + 230.f));
					if (Dz < Bd) { Bd = Dz; Bk = k; }
				}
				const FVector W = JeebCaves::RingPoint(C, Si, Bk);
				FVector2D In = S.P - FVector2D(W.X, W.Y); In = In.GetSafeNormal();
				const FVector At(W.X + In.X * 28.f, W.Y + In.Y * 28.f, S.Floor + 230.f);
				const FTransform Xf(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)) - 90.f, 0.f), At);
				C.Torches.Add(Xf);
				C.Lights.Add(Xf.TransformPosition(FVector(0.f, 60.f, 110.f)));
			};
			bool bLeft = C.Turn > 0;
			C.Rooms.Reset(); C.Dress.Reset(); C.Chests.Reset();
			if (GPlan.Seed < 0)
			{
				for (int32 i = 0; i < C.St.Num(); ++i)
				{
					const float A = C.St[i].A;
					if (A >= 600.f && A < 2500.f && FMath::Fmod(A, 750.f) < JeebCaves::Step) { Torch(i, bLeft); bLeft = !bLeft; }
					if (A >= 2850.f && A <= 5250.f && FMath::Fmod(A - 2850.f, 600.f) < JeebCaves::Step) { Torch(i, true); Torch(i, false); }
				}
				int32 Mid = 0; for (int32 i = 0; i < C.St.Num(); ++i) if (FMath::Abs(C.St[i].A - 4150.f) < FMath::Abs(C.St[Mid].A - 4150.f)) Mid = i;
				C.Arena = FVector(C.St[Mid].P.X, C.St[Mid].P.Y, C.St[Mid].Floor); C.ArenaR = 1080.f; C.ArenaD = C.St[Mid].Dir;
				return;
			}
			// (the long Trollmaw) torches every 11 m along the passage, one wall then the other, with dark stretches between lit ones
			// (about a third dark); both walls in the side rooms and round the chamber
			const float Lp = GPlan.Lp;
			auto InRoom = [&](float A) { for (const FVector2f& Rm : GPlan.Rooms) if (A > Rm.X - 300.f && A < Rm.Y + 300.f) return true; return false; };
			for (int32 i = 0; i < C.St.Num(); ++i)
			{
				const float A = C.St[i].A;
				const bool bDark = A > 3000.f && FMath::Sin(A / 5300.f + GPlan.Seed * 0.7f) > 0.5f;
				// (2026-12-05 playtest #4: the dark stretches went near-black at 51, 325 and 376 m. They keep a torch every 22 m instead of
				// none, and a dim cool fill hangs under the roof halfway between every two torch spots, so no stretch is black and the torches'
				// orange has a cool side to it. The fills cast no shadows and reach 9 m; only those within 40 m of the camera are lit.)
				if (A >= 600.f && A < Lp && !InRoom(A) && FMath::Fmod(A, bDark ? 2200.f : 1100.f) < JeebCaves::Step) { Torch(i, bLeft); bLeft = !bLeft; }
				if (A >= 1100.f && A < Lp - 300.f && FMath::Fmod(A + 550.f, 1100.f) < JeebCaves::Step) C.Fills.Add(FVector(C.St[i].P.X, C.St[i].P.Y, C.St[i].Floor + 0.72f * C.St[i].Height));
				if (A >= Lp + 550.f && A <= Lp + 2950.f && FMath::Fmod(A - Lp - 550.f, 600.f) < JeebCaves::Step) { Torch(i, true); Torch(i, false); }
			}
			auto StationAt = [&](float A) { int32 Bi = 0; for (int32 i = 0; i < C.St.Num(); ++i) if (FMath::Abs(C.St[i].A - A) < FMath::Abs(C.St[Bi].A - A)) Bi = i; return Bi; };
			for (const FVector2f& Rm : GPlan.Rooms)
			{
				const int32 Si = StationAt(0.5f * (Rm.X + Rm.Y));
				Torch(Si, true); Torch(Si, false);
				const JeebCaves::FStation& S = C.St[Si];
				C.Rooms.Add(FVector(S.P.X, S.P.Y, S.Floor));
			}
			const int32 Mid = StationAt(Lp + 1850.f);
			C.Arena = FVector(C.St[Mid].P.X, C.St[Mid].P.Y, C.St[Mid].Floor); C.ArenaR = 1080.f; C.ArenaD = C.St[Mid].Dir;

			// the dressing: everything stands on the flat floor (a ring's floor is level across), against a wall, from a fixed seed
			FRandomStream R(9400 + GPlan.Seed);
			auto Spot = [&](int32 Si, float Side, float In, float Along) -> FVector
			{
				const JeebCaves::FStation& S = C.St[Si];
				const FVector2D Q = S.P + S.Lat() * (Side * (0.92f * S.HalfW - In)) + S.Dir * Along;
				return FVector(Q.X, Q.Y, S.Floor - 3.f);
			};
			auto Add = [&](const TCHAR* Mesh, const FVector& At, float Yaw, float Scale = 1.f, bool bCollide = false, float Roll = 0.f, float Pitch = 0.f)
			{
				JeebCaves::FDress D; D.Mesh = Mesh; D.Xf = FTransform(FRotator(Pitch, Yaw, Roll), At, FVector(Scale)); D.bCollide = bCollide;
				C.Dress.Add(D);
			};
			auto WallYaw = [&](int32 Si, float Side) { const FVector2D L = C.St[Si].Lat() * -Side; return FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X)); };   // (facing out of the wall)
			const TCHAR* Crate = TEXT("/Game/TownDecor/SM_Crate.SM_Crate"); const TCHAR* CrateOpen = TEXT("/Game/TownDecor/SM_CrateOpen.SM_CrateOpen"); const TCHAR* CrateNoLid = TEXT("/Game/TownDecor/SM_CrateNoLid.SM_CrateNoLid");
			const TCHAR* Barrel = TEXT("/Game/TownDecor/SM_Barrel.SM_Barrel"); const TCHAR* BarrelS = TEXT("/Game/TownDecor/SM_BarrelSmall.SM_BarrelSmall");
			const TCHAR* Rock = TEXT("/Game/TrollKit/SM_TrollRock.SM_TrollRock"); const TCHAR* Sacks = TEXT("/Game/TownDecor/SM_SackPileOpen.SM_SackPileOpen"); const TCHAR* SackStack = TEXT("/Game/TownDecor/SM_SackStack.SM_SackStack");
			const TCHAR* Pick = TEXT("/Game/Props/SM_Pickaxe.SM_Pickaxe"); const TCHAR* Cart = TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"); const TCHAR* GClub = TEXT("/Game/Props/SM_GoblinClub.SM_GoblinClub");
			const TCHAR* Rope = TEXT("/Game/TownDecor/SM_RopeCoil.SM_RopeCoil"); const TCHAR* Logs = TEXT("/Game/TownDecor/SM_LogStackSmall.SM_LogStackSmall"); const TCHAR* Fire = TEXT("/Game/TownDecor/SM_Firewood.SM_Firewood");
			const TCHAR* Pail = TEXT("/Game/TownDecor/SM_Pail.SM_Pail"); const TCHAR* Bones = TEXT("bones"); const TCHAR* Skull = TEXT("skull"); const TCHAR* Ribs = TEXT("ribs"); const TCHAR* Goblin = TEXT("goblin");
			auto Corpse = [&](const FVector& At, float Yaw)
			{
				Add(Goblin, At, Yaw);
				Add(GClub, At + FRotator(0.f, Yaw + R.FRandRange(40.f, 120.f), 0.f).Vector() * 90.f + FVector(0.f, 0.f, 4.f), R.FRandRange(0.f, 360.f), 1.f, false, 88.f);
				Add(Bones, At + FRotator(0.f, Yaw - 60.f, 0.f).Vector() * 80.f, R.FRandRange(0.f, 360.f), R.FRandRange(0.8f, 1.1f));
			};
			// along the passage, a little group every 13-22 m (none in the first 18 m, the rooms or the last stretch)
			for (float A = 1800.f + R.FRandRange(0.f, 600.f); A < Lp - 800.f; A += R.FRandRange(1300.f, 2200.f))
			{
				if (InRoom(A)) continue;
				const int32 Si = StationAt(A);
				const float Side = R.FRand() < 0.5f ? 1.f : -1.f;
				const float Wy = WallYaw(Si, Side);
				switch (R.RandRange(0, 7))
				{
				case 0: Add(Crate, Spot(Si, Side, 55.f, 0.f), Wy + R.FRandRange(-12.f, 12.f), 1.f, true); Add(CrateNoLid, Spot(Si, Side, 55.f, 120.f), Wy + R.FRandRange(-25.f, 25.f), 1.f, true); if (R.FRand() < 0.5f) Add(Crate, Spot(Si, Side, 60.f, -115.f), Wy + 30.f, 0.8f, true); break;
				case 1: Add(Barrel, Spot(Si, Side, 45.f, 0.f), R.FRandRange(0.f, 360.f), 1.f, true); Add(BarrelS, Spot(Si, Side, 45.f, 95.f), R.FRandRange(0.f, 360.f), 1.f, true); if (R.FRand() < 0.5f) Add(BarrelS, Spot(Si, Side, 60.f, -90.f) + FVector(0.f, 0.f, 25.f), Wy + 90.f, 1.f, false, 90.f); break;
				case 2: Add(Bones, Spot(Si, Side, 80.f, 0.f), R.FRandRange(0.f, 360.f), 1.2f); Add(Skull, Spot(Si, Side, 60.f, 70.f), Wy + R.FRandRange(-40.f, 40.f)); Add(Bones, Spot(Si, Side, 95.f, -80.f), R.FRandRange(0.f, 360.f)); break;
				case 3: Corpse(Spot(Si, Side, 90.f, 0.f), Wy + R.FRandRange(60.f, 120.f)); break;
				case 4: for (int32 k = 0; k < 3; ++k) Add(Rock, Spot(Si, Side, 50.f + 30.f * k, R.FRandRange(-160.f, 160.f)), R.FRandRange(0.f, 360.f), R.FRandRange(0.5f, 1.2f), true); break;
				case 5: Add(SackStack, Spot(Si, Side, 55.f, 0.f), Wy, 1.f, true); Add(Rope, Spot(Si, Side, 70.f, 100.f), R.FRandRange(0.f, 360.f)); Add(Pick, Spot(Si, Side, 40.f, -70.f) + FVector(0.f, 0.f, 70.f), Wy + 90.f, 1.f, false, 0.f, -20.f); break;
				case 6: Add(Cart, Spot(Si, Side, 75.f, 0.f), FMath::RadiansToDegrees(FMath::Atan2(C.St[Si].Dir.Y, C.St[Si].Dir.X)) + R.FRandRange(-10.f, 10.f), 1.f, true); Add(Pick, Spot(Si, Side, 40.f, 140.f) + FVector(0.f, 0.f, 4.f), R.FRandRange(0.f, 360.f), 1.f, false, 88.f); break;
				default: Add(Ribs, Spot(Si, Side, 95.f, 0.f), R.FRandRange(0.f, 360.f), 1.1f); Add(Skull, Spot(Si, Side, 70.f, -60.f), R.FRandRange(0.f, 360.f), 1.1f); Add(Rock, Spot(Si, Side, 40.f, 110.f), R.FRandRange(0.f, 360.f), 0.7f, true); break;
				}
			}
			// the side rooms: a goblin camp that went wrong, the troll's larder, a miners' dead end; each with a loot chest at its far wall
			for (int32 r = 0; r < GPlan.Rooms.Num(); ++r)
			{
				const FVector2f& Rm = GPlan.Rooms[r];
				const float Side = (r % 2 == 0) ? 1.f : -1.f;
				const int32 S0 = StationAt(Rm.X + 650.f), S1 = StationAt(0.5f * (Rm.X + Rm.Y)), S2 = StationAt(Rm.Y - 650.f);
				{
					const FVector At = Spot(S1, Side, 70.f, 0.f);
					C.Chests.Add(FTransform(FRotator(0.f, WallYaw(S1, Side) + 90.f, 0.f), At - FVector(0.f, 0.f, 2.f)));
				}
				switch (r % 3)
				{
				case 0:   // the goblins' camp: a dead fire, their stores, two of them dead
					Add(Fire, FVector(C.St[S1].P.X, C.St[S1].P.Y, C.St[S1].Floor - 2.f), R.FRandRange(0.f, 360.f), 1.f);
					Add(SackStack, Spot(S0, Side, 55.f, 0.f), WallYaw(S0, Side), 1.f, true); Add(Sacks, Spot(S0, -Side, 60.f, 0.f), WallYaw(S0, -Side), 1.f, true);
					Add(Crate, Spot(S2, -Side, 55.f, 0.f), WallYaw(S2, -Side), 1.f, true); Add(CrateOpen, Spot(S2, -Side, 55.f, 130.f), WallYaw(S2, -Side) + 15.f, 1.f, true);
					Corpse(Spot(S1, -Side, 250.f, -120.f), R.FRandRange(0.f, 360.f)); Corpse(Spot(S2, Side, 230.f, 60.f), R.FRandRange(0.f, 360.f));
					Add(Pail, Spot(S1, Side, 90.f, 160.f), 0.f, 1.f);
					break;
				case 1:   // the troll's larder: heaps of bones, rocks, broken barrels
					for (int32 k = 0; k < 5; ++k) Add(k % 2 ? Bones : Ribs, Spot(k < 3 ? S0 : S2, k % 2 ? Side : -Side, 90.f + 60.f * (k % 3), R.FRandRange(-150.f, 150.f)), R.FRandRange(0.f, 360.f), R.FRandRange(1.f, 1.4f));
					for (int32 k = 0; k < 3; ++k) Add(Skull, Spot(S1, -Side, 70.f + 50.f * k, R.FRandRange(-200.f, 200.f)), R.FRandRange(0.f, 360.f), 1.1f);
					Add(Barrel, Spot(S2, Side, 50.f, 0.f), 0.f, 1.f, true); Add(BarrelS, Spot(S2, Side, 70.f, 110.f) + FVector(0.f, 0.f, 25.f), WallYaw(S2, Side) + 90.f, 1.f, false, 90.f);
					for (int32 k = 0; k < 3; ++k) Add(Rock, Spot(S0, Side, 60.f + 40.f * k, R.FRandRange(-120.f, 120.f)), R.FRandRange(0.f, 360.f), R.FRandRange(0.7f, 1.5f), true);
					Corpse(Spot(S1, Side, 240.f, 180.f), R.FRandRange(0.f, 360.f));
					break;
				default:  // the miners' dead end: a cart, their tools, stores
					Add(Cart, Spot(S0, -Side, 80.f, 0.f), FMath::RadiansToDegrees(FMath::Atan2(C.St[S0].Dir.Y, C.St[S0].Dir.X)), 1.f, true);
					Add(Pick, Spot(S1, -Side, 45.f, 0.f) + FVector(0.f, 0.f, 70.f), WallYaw(S1, -Side) + 90.f, 1.f, false, 0.f, -20.f);
					Add(Pick, Spot(S2, Side, 120.f, 0.f) + FVector(0.f, 0.f, 4.f), R.FRandRange(0.f, 360.f), 1.f, false, 88.f);
					Add(Crate, Spot(S2, -Side, 55.f, 0.f), WallYaw(S2, -Side), 1.f, true); Add(CrateNoLid, Spot(S2, -Side, 55.f, 120.f), WallYaw(S2, -Side), 1.f, true);
					Add(Logs, Spot(S0, Side, 60.f, 0.f), WallYaw(S0, Side), 1.f, true); Add(Rope, Spot(S0, Side, 80.f, 140.f), 0.f);
					Add(Skull, Spot(S1, Side, 220.f, -150.f), R.FRandRange(0.f, 360.f)); Add(Bones, Spot(S1, Side, 250.f, -90.f), R.FRandRange(0.f, 360.f));
					break;
				}
			}
			// the chamber: his lair's floor strewn with bones round its walls (outside his fighting circle; nothing that blocks)
			for (int32 k = 0; k < 14; ++k)
			{
				const float Ang = 2.f * PI * (k + R.FRandRange(-0.3f, 0.3f)) / 14.f;
				const FVector2D Off(FMath::Cos(Ang), FMath::Sin(Ang));
				const float Rr = R.FRandRange(1180.f, 1330.f);
				const FVector2D Q = FVector2D(C.Arena) + Off * Rr;
				if (FVector2D::DotProduct(Off, C.ArenaD) < -0.7f) continue;   // (the doorway stays clear)
				Add(k % 3 == 0 ? Ribs : k % 3 == 1 ? Bones : Skull, FVector(Q.X, Q.Y, C.Arena.Z - 3.f), R.FRandRange(0.f, 360.f), R.FRandRange(1.1f, 1.6f));
			}
			// (2026-12-05 playtest #7: the mouth stood on the grass as a bare slab. Mossy boulders, half sunk, gather at its feet on both
			// sides, biggest against the frame, smaller ones out where the apron ends, so the opening grows out of a rocky bank. Their own
			// stream: the props above stay where they were. The middle 2 x HalfW stays clear for the troll-sized way in.)
			{
				FRandomStream RB(9700 + GPlan.Seed);
				const TCHAR* Boulder = TEXT("/Game/TownDecor/SM_BoulderMossy.SM_BoulderMossy");
				const JeebCaves::FStation& S0 = C.St[0];
				const FVector2D L0 = S0.Lat();
				for (int32 Sd = -1; Sd <= 1; Sd += 2)
					for (int32 n = 0; n < 4; ++n)
					{
						const float Lat = Sd * (S0.HalfW + (n == 3 ? 40.f : 170.f + 150.f * n) + RB.FRandRange(-40.f, 40.f));
						const float Out = n == 3 ? RB.FRandRange(380.f, 450.f) : 60.f + 160.f * n + RB.FRandRange(0.f, 90.f);
						const float Sc = n == 3 ? RB.FRandRange(0.55f, 0.8f) : RB.FRandRange(1.5f, 1.9f) - 0.35f * n;
						const FVector2D Q = C.Mouth + L0 * Lat - C.D * Out;
						Add(Boulder, FVector(Q.X, Q.Y, H(Q) - 35.f * Sc), RB.FRandRange(0.f, 360.f), Sc, true, RB.FRandRange(-8.f, 8.f), RB.FRandRange(-8.f, 8.f));
					}
			}
			return;
		}
		FRandomStream R(9100 + Index * 131);
		auto StationAt = [&](float A) { int32 Bi = 0; for (int32 i = 0; i < C.St.Num(); ++i) if (FMath::Abs(C.St[i].A - A) < FMath::Abs(C.St[Bi].A - A)) Bi = i; return Bi; };
		auto Cluster = [&](int32 Si, int32 K, float Size, bool bLight)
		{
			const JeebCaves::FStation& S = C.St[Si];
			const FVector W = JeebCaves::RingPoint(C, Si, K);
			const FVector Axis(S.P.X, S.P.Y, S.Floor + 0.35f * S.Height);
			FVector In = (Axis - W); In.Z = 0.f; In = In.GetSafeNormal();
			const FVector Base = W + In * 25.f;
			const int32 N = R.RandRange(5, 8);
			for (int32 n = 0; n < N; ++n)
			{
				JeebCaves::FCrystal Cr;
				const FVector Jit(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f), R.FRandRange(-0.4f, 0.6f));
				Cr.At = Base + Jit * 35.f * Size;
				Cr.Up = (In * R.FRandRange(0.3f, 0.9f) + FVector(0.f, 0.f, R.FRandRange(0.5f, 1.f)) + FVector(R.FRandRange(-0.3f, 0.3f), R.FRandRange(-0.3f, 0.3f), 0.f)).GetSafeNormal();
				Cr.Size = Size * R.FRandRange(0.45f, 1.f) * (n == 0 ? 1.35f : 1.f);
				C.Crystals.Add(Cr);
			}
			if (bLight) C.Lights.Add(Base + In * 90.f + FVector(0.f, 0.f, 70.f));
		};
		const int32 S1 = StationAt(4500.f), S2 = StationAt(4950.f), S3 = StationAt(5350.f), SP = StationAt(3300.f);
		Cluster(S1, JeebCaves::FloorN + 1, 1.3f, true);
		Cluster(S2, JeebCaves::RingN - 2, 1.f, false);
		Cluster(S3, JeebCaves::FloorN + 2, 1.1f, true);
		Cluster(S3, JeebCaves::RingN - 3, 0.8f, false);
		Cluster(SP, (C.Turn > 0 ? JeebCaves::FloorN + 1 : JeebCaves::RingN - 2), 0.6f, true);
		const JeebCaves::FStation& Sr = C.St[StationAt(4800.f)];
		const FVector2D Rp = Sr.P - Sr.Lat() * (0.42f * Sr.HalfW);
		C.RockAt = FVector(Rp.X, Rp.Y, Sr.Floor - 8.f);
	}
}

bool JeebCaves::On()
{
#if !UE_BUILD_SHIPPING
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NoCaves"));
	if (bOff) return false;
#endif
	return true;
}

void JeebCaves::Prepare(UWorld* World)
{
	if (GPrepared) return;
	GPrepared = true;
	if (!On() || !World || !World->GetMapName().Contains(TEXT("Field"))) { UE_LOG(LogTemp, Log, TEXT("JEEBCAVE none (switched off, or not the real map)")); return; }
	const double T0 = FPlatformTime::Seconds();
	struct FSpec { const TCHAR* Name; bool bSea; FBox2D Box; float MinZ, MaxZ, High; int32 Turn; FLinearColor Glow; int32 Ore; };
	const FSpec Specs[] = {
		{ TEXT("Storm Peak Cave"), false, FBox2D(FVector2D(84000.f, -27000.f), FVector2D(98000.f, 25000.f)), 5000.f, 9000.f, 0.5f, 1, FLinearColor(0.35f, 0.8f, 1.f), int32(EItemType::Emerald) },
		{ TEXT("West Range Cave"), false, FBox2D(FVector2D(62000.f, -27000.f), FVector2D(84000.f, -5000.f)), 1500.f, 9000.f, 0.f, -1, FLinearColor(0.62f, 0.38f, 1.f), int32(EItemType::GoldOre) },
		{ TEXT("Middle Range Cave"), false, FBox2D(FVector2D(62000.f, 5000.f), FVector2D(84000.f, 45000.f)), 1500.f, 9000.f, 0.f, 1, FLinearColor(1.f, 0.62f, 0.22f), int32(EItemType::SilverOre) },
		{ TEXT("East Mass Cave"), false, FBox2D(FVector2D(78000.f, 45000.f), FVector2D(100000.f, 80000.f)), 1500.f, 9000.f, 0.f, -1, FLinearColor(0.45f, 1.f, 0.55f), -1 },
	};
	for (const FSpec& Sp : Specs)
	{
		FCave C; C.Name = Sp.Name; C.Glow = Sp.Glow; C.Ore = Sp.Ore;
		if (FindMountain(C, Sp.Box, Sp.MinZ, Sp.MaxZ, Sp.Turn, Sp.High)) { C.Glow = Sp.Glow; C.Ore = Sp.Ore; GCaves.Add(C); }
	}
	struct FSeaSpec { const TCHAR* Name; float X0, X1; int32 Turn; FLinearColor Glow; int32 Ore; };
	const FSeaSpec Seas[] = {
		{ TEXT("Gull Cave"), 26000.f, 44000.f, -1, FLinearColor(0.2f, 1.f, 0.82f), int32(EItemType::GoldOre) },
		{ TEXT("Seal Cave"), 51000.f, 72000.f, 1, FLinearColor(0.5f, 0.7f, 1.f), -1 },
		{ TEXT("Kraken Cave"), 78000.f, 99000.f, -1, FLinearColor(1.f, 0.45f, 0.75f), -1 },
	};
	for (const FSeaSpec& Sp : Seas)
	{
		FCave C; C.Name = Sp.Name;
		if (FindSea(C, Sp.X0, Sp.X1, Sp.Turn)) { C.Glow = Sp.Glow; C.Ore = Sp.Ore; GCaves.Add(C); }
	}
	// (2026-12-05) the boss cave near Oak Hill, LAST: caves 0-6 keep their numbers (jeeb.Test.GoCave) and their places
	{
		FCave C; C.Name = TEXT("Trollmaw Cave"); C.Glow = FLinearColor(1.f, 0.5f, 0.2f);
		if (FindBoss(C)) GCaves.Add(C);
	}
	GHash = 0;
	for (int32 i = 0; i < GCaves.Num(); ++i)
	{
		FCave& C = GCaves[i];
		FindHoles(C);
		PlaceInside(C, i);
		C.Box = FBox2D(ForceInit);
		for (const FStation& S : C.St) { C.Box += S.P + S.Lat() * (S.HalfW + 200.f); C.Box += S.P - S.Lat() * (S.HalfW + 200.f); }
		C.Box += C.Mouth - C.D * (HoodEnd + 300.f);
		C.Box = C.Box.ExpandBy(HoodEnd + 1500.f);
		if (!C.bSea)
		{
			const FVector2D Mid = C.Mouth + C.D * 600.f;
			C.Fine = FBox2D(Mid - FVector2D(2400.f, 2400.f), Mid + FVector2D(2400.f, 2400.f));
			GFine.Add(C.Fine);
		}
		for (const FStation& S : C.St) { GHash = FCrc::MemCrc32(&S.P, sizeof(FVector2D), GHash); GHash = FCrc::MemCrc32(&S.Floor, sizeof(float), GHash); }
		const int32 NH = C.Holes.Num();
		GHash = FCrc::MemCrc32(&NH, sizeof(int32), GHash);
		const FStation& Last = C.St.Last();
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVE %d %s%s: mouth %.0f %.0f floor %.0f heading %.0f; chamber %.0f %.0f floor %.0f; %d stations, %.1f m of rock over the roof at least, %d ground cells cut; ore %d at %.0f %.0f %.0f; %d crystals, %d lights"),
			i, *C.Name, C.bSea ? TEXT(" (sea)") : TEXT(""), C.Mouth.X, C.Mouth.Y, C.Floor0, FMath::RadiansToDegrees(FMath::Atan2(C.D.Y, C.D.X)),
			C.St[C.St.Num() * 4 / 5].P.X, C.St[C.St.Num() * 4 / 5].P.Y, C.St[C.St.Num() * 4 / 5].Floor, C.St.Num(), C.MinCover / 100.f, NH, C.Ore, C.RockAt.X, C.RockAt.Y, C.RockAt.Z, C.Crystals.Num(), C.Lights.Num());
		// (for test pictures: an eye outside the mouth, one in the passage and one in the chamber, as -ShotEyes X_Y_A<absolute Z>_yaw_pitch_sun)
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(C.D.Y, C.D.X));
		const FVector2D Out1 = C.Mouth - C.D * 1400.f, Out2 = C.Mouth - C.D * 4000.f;
		const FStation& Sp = C.St[FMath::Min(14, C.St.Num() - 1)];
		const FStation& Sc = C.St[FMath::Min(30, C.St.Num() - 1)];
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVE eyes %d: near %.0f_%.0f_A%.0f_%.0f_-3_0 mid %.0f_%.0f_A%.0f_%.0f_-6_0 passage %.0f_%.0f_A%.0f_%.0f_0_0 chamber %.0f_%.0f_A%.0f_%.0f_-8_0 lookout %.0f_%.0f_A%.0f_%.0f_0_0"), i,
			Out1.X, Out1.Y, FMath::Max(H(Out1), C.Floor0) + 220.f, Yaw, Out2.X, Out2.Y, FMath::Max(H(Out2), C.Floor0) + 700.f, Yaw,
			Sp.P.X, Sp.P.Y, Sp.Floor + 190.f, FMath::RadiansToDegrees(FMath::Atan2(Sp.Dir.Y, Sp.Dir.X)),
			Sc.P.X - Sc.Dir.X * 500.f, Sc.P.Y - Sc.Dir.Y * 500.f, Sc.Floor + 260.f, FMath::RadiansToDegrees(FMath::Atan2(Sc.Dir.Y, Sc.Dir.X)),
			Sp.P.X, Sp.P.Y, Sp.Floor + 190.f, Yaw + 180.f);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE all: %d caves (%d in the sea) in %.0f ms; hash=%08x"), GCaves.Num(), GCaves.FilterByPredicate([](const FCave& C) { return C.bSea; }).Num(), (FPlatformTime::Seconds() - T0) * 1000.0, GHash);
}

namespace
{
	// (2026-12-05b) does this long Trollmaw pass? Clear of itself (6 m of rock between two stretches, or one well over the other), of the
	// other caves, of The Deeps (their field says at least 8-9 m of rock), of water and towns, and with 3.5-4 m of rock over every ring.
	bool LongOk(const JeebCaves::FCave& C, FString& Why)
	{
		const TArray<JeebCaves::FStation>& St = C.St;
		const int32 N = St.Num();
		for (int32 i = 0; i < N; i += 2)
			for (int32 j = i + 2; j < N; j += 2)
			{
				const JeebCaves::FStation& A = St[i]; const JeebCaves::FStation& B = St[j];
				if (B.A - A.A < 2.f * (A.HalfW + B.HalfW) + 1500.f) continue;
				if (FVector2D::DistSquared(A.P, B.P) > FMath::Square(A.HalfW + B.HalfW + 600.f)) continue;
				const bool bOver = B.Floor > A.Floor + A.Height + 600.f || A.Floor > B.Floor + B.Height + 600.f;
				if (!bOver) { Why = FString::Printf(TEXT("crosses itself at %.0f m and %.0f m"), A.A / 100.f, B.A / 100.f); return false; }
			}
		for (const JeebCaves::FCave& O : GCaves)
		{
			if (O.bBoss) continue;
			for (int32 i = 0; i < N; i += 3) for (const JeebCaves::FStation& Q : O.St)
				if (FVector2D::DistSquared(St[i].P, Q.P) < FMath::Square(St[i].HalfW + Q.HalfW + 3000.f)) { Why = FString::Printf(TEXT("near %s"), *O.Name); return false; }
		}
		for (int32 i = 0; i < N; ++i)
		{
			const JeebCaves::FStation& S = St[i];
			if ((i & 1) == 0 && (JeebWorld::WaterEdge(S.P.X, S.P.Y) < 2000.f || JeebFoes::InTown(S.P.X, S.P.Y, 3000.f))) { Why = FString::Printf(TEXT("water or a town at %.0f m"), S.A / 100.f); return false; }
			if (!JeebDeep::Ready()) continue;
			const FVector2D L = S.Lat() * S.HalfW;
			const FVector Pts[5] = { FVector(S.P.X, S.P.Y, S.Floor + 0.5f * S.Height), FVector(S.P.X + L.X, S.P.Y + L.Y, S.Floor + 0.4f * S.Height), FVector(S.P.X - L.X, S.P.Y - L.Y, S.Floor + 0.4f * S.Height),
				FVector(S.P.X, S.P.Y, S.Floor + S.Height), FVector(S.P.X, S.P.Y, S.Floor) };
			for (int32 k = 0; k < 5; ++k)
				if (JeebDeep::Field(Pts[k]) < (k == 0 ? 900.f : 800.f)) { Why = FString::Printf(TEXT("too near The Deeps at %.0f m"), S.A / 100.f); return false; }
		}
		const float Cv = Cover(C, 300.f);
		if (Cv < 0.f) { Why = TEXT("too little rock over it"); return false; }
		return true;
	}
	// (the seed and length the search found on 2026-12-05; tried first, alone, with the same tests. Only if the land changes so that it
	// fails does the whole search run again: it takes a few seconds on every machine at every start.)
	constexpr int32 GLongPinSeed = -1;
	constexpr float GLongPinLp = 42000.f;
}

void JeebCaves::PrepareBoss()
{
	int32 Bi = -1;
	for (int32 i = 0; i < GCaves.Num(); ++i) if (GCaves[i].bBoss) Bi = i;
	if (Bi < 0) return;
	const double T0 = FPlatformTime::Seconds();
	FCave& C = GCaves[Bi];
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("ShortTrollmaw"))) { UE_LOG(LogTemp, Log, TEXT("JEEBCAVE long Trollmaw: off (-ShortTrollmaw)")); return; }
#endif
	FString Why; int32 Tried = 0;
	bool bOk = false;
	TArray<TPair<int32, float>> Order;
	if (GLongPinSeed >= 0) Order.Add({ GLongPinSeed, GLongPinLp });
	for (const float Lp : { 42000.f, 34000.f, 26000.f }) for (int32 Sd = 0; Sd < 160; ++Sd) Order.Add({ Sd, Lp });
	TMap<FString, int32> Fails;
	for (const TPair<int32, float>& O : Order)
	{
		GPlan = MakePlan(O.Key, O.Value, C.Turn);
		FCave T = C;
		BuildStations(T);
		++Tried;
		if (LongOk(T, Why)) { C.St = T.St; C.Length = T.Length; bOk = true; break; }
		FString K = Why; const int32 At = K.Find(TEXT(" at ")); if (At > 0) K = K.Left(At); ++Fails.FindOrAdd(K);
	}
	if (!bOk)
	{
		GPlan = FBossPlan();
		FString F; for (const TPair<FString, int32>& P : Fails) F += FString::Printf(TEXT("%s %d; "), *P.Key, P.Value);
		UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE long Trollmaw: no plan passed in %d tries (%s): the short cave stays"), Tried, *F);
		return;
	}
	C.MinCover = Cover(C, 300.f);
	PlaceInside(C, Bi);
	C.Box = FBox2D(ForceInit);
	for (const FStation& S : C.St) { C.Box += S.P + S.Lat() * (S.HalfW + 200.f); C.Box += S.P - S.Lat() * (S.HalfW + 200.f); }
	C.Box += C.Mouth - C.D * (HoodEnd + 300.f);
	C.Box = C.Box.ExpandBy(HoodEnd + 1500.f);
	GHash = 0;
	for (const FCave& Cc : GCaves)
	{
		for (const FStation& S : Cc.St) { GHash = FCrc::MemCrc32(&S.P, sizeof(FVector2D), GHash); GHash = FCrc::MemCrc32(&S.Floor, sizeof(float), GHash); }
		const int32 NH = Cc.Holes.Num();
		GHash = FCrc::MemCrc32(&NH, sizeof(int32), GHash);
		const int32 ND = Cc.Dress.Num() * 1000 + Cc.Chests.Num();
		GHash = FCrc::MemCrc32(&ND, sizeof(int32), GHash);
	}
	float Lo = 1.0e9f, Hi = -1.0e9f, Deeps = 1.0e9f;
	for (const FStation& S : C.St) { Lo = FMath::Min(Lo, S.Floor); Hi = FMath::Max(Hi, S.Floor); if (JeebDeep::Ready()) Deeps = FMath::Min(Deeps, JeebDeep::Field(FVector(S.P.X, S.P.Y, S.Floor + 0.5f * S.Height))); }
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE long Trollmaw: seed %d, %.0f m long (chamber from %.0f m), %d turns, %d side rooms, floor %.1f..%.1f m, %d stations, %.1f m of rock over the roof at least, The Deeps' field %.0f at least; %d props, %d chests, %d torches; tried %d plans in %.0f ms; caves hash=%08x"),
		GPlan.Seed, C.Length / 100.f, GPlan.Lp / 100.f, GPlan.Turns.Num(), GPlan.Rooms.Num(), Lo / 100.f, Hi / 100.f, C.St.Num(), C.MinCover / 100.f, Deeps, C.Dress.Num(), C.Chests.Num(), C.Torches.Num(), Tried, (FPlatformTime::Seconds() - T0) * 1000.0, GHash);
	for (int32 r = 0; r < C.Rooms.Num(); ++r) UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Trollmaw room %d at %.0f %.0f %.0f"), r, C.Rooms[r].X, C.Rooms[r].Y, C.Rooms[r].Z);
	// (test pictures: -ShotEyes along the passage every 50 m, looking on in)
	FString Eyes;
	for (const FStation& S : C.St) if (FMath::Fmod(S.A, 5000.f) < Step && S.A > 100.f)
		Eyes += FString::Printf(TEXT(" %.0f_%.0f_A%.0f_%.0f_-4_0"), S.P.X - S.Dir.X * 300.f, S.P.Y - S.Dir.Y * 300.f, S.Floor + 200.f, FMath::RadiansToDegrees(FMath::Atan2(S.Dir.Y, S.Dir.X)));
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Trollmaw eyes:%s"), *Eyes);
	FString REyes;
	for (const FVector2f& Rm : GPlan.Rooms)
	{
		int32 Ri = 0; for (int32 i = 0; i < C.St.Num(); ++i) if (FMath::Abs(C.St[i].A - (Rm.X + 300.f)) < FMath::Abs(C.St[Ri].A - (Rm.X + 300.f))) Ri = i;
		const FStation& S = C.St[Ri];
		REyes += FString::Printf(TEXT(" %.0f_%.0f_A%.0f_%.0f_-12_0"), S.P.X, S.P.Y, S.Floor + 260.f, FMath::RadiansToDegrees(FMath::Atan2(S.Dir.Y, S.Dir.X)));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Trollmaw room eyes:%s"), *REyes);
}

const TArray<JeebCaves::FCave>& JeebCaves::All() { return GCaves; }
const JeebCaves::FCave* JeebCaves::Boss() { for (const FCave& C : GCaves) if (C.bBoss) return &C; return nullptr; }
bool JeebCaves::InBossCave(const FVector& P)
{
	const FCave* C = Boss();
	if (!C || !C->Box.IsInside(FVector2D(P.X, P.Y))) return false;
	const FVector2D P2(P.X, P.Y);
	int32 Bi = 0; float Bd = 1.0e18f;
	for (int32 i = 0; i < C->St.Num(); ++i) { const float D = FVector2D::DistSquared(P2, C->St[i].P); if (D < Bd) { Bd = D; Bi = i; } }
	const FStation& S = C->St[Bi];
	const float Lat = FMath::Abs(FVector2D::DotProduct(P2 - S.P, S.Lat())), Along = S.A + FVector2D::DotProduct(P2 - S.P, S.Dir);
	return Along > 300.f && Lat < S.HalfW + 200.f && P.Z > S.Floor - 300.f && P.Z < S.Floor + S.Height + 300.f;
}
uint32 JeebCaves::Hash() { return GHash; }
const TArray<FBox2D>& JeebCaves::FineBoxes()
{
	if (!GPrepared) UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE the ground's fine patches were asked for before the caves were placed: the mountain caves will have no 2 m ground"));
	return GFine;
}

bool JeebCaves::HoleCell(float X0, float Y0)
{
	for (const FCave& C : GCaves) if (C.Box.IsInside(FVector2D(X0 + 100.f, Y0 + 100.f)) && C.Holes.Contains(CellKey(X0, Y0))) return true;
	return false;
}


// (a sea cliff's wall: only the faces in the mouth's opening go, the wall over the roof stays; whole cells would leave a notch to the top)
bool JeebCaves::CutsAt(const FVector& P, bool bBossOnly)
{
	const FVector2D Q(P.X, P.Y);
	for (const FCave& C : GCaves)
	{
		if (!C.Box.IsInside(Q) || C.Holes.Num() == 0 || (bBossOnly && !C.bBoss)) continue;
		int32 Bi = 0; float Bd = 1.0e18f;
		for (int32 i = 0; i < C.St.Num() && C.St[i].A <= 1600.f; ++i) { const float Dd = FVector2D::DistSquared(Q, C.St[i].P); if (Dd < Bd) { Bd = Dd; Bi = i; } }
		const FStation& S = C.St[Bi];
		const float Along = S.A + FVector2D::DotProduct(Q - S.P, S.Dir), Lat = FVector2D::DotProduct(Q - S.P, S.Lat());
		if (Along < -60.f || Along > 1500.f || FMath::Abs(Lat) > S.HalfW + 60.f) continue;
		if (P.Z > S.Floor + S.Height + (bBossOnly ? 280.f : 60.f)) continue;   // (a steep face's triangles hang down into the opening from well over the roof; the frame covers the rim)
		return true;
	}
	return false;
}
bool JeebCaves::Covered(float X, float Y)
{
	if (JeebDeep::Covered(X, Y)) return true;   // (a mouth of the Deeps, 2026-11-28)
	const FVector2D P(X, Y);
	for (const FCave& C : GCaves)
	{
		if (!C.Box.IsInside(P)) continue;
		const FVector2D Q = P - C.Mouth;
		const float Along = FVector2D::DotProduct(Q, C.D), Lat = FVector2D::DotProduct(Q, FVector2D(-C.D.Y, C.D.X));
		if (Along > -(HoodEnd + 150.f) && Along < 1600.f && FMath::Abs(Lat) < C.St[0].HalfW + HoodEnd + 150.f) return true;
		// (the boss cave: a clear apron before the mouth, widening to 20 m out, so the forest does not hide it)
		if (C.bBoss && Along > -2000.f && Along <= 0.f && FMath::Abs(Lat) < 500.f + 0.3f * -Along) return true;
	}
	return false;
}

float JeebCaves::InsideAt(const FVector& P)
{
	float Best = JeebDeep::InsideAt(P);   // (the Deeps, 2026-11-28)
	const FVector2D P2(P.X, P.Y);
	for (const FCave& C : GCaves)
	{
		if (!C.Box.IsInside(P2)) continue;
		int32 Bi = 0; float Bd = 1.0e18f;
		for (int32 i = 0; i < C.St.Num(); ++i) { const float D = FVector2D::DistSquared(P2, C.St[i].P); if (D < Bd) { Bd = D; Bi = i; } }
		const FStation& S = C.St[Bi];
		const float Lat = FMath::Abs(FVector2D::DotProduct(P2 - S.P, S.Lat())), Along = S.A + FVector2D::DotProduct(P2 - S.P, S.Dir);
		if (Lat > S.HalfW + 150.f || P.Z < S.Floor - 250.f || P.Z > S.Floor + S.Height + 250.f) continue;
		Best = FMath::Max(Best, Sm(150.f, 1000.f, Along));
	}
	return Best;
}

bool JeebCaves::OldUnderRock()
{
#if !UE_BUILD_SHIPPING
	static IConsoleVariable* V = IConsoleManager::Get().RegisterConsoleVariable(TEXT("jeeb.Test.OldUnderRock"), 0, TEXT("Test builds: 1 the old under-rock test (InsideAt only; snow flakes drawn under the ground), for before-and-after pictures (2026-12-11)."));
	return V && V->GetInt() != 0;
#else
	return false;
#endif
}

float JeebCaves::Underground(const FVector& P)
{
	if (OldUnderRock()) return InsideAt(P);
	const float Depth = JeebTerrain::HeightAt(P.X, P.Y) - P.Z;
	return FMath::Max(InsideAt(P), Sm(120.f, 400.f, Depth));
}

FVector JeebCaves::RingPoint(const FCave& C, int32 Si, int32 K)
{
	const FStation& S = C.St[Si];
	const FVector2D L = S.Lat();
	float X, Z;
	const bool bFloor = K < FloorN;
	if (bFloor) { X = FMath::Lerp(-0.92f, 0.92f, float(K) / (FloorN - 1)) * S.HalfW; Z = 0.f; }
	else
	{
		const float Psi = float(K - FloorN + 1) / float(RingN - FloorN + 1) * PI;
		X = S.HalfW * FMath::Cos(Psi) * (1.f + 0.10f * FMath::Sin(Psi));
		// (the roof's line lopsided, and differently at every station: never a mason's arch)
		Z = S.Height * FMath::Pow(FMath::Sin(Psi), 0.8f) * (1.f + 0.10f * FMath::Sin(2.f * Psi + S.A / 900.f + C.Turn));
	}
	FVector Q(S.P.X + L.X * X, S.P.Y + L.Y * X, S.Floor + Z);
	const float Fade = FMath::Lerp(0.5f, 1.f, Sm(0.f, 250.f, S.A)) * FMath::Clamp(S.HalfW / 150.f, 0.f, 1.f);
	if (!bFloor)
	{
		const float Nx = X / FMath::Max(S.HalfW, 1.f), Nz = (Z - 0.4f * S.Height) / FMath::Max(S.Height, 1.f);
		const FVector Out = FVector(L.X * Nx, L.Y * Nx, Nz).GetSafeNormal();
		const float Rough = 32.f * FMath::PerlinNoise3D(Q / 280.f + FVector(3.1f, -7.7f, 1.9f)) + 14.f * FMath::PerlinNoise3D(Q / 95.f + FVector(-2.3f, 5.5f, 8.8f)) + 6.f * FMath::PerlinNoise3D(Q / 41.f + FVector(9.4f, 1.2f, -3.6f));
		Q += Out * Rough * Fade;
	}
	else Q.Z += 3.f * FMath::PerlinNoise3D(Q / 130.f + FVector(1.7f, 4.4f, -2.2f));
	return Q;
}

void JeebCaves::BuildShells(AActor* Owner, UMaterialInterface* Mat, bool bServer)
{
	uint32 MeshHash = 0;
	int32 AllTris = 0;
	for (const FCave& C : GCaves)
	{
		const int32 NS = C.St.Num();
		constexpr int32 NH = 8;   // frame rows out from the rim
		// rows: the frame from its sunk edge (row 0) in to the rim, then every station; then the end cap's middle
		TArray<FVector> V; TArray<FVector2D> UV, UV1, UV2; TArray<FLinearColor> Col; TArray<int32> Tri;
		const int32 Rows = NH + NS;
		V.SetNum(Rows * RingN); UV2.SetNumZeroed(Rows * RingN); Col.SetNum(Rows * RingN);
		const FStation& S0 = C.St[0];
		const FVector2D L0 = S0.Lat();
		const float Cz = S0.Floor + 0.42f * S0.Height;
		const float Lt = C.bSea ? 160.f : 45.f, Lv = C.bSea ? 50.f : 30.f;
		for (int32 k = 0; k < RingN; ++k)
		{
			const FVector R = RingPoint(C, 0, k);
			const FVector2D Rxy(R.X, R.Y);
			const float Xk = FVector2D::DotProduct(Rxy - S0.P, L0);
			const float Phi = FMath::Atan2(Xk, -(R.Z - Cz));
			const float W = Sm(FMath::DegreesToRadians(55.f), FMath::DegreesToRadians(85.f), FMath::Abs(Phi));
			const FVector2D E(FMath::Sin(Phi), -FMath::Cos(Phi));   // (out from the mouth's middle, in its plane: lateral, up)
			const float Thick = Lt + Lv * FMath::PerlinNoise1D(Phi * 1.3f + C.Mouth.X / 3000.f);
			// where the line along the heading at height Z through this plane point meets the ground (cm along; negative: in front)
			auto Cross = [&](const FVector2D& Pp, float Z) -> float
			{
				if (H(Pp - C.D * 1500.f) >= Z) return -1500.f;
				float Prev = -1500.f;
				for (float S = -1450.f; S <= 3000.f; S += 50.f)
				{
					if (H(Pp + C.D * S) >= Z)
					{
						float Lo = Prev, Hi = S;
						for (int32 b = 0; b < 6; ++b) { const float Mm = 0.5f * (Lo + Hi); if (H(Pp + C.D * Mm) >= Z) Hi = Mm; else Lo = Mm; }
						return 0.5f * (Lo + Hi);
					}
					Prev = S;
				}
				return 3000.f;
			};
			const float S0c = Cross(Rxy, R.Z);
			const float Lf0 = R.Z - H(Rxy);
			for (int32 j = 1; j <= NH; ++j)
			{
				const float T = HoodEnd * float(j) / NH;
				// the upper rim: out from the middle in the mouth's plane, then along the heading onto the slope or the wall's face
				const FVector2D Pp = Rxy + L0 * (E.X * T);
				const float Pz = R.Z + E.Y * T;
				const float Lu = T <= HoodCover ? FMath::Lerp(S0c, Thick, Sm(0.f, 150.f, T)) : FMath::Lerp(Thick, -120.f, Sm(HoodCover, HoodEnd, T));
				const float Sc = Cross(Pp, Pz);
				const FVector Su(Pp.X + C.D.X * (Sc - Lu), Pp.Y + C.D.Y * (Sc - Lu), Pz);
				// the floor's rim: forward over the ground in front, just over it, then down into it
				const FVector2D Dir2 = -C.D + L0 * (FMath::Sign(Xk) * 0.15f * FMath::Abs(Xk) / FMath::Max(S0.HalfW, 1.f));
				const FVector2D Fxy = Rxy + Dir2 * T;
				// (2026-12-05 playtest #7: the floor's apron ran 5 m out as a long pale triangle ending hard on the grass. It now spreads less to the
				// sides and sinks from 3 m out (it must still cover the cut ground cells, up to about 2.8 m out), and takes the ground's own colour
				// from 0.6 m out, so it reads as trodden ground running into the mouth, not a slab)
				const float Lf = T <= 100.f ? FMath::Lerp(Lf0, 4.f, Sm(0.f, 100.f, T)) : (T <= 300.f ? 4.f : FMath::Lerp(4.f, -70.f, Sm(300.f, 430.f, T)));
				const FVector Sf(Fxy.X, Fxy.Y, H(Fxy) + Lf);
				FVector Q = FMath::Lerp(Sf, Su, W);
				// (a little lumpiness on the frame's face, none at its rim)
				Q += FVector(0.f, 0.f, 18.f * FMath::PerlinNoise3D(Q / 170.f + FVector(4.2f, -1.1f, 2.6f)) * Sm(0.f, 200.f, T) * W);
				const int32 Row = NH - j;
				V[Row * RingN + k] = Q;
				// (2026-11-26: the frame's outer part takes the slope's own grass and stone, so it reads as the hill folding in, not a stone dome)
				// (2026-12-06 playtest #7, second pass: the apron and the frame's low flanks still read as a pale slab and ramp: they took the
				// ground's colour late, and JeebGround there is the mouth's cleared, worn apron (pale earth). The low rows (floor and flanks,
				// W under about 0.6) now go to lightly trodden grass within 1-1.5 m of the rim, so the threshold reads as the meadow running
				// up to the rock; the upper frame still takes the slope's own grass and stone, as before.)
				const float Gb = C.bSea ? 0.f : Sm(FMath::Lerp(15.f, 150.f, W), FMath::Lerp(140.f, HoodEnd * 0.8f, W), T);
				const FLinearColor Trod(0.32f * (1.f - Sm(120.f, HoodEnd, T)) + 0.1f * FMath::PerlinNoise2D(FVector2D(Q.X, Q.Y) / 230.f), 0.f, 0.f, 0.f);
				const FLinearColor Gc = W < 0.35f ? Trod : FMath::Lerp(Trod, JeebGround::At(Q.X, Q.Y, Q.Z, JeebGround::Upness(Q.X, Q.Y)).Color(), Sm(0.35f, 0.75f, W));
				Col[Row * RingN + k] = Gb > 0.f ? FMath::Lerp(FLinearColor(0.f, 1.f, 0.f, 0.f), Gc, Gb) : FLinearColor(0.f, 1.f, 0.f, 0.f);
			}
		}
		for (int32 s = 0; s < NS; ++s)
			for (int32 k = 0; k < RingN; ++k)
			{
				const int32 I = (NH + s) * RingN + k;
				V[I] = RingPoint(C, s, k);
				UV2[I] = FVector2D(Sm(0.f, 700.f, C.St[s].A), 0.f);
				Col[I] = k < FloorN ? FLinearColor(0.55f, 0.75f, 0.f, 0.f) : FLinearColor(0.f, 1.f, 0.f, 0.f);
			}
		const int32 CapI = V.Num();
		{
			const FStation& E = C.St.Last();
			V.Add(FVector(E.P.X + E.Dir.X * 40.f, E.P.Y + E.Dir.Y * 40.f, E.Floor + 0.3f * E.Height));
			UV2.Add(FVector2D(1.f, 0.f)); Col.Add(FLinearColor(0.f, 1.f, 0.f, 0.f));
		}
		for (int32 r = 0; r + 1 < Rows; ++r)
			for (int32 k = 0; k < RingN; ++k)
			{
				const int32 K1 = (k + 1) % RingN;
				const int32 A = r * RingN + k, B = r * RingN + K1, Cc = (r + 1) * RingN + K1, D = (r + 1) * RingN + k;
				Tri.Append({ A, B, Cc, A, Cc, D });
			}
		// one winding for the whole sheet (it is one surface, the passage's inside running on into the frame's outside): a triangle's cross
		// product points into the rock, as the ground's; checked on the roof of the passage's fifth ring
		{
			const int32 r = NH + 4, k = RingN / 2 + 2;
			const int32 A = r * RingN + k, B = r * RingN + k + 1, Cc = (r + 1) * RingN + k + 1;
			const FVector Cr = FVector::CrossProduct(V[B] - V[A], V[Cc] - V[A]);
			if (Cr.Z < 0.f) for (int32 t = 0; t + 2 < Tri.Num(); t += 3) Swap(Tri[t + 1], Tri[t + 2]);
		}
		{
			const int32 Last = (Rows - 1) * RingN;
			const FVector Fw(C.St.Last().Dir.X, C.St.Last().Dir.Y, 0.f);
			for (int32 k = 0; k < RingN; ++k)
			{
				int32 A = Last + k, B = Last + (k + 1) % RingN;
				if (FVector::DotProduct(FVector::CrossProduct(V[B] - V[A], V[CapI] - V[A]), Fw) < 0.f) Swap(A, B);
				Tri.Append({ A, B, CapI });
			}
		}
		TArray<FVector> N; N.SetNumZeroed(V.Num());
		for (int32 t = 0; t + 2 < Tri.Num(); t += 3)
		{
			const FVector Cr = FVector::CrossProduct(V[Tri[t + 1]] - V[Tri[t]], V[Tri[t + 2]] - V[Tri[t]]);
			for (int32 q = 0; q < 3; ++q) N[Tri[t + q]] -= Cr;
		}
		for (FVector& Nv : N) Nv = Nv.IsNearlyZero() ? FVector::UpVector : Nv.GetSafeNormal();
		// (2026-12-06 playtest #7: moss on the frame. Where the frame's rock faces up (its top and the shoulders over the opening), the
		// rock share drops in ragged patches from two noises at unrelated sizes, so M_Ground's grass shows through as moss and turf on
		// the ledges; steep and overhanging rock stays bare. Looks only: colours are not built on the server.)
		if (!C.bSea && !bServer)
			for (int32 i = 0; i < NH * RingN; ++i)
			{
				const float Up = Sm(0.25f, 0.75f, N[i].Z);
				if (Up <= 0.f) continue;
				const float Pn = 0.6f * FMath::PerlinNoise3D(V[i] / 260.f + FVector(1.7f, 3.1f, -0.4f)) + 0.4f * FMath::PerlinNoise3D(V[i] / 97.f + FVector(-2.2f, 0.9f, 5.3f));
				const float Moss = Up * Sm(-0.15f, 0.25f, Pn);
				Col[i].G *= 1.f - 0.55f * Moss;
			}
		UV.SetNum(V.Num()); UV1.SetNum(V.Num());
		for (int32 i = 0; i < V.Num(); ++i)
		{
			UV[i] = FVector2D(V[i].X / 1000.f, V[i].Y / 1000.f);
			// (snow on the frame's tops as on the ground round it; none inside)
			UV1[i] = (i < NH * RingN && !bServer) ? FVector2D(JeebOpen::SnowRaw(V[i].X, V[i].Y, V[i].Z, N[i].Z) + 1.f, 0.f) : FVector2D::ZeroVector;
		}
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(Owner);
		PM->SetupAttachment(Owner->GetRootComponent());
		PM->bUseAsyncCooking = true;
		PM->RegisterComponent();
		PM->CreateMeshSection_LinearColor(0, V, Tri, N, UV, UV1, UV2, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), true);
		PM->SetCollisionProfileName(TEXT("BlockAll"));
		PM->ComponentTags.Add(FName(TEXT("JeebCave")));
		PM->bCastShadowAsTwoSided = true;   // (the rock keeps the sun out from either side)
		PM->SetLightingChannels(true, true, false);   // (channel 1: the cave lights reach only the shells, crystals, ore rocks and people, ACaves::Tick)
		if (!bServer) { if (Mat) PM->SetMaterial(0, Mat); }
		else PM->SetVisibility(false);
		MeshHash = FCrc::MemCrc32(V.GetData(), V.Num() * sizeof(FVector), MeshHash);
		AllTris += Tri.Num() / 3;
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE shells: %d meshes, %d triangles; hash=%08x"), GCaves.Num(), AllTris, MeshHash);
}

float JeebCaves::SkyKeep() { return FMath::Clamp(CVarCaveSky.GetValueOnGameThread(), 0.f, 1.f); }
float JeebCaves::ExposureLift() { return CVarCaveExposure.GetValueOnGameThread(); }

// (2026-12-06, owner: "make the lights flicker as if it was firelight from the torch") one shared curve, no per-light Tick: the caves' and the Deeps' existing Tick steps it at 24 Hz
// and sets each lit light from it. Slow sways, quicker flutters and a random gust at 9 Hz, each light on its own phase. The time is the server's clock, so it matches on every machine.
float JeebCaves::FireFlicker(double Seconds, float Phase)
{
	const double Tq = FMath::FloorToDouble(Seconds * 24.0) / 24.0;
	auto H = [](int32 N) { uint32 X = uint32(N) * 747796405u + 2891336453u; X = ((X >> ((X >> 28u) + 4u)) ^ X) * 277803737u; return float((X >> 22u) ^ X) / 4294967295.f; };
	const double G = Tq * 9.0 + Phase * 3.1;
	const int32 G0 = int32(FMath::FloorToDouble(G));
	const float F = float(G - G0), S = F * F * (3.f - 2.f * F);
	const float Gust = FMath::Lerp(H(G0), H(G0 + 1), S) - 0.5f;   // -0.5 to 0.5
	const float T = float(Tq);
	const float Sway = 0.5f * FMath::Sin(T * 5.3f + Phase) + 0.3f * FMath::Sin(T * 11.7f + Phase * 2.3f) + 0.2f * FMath::Sin(T * 19.1f + Phase * 0.7f);
	return 1.f + FMath::Clamp(JeebTune::V().CaveFlicker, 0.f, 3.f) * (0.12f * Sway + 0.3f * Gust);
}

// ------------------------------------------------------------------------------------------------ the crystals and their lights
float ACaves::CameraInside = 0.f;
bool ACaves::bDeepInside = false;

namespace
{
	// (2026-12-11, agent caves: the carried light's shadows for under 0.5 ms) a profile (ProfileGPU, Docs/Polish/Caves.md section 9) showed the
	// shadowed carried torch's 2.9 of 3.0 ms GPU in "Nanite Cubemap": the engine runs Nanite's whole culling and drawing six times, once per
	// cube face, for every shadowed point light, whatever is near (the rock itself, not Nanite, took 0.1 ms). There is no switch per light, so
	// while this machine's own carried light casts shadows (deep in a cave, where the sun's shadows go unseen) Nanite meshes are left out of
	// the non-virtual shadow maps (r.Shadow.Nanite 0), and put back as soon as it stops. Nothing Nanite inside the caves casts shadows.
	TAutoConsoleVariable<int32> CVarCaveNaniteOff(TEXT("jeeb.Cave.NaniteShadowsOff"), 1, TEXT("Caves: 1 leaves Nanite meshes out of the shadow maps while your carried light casts shadows deep in a cave (saves about 3 ms; the sun's shadows are unseen there); 0 keeps them."));
	int32 GNaniteShadowsKept = -1;   // (r.Shadow.Nanite's value before it was turned off, -1 while not)
	void SetNaniteShadowsOff(bool bOff)
	{
		static IConsoleVariable* NV = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Nanite"));
		if (!NV) return;
		if (bOff && GNaniteShadowsKept < 0) { GNaniteShadowsKept = NV->GetInt(); NV->Set(0, ECVF_SetByCode); UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Nanite shadows off (carried light)")); }
		else if (!bOff && GNaniteShadowsKept >= 0) { NV->Set(GNaniteShadowsKept, ECVF_SetByCode); GNaniteShadowsKept = -1; UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Nanite shadows back")); }
	}
}

void ACaves::EndPlay(const EEndPlayReason::Type Why)
{
	SetNaniteShadowsOff(false);
	bDeepInside = false;
	Super::EndPlay(Why);
}

ACaves::ACaves()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ACaves::BeginPlay()
{
	Super::BeginPlay();
	CameraInside = 0.f;
	BuildBossDress(IsNetMode(NM_DedicatedServer));   // (the long Trollmaw's props and chests: on the server too, for their collision and the loot boxes)
	if (IsNetMode(NM_DedicatedServer)) { SetActorTickEnabled(false); return; }
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_CaveCrystal.M_CaveCrystal"));
	if (!Base) { UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE M_CaveCrystal is missing: run Tools/BuildWorldMaterial.ps1; the crystals use M_Color")); Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color")); }
	const TArray<JeebCaves::FCave>& All = JeebCaves::All();
	for (int32 c = 0; c < All.Num(); ++c)
	{
		const JeebCaves::FCave& C = All[c];
		// six-sided prisms with a pointed tip, each its own flat faces (a cut gem, not a rounded one)
		TArray<FVector> V, N; TArray<int32> T; TArray<FLinearColor> Col;
		FRandomStream R(500 + c * 17);
		for (const JeebCaves::FCrystal& Cr : C.Crystals)
		{
			const FVector Up = Cr.Up, Ax = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Ay = FVector::CrossProduct(Up, Ax);
			const float Rad = 14.f * Cr.Size * R.FRandRange(0.8f, 1.2f), Ln = 70.f * Cr.Size * R.FRandRange(0.8f, 1.3f), Tip = Ln * R.FRandRange(0.28f, 0.4f);
			const FVector Foot = Cr.At - Up * 12.f * Cr.Size, Top = Foot + Up * Ln, Point = Top + Up * Tip;
			const float Bright = R.FRandRange(0.65f, 1.f);
			auto Face = [&](const FVector& A, const FVector& B, const FVector& Cc)
			{
				const FVector Nn = -FVector::CrossProduct(B - A, Cc - A).GetSafeNormal();
				const int32 I = V.Num();
				V.Append({ A, B, Cc }); N.Append({ Nn, Nn, Nn }); Col.Append({ FLinearColor(Bright, 0.f, 0.f, 1.f), FLinearColor(Bright, 0.f, 0.f, 1.f), FLinearColor(Bright, 0.f, 0.f, 1.f) });
				T.Append({ I, I + 1, I + 2 });
			};
			const float Tw = R.FRandRange(0.f, PI);
			for (int32 k = 0; k < 6; ++k)
			{
				const float A0 = Tw + 2.f * PI * k / 6.f, A1 = Tw + 2.f * PI * (k + 1) / 6.f;
				const FVector O0 = (Ax * FMath::Cos(A0) + Ay * FMath::Sin(A0)) * Rad, O1 = (Ax * FMath::Cos(A1) + Ay * FMath::Sin(A1)) * Rad;
				// (wound so the cross product points inward: Unreal's front face, as the ground's)
				Face(Foot + O0, Top + O0, Top + O1); Face(Foot + O0, Top + O1, Foot + O1);
				Face(Top + O0, Point, Top + O1);
			}
		}
		// (each face: its cross product must point into the crystal; fix any the other way, judged from the crystal's own axis)
		UProceduralMeshComponent* G = NewObject<UProceduralMeshComponent>(this);
		G->SetupAttachment(RootComponent);
		G->RegisterComponent();
		G->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->SetCastShadow(false);
		G->SetLightingChannels(true, true, false);
		G->SetCachedMaxDrawDistance(12000.f);
		G->LDMaxDrawDistance = 12000.f;
		if (Base)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			M->SetVectorParameterValue(TEXT("Tint"), JeebCaves::CrystalTint(C.Glow));
			M->SetVectorParameterValue(TEXT("Color"), JeebCaves::CrystalTint(C.Glow));
			M->SetScalarParameterValue(TEXT("Glow"), CVarCaveGlow.GetValueOnGameThread());
			G->SetMaterial(0, M);
			GemMats.Add(M);
		}
		Gems.Add(G);
		for (const FVector& At : C.Lights)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetupAttachment(RootComponent);
			L->SetWorldLocation(At);
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(CVarCaveLight.GetValueOnGameThread());
			L->SetAttenuationRadius(CVarCaveReach.GetValueOnGameThread());
			L->SetLightColor(FLinearColor::LerpUsingHSV(C.Glow, FLinearColor(1.f, 0.9f, 0.75f), 0.35f));
			L->SetCastShadows(false);   // (Tick: jeeb.Cave.Shadows; with jeeb.Cave.Channel the light cannot reach the hillside through the rock anyway)
		L->SetLightingChannels(false, true, false);
			L->SetSourceRadius(20.f);
			L->SetVisibility(false);
			L->RegisterComponent();
			Lamps.Add(L); LampCave.Add(c); LampBase.Add(1.f); LampScale.Add(C.bBoss ? 1.5f : 1.f); LampAt.Add(At);
			// (2026-12-05 playtest #4: next to the torches the walls blew out white and flat orange: a warmer-white flame colour, a softer,
			// larger source and less light (Tick), reach 16.5 m instead of 18.7)
			if (C.bBoss) { L->SetLightColor(FLinearColor(1.f, 0.7f, 0.45f)); L->SetSourceRadius(45.f); L->SetSoftSourceRadius(30.f); }
		}
		// (the long Trollmaw's cool fills: scale 0.9 marks them in Tick, about a third of a crystal light's strength)
		for (const FVector& At : C.Fills)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetupAttachment(RootComponent);
			L->SetWorldLocation(At);
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(CVarCaveLight.GetValueOnGameThread() * 0.35f);
			L->SetAttenuationRadius(CVarCaveReach.GetValueOnGameThread() * 0.9f);
			L->SetLightColor(FLinearColor(0.62f, 0.74f, 1.f));
			L->SetCastShadows(false);
			L->SetLightingChannels(false, true, false);
			L->SetSourceRadius(80.f);
			L->SetVisibility(false);
			L->RegisterComponent();
			Lamps.Add(L); LampCave.Add(c); LampBase.Add(1.f); LampScale.Add(0.9f); LampAt.Add(At);
		}
		if (C.Torches.Num() > 0)
		{
			static const TCHAR* Paths[2] = { TEXT("/Game/TownDecor/SM_TorchWall.SM_TorchWall"), TEXT("/Game/TownDecor/SM_TorchWallFlame.SM_TorchWallFlame") };
			for (const TCHAR* Pth : Paths)
			{
				UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, Pth);
				if (!SM) { UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE %s is missing: no wall torches in %s"), Pth, *C.Name); continue; }
				UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
				I->SetupAttachment(RootComponent);
				I->SetStaticMesh(SM);
				I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				I->SetCastShadow(false);
				I->SetLightingChannels(true, true, false);
				I->RegisterComponent();
				for (const FTransform& Xf : C.Torches) I->AddInstance(Xf, true);
				TorchSets.Add(I);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE crystals and lights: %d caves, %d lights"), All.Num(), Lamps.Num());
}

void ACaves::Tick(float Dt)
{
	Super::Tick(Dt);
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (this machine's own view: looks only)
	if (!Pc || !Pc->PlayerCameraManager) return;
#if !UE_BUILD_SHIPPING
	// (jeeb.Test.GoCave N, single player: put me 8 m outside cave N's mouth (1 to 7), facing in; JEEBCAVE lists them)
	static IConsoleVariable* GoCave = IConsoleManager::Get().RegisterConsoleVariable(TEXT("jeeb.Test.GoCave"), 0, TEXT("Test builds, single player: N puts you 8 m outside cave N's mouth, facing in (1 Storm Peak, 2 West Range, 3 Middle Range, 4 East Mass, 5 Gull, 6 Seal, 7 Kraken, 8 Trollmaw by Oak Hill; the log's JEEBCAVE lines)."));
	if (GoCave && GoCave->GetInt() > 0)
	{
		const int32 N = GoCave->GetInt() - 1;
		GoCave->Set(0, ECVF_SetByConsole);
		APawn* Me = Pc->GetPawn();
		if (Me && Me->HasAuthority() && JeebCaves::All().IsValidIndex(N))
		{
			const JeebCaves::FCave& C = JeebCaves::All()[N];
			const FVector2D P = C.Mouth - C.D * 800.f;
			Me->SetActorLocation(FVector(P.X, P.Y, FMath::Max(JeebTerrain::HeightAt(P.X, P.Y), JeebWorld::SeaLevel) + 120.f), false, nullptr, ETeleportType::TeleportPhysics);
			const FRotator Face(0.f, FMath::RadiansToDegrees(FMath::Atan2(C.D.Y, C.D.X)), 0.f);
			Me->SetActorRotation(Face);
			const_cast<APlayerController*>(Pc)->SetControlRotation(FRotator(-8.f, Face.Yaw, 0.f));
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVE test: put outside %s"), *C.Name);
		}
	}
#endif
	const FVector Cam = Pc->PlayerCameraManager->GetCameraLocation();
	const float In = JeebCaves::Underground(Cam);   // (2026-12-11: the one under-rock test, Caves.h)
	CameraInside = FMath::FInterpConstantTo(CameraInside, In, Dt, 1.5f);
	// (2026-12-11) deep inside: under rock and 10 m or more in from a mouth, so the open land (and the sun's shadows there) is out of sight
	// or a small bright patch far off; only then do carried lights cast shadows (KnightCharacterLight.cpp) and Nanite leave the shadow maps
	bDeepInside = CameraInside > 0.3f && JeebCaves::InsideAt(Cam) > 0.9f;
	{
		bool bOwnShadowed = false;
		if (APawn* Me = Pc->GetPawn())
		{
			TInlineComponentArray<UPointLightComponent*> Ls(Me);
			for (const UPointLightComponent* L : Ls) bOwnShadowed |= L && L->CastShadows && L->IsVisible();
		}
		SetNaniteShadowsOff(bOwnShadowed && bDeepInside && CVarCaveNaniteOff.GetValueOnGameThread() != 0);
	}
#if !UE_BUILD_SHIPPING
	JeebCaveCheck::Tick(GetWorld());   // (-CaveCheck: the caves' holes, light leaks and under-rock check, CaveCheck.cpp)
#endif
	const TArray<JeebCaves::FCave>& All = JeebCaves::All();
	const float Near = CVarCaveNear.GetValueOnGameThread();
	Pulse += Dt;
	const double FireT = GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	TArray<bool> On; On.Init(false, All.Num());
	for (int32 c = 0; c < All.Num(); ++c)
	{
		const FVector2D C2(Cam.X, Cam.Y);
		// (2026-11-26: each shadowed light draws the scene six times, +2 to 3 ms near a mouth at 90 m: on only at the mouth or inside)
		On[c] = FVector2D::Distance(C2, All[c].Mouth) < Near || (In > 0.01f && All[c].Box.IsInside(C2));
	}
	const float Lm = CVarCaveLight.GetValueOnGameThread(), Reach = CVarCaveReach.GetValueOnGameThread();
	// (2026-12-11, -CaveCheck: shadowless, the long Trollmaw's torches (16.5 m) lit the next stretch through its 6 m of rock and the walls
	// round its bends. The lit lights nearest the camera cast shadows (jeeb.Cave.Shadows 3), picked twice a second; one keeps its shadow
	// until two others are nearer, so a light seldom changes, and a change turns it off for one frame, as below.)
	auto LampOn = [&](int32 i) { return On[LampCave[i]] && (!All[LampCave[i]].bBoss || All[LampCave[i]].St.Num() < 60 || FVector::DistSquared(Cam, LampAt[i]) < FMath::Square(4000.f)); };
	LampShadow.SetNumZeroed(Lamps.Num());
	ShadowPick -= Dt;
	if (ShadowPick <= 0.f)
	{
		ShadowPick = 0.5f;
		const int32 NS = FMath::Max(0, CVarCaveShadowNear.GetValueOnGameThread());
		TArray<TPair<float, int32>> Lit;
		for (int32 i = 0; i < Lamps.Num(); ++i) if (Lamps[i] && LampOn(i)) Lit.Add({ float(FVector::DistSquared(Cam, LampAt[i])), i });
		Lit.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
		TArray<uint8> Next; Next.SetNumZeroed(Lamps.Num());
		for (int32 k = 0; k < Lit.Num(); ++k) if (k < NS || (k < NS + 2 && LampShadow[Lit[k].Value])) Next[Lit[k].Value] = 1;
		LampShadow = Next;
	}
	for (int32 i = 0; i < Lamps.Num(); ++i)
	{
		UPointLightComponent* L = Lamps[i];
		if (!L) continue;
		// (reach, channels and shadows change only while the light is off: changed on a lit light they left the renderer's copy stale
		// and crashed a test run, 2026-11-26. A change turns the light off for one frame.)
		const bool bCh = CVarCaveChannel.GetValueOnGameThread() != 0;
		const int32 Sh = CVarCaveShadows.GetValueOnGameThread();
		const bool bShadow = Sh == 2 || (Sh == 1 && (i == 0 || LampCave[i - 1] != LampCave[i])) || (Sh == 3 && LampShadow[i] != 0);
		const float ReachI = Reach * (LampScale.IsValidIndex(i) ? LampScale[i] : 1.f);
		const bool bStale = FMath::Abs(L->AttenuationRadius - ReachI) > 1.f || L->LightingChannels.bChannel1 != bCh || L->LightingChannels.bChannel0 == bCh || L->CastShadows != bShadow;
		if (bStale)
		{
			if (L->IsVisible()) { L->SetVisibility(false); continue; }
			L->SetAttenuationRadius(ReachI);
			L->SetLightingChannels(!bCh, bCh, false);
			L->SetCastShadows(bShadow);
			continue;
		}
		// (2026-12-05b: the long Trollmaw has about fifty torches: only those within 40 m of the camera are lit)
		const bool bOn = On[LampCave[i]] && (!All[LampCave[i]].bBoss || All[LampCave[i]].St.Num() < 60 || FVector::DistSquared(Cam, LampAt[i]) < FMath::Square(4000.f));
		if (L->IsVisible() != bOn) L->SetVisibility(bOn);
		if (!bOn) continue;
		const bool bTorch = LampScale.IsValidIndex(i) && LampScale[i] > 1.01f;   // (the boss cave's torches: brighter, and a soft flicker)
		const bool bFill = LampScale.IsValidIndex(i) && LampScale[i] < 0.99f;   // (the long Trollmaw's cool fills: dim and steady)
		const float Fire = JeebCaves::FireFlicker(FireT, i * 2.1f);   // (2026-12-06, owner: all cave lights flicker like torchlight; the cool fills of the long Trollmaw too, a little less)
		const float Want = bFill ? Lm * 0.35f * (1.f + 0.5f * (Fire - 1.f)) : bTorch ? Lm * 1.75f * Fire : Lm * Fire;
		if (FMath::Abs(L->Intensity - Want) > Lm * 0.004f) L->SetIntensity(Want);
	}
	// (people take the cave lights too: every pawn's parts on channel 1 as well, looked over once a second; outside no light uses it)
#if !UE_BUILD_SHIPPING
	{
		static float LogT = 0.f; LogT += Dt;
		if (LogT > 1.f && FParse::Param(FCommandLine::Get(), TEXT("JeebShot")))
		{
			LogT = 0.f; int32 Lit = 0; double Sum = 0.0; float Mx = 0.f;
			for (UPointLightComponent* L : Lamps) if (L && L->IsVisible()) { ++Lit; Sum += L->Intensity; Mx = FMath::Max(Mx, L->Intensity); }
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVELIGHT %d lit, mean %.0f lm, max %.0f, inside %.2f, exposure bias %.2f"), Lit, Lit ? Sum / Lit : 0.0, Mx, CameraInside, Pc->PlayerCameraManager->GetCameraCacheView().PostProcessSettings.AutoExposureBias);
		}
	}
#endif
	PawnCheck -= Dt;
	if (PawnCheck <= 0.f)
	{
		PawnCheck = 1.f;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			TInlineComponentArray<UPrimitiveComponent*> Parts(*It);
			for (UPrimitiveComponent* Pc2 : Parts) if (Pc2 && !Pc2->LightingChannels.bChannel1 && Pc2->LightingChannels.bChannel0) Pc2->SetLightingChannels(true, true, Pc2->LightingChannels.bChannel2);
		}
	}
	const float Glow = CVarCaveGlow.GetValueOnGameThread();
	for (UMaterialInstanceDynamic* M : GemMats) if (M) { float Now = 0.f; M->GetScalarParameterValue(FName(TEXT("Glow")), Now); if (!FMath::IsNearlyEqual(Now, Glow)) M->SetScalarParameterValue(TEXT("Glow"), Glow); }
}

// ------------------------------------------------------------------------------------------------ the long Trollmaw's dressing (2026-12-05b)
// Its props from TownDecor, Props, TrollKit and Steele Creek (one instanced set per mesh; the ones you bump into have collision on the
// server as on every machine), fallen goblins (the goblin model in its crouch, lying on its side), bones, skulls and ribcages built here,
// and its loot chests (HouseLoot boxes "Trollmaw#n": the same search, locks and refills as the Deeps' chests).
namespace
{
	struct FBoneMesh
	{
		TArray<FVector> V[2], N[2]; TArray<int32> T[2];
		void Ball(int32 Sec, const FTransform& Xf, const FVector& C, const FVector& R)
		{
			constexpr int32 NU = 8, NV = 6;
			const int32 B = V[Sec].Num();
			for (int32 j = 0; j <= NV; ++j)
				for (int32 i = 0; i <= NU; ++i)
				{
					const float Th = PI * j / NV, Ph = 2.f * PI * i / NU;
					const FVector U(FMath::Sin(Th) * FMath::Cos(Ph), FMath::Sin(Th) * FMath::Sin(Ph), FMath::Cos(Th));
					V[Sec].Add(Xf.TransformPosition(C + U * R)); N[Sec].Add(Xf.TransformVectorNoScale(FVector(U.X / R.X, U.Y / R.Y, U.Z / R.Z).GetSafeNormal()));
				}
			for (int32 j = 0; j < NV; ++j)
				for (int32 i = 0; i < NU; ++i)
				{
					const int32 A = B + j * (NU + 1) + i, Bb = A + 1, Cc = A + NU + 1, D = Cc + 1;
					T[Sec].Append({ A, Bb, Cc, Bb, D, Cc });   // (the cross product into the ball: Unreal's front face)
				}
		}
		void Tube(const FTransform& Xf, const FVector& P0, const FVector& P1, float R)
		{
			constexpr int32 NS = 7;
			const FVector Ax = (P1 - P0).GetSafeNormal();
			const FVector U = FVector::CrossProduct(Ax, FMath::Abs(Ax.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), W = FVector::CrossProduct(Ax, U);
			const int32 B = V[0].Num();
			for (int32 e = 0; e < 2; ++e)
				for (int32 i = 0; i <= NS; ++i)
				{
					const float Ph = 2.f * PI * i / NS;
					const FVector O = U * FMath::Cos(Ph) + W * FMath::Sin(Ph);
					V[0].Add(Xf.TransformPosition((e ? P1 : P0) + O * R * (e ? 0.85f : 1.f))); N[0].Add(Xf.TransformVectorNoScale(O));
				}
			for (int32 i = 0; i < NS; ++i) { const int32 A = B + i, Bb = A + 1, Cc = A + NS + 1, D = Cc + 1; T[0].Append({ A, Cc, Bb, Bb, Cc, D }); }
		}
		void Bone(const FTransform& Xf, const FVector& P0, const FVector& P1, float R)
		{
			Tube(Xf, P0, P1, R);
			Ball(0, Xf, P0, FVector(R * 1.7f)); Ball(0, Xf, P1, FVector(R * 1.5f));
		}
		void Build(const FString& Kind, const FTransform& Xf, FRandomStream& Rs)
		{
			if (Kind == TEXT("bones"))
			{
				const int32 Nb = Rs.RandRange(4, 7);
				for (int32 b = 0; b < Nb; ++b)
				{
					const float Yw = Rs.FRandRange(0.f, 2.f * PI), L = Rs.FRandRange(24.f, 46.f), R = Rs.FRandRange(2.2f, 3.4f);
					const FVector C(Rs.FRandRange(-35.f, 35.f), Rs.FRandRange(-35.f, 35.f), R * 1.4f + (b > 3 ? 4.f : 0.f));
					const FVector D(FMath::Cos(Yw) * 0.5f * L, FMath::Sin(Yw) * 0.5f * L, Rs.FRandRange(-2.f, 2.f));
					Bone(Xf, C - D, C + D, R);
				}
			}
			else if (Kind == TEXT("skull"))
			{
				Ball(0, Xf, FVector(0.f, 0.f, 10.f), FVector(11.f, 9.f, 9.5f));
				Ball(0, Xf, FVector(7.f, 0.f, 4.5f), FVector(6.f, 6.5f, 4.f));
				Ball(1, Xf, FVector(9.5f, 3.6f, 11.f), FVector(2.4f, 2.6f, 2.6f));
				Ball(1, Xf, FVector(9.5f, -3.6f, 11.f), FVector(2.4f, 2.6f, 2.6f));
				Ball(1, Xf, FVector(10.8f, 0.f, 7.f), FVector(1.4f, 1.2f, 1.6f));
			}
			else if (Kind == TEXT("ribs"))
			{
				Tube(Xf, FVector(-35.f, 0.f, 4.f), FVector(35.f, 0.f, 4.f), 3.f);
				for (int32 r = 0; r < 6; ++r)
					for (const float Sd : { -1.f, 1.f })
					{
						const float X = -25.f + 10.f * r, Sz = 1.f - 0.07f * FMath::Abs(r - 2.f);
						FVector Prev(X, 0.f, 4.f);
						for (int32 k = 1; k <= 4; ++k)
						{
							const float Th = 2.3f * k / 4.f;
							const FVector Q(X + 3.f * k, Sd * 16.f * Sz * FMath::Sin(Th), 4.f + 13.f * Sz * (1.f - FMath::Cos(Th)) * (r == 4 && Sd > 0.f ? 0.4f : 1.f));
							Tube(Xf, Prev, Q, 1.3f); Prev = Q;
						}
					}
				Ball(0, Xf, FVector(-40.f, 0.f, 5.f), FVector(7.f, 9.f, 4.f));   // (the hips' stump)
			}
		}
	};
}

void ACaves::BuildBossDress(bool bServer)
{
	const JeebCaves::FCave* C = JeebCaves::Boss();
	if (!C || (C->Dress.Num() == 0 && C->Chests.Num() == 0)) return;
	TMap<FString, UInstancedStaticMeshComponent*> Sets;
	int32 Missing = 0, Goblins = 0, Built = 0;
	auto SetFor = [&](const FString& Path, bool bCollide) -> UInstancedStaticMeshComponent*
	{
		const FString K = Path + (bCollide ? TEXT("|c") : TEXT(""));
		if (UInstancedStaticMeshComponent** F = Sets.Find(K)) return *F;
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!M) { ++Missing; UE_LOG(LogTemp, Warning, TEXT("JEEBCAVE Trollmaw: missing mesh %s"), *Path); Sets.Add(K, nullptr); return nullptr; }
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetupAttachment(RootComponent);
		I->SetStaticMesh(M);
		I->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bCollide) I->SetCollisionProfileName(TEXT("BlockAll"));
		I->SetCastShadow(false);
		I->SetLightingChannels(true, true, false);   // (the torches' channel)
		I->SetCachedMaxDrawDistance(6000.f); I->LDMaxDrawDistance = 6000.f;
		if (bServer) I->SetVisibility(false);
		I->RegisterComponent();
		DressParts.Add(I);
		Sets.Add(K, I);
		return I;
	};
	// the chests: loot boxes on every machine (HouseLoot names them by their spot), with a body you bump into
	for (int32 i = 0; i < C->Chests.Num(); ++i)
	{
		const FTransform& Xf = C->Chests[i];
		const FVector Room = C->Rooms.IsValidIndex(i) ? C->Rooms[i] : Xf.GetLocation();
		JeebHouseLoot::AddBox(this, TEXT("Trollmaw"), i, JeebHouseLoot::EBoxKind::Chest, Xf, Room, Xf.GetLocation().Z, i == 0 ? 0 : -1);   // (playtest 2026-12-05: the first passage chest is always open)
		if (UInstancedStaticMeshComponent* I = SetFor(JeebHouseLoot::LootChestMesh(), true)) I->AddInstance(JeebHouseLoot::LootChestXf(Xf), true);
	}
	FBoneMesh Bones;
	FRandomStream Rs(5150);
	const JeebPeople::FModel* Gob = bServer ? nullptr : JeebPeople::Model(TEXT("Goblin"));
	UAnimSequence* Lie = bServer ? nullptr : LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"));
	for (const JeebCaves::FDress& D : C->Dress)
	{
		if (D.Mesh.StartsWith(TEXT("/Game")))
		{
			if (bServer && !D.bCollide) continue;
			if (UInstancedStaticMeshComponent* I = SetFor(D.Mesh, D.bCollide)) { I->AddInstance(D.Xf, true); ++Built; }
			continue;
		}
		if (bServer) continue;   // (the rest is looks only)
		if (D.Mesh == TEXT("goblin"))
		{
			if (!Gob || !Gob->Mesh) { ++Missing; continue; }
			USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
			S->SetupAttachment(RootComponent);
			S->SetSkeletalMesh(Gob->Mesh);
			S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			S->SetGenerateOverlapEvents(false);
			S->SetCastShadow(false);
			S->SetLightingChannels(true, true, false);
			S->bEnableUpdateRateOptimizations = true;
			S->LDMaxDrawDistance = 5000.f; S->CachedMaxDrawDistance = 5000.f;
			// (his own facing fix, then on his side, curled, a little sunk into the grit; then the spot)
			const FTransform W = FTransform(FRotator(0.f, Gob->Yaw, 0.f)) * FTransform(FRotator(0.f, 0.f, 82.f), FVector(0.f, 0.f, 14.f)) * FTransform(D.Xf.GetRotation(), D.Xf.GetLocation());
			S->SetWorldTransform(W);
			S->RegisterComponent();
			if (Lie) { S->SetAnimationMode(EAnimationMode::AnimationSingleNode); S->OverrideAnimationData(Lie, false, false, 0.35f, 0.f); }
			if (UMaterialInstanceDynamic* M = S->CreateDynamicMaterialInstance(0))
			{
				M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.12f, 0.09f, 0.06f));
				M->SetScalarParameterValue(TEXT("GarmentLum"), Gob->GarmentLum);
			}
			DressParts.Add(S);
			++Goblins;
			continue;
		}
		Bones.Build(D.Mesh, D.Xf, Rs);
	}
	if (!bServer && Bones.V[0].Num() > 0)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(RootComponent);
		PM->RegisterComponent();
		UMaterialInterface* Col = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		for (int32 s = 0; s < 2; ++s)
		{
			if (Bones.V[s].Num() == 0) continue;
			PM->CreateMeshSection(s, Bones.V[s], Bones.T[s], Bones.N[s], TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			if (Col) if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Col, this)) { M->SetVectorParameterValue(TEXT("Color"), s == 0 ? FLinearColor(0.58f, 0.52f, 0.41f) : FLinearColor(0.02f, 0.017f, 0.014f)); PM->SetMaterial(s, M); }
		}
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		PM->SetLightingChannels(true, true, false);
		PM->SetCachedMaxDrawDistance(6000.f); PM->LDMaxDrawDistance = 6000.f;
		DressParts.Add(PM);
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBCAVE Trollmaw dressing%s: %d props in %d sets, %d fallen goblins, %d bone triangles, %d chests, %d missing"), bServer ? TEXT(" (server: collision and chests)") : TEXT(""),
		Built, Sets.Num(), Goblins, (Bones.T[0].Num() + Bones.T[1].Num()) / 3, C->Chests.Num(), Missing);
}

// (2026-12-09) and the waterfall set piece's rock and its view lanes from the river's banks (Waterfalls.h JeebFall)
bool JeebCaves::CoveredSolid(float X, float Y) { return Covered(X, Y) || JeebDeep::Apron(X, Y) || JeebFall::KeepClear(X, Y); }
