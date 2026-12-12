#include "OpenWorld.h"
#include "Terrain.h"
#include "OakForest.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "JeebTuning.h"
#include "Algo/Reverse.h"
#include "SilverPoint.h"
#include "OakHill.h"
#include "DeepCaves.h"
#include "Caves.h"
#include "MapRework.h"

// The open world's land and roads (OpenWorld.h). Every number that shapes them is here; log JEEBOPEN.
namespace
{
	using JeebWorld::Smooth;
	constexpr float Step = JeebWorld::WorldStep;
	const FVector2D Plaza(JeebOakHill::PosX, JeebOakHill::PosY), SteeleC(JeebSteele::PosX, JeebSteele::PosY);

	float Perlin(const FVector2D& P, float Scale, float Ox, float Oy) { return FMath::PerlinNoise2D(FVector2D(P.X / Scale + Ox, P.Y / Scale + Oy)); }
	float SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
		return FVector2D::Distance(P, A + AB * T);
	}
	// every noise is read through a two-level warp, so outlines bend and fold instead of running in straight even swells (as JeebHills)
	FVector2D Warp(const FVector2D& P)
	{
		const FVector2D A(Perlin(P, 24000.f, 1.7f, -2.3f), Perlin(P, 24000.f, -5.9f, 4.1f));
		const FVector2D Q = P + 6000.f * A;
		return Q + 2400.f * FVector2D(Perlin(Q, 9000.f, 2.2f, -1.4f), Perlin(Q, 9000.f, -3.8f, 7.2f));
	}

	// ------------------------------------------------------------------ where the grid is zero
	// Oak Hill's hills, Steele Creek's and the land between them are JeebHills' (Hills.cpp: rims at 470-620 m, 360-480 m and 200-320 m).
	// This grid starts past the forest roads' ends (about 515-530 m from the plaza) and is whole 150 m further out.
	float HillZone(const FVector2D& P)
	{
		return FMath::Max3(Smooth(70000.f, 55000.f, float(FVector2D::Distance(P, Plaza))), Smooth(52000.f, 40000.f, float(FVector2D::Distance(P, SteeleC))), Smooth(36000.f, 24000.f, SegDist(P, Plaza, SteeleC)));
	}
	// the level town sites (WorldMap.h Towns: the land is already a level disc there)
	float TownKeep(const FVector2D& P)
	{
		float K = 1.f;
		for (const JeebWorld::FTown& T : JeebWorld::Towns())
			if (T.Fade > 0.f) K *= Smooth(T.Flat, T.Fade, float(FVector2D::Distance(P, T.Pos)));
		return K;
	}
	float KeepAt(float X, float Y)
	{
		const FVector2D P(X, Y);
		const float Open = 1.f - HillZone(P);
		if (Open <= 0.f) return 0.f;
		// (2026-11-25, the sea cliffs, MapRework.h: the fade to nothing over the last 15 m before the coast line left the old coastal range
		// standing as a rim along the cliffs' lip, half cancelled; where there is a cliff the grid carries on to 15 m past the coast line)
		const float Shore = JeebWorld::CoastY(X) - Y;
		const float CoastKeep = FMath::Lerp(Smooth(0.f, 1500.f, Shore), Smooth(-3000.f, -1500.f, Shore), JeebRework::SeaCliffAt(X).A);
		return Open * TownKeep(P) * Smooth(1500.f, 12000.f, FMath::Max(FMath::Abs(X), FMath::Abs(Y)) - JeebTerrain::GroundHalf)
			* CoastKeep;   // (never the sea floor or the islands)
	}
	// a town site's middle: the town's spot, moved off the water if it lies on a bank (Anchorage's is 22 m from the east branch's middle)
	FVector2D SiteMid(const FVector2D& Town)
	{
		FVector2D P = Town;
		for (int32 k = 0; k < 40 && JeebWorld::WaterEdge(P.X, P.Y) < 3500.f; ++k)
		{
			const FVector2D G(JeebWorld::WaterEdge(P.X + 200.f, P.Y) - JeebWorld::WaterEdge(P.X - 200.f, P.Y), JeebWorld::WaterEdge(P.X, P.Y + 200.f) - JeebWorld::WaterEdge(P.X, P.Y - 200.f));
			if (G.IsNearlyZero()) break;
			P += G.GetSafeNormal() * 200.f;
		}
		return P;
	}
	// the old range's share of the land there (WorldMap.h LandHeight)
	float OldRange(const FVector2D& P)
	{
		const float M = JeebWorld::MountainMask(P);
		return M > 0.001f ? FMath::Pow(M, 1.6f) * (JeebWorld::MountainBase + JeebWorld::MountainRise * JeebWorld::Ridged(P)) : 0.f;
	}

	// ------------------------------------------------------------------ the shape
	// The northern range (cm): its foot runs east-west about 610 m north of the world's origin (wandering 45 m either way), the land climbs
	// over about 300 m to the divide and stays high to the map's north edge. Along the divide a slow noise makes summits (up to
	// RangeBase + RangeSummit) and saddles (RangeBase). Spurs and gullies run down its sides, a band of foothills stands in front of it,
	// and it opens into a broad trough where the river runs (none within 15 m of the water, whole about 150 m out) and falls away to the coast.
	constexpr float NorthFrom = 50000.f, NorthTo = 60000.f;
	constexpr float RangeFoot = 61000.f, RangeFootWander = 4500.f, RangeRun = 30000.f;
	constexpr float RangeBase = 5000.f, RangeSummit = 6200.f;   // (the rounding takes some metres off every top: JEEBOPEN logs the highest ground, about 100 m)
	constexpr float SpurH = 1500.f, GullyH = 1000.f, Foothill = 2300.f;
	// Rolling country elsewhere (cm): up to about RollBig + RollMid where a 500 m noise says hill country, a few metres on the plains
	constexpr float RollBig = 1500.f, RollMid = 500.f, RollSmall = 130.f;
	// Rock bands (cliffs) on the range: the height is stepped into sloping ledges with short risers, where the slope cut is eased to CliffSlope
	constexpr float CliffStep = 2200.f, CliffRiser = 0.25f, CliffSlope = 2.0f;
	constexpr float MaxSlope = 0.7f;   // 35 degrees: the steepest the ground may be anywhere else (the knight walks up to 44.8)
	float Terrace(float H)
	{
		const float U = H / CliffStep, Fl = FMath::FloorToFloat(U), F = U - Fl;
		const float R = FMath::Clamp((F - (1.f - CliffRiser)) / CliffRiser, 0.f, 1.f);
		return CliffStep * (Fl + 0.25f * FMath::Min(F / (1.f - CliffRiser), 1.f) + 0.75f * R * R * (3.f - 2.f * R));
	}

	// The northern range's height before its rock bands (cm; Raw multiplies it by North), and its U and foothill Band for Raw
	float RangeShape(const FVector2D& P, const FVector2D& Q, float We, float Shore, float& OutU, float& OutBand)
	{
		const float Y = P.Y;
		const float Foot = RangeFoot + RangeFootWander * Perlin(FVector2D(Y, 0.f), 42000.f, 3.7f, 1.1f);
		const float U = (Q.X - Foot) / RangeRun;
		const float Env = Smooth(0.f, 1.f, U);
		// (summits where a slow noise says, and always a second massif east of the river, so the range stands on both sides of the valley)
		const float Summit = FMath::Max(Smooth(-0.35f, 0.45f, Perlin(Q, 34000.f, 6.2f, -1.4f)), Smooth(30000.f, 9000.f, float(FVector2D::Distance(P, FVector2D(90000.f, 64000.f)))));
		// (ridges: a rounded ridged noise gives the range distinct ridge lines with valleys between, not one dome)
		// (2026-12-05, jagged edges: ridge and spur crests use a soft |n| so they round over instead of meeting in a knife edge)
		const float Ridge = Smooth(0.f, 1.f, 1.f - (FMath::Sqrt(FMath::Square(Perlin(Q, 24000.f, 2.4f, 6.6f)) + 0.0036f) - 0.06f));
		float H = FMath::Pow(Env, 1.3f) * (RangeBase + RangeSummit * Summit) * (0.86f + 0.14f * Perlin(Q, 15000.f, -3.1f, 8.4f)) * (0.6f + 0.4f * Ridge);
		const float Spur = FMath::Square(FMath::Max(0.f, 1.f - 1.9f * (FMath::Sqrt(FMath::Square(Perlin(Q, 11000.f, -6.4f, 3.3f)) + 0.0036f) - 0.06f)));
		H += SpurH * Spur * Env * (0.4f + 0.6f * Summit);
		const float Gully = FMath::Max(0.f, 1.f - 3.5f * FMath::Abs(Perlin(P + 0.35f * (Q - P), 6500.f, 2.9f, -7.1f)));
		H -= GullyH * Gully * Gully * Smooth(0.15f, 0.6f, Env);
		H += 280.f * Perlin(Q, 3600.f, 1.9f, 4.4f) * Env;
		// the foothills: a band of 15-30 m hills in front of the range
		const float Band = Smooth(Foot - 16000.f, Foot - 5000.f, Q.X) * (1.f - Smooth(0.2f, 0.7f, U));
		H += Band * (Foothill * Smooth(-0.15f, 0.5f, Perlin(Q, 13000.f, 9.3f, -2.2f)) + 500.f * (0.5f + 0.5f * Perlin(Q, 5200.f, -1.1f, 6.6f)));
		// the wall along the map's west edge, as the old land had it
		const float EdgeW = Smooth(11000.f, 0.f, Y - JeebWorld::MinY);
		if (EdgeW > 0.f) H = FMath::Max(H, FMath::Pow(EdgeW, 1.6f) * (JeebWorld::MountainBase + JeebWorld::MountainRise * JeebWorld::Ridged(P)));
		H = FMath::Max(H, 0.f);
		H *= Smooth(1500.f, 15000.f + 4000.f * Perlin(P, 30000.f, 4.4f, 4.4f), We) * Smooth(3500.f, 16000.f, Shore);
		OutU = U; OutBand = Band;
		return H;
	}
	float RangeAt(const FVector2D& P) { float U, B; return RangeShape(P, Warp(P), JeebWorld::WaterEdge(P.X, P.Y), JeebWorld::CoastY(P.X) - P.Y, U, B); }

	// ------------------------------------------------------------------ the rock bands (2026-12-11, agent landforms)
	// (Codex's terrain review, item 4: Terrace stepped the whole masked range every 22 m of height, so every slope there read as the same
	// stair of level ledges, endlessly.) Now a few rock beds, each with a beginning, a face and a foot: a band laid across the slope (along
	// the contour at its middle), 90 to 220 m long, its face 9 to 22 m high, its bed tilted 3 to 9 degrees along its length (so the face
	// line drifts down the hill and neighbouring bands stagger, never lining up as contours), a little wavy. Across the band the height is
	// remapped once, as one period of the old terrace: a gentle foot (the scree apron) and then the steep face up to its lip; along it the
	// remap fades out over the last 30% (raggedly), so each face tapers away into turf. Below each face a short scree apron (Scree) carries
	// its stone colour downhill (GroundMask.h, JeebOpen::CliffScree). Placed on a jittered 75 m lattice over the range (more often in rocky country), from fixed hashes,
	// in a fixed order: the same on every machine. Never by the rivers, on Silver Point's mountain or within 180 m of either waterfall,
	// where the old terrace stays exactly as it was (the falls' set pieces are fitted to that ground); the roads' clearing, Silver Point's
	// ladders and the caves' clearances act on the result as before. -OldCliffs (test builds): the old terrace (every machine the same).
	bool OldCliffs()
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		static const bool b = FParse::Param(FCommandLine::Get(), TEXT("OldCliffs"));
		return b;
