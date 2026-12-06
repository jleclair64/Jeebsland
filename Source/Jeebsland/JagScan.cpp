// -JagScan (2026-12-05, owner: "check the geometry of the map for jagged parts ... without taking a bunch of pictures"): reads the
// ground's heights at the vertices of the meshes as drawn and flags creases: places where the slope turns sharply (a ridge or a fold
// the flat triangles draw as a hard line). The world's 8 m mesh is judged across one vertex (8 m each side); the 2 m meshes (the
// original square, the fine patches: Silver Point's mountain, Steele Creek, the lake, the sea cliffs, the cave mouths) across 4 m each
// side, so a turn packed into a few metres counts the same wherever it is. Steep faces (a side of 50 degrees or more: cliffs and climb
// faces, kept sharp on purpose) are counted apart. Writes Saved/JagScan/<tag>_summary.txt (counts by area and cause, the worst 40 m
// cells), <tag>_spots.csv (every flagged vertex) and <tag>_world.png / <tag>_silver.png (top down, north up: grey height, yellow
// 20-30, orange 30-45, red 45+ degree creases, blue steep faces). Run on a dedicated server, then it quits:
//   UnrealEditor.exe Jeebsland.uproject /Game/Field -server -nullrhi -JagScan [-JagTag=after]
#include "JagScan.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OpenWorld.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"

namespace
{
	constexpr float Thresh = 20.f, SteepSide = 50.f;
	enum EKind : uint8 { KOther, KRoad, KWater, KSilver, KHigh, KNum };
	const TCHAR* KindName[KNum] = { TEXT("open land"), TEXT("by a road (25 m)"), TEXT("by water (15 m)"), TEXT("Silver Point's mountain"), TEXT("high range (over 19 m up, north)") };

	struct FSpot { float X, Y, Z, Ang, Slope; bool bSteep; uint8 Kind; const TCHAR* Area; };
	TArray<FSpot> GSpots;
	TSet<int64> GRoadCells;   // 8 m cells within 25 m of a road's middle

	int64 CellKey(float X, float Y, float S) { return (int64(FMath::FloorToInt(X / S)) << 32) ^ int64(uint32(FMath::FloorToInt(Y / S))); }
	void MarkRoads()
	{
		auto Mark = [](const TArray<FVector2D>& L)
		{
			for (int32 i = 0; i < L.Num(); i += 6)   // (every 3.6 m)
				for (int32 a = -3; a <= 3; ++a) for (int32 b = -3; b <= 3; ++b) GRoadCells.Add(CellKey(L[i].X + a * 800.f, L[i].Y + b * 800.f, 800.f));
		};
		for (const TArray<FVector2D>& L : JeebOpen::RoadLines()) Mark(L);
		Mark(JeebOpen::SilverRoadLine());
	}
	uint8 KindAt(float X, float Y, float Z)
	{
		if (JeebWorld::WaterEdge(X, Y) < 1500.f) return KWater;
		if (GRoadCells.Contains(CellKey(X, Y, 800.f))) return KRoad;
		if (JeebOpen::SilverMountW(X, Y) > 0.02f) return KSilver;
		if (Z > 1900.f && X > 15000.f) return KHigh;
		return KOther;
	}

	float SlopeDeg(float A, float B, float D) { return FMath::RadiansToDegrees(FMath::Atan((B - A) / D)); }

