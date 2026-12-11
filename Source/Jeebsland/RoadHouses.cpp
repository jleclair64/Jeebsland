#include "RoadHouses.h"
#include "Terrain.h"
#include "OakForest.h"
#include "OpenWorld.h"
#include "SteeleCreek.h"
#include "Caves.h"
#include "Outposts.h"
#include "Algo/Reverse.h"

// The roadside houses (RoadHouses.h, 2026-11-28)
namespace
{
	bool GReady = false;
	TArray<JeebRoad::FHouse> GHouses;
	TArray<JeebTerrain::FBuildingPad> GPads;
	FBox2D GBox[2] = { FBox2D(ForceInit), FBox2D(ForceInit) };   // (each road's pads, with their blend)
	// (2026-12-09, Outposts.h) other buildings' pads that ride on this list: the outposts in the PvP lands; GAll is the houses' pads and theirs
	TArray<JeebTerrain::FBuildingPad> GExtra, GAll;
	FBox2D GExtraBox(ForceInit);

	constexpr float PadBack = 450.f;      // the level yard round the back and sides of the walls (before PadFlat); the door side gets PadFlat and the doorstep
	constexpr int32 PerKind = 7;

	FVector2D Dir(float Deg) { const float R = FMath::DegreesToRadians(Deg); return FVector2D(FMath::Cos(R), FMath::Sin(R)); }

	struct FKindDef { const TCHAR* Model; const TCHAR* Mesh; float Scale; };
	// what each kind is built from: Silver Point's wizard home, Oak Hill's thatched house, the troll town's huts
	void KindModels(JeebRoad::EKind K, TArray<FKindDef>& Out)
	{
		switch (K)
		{
		case JeebRoad::Wizard: Out = { { TEXT("SilverHome"), TEXT("/Game/TownLab/Silver/SM_TL_SPHome"), 1.0f } }; break;
		case JeebRoad::Troll: Out = { { TEXT("TrollHut"), TEXT("/Game/TownLab/Troll/SM_TL_TRHut"), 0.85f }, { TEXT("TrollBrewHut"), TEXT("/Game/TownLab/Troll/SM_TL_TRBrewHut"), 1.0f } }; break;
		default: Out = { { TEXT("OakHillHouse"), TEXT("/Game/TownLab/Buildings/SM_TL_House"), 0.f } }; break;   // (0: the model's own scale)
		}
	}
	const TCHAR* KindName(JeebRoad::EKind K) { return K == JeebRoad::Wizard ? TEXT("wizard") : K == JeebRoad::Knight ? TEXT("knight") : K == JeebRoad::Troll ? TEXT("troll") : TEXT("oakhill"); }

	// the road's centre line from its Oak Hill end, and the length along it at each point
	struct FLine { TArray<FVector2D> P; TArray<float> S; };
	FLine MakeLine(const TArray<FVector2D>& In)
	{
		FLine L;
		for (const FVector2D& Q : In) if (L.P.Num() == 0 || FVector2D::DistSquared(L.P.Last(), Q) > 100.f * 100.f) L.P.Add(Q);   // (a point a metre)
		L.S.SetNum(L.P.Num());
		for (int32 i = 0; i < L.P.Num(); ++i) L.S[i] = i ? L.S[i - 1] + float(FVector2D::Distance(L.P[i], L.P[i - 1])) : 0.f;
		return L;
	}

	JeebTerrain::FBuildingPad PadOf(const JeebRoad::FHouse& H, const JeebOakHill::FModel& M)
	{
		JeebTerrain::FBuildingPad P = JeebTerrain::MakePad(TEXT("roadside house"), M, H.Centre, H.Yaw, H.Scale);
		// (the walls' box widened by PadBack at the back and sides, not on the door's side toward the road; the 8 m world mesh then lies level under every wall)
		const FVector2D Lo(H.WallLo.X - PadBack, H.WallLo.Y - PadBack), Hi(H.WallHi.X + PadBack, H.WallHi.Y);
		const FVector2D Ml = (Lo + Hi) * 0.5f;
		P.Mid = H.Centre + FVector2D(Ml.X * P.Cs - Ml.Y * P.Sn, Ml.X * P.Sn + Ml.Y * P.Cs);
		P.Half = (Hi - Lo) * 0.5f;
		P.ApronMid = FVector2D(0.f, P.Half.Y + JeebTerrain::PadApron * 0.5f);
		P.ApronHalf = FVector2D(FMath::Min(H.WallHi.X - H.WallLo.X, 500.f) * 0.5f + 60.f, JeebTerrain::PadApron * 0.5f);
		P.Reach = P.Half.Size() + JeebTerrain::PadApron + JeebTerrain::PadFlat + JeebTerrain::PadBlendMax + 100.f;
		P.Level = H.Level;
		return P;
	}