#endif
	}
	struct FBand { FVector2D C, A; float Z0, Tilt, Half, Wid, Hf, Ph; };
	constexpr float BandFoot = 0.68f, BandFootRise = 0.22f;   // the foot's share of the band's run and of its rise (the face takes the rest)
	const FVector2D SideFallAt(57900.f, 20000.f);   // (Waterfalls.cpp SideFallNear)
	float FallKeep(const FVector2D& P)   // 1 where the old terrace stays (within 180 m of a waterfall), 0 from 260 m
	{
		return FMath::Max(Smooth(26000.f, 18000.f, float(FVector2D::Distance(P, JeebWorld::FirstFallAt()))), Smooth(26000.f, 18000.f, float(FVector2D::Distance(P, SideFallAt))));
	}
	const TArray<FBand>& Bands()
	{
		static const TArray<FBand> B = []()
		{
			TArray<FBand> Out;
			FVector2D Silver(1.0e9f, 1.0e9f);
			for (const JeebWorld::FTown& T : JeebWorld::Towns()) if (FCString::Strcmp(T.Name, TEXT("Silver Point")) == 0) Silver = SiteMid(T.Pos);
			constexpr float Cell = 7500.f;
			int32 Rj[6] = { 0, 0, 0, 0, 0, 0 };   // (rejected: picked out, map edge, kept or by water, by Silver Point or a fall, low, too gentle or steep)
			const int32 NI = FMath::CeilToInt((JeebWorld::MaxX - NorthTo) / Cell), NJ = FMath::CeilToInt((JeebWorld::MaxY - JeebWorld::MinY) / Cell);
			uint32 Hash = 0;
			for (int32 i = 0; i < NI; ++i)
				for (int32 j = 0; j < NJ; ++j)
				{
					uint32 H = uint32(i * 73856093) ^ uint32(j * 19349663) ^ 0x5bd1e995u;
					auto Next = [&H]() { H ^= H << 13; H ^= H >> 17; H ^= H << 5; return float(H % 100000u) / 100000.f; };
					Next(); Next();
					const float Pick = Next(), Jx = Next(), Jy = Next(), F1 = Next(), F2 = Next(), F3 = Next(), F4 = Next(), F5 = Next();
					const float Half = 4500.f + 6500.f * F1;
					const FVector2D C(NorthTo + (i + 0.5f + 0.7f * (Jx - 0.5f)) * Cell, JeebWorld::MinY + (j + 0.5f + 0.7f * (Jy - 0.5f)) * Cell);
					// (more of them in rocky country, as the old bands' mask had it)
					if (Pick > 0.5f + 0.4f * Smooth(-0.3f, 0.3f, Perlin(C, 17000.f, 9.1f, 1.3f))) { ++Rj[0]; continue; }
					if (C.X > JeebWorld::MaxX - 6000.f || C.Y < JeebWorld::MinY + 14000.f || C.Y > JeebWorld::MaxY - 6000.f) { ++Rj[1]; continue; }
					if (KeepAt(C.X, C.Y) < 0.6f || JeebWorld::WaterEdge(C.X, C.Y) < 5000.f) { ++Rj[2]; continue; }
					if (FVector2D::Distance(C, Silver) < JeebOpen::SilverReach + Half || FVector2D::Distance(C, JeebWorld::FirstFallAt()) < 26000.f + Half || FVector2D::Distance(C, SideFallAt) < 26000.f + Half) { ++Rj[3]; continue; }
					const float Hc = RangeAt(C);
					if (Hc < 1500.f) { ++Rj[4]; continue; }
					const FVector2D G((RangeAt(C + FVector2D(600.f, 0.f)) - RangeAt(C - FVector2D(600.f, 0.f))) / 1200.f, (RangeAt(C + FVector2D(0.f, 600.f)) - RangeAt(C - FVector2D(0.f, 600.f))) / 1200.f);
					const float Gr = G.Size();
					if (Gr < 0.22f || Gr > 1.3f) { ++Rj[5]; continue; }
					FBand Bd;
					Bd.C = C;
					Bd.A = FVector2D(-G.Y, G.X) / Gr;   // (along the contour)
					Bd.Half = Half;
					Bd.Hf = 900.f + 1300.f * F2;
					Bd.Tilt = (F3 < 0.5f ? -1.f : 1.f) * (0.05f + 0.22f * FMath::Abs(F3 - 0.5f) * 2.f * 0.5f);
					Bd.Wid = FMath::Clamp(0.9f * Bd.Hf / Gr + 1500.f, 2500.f, 7000.f);
					Bd.Z0 = Hc + (F4 - 0.5f) * 0.3f * Bd.Hf;
					Bd.Ph = 100.f * F5;
					Out.Add(Bd);
					Hash = FCrc::MemCrc32(&Bd, sizeof(FBand), Hash);
					UE_LOG(LogTemp, Log, TEXT("JEEBCLIFF band %d at %.0f %.0f, along %.2f %.2f, %.0f m long, face %.1f m, tilt %.2f, grade %.2f, %.1f m up"), Out.Num() - 1, C.X, C.Y, Bd.A.X, Bd.A.Y, Bd.Half / 50.f, Bd.Hf / 100.f, Bd.Tilt, Gr, Hc / 100.f);
				}
			UE_LOG(LogTemp, Log, TEXT("JEEBCLIFF bands %d%s (left out: %d picked, %d edge, %d kept or water, %d Silver Point or falls, %d low, %d slope), hash=%08x"), Out.Num(), OldCliffs() ? TEXT(" (not used: -OldCliffs)") : TEXT(""), Rj[0], Rj[1], Rj[2], Rj[3], Rj[4], Rj[5], Hash);
			return Out;
		}();
		return B;
	}
	// the range's height H through every band near P, in order; OutW 0 .. 1 how much of a band's face and foot the point is (the cut and
	// the rounding leave it steep), OutScree 0 .. 1 the apron under a face
	float ApplyBands(const FVector2D& P, float H, float& OutW, float& OutScree)
	{
		OutW = 0.f; OutScree = 0.f;
		for (const FBand& Bd : Bands())
		{
			const FVector2D D = P - Bd.C;
			const float S = FVector2D::DotProduct(D, Bd.A);
			if (FMath::Abs(S) > Bd.Half + 1000.f) continue;
			const float Ac = FMath::Abs(D.X * Bd.A.Y - D.Y * Bd.A.X);
			if (Ac > Bd.Wid) continue;
			const float W = Smooth(Bd.Half, Bd.Half * 0.4f, FMath::Abs(S) + 900.f * FMath::PerlinNoise1D(S / 2500.f + Bd.Ph)) * Smooth(Bd.Wid, Bd.Wid * 0.55f, Ac);
			if (W <= 0.f) continue;
			const float Zb = Bd.Z0 + Bd.Tilt * S + 120.f * FMath::PerlinNoise1D(S / 1800.f + 1.3f * Bd.Ph);
			const float U = (H - Zb) / Bd.Hf + 0.5f;
			if (U > -0.45f && U < BandFoot + 0.1f)
			{
				const float Sc = Smooth(-0.45f, BandFoot * 0.85f, U) * Smooth(BandFoot + 0.1f, BandFoot - 0.02f, U);
				OutScree = FMath::Max(OutScree, W * Sc * (0.6f + 0.4f * FMath::PerlinNoise1D(S / 650.f + 2.1f * Bd.Ph)));
			}
			OutW = FMath::Max(OutW, W * Smooth(-0.3f, 0.1f, U) * Smooth(1.25f, 0.95f, U));
			if (U <= 0.f || U >= 1.f) continue;
			float T;
			if (U < BandFoot) T = BandFootRise * U / BandFoot;
			else { const float R = (U - BandFoot) / (1.f - BandFoot); T = BandFootRise + (1.f - BandFootRise) * R * R * (3.f - 2.f * R); }
			H += (Zb - 0.5f * Bd.Hf + Bd.Hf * T - H) * W;
		}
		return H;
	}

	// cm to add to the land at a point, before the slope cut, the rounding and the roads; OutCliff 0 .. 1 where a rock band stands,
	// OutScree 0 .. 1 a band's scree apron
	float Raw(float X, float Y, float& OutCliff, float* OutScree = nullptr)
	{
		OutCliff = 0.f;
		if (OutScree) *OutScree = 0.f;
		const float Keep = KeepAt(X, Y);
		if (Keep <= 0.f) return 0.f;
		const FVector2D P(X, Y);
		const FVector2D Q = Warp(P);
		const float We = JeebWorld::WaterEdge(X, Y);        // cm past the nearest water's edge (1e9 far from any)
		const float Shore = JeebWorld::CoastY(X) - Y;       // cm inland of the coast
		float V = 0.f, InRange = 0.f;
		const float North = Smooth(NorthFrom, NorthTo, X);
		if (North > 0.f)
		{
			float U, Band;
			float H = RangeShape(P, Q, We, Shore, U, Band);
			const float Cm = Smooth(0.12f, 0.38f, Perlin(P, 17000.f, 9.1f, 1.3f)) * Smooth(1800.f, 4000.f, H) * North;
			const float Old = OldCliffs() ? 1.f : FallKeep(P);
			float Hold = H, CliffOld = 0.f;
			if (Old > 0.f && Cm > 0.f)
			{
				const float Shift = 500.f * Perlin(Q, 9000.f, -3.3f, -1.1f);
				Hold = FMath::Lerp(H, FMath::Max(0.f, Terrace(H + Shift) - Shift), Cm);
				CliffOld = Cm * Smooth(0.5f, 1.f, Keep);
			}
			if (Old >= 1.f) { H = Hold; OutCliff = CliffOld; }
			else
			{
				float Wb = 0.f, Sc = 0.f;
				const float Hb = North > 0.5f ? ApplyBands(P, H, Wb, Sc) : H;
				Wb *= Smooth(0.5f, 1.f, Keep);
				H = Old > 0.f ? FMath::Lerp(Hb, Hold, Old) : Hb;
				OutCliff = Old > 0.f ? FMath::Lerp(Wb, CliffOld, Old) : Wb;
				if (OutScree) *OutScree = Sc * (1.f - Old) * Smooth(0.5f, 1.f, Keep);
			}
			V += North * (H - OldRange(P));
			InRange = North * FMath::Max(Smooth(0.f, 0.3f, U), Band);
		}
		const float Country = Smooth(-0.2f, 0.3f, Perlin(P, 52000.f, 2.6f, 9.4f));   // 0 plains .. 1 hill country
		float Roll = Country * (RollBig * Smooth(-0.5f, 0.6f, Perlin(Q, 23000.f, -4.2f, 0.9f)) + RollMid * (0.5f + 0.5f * Perlin(Q, 9500.f, 7.1f, 3.5f)))
			+ RollSmall * Perlin(P, 4300.f, -8.8f, 5.7f) * (0.3f + 0.7f * Country);
		Roll *= Smooth(2500.f, 11000.f, We) * Smooth(3500.f, 14000.f, Shore) * (1.f - InRange);
		V += Roll;
		return Keep * V;
	}

	// the sea, the rivers' valleys and banks over land H (what JeebTerrain::HeightAt does outside the towns)
	float Finish(float X, float Y, float H)
	{
		float Rd = 1.0e9f, Rh = 600.f;
		H = JeebWorld::SeaAndRivers(X, Y, H, &Rd, &Rh);
		return JeebWorld::UnderBankCap(X, Y, H, Rd);
	}

	// ------------------------------------------------------------------ the grid
	constexpr float RoadFlat = 400.f, RoadEaseMin = 1200.f, RoadEaseMax = 4500.f, RoadEaseBy = 3.5f;   // (the roads' corridors, as JeebHills')
	constexpr float RoadClearIn = 3500.f, RoadClearOut = 6500.f;   // no steep rock within, full steepness allowed past (cm from a road's middle)
	constexpr float OpenRoadGrade = 0.11f;   // tan 6.3 degrees: the steepest these roads climb (the forest roads round Oak Hill keep to 5: they have lower hills to cross)
	struct FRoad
	{
		TArray<FVector2D> Line;   // every 60 cm
		TArray<FVector2D> Pts;    // every ~5 m
		TArray<float> Want;       // the finished ground wanted there (cm, world)
		TArray<float> Ease;
		FBox2D Bounds = FBox2D(ForceInit);
		float Len = 0.f;
	};
	struct FGrid
	{
		int32 NI = 0, NJ = 0;
		TArray<float> V;       // the offset
		TArray<float> T;       // the finished ground on the grid points (away from the towns)
		TArray<float> S;       // (2026-12-11) the rock bands' scree aprons, 0 .. 1 (JeebOpen::CliffScree)
		TArray<FRoad> Roads;
		uint32 Hash = 0, RoadHash = 0;
		double Ms = 0.0;
		int32 Sloped = 0, Rounded = 0;
		float MaxCut = 0.f, MaxFill = 0.f;
		float GX(int32 i) const { return JeebWorld::MinX + i * Step; }
		float GY(int32 j) const { return JeebWorld::MinY + j * Step; }
		// a grid array laid flat across the world mesh's triangles (each cell split along its B-C diagonal, as AWorldTerrain)
		float Tri(const TArray<float>& A, float X, float Y) const
		{
			const float WX = (X - JeebWorld::MinX) / Step, WY = (Y - JeebWorld::MinY) / Step;
			const int32 i = FMath::Clamp(FMath::FloorToInt(WX), 0, NI - 2), j = FMath::Clamp(FMath::FloorToInt(WY), 0, NJ - 2);
			const float Fx = FMath::Clamp(WX - i, 0.f, 1.f), Fy = FMath::Clamp(WY - j, 0.f, 1.f);
			const float* D = A.GetData();
			const float Aa = D[i * NJ + j], B = D[(i + 1) * NJ + j], C = D[i * NJ + j + 1];
			if (Fx + Fy <= 1.f) return Aa + (B - Aa) * Fx + (C - Aa) * Fy;
			const float Dd = D[(i + 1) * NJ + j + 1];
			return Dd + (C - Dd) * (1.f - Fx) + (B - Dd) * (1.f - Fy);
		}
	};

	// ------------------------------------------------------------------ the roads' routes
	// A least-cost search over every second grid point (16 m), sixteen headings: a step costs its length times 1 + 30 x its grade squared
	// (11 degrees 2.1 times, 19 degrees 4.6 times: a road goes round a hill only when that is not much longer, since its corridor is levelled anyway), so a road follows valley floors and takes the lowest saddle;
	// never in water or within 15 m of it, on the beach, in the original square, in Oak Hill or through a Steele Creek building.
	struct FRouter
	{
		const FGrid& G;
		int32 NA, NB;
		TArray<uint8> Block;
		TArray<float> Pen;
		explicit FRouter(const FGrid& In) : G(In)
		{
			NA = (G.NI + 1) / 2; NB = (G.NJ + 1) / 2;
			Block.SetNumZeroed(NA * NB); Pen.SetNumZeroed(NA * NB);
			for (int32 a = 0; a < NA; ++a)
				for (int32 b = 0; b < NB; ++b)
				{
					const float X = G.GX(2 * a), Y = G.GY(2 * b);
					const float We = JeebWorld::WaterEdge(X, Y);
					bool bNo = a < 3 || b < 3 || a >= NA - 3 || b >= NB - 3 || We < 1500.f || JeebWorld::CoastY(X) - Y < 2000.f;
					bNo = bNo || FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < JeebTerrain::GroundHalf + 800.f;
					bNo = bNo || (JeebOakHill::Enabled() && JeebOakHill::InBox(X, Y, 1000.f));
					bNo = bNo || JeebSteele::OnBuilding(X, Y, 5.f);
					Block[a * NB + b] = bNo ? 1 : 0;
					Pen[a * NB + b] = 0.6f * Smooth(5000.f, 1500.f, We);
				}
		}
		FVector2D Pos(int32 n) const { return FVector2D(G.GX(2 * (n / NB)), G.GY(2 * (n % NB))); }
		float Z(int32 n) const { return G.T[(2 * (n / NB)) * G.NJ + 2 * (n % NB)]; }
		int32 Snap(const FVector2D& P) const
		{
			const int32 a0 = FMath::RoundToInt((P.X - JeebWorld::MinX) / (2.f * Step)), b0 = FMath::RoundToInt((P.Y - JeebWorld::MinY) / (2.f * Step));
			int32 Best = -1; float BestD = 1.0e18f;
			for (int32 a = FMath::Max(0, a0 - 8); a <= FMath::Min(NA - 1, a0 + 8); ++a)
				for (int32 b = FMath::Max(0, b0 - 8); b <= FMath::Min(NB - 1, b0 + 8); ++b)
				{
					if (Block[a * NB + b]) continue;
					const float D = FVector2D::DistSquared(P, FVector2D(G.GX(2 * a), G.GY(2 * b)));
					if (D < BestD) { BestD = D; Best = a * NB + b; }
				}
			return Best;
		}
		// the land's slope across a step from n heading (Dx, Dy) (tan; from the neighbouring search points, 16 m either side)
		float SideTan(int32 n, float Dx, float Dy) const
		{
			const int32 a = n / NB, b = n % NB;
			const int32 a0 = FMath::Max(a - 1, 0), a1 = FMath::Min(a + 1, NA - 1), b0 = FMath::Max(b - 1, 0), b1 = FMath::Min(b + 1, NB - 1);
			const float Gx = (Z(a1 * NB + b) - Z(a0 * NB + b)) / FMath::Max(1, a1 - a0) / (2.f * Step);
			const float Gy = (Z(a * NB + b1) - Z(a * NB + b0)) / FMath::Max(1, b1 - b0) / (2.f * Step);
			return FMath::Abs(-Gx * Dy + Gy * Dx);
		}
		// SideK (2026-12-11, owner: "please ensure the paths are on mostly flat ground and not on the sides of hills"): a step also costs SideK
		// x the land's side slope squared (tan) at both its ends. Grade alone made a road contour round a hill's flank, the cheapest climb and
		// the worst place for a road (its bench cut into the hillside, the uphill bank over it); with it a road keeps to valley floors, saddles
		// and ridge backs, crossing a slope head on where it must. 0: the old routes.
		TArray<FVector2D> Route(const FVector2D& From, const FVector2D& To, float SideK = 0.f) const
		{
			TArray<FVector2D> Out;
			const int32 S = Snap(From), E = Snap(To);
			if (S < 0 || E < 0) return Out;
			static const int32 Dirs[16][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1},{1,2},{1,-2},{-1,2},{-1,-2},{2,1},{2,-1},{-2,1},{-2,-1} };
			TArray<float> Cost; Cost.Init(1.0e18f, NA * NB);
			TArray<int32> From2; From2.Init(-1, NA * NB);
			struct FOpen { float F; int32 N; };
			auto Less = [](const FOpen& A, const FOpen& B) { return A.F != B.F ? A.F < B.F : A.N < B.N; };   // (ties by index: the same on every machine)
			TArray<FOpen> Heap;
			const FVector2D Goal = Pos(E);
			Cost[S] = 0.f;
			Heap.HeapPush(FOpen{ float(FVector2D::Distance(Pos(S), Goal)), S }, Less);
			while (Heap.Num())
			{
				FOpen Cur; Heap.HeapPop(Cur, Less, EAllowShrinking::No);
				if (Cur.N == E) break;
				const FVector2D Pc = Pos(Cur.N);
				if (Cur.F > Cost[Cur.N] + float(FVector2D::Distance(Pc, Goal)) + 1.f) continue;   // (an old entry)
				const int32 a = Cur.N / NB, b = Cur.N % NB;
				const float Zc = Z(Cur.N);
				for (const auto& D : Dirs)
				{
					const int32 a2 = a + D[0], b2 = b + D[1];
					if (a2 < 0 || b2 < 0 || a2 >= NA || b2 >= NB) continue;
					const int32 N2 = a2 * NB + b2;
					if (Block[N2]) continue;
					// the points a long or slanted step passes
					const int32 Sa = FMath::Sign(D[0]), Sb = FMath::Sign(D[1]);
					if (D[0] != 0 && D[1] != 0 && (Block[(a + Sa) * NB + b] || Block[a * NB + b + Sb] || Block[(a + Sa) * NB + b + Sb])) continue;
					const float L = 2.f * Step * FMath::Sqrt(float(D[0] * D[0] + D[1] * D[1]));
					const float Grade = FMath::Abs(Z(N2) - Zc) / L;
					float Side2 = 0.f;
					if (SideK > 0.f)
					{
						const float Dl = 2.f * Step / L, Dx = D[0] * Dl, Dy = D[1] * Dl;   // (the step's unit heading)
						Side2 = 0.5f * (FMath::Square(SideTan(Cur.N, Dx, Dy)) + FMath::Square(SideTan(N2, Dx, Dy)));
					}
					const float C = Cost[Cur.N] + L * (1.f + 30.f * Grade * Grade + SideK * Side2 + Pen[N2]);
					if (C >= Cost[N2]) continue;
					Cost[N2] = C; From2[N2] = Cur.N;
					Heap.HeapPush(FOpen{ C + float(FVector2D::Distance(Pos(N2), Goal)), N2 }, Less);
				}
			}
			if (From2[E] < 0 && E != S) return Out;
			TArray<FVector2D> Nodes;
			for (int32 N = E; N >= 0; N = From2[N]) { Nodes.Add(Pos(N)); if (N == S) break; }
			Algo::Reverse(Nodes);
			// control points: the exact ends, every third point between (48 m), eased twice toward their neighbours (never toward water)
			TArray<FVector2D> Ctrl = { From };
			for (int32 i = 2; i + 2 < Nodes.Num(); i += 3) Ctrl.Add(Nodes[i]);
			Ctrl.Add(To);
			for (int32 Pass = 0; Pass < 2; ++Pass)
				for (int32 i = 1; i + 1 < Ctrl.Num(); ++i)
				{
					const FVector2D W = Ctrl[i] + 0.3f * (0.5f * (Ctrl[i - 1] + Ctrl[i + 1]) - Ctrl[i]);
					if (JeebWorld::WaterEdge(W.X, W.Y) > 1500.f) Ctrl[i] = W;
				}
			if (Ctrl.Num() >= 3) Out = JeebTerrain::SmoothPath(Ctrl, false);
			return Out;
		}
	};

	// no slope over MaxSlope (times Allow): the ground is cut down to the lowest cone of that slope standing on any point (two sweeps each
	// way of an 8-neighbour chamfer); the points that keep their height (Fixed) only limit their neighbours
	void CutSlopes(const FGrid& G, TArray<float>& T, const TArray<float>& Allow, const TArray<uint8>& Fixed)
	{
		const int32 NI = G.NI, N = G.NJ;
		// (2026-12-05, owner: jagged pyramid ridges on ordinary hills) sixteen directions, not eight: the knight-move neighbours (2.24 steps
		// away) make each cone a near-round 16-sided one, so its faces no longer meet in long straight creases
		const float S1 = MaxSlope * Step, S2 = S1 * 1.41421356f, S5 = S1 * 2.23606798f;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 i = 0; i < NI; ++i)
				for (int32 j = 0; j < N; ++j)
				{
					const int32 k = i * N + j;
					if (Fixed[k]) continue;
					float& Here = T[k];
					if (i > 0) { Here = FMath::Min(Here, T[k - N] + S1 * Allow[k]); if (j > 0) Here = FMath::Min(Here, T[k - N - 1] + S2 * Allow[k]); if (j + 1 < N) Here = FMath::Min(Here, T[k - N + 1] + S2 * Allow[k]); }
					if (j > 0) Here = FMath::Min(Here, T[k - 1] + S1 * Allow[k]);
					if (i > 0) { if (j > 1) Here = FMath::Min(Here, T[k - N - 2] + S5 * Allow[k]); if (j + 2 < N) Here = FMath::Min(Here, T[k - N + 2] + S5 * Allow[k]); }
					if (i > 1) { if (j > 0) Here = FMath::Min(Here, T[k - 2 * N - 1] + S5 * Allow[k]); if (j + 1 < N) Here = FMath::Min(Here, T[k - 2 * N + 1] + S5 * Allow[k]); }
				}
			for (int32 i = NI - 1; i >= 0; --i)
				for (int32 j = N - 1; j >= 0; --j)
				{
					const int32 k = i * N + j;
					if (Fixed[k]) continue;
					float& Here = T[k];
					if (i + 1 < NI) { Here = FMath::Min(Here, T[k + N] + S1 * Allow[k]); if (j + 1 < N) Here = FMath::Min(Here, T[k + N + 1] + S2 * Allow[k]); if (j > 0) Here = FMath::Min(Here, T[k + N - 1] + S2 * Allow[k]); }
					if (j + 1 < N) Here = FMath::Min(Here, T[k + 1] + S1 * Allow[k]);
					if (i + 1 < NI) { if (j + 2 < N) Here = FMath::Min(Here, T[k + N + 2] + S5 * Allow[k]); if (j > 1) Here = FMath::Min(Here, T[k + N - 2] + S5 * Allow[k]); }
					if (i + 2 < NI) { if (j + 1 < N) Here = FMath::Min(Here, T[k + 2 * N + 1] + S5 * Allow[k]); if (j > 0) Here = FMath::Min(Here, T[k + 2 * N - 1] + S5 * Allow[k]); }
				}
		}
	}

	FGrid BuildGrid()
	{
		const double T0 = FPlatformTime::Seconds();
		FGrid G;
		G.NI = FMath::RoundToInt((JeebWorld::MaxX - JeebWorld::MinX) / Step) + 1;
		G.NJ = FMath::RoundToInt((JeebWorld::MaxY - JeebWorld::MinY) / Step) + 1;
		const int32 NI = G.NI, N = G.NJ, Num = NI * N;
		TArray<float> L0, Cliff, Allow, Keep;
		TArray<uint8> Fixed;
		L0.SetNumUninitialized(Num); Cliff.SetNumZeroed(Num); Allow.SetNumUninitialized(Num); Keep.SetNumUninitialized(Num); Fixed.SetNumZeroed(Num);
		G.V.SetNumZeroed(Num); G.T.SetNumUninitialized(Num); G.S.SetNumZeroed(Num);
		for (int32 i = 0; i < NI; ++i)
			for (int32 j = 0; j < N; ++j)
			{
				const int32 k = i * N + j;
				const float X = G.GX(i), Y = G.GY(j);
				L0[k] = JeebTerrain::LandBeforeWater(X, Y);
				Keep[k] = KeepAt(X, Y);
				G.V[k] = Raw(X, Y, Cliff[k], &G.S[k]);
				Fixed[k] = Keep[k] < 0.01f ? 1 : 0;
				if (Fixed[k]) G.V[k] = 0.f;
				// (a town site is a level disc of the land, but Oak Hill's hills are laid on afterwards and Birch Grove lies in their rim:
				// inside each disc the hills are taken off again, so the site is level)
				const float InTown = 1.f - TownKeep(FVector2D(X, Y));
				if (InTown > 0.f) { const float Hh = JeebHills::Offset(X, Y); if (Hh != 0.f) { G.V[k] -= Hh * InTown; Fixed[k] = 0; } }
				Allow[k] = FMath::Lerp(1.f, CliffSlope / MaxSlope, Cliff[k]);
				// (2026-11-25, the sea cliffs, MapRework.h: from 65 m inland of the coast line to the sea the slope cut and the rounding leave the ground alone)
				if (JeebWorld::SeaCliffNear(X, Y, 9000.f) > 0.f || JeebRework::NearNeedles(X, Y, 2400.f)) { Cliff[k] = 1.f; Allow[k] = 80.f; }
			}
		auto Finished = [&]() { for (int32 i = 0; i < NI; ++i) for (int32 j = 0; j < N; ++j) { const int32 k = i * N + j; G.T[k] = Finish(G.GX(i), G.GY(j), L0[k] + G.V[k]); } };
		// The slope cut is made on the finished ground (rivers and coast applied) and taken off the offset; near water the land answers
		// less than one for one, so it is done twice
		auto Cut = [&](int32 Times)
		{
			TArray<float> Was;
			for (int32 t = 0; t < Times; ++t)
			{
				Finished();
				Was = G.T;
				CutSlopes(G, G.T, Allow, Fixed);
				for (int32 k = 0; k < Num; ++k) if (!Fixed[k] && G.T[k] < Was[k] - 0.5f) { G.V[k] -= Was[k] - G.T[k]; ++G.Sloped; }
			}
		};
		// Rounded tops (owner, 2026-11-22, of the hills round Oak Hill: "hills like this that end in a point ... I want them all rounded
		// off"; the same here): the ground is eased down, never up, toward its own 40 m average, so convex places (summits, ridge lines,
		// the cut's cone tips) sink and round off while valleys keep their shape. The rock bands keep their edges; RoadW keeps the roads.
		auto Round = [&](int32 Passes, const TArray<float>* RoadW)
		{
			constexpr int32 R = 2;
			TArray<float> Tmp, Avg; Tmp.SetNumUninitialized(Num); Avg.SetNumUninitialized(Num);
			for (int32 Pass = 0; Pass < Passes; ++Pass)
			{
				Finished();
				for (int32 i = 0; i < NI; ++i)
					for (int32 j = 0; j < N; ++j) { float S = 0.f; for (int32 b = -R; b <= R; ++b) S += G.T[i * N + FMath::Clamp(j + b, 0, N - 1)]; Tmp[i * N + j] = S / (2 * R + 1); }
				for (int32 i = 0; i < NI; ++i)
					for (int32 j = 0; j < N; ++j) { float S = 0.f; for (int32 a = -R; a <= R; ++a) S += Tmp[FMath::Clamp(i + a, 0, NI - 1) * N + j]; Avg[i * N + j] = S / (2 * R + 1); }
				for (int32 k = 0; k < Num; ++k)
				{
					if (Fixed[k] || Avg[k] >= G.T[k]) continue;
					const float Share = Keep[k] * (1.f - Cliff[k]) * (RoadW ? 1.f - (*RoadW)[k] : 1.f);
					if (Share <= 0.f) continue;
					G.V[k] -= (G.T[k] - Avg[k]) * Share;
					if (Pass == 0 && G.T[k] - Avg[k] > 80.f) ++G.Rounded;
				}
			}
		};
		Cut(2);
		Round(2, nullptr);
		Finished();

		// ---- the roads, routed on that ground
		{
			const FRouter Router(G);
			auto TownAt = [](const TCHAR* Name) { for (const JeebWorld::FTown& T : JeebWorld::Towns()) if (FCString::Strcmp(T.Name, Name) == 0) return SiteMid(T.Pos); return FVector2D::ZeroVector; };
			auto Add = [&](const TCHAR* What, const FVector2D& From, const FVector2D& To, float SideK = JeebOpen::RoadSideK())
			{
				FRoad R;
				R.Line = Router.Route(From, To, SideK);
				for (int32 i = 1; i < R.Line.Num(); ++i) R.Len += FVector2D::Distance(R.Line[i], R.Line[i - 1]);
				UE_LOG(LogTemp, Log, TEXT("JEEBOPEN road %s: from %.0f %.0f to %.0f %.0f, %.0f m%s"), What, From.X, From.Y, To.X, To.Y, R.Len / 100.f, R.Line.Num() < 2 ? TEXT(" (NO ROUTE: left out)") : TEXT(""));
				if (R.Line.Num() >= 2) G.Roads.Add(MoveTemp(R));
			};
			const TArray<TArray<FVector2D>>& F = JeebOakForest::RoadLines();
			const FVector2D Birch = TownAt(TEXT("Birch Grove"));
			if (F.Num() > 0) Add(TEXT("Oak Hill north road to Silver Point"), F[0].Last(), TownAt(TEXT("Silver Point")), 0.f);   // (no side-slope cost: Silver Point's mountain is shaped round the line this road comes in on, SM::Entry)
			if (F.Num() > 1) Add(TEXT("Oak Hill east road to Anchorage"), F[1].Last(), TownAt(TEXT("Anchorage")));
			// Steele Creek's long road north: a fork where it passes nearest Birch Grove
			{
				const JeebSteele::FStreet* Long = nullptr;
				for (const JeebSteele::FStreet& St : JeebSteele::Streets()) if (!Long || St.Pts.Num() > Long->Pts.Num()) Long = &St;
				if (Long && Long->Pts.Num() > 800)
				{
					FVector2D Fork = Long->Pts[0]; float Best = 1.0e18f;
					for (const FVector2D& Q : Long->Pts) { const float D = FVector2D::DistSquared(Q, Birch); if (D < Best && JeebWorld::WaterEdge(Q.X, Q.Y) > 4500.f) { Best = D; Fork = Q; } }   // (not on the river bank at its north end: the fork needs room to be levelled)
					Add(TEXT("Steele Creek's road to Birch Grove"), Fork, Birch);
				}
			}
			Add(TEXT("Birch Grove to Palmer Square"), Birch, TownAt(TEXT("Palmer Square")));
			// north from Birch Grove to the river's east branch, opposite the end of Oak Hill's south-east road (no bridge or ford yet)
			if (F.Num() > 2 && F[2].Num() > 60)
			{
				const FVector2D E = F[2].Last(), Dir = (E - F[2][F[2].Num() - 50]).GetSafeNormal();
				// (2026-12-11: straight on first, then turning a little either way, until the far bank found is one Birch Grove can reach by
				// land: with the Birch Grove road rerouted off a hillside, straight on crossed a second water and the road was left out)
				bool bDone = false;
				for (const float Turn : { 0.f, 10.f, -10.f, 20.f, -20.f, 30.f, -30.f, 45.f, -45.f })
				{
					const FVector2D Dr = Dir.GetRotated(Turn);
					bool bWet = false; FVector2D Across = FVector2D::ZeroVector;
					for (float D = 500.f; D < 20000.f; D += 500.f)
					{
						const FVector2D Q = E + Dr * D;
						if (JeebWorld::InWater(Q.X, Q.Y)) bWet = true;
						else if (bWet && JeebWorld::WaterEdge(Q.X, Q.Y) > 1700.f) { Across = Q; break; }
					}
					if (Across.IsZero() || Router.Route(Birch, Across, JeebOpen::RoadSideK()).Num() < 2) continue;
					Add(TEXT("Birch Grove north to the east branch (opposite Oak Hill's south-east road)"), Birch, Across);
					bDone = true;
					break;
				}
				if (!bDone) UE_LOG(LogTemp, Warning, TEXT("JEEBOPEN no far bank found past Oak Hill's south-east road: the Birch Grove north road is left out"));
			}
		}

		// ---- each road's height: the ground softened over 20 m either way, then no steeper than JeebHills::RoadGrade (halfway between the
		// highest and the lowest such line through it, so it cuts through rises and runs on a bank over dips); its ends meet the ground
		TArray<float> RoadW; RoadW.SetNumZeroed(Num);
		if (G.Roads.Num())
		{
			TArray<float> T1 = G.T;   // (the ground without the roads)
			for (FRoad& R : G.Roads)
			{
				for (int32 i = 0; i < R.Line.Num(); i += 8) R.Pts.Add(R.Line[i]);
				if (R.Pts.Last() != R.Line.Last()) R.Pts.Add(R.Line.Last());
				const int32 M = R.Pts.Num();
				TArray<float> S, Base, Tt;
				S.SetNum(M); Base.SetNum(M); Tt.SetNum(M);
				for (int32 i = 0; i < M; ++i)
				{
					S[i] = i ? S[i - 1] + float(FVector2D::Distance(R.Pts[i], R.Pts[i - 1])) : 0.f;
					Base[i] = G.Tri(T1, R.Pts[i].X, R.Pts[i].Y);
				}
				for (int32 i = 0; i < M; ++i)
				{
					float Sum = 0.f, W = 0.f;
					for (int32 k = i; k >= 0 && S[i] - S[k] < 2000.f; --k) { Sum += Base[k]; W += 1.f; }
					for (int32 k = i + 1; k < M && S[k] - S[i] < 2000.f; ++k) { Sum += Base[k]; W += 1.f; }
					Tt[i] = Sum / W;
				}
				Tt[0] = Base[0]; Tt[M - 1] = Base[M - 1];   // (the ends lie on the ground as it is: the road it carries on from, the town's level ground; the climb limit then eases the rest to them)
				TArray<float> Lo = Tt, Hi = Tt;
				for (int32 i = 1; i < M; ++i) { const float D = (S[i] - S[i - 1]) * OpenRoadGrade; Lo[i] = FMath::Min(Lo[i], Lo[i - 1] + D); Hi[i] = FMath::Max(Hi[i], Hi[i - 1] - D); }
				for (int32 i = M - 2; i >= 0; --i) { const float D = (S[i + 1] - S[i]) * OpenRoadGrade; Lo[i] = FMath::Min(Lo[i], Lo[i + 1] + D); Hi[i] = FMath::Max(Hi[i], Hi[i + 1] - D); }
				R.Want.SetNum(M); R.Ease.SetNum(M);
				for (int32 i = 0; i < M; ++i)
				{
					const float W = 0.5f * (Lo[i] + Hi[i]);
					// (and inside the cones of that climb standing on both ends, so the road arrives on the ground as it is: the road it
					// carries on from, the town's level ground. The mean alone left it up to 11 m over Birch Grove's middle)
					const float FromA = S[i] * OpenRoadGrade, FromB = (S[M - 1] - S[i]) * OpenRoadGrade;
					R.Want[i] = FMath::Clamp(FMath::Clamp(W, Base[0] - FromA, Base[0] + FromA), Base[M - 1] - FromB, Base[M - 1] + FromB);
					const float Diff = R.Want[i] - Base[i];
					G.MaxCut = FMath::Max(G.MaxCut, -Diff); G.MaxFill = FMath::Max(G.MaxFill, Diff);
					R.Ease[i] = FMath::Clamp(RoadEaseBy * FMath::Abs(Diff), RoadEaseMin, RoadEaseMax);
				}
				R.Bounds = FBox2D(R.Pts).ExpandBy(RoadClearOut + 100.f);
			}
			// each road's corridor mixed into the offset by weights that grow without end on the road (as JeebHills), so where roads meet the
			// ground stays smooth; never inside Oak Hill's or Steele Creek's own ground, the towns' level discs or by the water
			for (int32 i = 0; i < NI; ++i)
				for (int32 j = 0; j < N; ++j)
				{
					const int32 k = i * N + j;
					const FVector2D P(G.GX(i), G.GY(j));
					float Sum = G.V[k], Weight = 1.f, Clear = 1.f, Wmax = 0.f;
					for (const FRoad& R : G.Roads)
					{
						if (!R.Bounds.IsInside(P)) continue;
						float Best = 1.0e18f; int32 BestI = 0; float BestT = 0.f;
						for (int32 s = 0; s + 1 < R.Pts.Num(); ++s)
						{
							const FVector2D A = R.Pts[s], AB = R.Pts[s + 1] - A;
							const float Tq = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
							const float D2 = FVector2D::DistSquared(P, A + AB * Tq);
							if (D2 < Best) { Best = D2; BestI = s; BestT = Tq; }
						}
						const float D = FMath::Sqrt(Best);
						Clear *= Smooth(RoadClearIn, RoadClearOut, D);
						const float Ease = FMath::Lerp(R.Ease[BestI], R.Ease[BestI + 1], BestT);
						if (D >= RoadFlat + Ease) continue;
						float W = 1.f - Smooth(RoadFlat, RoadFlat + Ease, D);
						W *= Smooth(1200.f, 3000.f, JeebWorld::WaterEdge(P.X, P.Y));
						if (JeebOakHill::InBox(P.X, P.Y, 1500.f) || JeebSteele::InBox(P.X, P.Y, 500.f) || FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)) < JeebTerrain::GroundHalf + 1500.f) W = 0.f;
						if (W <= 0.f) continue;
						const float Odds = FMath::Min(W / FMath::Max(1.f - W, 1e-5f), 1.0e5f);
						Sum += Odds * (FMath::Lerp(R.Want[BestI], R.Want[BestI + 1], BestT) - L0[k]); Weight += Odds;
						Wmax = FMath::Max(Wmax, W);
					}
					G.V[k] = Sum / Weight;
					RoadW[k] = Wmax;
					if (Wmax > 0.f) Fixed[k] = 0;   // (a road's corridor is shaped even through the rim of Oak Hill's hills)
					Allow[k] = FMath::Lerp(1.f, Allow[k], Clear);   // (no steep rock by a road)
					Cliff[k] *= Clear; G.S[k] *= Clear;

				}
			Cut(1);
			Round(1, &RoadW);
		}
		// (2026-11-22, owner: "a lot of straight lines to make the hills ... it doesn't look natural") the slope cut leaves eight-sided cones
		// whose faces meet in long straight creases, and the 8 m mesh drew them as hard ridge lines. Now three passes of a 5x5 blur (about
		// 25 m across together) where the offset is free all round round every crease into a curve; the rock bands take half of it (they
		// stay steep and climbable, their edges softened), roads and the town sites none. A blur never makes ground steeper than it was.
		{
			constexpr int32 R = 2;
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				TArray<float> Was = G.V, Tmp; Tmp.SetNumUninitialized(Num);
				for (int32 i = 0; i < NI; ++i)
					for (int32 j = 0; j < N; ++j) { float S = 0.f; for (int32 b = -R; b <= R; ++b) S += Was[i * N + FMath::Clamp(j + b, 0, N - 1)]; Tmp[i * N + j] = S / (2 * R + 1); }
				for (int32 i = R; i + R < NI; ++i)
					for (int32 j = R; j + R < N; ++j)
					{
						const int32 k = i * N + j;
						if (Fixed[k]) continue;
						bool bFree = true; float S = 0.f;
						for (int32 a = -R; a <= R && bFree; ++a) { bFree &= !Fixed[k + a * N - R] && !Fixed[k + a * N + R] && !Fixed[k + a * N]; S += Tmp[k + a * N]; }
						if (!bFree) continue;
						const float Hold = FMath::Max3(Cliff[k] * 0.5f, RoadW[k], 1.f - FMath::Clamp(Keep[k] * 3.f, 0.f, 1.f));
						G.V[k] = FMath::Lerp(S / (2 * R + 1), Was[k], Hold);
					}
			}
		}
		for (int32 k = 0; k < Num; ++k) if (Fixed[k]) { G.V[k] = 0.f; G.S[k] = 0.f; }
		Finished();
		G.Hash = FCrc::MemCrc32(G.V.GetData(), G.V.Num() * sizeof(float));
		for (const FRoad& R : G.Roads) G.RoadHash = FCrc::MemCrc32(R.Line.GetData(), R.Line.Num() * sizeof(FVector2D), G.RoadHash);
		G.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		return G;
	}

	const FGrid& Grid()
	{
		static const FGrid G = BuildGrid();
		return G;
	}
}

