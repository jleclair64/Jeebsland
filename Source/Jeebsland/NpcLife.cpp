#include "NpcLife.h"
#include "KnightGameState.h"
#include "Fill.h"
#include "Npc.h"
#include "Terrain.h"
#include "OakHill.h"
#include "RoadHouses.h"
#include "SteeleCreek.h"
#include "SilverPoint.h"
#include "TownLab.h"
#include "JeebWater.h"
#include "Cottage.h"
#include "HouseInterior.h"
#include "JeebTuning.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "Misc/ScopeExit.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "ProceduralMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "TimerManager.h"

// (test pictures only: moves YOUR clock for the townsfolk, so they no longer match anyone else's screen)
static TAutoConsoleVariable<float> CVarLifeSkip(TEXT("jeeb.Life.Skip"), 0.f,
	TEXT("Seconds added to the townsfolk's clock on this machine only (test pictures: see someone's round later on). 0 = the real clock."));

namespace JeebLife
{
	double Now(const UWorld* World)
	{
		if (!World) return 0.0;
		const AGameStateBase* GS = World->GetGameState();
		const double T = GS ? GS->GetServerWorldTimeSeconds() : double(World->GetTimeSeconds());
		// (test pictures, 2026-12-09: jeeb.Life.ClockTo S jumps this machine's clock to read S seconds now, through jeeb.Life.Skip)
		static IConsoleVariable* ClockTo = IConsoleManager::Get().RegisterConsoleVariable(TEXT("jeeb.Life.ClockTo"), -1.f,
			TEXT("Test pictures: set to S (seconds of the townsfolk's 480 s day) to jump this machine's clock there now (sets jeeb.Life.Skip; -1 = off)."));
		const float To = ClockTo->GetFloat();
		if (To >= 0.f)
		{
			CVarLifeSkip->Set(float(double(To) - T), ECVF_SetByConsole);
			ClockTo->Set(-1.f, ECVF_SetByConsole);
			return double(To);
		}
		return T + double(CVarLifeSkip.GetValueOnGameThread());
	}

	bool IsNight(double Time)
	{
		// (DayNight.h: the sun loops every 20 minutes from noon at phase 0; it sets at about 0.29 and rises at 0.71 with the default
		// low point. A little inside that, so they are still out at sunset and back out just after sunrise)
		const double Phase = FMath::Fmod(Time / 1200.0, 1.0);
		const double P = Phase < 0.0 ? Phase + 1.0 : Phase;
		return P > 0.31 && P < 0.69;
	}

	float DrawnGround(float X, float Y)
	{
		return JeebTerrain::DrawnHeight(X, Y);
	}

	FPose Eval(const FRound& R, double Time, bool bCheckPartner)
	{
		FPose P;
		if (R.Segs.Num() == 0 || R.Period <= 0.f) return P;
		const double L = Time + double(R.Offset);
		const double Cycle = FMath::FloorToDouble(L / double(R.Period));
		const float Local = float(L - Cycle * double(R.Period));
		if (R.bNightHome && IsNight(Cycle * double(R.Period) - double(R.Offset)))
		{
			P.At = R.Segs[0].A; P.Yaw = R.Segs[0].YawA; P.SegDur = 600.f;
			return P;
		}
		int32 Lo = 0, Hi = R.Segs.Num() - 1;
		while (Lo < Hi) { const int32 Mid = (Lo + Hi + 1) / 2; if (R.Segs[Mid].T0 <= Local) Lo = Mid; else Hi = Mid - 1; }
		const FSeg& S = R.Segs[Lo];
		const float F = S.Dur > 0.f ? FMath::Clamp((Local - S.T0) / S.Dur, 0.f, 1.f) : 1.f;
		P.SegDur = S.Dur;
		if (S.Kind == ESeg::Stay && S.Meet.IsValid())
		{
			// (a planned conversation: they talk if one or more of the others are standing there too; they face the others' middle)
			P.At = S.A; P.Yaw = S.YawA; P.Meet = S.Meet.Get();
			const FMeet& M = *S.Meet;
			FVector2D Sum = FVector2D::ZeroVector; int32 Here = 0;
			for (int32 k = 0; k < M.Members.Num(); ++k)
			{
				const TSharedPtr<FRound> O = M.Members[k].Pin();
				if (!O.IsValid()) continue;
				if (O.Get() == &R) { P.MeetSlot = k; continue; }
				if (!bCheckPartner) continue;
				const FPose Q = Eval(*O, Time, false);
				if (Q.bStay && Q.Meet == &M) { Sum += Q.At; ++Here; }
			}
			if (Here > 0) { P.bChat = true; P.ChatAt = Sum / float(Here); }
			return P;
		}
		switch (S.Kind)
		{
		case ESeg::Walk:
			P.At = FMath::Lerp(S.A, S.B, F); P.Yaw = S.YawA; P.bWalk = true; P.bStay = false;
			break;
		case ESeg::Turn:
			P.At = S.A; P.Yaw = S.YawA + FMath::FindDeltaAngleDegrees(S.YawA, S.YawB) * FMath::SmoothStep(0.f, 1.f, F); P.bTurn = true; P.bStay = false;
			break;
		default:
			P.At = S.A; P.Yaw = S.YawA;
			if (S.bChat && bCheckPartner)
				if (const TSharedPtr<FRound> O = R.Partner.Pin())
				{
					const FPose Q = Eval(*O, Time, false);
					if (Q.bStay && FVector2D::Distance(Q.At, P.At) < 320.f) { P.bChat = true; P.ChatAt = Q.At; }
				}
			break;
		}
		return P;
	}

	// Writes a round: stays, turns on the spot (about 140 degrees a second) before every walk, walks in straight legs
	struct FBuilder
	{
		FRound& R;
		FVector2D Pos;
		float Yaw = 0.f, T = 0.f;
		FBuilder(FRound& In, const FVector2D& Start, float StartYaw) : R(In), Pos(Start), Yaw(StartYaw) { R.Segs.Reset(); }
		void Add(ESeg K, const FVector2D& A, const FVector2D& B, float YA, float YB, float Dur, bool bChat = false)
		{
			FSeg S; S.Kind = K; S.A = A; S.B = B; S.YawA = YA; S.YawB = YB; S.T0 = T; S.Dur = Dur; S.bChat = bChat;
			R.Segs.Add(S);
			T += Dur;
		}
		void Turn(float To)
		{
			const float D = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, To));
			if (D > 8.f) Add(ESeg::Turn, Pos, Pos, Yaw, To, D / 140.f + 0.15f);
			Yaw = To;
		}
		void Stay(float Secs, float Face, bool bChat = false)
		{
			Turn(Face);
			if (Secs > 0.05f) Add(ESeg::Stay, Pos, Pos, Yaw, Yaw, Secs, bChat);
		}
		// (SpeedMul: lively rounds walk a little slower, never under 0.8x, to arrive on time instead of waiting; the walk clip follows the speed)
		void WalkTo(const FVector2D& B, float SpeedMul = 1.f)
		{
			const float D = float(FVector2D::Distance(Pos, B));
			if (D < 5.f) return;
			const float Dir = FVector(B.X - Pos.X, B.Y - Pos.Y, 0.f).Rotation().Yaw;
			Turn(Dir);
			Add(ESeg::Walk, Pos, B, Dir, Dir, D / FMath::Max(R.Speed * SpeedMul, 10.f));
			Pos = B;
		}
		void Path(const TArray<FVector2D>& Pts, float SpeedMul = 1.f) { for (const FVector2D& P : Pts) WalkTo(P, SpeedMul); }
		// The time a path from here takes (turns included), at full speed
		float PathTime(const TArray<FVector2D>& Pts) const
		{
			float T2 = 0.f, Y = Yaw; FVector2D At = Pos;
			for (const FVector2D& Q : Pts)
			{
				const float D = float(FVector2D::Distance(At, Q));
				if (D < 5.f) continue;
				const float Dir = FVector(Q.X - At.X, Q.Y - At.Y, 0.f).Rotation().Yaw;
				const float Tn = FMath::Abs(FMath::FindDeltaAngleDegrees(Y, Dir));
				T2 += (Tn > 8.f ? Tn / 140.f + 0.15f : 0.f) + D / FMath::Max(R.Speed, 10.f);
				Y = Dir; At = Q;
			}
			return T2;
		}
		float WalkOnly(const TArray<FVector2D>& Pts) const { float L = 0.f; FVector2D At = Pos; for (const FVector2D& Q : Pts) { L += float(FVector2D::Distance(At, Q)); At = Q; } return L / FMath::Max(R.Speed, 10.f); }
		// Back at the start: stand there, facing the first way, until the round's Period is up
		void Finish(float Period)
		{
			const FVector2D Start = R.Segs.Num() > 0 ? R.Segs[0].A : Pos;
			WalkTo(Start);
			const float Face = R.Segs.Num() > 0 ? R.Segs[0].YawA : Yaw;
			Turn(Face);
			if (Period > T + 0.05f) Add(ESeg::Stay, Pos, Pos, Yaw, Yaw, Period - T);
			R.Period = FMath::Max(T, 1.f);
		}
	};

	TSharedPtr<FRound> MakeBeat(const TArray<FVector2D>& Pts, float Pause, float Speed, uint32 Seed, bool bNightHome)
	{
		TSharedPtr<FRound> R = MakeShared<FRound>();
		R->Speed = Speed;
		R->bNightHome = bNightHome;
		if (Pts.Num() < 2) return R;
		FRandomStream Rs(int32(Seed & 0x7fffffff));
		const float Yaw0 = FVector(Pts[1].X - Pts[0].X, Pts[1].Y - Pts[0].Y, 0.f).Rotation().Yaw;
		FBuilder B(*R, Pts[0], Yaw0);
		B.Stay(Pause * Rs.FRandRange(0.6f, 1.4f), Yaw0);
		for (int32 i = 1; i < Pts.Num(); ++i)
		{
			B.WalkTo(Pts[i]);
			B.Stay(Pause * Rs.FRandRange(0.6f, 1.4f), B.Yaw);
		}
		B.Finish(0.f);
		R->Anchor = Pts[0];
		for (const FVector2D& P : Pts) R->Roam = FMath::Max(R->Roam, float(FVector2D::Distance(P, Pts[0])));
		R->Offset = float(Seed % 997u) * 0.37f;
		return R;
	}
}

// ======================================================================================================== walking routes
namespace
{
	using namespace JeebLife;

	// Where people can walk, on a 90 cm grid, worked out the same way on every machine: not on or within 45 cm of a building's
	// walls (the towns' plans), not in water, and nothing solid in a person-sized capsule from 27 cm up (props, walls, fences,
	// trees; the ground's own meshes, players and the townsfolk themselves don't count). Streets cost less than open ground, so
	// routes keep to them.
	struct FWalkMap
	{
		UWorld* W = nullptr;
		static constexpr float Cell = 90.f;
		TMap<FIntPoint, float> Costs;   // < 0 blocked
		int32 Tests = 0;