	// the pad's flat and doorstep, sampled (world cm)
	void PadSamples(const JeebTerrain::FBuildingPad& P, TArray<FVector2D>& Out)
	{
		Out.Reset();
		auto W = [&](const FVector2D& L) { return P.Mid + FVector2D(L.X * P.Cs - L.Y * P.Sn, L.X * P.Sn + L.Y * P.Cs); };
		const FVector2D F = P.Half + FVector2D(JeebTerrain::PadFlat, JeebTerrain::PadFlat);
		for (int32 a = 0; a <= 8; ++a) for (int32 b = 0; b <= 8; ++b) Out.Add(W(FVector2D(FMath::Lerp(-F.X, F.X, a / 8.f), FMath::Lerp(-F.Y, F.Y, b / 8.f))));
		for (int32 a = 0; a <= 2; ++a) for (int32 b = 0; b <= 2; ++b)
			Out.Add(W(P.ApronMid + FVector2D(FMath::Lerp(-P.ApronHalf.X, P.ApronHalf.X, a / 2.f), FMath::Lerp(-P.ApronHalf.Y, P.ApronHalf.Y, b / 2.f))));
	}

	int32 Banned(const FVector2D& Q)
	{
		if (JeebWorld::InWater(Q.X, Q.Y) || JeebWorld::WaterEdge(Q.X, Q.Y) < 1000.f) return 1;   // (rivers, the lake, the sea)
		if (JeebWorld::CoastY(Q.X) - Q.Y < 3000.f) return 2;
		if (FMath::Max(FMath::Abs(Q.X), FMath::Abs(Q.Y)) < JeebTerrain::GroundHalf + 2000.f) return 3;   // (the original square's ground)
		if (JeebOakHill::InBox(Q.X, Q.Y, 2500.f) || JeebSteele::InBox(Q.X, Q.Y, 3000.f)) return 4;    // (the towns, and Steele Creek's goblin ring's heart)
		if (JeebOpen::SilverMountW(Q.X, Q.Y) > 0.5f) return 5;                                          // (never on the mountain)
		for (const JeebOpen::FSite& S : JeebOpen::Sites()) if (FVector2D::DistSquared(Q, S.Pos) < FMath::Square(S.Radius + 3000.f)) return 6;
		if (JeebBridge::InBox(Q.X, Q.Y) || JeebCaves::Covered(Q.X, Q.Y)) return 7;
		return 0;
	}