float JeebOpen::Offset(float X, float Y)
{
	if (X < JeebWorld::MinX || Y < JeebWorld::MinY || X > JeebWorld::MaxX || Y > JeebWorld::MaxY) return 0.f;   // (the edge points themselves take the grid: the map's rim keeps its height)
	const FGrid& G = Grid();
	return G.Tri(G.V, X, Y);
}
float JeebOpen::CliffScree(float X, float Y)
{
	if (OldCliffs() || X < NorthFrom || X < JeebWorld::MinX || Y < JeebWorld::MinY || X > JeebWorld::MaxX || Y > JeebWorld::MaxY) return 0.f;
	const FGrid& G = Grid();
	return G.S.Num() ? FMath::Clamp(G.Tri(G.S, X, Y), 0.f, 1.f) : 0.f;
}

// ------------------------------------------------------------------ Silver Point's mountain (2026-11-27, agent mountain; OpenWorld.h)
namespace
{
	namespace SM
	{
		using JeebOpen::SilverTop;
		constexpr float Rs = 7400.f;        // the level top's radius (the cobbles reach 64 m, the walls 60 m)
		constexpr float Re = 7700.f;        // where the road meets the village (on the Oak Hill road's old line)
		constexpr float Hb = 200.f;         // the slopes' foot (the land round it wins where it is higher)
		constexpr float RoadRun = 29600.f, SideRun = 31500.f, RoadExp = 1.0f, SideExp = 1.6f;   // (round 2: the road side can reach no further than the old road's start, the far side no further than the caves)   // the slopes: run from the top's edge to the foot, and the profile's curve
		constexpr float LegDeg = 58.f, Hairpin = 800.f, Bench = 300.f, Bank = 1.3f;   // the road: its legs' ends either side of the way in, hairpin radius, level half width, steepest bank (52 deg: round 2, the legs stacked closer on the steeper peak; the cuts between them are rock)
		constexpr float CliffFull = 42.f, CliffNone = 64.f;   // degrees from the cliff's middle (opposite the way in)
		constexpr float Lip = 8400.f;        // cm from the middle to the cliff's lip, on average
		thread_local bool tBuilding = false;
		constexpr float BankNear = 900.f, BankFar = 2600.f;   // a road bank's reach past the bench: whole to the first, gone by the second

		float Ang(float A) { return FMath::UnwindRadians(A); }
		// (2026-12-08, agent terrain: "reads as a flat-topped mesa", "the cliff looks terraced"; a repeat, so the method changed: the shape is
		// measured from the dumped heights (-MountScan, Tools/mount_profile.js) and its new parts are data, Content/Data/SilverShape.ini,
		// read once at start the same on every machine, so they are tried without a build.) Peaks: summit horns over the flanks, each a
		// concave cone from a fixed top with arêtes, held under a guard cone rising from just past the village's edge. Cliff: its ledges
		// tilt along the face, change their drops and pinch out away from the ladders, and fall outward a little, so they never read as
		// level rings. Wall: the cliff stone's horizontal beds give way to upright joints and buttresses. -OldSilverShape: the old way.
		struct FPeak { float Bearing = 0.f, Dist = 0.f, Top = 0.f, Base = 1.f, Drop = 1.f, Exp = 1.f, A1 = 0.f, A3 = 0.f, A5 = 0.f, Ph = 0.f, Guard = 2.f, Exp2 = 1.f; };
		struct FShapeCfg
		{
			bool bOn = false;
			bool bPeakMap = false;   // (PeakMap = 1: the peaks come from Content/Data/SilverPeaks.r16, Tools/silver_peaks.js, not the Peak lines)
			TArray<FPeak> Peaks;
			float Dip = 0.f, DropVar = 0.f, Pinch = 0.f, PinchFrom = 26.f, TreadFall = 0.f, WallBed = 1.f, WallJoint = 0.f, PitFill = 0.f;
			float WearSlope = 0.f, WearRadius = 1400.f, WearTalus = 50.f, WearKeepFrom = 24.f, WearKeepTo = 30.f; int32 WearPasses = 0;   // (2026-12-09: Wear = slope, radius m, settle passes, settle degrees)
			uint32 Hash = 0;
		};
		const FShapeCfg& Cfg()
		{
			static const FShapeCfg C = []()
			{
				FShapeCfg R;
#if !UE_BUILD_SHIPPING
				if (FParse::Param(FCommandLine::Get(), TEXT("OldSilverShape"))) { UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT shape: -OldSilverShape, the old horns and cliff")); return R; }
#endif
				FString Txt;
				if (!FFileHelper::LoadFileToString(Txt, *(FPaths::ProjectContentDir() / TEXT("Data/SilverShape.ini")))) { UE_LOG(LogTemp, Warning, TEXT("JEEBMOUNT shape: Data/SilverShape.ini missing: the old horns and cliff")); return R; }
				TArray<FString> Lines; Txt.ParseIntoArrayLines(Lines);
				for (FString L : Lines)
				{
					int32 Sc; if (L.FindChar(TEXT(';'), Sc)) L.LeftInline(Sc);
					FString K, V; if (!L.TrimStartAndEnd().Split(TEXT("="), &K, &V)) continue;
					K.TrimStartAndEndInline(); V.TrimStartAndEndInline();
					TArray<FString> Parts; V.ParseIntoArray(Parts, TEXT(","));
					TArray<float> N; for (const FString& Pt : Parts) N.Add(FCString::Atof(*Pt.TrimStartAndEnd()));
					if (N.Num() == 0) continue;
					R.Hash = FCrc::StrCrc32(*L, R.Hash);
					if (K == TEXT("Peak") && N.Num() >= 11) { FPeak P; P.Bearing = N[0]; P.Dist = N[1] * 100.f; P.Top = N[2] * 100.f; P.Base = FMath::Max(N[3] * 100.f, 100.f); P.Drop = N[4] * 100.f; P.Exp = N[5]; P.A1 = N[6]; P.A3 = N[7]; P.A5 = N[8]; P.Ph = N[9]; P.Guard = N[10]; P.Exp2 = N.Num() > 11 ? N[11] : P.Exp; R.Peaks.Add(P); }
					else if (K == TEXT("CliffDip")) R.Dip = N[0];
					else if (K == TEXT("CliffDropVar")) R.DropVar = N[0] * 100.f;
					else if (K == TEXT("CliffPinch")) R.Pinch = N[0];
					else if (K == TEXT("CliffPinchFrom")) R.PinchFrom = N[0];
					else if (K == TEXT("CliffTreadFall")) R.TreadFall = N[0];
					else if (K == TEXT("WallBed")) R.WallBed = N[0];
					else if (K == TEXT("WallJoint")) R.WallJoint = N[0] * 100.f;
					else if (K == TEXT("PitFill")) R.PitFill = N[0];
					else if (K == TEXT("PeakMap")) R.bPeakMap = N[0] > 0.5f;
					else if (K == TEXT("Wear") && N.Num() >= 4) { R.WearSlope = N[0]; R.WearRadius = FMath::Clamp(N[1] * 100.f, 400.f, 3000.f); R.WearPasses = FMath::Clamp(FMath::RoundToInt(N[2]), 0, 60); R.WearTalus = FMath::Clamp(N[3], 30.f, 80.f); if (N.Num() >= 6) { R.WearKeepFrom = N[4]; R.WearKeepTo = FMath::Max(N[5], N[4] + 0.01f); } }
				}
				R.bOn = true;
				UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT shape: %d peaks (map %d), cliff dip %.3f, drop var %.0f cm, pinch %.2f from %.0f deg, tread fall %.2f, wall beds %.2f, joints %.0f cm, pit fill %.0f; hash=%08x"),
					R.Peaks.Num(), R.bPeakMap ? 1 : 0, R.Dip, R.DropVar, R.Pinch, R.PinchFrom, R.TreadFall, R.WallBed, R.WallJoint, R.PitFill, R.Hash);
				return R;
			}();
			return C;
		}
		const FVector2D& Mid()
		{
			static const FVector2D C = []() { for (const JeebWorld::FTown& T : JeebWorld::Towns()) if (FCString::Strcmp(T.Name, TEXT("Silver Point")) == 0) return SiteMid(T.Pos); return FVector2D(1.0e9f, 1.0e9f); }();
			return C;
		}
		// the Oak Hill road's old line in: where it crosses the foot and the village's edge, and the bearing it comes in on
		struct FEntry { int32 Road = -1, iF = -1, iE = -1, iIn = -1; float PhiE = -0.5f * PI; };
		float RunAt(float Phi, float PhiE, float* OutExp = nullptr, float* OutRoadW = nullptr)
		{
			const float Dr = FMath::RadiansToDegrees(FMath::Abs(Ang(Phi - PhiE)));
			const float W = 1.f - Smooth(80.f, 100.f, Dr);
			if (OutExp) *OutExp = FMath::Lerp(SideExp, RoadExp, W);
			if (OutRoadW) *OutRoadW = W;
			const FVector2D D(FMath::Cos(Phi), FMath::Sin(Phi));
			return FMath::Lerp(SideRun, RoadRun, W) * (1.f + 0.1f * FMath::PerlinNoise2D(D * 1.6f + FVector2D(3.1f, -2.7f)) + 0.05f * FMath::PerlinNoise2D(D * 4.3f + FVector2D(-7.4f, 1.9f)));
		}
		const FEntry& Entry()
		{
			static const FEntry E = []()
			{
				FEntry R;
				const FGrid& G = Grid();
				const FVector2D C = Mid();
				for (int32 r = 0; r < G.Roads.Num(); ++r) if (FVector2D::Distance(G.Roads[r].Line.Last(), C) < 300.f) R.Road = r;
				if (R.Road < 0) return R;
				const TArray<FVector2D>& L = G.Roads[R.Road].Line;
				for (int32 i = 0; i < L.Num(); ++i)
				{
					const float D = FVector2D::Distance(L[i], C);
					if (R.iE < 0 && D < Re) R.iE = i;
					if (R.iIn < 0 && D < Re - 900.f) R.iIn = i;
				}
				if (R.iE < 0 || R.iIn < 0) { R.Road = -1; return R; }
				const FVector2D De = L[R.iE] - C;
				R.PhiE = FMath::Atan2(De.Y, De.X);
				for (int32 i = 0; i < R.iE; ++i)
				{
					const FVector2D D = L[i] - C;
					if (D.Size() < Rs + RunAt(FMath::Atan2(D.Y, D.X), R.PhiE) + 600.f) { R.iF = i; break; }
				}
				if (R.iF < 1) R.Road = -1;
				return R;
			}();
			return E;
		}
		// (2026-11-28, owner: a hand-shaped mountain) the painted height map, Content/Data/SilverMount.r16 (Tools/silver_heightmap.js): the
		// massif's smooth shape, in the mountain's own frame (+X along the way in). Integers in the file, the same float maths on every machine.
		struct FMap { int32 N = 0, Cell = 200; TArray<uint16> V; };
		const FMap& Map()
		{
			static const FMap M = []()
			{
				FMap R; TArray<uint8> B;
				const FString Path = FPaths::ProjectContentDir() / TEXT("Data/SilverMount.r16");
				if (!FFileHelper::LoadFileToArray(B, *Path) || B.Num() < 16 || FMemory::Memcmp(B.GetData(), "SMH1", 4) != 0)
				{ UE_LOG(LogTemp, Error, TEXT("JEEBMOUNT map: %s missing or bad: the mountain is flat"), *Path); return R; }
				int32 Hd[3]; FMemory::Memcpy(Hd, B.GetData() + 4, 12);
				if (B.Num() < 16 + Hd[0] * Hd[0] * 2) return R;
				R.N = Hd[0]; R.Cell = Hd[1]; R.V.SetNumUninitialized(R.N * R.N);
				FMemory::Memcpy(R.V.GetData(), B.GetData() + 16, R.N * R.N * 2);
				UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT map: %dx%d at %d cm; hash=%08x"), R.N, R.N, R.Cell, FCrc::MemCrc32(R.V.GetData(), R.V.Num() * 2));
				return R;
			}();
			return M;
		}
		// the map's height (world cm) at a point given in the mountain's frame (Lx along the way in, Ly to its left), from the centre
		float MapLocal(float Lx, float Ly)
		{
			const FMap& M = Map();
			if (M.N < 2) return Hb;
			const float Hf = 0.5f * (M.N - 1);
			const float Gx = FMath::Clamp(Lx / M.Cell + Hf, 0.f, M.N - 1.001f), Gy = FMath::Clamp(Ly / M.Cell + Hf, 0.f, M.N - 1.001f);
			const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
			const float Fx = Gx - I, Fy = Gy - J;
			const uint16* D = M.V.GetData(); const int32 N = M.N;
			return Hb + FMath::Lerp(FMath::Lerp(float(D[I * N + J]), float(D[(I + 1) * N + J]), Fx), FMath::Lerp(float(D[I * N + J + 1]), float(D[(I + 1) * N + J + 1]), Fx), Fy);
		}
		float MapPolar(float R, float Phi, float PhiE) { const float A = Phi - PhiE; return MapLocal(R * FMath::Cos(A), R * FMath::Sin(A)); }
		// the summit peaks (SilverShape.ini Peak lines; Tools/mount_profile.js --proto has the same formula without the noise): the highest of
		// them at P, or very low where none reaches. R is P's distance from the middle. OutNear: how far inside the nearest one's foot P is (0 .. 1)
		// (2026-12-08, second method: the analytic cones read as smooth towers. The peaks are now a sculpted and water-eroded height map,
		// Content/Data/SilverPeaks.r16 from Tools/silver_peaks.js: world-aligned, 2 m cells, cm over Hb, 0 where there is no peak. Laid over
		// the finished mountain by a plain maximum: the tool has already blended it into the ground it was made on, ridges, gullies,
		// scree fans and all, and kept it off the village, the road, the ladders' stretch of cliff and the Deeps' mouths.)
		// (2026-12-09, agent terrain, owner: "more natural"; the cliff's ragged ends stood up as columns and fins up to 88 m tall, a repeat, so
		// measured (Tools/mount_columns.js) and worn away at the source instead of retuning the noise that makes them) GWear: a 2 m grid of
		// height changes laid on the mountain's own shape before the summit peaks (JeebOpen::SilverPrepare works it out on the ground
		// without the peaks, GNoPeaks); 0 until then.
		struct FWearGrid { bool bReady = false; FVector2D O = FVector2D::ZeroVector; int32 N = 0; TArray<float> V; };
		FWearGrid GWear;
		bool GNoPeaks = false;
		float WearAt(const FVector2D& P)
		{
			if (!GWear.bReady) return 0.f;
			const float Gx = (P.X - GWear.O.X) / 200.f, Gy = (P.Y - GWear.O.Y) / 200.f;
			const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
			if (I < 0 || J < 0 || I >= GWear.N - 1 || J >= GWear.N - 1) return 0.f;
			const float Fx = Gx - I, Fy = Gy - J;
			const float* D = GWear.V.GetData(); const int32 N = GWear.N;
			return FMath::Lerp(FMath::Lerp(D[I * N + J], D[(I + 1) * N + J], Fx), FMath::Lerp(D[I * N + J + 1], D[(I + 1) * N + J + 1], Fx), Fy);
		}
		struct FPeakMap { int32 N = 0, Cell = 200; FVector2D O = FVector2D::ZeroVector; TArray<uint16> V; };
		const FPeakMap& PeakMap()
		{
			static const FPeakMap M = []()
			{
				FPeakMap R; TArray<uint8> B;
				const FString Path = FPaths::ProjectContentDir() / TEXT("Data/SilverPeaks.r16");
				if (!FFileHelper::LoadFileToArray(B, *Path) || B.Num() < 20 || FMemory::Memcmp(B.GetData(), "SPK1", 4) != 0)
				{ UE_LOG(LogTemp, Warning, TEXT("JEEBMOUNT peaks: %s missing or bad: no peaks"), *Path); return R; }
				int32 Hd[4]; FMemory::Memcpy(Hd, B.GetData() + 4, 16);
				if (Hd[0] < 2 || B.Num() < 20 + Hd[0] * Hd[0] * 2) return R;
				R.N = Hd[0]; R.Cell = Hd[1]; R.O = FVector2D(Hd[2], Hd[3]); R.V.SetNumUninitialized(R.N * R.N);
				FMemory::Memcpy(R.V.GetData(), B.GetData() + 20, R.N * R.N * 2);
				UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT peaks: map %dx%d at %d cm from %.0f %.0f; hash=%08x"), R.N, R.N, R.Cell, R.O.X, R.O.Y, FCrc::MemCrc32(R.V.GetData(), R.V.Num() * 2));
				return R;
			}();
			return M;
		}
		float PeakH(const FVector2D& P, float R, float PhiE, float* OutNear = nullptr)
		{
			float Best = -1.0e9f;
			if (OutNear) *OutNear = 0.f;
			if (GNoPeaks) return Best;   // (the wear is worked out on the mountain without its peaks)
			if (Cfg().bPeakMap)
			{
				const FPeakMap& M = PeakMap();
				if (M.N < 2) return Best;
				const float Gx = (P.X - M.O.X) / M.Cell, Gy = (P.Y - M.O.Y) / M.Cell;
				if (Gx < 0.f || Gy < 0.f || Gx >= M.N - 1.001f || Gy >= M.N - 1.001f) return Best;
				const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy), N = M.N;
				const uint16* D = M.V.GetData();
				const uint16 A = D[I * N + J], Bb = D[(I + 1) * N + J], Cc = D[I * N + J + 1], Dd = D[(I + 1) * N + J + 1];
				if (!A || !Bb || !Cc || !Dd) return Best;   // (the peak's own edge: there it already meets the ground)
				const float Fx = Gx - I, Fy = Gy - J;
				if (OutNear) *OutNear = 1.f;
				return Hb + FMath::Lerp(FMath::Lerp(float(A), float(Bb), Fx), FMath::Lerp(float(Cc), float(Dd), Fx), Fy);
			}
			for (const FPeak& Pk : Cfg().Peaks)
			{
				const float B = PhiE + FMath::DegreesToRadians(Pk.Bearing);
				const FVector2D Dv = P - (Mid() + FVector2D(FMath::Cos(B), FMath::Sin(B)) * Pk.Dist);
				const float D = float(Dv.Size());
				const float DeCut = Pk.Base * FMath::Pow(FMath::Max(SilverTop + Pk.Top - Hb, 100.f) / Pk.Drop, 1.f / FMath::Max(Pk.Exp, 0.2f));   // (where it has fallen to the foot)
				if (D > 4.f * DeCut) continue;
				// (arêtes: a crest is sharp and the couloir between two rounded, 1 - 2|sin(x/2)|; they twist a little on the way down)
				auto Ridge = [](float X) { return 1.f - 2.f * FMath::Abs(FMath::Sin(0.5f * X)); };
				const float Av = FMath::Atan2(Dv.Y, Dv.X) - B + 0.3f * D / Pk.Base + 0.2f * Perlin(P, 2100.f, 6.3f, 2.4f);
				const float Lobe = FMath::Max(0.25f, 1.f - Pk.A1 * FMath::Cos(Av) - Pk.A3 * Ridge(3.f * Av + Pk.Ph) - Pk.A5 * Ridge(5.f * Av + 1.7f * Pk.Ph));
				const float De = D * Lobe;
				if (De > DeCut) continue;
				// (Exp2: past Base the face plunges, so a peak is a summit pyramid on the flank, not a cone over the whole of it)
				float Hp = SilverTop + Pk.Top - Pk.Drop * FMath::Pow(De / Pk.Base, De < Pk.Base ? Pk.Exp : Pk.Exp2) * (1.f + 0.1f * Perlin(P, 1300.f, 3.9f, -5.2f))
					+ Smooth(0.f, 1500.f, De) * (250.f * Perlin(P, 760.f, -7.1f, 1.6f) + 90.f * Perlin(P, 290.f, 2.2f, 8.8f));
				Hp = FMath::Min(Hp, SilverTop + Pk.Guard * FMath::Max(0.f, R - Rs - 600.f));   // (nothing rises over the village: a wall from 6 m past its edge)
				Best = FMath::Max(Best, Hp);
				if (OutNear) *OutNear = FMath::Max(*OutNear, 1.f - De / DeCut);
			}
			return Best;
		}
		// the mountain's own shape at P (world cm), before the land round it and the road; OutW how much of the ground it is, OutHollow
		// -1 .. 1 (a gully, or the shady north side: more snow), OutLedge on a cliff ledge well in from both edges
		float Shape(const FVector2D& P, float& OutW, float* OutHollow = nullptr, bool* OutLedge = nullptr)
		{
			const FEntry& En = Entry();
			const FVector2D D = P - Mid();
			const float R = D.Size(), Phi = FMath::Atan2(D.Y, D.X);
			const FVector2D Dn = D / FMath::Max(R, 1.f);
			float Exp, RoadW;
			const float Run = RunAt(Phi, En.PhiE, &Exp, &RoadW);
			OutW = 1.f - Smooth(Rs + Run - 2500.f, Rs + Run + 1500.f, R);
			OutW = FMath::Max(OutW, Smooth(0.f, 600.f, MapPolar(R, Phi, En.PhiE) - Hb));   // (the painted map reaches a little further than the formula's run in places: it stays whole)
			if (OutLedge) *OutLedge = false;
			float H = SilverTop, Hollow = 0.f;
			if (R > Rs)
			{
				const float T = (R - Rs) / Run;
				H = MapPolar(R, Phi, En.PhiE);   // (2026-11-28: the painted map, a rounded dome with smooth shoulders; Exp no longer shapes it)
				(void)Exp;
				// (round 2, 2026-11-28: "a craggy, natural BotW-mountain silhouette") ridges and buttresses running down from the top at three
				// unrelated sizes (ridged noise round the peak, twisting a little with height), gullies between them, and small crags; strongest
				// half way down and gentle on the road's side
				const float Tc = FMath::Clamp(T, 0.f, 1.f), Bell = 4.f * Tc * (1.f - Tc);
				const FVector2D Q(P.X * 0.799f - P.Y * 0.602f, P.X * 0.602f + P.Y * 0.799f);
				const float N = 0.6f * Perlin(P, 4800.f, 1.3f, 7.7f) + 0.4f * Perlin(Q, 1900.f, -4.2f, 2.6f);
				// (round 4, 2026-11-29, owner: "sharp lines"; a ridged noise has a knife edge along every crest: the crests are rounded over)
				auto Soft = [](float V) { return FMath::Sqrt(V * V + 0.03f) - 0.1f; };
				const float Rg1 = 1.f - Soft(FMath::PerlinNoise2D(Dn * 2.4f + FVector2D(1.7f + 0.6f * Tc, -3.3f)));
				const float Rg2 = 1.f - Soft(FMath::PerlinNoise2D(Dn * 6.1f + FVector2D(-4.6f, 2.2f + 1.1f * Tc)));
				const float Rg3 = 1.f - Soft(Perlin(Q, 1400.f, 7.3f, 0.6f));
				const float Crag = 1.f - 0.7f * RoadW;
				const float Ridge = 0.55f * 2600.f * (Rg1 * Rg1 - 0.45f) + 1100.f * (Rg2 * Rg2 - 0.45f) + 350.f * (Rg3 * Rg3 - 0.45f);
				H += Bell * (FMath::Lerp(1600.f, 450.f, RoadW) * N + Crag * Ridge) + FMath::Lerp(90.f, 35.f, RoadW) * Perlin(P, 650.f, 5.5f, -3.1f) * FMath::Min(T * 8.f, 1.f);   // (round 4: the 6 m ripple is gentler on the road's side, where it tipped the slope past what the road's banks can meet)
				Hollow = -N * Bell - Bell * Crag * (Rg1 * Rg1 - 0.45f);
			}
			// the cliff, opposite the way in: the top runs level to a ragged lip, then four drops with ledges between (3 to 14 m deep), a lower
			// wall, and a scree apron at its foot; its sides end raggedly (the fade's bearing broken by noise) with rubble, not in a straight cut
			const float Dc = FMath::RadiansToDegrees(FMath::Abs(Ang(Phi - En.PhiE - PI))) + 14.f * Perlin(P, 2600.f, 1.1f, 6.2f) + 6.f * Perlin(P, 800.f, -3.4f, 2.2f);
			const float A = 1.f - Smooth(CliffFull, CliffNone, Dc);
			if (A > 0.f)
			{
				// (round 2: toward its sides the lip steps out down the slope and every drop shrinks with it, so the cliff tapers into the slopes
				// instead of standing as a square block)
				const float Lp = Lip + 420.f * Perlin(P, 2600.f, 8.1f, -0.7f) + 230.f * Perlin(P, 900.f, -2.6f, 4.9f) + 7000.f * (1.f - A);
				const float Ztop = MapPolar(FMath::Max(Lp, Rs), Phi, En.PhiE);   // (the lip follows the rounded shoulders, so the cliff never stands up as a slab over them)
				const float Sc = FMath::Clamp((Ztop - Hb) / (SilverTop - Hb), 0.15f, 1.f);
				const float E = R - Lp;
				// (round 4, 2026-11-29: a fifth ledge half way down what was a 64 m lower wall, so every drop is about 30 m: a ladder's climb)
				constexpr int32 NLedge = 5;
				float Wl[NLedge], Zl[NLedge];
				const float Seeds[NLedge] = { 2.2f, -6.6f, 4.1f, -1.3f, 5.7f };
				float Z = Ztop;
				const FShapeCfg& Cf = Cfg();
				// (2026-12-08) cm along the face from its middle (+ anticlockwise), and how far out of the ladders' stretch P is
				const float Lat = R * Ang(Phi - En.PhiE - PI);
				const float Free = Cf.bOn ? Smooth(Cf.PinchFrom, Cf.PinchFrom + 12.f, Dc) : 0.f;
				for (int32 k = 0; k < NLedge; ++k)
				{
					Wl[k] = 300.f + 1100.f * Smooth(-0.35f, 0.25f, Perlin(P, 3400.f + 500.f * k, Seeds[k], 9.9f - 3.f * k));
					if (k == 4) Wl[k] = FMath::Max(Wl[k], 600.f);
					// (ledges pinch out to nothing here and there, so two drops join into one taller wall; never where the ladders stand)
					if (Cf.Pinch > 0.f) Wl[k] *= FMath::Lerp(1.f, Smooth(-0.15f, 0.3f, Perlin(P, 2300.f + 400.f * k, Seeds[k] + 3.3f, -4.4f + k)), Cf.Pinch * Free);
					Z -= Sc * ((k == 0 ? 3200.f : 3100.f) + 550.f * Perlin(P, 5200.f - 300.f * k, 4.4f - k, 1.1f + k) + Cf.DropVar * Perlin(P, 1700.f + 250.f * k, -2.7f * k, 5.5f));
					Zl[k] = FMath::Min(Z + Sc * Cf.Dip * Lat, (k ? Zl[k - 1] : Ztop) - 600.f * Sc);   // (the beds dip along the face: each ledge a long ramp, not a level ring; every drop stays 6 m or more)
				}
				float Hc = 0.f, E0 = 0.f;
				int32 k = 0;
				if (E < 0.f) Hc = H;   // (in from the lip: the dome itself)
				else
				{
					for (; k < NLedge; ++k) { if (E < E0 + Wl[k]) break; E0 += Wl[k]; }
					if (k < NLedge)
					{
						Hc = Zl[k] + 60.f * Perlin(P, 500.f, 1.f + k, 2.f) - Cf.TreadFall * (E - E0);   // (2026-12-08: a ledge falls outward a little, as a real one does)
						if (OutLedge) *OutLedge = E > E0 + 150.f && E < E0 + Wl[k] - 150.f && A > 0.85f;
					}
					else
					{
						// (round 4: the scree starts with a shelf 5 m deep at the wall's foot, rounded into the slope, so the lowest ladder has
						// ground to stand on: the scree itself is up to 47 degrees, too steep to walk, and the knight slid off or grabbed it as rock)
						const float Et = FMath::Max(E - E0 - 500.f, 0.f);
						const float S = FMath::Clamp(Et * Et / (Et + 400.f) / 9000.f, 0.f, 1.f);
						const float Tal = FMath::Min(Sc * (3200.f + 1000.f * Perlin(P, 3300.f, 0.4f, -8.8f)), FMath::Max(Zl[NLedge - 1] - Hb - 1500.f, 300.f));   // (never over the last ledge)
						Hc = Hb + Tal * FMath::Square(1.f - S) + 180.f * Perlin(P, 1200.f, 6.6f, 6.6f) * (1.f - S);
					}
				}
				const float Flank = 4.f * A * (1.f - A) * Smooth(Rs - 400.f, Rs + 600.f, R);   // (rubble and crags where the cliff gives way to the slopes; round 4: none on the village's top, where it tipped the ground under the Smith's walls 93 cm)
				H = FMath::Lerp(H, Hc, A) + Flank * (260.f * Perlin(P, 700.f, -5.1f, 3.9f) + 140.f * Perlin(P, 260.f, 2.8f, -7.7f));
			}
			// (round 5, 2026-11-29, owner: yes to "a rocky summit crag beside the village to break the flat crown") a horn of rock 45 m over the
			// village, just outside its level top on the side away from the road and clear of the cliff's ladders, with a lower tooth beyond it
			// where the long shoulder ridge leaves the summit; steep enough all round to draw as the cliff's stone. Over the cliff's blend, so
			// the blend never cuts it.
			H += WearAt(P);   // (2026-12-09: columns and slots worn away, before the peaks: they were sculpted on the worn ground)
			if (Cfg().bOn)
			{
				// (a soft maximum, 6 m wide: the peak grows out of the slope instead of meeting it in a crease; none at the village's edge)
				const float Hp = PeakH(P, R, En.PhiE), Sm = FMath::Clamp((R - Rs - 600.f) / 900.f, 0.f, 1.f);
				if (Cfg().bPeakMap) H = FMath::Max(H, Hp);
				else H = FMath::Max(H, Hp) + Sm * 0.25f * FMath::Square(FMath::Max(600.f - FMath::Abs(H - Hp), 0.f)) / 600.f;
			}
			else for (const FVector4f& Cg : { FVector4f(112.f, 11800.f, 1000.f, 4500.f), FVector4f(103.f, 17200.f, 1000.f, -3000.f) })
			{
				const float Bear = En.PhiE + FMath::DegreesToRadians(Cg.X);
				const FVector2D Dv = P - (Mid() + FVector2D(FMath::Cos(Bear), FMath::Sin(Bear)) * Cg.Y);
				// (a horn with three uneven arêtes and hollow faces between, not a cone: the first try drew as a witch's hat)
				const float Av = FMath::Atan2(Dv.Y, Dv.X) + 0.5f * Perlin(P, 2100.f, 6.3f, 2.4f);
				const float Dq = float(Dv.Size()) / Cg.Z * (1.f - 0.3f * FMath::Cos(3.f * Av + Cg.X) - 0.14f * FMath::Cos(5.f * Av + 1.7f));
				if (Dq < 14.f) H = FMath::Max(H, SilverTop + Cg.W - (2.6f + 0.5f * Perlin(P, 1300.f, 3.9f, -5.2f)) * Dq * Cg.Z + 330.f * Perlin(P, 760.f, -7.1f, 1.6f) + 120.f * Perlin(P, 290.f, 2.2f, 8.8f));
			}
			if (OutHollow) *OutHollow = FMath::Clamp(Hollow + 0.35f * FMath::Cos(Phi), -1.f, 1.f);   // (+X is north: the shady side keeps more)
			return H;
		}

