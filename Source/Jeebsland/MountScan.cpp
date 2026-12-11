// -MountScan (2026-12-08, agent terrain; "measure first"): dumps the finished ground's heights so the shape can be judged from numbers
// instead of pictures: Saved/MountScan/<tag>_world.f32 (the whole map, 4 m, float32 cm, X-major: index i * NY + j, X = MinX + 4 m * i),
// <tag>_mount.f32 (Silver Point's mountain, 2 m over 960 m round its middle), <tag>_water.u8 (1 where the 4 m world grid is river, lake
// or sea) and <tag>_meta.json (grid origins, the mountain's middle and way in, towns, roads, caves, the mountain road and its houses).
// Tools/mount_profile.js reads them: silhouettes from the main viewpoints, flat-top width, step banding, pits, plateaus, bumps, spires.
// Run on a hidden dedicated server, then it quits:  bash Tools/mount_scan.sh TAG
#include "JagScan.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OpenWorld.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "SilverPoint.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"

namespace
{
	void SaveFloats(const TArray<float>& A, const FString& Path)
	{
		TArray<uint8> B; B.SetNumUninitialized(A.Num() * sizeof(float));
		FMemory::Memcpy(B.GetData(), A.GetData(), B.Num());
		FFileHelper::SaveArrayToFile(B, *Path);
	}
	void Grid(float X0, float Y0, int32 NX, int32 NY, float S, TArray<float>& Out)
	{
		Out.SetNumUninitialized(NX * NY);
		for (int32 i = 0; i < NX; ++i) for (int32 j = 0; j < NY; ++j) Out[i * NY + j] = JeebTerrain::HeightAt(X0 + i * S, Y0 + j * S);   // (one thread: HeightAt has caches)
	}
	FString Line(const TArray<FVector2D>& L, float Every)
	{
		FString S = TEXT("["); float Acc = Every; FVector2D Prev = L.Num() ? L[0] : FVector2D::ZeroVector;
		for (int32 i = 0; i < L.Num(); ++i)
		{
			Acc += float(FVector2D::Distance(L[i], Prev)); Prev = L[i];
			if (Acc < Every && i + 1 < L.Num()) continue;
			Acc = 0.f;
			S += FString::Printf(TEXT("%s[%.0f,%.0f]"), S.Len() > 1 ? TEXT(",") : TEXT(""), L[i].X, L[i].Y);
		}
		return S + TEXT("]");
	}
}