	void Build()
	{
		using namespace JeebRoad;
		const double T0 = FPlatformTime::Seconds();
		// ---- the two roads, from their Oak Hill ends
		TArray<FLine> Lines;
		{
			TArray<FVector2D> Silver;
			const TArray<TArray<FVector2D>>& F = JeebOakForest::RoadLines();
			if (F.Num()) Silver = F[0];   // (the north road, toward Silver Point)
			const FVector2D Mid = JeebOpen::SilverMid();
			const TArray<TArray<FVector2D>>& O = JeebOpen::RoadLines();
			int32 Best = -1; float BestD = 1.0e18f;
			for (int32 r = 0; r < O.Num(); ++r) if (O[r].Num() > 1) { const float D = FVector2D::DistSquared(O[r].Last(), Mid); if (D < BestD) { BestD = D; Best = r; } }
			if (Best >= 0) Silver.Append(O[Best]);
			// (only to the mountain's foot, where its own road begins: the mountain and its road are Silver Point's)
			const TArray<FVector2D>& Foot = JeebOpen::SilverRoadLine();
			if (Foot.Num()) { int32 Cut = Silver.Num(); float Bd = 1.0e18f; for (int32 k = 0; k < Silver.Num(); ++k) { const float D = FVector2D::DistSquared(Silver[k], Foot[0]); if (D < Bd) { Bd = D; Cut = k; } } Silver.SetNum(Cut); }
			Lines.Add(MakeLine(Silver));
			TArray<FVector2D> Steele;
			const TArray<JeebSteele::FStreet>& St = JeebSteele::Streets();
			for (const JeebSteele::FStreet& Q : St) if (Q.Pts.Num() > Steele.Num()) Steele = Q.Pts;   // (the longest: the high street and the road north to the fork)
			Algo::Reverse(Steele);   // (from the fork)   // (the high street and the road north to the fork: from the fork)
			Lines.Add(MakeLine(Steele));
		}
		TArray<FVector2D> Samples;
		for (int32 Road = 0; Road < Lines.Num(); ++Road)
		{
			const FLine& L = Lines[Road];
			UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE road %d: %d points"), Road, L.P.Num());
			if (L.P.Num() < 10) continue;
			int32 Rej[16] = {};
			const EKind Far = Road == 0 ? Wizard : Troll, Near = Road == 0 ? Knight : OakHill;
			int32 Count[4] = {};
			FRandomStream R(Road == 0 ? 51717 : 61819);
			const float Len = L.S.Last();
			float S = R.FRandRange(1500.f, 4000.f);
			int32 i = 0, Tried = 0;
			while (S < Len && Count[Far] + Count[Near] < 2 * PerKind)
			{
				const float Pick = R.FRand(), SideR = R.FRand(), Gap = R.FRandRange(500.f, 900.f), Turn = R.FRandRange(-6.f, 6.f), Next = Road == 0 ? R.FRandRange(1500.f, 3600.f) : R.FRandRange(2200.f, 5500.f), Var = R.FRand();   // (every number drawn before any skip)
				while (i + 1 < L.P.Num() && L.S[i + 1] < S) ++i;
				const float T = S / Len;
				EKind K = Pick < (Road == 0 ? FMath::Lerp(0.0f, 0.8f, T) : FMath::Lerp(0.25f, 0.95f, T)) ? Far : Near;
				if (K == Near && Count[Near] >= PerKind - 2 && T > 0.5f) K = Far;   // (keep room for the far town's kind toward its end)   // (the far town's kind leans to its end, mixed in the middle)
				if (Count[K] >= PerKind) K = K == Far ? Near : Far;
				const FVector2D On = L.P[i];
				const FVector2D Tan = (L.P[FMath::Min(i + 3, L.P.Num() - 1)] - L.P[FMath::Max(i - 3, 0)]).GetSafeNormal();
				TArray<FKindDef> Defs; KindModels(K, Defs);
				const FKindDef& D = Defs[FMath::Min(int32(Var * Defs.Num()), Defs.Num() - 1)];
				const JeebOakHill::FModel* M = JeebOakHill::FindModel(D.Model);
				bool bPlaced = false;
				for (int32 Try = 0; Try < 8 && M && !bPlaced; ++Try)
				{
					++Tried;
					const float Side = ((SideR < 0.5f) == (Try % 2 == 0)) ? 1.f : -1.f;
					const FVector2D Nrm = FVector2D(-Tan.Y, Tan.X) * Side;   // (from the road out to the house)
					FHouse H; H.Road = Road; H.Kind = K; H.Model = M->Name; H.Mesh = D.Mesh; H.Scale = D.Scale > 0.f ? D.Scale : M->Scale;
					H.WallLo = FVector2D(M->WX0, -M->WY1) * H.Scale; H.WallHi = FVector2D(M->WX1, -M->WY0) * H.Scale;
					H.DoorYaw = FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(-Nrm.Y, -Nrm.X)) + Turn);
					H.Yaw = FRotator::NormalizeAxis(H.DoorYaw - M->DoorYaw);
					const float Out = 150.f + Gap + 600.f * (Try / 2) + 100.f * (Try / 6);   // (the walls' front this far from the road's middle; further back on later tries, off the road's banks)
					const FVector2D Ax = Dir(H.Yaw), Ay = Dir(H.Yaw + 90.f);
					const FVector2D WallMid = (H.WallLo + H.WallHi) * 0.5f;
					const FVector2D FrontMid = On + Nrm * Out;   // (the middle of the front wall)
					H.Centre = FrontMid - Ax * WallMid.X - Ay * H.WallHi.Y;
					H.Reach = FMath::Max(H.WallLo.Size(), H.WallHi.Size()) + FMath::Max(FVector2D(H.WallLo.X, H.WallHi.Y).Size(), FVector2D(H.WallHi.X, H.WallLo.Y).Size());
					JeebTerrain::FBuildingPad P = PadOf(H, *M);
					// clear of the other houses' pads
					bool bOk = true;
					for (const JeebTerrain::FBuildingPad& O : GPads) if (FVector2D::Distance(O.Mid, P.Mid) < O.Half.Size() + P.Half.Size() + 800.f) { bOk = false; break; }
					if (!bOk) { ++Rej[12]; continue; }
					PadSamples(P, Samples);
					TArray<float> Hs; float Lo = 1.0e9f, Hi = -1.0e9f;
					for (const FVector2D& Q : Samples)
					{
						if (int32 Why = Banned(Q)) { ++Rej[Why]; bOk = false; break; }
						const float Z = JeebTerrain::HeightAt(Q.X, Q.Y, true, 2, false);
						Hs.Add(Z); Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
					}
					if (!bOk) continue;
					if (Hi - Lo > 900.f) { ++Rej[8]; continue; }   // (gentle ground only: a pad never makes a cliff)
					// off every road: its walls 4 m and more from a road's edge, its yard 1.5 m
					for (int32 a = 0; a <= 6 && bOk; ++a) for (int32 b = 0; b <= 6 && bOk; ++b)
					{
						const FVector2D Lw(FMath::Lerp(H.WallLo.X, H.WallHi.X, a / 6.f), FMath::Lerp(H.WallLo.Y, H.WallHi.Y, b / 6.f));
						const FVector2D Wp = H.Centre + Ax * Lw.X + Ay * Lw.Y;
						if (JeebTerrain::PathClearance(Wp.X, Wp.Y) < 400.f) bOk = false;
					}
					for (int32 k = 0; k < 81 && bOk; ++k) if (JeebTerrain::PathClearance(Samples[k].X, Samples[k].Y) < 150.f) bOk = false;
					if (!bOk) { ++Rej[9]; continue; }

					Hs.Sort();
					{
						// (the level of its front, by the road: on a slope the yard is cut into the hill behind and banked up below)
						const FVector2D Fm = H.Centre + Ax * ((H.WallLo.X + H.WallHi.X) * 0.5f) + Ay * (H.WallHi.Y + 200.f);
						H.Level = FMath::Max(FMath::Clamp(JeebTerrain::HeightAt(Fm.X, Fm.Y, true, 2, false), Hs[Hs.Num() / 4], Hs[Hs.Num() * 3 / 4]), JeebWorld::RiverLevel + 90.f);
					}
					// (level with the road beside it, so the pad's blend leaves the road as it is)
					const FVector2D RoadSide = On + Nrm * 150.f;
					if (FMath::Abs(JeebTerrain::HeightAt(RoadSide.X, RoadSide.Y, true, 2, false) - H.Level) > 220.f) { ++Rej[10]; continue; }
					P.Level = H.Level;
					H.KindNum = ++Count[K];
					H.Id = FString::Printf(TEXT("%s%d"), Road == 0 ? TEXT("SR") : TEXT("SC"), Count[Far] + Count[Near]);
					GHouses.Add(H); GPads.Add(P);
					GBox[Road] += FBox2D(P.Mid - FVector2D(P.Reach, P.Reach), P.Mid + FVector2D(P.Reach, P.Reach));
					bPlaced = true;
				}
				S += bPlaced ? Next : 700.f;
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE %s road: %.0f m long, %d %s and %d %s houses (%d spots tried)"), Road == 0 ? TEXT("Silver") : TEXT("Steele"), Len / 100.f,
				Count[Far], KindName(Far), Count[Near], KindName(Near), Tried);
			UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE rejects: water %d coast %d square %d town %d mountain %d site %d bridge/cave %d steep %d road %d roadlevel %d other %d"), Rej[1], Rej[2], Rej[3], Rej[4], Rej[5], Rej[6], Rej[7], Rej[8], Rej[9], Rej[10], Rej[12]);
		}
		uint32 Hash = 2166136261u;
		for (const FHouse& H : GHouses)
		{
			const float V[4] = { H.Centre.X, H.Centre.Y, H.Yaw, H.Level };
			Hash = FCrc::MemCrc32(V, sizeof(V), Hash);
			UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE %s (%s %d, %s x%.2f) at %.0f %.0f yaw %.0f door %.0f level %.0f, %.0f cm off the road"), *H.Id, KindName(H.Kind), H.KindNum, H.Model, H.Scale,
				H.Centre.X, H.Centre.Y, H.Yaw, H.DoorYaw, H.Level, JeebTerrain::PathClearance(H.Centre.X, H.Centre.Y));
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBROADHOUSE all: %d houses in %.0f ms; hash=%08x"), GHouses.Num(), (FPlatformTime::Seconds() - T0) * 1000.0, Hash);
	}
}