		// the road: its line, its height along it, and the pieces its banks are worked out by
		struct FChunk { int32 A, B; FBox2D Box; float Lo, Hi; };
		// (2026-11-28, owner: houses along the mountain road) a level round pad beside the road at the road's height, its house facing the road
		// (round 4, 2026-11-29, owner: "situated correctly on flat ground", no raw banks behind them: the pad is a rounded rectangle fitted to
		// the house (Hx deep, Hy along its front, half sizes), never a 16 m disc; R is the circle round it)
		struct FPad
		{
			FVector2D C; float Z = 0.f, R = 0.f, FaceYaw = 0.f; bool bWiz = false;
			bool bCrag = false;   // (beside a leg: built out over the slope on a stone face; at a hairpin the pad lies along the hill and its banks are grass)
			FVector2D Face = FVector2D(1.f, 0.f); float Hx = 0.f, Hy = 0.f;
			float SD(const FVector2D& P) const   // cm outside the pad's edge (negative inside)
			{
				constexpr float Rc = 250.f;
				const FVector2D D = P - C;
				const float Qx = FMath::Abs(float(FVector2D::DotProduct(D, Face))) - Hx + Rc, Qy = FMath::Abs(float(D.X * -Face.Y + D.Y * Face.X)) - Hy + Rc;
				return float(FVector2D(FMath::Max(Qx, 0.f), FMath::Max(Qy, 0.f)).Size()) + FMath::Min(FMath::Max(Qx, Qy), 0.f) - Rc;
			}
		};
		// a pad's own face (round 4): 72 degrees, drawn as stone like the cliff, so a house stands on a small crag, not on a cone of raw earth
		float PadBank() { static const float V = []() { float B = 3.f; FParse::Value(FCommandLine::Get(), TEXT("SilverPadBank="), B); return B; }(); return V; }
		// a clamp that rounds off where it takes hold (K cm), so a bank meets the hill without a crease
		float SoftClamp(float H, float Lo, float Hi, float K)
		{
			if (K < 1.f) return FMath::Clamp(H, Lo, Hi);
			float A = FMath::Max(K - FMath::Abs(H - Lo), 0.f) / K;
			H = FMath::Max(H, Lo) + A * A * K * 0.25f;
			A = FMath::Max(K - FMath::Abs(H - Hi), 0.f) / K;
			return FMath::Min(H, Hi) - A * A * K * 0.25f;
		}
		struct FMountRoad
		{
			TArray<FVector2D> Line;   // 60 cm, from the foot (the old line's point iF) to the middle
			TArray<FVector2D> Q;      // every ~2 m over the mountain part
			TArray<float> Z;
			TArray<FChunk> Chunks;
			TArray<FPad> Pads;
			float Grade = 0.f, Len = 0.f, Z0 = 0.f;
			uint32 Hash = 0;
		};
		const FMountRoad& Road()
		{
			static const FMountRoad Out = []()
			{
				FMountRoad M;
				const FEntry& En = Entry();
				if (En.Road < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBMOUNT no road into Silver Point found: no mountain road")); return M; }
				TGuardValue<bool> Guard(tBuilding, true);
				const TArray<FVector2D>& L = Grid().Roads[En.Road].Line;
				const FVector2D C = Mid(), F = L[En.iF];
				float W0;
				const float Hf = JeebTerrain::HeightAt(F.X, F.Y);
				M.Z0 = FMath::Lerp(Hf, FMath::Max(Hf, Shape(F, W0)), 0.f);
				M.Z0 = FMath::Lerp(Hf, FMath::Max(Hf, Shape(F, W0)), W0);
				auto Rinv = [&](float Z, float Phi)
				{
					// (the painted map: walk out along the bearing to where the map falls to Z, 1 m steps, then in between)
					float Rp = Rs, Hp = MapPolar(Rs, Phi, En.PhiE);
					for (float Rr = Rs + 100.f; Rr < JeebOpen::SilverReach; Rr += 100.f)
					{
						const float Hr = MapPolar(Rr, Phi, En.PhiE);
						if (Hr <= Z) return Hp > Hr ? Rp + (Rr - Rp) * (Hp - Z) / (Hp - Hr) : Rr;
						Rp = Rr; Hp = Hr;
					}
					return JeebOpen::SilverReach;
				};
				const FVector2D H0 = (F - L[FMath::Max(En.iF - 30, 0)]).GetSafeNormal();   // (the old road's heading at the foot)
				const FVector2D Df = F - C;
				const float PhiF = FMath::Atan2(Df.Y, Df.X);
				const float S1 = Ang(PhiF - En.PhiE) <= 0.f ? 1.f : -1.f;
				const float Leg = FMath::DegreesToRadians(LegDeg), EndOff = 1200.f / Re;
				constexpr int32 NL = 8;   // (round 5, 2026-11-29: eight shorter legs within 58 degrees of the way in, so both flanks are free for ridges and couloirs)     // (round 2: six legs and five hairpins, the peak being 175 m)
				float Targets[NL];
				for (int32 k = 0; k < NL; ++k) Targets[k] = k == NL - 1 ? En.PhiE - S1 * EndOff : En.PhiE + ((k & 1) ? -S1 : S1) * Leg;
				// one trace of the road at grade G: returns its height at the end and fills the points (every 4 m)
				TArray<FVector2D> PinC, PinOut, LegMid;   // (the last trace's hairpins: centre and outward way; each leg's middle)
				auto Trace = [&](float G, TArray<FVector2D>& Pts) -> float
				{
					Pts.Reset(); PinC.Reset(); PinOut.Reset(); LegMid.Reset();
					constexpr float Ds = 100.f;
					FVector2D P = F; float Z = M.Z0, S = 0.f;
					float Phi = PhiF, Off = Df.Size() - Rinv(Z, Phi);
					int32 StepN = 0;
					for (int32 Lg = 0; Lg < NL; ++Lg)
					{
						const float Sign = Ang(Targets[Lg] - Phi) >= 0.f ? 1.f : -1.f;
						TArray<FVector2D> LegPts;
						for (int32 k = 0; k < 40000; ++k)
						{
							const FVector2D D = P - C;
							const float R = D.Size();
							Phi = FMath::Atan2(D.Y, D.X);
							float Rstar = Rinv(Z, Phi) + Off;
							if (Lg == NL - 1) Rstar = FMath::Lerp(Rstar, Re + 150.f, 1.f - Smooth(0.f, 0.35f, FMath::Abs(Ang(Targets[NL - 1] - Phi))));
							const float Dr = FMath::Clamp(Rstar - R, -0.6f * Ds, 0.6f * Ds);
							const FVector2D Rad = D / FMath::Max(R, 1.f), Tan(-Rad.Y * Sign, Rad.X * Sign);
							FVector2D V = Rad * Dr + Tan * FMath::Sqrt(FMath::Max(Ds * Ds - Dr * Dr, 0.f));
							if (Lg == 0 && S < 4000.f) V = (FMath::Lerp(H0 * Ds, V, Smooth(0.f, 4000.f, S))).GetSafeNormal() * Ds;   // (on from the old road's heading)
							P += V; Z += G * Ds; S += Ds;
							Off *= 0.975f;
							LegPts.Add(P);
							if (++StepN % 4 == 0) Pts.Add(P);
							const FVector2D D2 = P - C;
							if (Sign * Ang(Targets[Lg] - FMath::Atan2(D2.Y, D2.X)) <= 0.f) break;
						}
						if (LegPts.Num()) LegMid.Add(LegPts[LegPts.Num() / 2]);
						if (Lg == NL - 1) break;
						// a hairpin: a half circle turning in toward the top
						const FVector2D D = P - C;
						const FVector2D Rad = D.GetSafeNormal(), Tan(-Rad.Y * Sign, Rad.X * Sign), In = -Rad;
						const FVector2D Qc = P + In * Hairpin;
						PinC.Add(Qc); PinOut.Add(Tan);
						const int32 Ns = FMath::CeilToInt(PI * Hairpin / Ds);
						for (int32 k = 1; k <= Ns; ++k)
						{
							const float Al = PI * k / Ns;
							P = Qc - In * Hairpin * FMath::Cos(Al) + Tan * Hairpin * FMath::Sin(Al);
							Z += G * PI * Hairpin / Ns; S += PI * Hairpin / Ns;
							if (++StepN % 4 == 0) Pts.Add(P);
						}
						const FVector2D D3 = P - C;
						Phi = FMath::Atan2(D3.Y, D3.X);
						Off = D3.Size() - Rinv(Z, Phi);
					}
					Pts.Add(P);
					M.Len = S;
					return Z;
				};
				TArray<FVector2D> Pts;
				float Lo = 0.03f, Hi = 0.25f;
				for (int32 It = 0; It < 40; ++It) { const float G = 0.5f * (Lo + Hi); if (Trace(G, Pts) < SilverTop) Lo = G; else Hi = G; }
				M.Grade = 0.5f * (Lo + Hi);
				Trace(M.Grade, Pts);
				// control points: the foot, the trace, a curve into the old line at the village's edge, the old line on to the middle
				TArray<FVector2D> Ctrl = { F };
				Ctrl.Append(Pts);
				const FVector2D Pm = Pts.Last(), Ec = L[En.iE], Pin = L[En.iIn];
				for (float T : { 0.25f, 0.5f, 0.75f }) Ctrl.Add(FMath::Square(1.f - T) * Pm + 2.f * T * (1.f - T) * Ec + T * T * Pin);
				for (int32 i = En.iIn; i < L.Num(); i += 13) Ctrl.Add(L[i]);
				if (Ctrl.Last() != L.Last()) Ctrl.Add(L.Last());
				M.Line = JeebTerrain::SmoothPath(Ctrl, false);
				// heights: a steady climb to the end of the trace, level after
				int32 Im = 0; float Best = 1.0e18f;
				TArray<float> S; S.SetNum(M.Line.Num());
				for (int32 i = 0; i < M.Line.Num(); ++i)
				{
					S[i] = i ? S[i - 1] + float(FVector2D::Distance(M.Line[i], M.Line[i - 1])) : 0.f;
					const float D = FVector2D::DistSquared(M.Line[i], Pm);
					if (D < Best) { Best = D; Im = i; }
				}
				const float Sm = FMath::Max(S[Im], 1.f);
				for (int32 i = 0; i < M.Line.Num(); i += 3)
				{
					if (i > Im && FVector2D::Distance(M.Line[i], C) < Rs - 300.f) break;
					M.Q.Add(M.Line[i]);
					M.Z.Add(FMath::Lerp(M.Z0, SilverTop, FMath::Min(S[i] / Sm, 1.f)));
				}
				for (int32 a = 0; a + 1 < M.Q.Num(); a += 4)
				{
					FChunk Ch; Ch.A = a; Ch.B = FMath::Min(a + 5, M.Q.Num() - 1);
					Ch.Box = FBox2D(ForceInit); Ch.Lo = 1.0e9f; Ch.Hi = -1.0e9f;
					for (int32 i = Ch.A; i <= Ch.B; ++i) { Ch.Box += M.Q[i]; Ch.Lo = FMath::Min(Ch.Lo, M.Z[i]); Ch.Hi = FMath::Max(Ch.Hi, M.Z[i]); }
					M.Chunks.Add(Ch);
				}
				// houses along the road (owner, 2026-11-28): on the outside of hairpins 1, 3 and 5 and beside the middles of the legs, on level
				// pads at the road's height, each kept clear of every part of the road by its bench and 1.5 m, and of the other pads
				{
					auto Near = [&](const FVector2D& P, float& OutZ) { float B = 1.0e18f; for (int32 i = 0; i < M.Q.Num(); ++i) { const float D = FVector2D::DistSquared(P, M.Q[i]); if (D < B) { B = D; OutZ = M.Z[i]; } } return FMath::Sqrt(B); };
					struct FCand { FVector2D Base, Out; bool bPin; };
					TArray<FCand> Cands;
					for (int32 k = 0; k < PinC.Num(); k += 2) Cands.Add({ PinC[k], PinOut[k], true });
					for (int32 k = 1; k < LegMid.Num() - 1; ++k)
					{
						// (round 4: always on the downhill side, perched over the valley. Uphill, the pad was a notch cut 16 m into the slope)
						const FVector2D Rad = (LegMid[k] - C).GetSafeNormal();
						Cands.Add({ LegMid[k], Rad, false });
					}
					for (int32 k = 0; k < PinC.Num(); k += 2) if (k + 1 < PinC.Num()) Cands.Add({ PinC[k + 1], PinOut[k + 1], true });
					for (int32 c = 0; c < Cands.Num() && M.Pads.Num() < 7 && !FParse::Param(FCommandLine::Get(), TEXT("NoMountHouses")); ++c)
					{
						FPad Pd; Pd.bWiz = (M.Pads.Num() & 1) == 1;
						// (the walls: the thatched house 11.1 m along its front and 6.7 m deep, the wizard home 4.2 m by 7 m; a metre or more round them)
						Pd.Hx = Pd.bWiz ? 470.f : 520.f; Pd.Hy = Pd.bWiz ? 330.f : 680.f;
						Pd.R = FMath::Sqrt(Pd.Hx * Pd.Hx + Pd.Hy * Pd.Hy);
						Pd.Face = -Cands[c].Out;
						// (2026-12-06b, owner: "This house isn't sitting on flat ground"; stone shards beside it) no more crags: their 72 degree face
						// was drawn as stone walls, whose grid points snap onto the drop's line and pulled the pad's edge in under the house
						// (up to 8 m of fall under house 7) and left loose stone shards. Every pad now has the hairpins' grass banks.
						// -SilverCragPads: the old crags.
						Pd.bCrag = !Cands[c].bPin && FParse::Param(FCommandLine::Get(), TEXT("SilverCragPads"));
						const bool bPin = Cands[c].bPin;
						const float Off = (bPin ? Hairpin : 0.f) + Bench + Pd.Hx;   // (its front edge on the road's own edge)
						bool bOk = false;
						for (float Extra = 0.f; Extra <= 400.f && !bOk; Extra += 100.f)
						{
							Pd.C = Cands[c].Base + Cands[c].Out * (Off + Extra);
							float Zn = 0.f;
							if (Near(Pd.C, Zn) < Bench + Pd.Hx - 60.f) continue;
							bOk = FVector2D::Distance(Pd.C, C) > Rs + 1500.f;
							for (const FPad& O : M.Pads) if (FVector2D::Distance(O.C, Pd.C) < O.R + Pd.R + 600.f) bOk = false;
							float Zr = 0.f; Near(Pd.C - Cands[c].Out * (Pd.Hx + Bench - 50.f), Zr);   // (the road's height where its front edge meets it)
							Pd.Z = Zr;
						}
						if (!bOk) { UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT house spot %d skipped (too close to the road or another house)"), c); continue; }
						const FVector2D Face = -Cands[c].Out;
						Pd.FaceYaw = FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X));
						M.Pads.Add(Pd);
						UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT house pad %d (%s, %s) at %.0f %.0f, %.1f m up, %.1f m across, facing %.0f"), M.Pads.Num(), Cands[c].bPin ? TEXT("hairpin") : TEXT("leg"), Pd.bWiz ? TEXT("wizard home") : TEXT("thatched house"), Pd.C.X, Pd.C.Y, Pd.Z / 100.f, Pd.Hy / 50.f, Pd.FaceYaw);
					}
					for (const FPad& Pd : M.Pads) { M.Hash = FCrc::MemCrc32(&Pd.C, sizeof(FVector2D), M.Hash); M.Hash = FCrc::MemCrc32(&Pd.Z, sizeof(float), M.Hash); }
				}
				M.Hash = FCrc::MemCrc32(M.Line.GetData(), M.Line.Num() * sizeof(FVector2D), M.Hash);
				M.Hash = FCrc::MemCrc32(M.Z.GetData(), M.Z.Num() * sizeof(float), M.Hash);
				UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT road: foot %.0f %.0f (ground %.1f m), way in on bearing %.0f deg, %.0f m of climb at %.1f%% (%.1f deg), %d bank pieces, %d points; hash=%08x"),
					F.X, F.Y, M.Z0 / 100.f, FMath::RadiansToDegrees(En.PhiE), M.Len / 100.f, M.Grade * 100.f, FMath::RadiansToDegrees(FMath::Atan(M.Grade)), M.Chunks.Num(), M.Line.Num(), M.Hash);
				return M;
			}();
			return Out;
		}
		// the road's bench and banks over ground H at P: level across the road, banks no steeper than Bank, soft at their feet and tops
		float RoadBanks(const FVector2D& P, float H)
		{
			const FMountRoad& M = Road();
			// (2026-12-11, agent silverroad: -RoadCheck's new bench measure found 767 m of the road tilted past 10 degrees across its middle
			// 3 m, up to 50: the height itself, not the mesh. Each piece of road clamps the ground to its own banks in turn, so where the legs
			// are stacked on the steep face the next leg up, worked later, laid its fill bank over the leg below and tipped its bench with
			// the hill. Now the nearest piece's bench and banks are laid again last: the road is level across its middle, and the leg above's
			// fill meets it as a cut bank. -OldRoadBench: as before)
			static const bool bOldBench = FParse::Param(FCommandLine::Get(), TEXT("OldRoadBench"));
			float NearE = 1.0e9f, NearZ = 0.f;
			for (const FChunk& Ch : M.Chunks)
			{
				const float Db = FMath::Sqrt(Ch.Box.ComputeSquaredDistanceToPoint(P));
				if (!bOldBench && Db < Bench + 400.f)
					for (int32 i = Ch.A; i < Ch.B; ++i)
					{
						const FVector2D A = M.Q[i], AB = M.Q[i + 1] - A;
						const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
						const float E = FVector2D::Distance(P, A + AB * T) - Bench;
						if (E < NearE) { NearE = E; NearZ = FMath::Lerp(M.Z[i], M.Z[i + 1], T); }
					}
				if (Db > Bench + BankFar) continue;
				const float Reach = 1.1f * FMath::Max(Db - Bench - 1000.f, 0.f);   // (RBank below; the slack covers the rounding)
				if (H >= Ch.Lo - Reach && H <= Ch.Hi + Reach) continue;   // (no bank of this piece reaches here, nor its rounding)
				float Best = 1.0e18f, Zr = 0.f;
				for (int32 i = Ch.A; i < Ch.B; ++i)
				{
					const FVector2D A = M.Q[i], AB = M.Q[i + 1] - A;
					const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
					const float D2 = FVector2D::DistSquared(P, A + AB * T);
					if (D2 < Best) { Best = D2; Zr = FMath::Lerp(M.Z[i], M.Z[i + 1], T); }
				}
				const float E = FMath::Sqrt(Best) - Bench;
				// (2026-12-05, jagged edges: the bench eases into its bank over 4 m, not 2, and the bank is 48 degrees, rounded over up to 5 m where it meets the hill)
				constexpr float RBank = 1.1f;
				const float Ms = E < -100.f ? 0.f : (E > 300.f ? E - 100.f : FMath::Square(E + 100.f) / 800.f);
				// (round 4, 2026-11-29, owner: "sharp lines and the weird rock face on the path side": where the hill was nearly as steep as
				// the bank, a cut ran 40 m up to the next leg as one flat pale sheet, and two legs' banks met in creases up to 79 degrees. A
				// bank now reaches 9 m at full strength and has given the hill back by 26 m, and it rounds into the hill where it takes hold)
				H = FMath::Lerp(H, SoftClamp(H, Zr - RBank * Ms, Zr + RBank * Ms, FMath::Min(500.f, 1.2f * RBank * Ms)), 1.f - Smooth(BankNear, BankFar, E));
			}
			if (NearE < 400.f)
			{
				constexpr float RBank = 1.1f;
				const float E = NearE, Ms = E < -100.f ? 0.f : (E > 300.f ? E - 100.f : FMath::Square(E + 100.f) / 800.f);
				const float Hbench = SoftClamp(H, NearZ - RBank * Ms, NearZ + RBank * Ms, FMath::Min(500.f, 1.2f * RBank * Ms));
				H = FMath::Lerp(Hbench, H, Smooth(-100.f, 400.f, E));
			}
			return H;
		}
		// the summit's gentle rolls (OpenWorld.h): a 2 m grid, level under the buildings, round the plaza and at every door
		struct FRolls { bool bReady = false; FVector2D O = FVector2D::ZeroVector; int32 N = 0; TArray<float> V; };
		FRolls GRolls;
		// (round 2, 2026-11-28) the mountain gives way to the ground near a river, so its foot never stands as a wall over the water
		// (round 4, 2026-11-29, owner: "the weird rock face on the path side". Since the peak grew to 230 m its road side reaches 370 m out,
		// and the main river, which runs 250-310 m from the middle there, was left in a slot canyon up to 76 m deep cut straight across the
		// road's legs: the pale sheets and dark walls in the owner's pictures. Now the keep holds only at the mountain's foot: where the
		// mountain stands more than 8 m over its foot the river goes under it (whole by 28 m), so it runs into the mountainside on the east
		// and springs from its foot on the south; Hm is the mountain's own height at the spot)
		float RiverKeep(float X, float Y, float Hm)
		{
			float Half; const float Dr = JeebWorld::RiverDistance(X, Y, Half);
			return FMath::Lerp(Smooth(Half + 200.f, Half + 1400.f, Dr), 1.f, Smooth(800.f, 2800.f, Hm - Hb));
		}
		// (2026-12-08, "a pit below road leg 2"; the shape is laid in stages: dome, ridges, cliff, peaks, the road's cut and fill banks, the
		// pads, and where two of them meet they can close a hollow no water would leave) every closed hollow on the mountain is filled once at
		// start, from the finished heights: a priority flood on a 2 m grid with a 1% fall toward the outlet, so a filled hollow drains instead
		// of lying level, then its edge rounded. Never on the road's bench, the pads, the village or water. SilverShape.ini PitFill: the
		// deepest fill (m); 0 off. Log JEEBMOUNT pits.
		struct FPitGrid { bool bReady = false; FVector2D O = FVector2D::ZeroVector; int32 N = 0; TArray<float> V; };
		FPitGrid GPits;
		float PitAt(const FVector2D& P)
		{
			if (!GPits.bReady) return 0.f;
			const float Gx = (P.X - GPits.O.X) / 200.f, Gy = (P.Y - GPits.O.Y) / 200.f;
			const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
			if (I < 0 || J < 0 || I >= GPits.N - 1 || J >= GPits.N - 1) return 0.f;
			const float Fx = Gx - I, Fy = Gy - J;
			const float* D = GPits.V.GetData(); const int32 N = GPits.N;
			return FMath::Lerp(FMath::Lerp(D[I * N + J], D[(I + 1) * N + J], Fx), FMath::Lerp(D[I * N + J + 1], D[(I + 1) * N + J + 1], Fx), Fy);
		}
		float RollAt(const FVector2D& P)
		{
			if (!GRolls.bReady) return 0.f;
			const float Gx = (P.X - GRolls.O.X) / 200.f, Gy = (P.Y - GRolls.O.Y) / 200.f;
			const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
			if (I < 0 || J < 0 || I >= GRolls.N - 1 || J >= GRolls.N - 1) return 0.f;
			const float Fx = Gx - I, Fy = Gy - J;
			const float* D = GRolls.V.GetData(); const int32 N = GRolls.N;
			return FMath::Lerp(FMath::Lerp(D[I * N + J], D[(I + 1) * N + J], Fx), FMath::Lerp(D[I * N + J + 1], D[(I + 1) * N + J + 1], Fx), Fy);
		}
	}
}