	// one mesh: NX x NY vertices S apart from X0, Y0; the crease judged K vertices each side
	void Scan(const TCHAR* Area, float X0, float Y0, int32 NX, int32 NY, float S, int32 K, TFunctionRef<bool(float, float)> Skip, const FString& Picture)
	{
		TArray<float> H; H.SetNumUninitialized(NX * NY);
		for (int32 i = 0; i < NX; ++i) for (int32 j = 0; j < NY; ++j) H[i * NY + j] = JeebTerrain::HeightAt(X0 + i * S, Y0 + j * S);
		auto At = [&](int32 i, int32 j) { return H[i * NY + j]; };
		TArray<float> Worst; Worst.SetNumZeroed(NX * NY);
		TArray<uint8> Steep; Steep.SetNumZeroed(NX * NY);
		const float D = S * K, Dd = D * UE_SQRT_2;
		for (int32 i = K; i + K < NX; ++i)
			for (int32 j = K; j + K < NY; ++j)
			{
				const float X = X0 + i * S, Y = Y0 + j * S;
				if (Skip(X, Y)) continue;
				const float Z = At(i, j);
				float Best = 0.f, BestSlope = 0.f;
				auto Try = [&](float A, float C, float Len)
				{
					const float S1 = SlopeDeg(A, Z, Len), S2 = SlopeDeg(Z, C, Len), Cr = S1 - S2;
					if (FMath::Abs(Cr) > FMath::Abs(Best)) { Best = Cr; BestSlope = FMath::Max(FMath::Abs(S1), FMath::Abs(S2)); }
				};
				Try(At(i - K, j), At(i + K, j), D);
				Try(At(i, j - K), At(i, j + K), D);
				Try(At(i - K, j + K), At(i + K, j - K), Dd);
				Try(At(i - K, j - K), At(i + K, j + K), Dd);
				Worst[i * NY + j] = Best;
				if (FMath::Abs(Best) < Thresh) continue;
				const bool bSteep = BestSlope >= SteepSide;
				Steep[i * NY + j] = bSteep;
				GSpots.Add({ X, Y, Z, Best, BestSlope, bSteep, KindAt(X, Y, Z), Area });
			}
		if (Picture.IsEmpty()) return;
		float Lo = 1.0e9f, Hi = -1.0e9f; for (float V : H) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
		const int32 W = NY, Ht = NX;
		TArray<FColor> Px; Px.SetNumUninitialized(W * Ht);
		for (int32 i = 0; i < NX; ++i)
			for (int32 j = 0; j < NY; ++j)
			{
				const int32 k = i * NY + j;
				const uint8 G = uint8(40.f + 150.f * (H[k] - Lo) / FMath::Max(Hi - Lo, 1.f));
				FColor C(G, G, G);
				if (H[k] < JeebWorld::RiverLevel + 30.f) C = FColor(30, 50, 90);
				if (Skip(X0 + i * S, Y0 + j * S)) C = FColor(G / 2, G / 2, G / 2 + 20);
				const float A = FMath::Abs(Worst[k]);
				if (A >= Thresh) C = Steep[k] ? FColor(60, 120, 255) : (A >= 45.f ? FColor(255, 0, 0) : A >= 30.f ? FColor(255, 128, 0) : FColor(255, 230, 0));
				Px[(Ht - 1 - i) * W + j] = C;   // (X is north: up the picture; Y to the right)
			}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(W, Ht, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
		FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("JagScan") / Picture));
	}
}