		static FIntPoint CellOf(const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell)); }
		static FVector2D Centre(const FIntPoint& C) { return FVector2D((C.X + 0.5f) * Cell, (C.Y + 0.5f) * Cell); }

		bool SolidFree(const FVector2D& P, float Radius = 30.f) const { return SolidFreeAt(P, JeebLife::DrawnGround(P.X, P.Y), Radius); }
		// (2026-12-11: physics reads only, the ground height given, so CostOf can test a block of cells at once on the task threads)
		bool SolidFreeAt(const FVector2D& P, float G, float Radius = 30.f) const
		{
			TArray<FOverlapResult> Hits;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(TownLifeRoute), false);
			W->OverlapMultiByChannel(Hits, FVector(P.X, P.Y, G + 27.f + 70.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, 70.f), Q);
			for (const FOverlapResult& H : Hits)
			{
				const UPrimitiveComponent* C = H.GetComponent();
				const AActor* A = H.GetActor();
				if (!C || !C->IsCollisionEnabled()) continue;
				if (C->IsA<UProceduralMeshComponent>()) continue;   // (the ground)
				if (A && (A->IsA<APawn>() || A->IsA<ANpc>() || A->GetIsReplicated())) continue;   // (players, people, loot, foes: not the same on every machine)
				return false;
			}
			// (and nothing to stand on between knee and head: a counter or table built into a town's own mesh, which the test above
			// skips with the ground; a vertical sweep never reaches the ground at this spot)
			FHitResult Top;
			FCollisionObjectQueryParams Obj; Obj.AddObjectTypesToQuery(ECC_WorldStatic); Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
			if (W->SweepSingleByObjectType(Top, FVector(P.X, P.Y, G + 150.f), FVector(P.X, P.Y, G + 35.f), FQuat::Identity, Obj, FCollisionShape::MakeSphere(Radius * 0.7f), Q))
			{
				const AActor* A = Top.GetActor();
				if (!(A && (A->IsA<APawn>() || A->IsA<ANpc>() || A->GetIsReplicated()))) return false;
			}
			return true;
		}
		static bool OnBuildings(const FVector2D& P)
		{
			return JeebOakHill::OnBuilding(P.X, P.Y, 0.45f) || JeebSteele::OnBuilding(P.X, P.Y, 0.45f) || JeebSilver::OnBuilding(P.X, P.Y, 0.45f) || JeebRoad::OnBuilding(P.X, P.Y, 0.45f);
		}
		static bool InBuilding(const FVector2D& P)   // (the walls themselves, no margin: the same test as the walks-inside check)
		{
			return JeebOakHill::OnBuilding(P.X, P.Y, 0.f) || JeebSteele::OnBuilding(P.X, P.Y, 0.f) || JeebSilver::OnBuilding(P.X, P.Y, 0.f) || JeebRoad::OnBuilding(P.X, P.Y, 0.f);
		}
		static bool Wet(const FVector2D& P)
		{
			float S;
			return JeebWater::SurfaceAt(P.X, P.Y, S) && S > JeebLife::DrawnGround(P.X, P.Y) + 15.f;
		}
		static bool OnStreet(const FVector2D& P)
		{
			if (JeebOakHill::Enabled() && JeebOakHill::InBox(P.X, P.Y) && JeebOakHill::RoadClearanceM(JeebOakHill::EastM(P.Y), JeebOakHill::NorthM(P.X)) < -0.3f) return true;
			for (const JeebSteele::FStreet& St : JeebSteele::Streets())
				for (const FVector2D& Q : St.Pts) if (FVector2D::DistSquared(Q, P) < FMath::Square(St.Width * 0.5f - 30.f)) return true;
			if (JeebSilver::Near(P.X, P.Y) && JeebSilver::StreetClearance(P.X, P.Y) < -30.f) return true;   // (Silver Point's cobbles, 2026-11-27)
			return JeebTerrain::PathClearance(P.X, P.Y) < -30.f;
		}
		// (2026-12-11: the plan took 2.8 s, mostly these tests one cell at a time. A cell not known yet now has its whole aligned 4x4 block
		// tested together: town shapes, water and ground on this thread, the physics overlaps spread over the task threads. A cell's cost
		// still depends only on where it is, so the plan and its hash are the same as before.)
		static constexpr int32 Block = 4;
		int32 Asked = 0;            // (cells A* and the lines actually asked about)
		double PhysSec = 0.0, ShapeSec = 0.0;
		bool bSerial = false;       // (test -LifeSerialMap: one cell at a time, the old way)
		static float TestCell(const FVector2D& P, bool& bNeedSolid, float& OutG, bool& bStreet)
		{
			bNeedSolid = false;
			if (OnBuildings(P) || Wet(P)) return -1.f;
			bNeedSolid = true; OutG = JeebLife::DrawnGround(P.X, P.Y); bStreet = OnStreet(P);
			return 0.f;
		}
		float CostOf(const FIntPoint& C)
		{
			if (const float* F = Costs.Find(C)) return *F;
			++Asked;
			const double T0 = FPlatformTime::Seconds();
			if (bSerial)
			{
				const FVector2D P = Centre(C);
				bool bNeed = false, bStreet = false; float G = 0.f;
				++Tests;
				float Cost = TestCell(P, bNeed, G, bStreet);
				const double T1 = FPlatformTime::Seconds();
				ShapeSec += T1 - T0;
				if (bNeed) Cost = SolidFreeAt(P, G) ? (bStreet ? 1.f : 2.2f) : -1.f;
				PhysSec += FPlatformTime::Seconds() - T1;
				Costs.Add(C, Cost);
				return Cost;
			}
			const FIntPoint B0(FMath::FloorToInt(float(C.X) / Block) * Block, FMath::FloorToInt(float(C.Y) / Block) * Block);
			// (measured 2026-12-11: the town shapes, water and drawn ground were 1.6 s of it, the physics 0.4 s, so both go on the task
			// threads; they only read the towns' and terrain's tables, built long before, and -LifeMapCheck tests every cell again one at
			// a time on this thread and counts any that differ)
			struct FTodo { FIntPoint C; float Cost; };
			TArray<FTodo, TInlineAllocator<Block * Block>> Todo;
			for (int32 x = 0; x < Block; ++x)
				for (int32 y = 0; y < Block; ++y)
				{
					const FIntPoint K(B0.X + x, B0.Y + y);
					if (!Costs.Contains(K)) Todo.Add({ K, -1.f });
				}
			Tests += Todo.Num();
			ParallelFor(Todo.Num(), [&](int32 i)
			{
				const FVector2D P = Centre(Todo[i].C);
				bool bNeed = false, bStreet = false; float G = 0.f;
				const float Cost = TestCell(P, bNeed, G, bStreet);
				Todo[i].Cost = !bNeed ? Cost : SolidFreeAt(P, G) ? (bStreet ? 1.f : 2.2f) : -1.f;
			});
			PhysSec += FPlatformTime::Seconds() - T0;   // (shapes and physics together)
			for (const FTodo& T : Todo) Costs.Add(T.C, T.Cost);
			return Costs.FindChecked(C);
		}
		// Every 40 cm along a straight line is walkable (the ends' own cells always count as walkable); its cost per metre, summed
		double LineSec = 0.0, RouteSec = 0.0;   // (test timings: whole LineFree calls, whole Route calls, cell tests included)
		bool LineFree(const FVector2D& A, const FVector2D& B, float* OutCost = nullptr)
		{
			const double T0 = FPlatformTime::Seconds(); ON_SCOPE_EXIT { LineSec += FPlatformTime::Seconds() - T0; };
			const float L = float(FVector2D::Distance(A, B));
			const int32 N = FMath::Max(1, FMath::CeilToInt(L / 40.f));
			const FIntPoint CA = CellOf(A), CB = CellOf(B);
			// (2026-12-09: the ends' cells are walkable, but not a wall's inside there when neither end is in a building: a 90 cm cell
			// at a house's corner let a walk clip the corner)
			const bool bEndIn = InBuilding(A) || InBuilding(B);
			float Sum = 0.f;
			for (int32 i = 0; i <= N; ++i)
			{
				const FVector2D P = FMath::Lerp(A, B, float(i) / N);
				const FIntPoint C = CellOf(P);
				const bool bEnd = C == CA || C == CB;
				if (bEnd && !bEndIn && InBuilding(P)) return false;
				const float K = bEnd ? 1.f : CostOf(C);
				if (K < 0.f) return false;
				Sum += K * (L / 100.f) / (N + 1);
			}
			if (OutCost) *OutCost = Sum;
			return true;
		}

		// A walk from A to B: straight when that's clear and short (or no dearer than the way round), else A* over the grid and pulled
		// tight. Out holds the points after A, ending at B. False (a straight line) only if nothing was found.
		bool Route(const FVector2D& A, const FVector2D& B, TArray<FVector2D>& Out)
		{
			const double TR = FPlatformTime::Seconds(); ON_SCOPE_EXIT { RouteSec += FPlatformTime::Seconds() - TR; };
			Out.Reset();
			if (FVector2D::Distance(A, B) < 10.f) { Out.Add(B); return true; }
			float Straight = 0.f;
			const bool bStraight = LineFree(A, B, &Straight);
			if (bStraight && FVector2D::Distance(A, B) < 900.f) { Out.Add(B); return true; }

			const FIntPoint CA = CellOf(A), CB = CellOf(B);
			const int32 Pad = 28;   // (25 m round the two ends)
			const FIntPoint Lo(FMath::Min(CA.X, CB.X) - Pad, FMath::Min(CA.Y, CB.Y) - Pad), Hi(FMath::Max(CA.X, CB.X) + Pad, FMath::Max(CA.Y, CB.Y) + Pad);
			const int32 GW = Hi.X - Lo.X + 1, GH = Hi.Y - Lo.Y + 1;
			if (int64(GW) * GH > 300 * 300) { Out.Add(B); return bStraight; }
			const int32 NC = GW * GH;
			TArray<float> G; G.Init(1.0e30f, NC);
			TArray<int32> From; From.Init(-1, NC);
			TArray<uint8> Closed; Closed.Init(0, NC);
			auto Idx = [&](const FIntPoint& C) { return (C.X - Lo.X) * GH + (C.Y - Lo.Y); };
			auto At = [&](int32 I) { return FIntPoint(Lo.X + I / GH, Lo.Y + I % GH); };
			auto H = [&](const FIntPoint& C) { return FMath::Sqrt(float(FMath::Square(C.X - CB.X) + FMath::Square(C.Y - CB.Y))) * 0.999f; };
			auto Pass = [&](const FIntPoint& C) { return (C == CA || C == CB) ? 1.f : CostOf(C); };
			struct FOpen { float F; int32 I; };
			TArray<FOpen> Open;
			auto Less = [](const FOpen& X, const FOpen& Y) { return X.F < Y.F; };
			const int32 S = Idx(CA), E = Idx(CB);
			G[S] = 0.f;
			Open.HeapPush({ H(CA), S }, Less);
			bool bFound = false;
			static const int32 DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
			while (Open.Num() > 0)
			{
				FOpen Top; Open.HeapPop(Top, Less);
				if (Closed[Top.I]) continue;
				Closed[Top.I] = 1;
				if (Top.I == E) { bFound = true; break; }
				const FIntPoint C = At(Top.I);
				for (int32 d = 0; d < 8; ++d)
				{
					const FIntPoint N(C.X + DX[d], C.Y + DY[d]);
					if (N.X < Lo.X || N.X > Hi.X || N.Y < Lo.Y || N.Y > Hi.Y) continue;
					const int32 NI = Idx(N);
					if (Closed[NI]) continue;
					const float K = Pass(N);
					if (K < 0.f) continue;
					if (d >= 4 && (Pass(FIntPoint(C.X + DX[d], C.Y)) < 0.f || Pass(FIntPoint(C.X, C.Y + DY[d])) < 0.f)) continue;   // (no cutting a corner)
					const float Ng = G[Top.I] + K * (d >= 4 ? 1.41421f : 1.f);
					if (Ng < G[NI]) { G[NI] = Ng; From[NI] = Top.I; Open.HeapPush({ Ng + H(N), NI }, Less); }
				}
			}
			if (!bFound) { Out.Add(B); return bStraight; }
			// the straight way, if it is clear and costs no more than the way round (crossing a lawn the streets go round)
			if (bStraight && Straight <= G[E] * Cell / 100.f * 1.05f) { Out.Add(B); return true; }
			TArray<FVector2D> Pts;
			TArray<float> Cum;   // the path's cost so far at each point (per metre)
			for (int32 I = E; I != -1; I = From[I]) { Pts.Add(Centre(At(I))); Cum.Add(G[I] * Cell / 100.f); }
			Algo::Reverse(Pts); Algo::Reverse(Cum);
			Pts[0] = A; Pts.Last() = B;
			// pulled tight: from each point, the furthest later point reachable in a clear straight line that costs no more than the path
			int32 i = 0;
			while (i < Pts.Num() - 1)
			{
				int32 j = Pts.Num() - 1;
				for (; j > i + 1; --j)
				{
					float Cost = 0.f;
					if (LineFree(Pts[i], Pts[j], &Cost) && Cost <= (Cum[j] - Cum[i]) * 1.03f + 0.3f) break;
				}
				Out.Add(Pts[j]);
				i = j;
			}
			return true;
		}
	};

	// Content/Data/Townsfolk.csv (the same CSV rules as the quest files)
	struct FSheet
	{
		TMap<FString, int32> Cols;
		TArray<TArray<FString>> Rows;
		bool Load(const TCHAR* Name)
		{
			FString Text;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / Name;
			if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE cannot read %s"), *Path); return false; }
			TArray<TArray<FString>> All;
			TArray<FString> Row;
			FString Cell;
			bool bQuoted = false, bStarted = false;
			auto EndCell = [&]() { Row.Add(Cell.TrimStartAndEnd()); Cell.Reset(); bStarted = false; };
			auto EndRow = [&]() { EndCell(); if (Row.Num() > 1 || !Row[0].IsEmpty()) All.Add(Row); Row.Reset(); };
			for (int32 i = 0; i < Text.Len(); ++i)
			{
				const TCHAR C = Text[i];
				if (bQuoted)
				{
					if (C == '"') { if (i + 1 < Text.Len() && Text[i + 1] == '"') { Cell.AppendChar('"'); ++i; } else bQuoted = false; }
					else Cell.AppendChar(C);
					continue;
				}
				if (C == '"' && !bStarted) { bQuoted = true; bStarted = true; }
				else if (C == ',') EndCell();
				else if (C == '\n') EndRow();
				else if (C == '\r' || C == 0xFEFF) continue;
				else { Cell.AppendChar(C); if (C != ' ') bStarted = true; }
			}
			if (!Cell.IsEmpty() || Row.Num() > 0) EndRow();
			All.RemoveAll([](const TArray<FString>& R) { return R.Num() > 0 && R[0].StartsWith(TEXT("#")); });
			if (All.Num() == 0) return false;
			for (int32 c = 0; c < All[0].Num(); ++c) Cols.Add(All[0][c].ToLower(), c);
			All.RemoveAt(0);
			Rows = MoveTemp(All);
			return true;
		}
		FString S(int32 R, const TCHAR* Col) const
		{
			const int32* C = Cols.Find(FString(Col).ToLower());
			return (C && Rows[R].IsValidIndex(*C)) ? Rows[R][*C] : FString();
		}
	};

	FString Squash(const FString& S) { return S.Replace(TEXT(" "), TEXT("")).ToLower(); }
	FVector2D Dir2(float Yaw) { const float R = FMath::DegreesToRadians(Yaw); return FVector2D(FMath::Cos(R), FMath::Sin(R)); }
	float YawOf(const FVector2D& V) { return FVector(V.X, V.Y, 0.f).Rotation().Yaw; }

	// ---------------------------------------------------------------------------------------------- the towns' places
	// A spot Out cm in front of an Oak Hill building's door (or a stall's open front), centred on its walls, and the yaw out of the door
	// (JeebOakHill::DoorAt, as the counters use: drawn from the town's plan, so it follows the buildings wherever the plan puts them)
	FVector2D OakFront(const JeebOakHill::FPlot& P, float Out, float& OutYaw)
	{
		float ToDoor = 180.f;
		const FVector2D At = JeebOakHill::DoorAt(P, Out, &ToDoor);
		OutYaw = FRotator::NormalizeAxis(ToDoor + 180.f);
		return At;
	}
	// An empty plot (the garden, the graveyard, the boxing ring, the bridge's bank): the edge nearest the plaza, Out cm outside it,
	// facing in
	FVector2D OakEdge(const JeebOakHill::FPlot& P, float Out, float& OutYaw)
	{
		const FVector2D C = JeebOakHill::FromPx(P.Px, P.Py), Plaza(JeebOakHill::PosX, JeebOakHill::PosY);
		const FVector2D D = (Plaza - C).GetSafeNormal();
		FVector2D At = C;
		for (int32 k = 0; k < 400; ++k)
		{
			At = C + D * (25.f * k);
			if (JeebOakHill::PlotSD(P, JeebOakHill::EastM(At.Y), JeebOakHill::NorthM(At.X)) * 100.f >= Out) break;
		}
		OutYaw = YawOf(-D);
		return At;
	}
	const JeebOakHill::FPlot* OakPlot(const FString& Name)
	{
		// (by its Id first, "House_SE1", "PotionStall", ...; Docs/TownLab/OakHillLayout_2026-11-18.md; else by its name, "Garden")
		const int32 I = JeebOakHill::PlotIndexById(*Name.TrimStartAndEnd());
		if (I != INDEX_NONE) return &JeebOakHill::Plots()[I];
		const FString Want = Squash(Name);
		for (const JeebOakHill::FPlot& P : JeebOakHill::Plots()) if (Squash(P.Name) == Want) return &P;
		return nullptr;
	}
	// The Nth house (1 = nearest the plaza's oak), so a home stays a home when the plan moves the houses about
	const JeebOakHill::FPlot* OakHouse(int32 N)
	{
		TArray<const JeebOakHill::FPlot*> H;
		for (const JeebOakHill::FPlot& P : JeebOakHill::Plots())
			if (P.Kind == JeebOakHill::EPlot::Building && P.Model && (FCString::Strcmp(P.Model, TEXT("OakHillHouse")) == 0 || FCString::Strcmp(P.Model, TEXT("OakHillCornerHouse")) == 0)) H.Add(&P);
		const FVector2D Plaza(JeebOakHill::PosX, JeebOakHill::PosY);
		H.StableSort([&](const JeebOakHill::FPlot& A, const JeebOakHill::FPlot& B)
			{ return FVector2D::DistSquared(JeebOakHill::FromPx(A.Px, A.Py), Plaza) < FVector2D::DistSquared(JeebOakHill::FromPx(B.Px, B.Py), Plaza); });
		return H.IsValidIndex(N - 1) ? H[N - 1] : nullptr;
	}

	enum class ETown : uint8 { None, OakHill, Steele, Silver, SilverRoad, SteeleRoad };   // (the roads: the roadside houses, RoadHouses.h, 2026-11-28)
	ETown TownOf(const FString& S)
	{
		const FString T = Squash(S);
		if (T == TEXT("oakhill")) return ETown::OakHill;
		if (T == TEXT("steelecreek") || T == TEXT("steele")) return ETown::Steele;
		if (T == TEXT("silverpoint")) return ETown::Silver;
		if (T == TEXT("silverroad")) return ETown::SilverRoad;
		if (T == TEXT("steeleroad")) return ETown::SteeleRoad;
		return ETown::None;
	}
	bool TownOn(ETown T)
	{
		if (T == ETown::OakHill) return JeebTownLab::RealTown();
		if (T == ETown::Steele) return JeebSteele::Enabled();
		if (T == ETown::Silver) return JeebSilver::Plots().Num() > 0;   // (the wizard village, 2026-11-26)
		if (T == ETown::SilverRoad || T == ETown::SteeleRoad) return JeebRoad::Houses().Num() > 0;
		return false;   // (Blackrock was taken out of the game, 2026-11-22: its rows in Townsfolk.csv went with it)
	}

	// A building's front for a keeper (Shop: what it sells) or an errand: where, facing out of it
	struct FPlace { bool bOk = false; FVector2D At = FVector2D::ZeroVector; float Yaw = 0.f; bool bStall = false; uint8 Shop = 255; float TopZ = 0.f; bool bRoom = false; };   // (TopZ: a stall counter top over the ground at the spot, cm; 0 none)
	// Out: cm in front of the front wall (negative: inside an open stall)
	FPlace Front(ETown Town, const FString& Name, float Out)
	{
		FPlace R;
		if (Town == ETown::OakHill)
		{
			const JeebOakHill::FPlot* P = OakPlot(Name);
			if (!P) return R;
			if (P->Kind != JeebOakHill::EPlot::Building) { R.At = OakEdge(*P, FMath::Max(Out, 100.f), R.Yaw); R.Yaw += 180.f; R.bOk = true; return R; }
			R.At = OakFront(*P, Out, R.Yaw);
			R.bStall = JeebOakHill::IsStall(P->Model);
			JeebOakHill::EShop Sh; if (JeebOakHill::ShopOf(P->Model, Sh)) R.Shop = uint8(Sh);
			R.bOk = true;
		}
		else if (Town == ETown::Steele)
		{
			const JeebSteele::FPlot* P = JeebSteele::FindPlot(*Name);
			if (!P)
				for (const JeebSteele::FPlot& Q : JeebSteele::Plots()) if (Squash(Q.Def.Name) == Squash(Name)) P = &Q;
			if (!P) return R;
			R.At = JeebSteele::DoorSpot(*P, Out, &R.Yaw);
			R.bStall = P->bStall;
			JeebOakHill::EShop Sh; if (JeebOakHill::ShopOf(P->Def.Model, Sh)) R.Shop = uint8(Sh);
			R.bOk = true;
		}
		else if (Town == ETown::Silver)
		{
			// (Silver Point's buildings by plot Id, SilverPoint.h; no shop here: what they sell is the shops' own business)
			const JeebSilver::FPlot* P = JeebSilver::FindPlot(Name);
			if (!P) return R;
			R.At = JeebSilver::DoorSpot(*P, Out, &R.Yaw);
			R.bOk = true;
		}
		return R;
	}
	// Silver Point's open spots (2026-11-26): "plaza" round the middle, "street" along the lanes (2026-11-27), by a seed; facing the middle
	// or the street. Never on a building or within 1 m of one.
	bool SilverSpot(const FString& N, uint32 Seed, FVector2D& OutAt, float& OutYaw)
	{
		const JeebOpen::FSite* S = JeebSilver::Site();
		if (!S) return false;
		for (int32 k = 0; k < 24; ++k)
		{
			const uint32 Q = Seed * 2654435761u + uint32(k) * 40503u;
			const float U = float(Q % 1000u) / 1000.f, V = float((Q >> 10) % 1000u) / 1000.f;
			if (N == TEXT("street"))   // (2026-11-27: along one of the lanes, the high street most, a little to one side)
			{
				const int32 Lane = U < 0.5f ? 0 : 1 + int32((U - 0.5f) * 6.f) % 3;
				float LaneYaw = 0.f;
				const FVector2D On = JeebSilver::LaneSpot(Lane, 0.15f + 0.8f * V, &LaneYaw);
				const float Side = (((Q >> 20) & 1u) ? 1.f : -1.f) * (Lane == 0 ? 120.f : 60.f);
				OutAt = On + JeebSilver::Dir(LaneYaw + 90.f) * Side;
				OutYaw = LaneYaw + (Side > 0.f ? -90.f : 90.f);
			}
			else
			{
				const float A = 360.f * U;
				OutAt = S->Pos + JeebSilver::Dir(A) * (400.f + (JeebSilver::PlazaR - 650.f) * V);   // (on the plaza, 2026-11-27)
				OutYaw = A + 180.f;
			}
			// (2026-12-07: and not on the plaza's fountain, benches, stalls or lamps, a metre clear; JeebFill::Covered is the same on every machine)
			auto Clear = [&OutAt]() { for (const FVector2D& O : { FVector2D(0.f, 0.f), FVector2D(100.f, 0.f), FVector2D(-100.f, 0.f), FVector2D(0.f, 100.f), FVector2D(0.f, -100.f) }) if (JeebFill::Covered(OutAt.X + O.X, OutAt.Y + O.Y)) return false; return true; };
			if (!JeebSilver::OnBuilding(OutAt.X, OutAt.Y, 1.f) && FVector2D::Distance(OutAt, S->Pos) > 400.f && Clear()) return true;
		}
		return false;
	}

	// Steele Creek's open ground (2026-11-28, the troll town's runts): "camp", a spot by a seed somewhere 6-42 m from the forge yard, on the
	// town's own ground, never on or within 1.5 m of a building or the palisade, facing the yard
	bool SteeleSpot(uint32 Seed, FVector2D& OutAt, float& OutYaw)
	{
		const FVector2D Yard = JeebSteele::ToWorld(0.f, 0.f);
		for (int32 k = 0; k < 32; ++k)
		{
			const uint32 Q = Seed * 2654435761u + uint32(k) * 40503u;
			const float U = float(Q % 1000u) / 1000.f, V = float((Q >> 10) % 1000u) / 1000.f;
			const float A = 360.f * U;
			OutAt = Yard + Dir2(A) * (600.f + 3600.f * V);
			OutYaw = A + 180.f;
			if (!JeebSteele::OnBuilding(OutAt.X, OutAt.Y, 1.5f) && !JeebWorld::NearRiver(OutAt.X, OutAt.Y, 500.f)) return true;
		}
		return false;
	}

	// An errand's spot (where to stand, facing what they came for), by name, in a town
	FPlace Errand(ETown Town, const FString& Name, uint32 Seed, UWorld* W)
	{
		const FString N = Squash(Name);
		FPlace R;
		if (Town == ETown::OakHill)
		{
			if (N == TEXT("oak"))
			{
				// round the oak's lawn, somewhere by the person's seed, facing the tree
				const float A = float(Seed % 360u);
				const FVector2D C(JeebOakHill::PosX, JeebOakHill::PosY);
				R.At = C + Dir2(A) * (JeebOakHill::LawnR * JeebOakHill::UnitCm + 120.f);
				R.Yaw = A + 180.f; R.bOk = true;
				return R;
			}
			static const TCHAR* Alias[][2] = { { TEXT("market"), TEXT("Market Stall") }, { TEXT("potions"), TEXT("Potion Stall") }, { TEXT("potionshop"), TEXT("Potion Shop") },
				{ TEXT("bankstall"), TEXT("Bank Stall") }, { TEXT("townhall"), TEXT("Town Hall") }, { TEXT("ring"), TEXT("Boxing Ring") }, { TEXT("ruins"), TEXT("Castle Ruins") },
				{ TEXT("fort"), TEXT("North Fort") }, { TEXT("smithy"), TEXT("Smith") } };
			FString PlotName = Name;
			for (const auto& A : Alias) if (N == A[0]) PlotName = A[1];
			const JeebOakHill::FPlot* P = OakPlot(PlotName);
			if (!P) return R;
			// a shop: beside its counter (the counter's own spot is the customers'); the well close up; other buildings a little off the door
			JeebOakHill::EShop Sh;
			const bool bShop = P->Kind == JeebOakHill::EPlot::Building && JeebOakHill::ShopOf(P->Model, Sh);
			const bool bWell = P->Model && FCString::Strcmp(P->Model, TEXT("OakHillWell")) == 0;
			R = Front(Town, PlotName, bShop ? 230.f : bWell ? 110.f : 260.f);
			if (!R.bOk) return R;
			if (P->Kind == JeebOakHill::EPlot::Building && bShop) R.At += Dir2(R.Yaw + 90.f) * ((Seed & 1) ? 190.f : -190.f);
			R.Yaw += 180.f;
			return R;
		}
		if (Town == ETown::Steele)
		{
			if (N == TEXT("landing") || N == TEXT("quarry"))
			{
				// the river lane's end at the landing, the mine track's end below the quarry (SteeleCreek.h StreetDefs 3 and 4)
				const TArray<JeebSteele::FStreet>& St = JeebSteele::Streets();
				const int32 K = N == TEXT("landing") ? 3 : 4;
				if (!St.IsValidIndex(K) || St[K].Pts.Num() < 8) return R;
				const TArray<FVector2D>& Pts = St[K].Pts;
				R.At = Pts[Pts.Num() - 6]; R.Yaw = YawOf(Pts.Last() - Pts[Pts.Num() - 6]); R.bOk = true;
				return R;
			}
			if (N == TEXT("camp")) { R.bOk = SteeleSpot(Seed + GetTypeHash(N), R.At, R.Yaw); return R; }   // (the runts, 2026-11-28)
			const bool bSmithy = N == TEXT("smithy") || N == TEXT("forge");
			const bool bWell = N == TEXT("well");
			R = Front(Town, bSmithy ? FString(TEXT("Smithy")) : Name, bSmithy ? 700.f : bWell ? 110.f : 260.f);
			if (!R.bOk) return R;
			if (bSmithy || R.Shop != 255) R.At += Dir2(R.Yaw + 90.f) * ((Seed & 1) ? 200.f : -200.f);
			R.Yaw += 180.f;
			return R;
		}
		if (Town == ETown::Silver)
		{
			if (N == TEXT("plaza") || N == TEXT("street")) { R.bOk = SilverSpot(N, Seed + GetTypeHash(N), R.At, R.Yaw); return R; }
			R = Front(Town, Name, 260.f);
			if (!R.bOk) return R;
			R.At += Dir2(R.Yaw + 90.f) * ((Seed & 1) ? 150.f : -150.f);
			R.Yaw += 180.f;
			return R;
		}
		return R;
	}

	// A home's doorstep: where, facing out
	bool Home(ETown Town, const FString& Spec, UWorld* W, FVector2D& OutAt, float& OutYaw)
	{
		FString Kind, Num;
		if (!Spec.TrimStartAndEnd().Split(TEXT(" "), &Kind, &Num)) { Kind = Spec; Num = TEXT("1"); }
		const int32 Idx = FCString::Atoi(*Num);
		if (Town == ETown::OakHill)
		{
			// (a plot Id, "House_SE1"; or the old "house N", the Nth house from the plaza's oak)
			const int32 ById = JeebOakHill::PlotIndexById(*Spec.TrimStartAndEnd());
			const JeebOakHill::FPlot* P = ById != INDEX_NONE ? &JeebOakHill::Plots()[ById] : OakHouse(Idx);
			if (!P) return false;
			OutAt = OakFront(*P, 150.f, OutYaw);
			return true;
		}
		if (Town == ETown::Steele)
		{
			if (Kind.Equals(TEXT("runt"), ESearchCase::IgnoreCase)) return SteeleSpot(7919u * uint32(Idx + 1) + 101u, OutAt, OutYaw);   // (a runt's nook about the camp, 2026-11-28)
			const JeebSteele::FPlot* P = JeebSteele::FindPlot(*FString::Printf(TEXT("House%d"), Idx));
			if (!P) return false;
			OutAt = JeebSteele::DoorSpot(*P, 150.f, &OutYaw);
			return true;
		}
		if (Town == ETown::Silver)
		{
			// (a house plot Id, "Home3"; or "goblin N": a goblin's nook somewhere round the plaza)
			if (Kind.Equals(TEXT("goblin"), ESearchCase::IgnoreCase)) return SilverSpot(TEXT("plaza"), 7919u * uint32(Idx + 1), OutAt, OutYaw);
			const JeebSilver::FPlot* P = JeebSilver::FindPlot(Spec.TrimStartAndEnd());
			if (!P) return false;
			OutAt = JeebSilver::DoorSpot(*P, 150.f, &OutYaw);
			return true;
		}
		if (Town == ETown::SilverRoad || Town == ETown::SteeleRoad)
		{
			// (a roadside house by its kind and number on that road: "wizard 2", "knight 1", "troll 3", "oakhill 4"; RoadHouses.h, 2026-11-28)
			const FString Kd = Kind.ToLower();
			const JeebRoad::EKind K = Kd == TEXT("wizard") ? JeebRoad::Wizard : Kd == TEXT("troll") ? JeebRoad::Troll : Kd == TEXT("oakhill") ? JeebRoad::OakHill : JeebRoad::Knight;
			const JeebRoad::FHouse* H = JeebRoad::Find(Town == ETown::SilverRoad ? 0 : 1, K, Idx);
			if (!H) return false;
			OutAt = JeebRoad::DoorSpot(*H, 150.f, &OutYaw);
			return true;
		}
		return false;
	}

	ANpc* FindByName(UWorld* W, const FString& Name)
	{
		for (TActorIterator<ANpc> It(W); It; ++It)
		{
			const FString N = It->GetNpcName();
			if (N.Equals(Name, ESearchCase::IgnoreCase) || N.StartsWith(Name + TEXT(","), ESearchCase::IgnoreCase)) return *It;
		}
		return nullptr;
	}

	uint32 Seed(const FString& S) { return GetTypeHash(S) * 2654435761u; }
	float Hash01(uint32 S, int32 K) { const uint32 H = (S >> ((K * 5) % 29)) ^ (S * uint32(2 * K + 7)) ^ (uint32(K) * 2246822519u); return float((H ^ (H >> 13)) % 1000u) / 1000.f; }

	// ---------------------------------------------------------------------------------------------- Chatter.csv (2026-12-09)
	// One exchange: speakers A, B, C and their lines in turn, each shown for a time by its length
	struct FExchange { FString Town, Kind; int32 Speakers = 0; TArray<uint8> Who; TArray<FString> Text; TArray<float> Show; float Len = 0.f; };
	const TArray<FExchange>& Chatter()
	{
		static TArray<FExchange> All;
		static bool bLoaded = false;
		if (bLoaded) return All;
		bLoaded = true;
		FSheet Sh;
		if (!Sh.Load(TEXT("Chatter.csv"))) return All;
		for (int32 r = 0; r < Sh.Rows.Num(); ++r)
		{
			FExchange E; E.Town = Squash(Sh.S(r, TEXT("Town"))); E.Kind = Squash(Sh.S(r, TEXT("Kind")));
			TArray<FString> Parts; Sh.S(r, TEXT("Lines")).ParseIntoArray(Parts, TEXT("|"));
			int32 MaxW = -1;
			for (FString L : Parts)
			{
				L.TrimStartAndEndInline();
				if (L.Len() < 3 || L[1] != TEXT(':')) continue;
				const int32 W = int32(FChar::ToUpper(L[0])) - int32(TEXT('A'));
				if (W < 0 || W > 2) continue;
				const FString Tx = L.Mid(2).TrimStartAndEnd();
				E.Who.Add(uint8(W)); E.Text.Add(Tx); E.Show.Add(FMath::Clamp(1.8f + 0.055f * Tx.Len(), 2.8f, 6.5f));
				MaxW = FMath::Max(MaxW, W);
			}
			if (E.Text.Num() == 0) continue;
			E.Speakers = MaxW + 1;
			E.Len = 1.2f; for (float S : E.Show) E.Len += S + 0.5f;
			All.Add(E);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFE chatter: %d exchanges"), All.Num());
		return All;
	}
	// The exchanges for a town ("silverpoint", "oakhill", "steelecreek", "road"), a kind of people ("wizard", "goblin", "human+troll" ...) and
	// a number of speakers: those written for them (and the any-town any-kind ones), else the kind's from any town, else the any ones
	TArray<int32> ChatPool(const FString& Town, const FString& Kind, int32 N)
	{
		const TArray<FExchange>& C = Chatter();
		TArray<int32> Own, KindOnly, Any;
		for (int32 i = 0; i < C.Num(); ++i)
		{
			const FExchange& E = C[i];
			if (E.Speakers != N) continue;
			const bool bAnyAny = E.Town == TEXT("any") && E.Kind == TEXT("any");
			const bool bTown = E.Town == Town || E.Town == TEXT("any"), bKind = E.Kind == Kind || E.Kind == TEXT("any");
			if (bAnyAny) Any.Add(i);
			else if (bTown && bKind) Own.Add(i);
			else if (E.Kind == Kind) KindOnly.Add(i);
		}
		if (Own.Num() > 0) { Own.Append(Any); return Own; }
		if (KindOnly.Num() > 0) { KindOnly.Append(Any); return KindOnly; }
		return Any;
	}
	// (2026-12-09) each keeper's spot as first found, by name: planned again (jeeb.Life.*), they keep it
	TMap<FString, FPlace> GKeeperAt;
	// The name to call someone by in a line: the part before a comma, its first word (two with a title: "Old Tam", "Mother Agnes")
	FString ShortName(const FString& Full)
	{
		FString N = Full; FString L, R;
		if (N.Split(TEXT(","), &L, &R)) N = L;
		TArray<FString> W; N.ParseIntoArrayWS(W);
		if (W.Num() == 0) return N;
		static const TCHAR* Titles[] = { TEXT("Old"), TEXT("Mother"), TEXT("Elder"), TEXT("Sir"), TEXT("Master"), TEXT("Madame"), TEXT("Archmage"), TEXT("Mayor"), TEXT("Chieftain"), TEXT("Brother"), TEXT("Dame") };
		for (const TCHAR* T : Titles) if (W[0] == T && W.Num() > 1) return W[0] + TEXT(" ") + W[1];
		return W[0];
	}
}