FVector2D JeebOpen::SilverMid() { return SM::Mid(); }
// (2026-12-11, agent landforms; WorldMap.h Valleys) the land a river valley is carved from: the world's land and this grid's raw shape
// (before the slope cut, the rounding and the roads, none of which reads the valleys' widths, so there is no loop), and Free 0 .. 1: how
// far the valley there may leave its old 46.7 m. None within about 100 m of a town, of Oak Hill's and Steele Creek's own ground (the forest roads round them
// follow the new valleys), of the original square, the stone bridge, both waterfalls (set pieces fitted to the
// ground) or on Silver Point's mountain (its sculpt and road are fitted to the ground round its foot).
float JeebOpen::ValleyLand(float X, float Y, float& OutFree)
{
	const FVector2D P(X, Y);
	float Cl = 0.f;
	const float L = JeebWorld::LandHeight(X, Y) + Raw(X, Y, Cl);
	float F = 1.f;
	for (const JeebWorld::FTown& T : JeebWorld::Towns())
	{
		const float R = FMath::Max(T.Fade, 8000.f);
		F = FMath::Min(F, Smooth(R + 5000.f, R + 12000.f, float(FVector2D::Distance(P, T.Pos))));
	}
	const float Doak = FVector2D(FMath::Max3(JeebOakHill::BoxX0 - X, 0.f, X - JeebOakHill::BoxX1), FMath::Max3(JeebOakHill::BoxY0 - Y, 0.f, Y - JeebOakHill::BoxY1)).Size();
	F = FMath::Min(F, Smooth(15000.f, 25000.f, Doak));
	F = FMath::Min(F, Smooth(12000.f, 22000.f, FMath::Max(FMath::Abs(X - JeebSteele::PosX), FMath::Abs(Y - JeebSteele::PosY)) - JeebSteele::BoxHalf));
	F = FMath::Min(F, Smooth(15000.f, 30000.f, FMath::Max(FMath::Abs(X), FMath::Abs(Y)) - JeebTerrain::GroundHalf));
	F = FMath::Min(F, Smooth(12000.f, 22000.f, float(FVector2D::Distance(P, JeebWorld::BridgeAt()))));
	F = FMath::Min(F, Smooth(18000.f, 26000.f, float(FVector2D::Distance(P, JeebWorld::FirstFallAt()))));
	F = FMath::Min(F, Smooth(18000.f, 26000.f, float(FVector2D::Distance(P, FVector2D(57900.f, 20000.f)))));   // (the second fall: Waterfalls.cpp SideFallNear)
	F = FMath::Min(F, Smooth(JeebOpen::SilverReach + 2000.f, JeebOpen::SilverReach + 10000.f, float(FVector2D::Distance(P, SM::Mid()))));
	OutFree = FMath::Clamp(F, 0.f, 1.f);
	return L;
}
void JeebOpen::ValleyCheck()
{
#if !UE_BUILD_SHIPPING
	const TArray<JeebWorld::FRiver>& Rs = JeebWorld::Rivers();
	const TArray<JeebWorld::FValley>& Vs = JeebWorld::Valleys();
	struct FPick { int32 r, i; float B; };
	TArray<FPick> All;
	for (int32 r = 0; r < FMath::Min(3, Vs.Num()); ++r) for (int32 i = 0; i < Vs[r].Bend.Num(); ++i) if (FMath::Abs(Vs[r].Bend[i]) > 0.1f) All.Add({ r, i, FMath::Abs(Vs[r].Bend[i]) });
	All.Sort([](const FPick& A, const FPick& B) { return A.B > B.B || (A.B == B.B && (A.r < B.r || (A.r == B.r && A.i < B.i))); });
	TArray<FPick> Picks;
	for (const FPick& Pk : All)
	{
		bool bFar = true;
		for (const FPick& Q : Picks) if (FVector2D::Distance(Rs[Pk.r].Pts[Pk.i], Rs[Q.r].Pts[Q.i]) < 20000.f) bFar = false;
		if (bFar) Picks.Add(Pk);
		if (Picks.Num() >= 6) break;
	}
	const float Floor = JeebWorld::RiverLevel + JeebWorld::RiverFloorUp;
	for (int32 n = 0; n < Picks.Num(); ++n)
	{
		const JeebWorld::FRiver& Rv = Rs[Picks[n].r];
		const int32 i = Picks[n].i, Np = Rv.Pts.Num();
		const FVector2D C = Rv.Pts[i], T = (Rv.Pts[FMath::Min(i + 1, Np - 1)] - Rv.Pts[FMath::Max(i - 1, 0)]).GetSafeNormal(), Left(-T.Y, T.X);
		const float Bd = Vs[Picks[n].r].Bend[i];
		float Depth = 0.f;
		FString Side[2], Prof;
		for (int32 sd = 0; sd < 2; ++sd)
		{
			const float Sg = sd == 0 ? 1.f : -1.f;
			float Prev = JeebTerrain::HeightAt(C.X, C.Y), TopD = -1.f, MeadowEnd = -1.f, Exit = 0.f, Climb = 0.f;
			for (float D = 200.f; D <= 11000.f; D += 200.f)
			{
				const FVector2D Q = C + Left * (Sg * D);
				const float Z = JeebTerrain::HeightAt(Q.X, Q.Y);
				Depth = FMath::Max(Depth, JeebWorld::RiverLevel - Z);
				const float Deg = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Z - Prev) / 200.f));
				if (TopD < 0.f && Z >= Floor - 15.f) TopD = D;
				else if (TopD >= 0.f)
				{
					if (D - TopD <= 1500.f) Exit = FMath::Max(Exit, Deg);
					Climb = FMath::Max(Climb, Deg);
					if (MeadowEnd < 0.f && Z > Floor + 150.f) MeadowEnd = D - TopD;
				}
				if (sd == 0 && FMath::RoundToInt(D) % 1000 == 0) Prof += FString::Printf(TEXT(" %.1f"), (Z - JeebWorld::RiverLevel) / 100.f);
				Prev = Z;
			}
			Side[sd] = FString::Printf(TEXT("%s bank top %.0f m, floor %.0f m wide, exit %.0f deg, climb %.0f deg"), (Sg * Bd > 0.f) ? TEXT("inside") : TEXT("outside"), TopD / 100.f, MeadowEnd < 0.f ? 999.f : MeadowEnd / 100.f, Exit, Climb);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBVALLEYX %d river %d at %.0f %.0f (bend %.2f%s): deepest %.2f m; left %s; right %s; left profile m over the water every 10 m:%s"), n, Picks[n].r, C.X, C.Y, Bd, JeebWorld::OldValleys() ? TEXT(", old valleys") : TEXT(""), Depth / 100.f, *Side[0], *Side[1], *Prof);
		// eyes: on the outside's climb 40 m up from the middle looking back across to the inside meadow, and a far one 140 m up the valley
		const FVector2D Out = Left * (Bd > 0.f ? -1.f : 1.f);
		const FVector2D E1 = C + Out * 4000.f, E2 = C + T * 14000.f + Out * 3000.f;
		const float Y1 = FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X)), Y2 = FMath::RadiansToDegrees(FMath::Atan2((C - E2).Y, (C - E2).X));
		UE_LOG(LogTemp, Log, TEXT("JEEBVALLEYEYE %d near %.0f_%.0f_350_%.0f_-12  far %.0f_%.0f_1500_%.0f_-10"), n, E1.X, E1.Y, Y1, E2.X, E2.Y, Y2);
	}
#endif
}
// (2026-12-08) the cliff stone's relief on the mountain (WorldTerrain.cpp's wall points): JeebRework::WallRough's horizontal beds, 4.3 m
// apart, drew every wall as stacked stair-step bands; here they give way (WallBed) to upright joints and buttresses (WallJoint): a noise
// stretched four times taller than wide, so the stone reads as granite ribs running down the face. Off the mountain, the sea cliffs' own.
namespace JeebOpen { float SilverWallRough(const FVector& Q); }
float JeebOpen::SilverWallRough(const FVector& Q)
{
	const SM::FShapeCfg& C = SM::Cfg();
	if (!C.bOn || (C.WallBed == 1.f && C.WallJoint == 0.f) || FVector2D::DistSquared(FVector2D(Q.X, Q.Y), SM::Mid()) > FMath::Square(SilverReach)) return JeebRework::WallRough(Q);
	const float Bed = Q.Z + 0.06f * (Q.X + Q.Y) + 170.f * FMath::PerlinNoise2D(FVector2D(Q.X / 2300.f + 1.7f, Q.Y / 2300.f - 3.9f));
	const float Joint = FMath::PerlinNoise3D(FVector(Q.X / 650.f + 2.1f, Q.Y / 650.f - 5.3f, Q.Z / 2600.f + 0.7f)) + 0.45f * FMath::PerlinNoise3D(FVector(Q.X / 240.f - 4.4f, Q.Y / 240.f + 3.1f, Q.Z / 1000.f - 2.2f));
	return C.WallBed * 85.f * FMath::PerlinNoise1D(Bed / 430.f) + 125.f * FMath::PerlinNoise3D(Q / 1100.f + FVector(3.7f, -8.2f, 1.9f)) + 45.f * FMath::PerlinNoise3D(Q / 390.f + FVector(-11.f, 4.4f, 7.3f)) + C.WallJoint * Joint;
}
float JeebOpen::SilverWayIn() { return SM::Entry().PhiE; }

float JeebOpen::SilverMountW(float X, float Y)
{
	const FVector2D P(X, Y);
	if (FVector2D::DistSquared(P, SM::Mid()) > FMath::Square(SilverReach) || SM::tBuilding || SM::Entry().Road < 0) return 0.f;
	float W; const float Hm = SM::Shape(P, W);
	return W * SM::RiverKeep(X, Y, Hm);
}

float JeebOpen::SilverMount(float X, float Y, float H)
{
	const FVector2D P(X, Y);
	const float D2 = FVector2D::DistSquared(P, SM::Mid());
	if (D2 > FMath::Square(SilverReach) || SM::tBuilding || SM::Entry().Road < 0) return H;
	float W;
	float Hm = SM::Shape(P, W);
	W *= SM::RiverKeep(X, Y, Hm);   // (round 2: the foot never fills a river: it eases down to the bank)
	if (D2 < FMath::Square(SM::Rs + 200.f)) Hm += SM::RollAt(P);
	float Out = FMath::Lerp(H, FMath::Max(H, Hm), W);
	for (const SM::FPad& Pd : SM::Road().Pads)   // (the houses' pads: level, banks like the road's)
	{
		if (FVector2D::DistSquared(P, Pd.C) > FMath::Square(Pd.R + 3000.f)) continue;
		const float E = Pd.SD(P);
		const float Ms = E < -50.f ? 0.f : (E > 150.f ? E - 50.f : FMath::Square(E + 50.f) / 400.f);
		// (below the pad a stone face; above it, where the pad is cut into the hill, a grassed bank like the road's, rounded into the slope:
		// as stone the cut stood round the house as a quarried pit)
		// (at a hairpin both sides are grass banks: stone there drew as loose slabs standing beside the house)
		if (Pd.bCrag) Out = SM::SoftClamp(FMath::Max(Out, Pd.Z - SM::PadBank() * Ms), -1.0e9f, Pd.Z + SM::Bank * Ms, FMath::Min(200.f, 0.8f * SM::Bank * Ms));
		else Out = SM::SoftClamp(Out, Pd.Z - SM::Bank * Ms, Pd.Z + SM::Bank * Ms, FMath::Min(200.f, 0.8f * SM::Bank * Ms));
	}
	if (SM::Road().Chunks.Num()) Out = FMath::Lerp(Out, SM::RoadBanks(P, Out), 1.f - Smooth(SilverReach - 3000.f, SilverReach, FMath::Sqrt(D2)));
	// (2026-12-06b) a pad stays level after the road's banks: a hairpin house's pad lies just above the next leg, whose cut bank ran on
	// under the house (house 7's ground fell 8 m under its walls). Level inside the pad, eased back over 2 m outside it.
	static const bool bCragPads = FParse::Param(FCommandLine::Get(), TEXT("SilverCragPads"));
	if (!bCragPads)
		for (const SM::FPad& Pd : SM::Road().Pads)
		{
			if (FVector2D::DistSquared(P, Pd.C) > FMath::Square(Pd.R + 1000.f)) continue;
			const float E = Pd.SD(P);
			// (2026-12-06, towns polish: house 7 stood on the edge of a 6-8 m wall of grass: the 2 m ease made the drop to the road's cut
			// bank nearly vertical) the ease is as wide as the drop needs to stay about 50 degrees (up to 9 m), except on the road itself, which
			// keeps its own level (the old 2 m there). -OldPadEase: the old way, for comparing.
			static const bool bOldEase = FParse::Param(FCommandLine::Get(), TEXT("OldPadEase"));
			float Wd = 200.f;
			if (!bOldEase && E > 0.f && E < 900.f)
			{
				const SM::FMountRoad& M = SM::Road(); float Best = 1.0e18f;
				for (int32 i = 0; i + 1 < M.Q.Num(); ++i) { const FVector2D A = M.Q[i], AB = M.Q[i + 1] - A; const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f); Best = FMath::Min(Best, float(FVector2D::DistSquared(P, A + AB * T))); }
				Wd = FMath::Lerp(200.f, FMath::Clamp(FMath::Abs(Pd.Z - Out) * 1.25f, 200.f, 900.f), Smooth(SM::Bench + 100.f, SM::Bench + 600.f, FMath::Sqrt(Best)));   // (eased in off the road: no step at its edge)
			}
			if (E < Wd) Out = FMath::Lerp(Pd.Z, Out, Smooth(0.f, Wd, E));
		}
	if (SM::GPits.bReady) Out += SM::PitAt(P);   // (2026-12-08: closed hollows filled, SilverPrepare)
	return Out;
}

bool JeebOpen::SilverOnLedge(float X, float Y)
{
	const FVector2D P(X, Y);
	if (FVector2D::DistSquared(P, SM::Mid()) > FMath::Square(SilverReach) || SM::Entry().Road < 0) return false;
	float W; bool bLedge = false;
	SM::Shape(P, W, nullptr, &bLedge);
	return bLedge;
}


bool JeebOpen::SilverWallsAt(float X, float Y)
{
	// (round 2, 2026-11-28) the fine ground draws stone walls only on the cliff's side: elsewhere on the mountain (the road's cut banks,
	// the crags) its steep faces stay ordinary ground, so no rows of little stepped stone faces show along the road
	const FVector2D P(X, Y);
	if (FVector2D::DistSquared(P, SM::Mid()) > FMath::Square(SilverReach) || SM::Entry().Road < 0) return true;
	const FVector2D D = P - SM::Mid();
	const float Dc = FMath::RadiansToDegrees(FMath::Abs(SM::Ang(FMath::Atan2(D.Y, D.X) - SM::Entry().PhiE - PI))) + 14.f * Perlin(P, 2600.f, 1.1f, 6.2f) + 6.f * Perlin(P, 800.f, -3.4f, 2.2f);
	// (round 4: round a road house's pad the pad's own rule decides, below; two of the hairpin pads lie just inside the cliff's side,
	// where a few steep triangles of their grass banks drew as loose stone slabs standing beside the house)
	for (const SM::FPad& Pd : SM::Road().Pads)
		if (FVector2D::DistSquared(P, Pd.C) < FMath::Square(Pd.R + 1100.f) && Pd.SD(P) < 900.f) { float W; return Pd.bCrag && Pd.SD(P) < 700.f && SM::Shape(P, W) < Pd.Z + 60.f; }
	if (SM::Cfg().bOn && (SM::Cfg().Peaks.Num() || SM::Cfg().bPeakMap))   // (2026-12-08: the summit peaks' sheer faces are stone like the cliff's)
	{
		float Near = 0.f; const float Hp = SM::PeakH(P, float(D.Size()), SM::Entry().PhiE, &Near);
		float W; if (Near > 0.15f && Hp > SM::Shape(P, W) - 50.f) return true;
	}
	if (Dc < SM::CliffNone + 6.f) return true;   // (well past the cliff's fade: its ends need their walls, or their faces stretch)
	// (round 4: a road house's pad stands on a stone face, but only where the pad is built out over the slope: where it is cut into the
	// hill, the mountain's own ground standing higher than the pad, the bank is grass, and a stray steep triangle there drew as a
	// loose stone shard behind the house)
	for (const SM::FPad& Pd : SM::Road().Pads)
		if (Pd.bCrag && FVector2D::DistSquared(P, Pd.C) < FMath::Square(Pd.R + 900.f) && Pd.SD(P) < 700.f) { float W; return SM::Shape(P, W) < Pd.Z + 60.f; }
	return false;
}
const TArray<FVector2D>& JeebOpen::SilverRoadLine() { return SM::Road().Line; }
// (2026-12-11, agent silverroad: -RoadCheck found 849 points on the road with ground drawn up to 1.5 m over it, all from the mountain's own
// walled 2 m patch. The road's cut banks are 52 degrees, a rise of more than 2.5 m between two grid points, and the walled patch moved
// every such point sideways onto the "drop" (AWorldTerrain::BuildFine, meant for the cliff's sheer walls), so the bank's top points were
// pulled out over the bench and its triangles drawn over the road. A cut bank is a slope, not a wall: within 14 m of the road the points
// stay on their grid. -OldRoadSnap: as before)
bool JeebOpen::SilverRoadUnsnapped(float X, float Y)
{
	static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("OldRoadSnap"));
	const FVector2D P(X, Y);
	if (bOld || SM::tBuilding || FVector2D::DistSquared(P, SM::Mid()) > FMath::Square(SilverReach) || SM::Entry().Road < 0) return false;
	const SM::FMountRoad& M = SM::Road();
	constexpr float R = SM::Bench + 1100.f;
	for (const SM::FChunk& Ch : M.Chunks)
	{
		if (Ch.Box.ComputeSquaredDistanceToPoint(P) > R * R) continue;
		for (int32 i = Ch.A; i < Ch.B; ++i)
		{
			const FVector2D A = M.Q[i], AB = M.Q[i + 1] - A;
			const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
			if (FVector2D::DistSquared(P, A + AB * T) < R * R) return true;
		}
	}
	return false;
}

void JeebOpen::SilverReset()
{
	SM::GWear = SM::FWearGrid();
	SM::GPits = SM::FPitGrid();
}