void JeebJagScan::Run()
{
	FString Tag = TEXT("scan");
	FParse::Value(FCommandLine::Get(), TEXT("JagTag="), Tag);
	const double T0 = FPlatformTime::Seconds();
	using namespace JeebTerrain;
	GSpots.Reset(); GRoadCells.Reset();
	MarkRoads();
	auto InOak = [](float X, float Y) { return JeebOakHill::Enabled() && JeebOakHill::InBox(X, Y); };
	// the world's 8 m mesh (outside the square, Oak Hill's own ground and the 2 m patches)
	const float S = JeebWorld::WorldStep;
	Scan(TEXT("world 8 m"), JeebWorld::MinX, JeebWorld::MinY, FMath::RoundToInt((JeebWorld::MaxX - JeebWorld::MinX) / S) + 1, FMath::RoundToInt((JeebWorld::MaxY - JeebWorld::MinY) / S) + 1, S, 1,
		[&](float X, float Y) { return FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < GroundHalf + 800.f || InOak(X, Y) || FinePatchAt(X, Y) != nullptr; }, Tag + TEXT("_world.png"));
	// the original square's 2 m mesh
	Scan(TEXT("square 2 m"), -GroundHalf, -GroundHalf, int32(2.f * GroundHalf / GroundStep) + 1, int32(2.f * GroundHalf / GroundStep) + 1, GroundStep, 2, InOak, FString());
	// the 2 m patches (the walled patch round Silver Point is pictured)
	const FVector2D SM = JeebOpen::SilverMid();
	for (const FFinePatch& P : FinePatches())
	{
		const bool bSilver = SM.X > P.X0 && SM.X < P.X1 && SM.Y > P.Y0 && SM.Y < P.Y1 && P.bWalls;
		const FFinePatch* Me = &P;
		Scan(bSilver ? TEXT("Silver Point 2 m") : TEXT("other 2 m patches"), P.X0, P.Y0, FMath::RoundToInt((P.X1 - P.X0) / FineStep) + 1, FMath::RoundToInt((P.Y1 - P.Y0) / FineStep) + 1, FineStep, 2,
			[&](float X, float Y) { return FinePatchAt(X, Y) != Me || InOak(X, Y); }, bSilver ? Tag + TEXT("_silver.png") : FString());
	}
	// the summary
	TMap<FString, TArray<int32>> ByArea;   // not steep, >=30, >=45, steep
	int32 ByKind[KNum] = {}, ByKind30[KNum] = {};
	for (const FSpot& P : GSpots)
	{
		TArray<int32>& C = ByArea.FindOrAdd(P.Area); if (C.Num() == 0) C.SetNumZeroed(4);
		if (P.bSteep) { ++C[3]; continue; }
		const float A = FMath::Abs(P.Ang);
		++C[0]; if (A >= 30.f) ++C[1]; if (A >= 45.f) ++C[2];
		++ByKind[P.Kind]; if (A >= 30.f) ++ByKind30[P.Kind];
	}
	int32 Tot = 0, Tot30 = 0, Tot45 = 0, TotSteep = 0;
	FString Sum = FString::Printf(TEXT("JagScan '%s': creases of %.0f degrees or more (the slope turning that much across a vertex)\n\n"), *Tag, Thresh);
	for (const TPair<FString, TArray<int32>>& A : ByArea)
	{
		Sum += FString::Printf(TEXT("%-20s flagged %6d   >=30 deg %6d   >=45 deg %5d   | steep faces' lips and feet (kept apart) %d\n"), *A.Key, A.Value[0], A.Value[1], A.Value[2], A.Value[3]);
		Tot += A.Value[0]; Tot30 += A.Value[1]; Tot45 += A.Value[2]; TotSteep += A.Value[3];
	}
	Sum += FString::Printf(TEXT("%-20s flagged %6d   >=30 deg %6d   >=45 deg %5d   | steep %d\n\nby cause (not steep):\n"), TEXT("TOTAL"), Tot, Tot30, Tot45, TotSteep);
	for (int32 k = 0; k < KNum; ++k) Sum += FString::Printf(TEXT("  %-34s %6d   (>=30 deg %d)\n"), KindName[k], ByKind[k], ByKind30[k]);
	struct FCell { float X = 0, Y = 0, Z = 0, Max = 0, Sum = 0; int32 N = 0; uint8 Kind = 0; const TCHAR* Area = nullptr; };
	TMap<int64, FCell> Cells;
	for (const FSpot& P : GSpots)
	{
		if (P.bSteep) continue;
		FCell& C = Cells.FindOrAdd(CellKey(P.X, P.Y, 4000.f));
		C.Sum += FMath::Abs(P.Ang) * (P.Area[0] == 'w' ? 1.f : 0.25f); ++C.N;   // (a 2 m mesh has 16 vertices to the world's one: weighted down)
		if (FMath::Abs(P.Ang) > C.Max) { C.Max = FMath::Abs(P.Ang); C.X = P.X; C.Y = P.Y; C.Z = P.Z; C.Kind = P.Kind; C.Area = P.Area; }
	}
	TArray<FCell> List; Cells.GenerateValueArray(List);
	List.Sort([](const FCell& A, const FCell& B) { return A.Sum > B.Sum; });
	Sum += TEXT("\nworst 40 m cells (weighted sum of crease degrees, vertices, worst crease, at x y z, cause, mesh):\n");
	for (int32 k = 0; k < FMath::Min(50, List.Num()); ++k)
		Sum += FString::Printf(TEXT("%3d  sum %6.0f  n %4d  worst %5.1f  at %8.0f %8.0f %7.0f  %s, %s\n"), k + 1, List[k].Sum, List[k].N, List[k].Max, List[k].X, List[k].Y, List[k].Z, KindName[List[k].Kind], List[k].Area);
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("JagScan");
	FFileHelper::SaveStringToFile(Sum, *(Dir / (Tag + TEXT("_summary.txt"))));
	FString Csv = TEXT("x_cm,y_cm,z_cm,crease_deg,steeper_side_deg,steep,cause,mesh\n");
	for (const FSpot& P : GSpots) Csv += FString::Printf(TEXT("%.0f,%.0f,%.0f,%.1f,%.1f,%d,%d,%s\n"), P.X, P.Y, P.Z, P.Ang, P.Slope, P.bSteep ? 1 : 0, P.Kind, P.Area);
	FFileHelper::SaveStringToFile(Csv, *(Dir / (Tag + TEXT("_spots.csv"))));
	UE_LOG(LogTemp, Display, TEXT("JEEBJAG %s: %d flagged (%d >=30, %d >=45), %d steep, in %.1f s"), *Tag, Tot, Tot30, Tot45, TotSteep, FPlatformTime::Seconds() - T0);
}