void JeebMountScan::Run()
{
	FString Tag = TEXT("scan");
	FParse::Value(FCommandLine::Get(), TEXT("MountTag="), Tag);
	const double T0 = FPlatformTime::Seconds();
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("MountScan");
	JeebTerrain::HeightAt(0.f, 0.f);   // (every static built on this thread first)
	JeebOpen::SilverMount(JeebOpen::SilverMid().X, JeebOpen::SilverMid().Y, 0.f);
	// the whole map, 4 m
	constexpr float WS = 400.f;
	const int32 WNX = FMath::RoundToInt((JeebWorld::MaxX - JeebWorld::MinX) / WS) + 1, WNY = FMath::RoundToInt((JeebWorld::MaxY - JeebWorld::MinY) / WS) + 1;
	TArray<float> W; Grid(JeebWorld::MinX, JeebWorld::MinY, WNX, WNY, WS, W);
	SaveFloats(W, Dir / (Tag + TEXT("_world.f32")));
	TArray<uint8> Wet; Wet.SetNumZeroed(WNX * WNY);
	for (int32 i = 0; i < WNX; ++i) for (int32 j = 0; j < WNY; ++j) Wet[i * WNY + j] = JeebWorld::WaterEdge(JeebWorld::MinX + i * WS, JeebWorld::MinY + j * WS) < 0.f ? 1 : 0;
	FFileHelper::SaveArrayToFile(Wet, *(Dir / (Tag + TEXT("_water.u8"))));
	// the mountain, 2 m (the fine ground it is drawn with)
	const FVector2D C = JeebOpen::SilverMid();
	constexpr float MS = 200.f, MHalf = 48000.f;
	const int32 MN = FMath::RoundToInt(2.f * MHalf / MS) + 1;
	TArray<float> M; Grid(C.X - MHalf, C.Y - MHalf, MN, MN, MS, M);
	SaveFloats(M, Dir / (Tag + TEXT("_mount.f32")));
	// what the numbers mean, and the places the views are taken from
	FString J = TEXT("{\n");
	J += FString::Printf(TEXT("\"world\":{\"x0\":%.0f,\"y0\":%.0f,\"step\":%.0f,\"nx\":%d,\"ny\":%d},\n"), JeebWorld::MinX, JeebWorld::MinY, WS, WNX, WNY);
	J += FString::Printf(TEXT("\"mount\":{\"x0\":%.0f,\"y0\":%.0f,\"step\":%.0f,\"nx\":%d,\"ny\":%d},\n"), C.X - MHalf, C.Y - MHalf, MS, MN, MN);
	J += FString::Printf(TEXT("\"mid\":[%.0f,%.0f],\"wayIn\":%.5f,\"top\":%.0f,\"reach\":%.0f,\"riverLevel\":%.0f,\"seaLevel\":%.0f,\n"), C.X, C.Y, JeebOpen::SilverWayIn(), JeebOpen::SilverTop, JeebOpen::SilverReach, JeebWorld::RiverLevel, JeebWorld::SeaLevel);
	J += TEXT("\"towns\":[");
	for (int32 k = 0; k < JeebWorld::Towns().Num(); ++k) { const JeebWorld::FTown& T = JeebWorld::Towns()[k]; J += FString::Printf(TEXT("%s{\"name\":\"%s\",\"x\":%.0f,\"y\":%.0f,\"flat\":%.0f}"), k ? TEXT(",") : TEXT(""), T.Name, T.Pos.X, T.Pos.Y, T.Flat); }
	J += TEXT("],\n\"roads\":[");
	for (int32 k = 0; k < JeebOpen::RoadLines().Num(); ++k) J += (k ? TEXT(",\n") : TEXT("")) + Line(JeebOpen::RoadLines()[k], 800.f);
	J += TEXT("],\n\"silverRoad\":") + Line(JeebOpen::SilverRoadLine(), 200.f);
	TArray<JeebOpen::FSilverHouse> Hs; JeebOpen::SilverRoadHouses(Hs);
	J += TEXT(",\n\"houses\":[");
	for (int32 k = 0; k < Hs.Num(); ++k) J += FString::Printf(TEXT("%s[%.0f,%.0f,%.0f]"), k ? TEXT(",") : TEXT(""), Hs[k].Pos.X, Hs[k].Pos.Y, Hs[k].Radius);
	J += TEXT("],\n\"caves\":[");
	for (int32 k = 0; k < JeebCaves::All().Num(); ++k) { const JeebCaves::FCave& Cv = JeebCaves::All()[k]; J += FString::Printf(TEXT("%s{\"name\":\"%s\",\"x\":%.0f,\"y\":%.0f}"), k ? TEXT(",") : TEXT(""), *Cv.Name, Cv.Mouth.X, Cv.Mouth.Y); }
	// (2026-12-11, agent mountain3) what a sculpt must keep: the village's walls (four corners each), lanes and plaza, the Deeps' mouths, the cliff's ladders
	J += TEXT("],\n\"plots\":[");
	for (int32 k = 0; k < JeebSilver::Plots().Num(); ++k)
	{
		const JeebSilver::FPlot& P = JeebSilver::Plots()[k];
		const FVector2D Ax = JeebSilver::Dir(P.Yaw), Ay = JeebSilver::Dir(P.Yaw + 90.f);
		J += k ? TEXT(",[") : TEXT("[");
		const FVector2D Cs[4] = { P.WallLo, FVector2D(P.WallHi.X, P.WallLo.Y), P.WallHi, FVector2D(P.WallLo.X, P.WallHi.Y) };
		for (int32 c = 0; c < 4; ++c) { const FVector2D Wc = P.Centre + Ax * Cs[c].X + Ay * Cs[c].Y; J += FString::Printf(TEXT("%s%.0f,%.0f"), c ? TEXT(",") : TEXT(""), Wc.X, Wc.Y); }
		J += TEXT("]");
	}
	J += FString::Printf(TEXT("],\n\"plazaR\":%.0f,\n\"lanes\":["), JeebSilver::PlazaR);
	for (int32 k = 0; k < JeebSilver::Lanes().Num(); ++k)
	{
		const JeebSilver::FLane& L = JeebSilver::Lanes()[k];
		J += FString::Printf(TEXT("%s{\"w\":%.0f,\"pts\":%s}"), k ? TEXT(",") : TEXT(""), L.W, *Line(L.Pts, 1.f));
	}
	J += TEXT("],\n\"mouths\":[");
	for (int32 k = 0; k < JeebDeep::Mouths().Num(); ++k) { const JeebDeep::FMouth& Mo = JeebDeep::Mouths()[k]; J += FString::Printf(TEXT("%s[%.0f,%.0f,%.0f,%.3f,%.3f]"), k ? TEXT(",") : TEXT(""), Mo.At.X, Mo.At.Y, Mo.At.Z, Mo.D.X, Mo.D.Y); }
	J += TEXT("],\n\"ladders\":[");
	for (int32 k = 0; k < JeebOpen::SilverLadders().Num(); ++k) { const JeebTerrain::FLadder& La = JeebOpen::SilverLadders()[k]; J += FString::Printf(TEXT("%s[%.0f,%.0f,%.3f,%.3f,%.0f,%.0f]"), k ? TEXT(",") : TEXT(""), La.Pos.X, La.Pos.Y, La.Out.X, La.Out.Y, La.Top, La.Bottom); }
	J += TEXT("]\n}\n");
	FFileHelper::SaveStringToFile(J, *(Dir / (Tag + TEXT("_meta.json"))));
	UE_LOG(LogTemp, Display, TEXT("JEEBMOUNTSCAN %s: world %dx%d at 4 m, mountain %dx%d at 2 m, in %.1f s"), *Tag, WNX, WNY, MN, MN, FPlatformTime::Seconds() - T0);
}