void JeebRoad::Prepare()
{
	if (GReady) return;
	Build();
	GAll = GPads; GAll.Append(GExtra);
	GReady = true;   // (only now do the pads go on the ground: nothing worked out above saw them)
}
bool JeebRoad::Ready() { return GReady; }
void JeebRoad::SetExtraPads(const TArray<JeebTerrain::FBuildingPad>& Pads, const FBox2D& Box)
{
	GExtra = Pads; GExtraBox = Box;
	GAll = GPads; GAll.Append(GExtra);
}
const TArray<JeebRoad::FHouse>& JeebRoad::Houses() { static const TArray<FHouse> None; return GReady ? GHouses : None; }

const JeebRoad::FHouse* JeebRoad::Find(int32 Road, EKind Kind, int32 Num)
{
	for (const FHouse& H : Houses()) if (H.Road == Road && H.Kind == Kind && H.KindNum == Num) return &H;
	return nullptr;
}

float JeebRoad::WallSD(const FHouse& H, float X, float Y)
{
	const FVector2D D(X - H.Centre.X, Y - H.Centre.Y);
	const FVector2D Ax = Dir(H.Yaw), Ay = Dir(H.Yaw + 90.f);
	const FVector2D L(FVector2D::DotProduct(D, Ax), FVector2D::DotProduct(D, Ay));
	const FVector2D Mid = (H.WallLo + H.WallHi) * 0.5f, Half = (H.WallHi - H.WallLo) * 0.5f;
	const FVector2D Q(FMath::Abs(L.X - Mid.X) - Half.X, FMath::Abs(L.Y - Mid.Y) - Half.Y);
	return FVector2D(FMath::Max(Q.X, 0.f), FMath::Max(Q.Y, 0.f)).Size() + FMath::Min(FMath::Max(Q.X, Q.Y), 0.f);
}