// (2026-12-09) the live switches; both plan the townsfolk again on THIS machine only (test and taste: others keep the shared plan)
static TAutoConsoleVariable<int32> CVarLifeLively(TEXT("jeeb.Life.Lively"), 1,
	TEXT("1: townsfolk walk errands and hold planned conversations all day and night, keepers fidget (2026-12-09). 0: the old rounds (doorstep waits, night at home). This machine only: re-plans at once."));
static TAutoConsoleVariable<float> CVarLifeChat(TEXT("jeeb.Life.Chat"), -1.f,
	TEXT("Seconds between one person's conversations (about). -1: Tuning.ini [Life] ChatEvery (100). 0: no conversations. This machine only: re-plans at once."));

namespace JeebLife
{
	bool MeetLine(const FMeet& M, double Time, int32& OutSpeaker, FString& OutLine, float& OutFade)
	{
		OutSpeaker = -1; OutFade = 0.f;
		const int32 N = M.Members.Num();
		if (M.Pool.Num() == 0 || M.Period <= 0.f || N < 2) return false;
		const double Rel = Time - double(M.AbsT0);
		const double Cyc = FMath::FloorToDouble(Rel / double(M.Period));
		const float In = float(Rel - Cyc * double(M.Period));
		if (In >= M.Dur) return false;
		const TArray<FExchange>& C = Chatter();
		const int64 CI = int64(Cyc);
		const int32 PN = M.Pool.Num();
		const int32 Pick = M.Pool[int32((((CI + M.Ordinal) % PN) + PN) % PN)];   // (a different exchange each time round, all of the pool before any repeats)
		if (!C.IsValidIndex(Pick)) return false;
		const FExchange& E = C[Pick];
		const float Slack = FMath::Max(0.f, M.Dur - 2.f - E.Len);
		const float Gap = 0.5f + FMath::Min(Slack / float(FMath::Max(1, E.Text.Num())), 2.f);
		const int32 Rot = int32(((CI % N) + N) % N);   // (who says A's lines turns round too)
		float T = 1.2f;
		for (int32 i = 0; i < E.Text.Num(); ++i)
		{
			if (In >= T && In < T + E.Show[i])
			{
				const int32 Me = (int32(E.Who[i]) + Rot) % N;
				int32 YouW = -1;
				for (int32 j = i + 1; j < E.Text.Num() && YouW < 0; ++j) if (E.Who[j] != E.Who[i]) YouW = E.Who[j];
				for (int32 j = i - 1; j >= 0 && YouW < 0; --j) if (E.Who[j] != E.Who[i]) YouW = E.Who[j];
				const int32 You = YouW >= 0 ? (YouW + Rot) % N : (Me + 1) % N;
				OutSpeaker = Me;
				OutLine = E.Text[i];
				if (M.Short.IsValidIndex(Me)) OutLine.ReplaceInline(TEXT("{me}"), *M.Short[Me]);
				if (M.Short.IsValidIndex(You)) OutLine.ReplaceInline(TEXT("{you}"), *M.Short[You]);
				OutFade = FMath::Clamp(FMath::Min(In - T, T + E.Show[i] - In) / 0.25f, 0.f, 1.f);
				return true;
			}
			T += E.Show[i] + Gap;
		}
		return false;
	}