void JeebOpen::SilverPrepare()
{
	const double T0 = FPlatformTime::Seconds();
	SilverReset();
	if (SM::Entry().Road < 0) return;
	SM::Road();
	// the rolls: the village's plots, plaza and doors first (they do not read the ground), then a 2 m grid of gentle noise over the top,
	// held level within 3-9 m of any wall, 2-8 m of a door and 2-12 m past the plaza's edge, fading out before the top's edge
	const TArray<JeebSilver::FPlot>& Plots = JeebSilver::Plots();
	const FVector2D C = SM::Mid();
	SM::FRolls R;
	R.N = 81; R.O = C - FVector2D(8000.f, 8000.f);
	R.V.SetNumZeroed(R.N * R.N);
	TArray<FVector2D> Doors;
	for (const JeebSilver::FPlot& Pl : Plots) Doors.Add(JeebSilver::DoorSpot(Pl, 60.f));
	// (2026-11-28, owner: "the summit more hilly ... as if the mountain came to a rounded point", "twice as hilly as Oak Hill in the downtown":
	// Oak Hill's middle 60 m spans about 4.4 m, so a field of knolls and dips spanning about 9 m; each building sits on its own level pad at
	// the field's height under it (pads near the plaza ease to its level, and close neighbours stay within a walkable step of each other);
	// between them the ground follows the field, and the slope pass below keeps every lane under about 11 degrees)
	auto Field = [&](const FVector2D& P)
	{
		const FVector2D Q(P.X * 0.682f - P.Y * 0.731f, P.X * 0.731f + P.Y * 0.682f);
		const float D = FVector2D::Distance(P, C);
		return 650.f * Smooth(JeebSilver::PlazaR + 300.f, SM::Rs - 2000.f, D) * (1.f - Smooth(SM::Rs - 2000.f, SM::Rs, D)) + 620.f * Perlin(P, 2600.f, 3.3f, -6.1f) + 230.f * Perlin(Q, 1100.f, -1.7f, 2.4f) + 200.f * Perlin(P, 5300.f, -5.2f, 1.9f);
	};
	TArray<float> Lv; Lv.SetNumZeroed(Plots.Num());
	for (int32 p = 0; p < Plots.Num(); ++p)
	{
		const float D = FVector2D::Distance(Plots[p].Centre, C);
		Lv[p] = Field(Plots[p].Centre) * Smooth(JeebSilver::PlazaR + 300.f, JeebSilver::PlazaR + 2500.f, D - Plots[p].Reach * 0.5f) * (1.f - Smooth(SM::Rs - 1500.f, SM::Rs, D + Plots[p].Reach * 0.5f));
	}
	for (int32 Pass = 0; Pass < 40; ++Pass)
		for (int32 p = 0; p < Plots.Num(); ++p)
			for (int32 q = 0; q < Plots.Num(); ++q)
			{
				if (p == q) continue;
				const float Gap = FMath::Max(float(FVector2D::Distance(Plots[p].Centre, Plots[q].Centre)) - Plots[p].Reach - Plots[q].Reach, 0.f) + 400.f;
				Lv[p] = FMath::Clamp(Lv[p], Lv[q] - 0.2f * Gap, Lv[q] + 0.2f * Gap);
			}
	float Hi = 0.f, Lo = 0.f;
	TArray<bool> Hold; Hold.Reserve(R.N * R.N);
	TArray<bool> Lane; Lane.Reserve(R.N * R.N);   // (cobbles and a metre round them: about 7 degrees along the grid, under 11 across)
	for (int32 i = 0; i < R.N; ++i)
		for (int32 j = 0; j < R.N; ++j)
		{
			const FVector2D P = R.O + FVector2D(i * 200.f, j * 200.f);
			Lane.Add(JeebSilver::StreetClearance(P.X, P.Y) < 200.f);
			const float D = FVector2D::Distance(P, C);
			const float K0 = Smooth(SM::Rs, SM::Rs - 2500.f, D) * Smooth(JeebSilver::PlazaR + 200.f, JeebSilver::PlazaR + 1200.f, D);
			float K = K0;
			// the nearest pad's level (by its walls), and how far the field gives way to it (a pad by the top's edge or the plaza keeps its own level)
			int32 Near = -1; float Nd = 1.0e9f;
			for (int32 p = 0; p < Plots.Num(); ++p)
			{
				if (FVector2D::DistSquared(Plots[p].Centre, P) > FMath::Square(Plots[p].Reach + 2500.f)) continue;
				const float Sd = JeebSilver::WallSD(Plots[p], P.X, P.Y);
				K *= Smooth(300.f, 1600.f, Sd);
				K *= Smooth(200.f, 1000.f, float(FVector2D::Distance(Doors[p], P)));
				if (Sd < Nd) { Nd = Sd; Near = p; }
			}
			const float Base = Near >= 0 && Nd < 300.f ? Lv[Near] : Near >= 0 && K0 > 0.f ? Lv[Near] : Near >= 0 ? Lv[Near] * Smooth(1200.f, 300.f, Nd) : 0.f;
			const float V = FMath::Lerp(Base, Field(P), K);
			Hold.Add(K <= 0.f);
			R.V[i * R.N + j] = V; Hi = FMath::Max(Hi, V); Lo = FMath::Min(Lo, V);
		}
	// (no step between two 2 m cells over 28 cm: about 8 degrees along the grid, 11 across it; the level cells stay put)
	{
		constexpr float Lim = 38.f;   // (about 11 degrees along the grid; the lanes measured in JEEBMOUNT relief)
		for (int32 Pass = 0; Pass < 60; ++Pass)
		{
			bool bAny = false;
			for (int32 i = 0; i < R.N; ++i)
				for (int32 j = 0; j < R.N; ++j)
				{
					const int32 k = i * R.N + j;
					if (Hold[k]) continue;
					const float L = Lane[k] ? 26.f : Lim;
					float V = R.V[k];
					for (const FIntPoint O : { FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1) })
					{
						const int32 a = i + O.X, b = j + O.Y;
						if (a < 0 || b < 0 || a >= R.N || b >= R.N) continue;
						const float Nv = R.V[a * R.N + b];
						V = FMath::Clamp(V, Nv - L, Nv + L);
					}
					if (V != R.V[k]) { R.V[k] = V; bAny = true; }
				}
			if (!bAny) break;
		}
		// (then softened: the limit leaves creases along the 2 m grid that the snow, which reads the slope, drew as zigzags; four 3x3 passes
		// round them off, the level cells kept)
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			const TArray<float> Was = R.V;
			for (int32 i = 1; i < R.N - 1; ++i)
				for (int32 j = 1; j < R.N - 1; ++j)
				{
					const int32 k = i * R.N + j;
					if (Hold[k]) continue;
					float Sum = 0.f;
					for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) Sum += Was[(i + a) * R.N + j + b];
					R.V[k] = Sum / 9.f;
				}
		}
		Hi = 0.f; Lo = 0.f;
		for (const float V : R.V) { Hi = FMath::Max(Hi, V); Lo = FMath::Min(Lo, V); }
	}
	R.bReady = true;
	SM::GRolls = MoveTemp(R);
	UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT summit rolls %.0f to %.0f cm (level under %d buildings, the plaza and every door); hash=%08x; %.0f ms"),
		Lo, Hi, Plots.Num(), FCrc::MemCrc32(SM::GRolls.V.GetData(), SM::GRolls.V.Num() * sizeof(float)), (FPlatformTime::Seconds() - T0) * 1000.0);
	// (2026-12-08, agent mouths: a player's machine builds the world twice, behind the starting screen and again on joining; the second time
	// the pits were searched on ground that already had the first time's fill in it, found other pits (hash 4a64ece8, the server d3b170ee),
	// and the whole mountain's ground, ladders and the Deeps' rock then differed from the server's. Searched on the bare ground every time.)
	SM::GPits = SM::FPitGrid();
	// (2026-12-09, agent terrain) The wear, before the pits (which then drain whatever it leaves). On the mountain without its peaks:
	// 1. a morphological opening (SilverShape.ini Wear: slope, radius): whatever is narrower than twice the radius comes down to the
	//    ground round it (the opening by a flat disc), but keeps a point with sides of the slope as wide as it was (the opening by a cone;
	//    the higher of the two), so a 6 m fin 60 m tall becomes a 6 m crag and a broad buttress or a real wall stays; then the closing,
	//    which fills slots the same way. (The cone alone, the first try, also wore the cliff's own steps into one 62 degree ramp wherever
	//    a ledge was narrower than its wall was tall; the flat disc leaves every wall and ledge as it is.)
	// 2. a short settling (passes, degrees) only round what was cut: the stumps shed scree onto their feet.
	// Only on the cliff's half of the mountain (within 65 degrees of the cliff's middle, eased out to 75: the columns stood at the cliff's
	// ends), never on the village, the road and its houses, water, or the ladders' stretch of cliff (within 24 degrees, eased in to 30).
	SM::GWear = SM::FWearGrid();
	if (SM::Cfg().WearSlope > 0.f)
	{
		const double T1 = FPlatformTime::Seconds();
		TGuardValue<bool> NoPeaks(SM::GNoPeaks, true);
		SM::FWearGrid G;
		G.N = 2 * FMath::CeilToInt(SilverReach / 200.f) + 1; G.O = C - FVector2D(1.f, 1.f) * 200.f * (G.N / 2);
		const int32 N = G.N, NN = N * N;
		TArray<float> Z, M, Fd; Z.SetNumUninitialized(NN); M.SetNumZeroed(NN); Fd.SetNumUninitialized(NN);
		const SM::FMountRoad& Rd = SM::Road();
		const float PhiE = SM::Entry().PhiE;
		for (int32 i = 0; i < N; ++i)
			for (int32 j = 0; j < N; ++j)
			{
				const int32 k = i * N + j; const FVector2D P = G.O + FVector2D(i * 200.f, j * 200.f);
				Z[k] = JeebTerrain::HeightAt(P.X, P.Y);
				const float D = FVector2D::Distance(P, C);
				const float Cl = FMath::RadiansToDegrees(FMath::Abs(SM::Ang(FMath::Atan2(P.Y - C.Y, P.X - C.X) - PhiE - PI)));
				const bool bHold = i < 2 || j < 2 || i >= N - 2 || j >= N - 2 || Z[k] < JeebWorld::RiverLevel + 400.f || JeebWorld::WaterEdge(P.X, P.Y) < 600.f || JeebOpen::SilverOnPad(P.X, P.Y, 800.f);
				Fd[k] = bHold ? 0.f : 1.f;
				M[k] = Smooth(SM::Rs + 600.f, SM::Rs + 1400.f, D) * (1.f - Smooth(SilverReach - 6000.f, SilverReach - 2500.f, D)) * Smooth(SM::Cfg().WearKeepFrom, SM::Cfg().WearKeepTo, Cl) * (1.f - Smooth(65.f, 75.f, Cl)) * Smooth(0.3f, 0.9f, JeebOpen::SilverMountW(P.X, P.Y));
			}
		for (int32 q = 0; q < Rd.Q.Num(); ++q)   // (the road, its bench and 11 m of bank each side)
		{
			const int32 I0 = FMath::RoundToInt((Rd.Q[q].X - G.O.X) / 200.f), J0 = FMath::RoundToInt((Rd.Q[q].Y - G.O.Y) / 200.f);
			for (int32 a = -8; a <= 8; ++a) for (int32 b = -8; b <= 8; ++b)
			{
				const int32 i = I0 + a, j = J0 + b; if (i < 0 || j < 0 || i >= N || j >= N) continue;
				if (FVector2D::Distance(G.O + FVector2D(i * 200.f, j * 200.f), Rd.Q[q]) < SM::Bench + 1100.f) Fd[i * N + j] = 0.f;
			}
		}
		// (the held cells stay 0 and the wear eases in over about 12 m beside them)
		{
			TArray<uint8> Keep; Keep.SetNumUninitialized(NN);
			for (int32 k = 0; k < NN; ++k) Keep[k] = Fd[k] == 0.f;
			for (int32 Pass = 0; Pass < 8; ++Pass)
			{
				const TArray<float> Was = Fd;
				for (int32 i = 1; i < N - 1; ++i)
					for (int32 j = 1; j < N - 1; ++j)
					{
						const int32 k = i * N + j; if (Keep[k]) continue;
						float Sum = 0.f; for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) Sum += Was[(i + a) * N + j + b];
						Fd[k] = Sum / 9.f;
					}
			}
			for (int32 k = 0; k < NN; ++k) M[k] *= Smooth(0.35f, 0.95f, Fd[k]);
		}
		// the cone's cells, and the box of cells that matter
		const int32 Rc = FMath::CeilToInt(SM::Cfg().WearRadius / 200.f);
		struct FOff { int32 A, B; float W; };
		TArray<FOff> Offs;
		for (int32 a = -Rc; a <= Rc; ++a) for (int32 b = -Rc; b <= Rc; ++b) { const float Dd = FMath::Sqrt(float(a * a + b * b)) * 200.f; if (Dd <= SM::Cfg().WearRadius + 1.f) Offs.Add({ a, b, Dd * SM::Cfg().WearSlope }); }
		int32 I0 = N, I1 = -1, J0 = N, J1 = -1;
		for (int32 i = 0; i < N; ++i) for (int32 j = 0; j < N; ++j) if (M[i * N + j] > 0.f) { I0 = FMath::Min(I0, i); I1 = FMath::Max(I1, i); J0 = FMath::Min(J0, j); J1 = FMath::Max(J1, j); }
		G.V.SetNumZeroed(NN);
		int32 Cut = 0, Filled = 0, Zone = 0; float CutMax = 0.f, FillMax = 0.f, Moved = 0.f; FVector2D CutAt = C;
		if (I1 >= 0)
		{
			// (each pass over the box grown by what the later passes still read; outside it the pass keeps its input)
			auto Pass = [&](const TArray<float>& Src, TArray<float>& Out, bool bMin, int32 Grow, float Cone)
			{
				Out = Src;
				const int32 a0 = FMath::Max(0, I0 - Grow * Rc), a1 = FMath::Min(N - 1, I1 + Grow * Rc), b0 = FMath::Max(0, J0 - Grow * Rc), b1 = FMath::Min(N - 1, J1 + Grow * Rc);
				for (int32 i = a0; i <= a1; ++i)
					for (int32 j = b0; j <= b1; ++j)
					{
						float V = bMin ? 1.0e9f : -1.0e9f;
						for (const FOff& O : Offs)
						{
							const int32 x = i + O.A, y = j + O.B; if (x < 0 || y < 0 || x >= N || y >= N) continue;
							const float Q = bMin ? Src[x * N + y] + O.W * Cone : Src[x * N + y] - O.W * Cone;
							if (bMin ? Q < V : Q > V) V = Q;
						}
						Out[i * N + j] = V;
					}
			};
			TArray<float> A1, A2, A3, A4, B1, B2;
			Pass(Z, A1, true, 3, 1.f); Pass(A1, A2, false, 2, 1.f);    // the opening: columns and fins down, by the cone
			Pass(Z, B1, true, 3, 0.f); Pass(B1, B2, false, 2, 0.f);    // and by the flat disc
			for (int32 k = 0; k < NN; ++k) A2[k] = FMath::Max(A2[k], B2[k]);
			Pass(A2, A3, false, 1, 1.f); Pass(A3, A4, true, 0, 1.f);   // the closing: slots filled
			Pass(A2, B1, false, 1, 0.f); Pass(B1, B2, true, 0, 0.f);
			for (int32 k = 0; k < NN; ++k) A4[k] = FMath::Min(A4[k], B2[k]);
			TArray<float> Hn = Z, Wz; Wz.SetNumZeroed(NN);
			for (int32 k = 0; k < NN; ++k)
			{
				if (M[k] <= 0.f) continue;
				Hn[k] = Z[k] + M[k] * (A4[k] - Z[k]);
				const float Dz = Hn[k] - Z[k];
				if (Dz < -100.f) { ++Cut; if (-Dz > CutMax) { CutMax = -Dz; CutAt = G.O + FVector2D((k / N) * 200.f, (k % N) * 200.f); } }
				if (Dz > 100.f) { ++Filled; FillMax = FMath::Max(FillMax, Dz); }
				if (FMath::Abs(Dz) > 200.f) Wz[k] = 1.f;
			}
			// the settling: 4 m round what changed by 2 m or more, eased
			for (int32 Pp = 0; Pp < 4; ++Pp)
			{
				const TArray<float> Was = Wz;
				for (int32 i = 1; i < N - 1; ++i)
					for (int32 j = 1; j < N - 1; ++j)
					{
						float Mx = 0.f, Sum = 0.f;
						for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) { const float V = Was[(i + a) * N + j + b]; Mx = FMath::Max(Mx, V); Sum += V; }
						Wz[i * N + j] = Pp < 2 ? Mx : Sum / 9.f;
					}
			}
			for (int32 k = 0; k < NN; ++k) { Wz[k] *= M[k]; if (Wz[k] > 0.5f) ++Zone; }
			const float Tal = FMath::Tan(FMath::DegreesToRadians(SM::Cfg().WearTalus)) * 200.f;
			const int32 Nb[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
			TArray<float> Dh; Dh.SetNumUninitialized(NN);
			for (int32 It = 0; It < SM::Cfg().WearPasses; ++It)
			{
				FMemory::Memzero(Dh.GetData(), NN * sizeof(float));
				for (int32 i = 1; i < N - 1; ++i)
					for (int32 j = 1; j < N - 1; ++j)
					{
						const int32 k = i * N + j; if (Wz[k] <= 0.01f) continue;
						float Best = 0.f; int32 Bq = -1;
						for (int32 n = 0; n < 8; ++n) { const int32 q = k + Nb[n][0] * N + Nb[n][1]; const float Ex = Hn[k] - Hn[q] - Tal * (n < 4 ? 1.f : UE_SQRT_2); if (Ex > Best) { Best = Ex; Bq = q; } }
						if (Bq < 0 || Wz[Bq] <= 0.01f) continue;
						const float Mv = 0.3f * Best * FMath::Min(Wz[k], Wz[Bq]);
						Dh[k] -= Mv; Dh[Bq] += Mv; Moved += Mv;
					}
				for (int32 k = 0; k < NN; ++k) Hn[k] += Dh[k];
			}
			for (int32 k = 0; k < NN; ++k) { const float Dz = Hn[k] - Z[k]; G.V[k] = FMath::Abs(Dz) < 1.f ? 0.f : Dz; }
		}
		G.bReady = true;
		const uint32 Hh = FCrc::MemCrc32(G.V.GetData(), G.V.Num() * sizeof(float));
		SM::GWear = MoveTemp(G);
		UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT wear: cone %.2f (%.0f deg) over %.0f m: %d cells of 2 m cut by 1 m+ (most %.1f m at %.0f %.0f), %d filled (most %.1f m); settled %d cells, %d passes at %.0f deg, %.0f m3 moved; hash=%08x; %.0f ms"),
			SM::Cfg().WearSlope, FMath::RadiansToDegrees(FMath::Atan(SM::Cfg().WearSlope)), SM::Cfg().WearRadius / 100.f, Cut, CutMax / 100.f, CutAt.X, CutAt.Y, Filled, FillMax / 100.f, Zone, SM::Cfg().WearPasses, SM::Cfg().WearTalus, Moved * 4.f / 100.f, Hh, (FPlatformTime::Seconds() - T1) * 1000.0);
	}
	if (SM::Cfg().PitFill > 0.f)
	{
		const double T1 = FPlatformTime::Seconds();
		SM::FPitGrid G;
		G.N = 2 * FMath::CeilToInt(SilverReach / 200.f) + 1; G.O = C - FVector2D(1.f, 1.f) * 200.f * (G.N / 2);
		const int32 N = G.N, NN = N * N;
		TArray<float> Z; Z.SetNumUninitialized(NN);
		TArray<uint8> Kind; Kind.SetNumZeroed(NN);   // 0 free, 1 an outlet (off the mountain, water, the edge), 2 held (road, pads, village)
		const SM::FMountRoad& Rd = SM::Road();
		for (int32 i = 0; i < N; ++i)
			for (int32 j = 0; j < N; ++j)
			{
				const int32 k = i * N + j; const FVector2D P = G.O + FVector2D(i * 200.f, j * 200.f);
				const float D = FVector2D::Distance(P, C);
				if (i == 0 || j == 0 || i == N - 1 || j == N - 1 || D > SilverReach - 1000.f) { Kind[k] = 1; Z[k] = JeebTerrain::HeightAt(P.X, P.Y); continue; }
				Z[k] = JeebTerrain::HeightAt(P.X, P.Y);
				if (JeebOpen::SilverMountW(P.X, P.Y) < 0.3f || Z[k] < JeebWorld::RiverLevel + 400.f || JeebWorld::WaterEdge(P.X, P.Y) < 600.f) Kind[k] = 1;
				else if (D < SM::Rs + 300.f || JeebOpen::SilverOnPad(P.X, P.Y, 200.f)) Kind[k] = 2;
			}
		// the road's bench (and a metre beside it) is held: its own level decides there
		for (int32 q = 0; q < Rd.Q.Num(); ++q)
		{
			const int32 I0 = FMath::RoundToInt((Rd.Q[q].X - G.O.X) / 200.f), J0 = FMath::RoundToInt((Rd.Q[q].Y - G.O.Y) / 200.f);
			for (int32 a = -3; a <= 3; ++a) for (int32 b = -3; b <= 3; ++b)
			{
				const int32 i = I0 + a, j = J0 + b; if (i < 0 || j < 0 || i >= N || j >= N) continue;
				if (FVector2D::Distance(G.O + FVector2D(i * 200.f, j * 200.f), Rd.Q[q]) < SM::Bench + 100.f && Kind[i * N + j] == 0) Kind[i * N + j] = 2;
			}
		}
		// priority flood from the outlets (held cells take part at their own height and are never raised)
		TArray<float> F = Z; TArray<uint8> Done; Done.SetNumZeroed(NN);
		struct FQ { float H; int32 K; bool operator<(const FQ& O) const { return H < O.H || (H == O.H && K < O.K); } };
		TArray<FQ> Heap;
		for (int32 k = 0; k < NN; ++k) if (Kind[k] == 1) { Done[k] = 1; Heap.HeapPush({ F[k], k }); }
		constexpr float Eps = 2.f;   // (cm per 2 m: a 1% fall)
		while (Heap.Num())
		{
			FQ Q; Heap.HeapPop(Q);
			const int32 i = Q.K / N, j = Q.K % N;
			for (const FIntPoint O : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
			{
				const int32 a = i + O.X, b = j + O.Y; if (a < 0 || b < 0 || a >= N || b >= N) continue;
				const int32 n = a * N + b; if (Done[n]) continue; Done[n] = 1;
				if (Kind[n] == 0 && F[n] < Q.H + Eps) F[n] = Q.H + Eps;
				Heap.HeapPush({ F[n], n });
			}
		}
		const float Cap = SM::Cfg().PitFill * 100.f;
		G.V.SetNumZeroed(NN);
		int32 Cells = 0, Capped = 0; float Deep = 0.f; FVector2D DeepAt = C;
		for (int32 k = 0; k < NN; ++k)
		{
			float Dz = F[k] - Z[k];
			if (Dz < 15.f) continue;   // (the 1% fall alone over a flat shelf is not a hollow)
			if (Dz > Cap) { ++Capped; Dz = Cap; }
			G.V[k] = Dz; ++Cells;
			if (Dz > Deep) { Deep = Dz; DeepAt = G.O + FVector2D((k / N) * 200.f, (k % N) * 200.f); }
		}
		// the edge rounded: twice, each cell takes the most of itself and its neighbours' mean, so the fill spreads softly and never shrinks
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const TArray<float> Was = G.V;
			for (int32 i = 1; i < N - 1; ++i)
				for (int32 j = 1; j < N - 1; ++j)
				{
					const int32 k = i * N + j; if (Kind[k] != 0) continue;
					float Sum = 0.f; for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) Sum += Was[(i + a) * N + j + b];
					G.V[k] = FMath::Max(Was[k], Sum / 9.f);
				}
		}
		G.bReady = true;
		const uint32 Hh = FCrc::MemCrc32(G.V.GetData(), G.V.Num() * sizeof(float));
		SM::GPits = MoveTemp(G);
		UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT pits: %d cells of 2 m filled (%.0f m2), deepest %.1f m at %.0f %.0f (%d capped at %.0f m); hash=%08x; %.0f ms"),
			Cells, Cells * 4.f, Deep / 100.f, DeepAt.X, DeepAt.Y, Capped, Cap / 100.f, Hh, (FPlatformTime::Seconds() - T1) * 1000.0);
	}
}