bool JeebRoad::OnBuilding(float X, float Y, float MarginM)
{
	if (JeebOutposts::OnBuilding(X, Y, MarginM)) return true;   // (the outposts: trees, grass, snow and the ground's smoothing ask here)
	if (!GReady) return false;
	const FVector2D P(X, Y);
	if (!GBox[0].IsInside(P) && !GBox[1].IsInside(P)) return false;
	for (const FHouse& H : GHouses)
	{
		if (FVector2D::DistSquared(H.Centre, P) > FMath::Square(H.Reach + MarginM * 100.f + 100.f)) continue;
		if (WallSD(H, X, Y) < MarginM * 100.f) return true;
	}
	return false;
}

FVector2D JeebRoad::DoorSpot(const FHouse& H, float Out, float* OutYaw)
{
	const FVector2D Ax = Dir(H.Yaw), Ay = Dir(H.Yaw + 90.f);
	if (OutYaw) *OutYaw = H.DoorYaw;
	return H.Centre + Ax * ((H.WallLo.X + H.WallHi.X) * 0.5f) + Ay * (H.WallHi.Y + Out);
}

bool JeebTerrain::RoadHouseOnBuilding(float X, float Y, float MarginM) { return JeebRoad::OnBuilding(X, Y, MarginM); }
const TArray<JeebTerrain::FBuildingPad>& JeebTerrain::RoadHousePads() { static const TArray<FBuildingPad> None; return GReady ? GAll : None; }
bool JeebTerrain::RoadPadsNear(float X, float Y) { return GReady && (GBox[0].IsInside(FVector2D(X, Y)) || GBox[1].IsInside(FVector2D(X, Y)) || (GExtra.Num() > 0 && GExtraBox.IsInside(FVector2D(X, Y)))); }