	FString WildLine(uint32 N)
	{
		static const TArray<int32> Pool = ChatPool(TEXT("any"), TEXT("wild"), 1);
		if (Pool.Num() == 0) return FString();
		const TArray<FExchange>& C = Chatter();
		return C[Pool[N % uint32(Pool.Num())]].Text[0];
	}

	FString KindLine(const TCHAR* Kind, uint32 N)
	{
		static TMap<FString, TArray<int32>> Pools;
		TArray<int32>* Pool = Pools.Find(Kind);
		if (!Pool)
		{
			TArray<int32> P;
			const TArray<FExchange>& C = Chatter();
			for (int32 i = 0; i < C.Num(); ++i) if (C[i].Speakers == 1 && C[i].Kind == Kind && C[i].Text.Num() > 0) P.Add(i);
			Pool = &Pools.Add(Kind, MoveTemp(P));
		}
		if (Pool->Num() == 0) return FString();
		return Chatter()[(*Pool)[N % uint32(Pool->Num())]].Text[0];
	}
}

// ======================================================================================================== ATownLife
ATownLife::ATownLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	bReplicates = false;
}

void ATownLife::BeginPlay()
{
	Super::BeginPlay();
	// (built half a second in, on every machine: the physics scene only answers traces and overlaps for the towns' and props' solids
	// a frame or more after they are made, and the routes and the keepers' spots behind the counters need them)
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, this, &ATownLife::Build, 0.5f, false);
}