void JeebOpen::SilverLogStats()
{
	{
		// (2026-11-28, owner: "twice as hilly as Oak Hill in the downtown") the ground's relief in each town's middle 60 m: the 5-95% height
		// range and the median and 90% slope over 4 m
		auto Relief = [](const FVector2D& C, const TCHAR* Name)
		{
			TArray<float> Z, G;
			for (float X = -6000.f; X <= 6000.f; X += 400.f)
				for (float Y = -6000.f; Y <= 6000.f; Y += 400.f)
				{
					if (X * X + Y * Y > 6000.f * 6000.f) continue;
					const float Za = JeebTerrain::HeightAt(C.X + X, C.Y + Y);
					Z.Add(Za);
					const float Gx = JeebTerrain::HeightAt(C.X + X + 400.f, C.Y + Y) - Za, Gy = JeebTerrain::HeightAt(C.X + X, C.Y + Y + 400.f) - Za;
					G.Add(FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(Gx * Gx + Gy * Gy) / 400.f)));
				}
			Z.Sort(); G.Sort();
			const float Range = (Z[Z.Num() * 95 / 100] - Z[Z.Num() * 5 / 100]) / 100.f;
			UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT relief %s: middle 60 m spans %.1f m (5-95%%), slope median %.1f deg, 90%% %.1f deg, steepest %.1f deg"), Name, Range, G[G.Num() / 2], G[G.Num() * 9 / 10], G.Last());
		};
		Relief(FVector2D(JeebOakHill::PosX, JeebOakHill::PosY), TEXT("Oak Hill"));
		Relief(SM::Mid(), TEXT("Silver Point"));
		// (no floating corners: under each village building's walls, how far the ground strays from the height at its middle)
		float Worst = 0.f; const TCHAR* WorstId = TEXT("-"); TArray<float> Pads; FVector2D WorstAt = FVector2D::ZeroVector; float WorstSd = 0.f;
		for (const JeebSilver::FPlot& Pl : JeebSilver::Plots())
		{
			const float Z0 = JeebTerrain::HeightAt(Pl.Centre.X, Pl.Centre.Y);
			Pads.Add(Z0);
			for (float X = -Pl.Reach; X <= Pl.Reach; X += 100.f)
				for (float Y = -Pl.Reach; Y <= Pl.Reach; Y += 100.f)
				{
					const FVector2D Q = Pl.Centre + FVector2D(X, Y);
					if (JeebSilver::WallSD(Pl, Q.X, Q.Y) > 0.f) continue;
					const float Dz = FMath::Abs(JeebTerrain::HeightAt(Q.X, Q.Y) - Z0);
					if (Dz > Worst) { Worst = Dz; WorstId = Pl.Id; WorstAt = Q; WorstSd = JeebSilver::WallSD(Pl, Q.X, Q.Y); }
				}
		}
		Pads.Sort();
		{
			// the cobbled lanes' slope over 4 m (owner: under about 12 degrees)
			const FVector2D C = SM::Mid(); TArray<float> G;
			for (float X = -SM::Rs; X <= SM::Rs; X += 200.f)
				for (float Y = -SM::Rs; Y <= SM::Rs; Y += 200.f)
				{
					const FVector2D Q = C + FVector2D(X, Y);
					if (JeebSilver::StreetClearance(Q.X, Q.Y) > 0.f) continue;
					const float Za = JeebTerrain::HeightAt(Q.X, Q.Y);
					const float Gx = JeebTerrain::HeightAt(Q.X + 200.f, Q.Y) - JeebTerrain::HeightAt(Q.X - 200.f, Q.Y), Gy = JeebTerrain::HeightAt(Q.X, Q.Y + 200.f) - JeebTerrain::HeightAt(Q.X, Q.Y - 200.f);
					(void)Za; G.Add(FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(Gx * Gx + Gy * Gy) / 400.f)));
				}
			G.Sort();
			if (G.Num()) UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT village lanes: %d samples, slope median %.1f deg, 95%% %.1f deg, steepest %.1f deg"), G.Num(), G[G.Num() / 2], G[G.Num() * 95 / 100], G.Last());
		}
		if (Pads.Num()) UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT village pads: %d buildings from %.1f to %.1f m; ground under the walls strays at most %.0f cm from the middle (%s, at %.0f %.0f, %.0f cm inside its walls, roll there %.0f, at its middle %.0f)"), Pads.Num(), Pads[0] / 100.f, Pads.Last() / 100.f, Worst, WorstId, WorstAt.X, WorstAt.Y, -WorstSd, SM::RollAt(WorstAt), [&]() { for (const JeebSilver::FPlot& Pl : JeebSilver::Plots()) if (Pl.Id == WorstId) return SM::RollAt(Pl.Centre); return -1.f; }());
	}
	const SM::FMountRoad& M = SM::Road();
	if (M.Line.Num() < 2) return;
	const FVector2D C = SM::Mid();
	// the road as built: steepest over 15 m, worst sideways tilt, how far the ground is from the road's own height
	float Worst = 0.f, Tilt = 0.f, Off = 0.f; FVector2D WorstAt = C, TiltAt = C;
	for (int32 i = 25; i < M.Line.Num(); i += 25)
	{
		const FVector2D A = M.Line[i - 25], B = M.Line[i];
		const float Za = JeebTerrain::HeightAt(A.X, A.Y), Zb = JeebTerrain::HeightAt(B.X, B.Y);
		const float G = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Zb - Za) / FMath::Max(float(FVector2D::Distance(A, B)), 1.f)));
		if (G > Worst) { Worst = G; WorstAt = B; }
		const FVector2D Side = FVector2D(-(B - A).Y, (B - A).X).GetSafeNormal() * 120.f;
		{ const float Tl = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(JeebTerrain::HeightAt(B.X + Side.X, B.Y + Side.Y) - JeebTerrain::HeightAt(B.X - Side.X, B.Y - Side.Y)) / 240.f)); if (Tl > Tilt) { Tilt = Tl; TiltAt = B; } }
	}
	for (int32 i = 0; i < M.Q.Num(); ++i) Off = FMath::Max(Off, FMath::Abs(JeebTerrain::HeightAt(M.Q[i].X, M.Q[i].Y) - M.Z[i]));
	// the cliff: the biggest drop along its middle bearing, and the peak against the land round it
	const float PhiC = SM::Entry().PhiE + PI;
	const FVector2D Dir(FMath::Cos(PhiC), FMath::Sin(PhiC));
	float Drop = 0.f, Prev = JeebTerrain::HeightAt(C.X + Dir.X * 6000.f, C.Y + Dir.Y * 6000.f);
	float Foot = Prev;
	for (float R = 6100.f; R < 30000.f; R += 100.f) { const float Z = JeebTerrain::HeightAt(C.X + Dir.X * R, C.Y + Dir.Y * R); Drop = FMath::Max(Drop, Prev - Z); Prev = Z; Foot = FMath::Min(Foot, Z); }
	float Around = 0.f;
	for (int32 a = 0; a < 16; ++a) { const FVector2D Q = C + FVector2D(FMath::Cos(a * PI / 8.f), FMath::Sin(a * PI / 8.f)) * 45000.f; Around = FMath::Max(Around, JeebTerrain::HeightAt(Q.X, Q.Y)); }
	// the slopes away from the cliff: steepest over 4 m
	float Steep = 0.f; FVector2D SteepAt = C;
	for (float X = C.X - SilverReach; X < C.X + SilverReach; X += 400.f)
		for (float Y = C.Y - SilverReach; Y < C.Y + SilverReach; Y += 400.f)
		{
			const FVector2D D = FVector2D(X, Y) - C;
			if (FMath::RadiansToDegrees(FMath::Abs(SM::Ang(FMath::Atan2(D.Y, D.X) - PhiC))) < 90.f) continue;
			const float G = FMath::Abs(JeebTerrain::HeightAt(X + 200.f, Y) - JeebTerrain::HeightAt(X - 200.f, Y)) / 400.f;
			if (G > Steep) { Steep = G; SteepAt = FVector2D(X, Y); }
		}
	UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT stats: summit %.1f m (middle %.1f m), highest ground 450 m round it %.1f m; road %.0f m from %.1f m to %.1f m, steepest %.1f deg (15 m) at %.0f %.0f, tilt across at most %.1f deg at %.0f %.0f, ground off the road's height at most %.0f cm; cliff: biggest drop in 1 m %.1f m, foot %.1f m; steepest slope away from the cliff %.0f deg at %.0f %.0f"),
		SilverTop / 100.f, JeebTerrain::HeightAt(C.X, C.Y) / 100.f, Around / 100.f, M.Len / 100.f, M.Z0 / 100.f, SilverTop / 100.f, Worst, WorstAt.X, WorstAt.Y, Tilt, TiltAt.X, TiltAt.Y, Off, Drop / 100.f, Foot / 100.f,
		FMath::RadiansToDegrees(FMath::Atan(Steep)), SteepAt.X, SteepAt.Y);
	// eyes for test pictures (-ShotEyes X_Y_A<z>_yaw_pitch): far (the peak over the land), the cliff, the road, the top
	const float PhiE = SM::Entry().PhiE;
	auto Eye = [&](const TCHAR* Name, float Bear, float R, float Up, float LookAtZ)
	{
		const FVector2D Q = C + FVector2D(FMath::Cos(Bear), FMath::Sin(Bear)) * R;
		const float Zg = JeebTerrain::HeightAt(Q.X, Q.Y) + Up;
		const FVector2D To = C - Q;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(LookAtZ - Zg, To.Size()));
		UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT eye %s: %.0f_%.0f_A%.0f_%.0f_%.0f"), Name, Q.X, Q.Y, Zg, Yaw, Pitch);
	};
	Eye(TEXT("far"), PhiE - 0.5f, 120000.f, 2500.f, 10000.f);
	Eye(TEXT("cliff"), PhiC + 0.3f, 46000.f, 1500.f, 11000.f);
	Eye(TEXT("cliffnear"), PhiC - 0.15f, 30000.f, 6000.f, 13000.f);
	Eye(TEXT("road"), PhiE + 0.25f, 58000.f, 12000.f, 7000.f);
	Eye(TEXT("fog"), PhiE + 0.6f, 26000.f, 2500.f, SilverTop + 1500.f);
	Eye(TEXT("top"), PhiE, 6500.f, 1400.f, SilverTop + 300.f);
}

void JeebOpen::SilverWeather(double ServerSeconds, float& OutFog, float& OutSnow)
{
	// slots of 150 s: every other one clear; between them fog or snowfall (now and then nothing), picked from the slot's number, each
	// easing in and out over 30 s inside its own slot, so the two never overlap and a clear spell always lies between
	constexpr double Slot = 150.0;
	const double T = FMath::Max(ServerSeconds, 0.0);
	const int64 K = int64(T / Slot);
	const float In = float((T - double(K) * Slot) / Slot);
	OutFog = OutSnow = 0.f;
	if ((K & 1) == 0) return;
	uint32 H = uint32(int32(K)) * 2246822519u + 0x85ebca6bu; H ^= H >> 15; H *= 2654435761u; H ^= H >> 13;
	const float Amt = Smooth(0.f, 0.2f, In) * Smooth(1.f, 0.8f, In);
	const uint32 Pick = H % 10u;
	if (Pick < 5u) OutFog = Amt; else if (Pick < 9u) OutSnow = Amt;
}

const TArray<TArray<FVector2D>>& JeebOpen::RoadLines()
{
	static const TArray<TArray<FVector2D>> Lines = []()
	{
		TArray<TArray<FVector2D>> A;
		const SM::FEntry& En = SM::Entry();
		for (int32 r = 0; r < Grid().Roads.Num(); ++r)
		{
			const TArray<FVector2D>& L = Grid().Roads[r].Line;
			if (r == En.Road && SM::Road().Line.Num() > 1)   // (Silver Point's: the old line to the mountain's foot, then the mountain road)
			{
				TArray<FVector2D> S(L.GetData(), En.iF);
				S.Append(SM::Road().Line);
				A.Add(MoveTemp(S));
			}
			else A.Add(L);
		}
		return A;
	}();
	return Lines;
}

void JeebOpen::Prepare()
{
	const FGrid& G = Grid();
	float Top = -1.0e9f, Low = 1.0e9f;
	for (float V : G.V) { Top = FMath::Max(Top, V); Low = FMath::Min(Low, V); }
	UE_LOG(LogTemp, Log, TEXT("JEEBOPEN grid %dx%d (%.0f m step) over the whole world: offsets %.1f to %.1f m, %d points lowered to keep slopes under %.0f deg, %d rounded by over 80 cm, %d roads levelled (deepest cut %.1f m, highest bank %.1f m), built in %.0f ms; hash=%08x roads=%08x"),
		G.NI, G.NJ, Step / 100.f, Low / 100.f, Top / 100.f, G.Sloped, FMath::RadiansToDegrees(FMath::Atan(MaxSlope)), G.Rounded, G.Roads.Num(), G.MaxCut / 100.f, G.MaxFill / 100.f, G.Ms, G.Hash, G.RoadHash);
}

void JeebOpen::LogStats()
{
	SilverLogStats();   // (2026-11-27: Silver Point's mountain, JEEBMOUNT)
	// The finished ground on the world's 8 m mesh points where this grid shapes it: the highest ground, slopes per triangle, sharp tops
	const double T0 = FPlatformTime::Seconds();
	const FGrid& G = Grid();
	const int32 NI = G.NI, N = G.NJ;
	TArray<float> H; H.SetNumUninitialized(NI * N);
	for (int32 i = 0; i < NI; ++i) for (int32 j = 0; j < N; ++j) H[i * N + j] = JeebTerrain::HeightAt(G.GX(i), G.GY(j));
	int32 Cells = 0, Over50 = 0, Over70 = 0, Over100 = 0, Peaks = 0, Snowy = 0;
	float Steepest = 0.f, Peak = -1.0e9f; FVector2D SteepAt = FVector2D::ZeroVector, PeakAt = FVector2D::ZeroVector;
	for (int32 i = 1; i + 2 < NI; ++i)
		for (int32 j = 1; j + 2 < N; ++j)
		{
			const int32 k = i * N + j;
			if (G.V[k] == 0.f && G.V[k + 1] == 0.f && G.V[k + N] == 0.f && G.V[k + N + 1] == 0.f) continue;
			const float A = H[k], B = H[k + N], C = H[k + 1], D = H[k + N + 1];
			const float Sl = FMath::Max(FVector2D(B - A, C - A).Size(), FVector2D(D - C, D - B).Size()) / Step;
			++Cells; Over50 += Sl > 0.5f; Over70 += Sl > 0.72f; Over100 += Sl > 1.f; Snowy += A > JeebOpen::SnowFrom;
			if (Sl > Steepest) { Steepest = Sl; SteepAt = FVector2D(G.GX(i), G.GY(j)); }
			if (A > Peak) { Peak = A; PeakAt = FVector2D(G.GX(i), G.GY(j)); }
			float Sum = 0.f; bool bTop = true;
			for (int32 a = -1; a <= 1; ++a) for (int32 b = -1; b <= 1; ++b) { if (!a && !b) continue; const float Hq = H[k + a * N + b]; bTop &= Hq < A; Sum += Hq; }
			Peaks += bTop && A - Sum / 8.f > 80.f;
		}
	UE_LOG(LogTemp, Log, TEXT("JEEBOPEN stats: %d shaped cells (8 m); finished ground hash=%08x; highest ground %.1f m (world) at %.0f %.0f; %d cells above the snow line (%.0f m); slope over 0.5 (27 deg) %.1f%%, over 0.72 (36 deg) %.2f%%, over 1 (45 deg, climbing) %d; steepest %.2f (%.0f deg) at %.0f %.0f; sharp tops (over 80 cm above their 8 neighbours' mean) %d; %.0f ms"),
		Cells, FCrc::MemCrc32(H.GetData(), H.Num() * sizeof(float)), Peak / 100.f, PeakAt.X, PeakAt.Y, Snowy, JeebOpen::SnowFrom / 100.f, Cells ? 100.f * Over50 / Cells : 0.f, Cells ? 100.f * Over70 / Cells : 0.f, Over100,
		Steepest, FMath::RadiansToDegrees(FMath::Atan(Steepest)), SteepAt.X, SteepAt.Y, Peaks, (FPlatformTime::Seconds() - T0) * 1000.0);
	for (int32 r = 0; r < G.Roads.Num(); ++r)
	{
		const TArray<FVector2D>& L = G.Roads[r].Line;
		float Worst = 0.f, High = -1.0e9f; FVector2D WorstAt = L[0];
		for (int32 i = 25; i < L.Num(); i += 25)
		{
			const float D = FVector2D::Distance(L[i], L[i - 25]);
			const float Z = JeebTerrain::HeightAt(L[i].X, L[i].Y);
			const float Gd = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Z - JeebTerrain::HeightAt(L[i - 25].X, L[i - 25].Y)) / FMath::Max(D, 1.f)));
			if (Gd > Worst) { Worst = Gd; WorstAt = L[i]; }
			High = FMath::Max(High, Z);
		}
		const FVector2D Mid = L[L.Num() / 2];
		UE_LOG(LogTemp, Log, TEXT("JEEBOPEN road %d: %.0f m from %.0f %.0f to %.0f %.0f, steepest %.1f degrees (over 15 m) at %.0f %.0f, highest point %.1f m; middle %.0f %.0f"),
			r, G.Roads[r].Len / 100.f, L[0].X, L[0].Y, L.Last().X, L.Last().Y, Worst, WorstAt.X, WorstAt.Y, High / 100.f, Mid.X, Mid.Y);
	}
	for (const FSite& S : Sites())
	{
		// (how level the site is: the finished ground within 30 m of its middle, and what each layer gives 10 m north-east of it)
		float Lo = 1.0e9f, Hi = -1.0e9f;
		for (float Dx = -3000.f; Dx <= 3000.f; Dx += 500.f) for (float Dy = -3000.f; Dy <= 3000.f; Dy += 500.f) { const float Z = JeebTerrain::HeightAt(S.Pos.X + Dx, S.Pos.Y + Dy); Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z); }
		const float Qx = S.Pos.X + 700.f, Qy = S.Pos.Y + 700.f;
		UE_LOG(LogTemp, Log, TEXT("JEEBOPEN site %s level check: ground within 30 m %.0f to %.0f cm; 10 m north-east: land %.0f, hills %.0f, this grid %.0f, finished %.0f"), S.Name, Lo, Hi, JeebWorld::LandHeight(Qx, Qy), JeebHills::Offset(Qx, Qy), Offset(Qx, Qy), JeebTerrain::HeightAt(Qx, Qy));
	}
	for (const FSite& S : Sites())
		UE_LOG(LogTemp, Log, TEXT("JEEBOPEN site %s at %.0f %.0f (ground %.0f): house at %.0f %.0f yaw %.0f, %.0f cm from the nearest road"), S.Name, S.Pos.X, S.Pos.Y, JeebTerrain::HeightAt(S.Pos.X, S.Pos.Y), S.House.X, S.House.Y, S.HouseYaw, JeebTerrain::PathClearance(S.House.X, S.House.Y));
}

// ------------------------------------------------------------------ woods, snow, weather, town sites
float JeebOpen::Woods(float X, float Y)
{
	const FVector2D P(X, Y);
	float Bias = 0.1f;
	// the north-east's high grasslands (east of Silver Point, north of the Anchorage road, to the coast): open, with the odd copse
	Bias -= 0.5f * Smooth(52000.f, 66000.f, Y) * Smooth(-22000.f, -8000.f, X) * Smooth(62000.f, 48000.f, X);
	// toward the tropics in the south-east: groves, not forest
	Bias -= 0.22f * Smooth(-60000.f, -78000.f, X) * Smooth(60000.f, 76000.f, Y);
	const float Val = 0.5f + 0.6f * Perlin(P, 36000.f, 1.7f, -5.2f) + 0.2f * Perlin(P, 9500.f, -3.9f, 2.8f) + Bias;
	const float Dense = Smooth(0.44f, 0.62f, Val);
	// intermittent woods: copses where a 50 m noise says, in the band between plain and forest
	const float Copse = 0.55f * Smooth(0.2f, 0.42f, Val) * Smooth(0.5f, 0.72f, 0.5f + 0.5f * Perlin(P, 5200.f, 8.3f, 0.6f));
	return FMath::Max3(Dense, Copse, 0.03f);
}

float JeebOpen::RoadSideK()
{
	static const float K = []() { if (FParse::Param(FCommandLine::Get(), TEXT("OldRoads"))) return 0.f; float V = 40.f; FParse::Value(FCommandLine::Get(), TEXT("RoadSideK="), V); return FMath::Max(0.f, V); }();
	return K;
}

float JeebOpen::SnowRaw(float X, float Y, float Z, float Up)
{
	if (Z < SnowFrom - 2500.f) return -1.f;
	const FVector2D P(X, Y);
	const float Nz = 0.7f * Perlin(P, 9000.f, 4.9f, -6.3f) + 0.4f * Perlin(P, 2300.f, -2.2f, 7.5f);
	// (steep ground holds less: a 40 degree face stays bare rock about 24 m higher than a gentle one, so rock bands show through)
	// (only the northern range: further south the snow line climbs out of reach, so the lower ranges by the map's west edge and in the
	// north-east stay green)
	const float Base = (Z - SnowFrom) / (SnowTo - SnowFrom) + 0.5f * Nz - 0.8f * Smooth(0.9f, 0.72f, Up) - 1.5f * Smooth(55000.f, 35000.f, X);
	// (2026-11-27, Silver Point's mountain; owner: "I want the snow to start and grass to end roughly 2/3rds of the way up the mountain ...
	// don't just add a line where the snow starts") its own snow line about 117 m up (two thirds of 175; round 2), in a wide band broken by noise at
	// three unrelated sizes (one turned): drifts first in the gullies and on the shady north side, steep and sunny ground bare longest,
	// solid from about 145 m and over the whole top. The grass thins out through the same band (GroundMask GrassAmount).
	if (FVector2D::DistSquared(P, SM::Mid()) < FMath::Square(SilverReach) && !SM::tBuilding && SM::Entry().Road >= 0)
	{
		float W, Hollow;
		SM::Shape(P, W, &Hollow);
		if (W > 0.f)
		{
			const FVector2D Q(X * 0.766f - Y * 0.643f, X * 0.643f + Y * 0.766f);
			const float Nm = 0.35f * Perlin(P, 5200.f, -3.7f, 8.2f) + 0.25f * Perlin(Q, 1700.f, 6.1f, -1.4f) + 0.15f * Perlin(P, 450.f, 2.9f, 5.3f);
			const float Mine = (Z - SilverTop * 0.667f) / (SilverTop * 0.171f) + Nm + 0.35f * Hollow - 0.8f * Smooth(0.9f, 0.72f, Up);
			return FMath::Lerp(Base, Mine, W);
		}
	}
	return Base;
}

float JeebOpen::Snow(float X, float Y, float Z, float Up) { return FMath::Clamp(SnowRaw(X, Y, Z, Up) * 1.3f, 0.f, 1.f); }

float JeebOpen::SnowOnGround(float X, float Y)
{
	if (X < 30000.f) return 0.f;   // (no snow anywhere south of this: SnowRaw's own cut-off)
	const float Z = JeebTerrain::HeightAt(X, Y);
	if (Z < SnowFrom - 2500.f) return 0.f;
	constexpr float S = JeebWorld::WorldStep;
	const float Gx = (JeebTerrain::HeightAt(X + S, Y) - JeebTerrain::HeightAt(X - S, Y)) / (2.f * S), Gy = (JeebTerrain::HeightAt(X, Y + S) - JeebTerrain::HeightAt(X, Y - S)) / (2.f * S);
	return Snow(X, Y, Z, 1.f / FMath::Sqrt(1.f + Gx * Gx + Gy * Gy));
}

float JeebOpen::SnowSink(const FVector& Feet)
{
	if (Feet.X < 30000.f) return 0.f;
	const float Ground = JeebTerrain::DrawnHeight(Feet.X, Feet.Y);   // (the 8 m triangles as drawn and walked on)
	// only on the open ground itself (not on a rock, a roof, a bridge, or in the air)
	const float Above = Feet.Z - Ground;
	if (Above > 25.f || Above < -25.f) return 0.f;
	if (JeebTerrain::JeebSilverOnBuilding(Feet.X, Feet.Y)) return 0.f;   // (2026-12-06: none on Silver Point's cobbles and floors: no snow lies there, but every boot sank 12 cm into the stones)
	return SinkDepth * SnowOnGround(Feet.X, Feet.Y) * FMath::Clamp(1.f - Above / 25.f, 0.f, 1.f);
}

// (2026-11-26, owner's snowstorm request) one weather per game day, midnight to midnight on the server's clock (the sun's loop is
// 2 x 600 s, noon at clock 0, so midnight falls at 600 s + 1200 s x k). The day number seeds it, so every machine agrees. The changeover
// is eased over BlendSeconds centred on midnight (the night hides most of it).
float JeebOpen::Snowing(double ServerSeconds)
{
	auto On = [](int64 D) -> float
	{
		uint32 H = uint32(int32(D)) * 2654435761u + 0x9e3779b9u; H ^= H >> 15; H *= 2246822519u; H ^= H >> 13; H *= 3266489917u; H ^= H >> 16;
		return (double(H % 100000u) / 100000.0) < double(FMath::Clamp(JeebTune::V().StormChance, 0.f, 1.f)) ? 1.f : 0.f;
	};
	constexpr double Day = 1200.0, Midnight = 600.0;
	const double T = FMath::Max(ServerSeconds, 0.0) + Midnight;   // (day 0 runs from -600 s to 600 s: noon is its middle)
	const int64 D = int64(T / Day);
	const double In = T - double(D) * Day;
	const double Half = 0.5 * FMath::Max(1.f, JeebTune::V().BlendSeconds);
	if (In < Half && D > 0) return FMath::Lerp(On(D - 1), On(D), Smooth(0.f, 1.f, float((In + Half) / (2.0 * Half))));
	if (In > Day - Half) return FMath::Lerp(On(D), On(D + 1), Smooth(0.f, 1.f, float((In - (Day - Half)) / (2.0 * Half))));
	return On(D);
}

// 0 below the storm's height, 1 above it (world height of the camera, cm)
float JeebOpen::StormAlt(float Z)
{
	const float A = JeebTune::V().AltFromM * 100.f, B = FMath::Max(A + 100.f, JeebTune::V().AltToM * 100.f);
	return Smooth(A, B, Z);
}