void ATownLife::Build()
{
	UWorld* W = GetWorld();
	if (!W) return;
	// (agent worldload, 2026-12-11) a player's machine building its world over frames: wait until it is whole and its physics has run
	// again, as a world server's has half a second after its one-frame build (the routes need every solid of the world)
	if (AKnightGameState::WorldLoading(this)) { FTimerHandle H; GetWorldTimerManager().SetTimer(H, this, &ATownLife::Build, 0.5f, false); return; }
	const double T0 = FPlatformTime::Seconds();
	FWalkMap Map; Map.W = W;
#if !UE_BUILD_SHIPPING
	Map.bSerial = FParse::Param(FCommandLine::Get(), TEXT("LifeSerialMap"));
#endif
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	uint32 Hash = 0;
	auto HashPt = [&](const FVector2D& P) { Hash = HashCombine(Hash, GetTypeHash(FIntPoint(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y)))); };
	TSet<ANpc*> Done;
	FString Report;
	// (2026-12-09) lively rounds (jeeb.Life.Lively, this machine) and how often people chat (jeeb.Life.Chat, else Tuning.ini [Life] ChatEvery)
	const bool bLively = CVarLifeLively.GetValueOnGameThread() != 0;
	const float ChatEvery = CVarLifeChat.GetValueOnGameThread() >= 0.f ? CVarLifeChat.GetValueOnGameThread() : JeebTune::V().ChatEvery;
	BuiltLively = CVarLifeLively.GetValueOnGameThread(); BuiltChat = ChatEvery;
	if (!bBuilt) GKeeperAt.Reset();
	TMap<ANpc*, FString> Cat;   // (the standing-share log: what kind of person, in which town)
	static const TCHAR* TownNames[] = { TEXT("?"), TEXT("Oak Hill"), TEXT("Steele Creek"), TEXT("Silver Point"), TEXT("Silver Road"), TEXT("Steele Road") };

	// A keeper's round: their spot behind the counter (or in the doorway), facing the customers; now and then a step along the
	// counter and back (if there is room), never far
	auto KeeperRound = [&](ANpc* N, const FVector2D& K, float Yaw, bool bStall, float StandOn, const FString& CatName)   // (StandOn >= 0: a goblin banker or a keeper in a room: no steps, and on a counter top or floor when > 0)
	{
		TSharedPtr<FRound> R = MakeShared<FRound>();
		R->Speed = 70.f; R->Anchor = K; R->Label = N->GetNpcName();
		const uint32 S = Seed(R->Label);
		const float Step = bStall ? 110.f : 70.f;
		FVector2D Side = Dir2(Yaw + 90.f) * Step * ((S & 1) ? 1.f : -1.f);
		if (!Map.SolidFree(K + Side, 26.f)) Side = -Side;
		const bool bStep = StandOn < 0.f && Map.SolidFree(K + Side, 26.f);
		FBuilder B(*R, K, Yaw);
		Cat.Add(N, CatName);
		if (bLively)
		{
			// (2026-12-09) never long still: a look along the street, a step along the counter, a turn to the shelves behind them, a step out
			// of a doorway to look about; every stay under 11 s. Keepers on a counter top or a room's floor only turn (they stay behind it).
			const float Sg = (S & 2) ? 1.f : -1.f;
			B.Stay(6.f + 4.f * Hash01(S, 1), Yaw);
			B.Stay(2.5f + 1.5f * Hash01(S, 4), Yaw + 35.f * Sg);
			if (bStep) { B.WalkTo(K + Side); B.Stay(4.f + 3.f * Hash01(S, 2), Yaw); }
			B.Stay(3.f + 2.f * Hash01(S, 5), Yaw + 155.f * Sg);   // (the shelves or the room behind)
			B.Stay(5.f + 3.f * Hash01(S, 6), Yaw);
			if (bStep) { B.WalkTo(K); B.Stay(4.f + 3.f * Hash01(S, 7), Yaw - 30.f * Sg); }
			const FVector2D Out = K + Dir2(Yaw) * 130.f;
			if (!bStall && StandOn < 0.f && Map.LineFree(K, Out) && Map.SolidFree(Out, 26.f))
			{
				B.WalkTo(Out); B.Stay(3.f + 2.f * Hash01(S, 8), Yaw + 50.f * Sg); B.Stay(2.5f + 2.f * Hash01(S, 9), Yaw - 45.f * Sg);
				B.WalkTo(K); R->Roam = 130.f;
			}
			else B.Stay(3.f + 2.f * Hash01(S, 8), Yaw - 40.f * Sg);
			B.Turn(Yaw);
			B.Stay(4.f + 3.f * Hash01(S, 10), Yaw);
		}
		else
		{
			B.Stay(35.f + 25.f * Hash01(S, 1), Yaw);
			if (bStep) { B.WalkTo(K + Side); B.Stay(14.f + 10.f * Hash01(S, 2), Yaw); B.WalkTo(K); }
		}
		B.Finish(0.f);
		R->Roam = FMath::Max(R->Roam, bStep ? Step : 0.f);
		R->Offset = 97.f * Hash01(S, 3);
		N->SetStandRaise(FMath::Max(StandOn, 0.f));
		N->SetRound(R);
		Done.Add(N);
		HashPt(K);
		Report += FString::Printf(TEXT("\n  keeper %s at %.0f,%.0f facing %.0f%s"), *R->Label, K.X, K.Y, Yaw, bStep ? TEXT("") : TEXT(" (no room for a step)"));
	};
	// A keeper's spot: inside an open stall, behind its counter (70 cm in from the front), or on a building's doorstep (45 cm out),
	// stepping out until a person fits there
	auto KeeperSpot = [&](ETown Town, const FString& Place, FPlace& Out) -> bool
	{
		const FPlace Probe = Front(Town, Place, 0.f);
		if (!Probe.bOk) return false;
		// (2026-12-06, Docs/InteriorsPlan.md phase 2) a shop with a step-through room: its keeper stands inside it, behind the room's counter
		// (its KEEPER row), on the room's floor high over the street. Trading still goes by NearTrader's flat distance to the keeper.
		if (Town == ETown::OakHill || Town == ETown::Silver || Town == ETown::Steele)   // (2026-12-06: the wizard and troll shops with rooms too; their rooms are named SP_<Place> and SC_<Place>)
		{
			FVector KW; float KY = 0.f;
			if (AHouseInterior::KeeperSpot(Map.W, Town == ETown::Silver ? TEXT("SP_") + Place : Town == ETown::Steele ? TEXT("SC_") + Place : Place, KW, KY))
			{
				Out = Probe; Out.At = FVector2D(KW); Out.Yaw = KY; Out.bStall = false; Out.bRoom = true;
				Out.TopZ = KW.Z - JeebLife::DrawnGround(KW.X, KW.Y);
				UE_LOG(LogTemp, Log, TEXT("JEEBLIFE keeper of %s inside its room at %s facing %.0f (%.0f cm over the street)"), *Place, *KW.ToCompactString(), KY, Out.TopZ);
				return true;
			}
		}
		static const float StallOuts[] = { -70.f, -45.f, -100.f, -130.f, -20.f, 40.f };
		static const float DoorOuts[] = { 45.f, 70.f, 95.f, 120.f };
		const bool bSmithy = Town == ETown::Steele && Squash(Place) == TEXT("smithy");
		TArray<float> Outs;
		if (!bSmithy && Probe.bStall)
		{
			// (a stall: walk in from the customers' side; once past the counter (a solid top), the first spot a person fits)
			// (vertical line traces, three abreast: a town's own mesh answers traces, not overlaps)
			auto Top = [&](const FVector2D& At, const FVector2D& Across) -> float
			{
				float Best = -1.f;
				for (int32 k = -1; k <= 1; ++k)
				{
					const FVector2D Q2 = At + Across * (22.f * k);
					const float G = JeebLife::DrawnGround(Q2.X, Q2.Y);
					FHitResult H;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(TownLifeCounter), true);
					if (Map.W->LineTraceSingleByObjectType(H, FVector(Q2.X, Q2.Y, G + 150.f), FVector(Q2.X, Q2.Y, G + 35.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
						Best = FMath::Max(Best, float(H.ImpactPoint.Z) - G);
				}
				return Best;
			};
			FString Prof;
			bool bPast = false;
			float FirstTop = 1.0e6f, LastTop = 1.0e6f; bool bTall = false;   // (where the counter starts and ends, cm from the front)
			for (float O = 90.f; O >= -320.f; O -= 15.f)
			{
				const FPlace P = Front(Town, Place, O);
				if (!P.bOk) break;
				const float H = Top(P.At, Dir2(P.Yaw + 90.f));
				Prof += FString::Printf(TEXT(" %.0f:%.0f"), O, H);
				if (H > 0.f) { bPast = true; if (FirstTop > 1.0e5f) FirstTop = O; if (H >= 100.f) bTall = true; else if (!bTall) LastTop = O; }
				else if (bPast && Top(Front(Town, Place, O - 20.f).At, Dir2(P.Yaw + 90.f)) < 0.f)
				{
					Out = Front(Town, Place, O - 20.f);
					UE_LOG(LogTemp, Log, TEXT("JEEBLIFE counter %s: keeper %.0f cm in (tops%s)"), *Place, -(O - 20.f), *Prof);
					return true;
				}
			}
			// (none clear behind it, and the counter is a low table well inside the stall (the potion stall): beside the table, inside the
			// stall, facing out the same way)
			if (FirstTop < -60.f && FirstTop > -1.0e5f)
			{
				const float Mid = (FirstTop + (LastTop > 1.0e5f ? FirstTop : LastTop)) * 0.5f;
				const FPlace C = Front(Town, Place, Mid);
				const FVector2D Across = Dir2(C.Yaw + 90.f);
				for (float D = 60.f; D <= 520.f; D += 30.f)
					for (float Sd : { 1.f, -1.f })
					{
						const FVector2D At = C.At + Across * (D * Sd);
						if (Top(At, Dir2(C.Yaw)) < 0.f && Map.SolidFree(At, 26.f))
						{
							Out = C; Out.At = At;
							UE_LOG(LogTemp, Log, TEXT("JEEBLIFE counter %s: keeper beside the table, %.0f cm in, %.0f cm to the side (tops%s)"), *Place, -Mid, D * Sd, *Prof);
							return true;
						}
					}
			}
			// (2026-12-09, owner: "place the goblin behind the desk at the oak hill bank") behind a tall counter, a lower level floor (a raised
			// stall floor) at least 25 cm under the counter's top for 45 cm on, with nothing over it up to 2 m: the keeper stands ON it, 40 cm past
			// where it starts, behind the counter and seen over it, instead of on the counter top
			{
				TArray<float> Os, Hs;
				for (float O = 90.f; O >= -320.f; O -= 15.f) { const FPlace P = Front(Town, Place, O); if (!P.bOk) break; Os.Add(O); Hs.Add(Top(P.At, Dir2(P.Yaw + 90.f))); }
				float CounterTop = -1.f; int32 i = 0;
				for (; i < Hs.Num() && Hs[i] <= 0.f; ++i) {}
				for (; i < Hs.Num() && Hs[i] >= 95.f; ++i) CounterTop = FMath::Max(CounterTop, Hs[i]);
				if (CounterTop > 0.f && i + 3 < Hs.Num() && Hs[i] > 20.f && Hs[i] < CounterTop - 25.f && FMath::Abs(Hs[i + 1] - Hs[i]) < 6.f && FMath::Abs(Hs[i + 2] - Hs[i]) < 6.f && FMath::Abs(Hs[i + 3] - Hs[i]) < 6.f)
				{
					const FPlace F = Front(Town, Place, Os[i] - 40.f);
					const float G = JeebLife::DrawnGround(F.At.X, F.At.Y);
					FHitResult H;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(TownLifeStallFloor), true);
					const bool bRoof = Map.W->SweepSingleByObjectType(H, FVector(F.At.X, F.At.Y, G + Hs[i] + 200.f), FVector(F.At.X, F.At.Y, G + Hs[i] + 20.f), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(18.f), Q);
					if (F.bOk && !bRoof)
					{
						Out = F; Out.TopZ = Hs[i]; Out.bRoom = true;   // (stands on that floor, like a keeper in a room)
						UE_LOG(LogTemp, Log, TEXT("JEEBLIFE counter %s: keeper behind the counter (top %.0f cm) on the stall's floor %.0f cm up, %.0f cm in (tops%s)"), *Place, CounterTop, Hs[i], -(Os[i] - 40.f), *Prof);
						return true;
					}
					UE_LOG(LogTemp, Log, TEXT("JEEBLIFE counter %s: a floor behind the counter at %.0f cm but something over it (%s)"), *Place, Hs[i], H.GetActor() ? *H.GetActor()->GetName() : TEXT("?"));
				}
			}
			// (none clear behind it: the bank stall's counter is one deep solid box, the potion stall has shelves right behind its low
			// table; 70 cm in reads right for both: behind the bank's counter, at the front of the potion table)
			Out = Front(Town, Place, -70.f);
			// (2026-12-06: the counter's top measured at that spot, highest of three traces (the little gold tray at the spot); a goblin banker stands ON it)
			if (Out.bOk)
			{
				float Lo = 1.0e6f;
				for (int32 k = -1; k <= 1; ++k)
				{
					const FVector2D Q2 = Out.At + Dir2(Out.Yaw + 90.f) * (22.f * k);
					const float G = JeebLife::DrawnGround(Q2.X, Q2.Y);
					FHitResult H;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(TownLifeCounterTop), true);
					if (Map.W->LineTraceSingleByObjectType(H, FVector(Q2.X, Q2.Y, G + 220.f), FVector(Q2.X, Q2.Y, G + 35.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
						Lo = FMath::Max(Lo < 1.0e5f ? Lo : 0.f, float(H.ImpactPoint.Z) - G);
				}
				if (Lo < 1.0e5f) Out.TopZ = Lo;
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBLIFE counter %s: none clear behind it, keeper 70 cm in, counter top %.0f cm (tops%s)"), *Place, Out.TopZ, *Prof);
			return Out.bOk;
		}
		if (bSmithy) Outs = { 380.f, 340.f, 420.f };   // (Steele Creek's smith at his anvil in the forge yard, as SteeleCreekTown.cpp places it)
		else if (Probe.bStall) Outs = TArray<float>(StallOuts, UE_ARRAY_COUNT(StallOuts));
		else Outs = TArray<float>(DoorOuts, UE_ARRAY_COUNT(DoorOuts));
		for (float O : Outs)
		{
			const FPlace P = Front(Town, Place, O);
			if (P.bOk && Map.SolidFree(P.At, 26.f)) { Out = P; return true; }
		}
		Out = Front(Town, Place, Outs[0]);
		return Out.bOk;
	};

	// ------------------------------------------------------------------ Townsfolk.csv: keepers and the people with homes
	struct FFolk { ANpc* N; ETown Town; FVector2D Door; float DoorYaw; TArray<FPlace> Errands; TSharedPtr<FRound> R; float ArriveT = 0.f; int32 Pair = -1; int32 Side = 0; bool bGoblin = false;
		FString KindS, Short; };   // (2026-12-09: human, wizard, troll, goblin or runt; the name used in Chatter.csv lines)
	TArray<FFolk> Folk;
	FSheet Sheet;
	if (Sheet.Load(TEXT("Townsfolk.csv")))
		for (int32 r = 0; r < Sheet.Rows.Num(); ++r)
		{
			const FString Kind = Sheet.S(r, TEXT("Kind")).ToLower(), Name = Sheet.S(r, TEXT("Name"));
			const ETown Town = TownOf(Sheet.S(r, TEXT("Town")));
			if (Name.IsEmpty() || Town == ETown::None || !TownOn(Town)) continue;
			const FString Place = Sheet.S(r, TEXT("Place")), Model = Sheet.S(r, TEXT("Model")), FolkS = Sheet.S(r, TEXT("Folk")).ToLower(), Hello = Sheet.S(r, TEXT("Greeting"));
			FLinearColor Tint(-1.f, 0.f, 0.f);
			{
				TArray<FString> C; Sheet.S(r, TEXT("Tint")).ParseIntoArrayWS(C);
				if (C.Num() >= 3) Tint = FLinearColor(FCString::Atof(*C[0]), FCString::Atof(*C[1]), FCString::Atof(*C[2]));
			}
			const uint8 FolkK = FolkS == TEXT("troll") ? 1 : FolkS == TEXT("wizard") ? 2 : 0;
			ANpc* N = FindByName(W, Name);
			if (Kind == TEXT("keeper"))
			{
				FPlace K;
				if (const FPlace* Was = GKeeperAt.Find(Name)) K = *Was;   // (planned again: the same spot as the first time)
				else if (!KeeperSpot(Town, Place, K)) { UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE Townsfolk.csv: no place %s for %s"), *Place, *Name); continue; }
				// (never in someone already standing there: Pell, the quest giver at the smithy's counter; a step along the front, away from them)
				for (TActorIterator<ANpc> It(W); It && !K.bRoom && !GKeeperAt.Contains(Name); ++It)
				{
					if (*It == N || It->GetRound().IsValid()) continue;
					const FVector2D Off = K.At - It->PlacedAt;
					if (Off.SizeSquared() > FMath::Square(150.f)) continue;
					const FVector2D Along = Dir2(K.Yaw + 90.f);
					const float S = FVector2D::DotProduct(Off, Along) >= 0.f ? 1.f : -1.f;
					const FVector2D Moved = It->PlacedAt + Along * (S * 160.f) + Dir2(K.Yaw) * FVector2D::DotProduct(Off, Dir2(K.Yaw));
					UE_LOG(LogTemp, Log, TEXT("JEEBLIFE keeper %s stands %.0f cm along the front, clear of %s"), *Name, FVector2D::Distance(Moved, K.At), *It->GetNpcName());
					K.At = Moved;
					break;
				}
				if (!N)
				{
					// (Silver Point's keepers, 2026-11-26: they mind their shops and talk; what the shops sell is set up elsewhere)
					const ENpcRole KRole = Town == ETown::Silver || (Town == ETown::Steele && K.Shop == 255) ? ENpcRole::Townsfolk : K.Shop == uint8(JeebOakHill::EShop::Smith) ? ENpcRole::Blacksmith : K.Shop == uint8(JeebOakHill::EShop::Bank) ? ENpcRole::Banker : ENpcRole::Shopkeeper;
					N = W->SpawnActor<ANpc>(FVector(K.At.X, K.At.Y, DrawnGround(K.At.X, K.At.Y) + 92.f), FRotator(0.f, K.Yaw, 0.f), SP);
					if (!N) continue;
					N->SetFolk(FolkK, Name, Hello);
					if (!Model.IsEmpty()) N->SetLookHint(Model, Tint);
					N->Setup(KRole);
				}
				else if (!Model.IsEmpty() && !bBuilt) { N->SetLookHint(Model, Tint); N->RebuildBody(); }
				GKeeperAt.Add(Name, K);
				const bool bGoblinBank = Model.Equals(TEXT("Goblin"), ESearchCase::IgnoreCase) && N->GetRole() == ENpcRole::Banker;
				KeeperRound(N, K.At, K.Yaw, K.bStall, K.bRoom || bGoblinBank ? K.TopZ : -1.f, FString(TownNames[int32(Town)]) + TEXT(" keepers"));   // (a keeper in a step-through room stands on its floor, high over the street)
				continue;
			}
			if (Kind != TEXT("folk")) continue;
			FFolk F; F.Town = Town;
			if (!Home(Town, Place, W, F.Door, F.DoorYaw)) { UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE Townsfolk.csv: no home %s for %s"), *Place, *Name); continue; }
			if (!N)
			{
				N = W->SpawnActor<ANpc>(FVector(F.Door.X, F.Door.Y, DrawnGround(F.Door.X, F.Door.Y) + 92.f), FRotator(0.f, F.DoorYaw, 0.f), SP);
				if (!N) continue;
				N->SetFolk(FolkK, Name, Hello);
				N->SetLookHint(Model.IsEmpty() ? FString(TEXT("Townsman")) : Model, Tint);
				N->Setup(ENpcRole::Townsfolk);
			}
			else if (!Model.IsEmpty() && !bBuilt) { N->SetLookHint(Model, Tint); N->RebuildBody(); }
			F.N = N;
			{
				const FString Md = Model.ToLower();
				const uint8 Fk = Model.IsEmpty() ? N->GetFolk() : FolkK;
				F.KindS = (Md == TEXT("wizard") || Md == TEXT("witch") || (Md.IsEmpty() && Fk == 2)) ? TEXT("wizard") : Md == TEXT("goblin") ? TEXT("goblin") : Md == TEXT("trollrunt") ? TEXT("runt")
					: (Md.StartsWith(TEXT("troll")) || (Md.IsEmpty() && Fk == 1)) ? TEXT("troll") : TEXT("human");
				F.Short = ShortName(Name);
			}
			F.bGoblin = Model.Equals(TEXT("Goblin"), ESearchCase::IgnoreCase) || Model.Equals(TEXT("TrollRunt"), ESearchCase::IgnoreCase);   // (and the troll town's runts, 2026-11-28)   // (Silver Point's goblins scurry: 2026-11-26)
			TArray<FString> Es; Sheet.S(r, TEXT("Errands")).ParseIntoArrayWS(Es);
			for (int32 k = 0; k < Es.Num(); ++k)
			{
				const FString& E = Es[k];
				const FPlace P = Errand(Town, E, Town == ETown::Silver || F.bGoblin ? Seed(Name) + 7919u * uint32(k) : Seed(Name), W);   // (Silver Point: each errand its own spot, 2026-11-26)
				if (P.bOk) F.Errands.Add(P);
				else UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE Townsfolk.csv: %s has no errand %s here"), *Name, *E);
			}
			Folk.Add(F);
		}

	if (!bLively)
	{
	// Pairs: the first two (then the next two) of a town with the same first errand meet there, standing 1.4 m apart
	for (int32 i = 0; i < Folk.Num(); ++i)
	{
		if (Folk[i].Pair >= 0 || Folk[i].Errands.Num() == 0) continue;
		for (int32 j = i + 1; j < Folk.Num(); ++j)
			if (Folk[j].Pair < 0 && Folk[j].Town == Folk[i].Town && Folk[j].Errands.Num() > 0 && FVector2D::Distance(Folk[j].Errands[0].At, Folk[i].Errands[0].At) < 50.f)
			{
				Folk[i].Pair = j; Folk[j].Pair = i; Folk[i].Side = -1; Folk[j].Side = 1;
				break;
			}
	}

	// Their rounds: the doorstep, a potter round the yard, the errands, home. Every round in a town lasts as long as the longest, so
	// partners arrive at their meeting together
	TMap<uint8, float> TownPeriod;
	for (FFolk& F : Folk)
	{
		TSharedPtr<FRound> R = MakeShared<FRound>();
		R->Speed = F.bGoblin ? 330.f : 95.f; R->bNightHome = true; R->Label = F.N->GetNpcName(); R->Anchor = F.Door;
		const uint32 S = Seed(R->Label);
		FBuilder B(*R, F.Door, F.DoorYaw);
		TArray<FVector2D> Way;
		B.Stay(6.f + 8.f * Hash01(S, 1), F.DoorYaw);
		// the yard: up to two spots beside the door along the house's front, a little out
		const FVector2D Fwd = Dir2(F.DoorYaw), Right = Dir2(F.DoorYaw + 90.f);
		int32 Yards = 0;
		for (int32 k = 0; k < 4 && Yards < 2; ++k)
		{
			const float Sd = ((k + (S & 1)) % 2 == 0) ? 1.f : -1.f;
			const FVector2D Y = F.Door + Right * Sd * (k < 2 ? 280.f : 180.f) + Fwd * (k < 2 ? 70.f : 220.f);
			if (!Map.LineFree(B.Pos, Y)) continue;
			B.WalkTo(Y);
			B.Stay(8.f + 7.f * Hash01(S, 2 + k), F.DoorYaw + Sd * (50.f + 30.f * Hash01(S, 6 + k)));
			++Yards;
		}
		if (Yards > 0) { Map.Route(B.Pos, F.Door, Way); B.Path(Way); B.Stay(3.f, F.DoorYaw); }
		for (int32 e = 0; e < F.Errands.Num() && e < (F.bGoblin ? 10 : 2); ++e)   // (goblins dash about: up to ten stops, 2026-11-26)
		{
			FPlace E = F.Errands[e];
			const bool bMeet = e == 0 && F.Pair >= 0;
			if (bMeet) E.At += Dir2(E.Yaw + 90.f) * 70.f * F.Side;
			Map.Route(B.Pos, E.At, Way);
			B.Path(Way);
			if (bMeet) F.ArriveT = B.T;
			B.Stay(bMeet ? 38.f : F.bGoblin ? 2.f + 4.f * Hash01(S, 8 + e) : 16.f + 10.f * Hash01(S, 8 + e), E.Yaw, bMeet);
		}
		Map.Route(B.Pos, F.Door, Way);
		B.Path(Way);
		F.R = R;
		float& P = TownPeriod.FindOrAdd(uint8(F.Town));
		P = FMath::Max(P, B.T);
		R->Roam = 0.f;
		for (const FSeg& Sg : R->Segs) R->Roam = FMath::Max(R->Roam, float(FVector2D::Distance(Sg.A, F.Door)));
	}
	// (the final turn and stay at the door, by hand: the same sums as FBuilder::Finish, to the town's period)
	for (FFolk& F : Folk)
	{
		FRound& R = *F.R;
		const float Period = FMath::Max(300.f, FMath::CeilToFloat((TownPeriod.FindRef(uint8(F.Town)) + 25.f) / 10.f) * 10.f);
		const float End = R.Segs.Num() ? R.Segs.Last().T0 + R.Segs.Last().Dur : 0.f;
		const float LastYaw = R.Segs.Num() ? (R.Segs.Last().Kind == ESeg::Turn ? R.Segs.Last().YawB : R.Segs.Last().YawA) : F.DoorYaw;
		float T = End;
		const float D = FMath::Abs(FMath::FindDeltaAngleDegrees(LastYaw, F.DoorYaw));
		if (D > 8.f) { FSeg S; S.Kind = ESeg::Turn; S.A = S.B = F.Door; S.YawA = LastYaw; S.YawB = F.DoorYaw; S.T0 = T; S.Dur = D / 140.f + 0.15f; R.Segs.Add(S); T += S.Dur; }
		if (Period > T + 0.05f) { FSeg S; S.Kind = ESeg::Stay; S.A = S.B = F.Door; S.YawA = S.YawB = F.DoorYaw; S.T0 = T; S.Dur = Period - T; R.Segs.Add(S); T = Period; }
		R.Period = FMath::Max(T, Period);
		R.Offset = R.Period * Hash01(Seed(R.Label), 4);
	}
	// partners' clocks: both arrive at their meeting at the same moment
	for (FFolk& F : Folk)
		if (F.Pair >= 0 && F.Side > 0)
		{
			FFolk& A = Folk[F.Pair];
			F.R->Offset = FMath::Fmod(A.R->Offset + F.ArriveT - A.ArriveT + 4.f * F.R->Period, F.R->Period);
			F.R->Partner = A.R; A.R->Partner = F.R;
		}
	}
	else
	{
		// ---- (2026-12-09) lively rounds: every round in a town lasts one period; the conversations are planned first (who, where, when),
		// then each person's day is filled round them with errands and small tasks at real places; no long waits, no night on the doorstep
		const float P = 480.f;
		auto TownKey = [](ETown T) { return T == ETown::OakHill ? FString(TEXT("oakhill")) : T == ETown::Steele ? FString(TEXT("steelecreek")) : T == ETown::Silver ? FString(TEXT("silverpoint")) : FString(TEXT("road")); };
		auto StandFree = [&](const FVector2D& Q) { return !FWalkMap::OnBuildings(Q) && !FWalkMap::Wet(Q) && Map.SolidFree(Q, 28.f); };
		auto TurnT = [](float From, float To) { const float D = FMath::Abs(FMath::FindDeltaAngleDegrees(From, To)); return D > 8.f ? D / 140.f + 0.15f : 0.f; };
		// the places a town's people go about, and where they stop to talk
		TMap<uint8, TArray<FPlace>> TownPlaces, TownMeets;
		auto MakePlaces = [&](ETown T)
		{
			if (TownPlaces.Contains(uint8(T))) return;
			TArray<FPlace> Pl, Mt;
			auto AddE = [&](TArray<FPlace>& To, const TCHAR* Name, uint32 Sd) { const FPlace E = Errand(T, Name, Sd, W); if (E.bOk && StandFree(E.At)) To.Add(E); };
			if (T == ETown::Silver)
			{
				for (uint32 k = 0; k < 8; ++k) AddE(Pl, TEXT("plaza"), 5003u + 977u * k);
				for (uint32 k = 0; k < 6; ++k) AddE(Pl, TEXT("street"), 6007u + 977u * k);
				for (const TCHAR* N : { TEXT("Tavern"), TEXT("Academy"), TEXT("TownHall"), TEXT("Store"), TEXT("Bank"), TEXT("PotionShop"), TEXT("Smith"), TEXT("WandShop"), TEXT("CrystalShop"), TEXT("PetShop"), TEXT("BroomShop") }) AddE(Pl, N, 11u);
				for (uint32 k = 0; k < 6; ++k) AddE(Mt, TEXT("plaza"), 8009u + 613u * k);
				for (uint32 k = 0; k < 3; ++k) AddE(Mt, TEXT("street"), 9011u + 613u * k);
				for (const TCHAR* N : { TEXT("Tavern"), TEXT("Academy"), TEXT("TownHall"), TEXT("Store") }) AddE(Mt, N, 12u);
			}
			else if (T == ETown::OakHill)
			{
				for (uint32 k = 0; k < 4; ++k) AddE(Pl, TEXT("oak"), 37u + 90u * k);
				for (const TCHAR* N : { TEXT("well"), TEXT("market"), TEXT("potions"), TEXT("store"), TEXT("bank"), TEXT("smith"), TEXT("church"), TEXT("townhall"), TEXT("garden") }) AddE(Pl, N, 3u);
				for (uint32 k = 0; k < 3; ++k) AddE(Mt, TEXT("oak"), 81u + 120u * k);
				for (const TCHAR* N : { TEXT("well"), TEXT("market"), TEXT("church"), TEXT("townhall") }) AddE(Mt, N, 4u);
			}
			else if (T == ETown::Steele)
			{
				for (const TCHAR* N : { TEXT("well"), TEXT("stall"), TEXT("store"), TEXT("bank"), TEXT("smithy"), TEXT("GreatHall"), TEXT("GrogHall"), TEXT("BoneCarver"), TEXT("Tanner"), TEXT("BrewHut"), TEXT("FightPit"), TEXT("Cairn") }) AddE(Pl, N, 5u);
				for (uint32 k = 0; k < 6; ++k) AddE(Pl, TEXT("camp"), 4001u + 733u * k);
				for (const TCHAR* N : { TEXT("well"), TEXT("GrogHall"), TEXT("FightPit"), TEXT("GreatHall"), TEXT("Cairn") }) AddE(Mt, N, 6u);
				for (uint32 k = 0; k < 4; ++k) AddE(Mt, TEXT("camp"), 7001u + 733u * k);
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBLIFE %s: %d places to go, %d to meet"), TownNames[int32(T)], Pl.Num(), Mt.Num());
			TownPlaces.Add(uint8(T), Pl); TownMeets.Add(uint8(T), Mt);
		};
		struct FAppt { float U = 0.f, D = 0.f; FVector2D At = FVector2D::ZeroVector; float Face = 0.f; TSharedPtr<FMeet> M; };
		const int32 NF = Folk.Num();
		TArray<TArray<FAppt>> Appts; Appts.SetNum(NF);
		TArray<float> Off; Off.SetNum(NF);
		TArray<TArray<FPlace>> Places; Places.SetNum(NF);
		for (int32 i = 0; i < NF; ++i)
		{
			FFolk& F = Folk[i];
			F.R = MakeShared<FRound>();
			F.R->Speed = F.bGoblin ? 330.f : 95.f; F.R->bNightHome = false; F.R->Label = F.N->GetNpcName(); F.R->Anchor = F.Door;
			const uint32 S = Seed(F.R->Label);
			Off[i] = P * Hash01(S, 4);
			MakePlaces(F.Town);
			TArray<FPlace>& L = Places[i];
			for (const FPlace& E : F.Errands) if (StandFree(E.At)) L.Add(E);   // (their own errands first)
			if (F.Town == ETown::SilverRoad || F.Town == ETown::SteeleRoad)
			{
				// (the roadside folk: about their own yard, out toward the road and back)
				const FVector2D Fwd = Dir2(F.DoorYaw), Right = Dir2(F.DoorYaw + 90.f);
				const FVector2D Ys[] = { F.Door + Right * 280.f + Fwd * 80.f, F.Door - Right * 280.f + Fwd * 80.f, F.Door + Fwd * 420.f, F.Door + Right * 180.f + Fwd * 250.f, F.Door - Right * 200.f + Fwd * 300.f, F.Door + Fwd * 650.f };
				for (int32 k = 0; k < 6; ++k)
					if (StandFree(Ys[k]) && Map.LineFree(F.Door, Ys[k])) { FPlace E; E.bOk = true; E.At = Ys[k]; E.Yaw = F.DoorYaw + (Hash01(S, 20 + k) - 0.5f) * 220.f; L.Add(E); }
			}
			else
			{
				TArray<FPlace> Extra = TownPlaces.FindRef(uint8(F.Town));
				FRandomStream Rs(int32(S & 0x7fffffff));
				for (int32 k = Extra.Num() - 1; k > 0; --k) Extra.Swap(k, Rs.RandRange(0, k));
				for (const FPlace& E : Extra) { bool bNear = false; for (const FPlace& O : L) if (FVector2D::DistSquared(O.At, E.At) < FMath::Square(150.f)) bNear = true; if (!bNear) L.Add(E); }
			}
		}
		// The meetings: in each town's group (by kind; the roads all together, with neighbours only), everyone about P / ChatEvery times
		// (goblins and runts half as often again), with whoever they have met least, at a gathering spot, at a time that fits everyone's day
		auto Est = [&](int32 i, const FVector2D& A, const FVector2D& B) { return 1.35f * float(FVector2D::Distance(A, B)) / Folk[i].R->Speed + 3.f; };
		auto Fits = [&](int32 i, float U, float D, const FVector2D& At) -> bool
		{
			const float Gap = Folk[i].bGoblin ? 6.f : 16.f;
			if (U < 0.f || U + D > P) return false;
			float PrevEnd = 6.f, NextStart = P; FVector2D PrevAt = Folk[i].Door, NextAt = Folk[i].Door; bool bHomeNext = true;
			for (const FAppt& X : Appts[i])
			{
				if (X.U < U + D && X.U + X.D > U) return false;
				if (X.U + X.D <= U && X.U + X.D > PrevEnd) { PrevEnd = X.U + X.D; PrevAt = X.At; }
				if (X.U >= U + D && X.U < NextStart) { NextStart = X.U; NextAt = X.At; bHomeNext = false; }
			}
			return U - PrevEnd >= Est(i, PrevAt, At) + Gap && NextStart - (U + D) >= Est(i, At, NextAt) + Gap + (bHomeNext ? 10.f : 0.f);
		};
		TMap<FString, TArray<int32>> Groups;
		for (int32 i = 0; i < NF; ++i)
		{
			const bool bRoad = Folk[i].Town == ETown::SilverRoad || Folk[i].Town == ETown::SteeleRoad;
			Groups.FindOrAdd(FString::Printf(TEXT("%d|%s"), int32(Folk[i].Town), bRoad ? TEXT("all") : *Folk[i].KindS)).Add(i);
		}
		Groups.KeySort(TLess<FString>());
		const int32 MeetsWanted = ChatEvery > 1.f ? FMath::Max(1, FMath::RoundToInt(P / ChatEvery)) : 0;
		TMap<FString, int32> PoolUse;
		int32 NMeets = 0, NTrios = 0;
		for (const TPair<FString, TArray<int32>>& G : Groups)
		{
			const TArray<int32>& Mem = G.Value;
			if (Mem.Num() < 2 || MeetsWanted == 0) continue;
			const ETown T = Folk[Mem[0]].Town;
			const bool bRoad = T == ETown::SilverRoad || T == ETown::SteeleRoad;
			const int32 Want = Folk[Mem[0]].bGoblin ? MeetsWanted + MeetsWanted / 2 : MeetsWanted;
			TArray<int32> Count; Count.Init(0, NF);
			TMap<int64, int32> Pairs;
			auto PairKey = [](int32 a, int32 b) { return int64(FMath::Min(a, b)) * 100000 + int64(FMath::Max(a, b)); };
			const uint32 GS = Seed(G.Key);
			for (int32 r = 0; r < Want; ++r)
				for (int32 ii = 0; ii < Mem.Num(); ++ii)
				{
					const int32 i = Mem[ii];
					if (Count[i] > r) continue;
					TArray<int32> Cand;
					for (int32 j : Mem) if (j != i && Count[j] <= r && (!bRoad || FVector2D::Distance(Folk[i].Door, Folk[j].Door) < 6000.f)) Cand.Add(j);
					Cand.Sort([&](int32 a, int32 b)
					{
						const int32 pa = Pairs.FindRef(PairKey(i, a)), pb = Pairs.FindRef(PairKey(i, b));
						if (pa != pb) return pa < pb;
						if (Count[a] != Count[b]) return Count[a] < Count[b];
						return Hash01(GS + uint32(i * 131 + a), r + 1) < Hash01(GS + uint32(i * 131 + b), r + 1);
					});
					bool bMade = false;
					for (int32 c = 0; c < FMath::Min(Cand.Num(), 4) && !bMade; ++c)
					{
						const uint32 MS = GS ^ (uint32(i) * 2654435761u) ^ (uint32(Cand[c]) * 40503u) ^ uint32(r * 7919 + 1);
						TArray<int32> Who = { i, Cand[c] };
						if (Hash01(MS, 3) < 0.3f) for (int32 k = c + 1; k < Cand.Num(); ++k) if (Count[Cand[k]] <= r) { Who.Add(Cand[k]); break; }   // (now and then three)
						TArray<int32> Pool; FString PoolKey;
						for (int32 Try = 0; Try < 2 && Pool.Num() == 0; ++Try)
						{
							if (Try == 1) { if (Who.Num() < 3) break; Who.SetNum(2); }
							TArray<FString> Ks; for (int32 x : Who) Ks.AddUnique(Folk[x].KindS);
							Ks.Sort();
							const FString KindKey = FString::Join(Ks, TEXT("+"));
							Pool = ChatPool(TownKey(T), KindKey, Who.Num());
							PoolKey = TownKey(T) + TEXT("|") + KindKey + TEXT("|") + FString::FromInt(Who.Num());
						}
						if (Pool.Num() == 0) continue;
						float MaxLen = 0.f; for (int32 e : Pool) MaxLen = FMath::Max(MaxLen, Chatter()[e].Len);
						const float D = FMath::Clamp(MaxLen + 1.5f, 12.f, 34.f);
						TArray<FPlace> Spots;
						if (bRoad) for (int32 x : Who) { FPlace E; E.bOk = true; E.At = Folk[x].Door + Dir2(Folk[x].DoorYaw) * 300.f; Spots.Add(E); }
						else Spots = TownMeets.FindRef(uint8(T));
						const int32 NS = Spots.Num();
						for (int32 sp = 0; sp < FMath::Min(NS, 6) && !bMade; ++sp)
						{
							const FVector2D Spot = Spots[(int32(MS % uint32(NS)) + sp) % NS].At;
							// where each stands: round the spot, facing it
							TArray<FVector2D> At; bool bOk = false;
							for (int32 a = 0; a < 8 && !bOk; ++a)
							{
								At.Reset(); bOk = true;
								const float A0 = 360.f * Hash01(MS, 5 + sp) + 45.f * a;
								for (int32 k = 0; k < Who.Num() && bOk; ++k)
								{
									const FVector2D Q = Spot + Dir2(A0 + (Who.Num() == 2 ? 180.f : 120.f) * k) * (Who.Num() == 2 ? 70.f : 85.f);
									if (StandFree(Q)) At.Add(Q); else bOk = false;
								}
							}
							if (!bOk) continue;
							for (int32 m = 0; m < 100 && !bMade; ++m)
							{
								const float Tabs = FMath::Fmod(P * Hash01(MS, 9) + float(m) * P * 0.6180339f, P);
								bool bAll = true;
								for (int32 k = 0; k < Who.Num() && bAll; ++k) bAll = Fits(Who[k], FMath::Fmod(Tabs + Off[Who[k]], P), D, At[k]);
								if (!bAll) continue;
								TSharedPtr<FMeet> M = MakeShared<FMeet>();
								M->Spot = Spot; M->AbsT0 = Tabs; M->Dur = D; M->Period = P;
								// (every meeting of one pool shares one shuffled order and starts at its own place in it: a different exchange each time round)
								FRandomStream Rp(int32(GetTypeHash(PoolKey) & 0x7fffffff));
								for (int32 k = Pool.Num() - 1; k > 0; --k) Pool.Swap(k, Rp.RandRange(0, k));
								M->Pool = Pool; M->Ordinal = PoolUse.FindOrAdd(PoolKey)++;
								for (int32 k = 0; k < Who.Num(); ++k)
								{
									M->Members.Add(Folk[Who[k]].R); M->Short.Add(Folk[Who[k]].Short);
									FAppt X; X.U = FMath::Fmod(Tabs + Off[Who[k]], P); X.D = D; X.At = At[k]; X.Face = YawOf(Spot - At[k]); X.M = M;
									Appts[Who[k]].Add(X); ++Count[Who[k]];
								}
								for (int32 x = 0; x < Who.Num(); ++x) for (int32 y = x + 1; y < Who.Num(); ++y) ++Pairs.FindOrAdd(PairKey(Who[x], Who[y]));
								Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Tabs * 10.f))); HashPt(Spot);
								++NMeets; if (Who.Num() == 3) ++NTrios;
								{
									FString Names; for (int32 x : Who) Names += (Names.IsEmpty() ? TEXT("") : TEXT(" + ")) + Folk[x].Short;
									UE_LOG(LogTemp, Log, TEXT("JEEBLIFE meet %s at %.0f,%.0f clock %.1f for %.0f s every %.0f s (%s, %d exchanges)"), *Names, Spot.X, Spot.Y, Tabs, D, P, *PoolKey, Pool.Num());
								}
								bMade = true;
							}
						}
					}
				}
		}
		// Each person's day: out of the door, errands and tasks until it is time to go to the next meeting, the meeting, ... home by the period's end
		int32 Overruns = 0;
		for (int32 i = 0; i < NF; ++i)
		{
			FFolk& F = Folk[i];
			FRound& R = *F.R;
			const uint32 S = Seed(R.Label);
			const bool bQuick = F.bGoblin;
			FBuilder B(R, F.Door, F.DoorYaw);
			TArray<FVector2D> Way, Way2;
			B.Stay(2.f + 3.f * Hash01(S, 1), F.DoorYaw);
			TArray<FAppt> A = Appts[i];
			A.Sort([](const FAppt& X, const FAppt& Y) { return X.U < Y.U; });
			{ FAppt H; H.U = P; H.At = F.Door; H.Face = F.DoorYaw; A.Add(H); }   // (home at the end of the period)
			const TArray<FPlace>& L = Places[i];
			int32 Next = int32(S % uint32(FMath::Max(1, L.Num())));
			int32 Tk = 0;
			for (int32 a = 0; a < A.Num(); ++a)
			{
				const FAppt& X = A[a];
				const bool bHome = a == A.Num() - 1;
				for (int32 Guard = 0; Guard < 16 && L.Num() > 0; ++Guard)
				{
					Map.Route(B.Pos, X.At, Way);
					if (X.U - B.T - B.PathTime(Way) - 1.f < (bQuick ? 6.f : 14.f)) break;
					bool bDid = false;
					for (int32 t = 0; t < FMath::Min(L.Num(), 5) && !bDid; ++t)
					{
						const FPlace& E = L[(Next + t) % L.Num()];
						if (FVector2D::Distance(E.At, B.Pos) < 200.f) continue;
						if (!Map.Route(B.Pos, E.At, Way2)) continue;   // (no way round found: never a straight line through a house)
						const float T1 = B.PathTime(Way2);
						const float T2 = 1.3f * float(FVector2D::Distance(E.At, X.At)) / R.Speed + 3.f;
						const float Task = bQuick ? 2.f + 3.f * Hash01(S, 30 + Tk % 20) : 7.f + 6.f * Hash01(S, 30 + Tk % 20);
						if (T1 + Task + 2.f + T2 > X.U - B.T - 1.f) continue;
						B.Path(Way2);
						// the task: they face what they came for; folk often step along it and look again (a stall's wares, a window, a door)
						const float Sd = Hash01(S, 50 + Tk % 20) < 0.5f ? 1.f : -1.f;
						if (bQuick) { B.Stay(Task * 0.6f, E.Yaw); B.Stay(Task * 0.4f, E.Yaw + 70.f * Sd); }   // (a goblin's peek, and a look over its shoulder)
						else if (Task > 9.f)
						{
							const FVector2D Q = B.Pos + Dir2(E.Yaw + 90.f) * 75.f * Sd;
							B.Stay(Task * 0.45f, E.Yaw);
							if (StandFree(Q) && Map.LineFree(B.Pos, Q)) { B.WalkTo(Q); B.Stay(Task * 0.35f, E.Yaw + 20.f * Sd); }
							else B.Stay(Task * 0.35f, E.Yaw + 35.f * Sd);
						}
						else B.Stay(Task, E.Yaw);
						Next = (Next + t + 1) % L.Num(); ++Tk; bDid = true;
					}
					if (!bDid) break;
				}
				// on to the meeting (or home), a little slower when there is time to spare (never under 0.8x: the walk clip follows the speed)
				Map.Route(B.Pos, X.At, Way);
				const float Need = B.PathTime(Way), Walk = B.WalkOnly(Way);
				const float Spare = X.U - B.T - Need - 1.f;
				const float Mul = (Spare > 0.f && Walk > 0.5f) ? FMath::Clamp(Walk / (Walk + Spare), 0.8f, 1.f) : 1.f;
				B.Path(Way, Mul);
				if (bHome) break;
				// a short wait, looking about, then the conversation
				const float Wait = X.U - B.T - TurnT(B.Yaw, X.Face);
				if (Wait > 6.f) B.Stay(Wait * 0.45f, X.Face + 55.f);
				B.Turn(X.Face);
				if (X.U - B.T > 0.05f) B.Stay(X.U - B.T, X.Face);
				const float Talk = X.U + X.D - B.T;
				if (Talk > 1.f) { B.Add(ESeg::Stay, B.Pos, B.Pos, B.Yaw, B.Yaw, Talk, true); R.Segs.Last().Meet = X.M; }
			}
			B.Turn(F.DoorYaw);
			if (P > B.T + 0.05f) B.Stay(P - B.T, F.DoorYaw);
			if (B.T > P + 0.5f) { ++Overruns; UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE %s's day overruns its %.0f s by %.1f s"), *R.Label, P, B.T - P); }
			R.Period = P; R.Offset = Off[i];
			R.Roam = 0.f;
			for (const FSeg& Sg : R.Segs) R.Roam = FMath::Max3(R.Roam, float(FVector2D::Distance(Sg.A, F.Door)), float(FVector2D::Distance(Sg.B, F.Door)));
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFE lively: %d people, %d conversations planned (%d of three), %d days overrun, chat every %.0f s"), NF, NMeets, NTrios, Overruns, ChatEvery);
	}
	for (FFolk& F : Folk)
	{
		F.N->SetRound(F.R);
		Done.Add(F.N);
		Cat.Add(F.N, FString(TownNames[int32(F.Town)]) + TEXT(" ") + (F.KindS == TEXT("goblin") ? FString(TEXT("goblins")) : F.KindS == TEXT("runt") ? FString(TEXT("runts")) : F.KindS + TEXT(" folk")));
		for (const FSeg& S : F.R->Segs) HashPt(S.A);
		Report += FString::Printf(TEXT("\n  folk %s home %.0f,%.0f round %.0f s, %d steps, %d errands%s, reach %.0f m"), *F.R->Label, F.Door.X, F.Door.Y, F.R->Period, F.R->Segs.Num(),
			F.Errands.Num(), F.Pair >= 0 ? *FString::Printf(TEXT(", meets %s"), *Folk[F.Pair].R->Label) : TEXT(""), F.R->Roam / 100.f);
	}

	// ------------------------------------------------------------------ Oak Hill's quest givers: a few steps round their post
	{
		TArray<ANpc*> Givers;
		for (TActorIterator<ANpc> It(W); It; ++It) if (It->IsQuestGiver() && !Done.Contains(*It) && JeebOakHill::InBox(It->PlacedAt.X, It->PlacedAt.Y)) Givers.Add(*It);
		Givers.Sort([](const ANpc& A, const ANpc& B) { return A.GetPersonKey().LexicalLess(B.GetPersonKey()); });
		const FVector2D Oak(JeebOakHill::PosX, JeebOakHill::PosY);
		// neighbours within 9 m with a clear line between them meet halfway
		TArray<int32> Mate; Mate.Init(-1, Givers.Num());
		for (int32 i = 0; i < Givers.Num(); ++i)
			for (int32 j = i + 1; j < Givers.Num() && Mate[i] < 0; ++j)
			{
				const FVector2D A(Givers[i]->PlacedAt), Bp(Givers[j]->PlacedAt);
				if (Mate[j] < 0 && FVector2D::Distance(A, Bp) < 900.f && Map.LineFree(A, Bp)) { Mate[i] = j; Mate[j] = i; }
			}
		TArray<TSharedPtr<FRound>> Rs; TArray<float> Meet;
		for (int32 i = 0; i < Givers.Num(); ++i)
		{
			ANpc* N = Givers[i];
			const FVector2D A(N->PlacedAt);
			const float Yaw0 = N->PlacedYaw;
			TSharedPtr<FRound> R = MakeShared<FRound>();
			R->Speed = 80.f; R->Anchor = A; R->Label = N->GetNpcName(); R->bNightHome = false;
			const uint32 S = Seed(R->Label);
			FBuilder B(*R, A, Yaw0);
			B.Stay(bLively ? 7.f + 5.f * Hash01(S, 1) : 20.f + 15.f * Hash01(S, 1), Yaw0);
			float MeetT = -1.f;
			for (int32 k = 0; k < (bLively ? 4 : 2); ++k)   // (2026-12-09 lively: four short strolls round the post, shorter stays)
			{
				// a spot 2-3 m off, the first clear one round the circle from the person's own angle
				for (int32 a = 0; a < 8; ++a)
				{
					const FVector2D Q = A + Dir2(float(S % 360u) + 140.f * k + 45.f * a) * (220.f + 80.f * Hash01(S, 2 + k));
					if (!Map.LineFree(A, Q)) continue;
					B.WalkTo(Q);
					const float Look = YawOf(Oak - Q) + (Hash01(S, 4 + k) - 0.5f) * 120.f;
					if (bLively) { B.Stay(4.f + 3.f * Hash01(S, 6 + k), Look); B.Stay(3.f + 2.f * Hash01(S, 12 + k), Look + 60.f * (Hash01(S, 16 + k) - 0.5f)); }
					else B.Stay(10.f + 8.f * Hash01(S, 6 + k), Look);
					B.WalkTo(A);
					B.Stay(bLively ? 5.f + 4.f * Hash01(S, 8 + k) : 12.f + 10.f * Hash01(S, 8 + k), Yaw0);
					break;
				}
				if (k == 0 && Mate[i] >= 0)
				{
					const FVector2D O(Givers[Mate[i]]->PlacedAt);
					const FVector2D Mid = (A + O) * 0.5f + (A - O).GetSafeNormal() * 65.f;
					B.WalkTo(Mid);
					MeetT = B.T;
					B.Stay(32.f, YawOf(O - A), true);
					B.WalkTo(A);
					B.Stay(8.f, Yaw0);
				}
			}
			R->Roam = 0.f;
			for (const FSeg& Sg : R->Segs) R->Roam = FMath::Max3(R->Roam, float(FVector2D::Distance(Sg.A, A)), float(FVector2D::Distance(Sg.B, A)));
			Rs.Add(R); Meet.Add(MeetT);
			B.Finish(0.f);
		}
		// partners share one period (the longer) and arrive together
		for (int32 i = 0; i < Givers.Num(); ++i)
		{
			FRound& R = *Rs[i];
			R.Offset = 113.f * Hash01(Seed(R.Label), 3);
			const int32 j = Mate[i];
			if (j < 0) continue;
			const float P = FMath::Max(Rs[i]->Period, Rs[j]->Period);
			for (const TSharedPtr<FRound>& X : { Rs[i], Rs[j] })
			{
				FSeg& Last = X->Segs.Last();
				if (Last.Kind == ESeg::Stay) Last.Dur += P - X->Period;
				else { FSeg S; S.Kind = ESeg::Stay; S.A = S.B = Last.Kind == ESeg::Walk ? Last.B : Last.A; S.YawA = S.YawB = X->Segs[0].YawA; S.T0 = X->Period; S.Dur = P - X->Period; X->Segs.Add(S); }
				X->Period = P;
			}
			if (j < i) { R.Offset = FMath::Fmod(Rs[j]->Offset + Meet[i] - Meet[j] + 4.f * P, P); R.Partner = Rs[j]; Rs[j]->Partner = Rs[i]; }
				// (2026-12-09 lively: their meeting is a planned conversation with Chatter.csv's Oak Hill lines)
				if (j < i && bLively && Meet[i] >= 0.f && Meet[j] >= 0.f)
				{
					TSharedPtr<FMeet> M = MakeShared<FMeet>();
					M->Period = P; M->Dur = 32.f; M->AbsT0 = FMath::Fmod(Meet[i] - R.Offset + 4.f * P, P);
					M->Spot = (FVector2D(Givers[i]->PlacedAt) + FVector2D(Givers[j]->PlacedAt)) * 0.5f;
					M->Pool = ChatPool(TEXT("oakhill"), TEXT("human"), 2);
					FRandomStream Rp(int32(GetTypeHash(FString(TEXT("oakhill|human|2"))) & 0x7fffffff));
					for (int32 k = M->Pool.Num() - 1; k > 0; --k) M->Pool.Swap(k, Rp.RandRange(0, k));
					M->Ordinal = 17 + i;
					for (const int32 x : { j, i }) { M->Members.Add(Rs[x]); M->Short.Add(ShortName(Givers[x]->GetNpcName())); for (FSeg& Sg : Rs[x]->Segs) if (Sg.bChat) Sg.Meet = M; }
					Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(M->AbsT0 * 10.f)));
				}
		}
		for (int32 i = 0; i < Givers.Num(); ++i)
		{
			Givers[i]->SetRound(Rs[i]);
			Done.Add(Givers[i]);
			Cat.Add(Givers[i], TEXT("Oak Hill quest givers"));
			for (const FSeg& S : Rs[i]->Segs) HashPt(S.A);
			Report += FString::Printf(TEXT("\n  quest giver %s round %.0f s, reach %.1f m%s"), *Rs[i]->Label, Rs[i]->Period, Rs[i]->Roam / 100.f, Mate[i] >= 0 ? *FString::Printf(TEXT(", meets %s"), *Givers[Mate[i]]->GetNpcName()) : TEXT(""));
		}
	}

	// ------------------------------------------------------------------ everyone else with a beat: on the clock, round obstacles
	for (TActorIterator<ANpc> It(W); It; ++It)
	{
		ANpc* N = *It;
		if (Done.Contains(N) || N->GetPatrol().Num() < 2) continue;
		const TArray<FVector2D>& Pts = N->GetPatrol();
		const bool bKnight = N->GetRole() == ENpcRole::GateKnight;
		TSharedPtr<FRound> R = MakeShared<FRound>();
		R->Speed = bKnight ? 120.f : 95.f; R->bNightHome = !bKnight && !bLively; R->Label = N->GetNpcName();   // (lively: no night on the doorstep) R->Anchor = Pts[0];
		const uint32 S = Seed(R->Label);
		FBuilder B(*R, Pts[0], YawOf(Pts[1] - Pts[0]));
		TArray<FVector2D> Way;
		for (int32 i = 0; i <= Pts.Num(); ++i)
		{
			const FVector2D& To = Pts[i % Pts.Num()];
			if (i > 0) { Map.Route(B.Pos, To, Way); B.Path(Way); }
			if (i < Pts.Num()) B.Stay((bKnight ? 4.f : 2.f + 5.f * Hash01(S, i % 6)), i + 1 < Pts.Num() ? YawOf(Pts[i + 1] - To) : YawOf(Pts[0] - To));
		}
		B.Finish(0.f);
		R->Offset = R->Period * Hash01(S, 5);
		for (const FSeg& Sg : R->Segs) { R->Roam = FMath::Max(R->Roam, float(FVector2D::Distance(Sg.A, Pts[0]))); HashPt(Sg.A); }
		N->SetRound(R);
		Done.Add(N);
		Cat.Add(N, bKnight ? TEXT("gate knights") : TEXT("other beats"));
		Report += FString::Printf(TEXT("\n  beat %s round %.0f s, %d steps"), *R->Label, R->Period, R->Segs.Num());
	}

	// (a check: every walk, every 50 cm, against the towns' building walls; anyone whose path crosses one is named)
	{
		int32 Inside = 0;
		for (ANpc* N : Done)
		{
			const TSharedPtr<FRound>& R = N->GetRound();
			if (!R.IsValid()) continue;
			for (const FSeg& S : R->Segs)
			{
				if (S.Kind != ESeg::Walk) continue;
				auto In = [](const FVector2D& P) { return JeebOakHill::OnBuilding(P.X, P.Y, 0.f) || JeebSteele::OnBuilding(P.X, P.Y, 0.f) || JeebSilver::OnBuilding(P.X, P.Y, 0.f) || JeebRoad::OnBuilding(P.X, P.Y, 0.f); };
				if (In(S.A) || In(S.B)) continue;   // (a keeper's step along the counter, inside their stall)
				const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector2D::Distance(S.A, S.B) / 50.f));
				for (int32 k = 0; k <= Steps; ++k)
				{
					const FVector2D P = FMath::Lerp(S.A, S.B, float(k) / Steps);
					if (JeebOakHill::OnBuilding(P.X, P.Y, 0.f) || JeebSteele::OnBuilding(P.X, P.Y, 0.f) || JeebSilver::OnBuilding(P.X, P.Y, 0.f) || JeebRoad::OnBuilding(P.X, P.Y, 0.f))
					{
						++Inside;
						UE_LOG(LogTemp, Warning, TEXT("JEEBLIFE walk inside a building: %s at %.0f,%.0f"), *N->GetNpcName(), P.X, P.Y);
						break;
					}
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFE walks inside buildings: %d"), Inside);
	}
	// (2026-12-09) how much of the time each kind of person stands still: every round played through 20 minutes of the clock (one whole
	// day and night) every 2 s, exactly as every machine shows them (no one held up by a player). JEEBLIFESHARE: walking, talking (another
	// there too), still (standing or turning on the spot, alone), and long stands (still in a stay of 12 s or more, the night on the doorstep too)
	{
		struct FTally { int32 People = 0; int64 N = 0, Walk = 0, Chat = 0, Still = 0, Long = 0; };
		TMap<FString, FTally> Tl;
		const double C0 = FMath::FloorToDouble(JeebLife::Now(W) / 2.0) * 2.0;
		for (ANpc* N : Done)
		{
			const TSharedPtr<FRound>& R = N->GetRound();
			if (!R.IsValid()) continue;
			FTally& T = Tl.FindOrAdd(Cat.Contains(N) ? Cat[N] : FString(TEXT("other")));
			++T.People;
			for (int32 k = 0; k < 600; ++k)
			{
				const FPose Ps = Eval(*R, C0 + 2.0 * k);
				++T.N;
				if (Ps.bWalk) ++T.Walk;
				else if (Ps.bChat) ++T.Chat;
				else { ++T.Still; if (Ps.bStay && Ps.SegDur >= 12.f) ++T.Long; }
			}
		}
		Tl.KeySort(TLess<FString>());
		for (const TPair<FString, FTally>& T : Tl)
			UE_LOG(LogTemp, Log, TEXT("JEEBLIFESHARE %s%s: %d people, walking %.0f%%, talking %.0f%%, still %.0f%% (long stands %.0f%%)"), bLively ? TEXT("lively ") : TEXT("old "), *T.Key, T.Value.People,
				100.0 * T.Value.Walk / FMath::Max<int64>(1, T.Value.N), 100.0 * T.Value.Chat / FMath::Max<int64>(1, T.Value.N), 100.0 * T.Value.Still / FMath::Max<int64>(1, T.Value.N), 100.0 * T.Value.Long / FMath::Max<int64>(1, T.Value.N));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBLIFE built %d rounds in %.0f ms (%d walk tests), hash %08x:%s"), Done.Num(), (FPlatformTime::Seconds() - T0) * 1000.0, Map.Tests, Hash, *Report);
	UE_LOG(LogTemp, Log, TEXT("JEEBLIFE map: %d cells asked, %d tested (%s), shapes %.0f ms, physics %.0f ms, lines %.0f ms, routes %.0f ms all told, outside routes %.0f ms"), Map.Asked, Map.Tests, Map.bSerial ? TEXT("one at a time") : TEXT("4x4 blocks on the task threads, all in the physics figure"),
		Map.ShapeSec * 1000.0, Map.PhysSec * 1000.0, Map.LineSec * 1000.0, Map.RouteSec * 1000.0, (FPlatformTime::Seconds() - T0 - Map.RouteSec) * 1000.0);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("LifeMapCheck")))   // (test: every cell tested again one at a time on this thread; the same answers?)
	{
		int32 Bad = 0; const double C0 = FPlatformTime::Seconds();
		for (const TPair<FIntPoint, float>& K : Map.Costs)
		{
			const FVector2D P = FWalkMap::Centre(K.Key);
			bool bNeed = false, bStreet = false; float G = 0.f;
			float Cost = FWalkMap::TestCell(P, bNeed, G, bStreet);
			if (bNeed) Cost = Map.SolidFreeAt(P, G) ? (bStreet ? 1.f : 2.2f) : -1.f;
			if (Cost != K.Value) ++Bad;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFE map check: %d cells again one at a time in %.0f ms, %d differ"), Map.Costs.Num(), (FPlatformTime::Seconds() - C0) * 1000.0, Bad);
	}
#endif
	bBuilt = true;
	// (ticks twice a second to notice jeeb.Life.Lively / jeeb.Life.Chat; every frame for the test logs and pictures)
	SetActorTickEnabled(true);
	SetActorTickInterval(0.5f);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("LifeLog")) || FCString::Strifind(FCommandLine::Get(), TEXT("LifeShots="))) SetActorTickInterval(0.f);
#endif
}

void ATownLife::CheckRebuild()
{
	if (!bBuilt) return;
	// (Tuning.ini [Life] ChatEvery too: it is read again when the file changes)
	const float Chat = CVarLifeChat.GetValueOnGameThread() >= 0.f ? CVarLifeChat.GetValueOnGameThread() : JeebTune::V().ChatEvery;
	if (CVarLifeLively.GetValueOnGameThread() == BuiltLively && Chat == BuiltChat) return;
	UE_LOG(LogTemp, Log, TEXT("JEEBLIFE planning again on this machine: jeeb.Life.Lively %d, a conversation every %.0f s"), CVarLifeLively.GetValueOnGameThread(), Chat);
	for (TActorIterator<ANpc> It(GetWorld()); It; ++It) if (It->GetRound().IsValid()) It->SetRound(nullptr);
	Build();
}

#if !UE_BUILD_SHIPPING
// (test: -LifeLog) every 5 s of the clock, where the clock has the townsfolk and quest givers, the same moment on every machine, so a
// server's and a client's logs can be laid side by side. (test: -LifeShots=<name>[@front|@feet]+...) from 12 s, every 4 s a camera
// looks at that person (their feet from low beside them, or from the customers' side), the knight put 10 m off so they tick in full;
// Saved/Shots/life_<n>.png, then quits. JEEBLIFESHOT logs their feet against the ground drawn, the exact height and a trace.
void ATownLife::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CheckRebuild();
	UWorld* W = GetWorld();
	const double Clock = JeebLife::Now(W);
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("LifeLog"));
	const int64 Slot = int64(FMath::FloorToDouble(Clock / 5.0));
	if (bLog && Slot != LastLogSlot)
	{
		LastLogSlot = Slot;
		TArray<FString> Parts;
		for (TActorIterator<ANpc> It(W); It; ++It)
		{
			if (It->GetRole() != ENpcRole::Townsfolk && It->GetRole() != ENpcRole::QuestGiver) continue;
			const TSharedPtr<JeebLife::FRound>& R = It->GetRound();
			if (!R.IsValid()) continue;
			const JeebLife::FPose P = JeebLife::Eval(*R, double(Slot) * 5.0);
			Parts.Add(FString::Printf(TEXT("%s %.0f,%.0f %s"), *It->GetNpcName().Left(12), P.At.X, P.At.Y, P.bWalk ? TEXT("walk") : P.bChat ? TEXT("chat") : P.bTurn ? TEXT("turn") : TEXT("stay")));
		}
		Parts.Sort();
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFE clock %.0f%s | %s"), double(Slot) * 5.0, JeebLife::IsNight(double(Slot) * 5.0) ? TEXT(" night") : TEXT(""), *FString::Join(Parts, TEXT(" | ")));
	}

	static FString List;
	static const bool bShots = FParse::Value(FCommandLine::Get(), TEXT("LifeShots="), List, false);
	if (!bShots) return;
	static TArray<FString> Names;
	if (Names.Num() == 0) List.ParseIntoArray(Names, TEXT("+"));
	APlayerController* PC = W->GetFirstPlayerController();   // (test pictures only)
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!Me) return;
	const float T = W->GetTimeSeconds() - 12.f;
	if (T < 0.f) return;
	const int32 Idx = FMath::FloorToInt(T / 4.f);
	const float In = T - Idx * 4.f;
	static ACameraActor* Cam = nullptr;
	static int32 Shot = -1;
	if (Idx >= Names.Num()) { static bool bQuit = false; if (!bQuit && In > 1.f) { bQuit = true; FPlatformMisc::RequestExit(false); } return; }
	FString Who = Names[Idx], Mode = TEXT("feet");
	Who.Split(TEXT("@"), &Who, &Mode);
	ANpc* N = nullptr;
	for (TActorIterator<ANpc> It(W); It; ++It) if (It->GetNpcName().StartsWith(Who)) { N = *It; break; }
	if (!N) { if (Shot < Idx) { Shot = Idx; UE_LOG(LogTemp, Warning, TEXT("JEEBLIFESHOT %d no %s"), Idx, *Who); } return; }
	if (!Cam) { Cam = W->SpawnActor<ACameraActor>(); if (Cam) { Cam->GetCameraComponent()->bConstrainAspectRatio = false; Cam->GetCameraComponent()->SetFieldOfView(60.f); PC->SetViewTargetWithBlend(Cam); } }
	if (!Cam) return;
	const FVector L = N->GetActorLocation();
	const float Feet = L.Z - 92.f * N->GetActorScale3D().Z;
	const bool bFront = Mode == TEXT("front");
	const FVector Dir = FRotator(0.f, N->GetActorRotation().Yaw + (bFront ? 0.f : 55.f), 0.f).Vector();
	const FVector Eye = bFront ? FVector(L.X, L.Y, Feet) + Dir * 420.f + FVector(0.f, 0.f, 175.f) : FVector(L.X, L.Y, Feet) + Dir * 260.f + FVector(0.f, 0.f, 45.f);
	const FVector Aim = FVector(L.X, L.Y, Feet + (bFront ? 110.f : 40.f));
	Cam->SetActorLocationAndRotation(Eye, (Aim - Eye).Rotation());
	if (In < 0.2f) { const FVector K = FVector(L.X, L.Y, L.Z) + Dir * 1000.f; Me->SetActorLocation(FVector(K.X, K.Y, JeebLife::DrawnGround(K.X, K.Y) + 120.f), false, nullptr, ETeleportType::TeleportPhysics); }
	if (In > 2.6f && Shot < Idx)
	{
		Shot = Idx;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LifeShot), false, N);
		const bool bHit = W->LineTraceSingleByObjectType(Hit, FVector(L.X, L.Y, Feet + 120.f), FVector(L.X, L.Y, Feet - 200.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
		UE_LOG(LogTemp, Log, TEXT("JEEBLIFESHOT %d %s at %.0f,%.0f: feet %.1f, drawn ground %.1f, exact height %.1f, trace %s %.1f, road %.0f cm"), Idx, *N->GetNpcName(), L.X, L.Y, Feet,
			JeebLife::DrawnGround(L.X, L.Y), JeebTerrain::HeightAt(L.X, L.Y), bHit && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), bHit ? float(Hit.ImpactPoint.Z) : 0.f, JeebTerrain::PathClearance(L.X, L.Y));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("life_%d.png"), Idx), false, false);
	}
}
#else
void ATownLife::Tick(float DeltaSeconds) { Super::Tick(DeltaSeconds); CheckRebuild(); }
#endif