const TArray<JeebOpen::FSite>& JeebOpen::Sites()
{
	static const TArray<FSite> All = []()
	{
		TArray<FSite> A;
		for (const JeebWorld::FTown& T : JeebWorld::Towns())
		{
			if (T.Fade <= 0.f) continue;   // (the old village site, Oak Hill and Steele Creek are built)
			FSite S; S.Name = T.Name; S.Pos = SiteMid(T.Pos); S.Radius = T.Flat + 1500.f;
			// the house: 16 m from the middle, on the side furthest from every road, its door toward the middle
			float Best = -1.0e9f; S.House = S.Pos + FVector2D(1600.f, 0.f);
			for (int32 a = 0; a < 12; ++a)
			{
				const FVector2D Q = S.Pos + FVector2D(1600.f, 0.f).GetRotated(a * 30.f);
				if (JeebWorld::WaterEdge(Q.X, Q.Y) < 2500.f) continue;   // (never on a river bank)
				const float C = JeebTerrain::PathClearance(Q.X, Q.Y);
				if (C > Best + 1.f) { Best = C; S.House = Q; }
			}
			const FVector2D ToMid = S.Pos - S.House;
			S.HouseYaw = FMath::RadiansToDegrees(FMath::Atan2(ToMid.Y, ToMid.X));
			A.Add(S);
		}
		return A;
	}();
	return All;
}

// (2026-11-28) the houses along the mountain road: where they stand, which way their doors face, and whether P is on a pad
void JeebOpen::SilverRoadHouses(TArray<FSilverHouse>& Out)
{
	Out.Reset();
	if (SM::Entry().Road < 0) return;
	for (const SM::FPad& Pd : SM::Road().Pads) { FSilverHouse H; H.Pos = Pd.C; H.FaceYaw = Pd.FaceYaw; H.bWizard = Pd.bWiz; H.Radius = Pd.R; Out.Add(H); }
}
bool JeebOpen::SilverOnPad(float X, float Y, float Margin)
{
	if (SM::Entry().Road < 0 || SM::tBuilding) return false;
	const FVector2D P(X, Y);
	if (FVector2D::DistSquared(P, SM::Mid()) > FMath::Square(SilverReach)) return false;
	for (const SM::FPad& Pd : SM::Road().Pads) if (FVector2D::DistSquared(P, Pd.C) < FMath::Square(Pd.R + FMath::Max(Margin, 0.f) + 10.f) && Pd.SD(P) < Margin) return true;
	return false;
}

// (2026-12-07, agent knockdown, towns polish: road house 7 stood 1.5 m from the brow of a 50-degree grass bank and read as an accident) a low
// dry-stone wall along every pad's edge where the ground beyond falls away more than 1.5 m: TownDecor's SM_WallStone (2.27 m long, 75 cm deep,
// 1.2 m high) laid end to end on the brow, its middle 60 cm out from the level ground, its top 60 cm over the pad, reaching 15 cm under the
// lowest ground at its foot. Never along the road (its edge stays open), and a single gap between two pieces is closed. The same on every
// machine (the pieces are solid). -NoPadWalls leaves them out; log JEEBMOUNT padwall.
void JeebOpen::SilverPadWalls(TArray<FTransform>& Out)
{
	Out.Reset();
	if (SM::Entry().Road < 0 || SM::tBuilding) return;
	if (FParse::Param(FCommandLine::Get(), TEXT("NoPadWalls"))) return;
	const SM::FMountRoad& M = SM::Road();
	auto RoadDist = [&](const FVector2D& P)
	{
		float Best = 1.0e18f;
		for (int32 i = 0; i + 1 < M.Q.Num(); ++i) { const FVector2D A = M.Q[i], AB = M.Q[i + 1] - A; const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f); Best = FMath::Min(Best, float(FVector2D::DistSquared(P, A + AB * T))); }
		return FMath::Sqrt(Best);
	};
	constexpr float Piece = 227.f, Depth = 75.f, Height = 120.f, OutCm = 60.f, Over = 60.f;
	for (int32 p = 0; p < M.Pads.Num(); ++p)
	{
		const SM::FPad& Pd = M.Pads[p];
		// the line OutCm outside the pad's edge, on rays from its middle 2 degrees apart (the pad's rounded box is convex)
		TArray<FVector2D> Ring;
		for (int32 a = 0; a < 180; ++a)
		{
			const FVector2D Dir(FMath::Cos(a * PI / 90.f), FMath::Sin(a * PI / 90.f));
			float Lo = 0.f, Hi = Pd.R + 3000.f;
			for (int32 k = 0; k < 26; ++k) { const float Md = 0.5f * (Lo + Hi); if (Pd.SD(Pd.C + Dir * Md) < OutCm) Lo = Md; else Hi = Md; }
			Ring.Add(Pd.C + Dir * Lo);
		}
		TArray<float> Acc; Acc.Add(0.f);
		for (int32 i = 0; i < Ring.Num(); ++i) Acc.Add(Acc.Last() + float(FVector2D::Distance(Ring[i], Ring[(i + 1) % Ring.Num()])));
		const float L = Acc.Last();
		const int32 N = FMath::Max(1, FMath::RoundToInt(L / Piece));
		auto At = [&](float S) { S = FMath::Fmod(S, L); int32 i = 0; while (i + 1 < Acc.Num() - 1 && Acc[i + 1] < S) ++i; const float T = (S - Acc[i]) / FMath::Max(Acc[i + 1] - Acc[i], 1.f); return FMath::Lerp(Ring[i], Ring[(i + 1) % Ring.Num()], T); };
		struct FBit { FVector2D A, B, Mid, Nrm; float Drop = 0.f; bool bKeep = false; };
		TArray<FBit> Bits;
		for (int32 i = 0; i < N; ++i)
		{
			FBit B; B.A = At(L * i / N); B.B = At(L * (i + 1) / N); B.Mid = (B.A + B.B) * 0.5f;
			const FVector2D T = (B.B - B.A).GetSafeNormal();
			B.Nrm = FVector2D(T.Y, -T.X); if (FVector2D::DotProduct(B.Nrm, B.Mid - Pd.C) < 0.f) B.Nrm = -B.Nrm;
			const FVector2D Far = B.Mid + B.Nrm * 250.f;
			B.Drop = Pd.Z - JeebTerrain::DrawnHeight(Far.X, Far.Y);
			B.bKeep = B.Drop > 150.f && RoadDist(B.Mid) > SM::Bench + 200.f;
			Bits.Add(B);
		}
		for (int32 i = 0; i < N; ++i) if (!Bits[i].bKeep && Bits[(i + N - 1) % N].bKeep && Bits[(i + 1) % N].bKeep && RoadDist(Bits[i].Mid) > SM::Bench + 200.f) Bits[i].bKeep = true;
		int32 Kept = 0; float MaxDrop = 0.f;
		for (const FBit& B : Bits)
		{
			if (!B.bKeep) continue;
			const FVector2D T = (B.B - B.A).GetSafeNormal();
			const float Len = float(FVector2D::Distance(B.A, B.B));
			float GLo = Pd.Z;   // (the lowest ground under its footprint)
			for (float u = -0.5f; u <= 0.51f; u += 0.25f) for (float v = -0.5f; v <= 0.51f; v += 0.5f)
			{
				const FVector2D Q = B.Mid + T * (u * Len) + B.Nrm * (v * Depth);
				GLo = FMath::Min(GLo, JeebTerrain::DrawnHeight(Q.X, Q.Y));
			}
			const float Top = Pd.Z + Over, Foot = GLo - 15.f;
			Out.Add(FTransform(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(T.Y, T.X)), 0.f), FVector(B.Mid.X, B.Mid.Y, Foot), FVector((Len + 6.f) / Piece, 1.f, (Top - Foot) / Height)));
			++Kept; MaxDrop = FMath::Max(MaxDrop, B.Drop);
		}
		if (Kept) UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT padwall house %d: %d pieces of %d round the pad (ground falls up to %.1f m beyond)"), p + 1, Kept, N, MaxDrop / 100.f);
	}
}

// ---- (round 4, 2026-11-29, owner: "ladders ... so players can climb between platforms on the steep face") ladders up the mountain's
// cliff: one on each of its six walls (the top down to the first ledge, ledge to ledge, the last ledge down to the scree), each about
// 30 m, set alternately left and right of the cliff's middle so the way up walks along every ledge. Found from the finished ground the
// same way on the server and every client: walls and ledges along bearings a quarter degree apart (HeightAt), then the wall's foot
// and lip on the drawn 2 m ground at the spot (DrawnHeight), kept only where the wall runs square for a metre across. They are climbed
// by the knight's own ladder code (KnightCharacterMovement.cpp, JeebTerrain::FLadder with a lean); AOpenWorld draws them. Log JEEBMOUNT ladder.
namespace { TArray<JeebTerrain::FLadder> GSilverLadders; }
const TArray<JeebTerrain::FLadder>& JeebOpen::SilverLadders() { return GSilverLadders; }

float JeebOpen::SilverLadderClear(float X, float Y)
{
	float Best = 1.0e9f;
	const FVector2D P(X, Y);
	for (const JeebTerrain::FLadder& L : GSilverLadders) Best = FMath::Min(Best, SegDist(P, L.Pos + L.Out * 200.f, L.Pos - L.Out * (L.Lean + 200.f)));
	return Best;
}

void JeebOpen::SilverLadderPrepare()
{
	GSilverLadders.Reset();
	if (SM::Entry().Road < 0 || SM::Map().N < 2 || FParse::Param(FCommandLine::Get(), TEXT("NoMountLadders"))) return;
	const double T0 = FPlatformTime::Seconds();
	const FVector2D C = SM::Mid();
	const float PhiC = SM::Entry().PhiE + PI;
	constexpr float St = 50.f;
	struct FWall { float Ra = 0.f, Rb = 0.f, Top = 0.f, Bot = 0.f, Before = 0.f, After = 0.f; };
	// the walls along one bearing, from inside the lip outward: a fall of 12 m or more within 4 m; Before and After are how far the ground
	// stays walkable (under 40 degrees, no other wall) in from its lip and out from its foot
	auto Walls = [&](const FVector2D& D, TArray<FWall>& Out)
	{
		Out.Reset();
		TArray<float, TInlineAllocator<320>> Z;
		const float R0 = SM::Lip - 2500.f;
		for (float R = R0; R < SM::Lip + 11000.f; R += St) Z.Add(JeebTerrain::HeightAt(C.X + D.X * R, C.Y + D.Y * R));
		for (int32 i = 0; i + 8 < Z.Num(); ++i)
		{
			if (Z[i] - Z[i + 8] < 1200.f) continue;
			int32 a = i, b = i + 8;
			while (a < b && Z[a] - Z[a + 1] < 42.f) ++a;
			while (b + 1 < Z.Num() && Z[b] - Z[b + 1] > 42.f) ++b;
			FWall W; W.Ra = R0 + St * a; W.Rb = R0 + St * b; W.Top = Z[a]; W.Bot = Z[b];
			for (int32 k = a; k > 0 && FMath::Abs(Z[k] - Z[k - 1]) < 42.f; --k) W.Before += St;
			for (int32 k = b; k + 1 < Z.Num() && FMath::Abs(Z[k] - Z[k + 1]) < 42.f; ++k) W.After += St;
			Out.Add(W);
			i = b;
		}
	};
	// on the drawn ground, along D through the middle: where the wall starts to fall (its lip) and where it stops (its foot)
	auto Drawn = [&](const FVector2D& D, const FVector2D& Side, float Off, const FWall& W, float& Rlip, float& Rfoot, float& Zt, float& Zb) -> bool
	{
		auto Zd = [&](float R) { const FVector2D Q = C + D * R + Side * Off; return JeebTerrain::DrawnHeight(Q.X, Q.Y); };
		float R = W.Ra - 350.f;
		const float End = W.Rb + 500.f;
		for (; R < End; R += 10.f) if (Zd(R) - Zd(R + 40.f) > 60.f) break;
		if (R >= End) return false;
		Rlip = R; Zt = Zd(R);
		for (R += 40.f; R < End; R += 10.f) if (Zd(R) - Zd(R + 40.f) < 45.f) break;   // (under 48 degrees: the scree at the cliff's foot counts as its foot)
		if (R >= End) return false;
		Rfoot = R; Zb = Zd(R + 30.f);
		return Zt - Zb > 1000.f;
	};
	static const float Targets[6] = { -8.f, 6.f, -5.f, 9.f, -7.f, 5.f };   // degrees from the cliff's middle, wall by wall from the top
	TArray<FWall> Ws;
	for (int32 w = 0; w < 6; ++w)
	{
		struct FCand { float Off, Score; };
		TArray<FCand> Cands;
		for (float Off = -24.f; Off <= 24.f; Off += 0.25f)
		{
			const float Phi = PhiC + FMath::DegreesToRadians(Off);
			Walls(FVector2D(FMath::Cos(Phi), FMath::Sin(Phi)), Ws);
			if (Ws.Num() != 6) continue;
			const FWall& W = Ws[w];
			if (W.Before < 300.f || W.After < 520.f || W.Top - W.Bot > 6000.f) continue;   // (the ledge below: the ladder's foot 3 m out and room to walk up to it)
			Cands.Add({ Off, FMath::Abs(Off - Targets[w]) + (W.After < 500.f ? 3.f : 0.f) + (W.Before < 450.f ? 2.f : 0.f) });
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });
		bool bPut = false;
		// (round 5: a second pass with a looser fit, for a wall with no really square stretch: a ladder a little askew beats a ledge with no way on)
		// (2026-12-11, agent silverroad: ladder 3 left the feet 70 cm under its top, its ledge falling away behind the lip: the first two
		// passes now also want the ground where he steps off within 40 cm of the lip; the third takes any. -OldLadderFit: as before)
		static const bool bOldFit = FParse::Param(FCommandLine::Get(), TEXT("OldLadderFit"));
		for (int32 Fit = 0; Fit < (bOldFit ? 2 : 3) && !bPut; ++Fit)
		for (const FCand& Cd : Cands)
		{
			const float Phi = PhiC + FMath::DegreesToRadians(Cd.Off);
			const FVector2D D(FMath::Cos(Phi), FMath::Sin(Phi)), Side(-D.Y, D.X);
			Walls(D, Ws);
			if (Ws.Num() != 6) continue;
			float Rl[3], Rf[3], Zt[3], Zb[3]; bool bOk = true;
			for (int32 s = 0; s < 3 && bOk; ++s) bOk = Drawn(D, Side, (s - 1) * 50.f, Ws[w], Rl[s], Rf[s], Zt[s], Zb[s]);
			if (!bOk) continue;
			if (FMath::Abs(Rl[0] - Rl[2]) > (Fit ? 150.f : 50.f) || FMath::Abs(Rf[0] - Rf[2]) > (Fit ? 150.f : 50.f) || Rf[1] - Rl[1] > (Fit ? 260.f : 120.f)) continue;   // (square on within 17 degrees, and a sheer drop: the step's own line)
			// (the wall as drawn: its lip on the step's line, which Rf marks within 10 cm, and its foot leaning out from it by 0.4 to 2.3 m
			// along a grid axis, as AWorldTerrain::BuildFine moves the points at a drop's foot, so up to about 2.9 m square to the wall.
			// The ladder leans too: 15 cm clear of the lip and 3 m out at its foot, about 5 degrees, in front of the stone all the way down.
			// The first two tries stood it nearly upright 55 cm out, and half the ladders were buried in the wall's lean)
			JeebTerrain::FLadder L;
			L.Pos = C + D * (Rf[1] + 300.f); L.Out = D;
			L.Lean = 285.f;
			L.Bottom = JeebTerrain::DrawnHeight(L.Pos.X, L.Pos.Y);
			const FVector2D Land = C + D * (Rf[1] + 15.f - 215.f);   // (where he steps off: 2 m in from the lip)
			L.Top = FMath::Max(Zt[1], JeebTerrain::DrawnHeight(Land.X, Land.Y));
			if (!bOldFit && Fit < 2 && Zt[1] - JeebTerrain::DrawnHeight(Land.X, Land.Y) > 40.f) continue;
			L.bAbsolute = true;
			bool bMouth = false;   // (never at a mouth of the Deeps, nor anywhere in its frame's box: the ground's triangles are cut away there)
			for (const JeebDeep::FMouth& Mo : JeebDeep::Mouths())
				if (FVector2D::Distance(FVector2D(Mo.At.X, Mo.At.Y), L.Pos) < 1800.f || Mo.Box.ExpandBy(600.f).IsInsideXY(FVector(L.Pos.X, L.Pos.Y, 0.f))) bMouth = true;
			if (bMouth) continue;
			GSilverLadders.Add(L);
			UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT ladder %d: foot %.0f %.0f at %.1f m, top %.1f m (%.1f m climb, leaning in %.0f cm), %.2f deg from the cliff's middle, ledge below %.1f m deep, above %.1f m"),
				w + 1, L.Pos.X, L.Pos.Y, L.Bottom / 100.f, L.Top / 100.f, (L.Top - L.Bottom) / 100.f, L.Lean, Cd.Off, Ws[w].After / 100.f, Ws[w].Before / 100.f);
			bPut = true;
			break;
		}
		if (!bPut) UE_LOG(LogTemp, Warning, TEXT("JEEBMOUNT ladder %d: no square stretch of wall %d found (%d spots tried)"), w + 1, w + 1, Cands.Num());
	}
	uint32 Hash = 0;
	for (const JeebTerrain::FLadder& L : GSilverLadders) { Hash = FCrc::MemCrc32(&L.Pos, sizeof(FVector2D), Hash); Hash = FCrc::MemCrc32(&L.Top, sizeof(float), Hash); Hash = FCrc::MemCrc32(&L.Bottom, sizeof(float), Hash); Hash = FCrc::MemCrc32(&L.Lean, sizeof(float), Hash); }
	UE_LOG(LogTemp, Log, TEXT("JEEBMOUNT ladders: %d on the cliff; hash=%08x; %.0f ms"), GSilverLadders.Num(), Hash, (FPlatformTime::Seconds() - T0) * 1000.0);
}

// ---- (2026-11-29, owner, with pictures of alpine peaks: "redesign the mountains in the north to look more like these too, but obviously
// not as large or high as the silver point mountain") The northern range keeps its size, summits and saddles (the grid, its roads and every
// older hash are untouched); what it gains is laid over the finished ground, like Silver Point's mountain: sharp ridgelines running down
// its slopes about 120 m apart with gullies between (up to 23 m up on a crest and 23 m down in a gully), a finer set forking off them,
// all wandering, none in a row. The grid's slope cut and rounding had left the range as smooth swells. The relief is only on the range
// itself (ground over about 22 m, whole from 52 m) and fades to nothing near every road, river, town site, mountain cave, the coast
// and Silver Point's mountain (GNorth, a 8 m grid worked out once by NorthPrepare, after the caves are placed on the old ground).
namespace
{
	struct FNorthKeep { bool bReady = false; float X0 = 50000.f, Y0 = 0.f; int32 NX = 0, NY = 0; TArray<float> V; };
	FNorthKeep GNorth;
	constexpr float NorthCell = 800.f;
}

void JeebOpen::NorthPrepare()
{
	GNorth = FNorthKeep();
	if (FParse::Param(FCommandLine::Get(), TEXT("NoNorthRidges"))) { UE_LOG(LogTemp, Log, TEXT("JEEBNORTH ridges off (-NoNorthRidges)")); return; }
	const double T0 = FPlatformTime::Seconds();
	FNorthKeep K;
	K.Y0 = JeebWorld::MinY;
	K.NX = FMath::CeilToInt((JeebWorld::MaxX - K.X0) / NorthCell) + 1;
	K.NY = FMath::CeilToInt((JeebWorld::MaxY - JeebWorld::MinY) / NorthCell) + 1;
	K.V.SetNumZeroed(K.NX * K.NY);
	const FGrid& G = Grid();
	const FVector2D Sm = SM::Mid(); (void)Sm;
	int32 On = 0, Cut[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (int32 i = 0; i < K.NX; ++i)
		for (int32 j = 0; j < K.NY; ++j)
		{
			const FVector2D P(K.X0 + i * NorthCell, K.Y0 + j * NorthCell);
			float F[8];
			F[0] = Smooth(50000.f, 60000.f, float(P.X));
			F[1] = Smooth(1500.f, 5000.f, float(FMath::Min3(P.Y - JeebWorld::MinY, JeebWorld::MaxY - P.Y, JeebWorld::MaxX - P.X)));   // (the map's edge walls stay)
			F[2] = Smooth(2500.f, 7000.f, JeebWorld::WaterEdge(P.X, P.Y));
			F[3] = Smooth(8000.f, 15000.f, JeebWorld::CoastY(P.X) - float(P.Y));
			{ float Ws = 0.f; for (const FVector2D& O : { FVector2D(0.f, 0.f), FVector2D(3500.f, 0.f), FVector2D(-3500.f, 0.f), FVector2D(0.f, 3500.f), FVector2D(0.f, -3500.f) }) Ws = FMath::Max(Ws, SilverMountW(float(P.X + O.X), float(P.Y + O.Y))); F[4] = 1.f - Smooth(0.f, 0.03f, Ws); }   // (off Silver Point's mountain itself, 35 m clear)
			F[5] = 1.f; for (const FSite& S : Sites()) F[5] *= Smooth(S.Radius + 3000.f, S.Radius + 8000.f, float(FVector2D::Distance(P, S.Pos)));
			F[6] = 1.f; for (const JeebCaves::FCave& C : JeebCaves::All()) F[6] *= Smooth(3500.f, 7500.f, SegDist(P, C.Mouth - C.D * 1500.f, C.Mouth + C.D * 5500.f));
			float Rd = 1.0e9f;
			for (const auto& R : G.Roads) for (int32 k = 0; k < R.Line.Num(); k += 4) Rd = FMath::Min(Rd, float(FVector2D::DistSquared(P, R.Line[k])));
			F[7] = Smooth(3000.f, 7000.f, FMath::Sqrt(Rd));
			float W = 1.f;
			for (int32 f = 0; f < 8; ++f) { W *= F[f]; if (F[0] > 0.5f && F[f] < 0.5f) ++Cut[f]; }
			K.V[i * K.NY + j] = W;
			if (W > 0.5f) ++On;
		}
	K.bReady = true;
	GNorth = MoveTemp(K);
	UE_LOG(LogTemp, Log, TEXT("JEEBNORTH ridges: keep grid %dx%d at 8 m, %d cells whole, cut by edge %d water %d coast %d Silver %d sites %d caves %d roads %d (clear of roads, water, sites, %d caves, the coast and Silver Point); hash=%08x; %.0f ms"),
		GNorth.NX, GNorth.NY, On, Cut[1], Cut[2], Cut[3], Cut[4], Cut[5], Cut[6], Cut[7], JeebCaves::All().Num(), FCrc::MemCrc32(GNorth.V.GetData(), GNorth.V.Num() * sizeof(float)), (FPlatformTime::Seconds() - T0) * 1000.0);
}

float JeebOpen::NorthAlps(float X, float Y, float H)
{
	if (!GNorth.bReady || X <= GNorth.X0 || H < 1900.f) return H;
	const float Gx = (X - GNorth.X0) / NorthCell, Gy = (Y - GNorth.Y0) / NorthCell;
	const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
	if (I < 0 || J < 0 || I >= GNorth.NX - 1 || J >= GNorth.NY - 1) return H;
	const float Fx = Gx - I, Fy = Gy - J;
	const float* D = GNorth.V.GetData(); const int32 N = GNorth.NY;
	float W = FMath::Lerp(FMath::Lerp(D[I * N + J], D[(I + 1) * N + J], Fx), FMath::Lerp(D[I * N + J + 1], D[(I + 1) * N + J + 1], Fx), Fy);
	if (W <= 0.f) return H;
	W *= Smooth(1900.f, 4300.f, H);
	// ridgelines that run down the range (north-south: the noise is stretched 3.5 times along X), their line bent by a slow wander so
	// no two run parallel; the crest is a point (1 - |n|, sharpened), the gully a round trough; a finer set at an unrelated size rides
	// on the big ridges' flanks
	const FVector2D P(X, Y);
	const float Wy = Y + 3200.f * Perlin(P, 21000.f, 4.7f, -2.9f) + 900.f * Perlin(P, 6100.f, -1.3f, 8.2f);
	const float Wx = X + 2600.f * Perlin(P, 17000.f, -7.7f, 5.1f);
	const float N1 = FMath::PerlinNoise2D(FVector2D(Wx / 42000.f + 3.3f, Wy / 12000.f - 6.1f));
	const float N2 = FMath::PerlinNoise2D(FVector2D(Wx / 15500.f - 8.4f, Wy / 4700.f + 2.2f));
	// (2026-12-05, jagged edges: the crests are rounded, a soft |n| (sqrt(n^2 + 0.06^2)) instead of a knife edge)
	auto SoftAbs = [](float N) { return FMath::Sqrt(N * N + 0.0036f) - 0.06f; };
	const float C1 = FMath::Pow(1.f - FMath::Min(SoftAbs(N1) * 1.6f, 1.f), 1.4f), C2 = FMath::Pow(1.f - FMath::Min(SoftAbs(N2) * 1.6f, 1.f), 1.3f);
	return H + W * (4600.f * (C1 - 0.5f) + 1700.f * (C2 - 0.45f) * (0.35f + 0.65f * C1));
}
