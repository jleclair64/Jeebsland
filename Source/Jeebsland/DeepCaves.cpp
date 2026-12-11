#include "DeepCaves.h"
#include "SteeleDeep.h"
#include "Caves.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OpenWorld.h"
#include "SilverPoint.h"
#include "HouseLoot.h"
#include "WaterLook.h"
#include "WorldTerrain.h"
#include "MapRework.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Async/ParallelFor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Algo/Reverse.h"
#include "Async/Async.h"
#include "JeebGameInstance.h"
#include "Engine/Engine.h"
#include "Tasks/Task.h"
#include "Misc/App.h"
#include "Async/TaskGraphInterfaces.h"
#include <atomic>

// Docs/CavePlan.md. Nothing here reads anything but the finished height and fixed numbers: the same Deeps on every machine.

namespace
{
	using namespace JeebDeep;

	TAutoConsoleVariable<float> CVarDeepTorch(TEXT("jeeb.Deep.Torch"), 210.f, TEXT("The Deeps: each wall torch's mean light (lumens; 420 until 2026-12-06, owner: 50% less)."));
	TAutoConsoleVariable<float> CVarDeepTorchReach(TEXT("jeeb.Deep.TorchReach"), 950.f, TEXT("The Deeps: each wall torch's reach (cm)."));
	TAutoConsoleVariable<int32> CVarDeepLights(TEXT("jeeb.Deep.Lights"), 24, TEXT("The Deeps: how many of the nearest torches and glows light the rock at once (a pool of shadowless lights, lighting channel 1 only)."));
	TAutoConsoleVariable<float> CVarDeepNear(TEXT("jeeb.Deep.LightsNear"), 7200.f, TEXT("The Deeps: torches and glows further than this from the camera (cm) give no light (their flames still burn)."));
	TAutoConsoleVariable<int32> CVarDeepShadows(TEXT("jeeb.Deep.Shadows"), 0, TEXT("The Deeps: how many of the nearest torches and glows cast shadows (2026-12-11: without, their light shines through the rock onto the next passage or round a bend; 0 the old shadowless pool)."));
	// (2026-12-08, AAA cave pass, agent caves; Docs/Polish/Caves.md) live looks, this machine only
	TAutoConsoleVariable<int32> CVarDeepNewRock(TEXT("jeeb.Deep.NewRock"), 1, TEXT("The Deeps: 1 the cave rock material (M_DeepRock: wet sheen, dark crevices, warm torch bounce, damp floors); 0 the old world ground material, to compare."));
	TAutoConsoleVariable<float> CVarDeepBounce(TEXT("jeeb.Deep.Bounce"), 1.f, TEXT("The Deeps: warm torchlight bounce on the rock round each torch, so lit rooms' corners still read (0 none; dark passages never get any)."));
	TAutoConsoleVariable<float> CVarDeepWet(TEXT("jeeb.Deep.Wet"), 1.f, TEXT("The Deeps: how wet the rock shines by the lake, under drips and down seeps (0 dry)."));
	TAutoConsoleVariable<float> CVarDeepHaze(TEXT("jeeb.Deep.Haze"), 1.f, TEXT("The Deeps: the soft haze of light round each wall torch's flame (0 none)."));
	TAutoConsoleVariable<float> CVarDeepCrystalGlow(TEXT("jeeb.Deep.CrystalGlow"), 1.f, TEXT("The Deeps: the crystals' own glow (2.5 until 2026-12-08, when it washed their colour out to pale)."));
	TAutoConsoleVariable<float> CVarDeepProxyDepth(TEXT("jeeb.Deep.ProxyDepth"), 0.f, TEXT("The Deeps (read at the rock's build, e.g. -dpcvars=jeeb.Deep.ProxyDepth=60): over 0 builds a hidden shadow shell this far (cm) into the rock, for jeeb.Light.CarryShadows 2 (2026-12-11: measured no cheaper than the drawn rock once Nanite left the shadow maps, and it misses the small rock's shadows; 0 none, saves 1.5 s of building)."));
	TAutoConsoleVariable<int32> CVarDeepProxyGrid(TEXT("jeeb.Deep.ProxyGrid"), 2, TEXT("The Deeps (read at the rock's build): the hidden shadow shell's grid, in rock grid steps (75 cm each)."));
	TAutoConsoleVariable<int32> CVarDeepDrips(TEXT("jeeb.Deep.Drips"), 1, TEXT("The Deeps: water dripping from the roof near you where there is light (0 none)."));
	TAutoConsoleVariable<int32> CVarDeepAsync(TEXT("jeeb.Deep.BuildLater"), 1, TEXT("The Deeps (players' machines; read at the world's build): 1 builds the rock on worker threads after joining (it is far from anywhere a player starts; finished at once if this player is near it), 0 builds it before joining as before."));

	constexpr float VS = 75.f;           // the rock's grid (cm)
	constexpr int32 CN = 16;             // cells along a chunk
	constexpr float Soil = 150.f;        // the field's ground lies this far under the real ground, out of sight
	constexpr float Rh = 1100.f;         // a spiral ramp's radius (to the floor's middle)
	constexpr float Grade = 0.19f;       // a spiral's climb
	constexpr float Spacing = 3000.f;    // the levels' grids
	constexpr float NeedCover = 600.f;   // rock (cm) over a roof, away from the mouths

	inline float Sm(float A, float B, float X) { return JeebWorld::Smooth01(A, B, X); }
	inline float H(float X, float Y) { return JeebTerrain::HeightAt(X, Y); }
	inline float H(const FVector2D& P) { return JeebTerrain::HeightAt(P.X, P.Y); }
	inline FVector2D XY(const FVector& V) { return FVector2D(V.X, V.Y); }
	inline FVector V3(const FVector2D& P, float Z) { return FVector(P.X, P.Y, Z); }
	inline FVector2D Dir(float A) { return FVector2D(FMath::Cos(A), FMath::Sin(A)); }
	inline float Hash01(uint32 A, uint32 B = 0) { uint32 X = A * 747796405u + B * 2891336453u + 12345u; X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16; return float(X & 0xFFFFFF) / float(0x1000000); }

	struct FSeg { FVector A, B; float W, Ht; };
	struct FSolid { uint8 T = 0; FVector C = FVector::ZeroVector, R = FVector(100.f); FBox Box = FBox(ForceInit); };   // 0 a lump (C its middle, R its radii), 1 a cone up from C (R.X wide, R.Z tall), 2 a cone down from C, 3 a pillar (R.X)
	struct FHelix { FVector2D C; float Z0, Z1, A0, Sweep; int32 Lo = -1, Hi = -1; };

	bool GPrepared = false, GOk = false;
	TArray<FMouth> GMouths;
	// (2026-12-08 polish) does the sun reach this part of the caves? Only near a mouth, the same 30 m as the rock's shadow test; deeper in,
	// rock and things take only the torches and glows (lighting channel 1), as nothing deep in casts a shadow. -CaveSunAll gives everything
	// the sun again, for a compare. (Made for the Mushroom cavern's yellow roof "specks", which go only with ShowFlag.DirectionalLights off,
	// but they stayed: not this. Docs/Polish/Interiors.md has what was ruled out.)
	bool SunReaches(const FBox& B)
	{
		static const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("CaveSunAll"));
		if (bAll) return true;
		for (const FMouth& M : GMouths) if (B.Intersect(M.Box.ExpandBy(3000.f))) return true;
		return false;
	}
	TArray<FRoom> GRooms;
	TArray<FTunnel> GTun;
	TArray<FNode> GNodes;
	TArray<FSpot> GSpots;
	TArray<FSeg> GSegs;
	TArray<FSolid> GSolids;
	TArray<FHelix> GHelix;
	TMap<FIntVector, TArray<int32>> GGrid;   // 8 m cells: the passages' pieces near them
	constexpr float GridC = 800.f;
	FBox GAll(ForceInit);
	uint32 GHash = 0;
	float GLevels[5] = { 0.f, 0.f, 0.f, 0.f, 0.f };
	// (things, worked out with the rest so every machine agrees: the chests' spots above all)
	TArray<FTransform> GTorches;
	TArray<FLightSrc> GLights;
	bool GRockMade = false;   // (this machine's rock meshes are all made: -CaveCheck waits for it)
	TArray<FProp> GProps;
	struct FCrystal { FVector At, Up; float Size; FLinearColor Col; };
	TArray<FCrystal> GCrystals;
	struct FChest { FTransform Xf; FVector RoomMid; int32 Room; };
	TArray<FChest> GChests;
	// (2026-12-08, AAA cave pass) drips from the roof (Top: the roof, FloorZ: the floor under it; lit: a torch near, so it can be seen),
	// and little stalactites (Kind 0) and hanging roots (Kind 1) just inside the mouths: looks only (no collision, not in the hash)
	struct FDrip { FVector Top; float FloorZ; bool bLit; };
	TArray<FDrip> GDrips;
	struct FHang { FVector At; float Len, Rad; uint8 Kind; uint32 Seed; };
	TArray<FHang> GHangs;

	FIntVector CellOf(const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / GridC), FMath::FloorToInt(P.Y / GridC), FMath::FloorToInt(P.Z / GridC)); }

	float SegD(const FSeg& S, const FVector& P, float& Dz)
	{
		const FVector2D A = XY(S.A), AB = XY(S.B) - A;
		const float L2 = AB.SizeSquared();
		const float Tu = L2 > 1.f ? float(FVector2D::DotProduct(XY(P) - A, AB)) / L2 : 0.f;
		const float T = FMath::Clamp(Tu, 0.f, 1.f);
		const FVector Q = S.A + (S.B - S.A) * T;
		const float Dl = FVector2D::Distance(XY(P), XY(Q));
		// (2026-11-28: past either end the floor keeps the segment's slope; held flat there, each end's round cap made a flat
		// landing and a ramp became stairs the knight could not climb, found by the walk test)
		Dz = P.Z - FMath::Max(Q.Z, S.A.Z + (S.B.Z - S.A.Z) * FMath::Clamp(Tu, -1.f, 2.f));   // (only ever raised: lowered, the cap dug a pit past a mouth passage's outer end)
		const float Hm = 0.45f * S.Ht;
		float E;
		if (Dz <= Hm) E = Dl - S.W;
		else { const float U = Dl / S.W, V = (Dz - Hm) / (S.Ht - Hm); E = (FMath::Sqrt(U * U + V * V) - 1.f) * FMath::Min(S.W, S.Ht - Hm); }
		return FMath::Max(E, -Dz);
	}
	float RoomD(const FRoom& R, const FVector& P, float& Dz)
	{
		const FVector Q = P - R.C;
		const float Cy = FMath::Cos(R.Yaw), Sy = FMath::Sin(R.Yaw);
		const float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy;
		const float N = FMath::Sqrt(FMath::Square(X / R.Rx) + FMath::Square(Y / R.Ry));
		float Fz = 0.f;
		if (R.Basin > 0.f) Fz = -R.Basin * (1.f - Sm(0.5f, 1.f, FMath::Sqrt(FMath::Square(X / (0.62f * R.Rx)) + FMath::Square(Y / (0.55f * R.Ry)))));
		Dz = Q.Z - Fz;
		const float M = FMath::Min(R.Rx, R.Ry), Hm = 0.3f * R.Ht;
		float E;
		if (Q.Z <= Hm) E = (N - 1.f) * M;
		else { const float V = (Q.Z - Hm) / (R.Ht - Hm); E = (FMath::Sqrt(N * N + V * V) - 1.f) * FMath::Min(M, R.Ht - Hm); }
		return FMath::Max(E, -Dz);
	}
	float SolidD(const FSolid& S, const FVector& P)
	{
		const FVector Q = P - S.C;
		switch (S.T)
		{
		case 0: { const FVector N = Q / S.R; return (N.Size() - 1.f) * S.R.GetMin(); }
		case 1: case 2:
		{
			const float Zr = S.T == 1 ? Q.Z : -Q.Z;
			const float Rz = S.R.X * (1.f - FMath::Clamp(Zr / S.R.Z, 0.f, 1.f));
			// (2026-12-06 polish: the base runs on 1 m into the rock as a column of the base's width; the cones are now set on the real roof
			// and floor, RoofOver / FloorUnder, instead of a guess that left stalactites hanging flat-topped in the dark)
			const float Rcol = Zr < 0.f ? S.R.X : Rz;
			return FMath::Max3(float(FVector2D(Q.X, Q.Y).Size()) - Rcol, -Zr - 100.f, Zr - float(S.R.Z)) * 0.8f;
		}
		default: return FVector2D(Q.X, Q.Y).Size() - S.R.X;
		}
	}
	float WallNoise(const FVector& P)
	{
		const FVector Q(P.X * 0.799f - P.Y * 0.602f, P.X * 0.602f + P.Y * 0.799f, P.Z * 1.13f);
		return 44.f * FMath::PerlinNoise3D(P / 410.f + FVector(3.1f, -7.7f, 1.9f)) + 24.f * FMath::PerlinNoise3D(Q / 170.f + FVector(-2.3f, 5.5f, 8.8f))
			+ 10.f * FMath::PerlinNoise3D(P / 67.f + FVector(9.4f, 1.2f, -3.6f)) + 30.f * FMath::PerlinNoise3D(FVector(P.X / 1300.f, P.Y / 1300.f, P.Z / 350.f) + FVector(-6.1f, 2.4f, 4.4f));
	}

	// the air of the passages and rooms (< 0), without the noise; Dz: height over the nearest piece's floor; Rough: the noise's share
	float AirD(const FVector& P, float& Dz, float& Rough)
	{
		float Best = 1000.f; Dz = 1000.f; Rough = 1.f;
		if (const TArray<int32>* L = GGrid.Find(CellOf(P)))
			for (const int32 i : *L) { float Dzi; const float D = SegD(GSegs[i], P, Dzi); if (D < Best) { Best = D; Dz = Dzi; Rough = 1.f; } }
		for (const FRoom& R : GRooms)
		{
			if (!R.Box.IsInside(P)) continue;
			float Dzi; const float D = RoomD(R, P, Dzi);
			if (D < Best) { Best = D; Dz = Dzi; Rough = R.Kind == ERoom::Library ? 0.7f : 1.6f; }
			else if (D < Best + 150.f) Rough = FMath::Max(Rough, FMath::Lerp(1.6f, 1.f, (D - Best) / 150.f));
		}
		for (const FSolid& S : GSolids) if (S.Box.IsInside(P)) Best = FMath::Max(Best, -SolidD(S, P));
		return Best;
	}
	float CaveField(const FVector& P)
	{
		float Dz, Rough;
		const float D = AirD(P, Dz, Rough);
		if (D > 320.f || D < -320.f) return D;
		const float W = Sm(25.f, 150.f, Dz);
		return D + W * Rough * WallNoise(P) + (1.f - W) * 5.f * FMath::PerlinNoise3D(P / 420.f + FVector(1.7f, 4.4f, -2.2f));
	}
	// (2026-12-08, agent mouths: the "pale slab" on every mouth's floor, named with -ShotEyesSet pick=: DeepCaves' own mesh, the world's ground
	// material) the first 2.5 m of cave are drawn with the world's ground material to meet the hillside, measured as a ball round a point 2 m
	// over the mouth's floor; the walls lie outside that ball, but the floor cut it in a disc 3 m across that took the ground material's worn
	// rock: a pale flat slab in a dark rock passage. A floor point from the frame's front in now takes the cave rock, like the walls beside it.
	bool MouthFloor(const FVector& P, const FVector& N)
	{
		if (N.Z < 0.6f) return false;
		for (const FMouth& M : GMouths)
		{
			if (FMath::Abs(P.Z - M.At.Z) > 150.f) continue;
			const FVector2D Q = XY(P) - XY(M.At);
			const float A = FVector2D::DotProduct(Q, M.D), L = FMath::Abs(FVector2D::DotProduct(Q, M.Lat()));
			if (A > -M.Lip - 30.f && A < 450.f && L < 420.f) return true;
		}
		return false;
	}
	// (2026-12-08, agent mouths: the green carpet inside the mouths, named with pick=: the first 2.5 m of floor on the world's ground material, drawn
	// with its moss) how much of the apron's grass a floor point still has: all of it out in front of a pad mouth's frame, none from 2 m in, and none
	// at all at the cliff mouths (no apron: the floor is cave rock from the lip)
	float MouthGrass(const FVector& P)
	{
		float Best = 0.f;
		for (int32 m = 0; m < GMouths.Num(); ++m)
		{
			const FMouth& M = GMouths[m];
			if (M.Kind == 1 || FMath::Abs(P.Z - M.At.Z) > 250.f) continue;
			const FVector2D Q = XY(P) - XY(M.At);
			const float A = FVector2D::DotProduct(Q, M.D) + M.Lip, L = FMath::Abs(FVector2D::DotProduct(Q, M.Lat()));
			if (L < 700.f && A > -800.f && A < 600.f) Best = FMath::Max(Best, 1.f - Sm(-50.f, 200.f, A));
		}
		return Best;
	}
	// > 0 inside a mouth's rock frame (-1e9 outside every frame's box)
	float HoodIn(const FVector& P)
	{
		float Best = -1.0e9f;
		for (const FMouth& M : GMouths)
		{
			if (!M.Box.IsInside(P)) continue;
			const FVector2D Q = XY(P) - XY(M.At);
			const float A = FVector2D::DotProduct(Q, M.D), L = FVector2D::DotProduct(Q, M.Lat()), Z = P.Z - M.At.Z;
			// (2026-12-08, mouths blending into the hillside: the frame's top and sides wander, only ever outward so its walls never thin,
			// instead of running straight like a box's)
#if !UE_BUILD_SHIPPING
			static const bool bOldHood = FParse::Param(FCommandLine::Get(), TEXT("DeepOldHood"));   // (test: the frames as before, straight)
#else
			constexpr bool bOldHood = false;
#endif
			const float Wt = bOldHood ? 0.f : 0.5f + 0.5f * FMath::PerlinNoise2D(FVector2D(P.X, P.Y) / 300.f + FVector2D(-1.3f, 6.2f));
			const float Ws = bOldHood ? 0.f : 0.5f + 0.5f * FMath::PerlinNoise3D(P / 340.f + FVector(2.7f, -4.1f, 1.6f));
			const float A0 = -M.Lip, A1 = M.HoodLen, Z0 = -M.Below, Z1 = 520.f + 170.f + 170.f * Wt;
			const float Hw = 260.f + 190.f + 120.f * Ws - 0.35f * FMath::Max(0.f, Z - 300.f);
			constexpr float Rr = 150.f;
			const FVector Qd(FMath::Abs(A - 0.5f * (A0 + A1)) - (0.5f * (A1 - A0) - Rr), FMath::Abs(L) - (Hw - Rr), FMath::Abs(Z - 0.5f * (Z0 + Z1)) - (0.5f * (Z1 - Z0) - Rr));
			const float Sd = FVector(FMath::Max(Qd.X, 0.f), FMath::Max(Qd.Y, 0.f), FMath::Max(Qd.Z, 0.f)).Size() + FMath::Min(FMath::Max3(Qd.X, Qd.Y, Qd.Z), 0.f) - Rr
				+ 38.f * FMath::PerlinNoise3D(P / 190.f + FVector(4.2f, -1.1f, 2.6f)) + 16.f * FMath::PerlinNoise3D(P / 73.f + FVector(-5.5f, 3.3f, 0.7f));
			Best = FMath::Max(Best, -Sd);
		}
		return Best;
	}
	// (2026-12-08, agent mouths) the ground in front of each mouth (but the cliff mouths) is now sculpted into a level apron running into its
	// floor (JeebTerrain::MouthPad, WorldTerrain.cpp; set at the end of Prepare): the trench of air, the rock ramp and the cut ground triangles
	// of the approach that stood here before (they left a rock-faced cut below the Road Mouth and a dark tongue at the Foot Mouth) are gone.
	constexpr float PadSink = 15.f;      // the apron lies this far under the mouth's floor, so the rock floor overlaps the grass at the lip
	constexpr float PadHalfW = 450.f;    // the apron's half width (the frame's at the floor)
	TArray<JeebTerrain::FMouthPad> GPadsSet;   // the pads as set (none with -NoMouthPads)
	TArray<float> GPadLen;               // per mouth: how far out its apron is level (0: none)
	void SetPads()
	{
		TArray<JeebTerrain::FMouthPad> Pads;
		JeebTerrain::SetMouthPads(Pads);   // (the bare ground first)
		GPadLen.Init(0.f, GMouths.Num());
		for (int32 m = 0; m < GMouths.Num(); ++m)
		{
			const FMouth& M = GMouths[m];
			if (M.Kind == 1) continue;   // (a cliff mouth opens out of a sheer face onto nothing: no apron)
			JeebTerrain::FMouthPad P;
			P.D = M.D; P.Lip = XY(M.At) - M.D * M.Lip; P.Z = M.At.Z - PadSink; P.HalfW = PadHalfW; P.Soft = M.Kind == 0 ? 1.f : 0.f;
			const FVector2D L = M.Lat();
			auto Low = [&](float S) { float G = 1.0e9f; for (const float X : { -270.f, 0.f, 270.f }) G = FMath::Min(G, H(P.Lip - M.D * S + L * X)); return G; };
			// level out to where the ground in front has come down to the floor (a road, a meadow), at most 9 m; a hollow with the ground
			// rising to the floor again within 15 m (the Summit Mouth's) is filled whole
			float Len = 0.f, Fell = -1.f;
			for (float S = 0.f; S <= 900.f; S += 50.f) { if (Low(S) < P.Z - 30.f) { Fell = S; break; } Len = S; }
			if (Fell >= 0.f) for (float S = Fell + 50.f; S <= 1500.f; S += 50.f) if (Low(S) >= P.Z - 50.f) { Len = S; break; }
			P.Len = FMath::Clamp(Len, 250.f, 1500.f);
			// the ground's fall across the apron (the Road Mouth's road keeps its grade)
			const FVector2D C = P.Lip - M.D * FMath::Min(0.5f * P.Len + 100.f, 500.f);
			P.Tilt = FMath::Clamp((H(C + L * 400.f) - H(C - L * 400.f)) / 800.f, -0.25f, 0.25f);   // (up to 14 degrees: a mouth in a slope taken across, the Summit Mouth)
			GPadLen[m] = P.Len;
			Pads.Add(P);
		}
		// how much each apron cut and filled (before: the bare ground; logged with the pads set)
		TArray<float> Before;
		auto Each = [&](TFunctionRef<void(int32, const FVector2D&, float, float)> Fn)
		{
			for (int32 p = 0; p < Pads.Num(); ++p)
				for (float A = -2400.f; A <= 900.f; A += 100.f)
					for (float Lt = -2000.f; Lt <= 2000.f; Lt += 100.f)
					{
						const FVector2D Q = Pads[p].Lip + Pads[p].D * A + FVector2D(-Pads[p].D.Y, Pads[p].D.X) * Lt;
						Fn(p, Q, A, Lt);
					}
		};
		Each([&](int32, const FVector2D& Q, float, float) { Before.Add(H(Q)); });
		// (a map of each apron, logged before and after: rows from 2 m inside the frame's front to 15 m out, columns across, in dm over its level)
		auto Map = [&](const TCHAR* Tag)
		{
			for (const JeebTerrain::FMouthPad& P : Pads)
				for (const float A : { 200.f, 0.f, -200.f, -400.f, -700.f, -1000.f, -1500.f })
				{
					FString Row;
					for (const float Lt : { -1500.f, -1000.f, -600.f, -300.f, 0.f, 300.f, 600.f, 1000.f, 1500.f })
						Row += FString::Printf(TEXT("%5.0f"), (H(P.Lip + P.D * A + FVector2D(-P.D.Y, P.D.X) * Lt) - P.Z) / 10.f);
					UE_LOG(LogTemp, Log, TEXT("JEEBDEEP padmap %s %.0f %.0f A%5.0f:%s"), Tag, P.Lip.X, P.Lip.Y, A, *Row);
				}
		};
		Map(TEXT("before"));
#if !UE_BUILD_SHIPPING
		static const bool bNoPads = FParse::Param(FCommandLine::Get(), TEXT("NoMouthPads"));   // (test: the bare ground, for before-and-after pictures; every machine of a test needs the same switch)
#else
		constexpr bool bNoPads = false;
#endif
		GPadsSet = bNoPads ? TArray<JeebTerrain::FMouthPad>() : Pads;
		JeebTerrain::SetMouthPads(GPadsSet);
		if (bNoPads) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP pads switched off by -NoMouthPads"));
		Map(TEXT("after"));
		TArray<float> Cut, Fill, Back; Cut.Init(0.f, Pads.Num()); Fill.Init(0.f, Pads.Num()); Back.Init(0.f, Pads.Num());
		int32 i = 0;
		Each([&](int32 p, const FVector2D& Q, float A, float Lt)
		{
			const float Dz = H(Q) - Before[i++];
			Cut[p] = FMath::Max(Cut[p], -Dz); Fill[p] = FMath::Max(Fill[p], Dz);
			if (A > 300.f && FMath::Abs(Lt) < 700.f) Back[p] = FMath::Max(Back[p], FMath::Abs(Dz));   // (the hill over the passage: must stay)
		});
		uint32 Hash = 0;
		for (const JeebTerrain::FMouthPad& P : Pads) Hash = FCrc::MemCrc32(&P, sizeof(P), Hash);
		for (int32 m = 0, p = 0; m < GMouths.Num(); ++m)
		{
			if (GPadLen[m] <= 0.f) continue;
			GMouths[m].Outside.Z = H(XY(GMouths[m].Outside));   // (the test walks' spot outside, on the new ground)
			const JeebTerrain::FMouthPad& P = Pads[p];
			UE_LOG(LogTemp, Log, TEXT("JEEBDEEP pad %s: level %.1f m out, %.1f m wide at %.2f m (tilt %.3f); cut up to %.2f m, filled up to %.2f m, the hill behind the frame moved %.2f m"),
				*GMouths[m].Name, P.Len / 100.f, 2.f * P.HalfW / 100.f, P.Z / 100.f, P.Tilt, Cut[p] / 100.f, Fill[p] / 100.f, Back[p] / 100.f);
			++p;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP pads: %d; hash=%08x"), Pads.Num(), Hash);
	}
	// the whole rock as meshed: the caves cut out of (the ground 1.5 m under the real ground, or a frame)
	// (2026-12-02, the owner: holes in the cave walls showing the sky) away from the mouths, the caves' air never comes nearer the ground
	// than SealRock, measured down and sideways (a passage by a cliff's face broke out through it), so the rock closes over every breach
	constexpr float SealRock = 160.f, SealSide = 220.f;
	bool GSealOff = false;   // (-OldDeepRock, test builds: the old open rock, for before-and-after pictures)
	int32 GSealed = 0;       // (grid points the seal turned to rock, logged)
	bool GOldWinding = false;   // (-DeepOldNormals, test builds: the old geometric winding too, for before-and-after pictures)
	// (2026-12-08, join time: what the seal needs depends only on a point's X and Y, so it is worked out once per grid column (SealColumn) instead
	// of at every grid point up the column: the same numbers, so the same mesh and hash, with about a tenth of the height look-ups)
	struct FSealCol { float G = 0.f, Fade = 0.f, Soil = 150.f; };
	inline FSealCol SealColumn(float X, float Y, float GroundZ)
	{
		FSealCol S;
		// (no seal in a mouth's frame box, eased in over 8 m past it, so every mouth still opens)
		float Fade = 1.f;
		for (const FMouth& M : GMouths)
		{
			const FVector2D Q(X, Y), Lo = XY(M.Box.Min), Hi = XY(M.Box.Max);
			const float Dx = FMath::Max3(float(Lo.X - Q.X), 0.f, float(Q.X - Hi.X)), Dy = FMath::Max3(float(Lo.Y - Q.Y), 0.f, float(Q.Y - Hi.Y));
			Fade = FMath::Min(Fade, Sm(0.f, 800.f, FMath::Sqrt(Dx * Dx + Dy * Dy)));
		}
		S.Fade = Fade;
		// (2026-12-08, the Foot Mouth's pit: where the ground is cut away for a mouth, the rock's own hidden ground under it was 1.5 m down, a
		// step nobody could climb back out of in front of the lip; by the mouths it lies just under the real ground instead)
		S.Soil = FMath::Lerp(35.f, Soil, Fade);
		if (GSealOff) { S.Fade = 0.f; return S; }
		if (Fade <= 0.f) return S;
		float G = GroundZ;
		for (int32 k = 0; k < 8; ++k) { const FVector2D O = Dir(k * PI / 4.f) * SealSide; G = FMath::Min(G, H(X + O.X, Y + O.Y)); }
		S.G = G;
		return S;
	}
	inline float Sealed(const FVector& P, const FSealCol& S, float Cf)
	{
		if (GSealOff || Cf > 240.f) return Cf;
		if (S.Fade <= 0.f) return Cf;
		const float Room = S.G - Soil - SealRock - P.Z;   // > 0: rock enough over this point
		const float Out = FMath::Max(Cf, -Room * S.Fade);
		if (Cf < 0.f && Out >= 0.f) FPlatformAtomics::InterlockedIncrement(&GSealed);
		return Out;
	}
	inline float Full(const FVector& P, float GroundZ, const FSealCol& S)
	{
		return FMath::Min(Sealed(P, S, CaveField(P)), FMath::Max(GroundZ - S.Soil - P.Z, HoodIn(P)));
	}

	// ------------------------------------------------------------------------------------------------ placing it
	struct FCtx
	{
		FVector2D Mid; float PhiE = 0.f, PhiC = 0.f;
		const TArray<FVector2D>* Road = nullptr;
	};

	float RoadDist(const FVector2D& P)
	{
		float Best = 1.0e18f;
		for (const TArray<FVector2D>& L : JeebOpen::RoadLines())
			for (int32 i = 0; i < L.Num(); i += 4) Best = FMath::Min(Best, float(FVector2D::DistSquared(P, L[i])));
		return FMath::Sqrt(Best);
	}
	// rock over a roof at (P, floor Z, height Ht), at the middle and both sides
	float CoverAt(const FVector2D& P, const FVector2D& Lat, float Z, float Ht, float W)
	{
		float Least = 1.0e9f;
		for (const float X : { -1.f, 0.f, 1.f }) Least = FMath::Min(Least, H(P + Lat * (X * (W + 60.f))) - (Z + Ht));
		return Least;
	}
	bool NodeOk(const FVector2D& P, float Z, float Ht, float R)
	{
		if (H(P) - (Z + Ht) < NeedCover) return false;
		for (int32 k = 0; k < 8; ++k) if (H(P + Dir(k * PI / 4.f) * R) - (Z + Ht) < NeedCover) return false;
		return true;
	}
	// how far a frame must run into the hill before the ground covers the passage (cm), or a large number
	float HoodLenAt(const FVector2D& M, const FVector2D& D, float Floor)
	{
		const FVector2D L(-D.Y, D.X);
		for (float A = 250.f; A <= 2200.f; A += 50.f)
		{
			bool bOk = true;
			for (const float X : { -450.f, 0.f, 450.f }) if (H(M + D * A + L * X) - Soil < Floor + 520.f + 260.f) { bOk = false; break; }
			if (bOk) return A + 200.f;
		}
		return 1.0e9f;
	}
	bool InSilverPatch(const FVector2D& P)
	{
		const JeebTerrain::FFinePatch* F = JeebTerrain::FinePatchAt(P.X, P.Y);
		return F && F->bWalls;
	}
	void FinishMouth(FMouth& M)
	{
		M.Box = FBox(ForceInit);
		const FVector2D L = M.Lat();
		for (const float A : { -M.Lip, M.HoodLen })
			for (const float X : { -520.f, 520.f })
				for (const float Z : { -M.Below, 720.f }) M.Box += V3(XY(M.At) + M.D * A + L * X, M.At.Z + Z);
		M.Box = M.Box.ExpandBy(260.f);
		M.Outside = M.Kind == 1 ? M.At - V3(M.D, 0.f) * (M.Lip - 60.f) + FVector(0.f, 0.f, 10.f) : V3(XY(M.At) - M.D * (M.Lip + 600.f), 0.f);
		if (M.Kind != 1) M.Outside.Z = H(XY(M.Outside));
	}

	bool FindCliff(const FCtx& Cx, TArray<FMouth>& Out)
	{
		struct FC { float Phi, R, Zf, Score; };
		TArray<FC> Cands;
		for (int32 a = -32; a <= 32; ++a)
		{
			const float Phi = Cx.PhiC + FMath::DegreesToRadians(float(a));
			const FVector2D Do = Dir(Phi);
			struct FW { float R, Hi, Lo; };
			TArray<FW> Walls;
			float Prev = H(Cx.Mid + Do * 7000.f);
			for (float R = 7025.f; R < 22000.f; R += 25.f)
			{
				const float Hn = H(Cx.Mid + Do * R);
				if (Prev - Hn > 700.f) Walls.Add({ R - 25.f, H(Cx.Mid + Do * (R - 75.f)), H(Cx.Mid + Do * (R + 75.f)) });
				Prev = Hn;
			}
			for (int32 w = 0; w < Walls.Num(); ++w)
			{
				const FW& Wl = Walls[w];
				const float Drop = Wl.Hi - Wl.Lo;
				if (Drop < 2200.f || Wl.Lo < 3500.f) continue;
				const float Zf = FMath::Clamp(Wl.Lo + 0.5f * Drop - 200.f, Wl.Lo + 1100.f, Wl.Hi - 1000.f);
				const float Ledge = w + 1 < Walls.Num() ? Walls[w + 1].R - Wl.R : 3000.f;
				const FVector2D Face = Cx.Mid + Do * Wl.R;
				if (H(Face - Do * 300.f) < Zf + 820.f) continue;
				if (H(Face + Do * 260.f) > Zf - 800.f) continue;
				const float Score = 0.4f * (Zf - Wl.Lo) + 0.8f * FMath::Min(Ledge, 1500.f) * -0.6f - 0.35f * FMath::Abs(Zf - 0.5f * (JeebOpen::SilverTop + 4000.f)) - 8.f * FMath::Abs(float(a));
				Cands.Add({ Phi, Wl.R, Zf, Score });
			}
		}
		Cands.Sort([](const FC& A, const FC& B) { return A.Score > B.Score; });
		for (const FC& C : Cands)
		{
			bool bFar = true;
			for (const FMouth& O : Out) if (O.Kind == 1) bFar &= FMath::Abs(FMath::FindDeltaAngleRadians(FMath::Atan2(XY(O.At).Y - Cx.Mid.Y, XY(O.At).X - Cx.Mid.X), C.Phi)) > FMath::DegreesToRadians(22.f);
			if (!bFar) continue;
			FMouth M; M.Kind = 1; M.Name = Out.FilterByPredicate([](const FMouth& O) { return O.Kind == 1; }).Num() == 0 ? TEXT("North Cliff Mouth") : TEXT("South Cliff Mouth");
			const FVector2D Do = Dir(C.Phi);
			M.D = -Do; M.At = V3(Cx.Mid + Do * C.R, C.Zf); M.Lip = 230.f; M.Below = 380.f;
			M.HoodLen = FMath::Clamp(HoodLenAt(XY(M.At), M.D, C.Zf), 450.f, 1600.f);
			FinishMouth(M);
			Out.Add(M);
			UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mouth %s: %.0f %.0f floor %.1f m, bearing %.0f from the cliff's middle, frame %.1f m, ground %.1f m below the lip"), *M.Name, M.At.X, M.At.Y, M.At.Z / 100.f,
				FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(Cx.PhiC, C.Phi)), M.HoodLen / 100.f, (M.At.Z - H(XY(M.At) - M.D * 400.f)) / 100.f);
			if (Out.FilterByPredicate([](const FMouth& O) { return O.Kind == 1; }).Num() >= 2) break;
		}
		return Out.Num() > 0;
	}

	bool FindRoadMouth(const FCtx& Cx, TArray<FMouth>& Out)
	{
		const TArray<FVector2D>& L = *Cx.Road;
		if (L.Num() < 100) return false;
		const float Z0 = H(L[0]), Z1 = H(L.Last());
		float Best = -1.0e9f; FMouth Pick;
		for (int32 i = 40; i + 40 < L.Num(); i += 5)
		{
			const float Z = H(L[i]);
			const float F = (Z - Z0) / FMath::Max(Z1 - Z0, 1.f);
			if (F < 0.4f || F > 0.62f) continue;
			const FVector2D T = (L[i + 8] - L[i - 8]).GetSafeNormal(), Ta = (L[i - 8] - L[i - 40]).GetSafeNormal(), Tb = (L[i + 40] - L[i + 8]).GetSafeNormal();
			if (FVector2D::DotProduct(Ta, T) < 0.93f || FVector2D::DotProduct(Tb, T) < 0.93f) continue;   // (on a straight leg, not a hairpin)
			FVector2D Lt(-T.Y, T.X);
			if (H(L[i] + Lt * 800.f) < H(L[i] - Lt * 800.f)) Lt = -Lt;
			const FVector2D M = L[i] + Lt * 330.f;
			const float Floor = Z + 4.f;
			bool bLevel = true;
			for (const float X : { -450.f, 0.f, 450.f }) bLevel &= FMath::Abs(H(L[i] + T * X) - Z) < 60.f;
			if (!bLevel) continue;
			const float Hl = HoodLenAt(M, Lt, Floor);
			if (Hl > 1500.f || !InSilverPatch(M)) continue;
			const float Score = -Hl - 300.f * FMath::Abs(F - 0.5f);
			if (Score > Best) { Best = Score; Pick.At = V3(M, Floor); Pick.D = Lt; Pick.HoodLen = Hl; }
		}
		if (Best < -1.0e8f) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no road mouth: no straight stretch half way up with a steep enough bank")); return false; }
		Pick.Kind = 2; Pick.Name = TEXT("Road Mouth"); Pick.Lip = 60.f; Pick.Below = 320.f;
		FinishMouth(Pick);
		Out.Add(Pick);
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mouth %s: %.0f %.0f floor %.1f m, frame %.1f m"), *Pick.Name, Pick.At.X, Pick.At.Y, Pick.At.Z / 100.f, Pick.HoodLen / 100.f);
		return true;
	}

	// a spot on a slope where a mouth can go in level: level ground in front, the hill rising behind; the best by Score
	bool FindSlopeMouth(const FCtx& Cx, const FBox2D& Box, float StepCm, TFunctionRef<bool(const FVector2D&, float)> Ok, TFunctionRef<float(const FVector2D&, const FVector2D&, float, float)> Score, FMouth& Out)
	{
		float Best = -1.0e9f;
		for (float X = Box.Min.X; X <= Box.Max.X; X += StepCm)
			for (float Y = Box.Min.Y; Y <= Box.Max.Y; Y += StepCm)
			{
				const FVector2D M(X, Y);
				const float F = H(M);
				if (!Ok(M, F)) continue;
				for (int32 k = 0; k < 24; ++k)
				{
					const FVector2D D = Dir(k * PI / 12.f), L(-D.Y, D.X);
					if (H(M + D * 600.f) < F + 350.f) continue;
					bool bLevel = true;
					for (const float Xl : { -430.f, 430.f }) { const float Hs = H(M + L * Xl); bLevel &= Hs > F - 90.f && Hs < F + 120.f; }
					const float Fr = H(M - D * 350.f);
					bLevel &= Fr > F - 120.f && Fr < F + 25.f;
					if (!bLevel) continue;
					const float Hl = HoodLenAt(M, D, F + 4.f);
					if (Hl > 1500.f) continue;
					const float S = Score(M, D, F, Hl);
					if (S > Best) { Best = S; Out.At = V3(M, F + 4.f); Out.D = D; Out.HoodLen = Hl; }
				}
			}
		return Best > -1.0e8f;
	}

	FHelix MakeHelix(const FVector2D& C, float Z0, float A0, float Z1, float A1Want)
	{
		FHelix Hx; Hx.C = C; Hx.Z0 = Z0; Hx.Z1 = Z1; Hx.A0 = A0;
		const float Need = FMath::Abs(Z1 - Z0) / (Grade * Rh);
		float Sw = FMath::UnwindRadians(A1Want - A0);
		if (Sw < 0.f) Sw += 2.f * PI;
		while (Sw + PI < Need) Sw += 2.f * PI;
		Hx.Sweep = FMath::Max(Sw, 1.2f);
		return Hx;
	}
	void HelixPoints(const FHelix& Hx, TArray<FVector>& Out);
	float PathCover(const TArray<FVector>& P, float Ht, float W, int32 SkipFirst);
	bool HelixOk(const FHelix& Hx)
	{
		TArray<FVector> P; HelixPoints(Hx, P);
		return PathCover(P, 530.f, 260.f, 0) >= NeedCover && H(Hx.C) - (FMath::Max(Hx.Z0, Hx.Z1) + 530.f) >= NeedCover;
	}
	void HelixPoints(const FHelix& Hx, TArray<FVector>& Out)
	{
		const int32 N = FMath::Max(8, FMath::CeilToInt(Hx.Sweep * Rh / 250.f));
		for (int32 i = 0; i <= N; ++i)
		{
			const float T = float(i) / N;
			Out.Add(V3(Hx.C + Dir(Hx.A0 + Hx.Sweep * T) * Rh, FMath::Lerp(Hx.Z0, Hx.Z1, T)));
		}
	}

	// a passage from A to B: a gentle bow (Bow: share of its length sideways), sampled every 3 m
	void Bowed(const FVector& A, const FVector& B, float Bow, TArray<FVector>& Out)
	{
		const FVector2D a = XY(A), b = XY(B), Ab = b - a;
		const float Len = Ab.Size();
		const FVector2D Ctl = 0.5f * (a + b) + FVector2D(-Ab.Y, Ab.X) / FMath::Max(Len, 1.f) * (Bow * Len);
		const int32 N = FMath::Max(2, FMath::CeilToInt(Len / 300.f));
		for (int32 i = 0; i <= N; ++i)
		{
			const float T = float(i) / N;
			const FVector2D P = (1.f - T) * (1.f - T) * a + 2.f * (1.f - T) * T * Ctl + T * T * b;
			Out.Add(V3(P, FMath::Lerp(A.Z, B.Z, Sm(0.f, 1.f, T))));
		}
	}
	float PathCover(const TArray<FVector>& P, float Ht, float W, int32 SkipFirst)
	{
		float Least = 1.0e9f;
		for (int32 i = SkipFirst; i < P.Num(); ++i)
		{
			const FVector2D T = XY(P[FMath::Min(i + 1, P.Num() - 1)] - P[FMath::Max(i - 1, 0)]).GetSafeNormal();
			Least = FMath::Min(Least, CoverAt(XY(P[i]), FVector2D(-T.Y, T.X), P[i].Z, Ht, W));
		}
		return Least;
	}

	int32 AddTunnel(TArray<FVector>&& Pts, int32 A, int32 B, uint8 Kind, float W, float Ht)
	{
		FTunnel T; T.P = MoveTemp(Pts); T.A = A; T.B = B; T.Kind = Kind; T.W = W; T.Ht = Ht;
		const int32 I = GTun.Add(T);
		if (A >= 0) { GNodes[A].Tun.Add(I); if (B >= 0) GNodes[A].Links.Add(B); }
		if (B >= 0) { GNodes[B].Tun.Add(I); if (A >= 0) GNodes[B].Links.Add(A); }
		return I;
	}

	// ---- the wall: march from a point out along Dir (level) until the rock; the last air point, Back cm short of it
	bool WallAlong(const FVector& From, const FVector2D& D, float MaxCm, float Back, FVector& Out)
	{
		for (float S = 0.f; S < MaxCm; S += 12.f)
		{
			const FVector P = From + V3(D, 0.f) * S;
			if (CaveField(P) > -6.f) { Out = From + V3(D, 0.f) * FMath::Max(0.f, S - Back); return S > Back; }
		}
		return false;
	}
	float FloorUnder(const FVector& P)
	{
		for (float Z = 0.f; Z < 1500.f; Z += 6.f) if (CaveField(P - FVector(0.f, 0.f, Z)) > 0.f) return P.Z - Z + 6.f;
		return P.Z - 1500.f;
	}
	float RoofOver(const FVector& P)
	{
		for (float Z = 0.f; Z < 2000.f; Z += 6.f) if (CaveField(P + FVector(0.f, 0.f, Z)) > 0.f) return P.Z + Z - 6.f;
		return P.Z + 2000.f;
	}
	FVector RoomPoint(const FRoom& R, float U, float V)
	{
		const float Cy = FMath::Cos(R.Yaw), Sy = FMath::Sin(R.Yaw);
		const float X = U * R.Rx, Y = V * R.Ry;
		return R.C + FVector(X * Cy - Y * Sy, X * Sy + Y * Cy, 0.f);
	}

	void PlaceThings()
	{
		GTorches.Reset(); GLights.Reset(); GProps.Reset(); GCrystals.Reset(); GChests.Reset(); GSpots.Reset();
		const FLinearColor Warm(1.f, 0.58f, 0.27f);
		auto Torch = [&](const FVector& At, const FVector2D& Inward)
		{
			// (SM_TorchWall: its back plate at its origin, standing out along +Y, the flame 84-109 cm up)
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Inward.Y, Inward.X)) - 90.f;
			const FTransform Xf(FRotator(0.f, Yaw, 0.f), At);
			GTorches.Add(Xf);
			GLights.Add({ Xf.TransformPosition(FVector(0.f, 48.f, 104.f)), Warm, 1.f, 1.f, true });
		};
		// lit passages: a torch every 11 m, one wall then the other
		int32 LitLen = 0, AllLen = 0;
		for (int32 t = 0; t < GTun.Num(); ++t)
		{
			FTunnel& T = GTun[t];
			float Len = 0.f;
			for (int32 i = 1; i < T.P.Num(); ++i) Len += FVector::Dist(T.P[i], T.P[i - 1]);
			AllLen += FMath::RoundToInt(Len / 100.f);
			if (!T.bLit) continue;
			LitLen += FMath::RoundToInt(Len / 100.f);
			float Next = 500.f, Run = 0.f; int32 Side = (t & 1) ? 1 : -1;
			for (int32 i = 1; i < T.P.Num(); ++i)
			{
				const float Sl = FVector::Dist(T.P[i], T.P[i - 1]);
				Run += Sl;
				if (Run < Next || Run > Len - 450.f) continue;
				Next = Run + 1100.f;
				const FVector2D Tg = XY(T.P[i] - T.P[i - 1]).GetSafeNormal(), Lt(-Tg.Y * Side, Tg.X * Side);
				FVector W;
				if (WallAlong(T.P[i] + FVector(0.f, 0.f, 215.f), Lt, 600.f, 4.f, W)) Torch(W, -Lt);
				Side = -Side;
			}
		}
		// the rooms
		int32 RoomIdx = 0;
		auto Mesh = [&](const TCHAR* M, const FTransform& Xf, bool bCollide, const TCHAR* Mat = TEXT(""), FLinearColor Col = FLinearColor::White, float Glow = 0.f)
		{
			FProp P; P.Mesh = M; P.Xf = Xf; P.bCollide = bCollide; P.Mat = Mat; P.Col = Col; P.Glow = Glow; GProps.Add(P);
		};
		auto WallSpot = [&](const FRoom& R, float Ang, float Up, float Back, FVector& Out, FVector2D& Inward) -> bool
		{
			const FVector2D D = Dir(Ang);
			if (!WallAlong(R.C + FVector(0.f, 0.f, Up), D, FMath::Max(R.Rx, R.Ry) * 1.6f, Back, Out)) return false;
			Inward = -D;
			return true;
		};
		for (int32 r = 0; r < GRooms.Num(); ++r)
		{
			const FRoom& R = GRooms[r];
			FRandomStream S(7100 + r * 37);
			const FVector Mid = R.C;
			if (R.bLit)
			{
				const int32 N = R.Kind == ERoom::Great ? 7 : R.Kind == ERoom::Library ? 2 : 5;
				for (int32 k = 0; k < N; ++k) { FVector W; FVector2D In; if (WallSpot(R, R.Yaw + (k + 0.5f) * 2.f * PI / N + 0.3f, 215.f, 4.f, W, In)) Torch(W, In); }
			}
			switch (R.Kind)
			{
			case ERoom::Crystal: case ERoom::Crystal2:
			{
				const FLinearColor Col = R.Kind == ERoom::Crystal ? FLinearColor(0.35f, 0.75f, 1.f) : FLinearColor(0.7f, 0.42f, 1.f);
				const int32 NC = R.Kind == ERoom::Crystal ? 9 : 6;
				for (int32 k = 0; k < NC; ++k)
				{
					FVector W; FVector2D In;
					if (!WallSpot(R, S.FRandRange(0.f, 2.f * PI), S.FRandRange(30.f, 420.f), 20.f, W, In)) continue;
					const float Size = S.FRandRange(0.7f, 1.5f);
					for (int32 n = S.RandRange(4, 8); n > 0; --n)
						GCrystals.Add({ W + FVector(S.FRandRange(-40.f, 40.f), S.FRandRange(-40.f, 40.f), S.FRandRange(-20.f, 40.f)) * Size, (V3(In, 0.f) * S.FRandRange(0.3f, 0.9f) + FVector(S.FRandRange(-0.3f, 0.3f), S.FRandRange(-0.3f, 0.3f), S.FRandRange(0.3f, 1.f))).GetSafeNormal(), float(Size * S.FRandRange(0.5f, 1.f)), Col });
					if (k % 3 == 0) GLights.Add({ W + V3(In, 0.f) * 120.f + FVector(0.f, 0.f, 80.f), FLinearColor::LerpUsingHSV(Col, FLinearColor(1.f, 0.9f, 0.8f), 0.3f), 1.1f, 1.35f, false });
				}
				// (a cluster on the floor in the middle)
				for (int32 n = 0; n < 7; ++n) GCrystals.Add({ Mid + FVector(S.FRandRange(-120.f, 120.f), S.FRandRange(-120.f, 120.f), 0.f), FVector(S.FRandRange(-0.4f, 0.4f), S.FRandRange(-0.4f, 0.4f), 1.f).GetSafeNormal(), float(S.FRandRange(0.8f, 1.6f)), Col });
				GLights.Add({ Mid + FVector(0.f, 0.f, 160.f), FLinearColor::LerpUsingHSV(Col, FLinearColor::White, 0.3f), 1.2f, 1.5f, false });
				break;
			}
			case ERoom::Mushroom:
			{
				const FLinearColor Cap[3] = { FLinearColor(0.2f, 0.95f, 0.8f), FLinearColor(0.75f, 0.35f, 1.f), FLinearColor(0.45f, 0.9f, 0.3f) };
				for (int32 k = 0; k < 26; ++k)
				{
					const float U = S.FRandRange(-0.85f, 0.85f), V = S.FRandRange(-0.85f, 0.85f);
					if (U * U + V * V > 0.72f) continue;
					FVector P = RoomPoint(R, U, V); P.Z = FloorUnder(P + FVector(0.f, 0.f, 150.f)) - 4.f;
					const float Ht = S.FRandRange(40.f, 190.f), Wd = Ht * S.FRandRange(0.6f, 1.f);
					const int32 C = S.RandRange(0, 2);
					// (2026-12-09, agent banker: the mushrooms were an engine cylinder under a squashed engine sphere, the cheapest-looking thing in
					// the Deeps. Now each is a turned mesh built on players' machines (BuildThings, "shroom"): a stem that flares at its foot and
					// bows a little, a domed cap with a rolled rim and glowing gills under it, small ones clustered round its foot. The draws from
					// S are as before, so everything placed after is where it was; the tall ones keep their old collision ball, unseen ("hidden").)
					const FRotator Lean(S.FRandRange(-6.f, 6.f), 0.f, S.FRandRange(-6.f, 6.f));
					{ FProp Sh; Sh.Mesh = TEXT("shroom"); Sh.Mat = TEXT("shroom"); Sh.Xf = FTransform(Lean, P, FVector(Wd, Wd, Ht)); Sh.Col = Cap[C]; Sh.Glow = 1.f; GProps.Add(Sh); }
					if (Ht > 120.f) Mesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"), FTransform(FRotator::ZeroRotator, P + FVector(0.f, 0.f, Ht), FVector(Wd / 100.f, Wd / 100.f, Wd * 0.0042f)), true, TEXT("hidden"));
					FRandomStream Sb(5150 + 31 * k);
					for (int32 n = Sb.RandRange(1, 4); n > 0; --n)
					{
						const float Ang = Sb.FRandRange(0.f, 2.f * PI), Dist = Wd * Sb.FRandRange(0.35f, 0.75f) + 15.f;
						FVector Q = P + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * Dist; Q.Z = FloorUnder(Q + FVector(0.f, 0.f, 150.f)) - 3.f;
						if (FMath::Abs(Q.Z - P.Z) > 60.f) continue;
						const float Hb = Sb.FRandRange(12.f, 38.f), Wb = Hb * Sb.FRandRange(0.7f, 1.1f);
						const float Pb = Sb.FRandRange(-14.f, 14.f), Rb = Sb.FRandRange(-14.f, 14.f);
						FProp Sh; Sh.Mesh = TEXT("shroom"); Sh.Mat = TEXT("shroom"); Sh.Xf = FTransform(FRotator(Pb, 0.f, Rb), Q, FVector(Wb, Wb, Hb)); Sh.Col = Cap[C]; Sh.Glow = 1.f; GProps.Add(Sh);
					}
					if (k % 4 == 0) GLights.Add({ P + FVector(0.f, 0.f, Ht + 90.f), Cap[C], 0.8f, 1.2f, false });   // (every 4th, was 7th, 2026-12-06 polish: the glowing caps lit nothing round them, the room read as black)
				}
				for (int32 k = 0; k < 4; ++k) { FVector P = RoomPoint(R, S.FRandRange(-0.6f, 0.6f), S.FRandRange(-0.6f, 0.6f)); P.Z = FloorUnder(P + FVector(0.f, 0.f, 150.f)) - 4.f; Mesh(TEXT("/Game/TownDecor/SM_StumpMushroom.SM_StumpMushroom"), FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), P), true); }
				break;
			}
			case ERoom::Lake:
			{
				FProp W; W.Mesh = TEXT("water"); W.Xf = FTransform(FRotator(0.f, FMath::RadiansToDegrees(R.Yaw), 0.f), R.C + FVector(0.f, 0.f, -35.f), FVector(0.66f * R.Rx, 0.6f * R.Ry, 1.f)); GProps.Add(W);
				break;
			}
			case ERoom::Mine:
			{
				FVector P = RoomPoint(R, 0.25f, -0.35f); P.Z = R.C.Z;
				Mesh(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, FMath::RadiansToDegrees(R.Yaw), 0.f), P), true);
				for (int32 k = 0; k < 5; ++k)
				{
					FVector W; FVector2D In;
					if (!WallSpot(R, R.Yaw + 0.6f + k * 1.15f, 60.f, 75.f, W, In)) continue;
					W.Z = R.C.Z;
					const TCHAR* M = k % 3 == 0 ? TEXT("/Game/TownDecor/SM_Crate.SM_Crate") : k % 3 == 1 ? TEXT("/Game/TownDecor/SM_Barrel.SM_Barrel") : TEXT("/Game/TownDecor/SM_LogStackSmall.SM_LogStackSmall");
					Mesh(M, FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), W), true);
				}
				{ FVector P2 = RoomPoint(R, -0.3f, 0.3f); P2.Z = R.C.Z + 6.f; Mesh(TEXT("/Game/Props/SM_Pickaxe.SM_Pickaxe"), FTransform(FRotator(0.f, 30.f, 88.f), P2), false); }
				break;
			}
			case ERoom::Lair:
				for (int32 k = 0; k < 16; ++k)
				{
					FVector P = RoomPoint(R, S.FRandRange(-0.8f, 0.8f), S.FRandRange(-0.8f, 0.8f)); P.Z = FloorUnder(P + FVector(0.f, 0.f, 150.f)) + 4.f;
					Mesh(TEXT("/Game/Props/SM_TrollClub.SM_TrollClub"), FTransform(FRotator(S.FRandRange(-8.f, 8.f), S.FRandRange(0.f, 360.f), 88.f), P, FVector(S.FRandRange(0.7f, 1.3f))), false);
				}
				break;
			case ERoom::Library:
			{
				for (int32 k = 0; k < 4; ++k)
				{
					FVector W; FVector2D In;
					if (!WallSpot(R, R.Yaw + PI * 0.5f + (k - 1.5f) * 0.55f, 120.f, 45.f, W, In)) continue;
					W.Z = R.C.Z;
					Mesh(TEXT("/Game/Interior/Bookshelf/SM_Int_Bookshelf.SM_Int_Bookshelf"), FTransform(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)), 0.f), W), true);
				}
				const FVector T = RoomPoint(R, 0.f, -0.15f);
				Mesh(TEXT("/Game/Interior/Trestle/SM_Int_Trestle.SM_Int_Trestle"), FTransform(FRotator(0.f, FMath::RadiansToDegrees(R.Yaw), 0.f), T), true);
				Mesh(TEXT("/Game/Interior/BookStack/SM_Int_BookStack.SM_Int_BookStack"), FTransform(FRotator(0.f, 20.f, 0.f), RoomPoint(R, 0.45f, 0.35f)), false);
				Mesh(TEXT("/Game/Interior/BookStack/SM_Int_BookStack.SM_Int_BookStack"), FTransform(FRotator(0.f, 75.f, 0.f), RoomPoint(R, -0.5f, 0.4f)), false);
				Mesh(TEXT("/Game/Interior/Scroll/SM_Int_Scroll.SM_Int_Scroll"), FTransform(FRotator(0.f, 40.f, 0.f), RoomPoint(R, 0.3f, -0.45f)), false);
				Mesh(TEXT("/Game/Interior/Candelabra/SM_Int_Candelabra.SM_Int_Candelabra"), FTransform(FRotator::ZeroRotator, RoomPoint(R, -0.55f, -0.3f)), true);
				GLights.Add({ RoomPoint(R, -0.55f, -0.3f) + FVector(0.f, 0.f, 160.f), FLinearColor(1.f, 0.7f, 0.4f), 0.45f, 0.75f, true });
				GLights.Add({ T + FVector(0.f, 0.f, 150.f), FLinearColor(1.f, 0.7f, 0.4f), 0.35f, 0.7f, true });
				break;
			}
			case ERoom::Shrine:
			{
				const FVector Al = RoomPoint(R, 0.62f, 0.f);
				Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(FRotator(0.f, FMath::RadiansToDegrees(R.Yaw), 0.f), Al + FVector(0.f, 0.f, 50.f), FVector(1.f, 2.2f, 1.f)), true, TEXT("/Game/M_Stone.M_Stone"));
				Mesh(TEXT("/Game/Interior/Candelabra/SM_Int_Candelabra.SM_Int_Candelabra"), FTransform(FRotator::ZeroRotator, RoomPoint(R, 0.55f, 0.32f)), true);
				Mesh(TEXT("/Game/Interior/Candelabra/SM_Int_Candelabra.SM_Int_Candelabra"), FTransform(FRotator::ZeroRotator, RoomPoint(R, 0.55f, -0.32f)), true);
				GLights.Add({ Al + FVector(-60.f, 0.f, 230.f), FLinearColor(1.f, 0.75f, 0.45f), 0.6f, 1.f, true });
				break;
			}
			case ERoom::Great:
				Mesh(TEXT("/Game/TownDecor/SM_LogPile.SM_LogPile"), FTransform(FRotator(0.f, 40.f, 0.f), RoomPoint(R, -0.4f, 0.45f)), true);
				Mesh(TEXT("/Game/TownDecor/SM_Firewood.SM_Firewood"), FTransform(FRotator(0.f, 0.f, 0.f), RoomPoint(R, 0.f, 0.f) + FVector(0.f, 0.f, -2.f)), false);
				break;
			default: break;
			}
			++RoomIdx;
		}
		// mine timbers along the mine's passages: posts by the walls and a beam across, every 4 m
		for (const FRoom& R : GRooms)
		{
			if (R.Kind != ERoom::Mine || R.Node < 0) continue;
			for (const int32 t : GNodes[R.Node].Tun)
			{
				const FTunnel& T = GTun[t];
				const bool bFwd = T.A == R.Node;
				float Run = 0.f, Next = R.Rx + 300.f;
				for (int32 j = 1; j < T.P.Num(); ++j)
				{
					const int32 i = bFwd ? j : T.P.Num() - 1 - j, ip = bFwd ? j - 1 : T.P.Num() - j;
					Run += FVector::Dist(T.P[i], T.P[ip]);
					if (Run < Next) continue;
					if (Run > 3600.f) break;
					Next = Run + 400.f;
					const FVector2D Tg = XY(T.P[i] - T.P[ip]).GetSafeNormal(), Lt(-Tg.Y, Tg.X);
					const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Tg.Y, Tg.X));
					FVector Wa, Wb;
					if (!WallAlong(T.P[i] + FVector(0.f, 0.f, 120.f), Lt, 500.f, 30.f, Wa) || !WallAlong(T.P[i] + FVector(0.f, 0.f, 120.f), -Lt, 500.f, 30.f, Wb)) continue;
					Wa.Z = Wb.Z = T.P[i].Z;
					const float Span = FVector2D::Distance(XY(Wa), XY(Wb));
					Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(FRotator(0.f, Yaw, 0.f), Wa + FVector(0.f, 0.f, 165.f), FVector(0.24f, 0.24f, 3.4f)), true, TEXT("/Game/M_WoodV.M_WoodV"));
					Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(FRotator(0.f, Yaw, 0.f), Wb + FVector(0.f, 0.f, 165.f), FVector(0.24f, 0.24f, 3.4f)), true, TEXT("/Game/M_WoodV.M_WoodV"));
					Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(FRotator(0.f, Yaw, 0.f), 0.5f * (Wa + Wb) + FVector(0.f, 0.f, 345.f), FVector(0.26f, Span / 100.f + 0.1f, 0.26f)), false, TEXT("/Game/M_WoodH.M_WoodH"));
				}
				// rails down the middle of the first 30 m, with sleepers
				float Rr = 0.f;
				for (int32 j = 1; j < T.P.Num(); ++j)
				{
					const int32 i = bFwd ? j : T.P.Num() - 1 - j, ip = bFwd ? j - 1 : T.P.Num() - j;
					const FVector A = T.P[ip], B = T.P[i];
					Rr += FVector::Dist(A, B);
					if (Rr > 3000.f) break;
					const FVector2D Tg = XY(B - A).GetSafeNormal(), Lt(-Tg.Y, Tg.X);
					const FRotator Ro = (B - A).Rotation();
					const float L = FVector::Dist(A, B);
					for (const float X : { -55.f, 55.f })
						Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(Ro, 0.5f * (A + B) + V3(Lt * X, 9.f), FVector(L / 100.f + 0.02f, 0.06f, 0.08f)), false, TEXT("/Game/M_Metal.M_Metal"));
					for (float S2 = 0.f; S2 < L; S2 += 75.f)
						Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"), FTransform(Ro, A + (B - A) * (S2 / L) + FVector(0.f, 0.f, 2.f), FVector(0.16f, 1.5f, 0.06f)), false, TEXT("/Game/M_WoodH.M_WoodH"));
				}
			}
		}
		// the quest-ready spots (Content/Data/CaveSpots.csv): a room's kind, what goes there, and where (shares of the room's radii, along its
		// long way and across), snapped onto its floor and in from its walls; a chest row puts a chest there
		{
			TArray<FString> Lines;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data/CaveSpots.csv");
			if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no %s: no spots and no chests in the Deeps"), *Path);
			for (int32 n = 1; n < Lines.Num(); ++n)
			{
				FString L = Lines[n].TrimStartAndEnd();
				if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
				TArray<FString> C; L.ParseIntoArray(C, TEXT(","), false);
				if (C.Num() < 5) continue;
				const FString Room = C[0].TrimStartAndEnd(), Kind = C[1].TrimStartAndEnd().ToLower();
				const FRoom* R = nullptr;
				for (const FRoom& Q : GRooms) if (Room.Equals(RoomName(Q.Kind), ESearchCase::IgnoreCase)) R = &Q;
				if (!R) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP CaveSpots.csv line %d: no room called %s"), n + 1, *Room); continue; }
				FVector P = RoomPoint(*R, FCString::Atof(*C[2]), FCString::Atof(*C[3]));
				// (in from the wall: 1.2 m clear round it, toward the room's middle)
				for (int32 k = 0; k < 40; ++k)
				{
					const FVector Up = P + FVector(0.f, 0.f, 200.f);
					bool bClear = CaveField(Up) < -110.f;
					if (bClear) break;
					P += (R->C - P).GetSafeNormal2D() * 25.f;
				}
				P.Z = FloorUnder(P + FVector(0.f, 0.f, 200.f));
				FSpot Sp; Sp.Room = RoomName(R->Kind); Sp.Kind = Kind; Sp.At = P; Sp.Yaw = FMath::RadiansToDegrees(R->Yaw) + FCString::Atof(*C[4]); Sp.Note = C.Num() > 5 ? C[5].TrimStartAndEnd() : FString();
				GSpots.Add(Sp);
				if (Kind == TEXT("chest")) GChests.Add({ FTransform(FRotator(0.f, Sp.Yaw, 0.f), P - FVector(0.f, 0.f, 2.f)), R->C, int32(R - GRooms.GetData()) });
				UE_LOG(LogTemp, Log, TEXT("JEEBDEEP spot %s %s at %.0f %.0f %.0f yaw %.0f %s"), *Sp.Room, *Sp.Kind, P.X, P.Y, P.Z, Sp.Yaw, *Sp.Note);
			}
		}
		// (2026-12-02, the owner: crystals floating on the wall) seat each crystal: from its foot, look back along its axis (then down, then
		// every way level) for the rock's face and put the foot 10 cm into it, so the 12 cm the prism's foot already sinks hides the seam
		if (!GSealOff)
		{
			int32 Seated = 0, Lost = 0;
			for (FCrystal& Cr : GCrystals)
			{
				const FVector Tries[] = { -Cr.Up, FVector(0.f, 0.f, -1.f), FVector(1.f, 0.f, 0.f), FVector(-1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), FVector(0.f, -1.f, 0.f), FVector(0.f, 0.f, 1.f) };
				float BestD = 1.0e9f; FVector BestAt = Cr.At;
				if (CaveField(Cr.At) > 0.f) BestD = 0.f;   // (already in the rock: seated)
				else for (const FVector& D : Tries)
					for (float S = 0.f; S < FMath::Min(BestD, 260.f); S += 5.f)
						if (CaveField(Cr.At + D * S) > 0.f) { BestD = S; BestAt = Cr.At + D * (S + 10.f); break; }
				if (BestD > 1.0e8f) { ++Lost; Cr.Size = 0.f; continue; }   // (nothing near to stand on: left out)
				if (BestD > 0.f) { Cr.At = BestAt; ++Seated; }
			}
			GCrystals.RemoveAll([](const FCrystal& C) { return C.Size <= 0.f; });
			UE_LOG(LogTemp, Log, TEXT("JEEBDEEP crystals seated: %d moved onto the rock, %d with no rock near left out"), Seated, Lost);
		}
		// (2026-12-08, AAA cave pass) drips: from the tip of every stalactite in the rooms, and from the roof every 30 m or so along the passages;
		// lit when a torch or candle is within 7 m (only those are ever shown falling; every one wets the rock round it)
		{
			GDrips.Reset();
			auto LitNear = [&](const FVector& P) { for (const FLightSrc& L : GLights) if (L.bFlicker && FVector::DistSquared(L.At, P) < FMath::Square(700.f)) return true; return false; };
			auto AddDrip = [&](const FVector& Top)
			{
				const float Fz = FloorUnder(Top - FVector(0.f, 0.f, 30.f));
				if (Top.Z - Fz < 150.f || Top.Z - Fz > 1400.f) return;
				GDrips.Add({ Top, Fz, LitNear(FVector(Top.X, Top.Y, 0.5f * (Top.Z + Fz))) });
			};
			for (const FSolid& S : GSolids) if (S.T == 2) { const FVector Below = S.C - FVector(0.f, 0.f, S.R.Z + 150.f); if (CaveField(Below) < -20.f) AddDrip(FVector(Below.X, Below.Y, RoofOver(Below) + 2.f)); }   // (from the stalactite's real tip)
			FRandomStream Rd(5150);
			for (const FTunnel& T : GTun)
			{
				float Run = 0.f, Next = Rd.FRandRange(600.f, 2400.f);
				for (int32 i = 1; i < T.P.Num(); ++i)
				{
					Run += FVector::Dist(T.P[i], T.P[i - 1]);
					if (Run < Next) continue;
					Next = Run + Rd.FRandRange(2000.f, 4200.f);
					const FVector2D Tg = XY(T.P[i] - T.P[i - 1]).GetSafeNormal();
					const FVector P = T.P[i] + V3(FVector2D(-Tg.Y, Tg.X) * Rd.FRandRange(-0.5f, 0.5f) * T.W, 200.f);
					if (CaveField(P) > -40.f) continue;
					AddDrip(FVector(P.X, P.Y, RoofOver(P) + 2.f));
				}
			}
		}
		// (2026-12-08, AAA cave pass, the brief: "a few hanging roots and stalactites near the mouths") along the first 18 m of each mouth's
		// passage: small stalactites at the roof's sides, and in the first 9 m, where the hill's soil is near over the roof, roots hanging through
		{
			GHangs.Reset();
			for (int32 m = 0; m < GMouths.Num(); ++m)
			{
				const FMouth& M = GMouths[m];
				const FTunnel* Tm = nullptr;
				for (const FTunnel& T : GTun) if (T.Kind == 2 && M.Node >= 0 && (T.A == M.Node || T.B == M.Node)) { Tm = &T; break; }
				if (!Tm || Tm->P.Num() < 3) continue;
				TArray<FVector> P = Tm->P;
				if (FVector::DistSquared(P.Last(), M.At) < FVector::DistSquared(P[0], M.At)) Algo::Reverse(P);
				FRandomStream Rhs(8800 + m * 131);
				float Run = 0.f, NextS = Rhs.FRandRange(120.f, 260.f), NextR = Rhs.FRandRange(100.f, 220.f);
				for (int32 i = 1; i < P.Num() && Run < 1800.f; ++i)
				{
					const float Sl = FVector::Dist(P[i], P[i - 1]);
					const FVector2D Tg = XY(P[i] - P[i - 1]).GetSafeNormal(), Lt(-Tg.Y, Tg.X);
					for (float s = 0.f; s < Sl; s += 25.f)
					{
						const float At = Run + s;
						if (At > 1800.f) break;
						const FVector C = FMath::Lerp(P[i - 1], P[i], s / Sl);
						const bool bStal = At >= NextS, bRoot = At >= NextR && At < 900.f;
						if (!bStal && !bRoot) continue;
						const float Side = Rhs.FRandRange(0.2f, 0.85f) * (Rhs.FRand() < 0.5f ? -1.f : 1.f);
						const FVector Q = C + V3(Lt * Side * Tm->W, 220.f);
						if (bStal) NextS = At + Rhs.FRandRange(110.f, 260.f);
						if (bRoot) NextR = At + Rhs.FRandRange(90.f, 200.f);
						if (CaveField(Q) > -30.f) continue;
						const float Roof = RoofOver(Q);
						if (Roof - C.Z > 900.f) continue;
						const FVector Top(Q.X, Q.Y, Roof + 4.f);
						if (bStal)
						{
							const float Len = Rhs.FRandRange(30.f, 70.f) + 70.f * FMath::Abs(Side) * Rhs.FRand();
							if (Roof - Len - C.Z > 260.f) GHangs.Add({ Top, Len, float(Rhs.FRandRange(0.14f, 0.22f) * Len + 4.f), 0, Rhs.GetUnsignedInt() });
						}
						else if (H(Q.X, Q.Y) - Roof < 450.f)
							for (int32 n = Rhs.RandRange(3, 7); n > 0; --n)
							{
								// (each strand from the roof right over it, a few cm into the rock: the roof is never flat)
								const FVector Qs = Q + FVector(Rhs.FRandRange(-45.f, 45.f), Rhs.FRandRange(-45.f, 45.f), 0.f);
								const float Ln = Rhs.FRandRange(35.f, 190.f), Rd = Rhs.FRandRange(1.2f, 3.6f);
								const uint32 Sd = Rhs.GetUnsignedInt();
								if (CaveField(Qs) > -30.f) continue;
								const float Rs = RoofOver(Qs);
								if (Rs - Ln - C.Z < 230.f) continue;
								GHangs.Add({ FVector(Qs.X, Qs.Y, Rs + 6.f), Ln, Rd, 1, Sd });
							}
					}
					Run += Sl;
				}
			}
			int32 NLit = 0; for (const FDrip& D : GDrips) NLit += D.bLit ? 1 : 0;
			UE_LOG(LogTemp, Log, TEXT("JEEBDEEP looks: %d drips (%d lit), %d stalactites and %d roots by the mouths"), GDrips.Num(), NLit,
				GHangs.FilterByPredicate([](const FHang& Hh) { return Hh.Kind == 0; }).Num(), GHangs.FilterByPredicate([](const FHang& Hh) { return Hh.Kind == 1; }).Num());
			// (test pictures: an eye 3 m from each of the first few lit drips, looking at it)
			int32 Eyes = 0;
			for (const FDrip& D : GDrips)
			{
				if (!D.bLit || Eyes >= 4) continue;
				for (int32 k = 0; k < 8; ++k)
				{
					const FVector2D Dd = Dir(k * PI / 4.f);
					const FVector E(D.Top.X - Dd.X * 300.f, D.Top.Y - Dd.Y * 300.f, D.FloorZ + 170.f);
					if (CaveField(E) > -60.f) continue;
					const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(0.5f * (D.Top.Z + D.FloorZ) - E.Z, 300.f));
					UE_LOG(LogTemp, Log, TEXT("JEEBDEEP drip eye %.0f_%.0f_A%.0f_%.0f_%.0f_0 (fall %.1f m)"), E.X, E.Y, E.Z, FMath::RadiansToDegrees(FMath::Atan2(Dd.Y, Dd.X)), Pitch, (D.Top.Z - D.FloorZ) / 100.f);
					++Eyes;
					break;
				}
			}
			// (and the stalactites and roots at each mouth)
			for (const FMouth& M : GMouths)
			{
				const FVector2D In = M.D;
				const FVector E = M.At + V3(In * 150.f, 170.f);
				UE_LOG(LogTemp, Log, TEXT("JEEBDEEP hang eye %s %.0f_%.0f_A%.0f_%.0f_25_0"), *M.Name, E.X, E.Y, E.Z, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP things:%d wall torches, %d lights in all, %d props, %d crystals, %d spots (%d chests); passages %d m, %d m of them lit (%.0f%%)"),
			GTorches.Num(), GLights.Num(), GProps.Num(), GCrystals.Num(), GSpots.Num(), GChests.Num(), AllLen, LitLen, 100.f * LitLen / FMath::Max(AllLen, 1));
	}

	// lumps, cones and pillars of rock in the rooms
	void AddSolids()
	{
		GSolids.Reset();
		auto Add = [&](uint8 T, const FVector& C, const FVector& R)
		{
			// (2026-11-28: never in a passage's way: the walk test stuck on a cone where a ramp leaves the Great cavern)
			const float Keep = FMath::Max(R.X, R.Y) + 180.f;
			if (T != 3) for (const FTunnel& Tn : GTun)
				for (int32 i = 0; i + 1 < Tn.P.Num(); ++i)
				{
					const FVector A = Tn.P[i], B = Tn.P[i + 1];
					if (FMath::Min(A.Z, B.Z) - 300.f > C.Z + R.Z + 100.f || FMath::Max(A.Z, B.Z) + Tn.Ht < C.Z - R.Z - 100.f) continue;
					if (FMath::PointDistToSegment(FVector(C.X, C.Y, 0.f), FVector(A.X, A.Y, 0.f), FVector(B.X, B.Y, 0.f)) < Tn.W + Keep) return;
				}
			FSolid S; S.T = T; S.C = C; S.R = R;
			const float Rm = FMath::Max3(R.X, R.Y, R.Z) + 120.f;
			S.Box = T == 3 ? FBox(C - FVector(R.X + 150.f, R.X + 150.f, 300.f), C + FVector(R.X + 150.f, R.X + 150.f, 2500.f)) : FBox(C - FVector(Rm), C + FVector(Rm));
			GSolids.Add(S);
		};
		for (int32 r = 0; r < GRooms.Num(); ++r)
		{
			const FRoom& R = GRooms[r];
			FRandomStream S(3300 + r * 53);
			const bool bCones = R.Kind == ERoom::Great || R.Kind == ERoom::Lake || R.Kind == ERoom::Crystal || R.Kind == ERoom::Collapsed || R.Kind == ERoom::Lair || R.Kind == ERoom::Mushroom;
			if (bCones)
			{
				const int32 N = R.Kind == ERoom::Great ? 14 : 8;
				for (int32 k = 0; k < N; ++k)
				{
					const float A = S.FRandRange(0.f, 2.f * PI), F = S.FRandRange(0.55f, 0.92f);
					const FVector P = RoomPoint(R, F * FMath::Cos(A), F * FMath::Sin(A));
					const float Hh = S.FRandRange(90.f, 0.32f * R.Ht);
					// (no thinner than 1.5 grid cells at the base: thinner cones broke up into flakes, 2026-12-06 polish)
					const FVector Mid(P.X, P.Y, R.C.Z + 0.4f * R.Ht);
					if (k & 1) Add(1, FVector(P.X, P.Y, FloorUnder(Mid) - 20.f), FVector(FMath::Max(Hh * S.FRandRange(0.22f, 0.34f), 1.5f * VS), 0.f, Hh));
					else Add(2, FVector(P.X, P.Y, RoofOver(Mid) + 20.f), FVector(FMath::Max(Hh * S.FRandRange(0.18f, 0.28f), 1.5f * VS), 0.f, Hh * 0.8f));
				}
			}
			if (R.Kind == ERoom::Collapsed)
			{
				// (a fall of rock heaped against one side, and a broken column)
				for (int32 k = 0; k < 22; ++k)
				{
					const float U = S.FRandRange(0.15f, 0.85f), V = S.FRandRange(-0.75f, 0.1f);
					const FVector P = RoomPoint(R, U, V) + FVector(0.f, 0.f, S.FRandRange(-60.f, 80.f) * (1.f - U));
					const float Rr = S.FRandRange(70.f, 260.f) * (1.2f - 0.5f * U);
					Add(0, P, FVector(Rr * S.FRandRange(0.9f, 1.4f), Rr * S.FRandRange(0.9f, 1.4f), Rr * S.FRandRange(0.6f, 0.9f)));
				}
				Add(3, RoomPoint(R, -0.45f, 0.4f) - FVector(0.f, 0.f, 50.f), FVector(150.f, 0.f, 0.f));
			}
			if (R.Kind == ERoom::Shrine)
				for (int32 k = 0; k < 6; ++k)
				{
					const float U = (k % 3 - 1) * 0.55f, V = (k < 3 ? -1.f : 1.f) * 0.5f;
					Add(3, RoomPoint(R, U, V) - FVector(0.f, 0.f, 50.f), FVector(85.f, 0.f, 0.f));
				}
		}
	}

	void BuildGrid()
	{
		GSegs.Reset(); GGrid.Reset(); GAll = FBox(ForceInit);
		for (const FTunnel& T : GTun)
			for (int32 i = 0; i + 1 < T.P.Num(); ++i)
			{
				FSeg S; S.A = T.P[i]; S.B = T.P[i + 1]; S.W = T.W; S.Ht = T.Ht;
				const int32 I = GSegs.Add(S);
				FBox B(ForceInit); B += S.A; B += S.B;
				B.Min -= FVector(S.W + 360.f, S.W + 360.f, 360.f); B.Max += FVector(S.W + 360.f, S.W + 360.f, S.Ht + 360.f);
				GAll += B;
				const FIntVector C0 = CellOf(B.Min), C1 = CellOf(B.Max);
				for (int32 x = C0.X; x <= C1.X; ++x) for (int32 y = C0.Y; y <= C1.Y; ++y) for (int32 z = C0.Z; z <= C1.Z; ++z) GGrid.FindOrAdd(FIntVector(x, y, z)).Add(I);
			}
		for (FRoom& R : GRooms)
		{
			const float M = FMath::Max(R.Rx, R.Ry) + 450.f;
			R.Box = FBox(R.C - FVector(M, M, R.Basin + 450.f), R.C + FVector(M, M, R.Ht + 450.f));
			GAll += R.Box;
		}
		for (const FMouth& M : GMouths) GAll += M.Box;
	}

	bool Build(const FCtx& Cx)
	{
		GMouths.Reset(); GRooms.Reset(); GTun.Reset(); GNodes.Reset(); GHelix.Reset();
		const float Top = JeebOpen::SilverTop;
		// ---- the mouths
		FindCliff(Cx, GMouths);
		FindRoadMouth(Cx, GMouths);
		{
			// the foot: by the road just before the climb begins, the hill rising behind
			const FVector2D F = (*Cx.Road)[0];
			const float Rf = FVector2D::Distance(F, Cx.Mid);
			FMouth M;
			const bool bOk = FindSlopeMouth(Cx, FBox2D(F - FVector2D(6000.f, 6000.f), F + FVector2D(6000.f, 6000.f)), 200.f,
				[&](const FVector2D& P, float) { const float Rd = RoadDist(P); return Rd > 1000.f && Rd < 4500.f && FVector2D::Distance(P, Cx.Mid) > Rf - 2500.f && InSilverPatch(P) && JeebWorld::WaterEdge(P.X, P.Y) > 1500.f; },
				[&](const FVector2D& P, const FVector2D& D, float, float Hl) { return -Hl - 0.4f * float(FVector2D::Distance(P, F)) + 300.f * FVector2D::DotProduct(D, (Cx.Mid - P).GetSafeNormal()); }, M);
			if (bOk) { M.Kind = 3; M.Name = TEXT("Foot Mouth"); M.Lip = 60.f; M.Below = 320.f; FinishMouth(M); GMouths.Add(M); UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mouth %s: %.0f %.0f floor %.1f m, frame %.1f m, %.0f m from the road's start"), *M.Name, M.At.X, M.At.Y, M.At.Z / 100.f, M.HoodLen / 100.f, FVector2D::Distance(XY(M.At), F) / 100.f); }
			else UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no foot mouth near the road's start %.0f %.0f"), F.X, F.Y);
		}
		{
			// the summit: in a slope rising from the village's edge (the knolls on the rim), clear of the streets and the houses
			FMouth M;
			const bool bOk = FindSlopeMouth(Cx, FBox2D(Cx.Mid - FVector2D(16000.f, 16000.f), Cx.Mid + FVector2D(16000.f, 16000.f)), 150.f,
				[&](const FVector2D& P, float F)
				{
					if (F < Top - 4000.f || F > Top - 300.f || JeebSilver::StreetClearance(P.X, P.Y) < 700.f || JeebTerrain::PathClearance(P.X, P.Y) < 900.f || JeebOpen::SilverOnPad(P.X, P.Y, 800.f)) return false;   // (2026-11-28: the dome has no knolls; the mouth sits in its shoulder just below the village)
					for (const JeebSilver::FPlot& Pl : JeebSilver::Plots()) if (FVector2D::Distance(P, Pl.Centre) < Pl.Reach * 0.5f + 900.f) return false;
					return true;
				},
				[&](const FVector2D& P, const FVector2D&, float F, float Hl) { return -Hl - 0.5f * FMath::Abs(F - Top) - 0.2f * float(FVector2D::Distance(P, Cx.Mid)); }, M);
			if (bOk) { M.Kind = 0; M.Name = TEXT("Summit Mouth"); M.Lip = 60.f; M.Below = 320.f; FinishMouth(M); GMouths.Add(M); UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mouth %s: %.0f %.0f floor %.1f m (village %.1f), frame %.1f m, %.0f m from the middle"), *M.Name, M.At.X, M.At.Y, M.At.Z / 100.f, Top / 100.f, M.HoodLen / 100.f, FVector2D::Distance(XY(M.At), Cx.Mid) / 100.f); }
			else UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no summit mouth"));
		}
		const FMouth* Foot = GMouths.FindByPredicate([](const FMouth& M) { return M.Kind == 3; });
		float Zmid = 0.f; int32 Nmid = 0;
		for (const FMouth& M : GMouths) if (M.Kind == 1 || M.Kind == 2) { Zmid += M.At.Z; ++Nmid; }
		if (!Foot || Nmid == 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP not enough mouths (foot %d, middle %d): no Deeps"), Foot ? 1 : 0, Nmid); return false; }
		Zmid /= Nmid;
		GLevels[0] = Foot->At.Z + 50.f; GLevels[2] = Zmid; GLevels[1] = 0.5f * (GLevels[0] + GLevels[2]); GLevels[4] = Top - 2600.f; GLevels[3] = 0.5f * (GLevels[2] + GLevels[4]);
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP levels %.1f %.1f %.1f %.1f %.1f m"), GLevels[0] / 100.f, GLevels[1] / 100.f, GLevels[2] / 100.f, GLevels[3] / 100.f, GLevels[4] / 100.f);

		// ---- the levels' grid points
		constexpr int32 NL = 5;
		const float RMax[NL] = { 21500.f, 19000.f, 16500.f, 13500.f, 10500.f };   // (the 230 m peak, 2026-11-28; were 175 to 85 m)
		TArray<TMap<FIntPoint, int32>> GridOf; GridOf.SetNum(NL);
		for (int32 k = 0; k < NL; ++k)
		{
			const float Th = 0.61f * k + 0.2f;
			const FVector2D Ax = Dir(Th), Ay = Dir(Th + 0.5f * PI);
			const int32 N = FMath::CeilToInt(RMax[k] / Spacing);
			for (int32 i = -N; i <= N; ++i)
				for (int32 j = -N; j <= N; ++j)
				{
					const uint32 Hs = uint32(k * 7919 + (i + 50) * 104729 + (j + 50) * 1299709);
					const FVector2D P = Cx.Mid + Ax * (i * Spacing + (Hash01(Hs, 1) - 0.5f) * 1100.f) + Ay * (j * Spacing + (Hash01(Hs, 2) - 0.5f) * 1100.f);
					if (FVector2D::Distance(P, Cx.Mid) > RMax[k]) continue;
					const float Z = GLevels[k] + (Hash01(Hs, 3) - 0.5f) * 260.f;
					if (!NodeOk(P, Z, 600.f, 900.f)) continue;
					FNode Nd; Nd.P = V3(P, Z); Nd.Level = k;
					GridOf[k].Add(FIntPoint(i, j), GNodes.Add(Nd));
				}
		}
		TArray<bool> Gone; Gone.Init(false, GNodes.Num());
		auto Exclude = [&](const FVector2D& C, int32 Level, int32 Keep, float R)
		{
			for (int32 n = 0; n < GNodes.Num(); ++n) if (n != Keep && GNodes[n].Level == Level && FVector2D::Distance(XY(GNodes[n].P), C) < R) { if (n < Gone.Num()) Gone[n] = true; }
		};
		TArray<TPair<int32, int32>> Must;   // node pairs that must be joined (with the path given in MustPath)
		TArray<TArray<FVector>> MustPath;
		TArray<uint8> MustKind;
		auto Nearest = [&](const FVector& P, int32 Level, float MinD, float MaxGrade) -> int32
		{
			int32 Best = -1; float Bd = 1.0e18f;
			for (int32 n = 0; n < GNodes.Num(); ++n)
			{
				if (GNodes[n].Level != Level || GNodes[n].bHelix || GNodes[n].Mouth >= 0 || (n < Gone.Num() && Gone[n])) continue;
				const float D = FVector2D::Distance(XY(GNodes[n].P), XY(P));
				if (D < MinD || FMath::Abs(GNodes[n].P.Z - P.Z) > MaxGrade * D) continue;
				if (D < Bd) { Bd = D; Best = n; }
			}
			return Best;
		};
		// ---- the spirals between the levels: two between each pair, round a pillar beside a grid point of the lower level
		for (int32 k = 0; k + 1 < NL; ++k)
		{
			int32 Made = 0;
			TArray<int32> Cands;
			for (const TPair<FIntPoint, int32>& G : GridOf[k]) Cands.Add(G.Value);
			Cands.Sort([&](int32 A, int32 B) { return Hash01(A * 31 + k) < Hash01(B * 31 + k); });
			for (const int32 n : Cands)
			{
				if (Made >= 2 || Gone[n] || GNodes[n].bHelix) continue;
				bool bFar = true;
				for (const FHelix& O : GHelix) bFar &= FVector2D::Distance(O.C, XY(GNodes[n].P)) > 5000.f;
				for (const FMouth& M : GMouths) bFar &= FVector2D::Distance(XY(M.At), XY(GNodes[n].P)) > 3500.f;
				if (!bFar) continue;
				for (int32 q = 0; q < 4; ++q)
				{
					const float Aout = 0.61f * k + 0.2f + q * 0.5f * PI;
					const FVector2D C = XY(GNodes[n].P) + Dir(Aout) * Rh;
					FHelix Hx = MakeHelix(C, GNodes[n].P.Z, Aout + PI, GLevels[k + 1], 0.f);
					// (the top's way out: toward the nearest point of the level above beyond the spiral)
					int32 Up = -1; float Bd = 1.0e18f;
					for (const TPair<FIntPoint, int32>& G : GridOf[k + 1])
					{
						const float D = FVector2D::Distance(XY(GNodes[G.Value].P), C);
						if (D > 2600.f && D < Bd && !Gone[G.Value]) { Bd = D; Up = G.Value; }
					}
					if (Up < 0) continue;
					const FVector2D Tu = XY(GNodes[Up].P) - C;
					Hx = MakeHelix(C, GNodes[n].P.Z, Aout + PI, GLevels[k + 1], FMath::Atan2(Tu.Y, Tu.X));
					if (!HelixOk(Hx)) continue;
					Exclude(C, k, n, 2400.f); Exclude(C, k + 1, -1, 2400.f);
					if (Gone[Up]) continue;
					FNode Port; Port.P = V3(C + Dir(Hx.A0 + Hx.Sweep) * Rh, GLevels[k + 1]); Port.Level = k + 1; Port.bHelix = true;
					const int32 Pi = GNodes.Add(Port); Gone.Add(false);
					GNodes[n].bHelix = true;
					Hx.Lo = n; Hx.Hi = Pi;
					GHelix.Add(Hx);
					TArray<FVector> Pts; HelixPoints(Hx, Pts);
					Must.Add({ n, Pi }); MustPath.Add(Pts); MustKind.Add(1);
					TArray<FVector> Out; Out.Add(Port.P); Out.Add(V3(XY(Port.P) + (XY(GNodes[Up].P) - XY(Port.P)).GetSafeNormal() * 300.f, Port.P.Z));
					Bowed(Out.Last(), GNodes[Up].P, 0.f, Out); Out.RemoveAt(2);
					Must.Add({ Pi, Up }); MustPath.Add(Out); MustKind.Add(0);
					++Made;
					UE_LOG(LogTemp, Log, TEXT("JEEBDEEP spiral %d-%d at %.0f %.0f: %.1f to %.1f m, %.2f turns"), k, k + 1, C.X, C.Y, Hx.Z0 / 100.f, Hx.Z1 / 100.f, Hx.Sweep / (2.f * PI));
					break;
				}
			}
			if (Made < 2) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP only %d spirals from level %d up (of %d points there)"), Made, k, Cands.Num());
		}
		// ---- the mouths' passages: in level through the frame, then on to the nearest point of their level (the summit: a spiral down)
		for (int32 m = 0; m < GMouths.Num(); ++m)
		{
			FMouth& M = GMouths[m];
			FNode Mn; Mn.P = M.At; Mn.Level = -1; Mn.Mouth = m;
			M.Node = GNodes.Add(Mn); Gone.Add(false);
			TArray<FVector> Pts;
			const float Ain = M.HoodLen + 300.f;
			for (float A = -M.Lip - 40.f; A < Ain; A += 250.f) Pts.Add(V3(XY(M.At) + M.D * A, M.At.Z));
			Pts.Add(V3(XY(M.At) + M.D * Ain, M.At.Z));
			if (M.Kind == 0)
			{
				// (in and down a straight ramp, then a spiral down to the highest level it can reach)
				bool bDone = false;
				const int32 Skip = Pts.Num();
				for (int32 Lv = 4; Lv >= 2 && !bDone; --Lv)
					for (float Run = 0.f; Run <= 4500.f && !bDone; Run += 500.f)
					{
						TArray<FVector> P2 = Pts;
						for (float A = 300.f; A <= Run; A += 300.f) P2.Add(V3(XY(M.At) + M.D * (Ain + A), M.At.Z - Grade * A));
						const FVector S0 = P2.Last();
						if (S0.Z < GLevels[Lv] + 600.f) continue;
						const FVector2D C = XY(S0) + M.D * Rh;
						const int32 To = Nearest(V3(C, GLevels[Lv]), Lv, 2800.f, 0.25f);
						if (To < 0) continue;
						const FVector2D Tu = XY(GNodes[To].P) - C;
						const FHelix Hx = MakeHelix(C, S0.Z, FMath::Atan2(-M.D.Y, -M.D.X), GLevels[Lv], FMath::Atan2(Tu.Y, Tu.X));
						TArray<FVector> Hp; HelixPoints(Hx, Hp);
						if (PathCover(P2, 530.f, 260.f, Skip) < NeedCover || PathCover(Hp, 530.f, 260.f, 0) < NeedCover) continue;
						Hp.RemoveAt(0);
						P2.Append(Hp);
						Pts = MoveTemp(P2);
						Exclude(C, Lv, -1, 2400.f);
						FNode Port; Port.P = Pts.Last(); Port.Level = Lv; Port.bHelix = true;
						const int32 Pi = GNodes.Add(Port); Gone.Add(false);
						GHelix.Add(Hx);
						Must.Add({ M.Node, Pi }); MustPath.Add(Pts); MustKind.Add(2);
						int32 To2 = Nearest(Port.P, Lv, 1500.f, 0.25f);
						if (To2 < 0) To2 = Nearest(Port.P, Lv, 600.f, 0.5f);   // (the 230 m peak, 2026-11-28: the port can stand where no point of its level is near and gentle; a steeper join beats a dead end)
						if (To2 < 0) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP the summit spiral's foot joins nothing"));
						if (To2 >= 0) { TArray<FVector> Out; Bowed(Port.P, GNodes[To2].P, 0.f, Out); Must.Add({ Pi, To2 }); MustPath.Add(Out); MustKind.Add(0); }
						UE_LOG(LogTemp, Log, TEXT("JEEBDEEP summit way down: a %.0f m ramp, then a spiral at %.0f %.0f from %.1f to %.1f m (level %d), %.2f turns"), Run / 100.f, C.X, C.Y, Hx.Z0 / 100.f, Hx.Z1 / 100.f, Lv, Hx.Sweep / (2.f * PI));
						bDone = true;
					}
				if (!bDone) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP the summit mouth found no room for its spiral"));
				continue;
			}
			const int32 Lv = M.Kind == 3 ? 0 : 2;
			int32 To = Nearest(Pts.Last(), Lv, 1200.f, 0.2f);
			if (To < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP %s: no point of level %d near"), *M.Name, Lv); continue; }
			TArray<FVector> Rest;
			Bowed(Pts.Last(), GNodes[To].P, 0.12f * ((m & 1) ? 1.f : -1.f), Rest);
			// (2026-12-02, the owner: a cliff mouth blocked a few metres in) the nearest point could lie along the cliff, and the way to it ran out
			// through the cliff's face (17 m of open air over its roof). Try the points of the level by distance, and a few bends, for a way the
			// rock covers; the best covered if none is fully
			{
				float BestCover = PathCover(Rest, 530.f, 260.f, 2);
				if (BestCover < NeedCover)
				{
					TArray<int32> Cand;
					for (int32 n = 0; n < GNodes.Num(); ++n)
					{
						if (GNodes[n].Level != Lv || GNodes[n].bHelix || GNodes[n].Mouth >= 0 || (n < Gone.Num() && Gone[n])) continue;
						const float D = FVector2D::Distance(XY(GNodes[n].P), XY(Pts.Last()));
						if (D >= 1200.f && D < 16000.f && FMath::Abs(GNodes[n].P.Z - Pts.Last().Z) <= 0.2f * D) Cand.Add(n);
					}
					Cand.Sort([&](int32 A, int32 B) { return FVector2D::Distance(XY(GNodes[A].P), XY(Pts.Last())) < FVector2D::Distance(XY(GNodes[B].P), XY(Pts.Last())); });
					const float Old = BestCover;
					for (const int32 n : Cand)
					{
						for (const float Bow : { 0.f, 0.12f, -0.12f, 0.3f, -0.3f })
						{
							TArray<FVector> Try; Bowed(Pts.Last(), GNodes[n].P, Bow, Try);
							const float Cv = PathCover(Try, 530.f, 260.f, 2);
							if (Cv > BestCover) { BestCover = Cv; To = n; Rest = MoveTemp(Try); }
							if (BestCover >= NeedCover) break;
						}
						if (BestCover >= NeedCover) break;
					}
					UE_LOG(LogTemp, Log, TEXT("JEEBDEEP %s: its way in had %.1f m of rock over it at the least; now %.1f m (to %.0f %.0f)"), *M.Name, Old / 100.f, BestCover / 100.f, GNodes[To].P.X, GNodes[To].P.Y);
				}
			}
			Rest.RemoveAt(0);
			Pts.Append(Rest);
			Must.Add({ M.Node, To }); MustPath.Add(Pts); MustKind.Add(2);
		}
		// ---- the maze on each level: a random depth-first walk over the grid (a perfect maze), then a few loops
		auto EdgeOk = [&](int32 A, int32 B) -> bool
		{
			const FVector Pa = GNodes[A].P, Pb = GNodes[B].P;
			for (const FHelix& Hx : GHelix)
			{
				const FVector2D C = Hx.C;
				const FVector2D Ab = XY(Pb) - XY(Pa);
				for (float T = 0.f; T <= 1.f; T += 0.05f)
				{
					const FVector2D Q = XY(Pa) + Ab * T;
					if (FVector2D::Distance(Q, C) >= 1900.f) continue;
					if ((Hx.Lo == A && T < 0.25f) || (Hx.Lo == B && T > 0.75f)) continue;
					if (FMath::Abs(FMath::Lerp(Pa.Z, Pb.Z, T) - FMath::Clamp(FMath::Lerp(Pa.Z, Pb.Z, T), FMath::Min(Hx.Z0, Hx.Z1) - 900.f, FMath::Max(Hx.Z0, Hx.Z1) + 900.f)) > 0.f) continue;
					return false;
				}
			}
			TArray<FVector> P; Bowed(Pa, Pb, 0.f, P);
			return PathCover(P, 560.f, 270.f, 0) >= NeedCover;
		};
		TArray<TArray<int32>> Cand; Cand.SetNum(GNodes.Num());
		for (int32 k = 0; k < NL; ++k)
			for (const TPair<FIntPoint, int32>& G : GridOf[k])
			{
				if (Gone[G.Value]) continue;
				for (const FIntPoint Dn : { FIntPoint(1, 0), FIntPoint(0, 1) })
					if (const int32* O = GridOf[k].Find(G.Key + Dn))
						if (!Gone[*O] && EdgeOk(G.Value, *O)) { Cand[G.Value].Add(*O); Cand[*O].Add(G.Value); }
			}
		TSet<uint64> Joined;
		auto Key = [](int32 A, int32 B) { return (uint64(FMath::Min(A, B)) << 32) | uint64(FMath::Max(A, B)); };
		TArray<bool> Seen; Seen.Init(false, GNodes.Num());
		FRandomStream Rs(4471);
		TArray<TPair<int32, int32>> TreeEdges;
		auto Walk = [&](int32 Root)
		{
			if (Seen[Root]) return;
			TArray<int32> Stack; Stack.Add(Root); Seen[Root] = true;
			while (Stack.Num())
			{
				const int32 Cur = Stack.Last();
				TArray<int32> Free;
				for (const int32 O : Cand[Cur]) if (!Seen[O]) Free.Add(O);
				if (Free.Num() == 0) { Stack.Pop(); continue; }
				const int32 Nx = Free[Rs.RandRange(0, Free.Num() - 1)];
				Seen[Nx] = true; Stack.Add(Nx);
				TreeEdges.Add({ Cur, Nx }); Joined.Add(Key(Cur, Nx));
			}
		};
		for (const TPair<int32, int32>& Mp : Must) { if (Mp.Key < Cand.Num()) Walk(Mp.Key); if (Mp.Value < Cand.Num()) Walk(Mp.Value); }
		// (2026-12-09, agent terrain: a piece of a level's grid with no mouth or spiral foot on it was never walked: with the cliff's ends
		// reshaped that was 90 points of level 1 and both its rooms. Every piece of three points or more gets its maze; the joining below ties it in.)
		for (int32 k = 0; k < NL; ++k)
		{
			TArray<int32> Order; for (const TPair<FIntPoint, int32>& G : GridOf[k]) Order.Add(G.Value);
			Order.Sort();
			for (const int32 n : Order)
			{
				if (Seen[n] || Gone[n] || Cand[n].Num() == 0) continue;
				int32 Size = 0; { TSet<int32> In; TArray<int32> Q; Q.Add(n); In.Add(n); while (Q.Num()) { const int32 C = Q.Pop(); ++Size; for (const int32 O : Cand[C]) if (!In.Contains(O)) { In.Add(O); Q.Add(O); } } }
				if (Size >= 3) Walk(n);
			}
		}
		// (loops: about one grid edge in seven not in the tree)
		TArray<TPair<int32, int32>> Loops;
		for (int32 a = 0; a < Cand.Num(); ++a)
			for (const int32 b : Cand[a])
				if (a < b && Seen[a] && !Joined.Contains(Key(a, b)) && Hash01(a * 977 + b, 77) < 0.15f) { Loops.Add({ a, b }); Joined.Add(Key(a, b)); }
		// ---- the passages
		for (int32 i = 0; i < Must.Num(); ++i)
		{
			const uint8 Kd = MustKind[i];
			const int32 T = AddTunnel(MoveTemp(MustPath[i]), Must[i].Key, Must[i].Value, Kd, Kd == 0 ? 250.f : 260.f, Kd == 0 ? 520.f : 530.f);
			(void)T;
		}
		int32 Dropped = 0;
		auto Edge = [&](int32 A, int32 B, bool bLoop)
		{
			const float Bow = (Hash01(A * 31 + B, 5) - 0.5f) * 0.5f;
			const float W = 225.f + 45.f * Hash01(A + B * 13, 6), Ht = 470.f + 90.f * Hash01(A * 7 + B, 8);
			TArray<FVector> P; Bowed(GNodes[A].P, GNodes[B].P, Bow, P);
			if (PathCover(P, Ht + 40.f, W, 0) < NeedCover) { P.Reset(); Bowed(GNodes[A].P, GNodes[B].P, 0.f, P); }
			if (bLoop && PathCover(P, Ht + 40.f, W, 0) < NeedCover) { ++Dropped; return; }
			AddTunnel(MoveTemp(P), A, B, 0, W, Ht);
		};
		for (const TPair<int32, int32>& E : TreeEdges) Edge(E.Key, E.Value, false);
		for (const TPair<int32, int32>& E : Loops) Edge(E.Key, E.Value, true);
		// (the 230 m peak, 2026-11-28: a level's grid can fall apart into pieces where the rock is thin, leaving a mouth cut off; join every
		// piece that holds a mouth to the foot mouth's piece by the nearest pair of points on one level, until all five mouths meet)
		{
			const FMouth* FootM = GMouths.FindByPredicate([](const FMouth& M) { return M.Kind == 3; });
			TArray<bool> NoJoin; NoJoin.Init(false, GNodes.Num());   // (pieces that found no pair: left out, the others still tried)
			for (int32 Pass = 0; Pass < 40 && FootM; ++Pass)
			{
				TArray<int32> Comp; Comp.Init(-1, GNodes.Num());
				{
					TArray<int32> Q; Q.Add(FootM->Node); Comp[FootM->Node] = 0;
					while (Q.Num()) { const int32 C = Q.Pop(); for (const int32 O : GNodes[C].Links) if (Comp[O] < 0) { Comp[O] = 0; Q.Add(O); } }
				}
				int32 Lost = -1;
				for (const FMouth& M : GMouths) if (M.Node >= 0 && Comp[M.Node] < 0 && !NoJoin[M.Node]) { Lost = M.Node; break; }
				for (int32 n = 0; n < GNodes.Num() && Lost < 0; ++n) if (Comp[n] < 0 && !NoJoin[n] && GNodes[n].Level >= 0 && GNodes[n].Links.Num() > 0) Lost = n;   // (and every walked piece with no mouth)
				if (Lost < 0) break;
				{
					TArray<int32> Q; Q.Add(Lost); Comp[Lost] = 1;
					while (Q.Num()) { const int32 C = Q.Pop(); for (const int32 O : GNodes[C].Links) if (Comp[O] < 0) { Comp[O] = 1; Q.Add(O); } }
				}
				int32 Ba = -1, Bb = -1; float Bd = 1.0e18f;
				// (2026-12-09, agent terrain: with the cliff's ends reshaped no pair stood within 90 m, the piece stayed cut off and two rooms found
				// no place: the search now widens to 160 m and 260 m before giving up; the rock over the passage is asked for as before)
				for (const float JoinReach : { 9000.f, 16000.f, 26000.f }) if (Ba < 0)
				for (int32 a = 0; a < GNodes.Num(); ++a)
				{
					if (Comp[a] != 0 || GNodes[a].Mouth >= 0 || GNodes[a].Level < 0) continue;
					for (int32 b = 0; b < GNodes.Num(); ++b)
					{
						if (Comp[b] != 1 || GNodes[b].Mouth >= 0 || GNodes[b].Level != GNodes[a].Level) continue;
						const float D = FVector::DistSquared(GNodes[a].P, GNodes[b].P);
						if (D >= Bd || D > FMath::Square(JoinReach)) continue;
						TArray<FVector> P; Bowed(GNodes[a].P, GNodes[b].P, 0.f, P);
						if (PathCover(P, 520.f, 250.f, 0) < NeedCover) continue;
						Bd = D; Ba = a; Bb = b;
					}
				}
				if (Ba < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP a mouth's passages join nothing else (no near pair with rock enough)")); for (int32 n = 0; n < GNodes.Num(); ++n) if (Comp[n] == 1) NoJoin[n] = true; continue; }
				TArray<FVector> P; Bowed(GNodes[Ba].P, GNodes[Bb].P, 0.f, P);
				AddTunnel(MoveTemp(P), Ba, Bb, 0, 250.f, 520.f);
				UE_LOG(LogTemp, Log, TEXT("JEEBDEEP joined a cut-off piece: level %d, %.0f m"), GNodes[Ba].Level, FMath::Sqrt(Bd) / 100.f);
			}
		}
		// (what no mouth reaches is left out)
		TArray<bool> Reach; Reach.Init(false, GNodes.Num());
		{
			TArray<int32> Q;
			for (const FMouth& M : GMouths) if (M.Node >= 0) { Reach[M.Node] = true; Q.Add(M.Node); }
			while (Q.Num()) { const int32 C = Q.Pop(); for (const int32 O : GNodes[C].Links) if (!Reach[O]) { Reach[O] = true; Q.Add(O); } }
		}
		int32 Unreached = 0;
		for (int32 t = GTun.Num() - 1; t >= 0; --t) if (!Reach[GTun[t].A] && !Reach[GTun[t].B]) { GTun.RemoveAt(t); ++Unreached; }
		for (FNode& N : GNodes) { N.Tun.Reset(); N.Links.Reset(); }
		for (int32 t = 0; t < GTun.Num(); ++t) { const FTunnel& T = GTun[t]; GNodes[T.A].Tun.Add(t); GNodes[T.B].Tun.Add(t); GNodes[T.A].Links.Add(T.B); GNodes[T.B].Links.Add(T.A); }

		// ---- the rooms: on points of the maze (none on a spiral's foot or a mouth's), well apart
		struct FRk { ERoom K; int32 Level; float Rx, Ry, Ht; bool bLit; int32 Want; /* 0 any, 1 a dead end, 2 a crossing, 3 near the foot mouth */ };
		const FRk Kinds[] = {
			{ ERoom::Mine, 0, 1200.f, 900.f, 650.f, true, 3 }, { ERoom::Lake, 0, 1650.f, 1300.f, 900.f, false, 2 }, { ERoom::Lair, 0, 1250.f, 1000.f, 800.f, false, 1 },
			{ ERoom::Mushroom, 1, 1350.f, 1100.f, 900.f, false, 2 }, { ERoom::Collapsed, 1, 1500.f, 1200.f, 1100.f, false, 0 },
			{ ERoom::Great, 2, 2000.f, 1600.f, 1400.f, true, 2 }, { ERoom::Crystal, 2, 1100.f, 900.f, 800.f, false, 0 },
			{ ERoom::Shrine, 3, 1250.f, 1000.f, 1000.f, true, 2 }, { ERoom::Library, 3, 650.f, 560.f, 520.f, true, 1 },
			{ ERoom::Crystal2, 4, 900.f, 800.f, 700.f, false, 0 },
		};
		TArray<FRk> Todo(Kinds, UE_ARRAY_COUNT(Kinds)), Retry;
		for (int32 Pass = 0; Pass < 2; ++Pass, Todo = Retry)
		for (const FRk& Rk : Todo)
		{
			int32 Pick = -1; float Bs = -1.0e9f;
			for (int32 n = 0; n < GNodes.Num(); ++n)
			{
				const FNode& N = GNodes[n];
				if (N.Level != Rk.Level || N.bHelix || N.Mouth >= 0 || N.Room >= 0 || N.Tun.Num() == 0) continue;
				bool bMouthNode = false;
				for (const int32 o : N.Links) bMouthNode |= GNodes[o].Mouth >= 0;
				if (bMouthNode && Rk.Want != 3) continue;
				bool bFar = true;
				for (const FRoom& O : GRooms) bFar &= FVector::Dist(O.C, N.P) > 5000.f;
				for (const FHelix& Hx : GHelix) bFar &= FVector2D::Distance(Hx.C, XY(N.P)) > 2600.f + FMath::Max(Rk.Rx, Rk.Ry);
				if (!bFar) continue;
				const float Yaw = Hash01(n, 9) * PI;
				FRoom R; R.Kind = Rk.K; R.C = N.P; R.Rx = Rk.Rx; R.Ry = Rk.Ry; R.Yaw = Yaw; R.Ht = Rk.Ht;
				bool bCover = H(XY(N.P)) - (N.P.Z + Rk.Ht) >= NeedCover;
				for (int32 a = 0; a < 8 && bCover; ++a) { const FVector P = RoomPoint(R, 1.1f * FMath::Cos(a * PI / 4.f), 1.1f * FMath::Sin(a * PI / 4.f)); bCover &= H(XY(P)) - (N.P.Z + Rk.Ht * 0.75f) >= NeedCover; }
				if (!bCover) continue;
				float S = Hash01(n, 11) * 100.f;
				const int32 Deg = N.Tun.Num();
				if (Rk.Want == 1) S += Deg == 1 ? 1000.f : 0.f;
				if (Rk.Want == 2) S += Deg >= 3 ? 1000.f : Deg == 2 ? 300.f : 0.f;
				if (Rk.Want == 3) { const FMouth* F = GMouths.FindByPredicate([](const FMouth& M) { return M.Kind == 3; }); if (F) S -= FVector::Dist(F->At, N.P) / 10.f; }
				if (S > Bs) { Bs = S; Pick = n; }
			}
			if (Pick < 0 && Rk.Level == 4) { FRk Lower = Rk; Lower.Level = 3; Retry.Add(Lower); UE_LOG(LogTemp, Log, TEXT("JEEBDEEP no place for the %s on level 4: tried on level 3"), RoomName(Rk.K)); continue; }
			if (Pick < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no place for the %s on level %d"), RoomName(Rk.K), Rk.Level); continue; }
			FRoom R; R.Kind = Rk.K; R.C = GNodes[Pick].P; R.Rx = Rk.Rx; R.Ry = Rk.Ry; R.Yaw = Hash01(Pick, 9) * PI; R.Ht = Rk.Ht; R.bLit = Rk.bLit; R.Level = Rk.Level; R.Node = Pick;
			if (Rk.K == ERoom::Lake) R.Basin = 110.f;
			GNodes[Pick].Room = GRooms.Add(R);
		}
		// ---- which passages are lit: broad patches (a slow noise over the plan), about half; the foot's and the road's mouths lit, the cliffs' dark
		for (FTunnel& T : GTun)
		{
			const FVector Mp = T.P[T.P.Num() / 2];
			const float N = FMath::PerlinNoise2D(FVector2D(Mp.X / 6500.f + 3.7f, Mp.Y / 6500.f - 1.3f + Mp.Z / 4000.f));
			T.bLit = N > -0.02f;
			if (T.Kind == 2) { const FMouth& M = GMouths[GNodes[T.A].Mouth >= 0 ? GNodes[T.A].Mouth : GNodes[T.B].Mouth]; T.bLit = M.Kind == 2 || M.Kind == 3; }
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP maze: %d points, %d passages (%d tree, %d loops tried, %d loops dropped for thin rock, %d unreached left out), %d spirals, %d rooms"),
			GNodes.Num(), GTun.Num(), TreeEdges.Num(), Loops.Num(), Dropped, Unreached, GHelix.Num(), GRooms.Num());
		return GTun.Num() > 0;
	}
}

const TCHAR* JeebDeep::RoomName(ERoom K)
{
	switch (K)
	{
	case ERoom::Crystal: return TEXT("Crystal");
	case ERoom::Lake: return TEXT("Lake");
	case ERoom::Collapsed: return TEXT("Collapsed");
	case ERoom::Mine: return TEXT("Mine");
	case ERoom::Mushroom: return TEXT("Mushroom");
	case ERoom::Shrine: return TEXT("Shrine");
	case ERoom::Lair: return TEXT("Lair");
	case ERoom::Library: return TEXT("Library");
	case ERoom::Great: return TEXT("Great");
	case ERoom::Crystal2: return TEXT("Crystal2");
	}
	return TEXT("?");
}

bool JeebDeep::On()
{
#if !UE_BUILD_SHIPPING
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NoDeeps"));
	if (bOff) return false;
#endif
	return true;
}
bool JeebDeep::Ready() { return GOk; }
const TArray<FMouth>& JeebDeep::Mouths() { return GMouths; }
const TArray<FRoom>& JeebDeep::Rooms() { return GRooms; }
const TArray<FTunnel>& JeebDeep::Tunnels() { return GTun; }
const TArray<FSpot>& JeebDeep::Spots() { return GSpots; }
uint32 JeebDeep::Hash() { return GHash; }
const TArray<JeebDeep::FLightSrc>& JeebDeep::Lights() { return GLights; }
bool JeebDeep::RockMade() { return GRockMade; }

void JeebDeep::Prepare(UWorld* World)
{
	if (GPrepared) { JeebTerrain::SetMouthPads(GPadsSet); return; }   // (a second build of the world: the same pads again, as everything before it was worked out without them)
	GPrepared = true;
	if (!On() || !World || !World->GetMapName().Contains(TEXT("Field"))) { UE_LOG(LogTemp, Log, TEXT("JEEBDEEP none (switched off, or not the real map)")); return; }
	const TArray<FVector2D>& Road = JeebOpen::SilverRoadLine();
	if (Road.Num() < 100) { UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no mountain road: no Deeps")); return; }
#if !UE_BUILD_SHIPPING
	GSealOff = FParse::Param(FCommandLine::Get(), TEXT("OldDeepRock"));   // (every machine of a test needs the same switch)
#endif
	const double T0 = FPlatformTime::Seconds();
	FCtx Cx; Cx.Mid = JeebOpen::SilverMid(); Cx.Road = &Road;
	for (const FVector2D& P : Road) if (FVector2D::Distance(P, Cx.Mid) < 7700.f) { const FVector2D D = P - Cx.Mid; Cx.PhiE = FMath::Atan2(D.Y, D.X); break; }
	Cx.PhiC = FMath::UnwindRadians(Cx.PhiE + PI);
	if (!Build(Cx)) { GMouths.Reset(); GTun.Reset(); GRooms.Reset(); return; }
	AddSolids();
	BuildGrid();
	// (how thin the rock gets over the passages, away from the mouths' frames)
	{
		int32 Thin = 0; float Worst = 1.0e9f; FVector WorstAt = FVector::ZeroVector;
		for (const FTunnel& T : GTun)
			for (int32 i = 0; i < T.P.Num(); ++i)
			{
				bool bNearMouth = false;
				for (const FMouth& M : GMouths) bNearMouth |= M.Box.ExpandBy(400.f).IsInside(T.P[i]);
				if (bNearMouth) continue;
				const FVector2D Tg = XY(T.P[FMath::Min(i + 1, T.P.Num() - 1)] - T.P[FMath::Max(i - 1, 0)]).GetSafeNormal();
				const float C = CoverAt(XY(T.P[i]), FVector2D(-Tg.Y, Tg.X), T.P[i].Z, T.Ht, T.W);
				if (C < 350.f) ++Thin;
				if (C < Worst) { Worst = C; WorstAt = T.P[i]; }
			}
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP rock over the roofs: least %.1f m at %.0f %.0f %.0f; %d points under 3.5 m"), Worst / 100.f, WorstAt.X, WorstAt.Y, WorstAt.Z, Thin);
	}
	PlaceThings();
	GHash = 0;
	for (const FNode& N : GNodes) GHash = FCrc::MemCrc32(&N.P, sizeof(FVector), GHash);
	for (const FTunnel& T : GTun) GHash = FCrc::MemCrc32(T.P.GetData(), T.P.Num() * sizeof(FVector), GHash);
	for (const FRoom& R : GRooms) GHash = FCrc::MemCrc32(&R.C, sizeof(FVector), GHash);
	for (const FSpot& S : GSpots) GHash = FCrc::MemCrc32(&S.At, sizeof(FVector), GHash);
	SetPads();
	GOk = true;
	float Len = 0.f; for (const FTunnel& T : GTun) for (int32 i = 1; i < T.P.Num(); ++i) Len += FVector::Dist(T.P[i], T.P[i - 1]);
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP all: %d mouths, %d rooms, %d passages (%.0f m), %d spirals, box %.0f x %.0f x %.0f m, in %.0f ms; hash=%08x"), GMouths.Num(), GRooms.Num(), GTun.Num(), Len / 100.f, GHelix.Num(),
		GAll.GetSize().X / 100.f, GAll.GetSize().Y / 100.f, GAll.GetSize().Z / 100.f, (FPlatformTime::Seconds() - T0) * 1000.0, GHash);
	for (int32 r = 0; r < GRooms.Num(); ++r)
	{
		const FRoom& R = GRooms[r];
		const float Yd = FMath::RadiansToDegrees(R.Yaw);
		const FVector E = RoomPoint(R, -0.8f, 0.f) + FVector(0.f, 0.f, 260.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP room %s (level %d, %s) at %.0f %.0f floor %.1f m, %.0f x %.0f x %.0f m; eye %.0f_%.0f_A%.0f_%.0f_-8_0"), RoomName(R.Kind), R.Level, R.bLit ? TEXT("lit") : TEXT("dark"), R.C.X, R.C.Y, R.C.Z / 100.f, 2.f * R.Rx / 100.f, 2.f * R.Ry / 100.f, R.Ht / 100.f, E.X, E.Y, E.Z, Yd);
	}
	for (const FMouth& M : GMouths)
	{
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(M.D.Y, M.D.X));
		const FVector2D O = XY(M.At) - M.D * 2200.f + M.Lat() * 600.f;
		const FVector2D I = XY(M.At) + M.D * (M.HoodLen + 200.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP eyes %s: outside %.0f_%.0f_A%.0f_%.0f_-8_0 inside %.0f_%.0f_A%.0f_%.0f_-3_0 back %.0f_%.0f_A%.0f_%.0f_0_0"), *M.Name,
			O.X, O.Y, M.Kind == 1 ? M.At.Z + 300.f : FMath::Max(H(O), M.At.Z) + 400.f, FMath::RadiansToDegrees(FMath::Atan2((XY(M.At) - O).Y, (XY(M.At) - O).X)),
			I.X, I.Y, M.At.Z + 190.f, Yaw, I.X, I.Y, M.At.Z + 190.f, Yaw + 180.f);
	}
	// (eyes in a lit and a dark passage, for test pictures)
	int32 NL = 0, ND = 0;
	for (const FTunnel& T : GTun)
	{
		if (T.Kind != 0 || T.P.Num() < 8) continue;
		if ((T.bLit ? NL : ND) >= 3) continue;
		(T.bLit ? NL : ND)++;
		const FVector A = T.P[T.P.Num() / 2 - 2], B = T.P[T.P.Num() / 2 + 1];
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP eyes %s passage: %.0f_%.0f_A%.0f_%.0f_-4_0"), T.bLit ? TEXT("lit") : TEXT("dark"), A.X, A.Y, A.Z + 180.f, FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)));
	}
}

float JeebDeep::Field(const FVector& P) { return FMath::Min(GOk ? CaveField(P) : 1.0e9f, JeebDelve::Field(P)); }   // (2026-12-11: and the Delve under Steele Creek, SteeleDeep.h)

bool JeebDeep::CutsTri(const FVector& A, const FVector& B, const FVector& C)
{
	if (JeebDelve::CutsTri(A, B, C)) return true;   // (2026-12-11: the Delve's mouths, SteeleDeep.h)
	if (!GOk) return false;
	for (const FMouth& M : GMouths)
	{
		// (2026-12-02: a triangle with any corner over the frame's box, not only all three: a cliff's wide face triangle straddling the box's
		// edge stood on in the passage a few metres in and blocked it)
		if (!M.Box.IsInsideXY(A) && !M.Box.IsInsideXY(B) && !M.Box.IsInsideXY(C)) continue;
		// (2026-11-28: cut a triangle with any corner in the passage's air (it would poke into the passage) or all three inside the
		// frame; one only partly inside the frame's solid rock is hidden by it and kept, or the cut showed the shelf under the ground)
		int32 InHood = 0; bool bAir = false, bFront = false;
		for (const FVector& V : { A, B, C })
		{
			const float Al = FVector2D::DotProduct(XY(V) - XY(M.At), M.D);
			if (Al < -M.Lip - 150.f) { bFront = true; break; }
			const float Cf = CaveField(V);
			if (Cf < 0.f) bAir = true;
			if (Cf < 0.f || HoodIn(V) > 0.f) ++InHood;
		}
		if (!bFront && (bAir || InHood == 3)) return true;
	}
	return false;
}

bool JeebDeep::Covered(float X, float Y)
{
	if (JeebDelve::Covered(X, Y)) return true;   // (2026-12-11: the Delve's mounds, SteeleDeep.h)
	for (int32 m = 0; m < GMouths.Num(); ++m)
	{
		const FMouth& M = GMouths[m];
		const FVector2D Q = FVector2D(X, Y) - XY(M.At);
		const float A = FVector2D::DotProduct(Q, M.D), L = FVector2D::DotProduct(Q, M.Lat());
		if (A > -M.Lip - 200.f && A < M.HoodLen + 200.f && FMath::Abs(L) < 650.f) return true;
		// (2026-12-08, agent mouths: and a trodden way 6 m wide out over its apron, at most 5 m: no trees or grass tufts standing in the way in)
		if (GPadLen.IsValidIndex(m) && GPadLen[m] > 0.f && A > -M.Lip - FMath::Min(GPadLen[m], 500.f) && FMath::Abs(L) < 300.f + 60.f * FMath::PerlinNoise2D(FVector2D(X, Y) / 250.f)) return true;
	}
	return false;
}

float JeebDeep::InsideAt(const FVector& P)
{
	if (const float Dv = JeebDelve::InsideAt(P); Dv > 0.f) return Dv;   // (2026-12-11: inside the Delve, SteeleDeep.h)
	if (!GOk || !GAll.IsInside(P)) return 0.f;
	if (CaveField(P) > 120.f) return 0.f;
	float Near = 1.0e9f;
	for (const FMouth& M : GMouths) Near = FMath::Min(Near, FVector::Dist(P, M.At + FVector(0.f, 0.f, 200.f)));
	return Sm(250.f, 1100.f, Near);
}

bool JeebDeep::Route(int32 FromMouth, int32 ToMouth, TArray<FVector>& Out)
{
	Out.Reset();
	if (!GOk || !GMouths.IsValidIndex(FromMouth) || !GMouths.IsValidIndex(ToMouth)) return false;
	const int32 S = GMouths[FromMouth].Node, E = GMouths[ToMouth].Node;
	TArray<int32> Prev; Prev.Init(-1, GNodes.Num());
	TArray<int32> PrevT; PrevT.Init(-1, GNodes.Num());
	TArray<int32> Q; Q.Add(S); Prev[S] = S;
	for (int32 h = 0; h < Q.Num(); ++h)
	{
		const int32 C = Q[h];
		if (C == E) break;
		for (const int32 t : GNodes[C].Tun)
		{
			const int32 O = GTun[t].A == C ? GTun[t].B : GTun[t].A;
			if (Prev[O] >= 0) continue;
			Prev[O] = C; PrevT[O] = t; Q.Add(O);
		}
	}
	if (Prev[E] < 0) return false;
	TArray<int32> Chain;
	for (int32 C = E; C != S; C = Prev[C]) Chain.Insert(C, 0);
	Out.Add(GMouths[FromMouth].Outside);
	int32 Cur = S;
	for (const int32 N : Chain)
	{
		const FTunnel& T = GTun[PrevT[N]];
		if (T.A == Cur) for (int32 i = 0; i < T.P.Num(); ++i) Out.Add(T.P[i]);
		else for (int32 i = T.P.Num() - 1; i >= 0; --i) Out.Add(T.P[i]);
		Cur = N;
	}
	Out.Add(GMouths[ToMouth].Outside);
	return true;
}

// ------------------------------------------------------------------------------------------------ the rock's build
// (2026-12-08, join time and the Mushroom cavern's specks, agent caves; Docs/Polish/Caves.md) the rock is worked out here, with no engine
// objects touched, so a player's machine can run it on worker threads after joining (ADeepCaves::BuildRock); MakeRock turns it into meshes.
struct FDeepRockBuild
{
	// S[0]: the world's ground material (the frames' outsides and the first 2.5 m of each passage, so the mouth matches the hill; all of it
	// on a server); S[1]: the cave rock (M_DeepRock)
	struct FSec { TArray<FVector> V, N; TArray<FLinearColor> C; TArray<FVector2D> U0, U1, U2; TArray<int32> T; };
	struct FBlock { FSec S[2]; bool bHood = false; FBox Box = FBox(ForceInit); };
	TArray<FBlock> Blocks;
	uint32 MeshHash = 0;
	int32 AllTris = 0, Specks = 0, ChunksAll = 0, ChunksUsed = 0, Made = 0;
	// the normals check (players' machines): faces with a corner's normal against the face, before and after; corners reset; corners split
	int32 Faces = 0, BadBefore = 0, Reset = 0, Split = 0, Flat = 0, BadAfter = 0, MossDown = 0, Twisted = 0;
	bool bBackground = false;   // (worked out behind play: the worker threads at low priority, so the join's own world build is not slowed)
	double MsWall = 0.0, MsField = 0.0, MsMesh = 0.0, MsVerts = 0.0, MsBlocks = 0.0, MsMake = 0.0;
	// (2026-12-11) the hidden shadow shell (players' machines): the rock's surface pushed ProxyDepth into the rock on a coarser grid, per 48 m block
	struct FProxy { TArray<FVector> V; TArray<int32> T; };
	TArray<FProxy> Proxy;
	int32 ProxyTris = 0;
	double MsProxy = 0.0;
};

namespace
{
	// the torches' warm bounce, the wet rock, the dark crevices: per point of the rock (players' machines only)
	struct FLookGrid
	{
		TMap<FIntVector, TArray<FVector>> Torches;   // 10 m cells
		TMap<FIntVector, TArray<int32>> Drips;       // 4 m cells
		static FIntVector C10(const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / 1000.f), FMath::FloorToInt(P.Y / 1000.f), FMath::FloorToInt(P.Z / 1000.f)); }
		static FIntVector C4(const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / 400.f), FMath::FloorToInt(P.Y / 400.f), 0); }
		void Make()
		{
			for (const FLightSrc& L : GLights) if (L.bFlicker) Torches.FindOrAdd(C10(L.At)).Add(L.At);
			for (int32 i = 0; i < GDrips.Num(); ++i) Drips.FindOrAdd(C4(GDrips[i].Top)).Add(i);
		}
		float Warm(const FVector& P) const
		{
			float Best = 1.0e9f;
			const FIntVector C = C10(P);
			for (int32 x = -1; x <= 1; ++x) for (int32 y = -1; y <= 1; ++y) for (int32 z = -1; z <= 1; ++z)
				if (const TArray<FVector>* L = Torches.Find(C + FIntVector(x, y, z))) for (const FVector& T : *L) Best = FMath::Min(Best, float(FVector::DistSquared(T, P)));
			return FMath::Square(1.f - Sm(120.f, 950.f, FMath::Sqrt(Best)));
		}
		float Wet(const FVector& P, const FVector& N) const
		{
			float W = 0.f;
			// by the lake: the basin's rim and the walls just over the water
			for (const FRoom& R : GRooms)
			{
				if (R.Kind != ERoom::Lake || !R.Box.ExpandBy(300.f).IsInside(P)) continue;
				const FVector Q = P - R.C;
				const float Cy = FMath::Cos(R.Yaw), Sy = FMath::Sin(R.Yaw);
				const float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy;
				const float E = FMath::Sqrt(FMath::Square(X / R.Rx) + FMath::Square(Y / R.Ry));
				W = FMath::Max(W, Sm(1.3f, 0.75f, E) * Sm(320.f, 60.f, Q.Z));
			}
			// under each drip (a puddle's sheen) and round its tip
			const FIntVector C = C4(P);
			for (int32 x = -1; x <= 1; ++x) for (int32 y = -1; y <= 1; ++y)
				if (const TArray<int32>* L = Drips.Find(C + FIntVector(x, y, 0)))
					for (const int32 i : *L)
					{
						const FDrip& D = GDrips[i];
						const float Dh = FVector2D::Distance(XY(P), XY(D.Top));
						if (FMath::Abs(P.Z - D.FloorZ) < 90.f) W = FMath::Max(W, Sm(150.f, 35.f, Dh));
						W = FMath::Max(W, 0.8f * Sm(140.f, 30.f, FVector::Dist(P, D.Top)));
					}
			// seeps: water down the walls in long streaks, here and there
			const float Sn = FMath::PerlinNoise3D(FVector(P.X / 240.f, P.Y / 240.f, P.Z / 1600.f) + FVector(2.7f, -4.1f, 8.3f));
			const float Big = FMath::PerlinNoise3D(P / 3100.f + FVector(-1.3f, 6.6f, 0.4f));
			W = FMath::Max(W, Sm(0.3f, 0.52f, Sn) * Sm(-0.25f, 0.2f, Big) * (1.f - Sm(0.55f, 0.8f, FMath::Abs(N.Z))) * 0.85f);
			return W;
		}
	};
	// how shut in a point of the rock is (0 an open wall, 1 deep in a crevice or a corner): the air's room 0.7 and 1.8 m out along its normal
	float Crevice(const FVector& P, const FVector& N)
	{
		const float A = FMath::Clamp(-CaveField(P + N * 70.f) / 70.f, 0.f, 1.f), B = FMath::Clamp(-CaveField(P + N * 180.f) / 180.f, 0.f, 1.f);
		return Sm(0.12f, 0.7f, 1.f - 0.4f * A - 0.6f * B);
	}

	// (2026-12-08, the Mushroom cavern's specks, owner: "lit as if their normals point up") each point's normal is the field's slope over its
	// grid cell; where the rock folds thinner than a cell, that slope can point the other way from the faces round the point: a roof face
	// looking down got a normal looking up, took the moss colour and the light from above. Here every face is checked against its corners'
	// normals; a corner that disagrees gets the mean of its faces (welded across chunk seams), and one that still disagrees is split, so
	// each side of the fold gets its own. Logged as JEEBDEEP normals; BadAfter must stay 0.
	void FixNormals(TArray<FVector>& V, TArray<FVector>& N, TArray<int32>& T, const TArray<int32>& Weld, int32 NWeld, TArray<int32>& DupOf, FDeepRockBuild& B)
	{
		const int32 NT = T.Num() / 3;
		TArray<FVector> Fa; Fa.SetNumUninitialized(NT);   // (the face's normal times twice its area, out of the rock)
		for (int32 t = 0; t < NT; ++t) Fa[t] = -FVector::CrossProduct(V[T[3 * t + 1]] - V[T[3 * t]], V[T[3 * t + 2]] - V[T[3 * t]]);
		auto Against = [&](int32 t, int32 v) { return FVector::DotProduct(Fa[t], N[v]) < 0.f; };
		TArray<FVector> Acc; Acc.SetNumZeroed(NWeld);
		TArray<uint8> Fix; Fix.SetNumZeroed(V.Num());
		for (int32 t = 0; t < NT; ++t)
		{
			if (Fa[t].SizeSquared() < 1.f) continue;
			++B.Faces;
			bool bBad = false;
			for (int32 c = 0; c < 3; ++c) { const int32 v = T[3 * t + c]; Acc[Weld[v]] += Fa[t]; if (Against(t, v)) { Fix[v] = 1; bBad = true; } }
			B.BadBefore += bBad ? 1 : 0;
		}
		for (int32 v = 0; v < V.Num(); ++v)
			if (Fix[v]) { const FVector M = Acc[Weld[v]].GetSafeNormal(); if (!M.IsNearlyZero()) { N[v] = M; ++B.Reset; } }
		// (a corner whose faces lie on both sides of a thin fold: one copy of the point per side)
		TArray<FVector> Side; Side.SetNumZeroed(V.Num());
		for (int32 t = 0; t < NT; ++t) for (int32 c = 0; c < 3; ++c) { const int32 v = T[3 * t + c]; if (Fa[t].SizeSquared() >= 1.f && Against(t, v)) Side[v] += Fa[t]; }
		TMap<int32, int32> Dup;
		const int32 NV0 = V.Num();
		for (int32 v = 0; v < NV0; ++v)
			if (!Side[v].IsNearlyZero()) { Dup.Add(v, V.Num()); const FVector P = V[v]; V.Add(P); N.Add(Side[v].GetSafeNormal()); DupOf.Add(v); ++B.Split; }
		for (int32 t = 0; t < NT; ++t)
			for (int32 c = 0; c < 3; ++c)
			{
				const int32 v = T[3 * t + c];
				if (v < NV0 && Fa[t].SizeSquared() >= 1.f && FVector::DotProduct(Fa[t], N[v]) < 0.f) if (const int32* D = Dup.Find(v)) T[3 * t + c] = *D;
			}
		// (the last few: a corner whose faces still fan round too far for one normal per side takes, for that face only, the face's own)
		for (int32 t = 0; t < NT; ++t)
			for (int32 c = 0; c < 3; ++c)
			{
				const int32 v = T[3 * t + c];
				if (Fa[t].SizeSquared() < 1.f || FVector::DotProduct(Fa[t], N[v]) >= 0.f) continue;
				const FVector P = V[v];
				const int32 Src = v < NV0 ? v : int32(DupOf[v - NV0]);
				T[3 * t + c] = V.Add(P); N.Add(Fa[t].GetSafeNormal()); DupOf.Add(Src); ++B.Flat;
			}
		for (int32 t = 0; t < NT; ++t)
		{
			if (Fa[t].SizeSquared() < 1.f) continue;
			bool bBad = false;
			for (int32 c = 0; c < 3; ++c) bBad |= FVector::DotProduct(Fa[t], N[T[3 * t + c]]) < 0.f;
			B.BadAfter += bBad ? 1 : 0;
		}
	}

	// (2026-12-08) a dedicated server runs ParallelFor on one thread (FApp::ShouldUseThreadingForPerformance is false there): the world
	// server's rock took 3 minutes. It is worked out once, at start-up, so here the chunks are shared out over the task workers by hand.
	void DeepParallel(int32 Num, TFunctionRef<void(int32)> Body, bool bBackground)
	{
		if (FApp::ShouldUseThreadingForPerformance()) { ParallelFor(Num, Body, bBackground ? EParallelForFlags::BackgroundPriority : EParallelForFlags::None); return; }
		std::atomic<int32> Next{ 0 };
		auto Work = [&Next, Num, &Body]() { for (int32 i = Next++; i < Num; i = Next++) Body(i); };
		TArray<UE::Tasks::FTask> Ts;
		const int32 NT = FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads(), 1, 8);
		for (int32 k = 0; k < NT; ++k) Ts.Add(UE::Tasks::Launch(TEXT("DeepRock"), [&Work]() { Work(); }));
		Work();
		UE::Tasks::Wait(Ts);
	}

	// (2026-12-11, agent caves) the hidden shadow shell. The carried light (and any shadowed cave light) lit rock round a bend and in the
	// next passage through the rock; shadows from the drawn rock cured it but cost about 4 ms. This shell is the same field's surface pushed
	// ProxyDepth into the rock, on a grid twice as coarse, no hidden ground, one section per 48 m block, drawn only into shadows (hidden,
	// channel 1): the passage's own walls stay in front of it, rock round a bend lies behind it. Players' machines only; not in the mesh hash.
	// Measured, it did not pay: the 4 ms was Nanite's cube-map pass, not the rock (Caves.cpp SetNaniteShadowsOff), the drawn rock then costs
	// the same, and -CaveCheck's shell lines found the shell blocks only 13% of a carried torch's lit-through light (67% of a Glimmer's): most
	// is hidden by rock shallower than the shell. Off unless jeeb.Deep.ProxyDepth is set at the start, for comparing (CarryShadows 2).
	void ComputeProxy(FDeepRockBuild& B, const TArray<FIntVector>& Fine)
	{
		const double T0 = FPlatformTime::Seconds();
		constexpr int32 PN = 16;
		const float PG = VS * FMath::Clamp(CVarDeepProxyGrid.GetValueOnAnyThread(), 1, 4);
		const float Dp = CVarDeepProxyDepth.GetValueOnAnyThread();
		const float CS = VS * CN, PCS = PG * PN;
		TSet<FIntVector> Want;
		for (const FIntVector& C : Fine)
		{
			const FVector Lo = FVector(C) * CS, Hi = Lo + FVector(CS - 1.f);
			for (int32 x = FMath::FloorToInt(Lo.X / PCS); x <= FMath::FloorToInt(Hi.X / PCS); ++x)
				for (int32 y = FMath::FloorToInt(Lo.Y / PCS); y <= FMath::FloorToInt(Hi.Y / PCS); ++y)
					for (int32 z = FMath::FloorToInt(Lo.Z / PCS); z <= FMath::FloorToInt(Hi.Z / PCS); ++z) Want.Add(FIntVector(x, y, z));
		}
		TArray<FIntVector> Chunks = Want.Array();
		Chunks.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		TArray<FDeepRockBuild::FProxy> Outs; Outs.SetNum(Chunks.Num());
		const int32 Seal0 = GSealed;
		DeepParallel(Chunks.Num(), [&](int32 ci)
		{
			const FIntVector Ck = Chunks[ci];
			constexpr int32 NP = PN + 3;
			const FIntVector I0(Ck.X * PN - 1, Ck.Y * PN - 1, Ck.Z * PN - 1);
			TArray<float> Gz; Gz.SetNumUninitialized(NP * NP);
			TArray<FSealCol> Sc; Sc.SetNumUninitialized(NP * NP);
			for (int32 a = 0; a < NP; ++a) for (int32 b = 0; b < NP; ++b)
			{
				const float X = (I0.X + a) * PG, Y = (I0.Y + b) * PG;
				Gz[a * NP + b] = H(X, Y);
				Sc[a * NP + b] = SealColumn(X, Y, Gz[a * NP + b]);
			}
			TArray<float> F; F.SetNumUninitialized(NP * NP * NP);
			bool bAir = false, bRock = false;
			auto Ix = [](int32 a, int32 b, int32 c) { return (a * NP + b) * NP + c; };
			for (int32 a = 0; a < NP; ++a) for (int32 b = 0; b < NP; ++b) for (int32 c = 0; c < NP; ++c)
			{
				const float V = Full(FVector((I0.X + a) * PG, (I0.Y + b) * PG, (I0.Z + c) * PG), Gz[a * NP + b], Sc[a * NP + b]) - Dp;
				F[Ix(a, b, c)] = V; (V < 0.f ? bAir : bRock) = true;
			}
			if (!bAir || !bRock) return;
			FDeepRockBuild::FProxy& O = Outs[ci];
			constexpr int32 NCl = NP - 1;
			TArray<int32> CellV; CellV.Init(-1, NCl * NCl * NCl);
			TArray<bool> Keep;
			auto Cx = [](int32 a, int32 b, int32 c) { return (a * NCl + b) * NCl + c; };
			static const int32 E[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
			for (int32 a = 0; a < NCl; ++a) for (int32 b = 0; b < NCl; ++b) for (int32 c = 0; c < NCl; ++c)
			{
				float Cv[8]; int32 Mask = 0;
				for (int32 k = 0; k < 8; ++k) { Cv[k] = F[Ix(a + (k & 1), b + ((k >> 1) & 1), c + ((k >> 2) & 1))]; if (Cv[k] < 0.f) Mask |= 1 << k; }
				if (Mask == 0 || Mask == 255) continue;
				FVector Acc = FVector::ZeroVector; int32 Nn = 0;
				for (int32 e = 0; e < 12; ++e)
				{
					const int32 p = E[e][0], q = E[e][1];
					if ((Cv[p] < 0.f) == (Cv[q] < 0.f)) continue;
					const float T = Cv[p] / (Cv[p] - Cv[q]);
					Acc += FMath::Lerp(FVector(p & 1, (p >> 1) & 1, (p >> 2) & 1), FVector(q & 1, (q >> 1) & 1, (q >> 2) & 1), T); ++Nn;
				}
				const FVector Lp = Acc / Nn;
				const FVector W((I0.X + a + Lp.X) * PG, (I0.Y + b + Lp.Y) * PG, (I0.Z + c + Lp.Z) * PG);
				CellV[Cx(a, b, c)] = O.V.Add(W);
				Keep.Add(CaveField(W) < 400.f + Dp || HoodIn(W) > -400.f);   // (the hidden ground over the caves is left out, as in the rock)
			}
			for (int32 a = 1; a <= PN; ++a) for (int32 b = 1; b <= PN; ++b) for (int32 c = 1; c <= PN; ++c)
			{
				const float F0 = F[Ix(a, b, c)];
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					const float F1 = F[Ix(a + (Axis == 0), b + (Axis == 1), c + (Axis == 2))];
					if ((F0 < 0.f) == (F1 < 0.f)) continue;
					int32 Q[4];
					if (Axis == 0) { Q[0] = CellV[Cx(a, b - 1, c - 1)]; Q[1] = CellV[Cx(a, b, c - 1)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a, b - 1, c)]; }
					else if (Axis == 1) { Q[0] = CellV[Cx(a - 1, b, c - 1)]; Q[1] = CellV[Cx(a - 1, b, c)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a, b, c - 1)]; }
					else { Q[0] = CellV[Cx(a - 1, b - 1, c)]; Q[1] = CellV[Cx(a, b - 1, c)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a - 1, b, c)]; }
					if (Q[0] < 0 || Q[1] < 0 || Q[2] < 0 || Q[3] < 0) continue;
					if (!Keep[Q[0]] && !Keep[Q[1]] && !Keep[Q[2]] && !Keep[Q[3]]) continue;
					O.T.Append({ Q[0], Q[1], Q[2], Q[0], Q[2], Q[3] });   // (drawn two-sided into the shadows: the turn does not matter)
				}
			}
		}, B.bBackground);
		GSealed = Seal0;   // (the seal's count is the drawn rock's)
		// one mesh per 48 m block, its unused points dropped
		TMap<FIntVector, TArray<int32>> Blocks;
		const float Per = 4800.f / PCS;
		for (int32 ci = 0; ci < Chunks.Num(); ++ci) if (Outs[ci].T.Num())
			Blocks.FindOrAdd(FIntVector(FMath::FloorToInt(Chunks[ci].X / Per), FMath::FloorToInt(Chunks[ci].Y / Per), FMath::FloorToInt(Chunks[ci].Z / Per))).Add(ci);
		TArray<FIntVector> Keys; Blocks.GetKeys(Keys);
		Keys.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		for (const FIntVector& Key : Keys)
		{
			FDeepRockBuild::FProxy& Px = B.Proxy.AddDefaulted_GetRef();
			for (const int32 ci : Blocks[Key])
			{
				const FDeepRockBuild::FProxy& O = Outs[ci];
				TArray<int32> Map; Map.Init(-1, O.V.Num());
				for (const int32 v : O.T)
				{
					if (Map[v] < 0) Map[v] = Px.V.Add(O.V[v]);
					Px.T.Add(Map[v]);
				}
			}
			B.ProxyTris += Px.T.Num() / 3;
		}
		B.MsProxy = (FPlatformTime::Seconds() - T0) * 1000.0;
	}

	void ComputeRock(FDeepRockBuild& B, bool bServer)
	{
		const double T0 = FPlatformTime::Seconds();
#if !UE_BUILD_SHIPPING
		GOldWinding = FParse::Param(FCommandLine::Get(), TEXT("DeepOldNormals"));
#endif
		// the chunks any piece of the caves reaches
		TSet<FIntVector> Want;
		const float CS = VS * CN;
		auto AddBox = [&](const FBox& Bx)
		{
			const FIntVector A(FMath::FloorToInt(Bx.Min.X / CS), FMath::FloorToInt(Bx.Min.Y / CS), FMath::FloorToInt(Bx.Min.Z / CS));
			const FIntVector Z(FMath::FloorToInt(Bx.Max.X / CS), FMath::FloorToInt(Bx.Max.Y / CS), FMath::FloorToInt(Bx.Max.Z / CS));
			for (int32 x = A.X; x <= Z.X; ++x) for (int32 y = A.Y; y <= Z.Y; ++y) for (int32 z = A.Z; z <= Z.Z; ++z) Want.Add(FIntVector(x, y, z));
		};
		for (const FSeg& S : GSegs) { FBox Bx(ForceInit); Bx += S.A; Bx += S.B; Bx.Min -= FVector(S.W + 200.f, S.W + 200.f, 200.f); Bx.Max += FVector(S.W + 200.f, S.W + 200.f, S.Ht + 200.f); AddBox(Bx); }
		for (const FRoom& R : GRooms) AddBox(R.Box);
		for (const FMouth& M : GMouths)
		{
			AddBox(M.Box);
		}
		TArray<FIntVector> Chunks = Want.Array();
		Chunks.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		// per point: V, N (the field's slope), Kind (0 the hidden ground, 1 the caves' wall, 2 a frame's outside), D (floor-able, wet, crevice,
		// torch warmth), U1 (snow on a frame), U2 (how deep inside)
		struct FOut { TArray<FVector> V, N; TArray<uint8> K; TArray<FLinearColor> D; TArray<FVector2D> U1, U2; TArray<int32> T; bool bHood = false; };
		TArray<FOut> Outs; Outs.SetNum(Chunks.Num());
		FLookGrid Looks;
		if (!bServer) Looks.Make();
		volatile int64 CyField = 0, CyMesh = 0, CyVerts = 0;
		volatile int32 Twisted = 0;
		DeepParallel(Chunks.Num(), [&](int32 ci)
		{
			const uint64 C0 = FPlatformTime::Cycles64();
			const FIntVector Ck = Chunks[ci];
			constexpr int32 NP = CN + 3;   // grid points -1 .. CN+1
			const FIntVector I0(Ck.X * CN - 1, Ck.Y * CN - 1, Ck.Z * CN - 1);
			TArray<float> Gz; Gz.SetNumUninitialized(NP * NP);
			TArray<FSealCol> Sc; Sc.SetNumUninitialized(NP * NP);
			for (int32 a = 0; a < NP; ++a) for (int32 b = 0; b < NP; ++b)
			{
				const float X = (I0.X + a) * VS, Y = (I0.Y + b) * VS;
				Gz[a * NP + b] = H(X, Y);
				Sc[a * NP + b] = SealColumn(X, Y, Gz[a * NP + b]);
			}
			TArray<float> F; F.SetNumUninitialized(NP * NP * NP);
			bool bAir = false, bRock = false;
			auto Ix = [](int32 a, int32 b, int32 c) { return (a * NP + b) * NP + c; };
			for (int32 a = 0; a < NP; ++a) for (int32 b = 0; b < NP; ++b) for (int32 c = 0; c < NP; ++c)
			{
				const float V = Full(FVector((I0.X + a) * VS, (I0.Y + b) * VS, (I0.Z + c) * VS), Gz[a * NP + b], Sc[a * NP + b]);
				F[Ix(a, b, c)] = V; (V < 0.f ? bAir : bRock) = true;
			}
			const uint64 C1 = FPlatformTime::Cycles64();
			FPlatformAtomics::InterlockedAdd(&CyField, int64(C1 - C0));
			if (!bAir || !bRock) return;
			FOut& O = Outs[ci];
			constexpr int32 NCl = NP - 1;
			TArray<int32> CellV; CellV.Init(-1, NCl * NCl * NCl);
			auto Cx = [](int32 a, int32 b, int32 c) { return (a * NCl + b) * NCl + c; };
			static const int32 E[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
			for (int32 a = 0; a < NCl; ++a) for (int32 b = 0; b < NCl; ++b) for (int32 c = 0; c < NCl; ++c)
			{
				float Cv[8]; int32 Mask = 0;
				for (int32 k = 0; k < 8; ++k) { Cv[k] = F[Ix(a + (k & 1), b + ((k >> 1) & 1), c + ((k >> 2) & 1))]; if (Cv[k] < 0.f) Mask |= 1 << k; }
				if (Mask == 0 || Mask == 255) continue;
				FVector Acc = FVector::ZeroVector; int32 Nn = 0;
				for (int32 e = 0; e < 12; ++e)
				{
					const int32 p = E[e][0], q = E[e][1];
					if ((Cv[p] < 0.f) == (Cv[q] < 0.f)) continue;
					const float T = Cv[p] / (Cv[p] - Cv[q]);
					const FVector Pp(p & 1, (p >> 1) & 1, (p >> 2) & 1), Pq(q & 1, (q >> 1) & 1, (q >> 2) & 1);
					Acc += FMath::Lerp(Pp, Pq, T); ++Nn;
				}
				const FVector Lp = Acc / Nn;
				const FVector W((I0.X + a + Lp.X) * VS, (I0.Y + b + Lp.Y) * VS, (I0.Z + c + Lp.Z) * VS);
				// (the normal: the field's slope over the cell, out of the rock)
				FVector G(
					(Cv[1] - Cv[0]) + (Cv[3] - Cv[2]) + (Cv[5] - Cv[4]) + (Cv[7] - Cv[6]),
					(Cv[2] - Cv[0]) + (Cv[3] - Cv[1]) + (Cv[6] - Cv[4]) + (Cv[7] - Cv[5]),
					(Cv[4] - Cv[0]) + (Cv[5] - Cv[1]) + (Cv[6] - Cv[2]) + (Cv[7] - Cv[3]));
				const FVector N = (-G).GetSafeNormal();
				CellV[Cx(a, b, c)] = O.V.Add(W);
				O.N.Add(N.IsNearlyZero() ? FVector::UpVector : N);
			}
			// faces: one per crossed grid edge owned by this chunk (its low end inside the chunk), between the four cells round it
			TArray<int32> Tri;
			for (int32 a = 1; a <= CN; ++a) for (int32 b = 1; b <= CN; ++b) for (int32 c = 1; c <= CN; ++c)
			{
				const float F0 = F[Ix(a, b, c)];
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					const int32 a1 = a + (Axis == 0), b1 = b + (Axis == 1), c1 = c + (Axis == 2);
					const float F1 = F[Ix(a1, b1, c1)];
					if ((F0 < 0.f) == (F1 < 0.f)) continue;
					int32 Q[4];
					if (Axis == 0) { Q[0] = CellV[Cx(a, b - 1, c - 1)]; Q[1] = CellV[Cx(a, b, c - 1)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a, b - 1, c)]; }
					else if (Axis == 1) { Q[0] = CellV[Cx(a - 1, b, c - 1)]; Q[1] = CellV[Cx(a - 1, b, c)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a, b, c - 1)]; }
					else { Q[0] = CellV[Cx(a - 1, b - 1, c)]; Q[1] = CellV[Cx(a, b - 1, c)]; Q[2] = CellV[Cx(a, b, c)]; Q[3] = CellV[Cx(a - 1, b, c)]; }
					if (Q[0] < 0 || Q[1] < 0 || Q[2] < 0 || Q[3] < 0) continue;
					// (wound with the cross product into the rock, as the ground's. 2026-12-08, the Mushroom cavern's specks: the turn was judged
					// from the first triangle's shape, which on a quad twisted by a thin fold points the other way, so the whole quad was wound into
					// the air, culled from below, and the roof showed a hole onto the mountain's grass seen from underneath. The order of the four
					// cells round the grid edge already gives the turn: their cross product runs along +Axis, so a quad turns round exactly when its
					// edge's low end is rock.)
					FVector Rock = FVector::ZeroVector; Rock[Axis] = F0 >= 0.f ? -1.f : 1.f;
					const FVector Cr = FVector::CrossProduct(O.V[Q[1]] - O.V[Q[0]], O.V[Q[2]] - O.V[Q[0]]);
					if ((FVector::DotProduct(Cr, Rock) < 0.f) != (F0 >= 0.f)) FPlatformAtomics::InterlockedIncrement(&Twisted);   // (the old rule's mistakes, logged)
					if (GOldWinding ? FVector::DotProduct(Cr, Rock) < 0.f : F0 >= 0.f) { Swap(Q[1], Q[3]); }
					if (FVector::DistSquared(O.V[Q[0]], O.V[Q[2]]) <= FVector::DistSquared(O.V[Q[1]], O.V[Q[3]])) Tri.Append({ Q[0], Q[1], Q[2], Q[0], Q[2], Q[3] });
					else Tri.Append({ Q[1], Q[2], Q[3], Q[1], Q[3], Q[0] });
				}
			}
			const uint64 C2 = FPlatformTime::Cycles64();
			FPlatformAtomics::InterlockedAdd(&CyMesh, int64(C2 - C1));
			// what each point is: the caves' wall, a frame's outside, or the hidden ground (left out)
			O.K.SetNumZeroed(O.V.Num());
			O.D.SetNumZeroed(O.V.Num()); O.U1.SetNumZeroed(O.V.Num()); O.U2.SetNumZeroed(O.V.Num());
			for (int32 v = 0; v < O.V.Num(); ++v)
			{
				const FVector P = O.V[v];
				const float Cf = CaveField(P), Hd = HoodIn(P);
				const bool bCave = Cf < 400.f;   // (wide: the wall noise put some surface vertices past 150 and single triangles went missing)
				const bool bHood = !bCave && Hd > -400.f;   // (wide: the shelf where the frame meets the ground under the grass stays whole)
				O.K[v] = bCave ? 1 : bHood ? 2 : 0;
				if (bHood) O.bHood = true;
				float Near = 1.0e9f;
				for (const FMouth& M : GMouths) Near = FMath::Min(Near, FVector::Dist(P, M.At + FVector(0.f, 0.f, 200.f)));
				O.U2[v] = FVector2D(bCave ? Sm(250.f, 900.f, Near) : 0.f, 0.f);
				if (bServer) continue;
				// (2026-12-11, owner: a mouth's frame "dark grey-brown on a reddish/orange cliff". -CaveCheck's mouth-look lines: the frame and the
				// cliff round it give the ground material the same vertex colour (rock), normals and snow, and differ only in the second UV's V:
				// the world mesh's walls carry 1 + paleness there (WorldTerrain.cpp), the frame carried 0. A frame point now takes what the
				// world's ground would at that spot: a steep face the walls' V and, on the mountain, their capped snow; a flatter one the moor's.)
				if (bHood)
				{
					const bool bWall = FMath::Abs(O.N[v].Z) < 0.6f;
					const float Mount = JeebOpen::SilverMountW(P.X, P.Y);
					const float Snow = JeebOpen::SnowRaw(P.X, P.Y, P.Z, O.N[v].Z) + 1.f;
					O.U1[v] = bWall ? FVector2D(Mount > 0.f ? FMath::Min(Snow, 0.9f) : Snow, 1.f + JeebRework::PaleAt(P.X, P.Y))
						: FVector2D(Snow, JeebRework::MoorTint(P.X, P.Y) * (1.f - Mount));
				}
				if (bCave) O.D[v] = FLinearColor(Cf > -150.f ? 1.f : 0.f, Looks.Wet(P, O.N[v]), Crevice(P, O.N[v]), Looks.Warm(P));
			}
			for (int32 t = 0; t + 2 < Tri.Num(); t += 3) if (O.K[Tri[t]] || O.K[Tri[t + 1]] || O.K[Tri[t + 2]]) O.T.Append({ Tri[t], Tri[t + 1], Tri[t + 2] });
			FPlatformAtomics::InterlockedAdd(&CyVerts, int64(FPlatformTime::Cycles64() - C2));
		}, B.bBackground);
		B.MsField = FPlatformTime::ToMilliseconds64(CyField); B.MsMesh = FPlatformTime::ToMilliseconds64(CyMesh); B.MsVerts = FPlatformTime::ToMilliseconds64(CyVerts); B.Twisted = Twisted;
		const double T1 = FPlatformTime::Seconds();
		// one mesh per 48 m block
		TMap<FIntVector, TArray<int32>> Blocks;
		for (int32 ci = 0; ci < Chunks.Num(); ++ci) if (Outs[ci].T.Num()) Blocks.FindOrAdd(FIntVector(FMath::FloorToInt(Chunks[ci].X / 4.f), FMath::FloorToInt(Chunks[ci].Y / 4.f), FMath::FloorToInt(Chunks[ci].Z / 4.f))).Add(ci);
		TArray<FIntVector> Keys; Blocks.GetKeys(Keys);
		Keys.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		B.ChunksAll = Chunks.Num(); B.ChunksUsed = Outs.FilterByPredicate([](const FOut& O) { return O.T.Num() > 0; }).Num();
		for (const FIntVector& Key : Keys)
		{
			TArray<FVector> V, N; TArray<uint8> K; TArray<FLinearColor> D; TArray<FVector2D> U1, U2; TArray<int32> T;
			bool bHood = false;
			for (const int32 ci : Blocks[Key])
			{
				const FOut& O = Outs[ci];
				const int32 Base = V.Num();
				V.Append(O.V); N.Append(O.N); K.Append(O.K); D.Append(O.D); U1.Append(O.U1); U2.Append(O.U2);
				for (const int32 t : O.T) T.Add(Base + t);
				bHood |= O.bHood;
				B.MeshHash = FCrc::MemCrc32(O.V.GetData(), O.V.Num() * sizeof(FVector), B.MeshHash);
				B.MeshHash = FCrc::MemCrc32(O.T.GetData(), O.T.Num() * sizeof(int32), B.MeshHash);   // (2026-12-08: the faces too, so the winding is checked across machines)
			}
			// (2026-12-06 polish, the "cave specks": a triangle is kept when any of its corners is cave rock, which left little islands of a few
			// triangles hanging alone in the dark rooms, lit at their tips like floating flakes. Every piece of fewer than 16 triangles that
			// does not reach this block's edge (where it may carry on in the next block) is dropped, on the server too, so collision matches.)
			TMap<FIntVector, int32> WeldMap; TArray<int32> Id; Id.SetNum(V.Num());
			for (int32 i = 0; i < V.Num(); ++i) Id[i] = WeldMap.FindOrAdd(FIntVector(FMath::RoundToInt(V[i].X * 0.5f), FMath::RoundToInt(V[i].Y * 0.5f), FMath::RoundToInt(V[i].Z * 0.5f)), WeldMap.Num());
			{
				FBox Bb(ForceInit); for (const FVector& P : V) Bb += P;
				TArray<int32> Up; Up.SetNum(WeldMap.Num()); for (int32 i = 0; i < Up.Num(); ++i) Up[i] = i;
				auto Find = [&](int32 a) { while (Up[a] != a) { Up[a] = Up[Up[a]]; a = Up[a]; } return a; };
				for (int32 t = 0; t + 2 < T.Num(); t += 3) { const int32 a = Find(Id[T[t]]), b = Find(Id[T[t + 1]]), c = Find(Id[T[t + 2]]); Up[b] = a; Up[Find(c)] = a; }
				TMap<int32, int32> Count; TSet<int32> Edge;
				for (int32 t = 0; t + 2 < T.Num(); t += 3) Count.FindOrAdd(Find(Id[T[t]]))++;
				for (int32 i = 0; i < V.Num(); ++i)
					if (V[i].X < Bb.Min.X + 60.f || V[i].Y < Bb.Min.Y + 60.f || V[i].Z < Bb.Min.Z + 60.f || V[i].X > Bb.Max.X - 60.f || V[i].Y > Bb.Max.Y - 60.f || V[i].Z > Bb.Max.Z - 60.f) Edge.Add(Find(Id[i]));
				TArray<int32> Kept; Kept.Reserve(T.Num()); int32 Dropped = 0;
				for (int32 t = 0; t + 2 < T.Num(); t += 3)
				{
					const int32 Root = Find(Id[T[t]]);
					if (Count[Root] < 16 && !Edge.Contains(Root)) { ++Dropped; continue; }
					Kept.Append({ T[t], T[t + 1], T[t + 2] });
				}
				if (Dropped) { T = MoveTemp(Kept); B.Specks += Dropped; }
			}
			FDeepRockBuild::FBlock& Out = B.Blocks.AddDefaulted_GetRef();
			Out.bHood = bHood;
			for (const FVector& P : V) Out.Box += P;
			B.AllTris += T.Num() / 3;
			auto Proj = [](const FVector& P, const FVector& Nn)
			{
				// (2026-12-02, the owner: "wires strung together" on the cave walls) the rock was textured straight down from above, so on every steep
				// wall the texture ran out into long stripes; now each point takes the plane it faces most (above, east-west or north-south)
				const FVector An = Nn.GetAbs();
				return (GSealOff || (An.Z >= An.X && An.Z >= An.Y)) ? FVector2D(P.X / 1000.f, P.Y / 1000.f) : An.X >= An.Y ? FVector2D(P.Y / 1000.f, P.Z / 1000.f) : FVector2D(P.X / 1000.f, P.Z / 1000.f);
			};
			if (bServer)
			{
				// (the server: collision only, one section, no looks)
				FDeepRockBuild::FSec& S = Out.S[0];
				S.V = MoveTemp(V); S.N = MoveTemp(N); S.T = MoveTemp(T);
				continue;
			}
			// the normals (above), then which faces each point touches
			TArray<int32> DupOf;
			const int32 NV0 = V.Num();
			// (the old moss rule's mistakes, for the log: points the moss would have taken on a face looking down)
			{
				TArray<float> MinFz; MinFz.Init(1.f, V.Num());
				for (int32 t = 0; t + 2 < T.Num(); t += 3)
				{
					const float Fz = (-FVector::CrossProduct(V[T[t + 1]] - V[T[t]], V[T[t + 2]] - V[T[t]])).GetSafeNormal().Z;
					for (int32 c = 0; c < 3; ++c) MinFz[T[t + c]] = FMath::Min(MinFz[T[t + c]], Fz);
				}
				for (int32 v = 0; v < V.Num(); ++v) if (K[v] == 1 && D[v].R > 0.f && N[v].Z > 0.72f && MinFz[v] < -0.2f) ++B.MossDown;
			}
#if !UE_BUILD_SHIPPING
			static const bool bOldNormals = FParse::Param(FCommandLine::Get(), TEXT("DeepOldNormals"));   // (test: the normals as they were, for before-and-after pictures)
#else
			constexpr bool bOldNormals = false;
#endif
			if (!bOldNormals) FixNormals(V, N, T, Id, WeldMap.Num(), DupOf, B);
			for (const int32 s : DupOf) { const uint8 Ks = K[s]; const FLinearColor Ds = D[s]; const FVector2D A = U1[s], Bs = U2[s]; K.Add(Ks); D.Add(Ds); U1.Add(A); U2.Add(Bs); }   // (copies first: adding an array's own element can move it)
			TArray<float> MinFz; MinFz.Init(1.f, V.Num());
			for (int32 t = 0; t + 2 < T.Num(); t += 3)
			{
				const float Fz = (-FVector::CrossProduct(V[T[t + 1]] - V[T[t]], V[T[t + 2]] - V[T[t]])).GetSafeNormal().Z;
				for (int32 c = 0; c < 3; ++c) MinFz[T[t + c]] = FMath::Min(MinFz[T[t + c]], Fz);
			}
			// the two sections: a face is cave rock when a corner is the caves' wall, 2.5 m or more inside (U2 > 0)
			TArray<int32> Map[2]; Map[0].Init(-1, V.Num()); Map[1].Init(-1, V.Num());
			for (int32 t = 0; t + 2 < T.Num(); t += 3)
			{
				bool bCave = false;
				for (int32 c = 0; c < 3; ++c) { const int32 v = T[t + c]; bCave |= K[v] == 1 && (U2[v].X > 0.001f || MouthFloor(V[v], N[v])); }
				const int32 s = bCave ? 1 : 0;
				FDeepRockBuild::FSec& S = Out.S[s];
				for (int32 c = 0; c < 3; ++c)
				{
					const int32 v = T[t + c];
					if (Map[s][v] < 0)
					{
						Map[s][v] = S.V.Add(V[v]);
						S.N.Add(N[v]);
						S.U0.Add(Proj(V[v], N[v]));
						S.U2.Add(U2[v]);
						// (floors: the moss on the world's ground material, the damp floor on the cave rock; only where the point and every face
						// round it look up, never on a roof)
						const bool bFloor = K[v] == 1 && D[v].R > 0.f && (bOldNormals || MinFz[v] > 0.2f);
						if (s == 0)
						{
							S.U1.Add(U1[v]);
							// (2026-12-08, mouths blending into the hillside: a frame's faces looking up grow the hill's grass, in ragged patches with
							// trampled edges, instead of a bare grey slab with a straight top)
							float Gr = 0.f;
							if (K[v] == 2) Gr = Sm(0.5f, 0.85f, N[v].Z) * Sm(-0.45f, 0.15f, FMath::PerlinNoise3D(V[v] / 260.f + FVector(1.3f, -2.9f, 0.4f)));
							const float Mg = K[v] == 1 ? MouthGrass(V[v]) : 1.f;   // (the floor inside a mouth: the apron's grass blends out to bare rock within two metres)
							S.C.Add((bFloor && N[v].Z > 0.72f) ? FLinearColor(0.55f * Mg, 1.f - 0.25f * Mg, 0.f, 0.f) : FLinearColor(0.35f * Gr * (1.f - Gr) * 4.f * 0.5f, 1.f - Gr, 0.f, 0.f));
						}
						else
						{
							S.U1.Add(FVector2D::ZeroVector);
							// (2026-12-09: the floor colour from the frame in, no longer only past 1-4 m: M_DeepRock now makes the mouths' floors trodden
							// earth there, where the bare rock's top read as a pale slab in daylight)
							S.C.Add(FLinearColor(bFloor ? Sm(0.55f, 0.85f, N[v].Z) : 0.f, D[v].G, D[v].B, D[v].A));
						}
					}
					S.T.Add(Map[s][v]);
				}
			}
			(void)NV0;
		}
		B.MsBlocks = (FPlatformTime::Seconds() - T1) * 1000.0;
		if (!bServer && CVarDeepProxyDepth.GetValueOnAnyThread() > 0.f) ComputeProxy(B, Chunks);
		B.MsWall = (FPlatformTime::Seconds() - T0) * 1000.0;
	}

	// (2026-12-09, agent banker) the Mushroom cavern's glowing mushrooms, turned meshes in two sections: 0 the cap and its gills (M_DeepGem:
	// vertex red the glow, green a mottle, blue the pale hot glow of the gills), 1 the stem (M_Color). Xf: the foot, its scale (cap width, cap
	// width, height); bUpright: the cap stays over the foot and the stem bows (the tall ones, whose collision ball sits there), else the whole
	// mushroom leans with Xf's rotation (the small ones round them).
	struct FShroomBuf { TArray<FVector> V[2], N[2]; TArray<int32> T[2]; TArray<FLinearColor> C[2]; };
	void AddShroom(FShroomBuf& B, const FTransform& Xf, bool bUpright, uint32 Seed)
	{
		FRandomStream R(Seed);
		const FVector Foot = Xf.GetLocation(), Sc = Xf.GetScale3D();
		const float Wd = Sc.X, Ht = Sc.Z, Rc = 0.5f * Wd, Rs = FMath::Max(2.5f, 0.085f * Wd * R.FRandRange(0.85f, 1.15f));
		const FRotator Rot = Xf.Rotator();
		const FVector Bow = bUpright ? FVector(Rot.Pitch / 6.f, Rot.Roll / 6.f, 0.f) * 0.07f * Ht : FVector::ZeroVector;
		const FQuat Lean = bUpright ? FQuat::Identity : Xf.GetRotation();
		auto At = [&](const FVector& Local) { return Foot + Lean.RotateVector(Local); };
		auto Axis = [&](float t) { return Bow * (4.f * t * (1.f - t)); };   // (the stem's middle line: bowed, both ends over the foot)
		constexpr int32 NS = 18;
		const float Ph0 = R.FRandRange(0.f, 2.f * PI), Wob = R.FRandRange(0.02f, 0.06f);
		const float Z0 = Ht - 0.05f * Wd, Hc = Wd * R.FRandRange(0.2f, 0.3f);   // (the rim's height, the dome's)
		// one surface from rings of NS points (a ring of the same point closes an end), wound to face Out(point)
		auto Grid = [&](int32 s, const TArray<TArray<FVector>>& Rings, const TArray<TArray<FLinearColor>>& Cols, TFunctionRef<FVector(const FVector&)> Out)
		{
			const int32 Base = B.V[s].Num(), N = Rings[0].Num();
			for (int32 r = 0; r < Rings.Num(); ++r) for (int32 k = 0; k < N; ++k) { B.V[s].Add(Rings[r][k]); B.N[s].Add(FVector::ZeroVector); B.C[s].Add(Cols[r][k]); }
			for (int32 r = 0; r + 1 < Rings.Num(); ++r)
				for (int32 k = 0; k < N; ++k)
				{
					const int32 a = Base + r * N + k, b = Base + r * N + (k + 1) % N, c = Base + (r + 1) * N + (k + 1) % N, d = Base + (r + 1) * N + k;
					for (const FIntVector& Tr : { FIntVector(a, b, c), FIntVector(a, c, d) })
					{
						FIntVector Q = Tr;
						const FVector Fn = -FVector::CrossProduct(B.V[s][Q.Y] - B.V[s][Q.X], B.V[s][Q.Z] - B.V[s][Q.X]);
						if (Fn.SizeSquared() < 1.0e-6f) continue;
						if (FVector::DotProduct(Fn, Out((B.V[s][Q.X] + B.V[s][Q.Y] + B.V[s][Q.Z]) / 3.f)) < 0.f) Swap(Q.Y, Q.Z);
						const FVector Fo = -FVector::CrossProduct(B.V[s][Q.Y] - B.V[s][Q.X], B.V[s][Q.Z] - B.V[s][Q.X]);
						B.T[s].Append({ Q.X, Q.Y, Q.Z });
						B.N[s][Q.X] += Fo; B.N[s][Q.Y] += Fo; B.N[s][Q.Z] += Fo;
					}
				}
			for (int32 i = Base; i < B.V[s].Num(); ++i) { B.N[s][i] = B.N[s][i].GetSafeNormal(); if (B.N[s][i].IsNearlyZero()) B.N[s][i] = FVector::UpVector; }
		};
		const FVector CapMid = At(FVector(0.f, 0.f, Z0) + Axis(1.f));
		// the stem: flared foot, a little thinner at the top
		{
			TArray<TArray<FVector>> Rings; TArray<TArray<FLinearColor>> Cols;
			for (int32 j = 0; j <= 8; ++j)
			{
				const float t = j / 8.f, Z = -4.f + t * (Z0 + 0.06f * Wd + 4.f);
				const float Rr = Rs * (1.f + 0.7f * FMath::Pow(1.f - t, 4.f)) * (1.f - 0.15f * t);
				TArray<FVector>& Ring = Rings.AddDefaulted_GetRef(); TArray<FLinearColor>& Cr = Cols.AddDefaulted_GetRef();
				for (int32 k = 0; k < NS; ++k) { const float A = 2.f * PI * k / NS; Ring.Add(At(FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, Z) + Axis(t))); Cr.Add(FLinearColor::White); }
			}
			Grid(1, Rings, Cols, [&](const FVector& P) { const FVector L = Lean.UnrotateVector(P - Foot); const float t = FMath::Clamp(L.Z / FMath::Max(Ht, 1.f), 0.f, 1.f); FVector D = L - Axis(t); D.Z = 0.f; return Lean.RotateVector(D); });
		}
		// the cap: a dome from its crown to a rolled rim, wavering a little round the edge
		auto RimR = [&](float A) { return Rc * (1.f + Wob * FMath::Sin(3.f * A + Ph0) + 0.5f * Wob * FMath::Sin(5.f * A - 2.f * Ph0)); };
		{
			TArray<TArray<FVector>> Rings; TArray<TArray<FLinearColor>> Cols;
			constexpr int32 NR = 9, NC = 36;   // (36 round, the same as the gills, so the two share the tucked rim exactly)
			for (int32 i = 0; i <= NR; ++i)
			{
				const float u = float(i) / NR;   // (0 the crown, 0.8 the rim's widest, 1 tucked under)
				TArray<FVector>& Ring = Rings.AddDefaulted_GetRef(); TArray<FLinearColor>& Cr = Cols.AddDefaulted_GetRef();
				for (int32 k = 0; k < NC; ++k)
				{
					const float A = 2.f * PI * k / NC, Rk = RimR(A);
					float Rr, Z;
					if (u <= 0.8f) { const float Ph = u / 0.8f * 0.5f * PI; Rr = Rk * FMath::Pow(FMath::Sin(Ph), 0.75f); Z = Z0 + Hc * FMath::Cos(Ph); }
					else { const float w = (u - 0.8f) / 0.2f; Rr = Rk * (1.f - 0.05f * w); Z = Z0 - 0.045f * Wd * FMath::Sin(w * 0.5f * PI); }
					Ring.Add(At(FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, Z) + Axis(1.f)));
					// (glowing spots on a darker crown, the rim brightest)
					const float Spot = FMath::Sin(5.f * A + Ph0) * FMath::Sin(9.f * u * PI + 2.f * A - Ph0);
					Cr.Add(FLinearColor(FMath::Lerp(0.22f, 0.9f, FMath::Square(u)), 0.6f + 0.4f * Sm(0.25f, 0.75f, Spot), u > 0.85f ? 0.2f : 0.f, 1.f));
				}
			}
			Grid(0, Rings, Cols, [&](const FVector& P) { return P - (CapMid - Lean.RotateVector(FVector(0.f, 0.f, 0.3f * Wd))); });
		}
		// the gills: under the cap from the tucked rim in to the stem, in fine ridges, glowing pale
		{
			TArray<TArray<FVector>> Rings; TArray<TArray<FLinearColor>> Cols;
			constexpr int32 NG = 36;
			for (int32 i = 0; i <= 2; ++i)
			{
				const float w = i / 2.f;
				TArray<FVector>& Ring = Rings.AddDefaulted_GetRef(); TArray<FLinearColor>& Cr = Cols.AddDefaulted_GetRef();
				for (int32 k = 0; k < NG; ++k)
				{
					const float A = 2.f * PI * k / NG;
					const float Rr = FMath::Lerp(RimR(A) * 0.95f, Rs * 0.8f, w), Z = FMath::Lerp(Z0 - 0.045f * Wd, Z0 + 0.06f * Wd, w) + ((k & 1) && i == 1 ? 0.025f * Wd : 0.f);
					Ring.Add(At(FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, Z) + Axis(1.f)));
					Cr.Add(FLinearColor(1.f, (k & 1) ? 1.f : 0.7f, FMath::Lerp(0.5f, 0.2f, w), 1.f));
				}
			}
			Grid(0, Rings, Cols, [&](const FVector&) { return Lean.RotateVector(FVector(0.f, 0.f, -1.f)); });
		}
	}
}

// ------------------------------------------------------------------------------------------------ the actor
ADeepCaves::ADeepCaves()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADeepCaves::BeginPlay()
{
	Super::BeginPlay();
	if (!JeebDeep::Ready()) { SetActorTickEnabled(false); return; }
	// (2026-12-08, join time: the starting screen's world is only a backdrop circling the old village, 6 km from the mountain, and is thrown
	// away on joining a world: the rock is never seen there, so it is not built, about 25 s off every start)
	if (UJeebGameInstance::InMenu(this))
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP menu: behind the starting screen; the rock and its things are built on joining a world"));
		SetActorTickEnabled(false);
		return;
	}
	const bool bServer = IsNetMode(NM_DedicatedServer);
	BuildRock(bServer);
	BuildThings(bServer);
	if (bServer) SetActorTickEnabled(false);
}

void ADeepCaves::EndPlay(const EEndPlayReason::Type Why)
{
	if (PendingTask.IsValid()) PendingTask.Wait();   // (never leave the worker threads reading a world that is gone)
	Pending.Reset();
	Super::EndPlay(Why);
}

void ADeepCaves::BuildRock(bool bServer)
{
	if (!bServer)
	{
		GroundMat = AWorldTerrain::SharedGround(GetWorld());
		if (UMaterialInterface* Dm = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Caves/M_DeepRock.M_DeepRock"))) DeepRockMat = UMaterialInstanceDynamic::Create(Dm, this);
		else UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP no /Game/Caves/M_DeepRock (Tools/BuildDeepRock.ps1): the cave rock takes the world's ground material"));
	}
	// (2026-12-08, join time, the brief: building the rock was 21-25 s of a 54 s join, close to the server's 60 s cut-off) a player joining a
	// world builds it on worker threads after the join: the caves are far from anywhere a player starts, and Tick finishes it at once if this
	// player is near them. A server (collision for everyone) and a standalone game (tests, pictures) build it here, before play.
	if (IsNetMode(NM_Client) && CVarDeepAsync.GetValueOnGameThread() != 0)
	{
		Pending = MakeShared<FDeepRockBuild, ESPMode::ThreadSafe>();
		PendingStart = FPlatformTime::Seconds();
		TSharedPtr<FDeepRockBuild, ESPMode::ThreadSafe> P = Pending;
		P->bBackground = true;
		PendingTask = Async(EAsyncExecution::Thread, [P]() { ComputeRock(*P, false); });
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP rock: building on worker threads after the join"));
		return;
	}
	FDeepRockBuild B;
	ComputeRock(B, bServer);
	MakeRock(B, bServer);
}

void ADeepCaves::FinishRockNow(const TCHAR* Why)
{
	if (!Pending.IsValid()) return;
	const double W0 = FPlatformTime::Seconds();
	if (PendingTask.IsValid()) PendingTask.Wait();
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP rock: finished now (%s): waited %.0f ms"), Why, (FPlatformTime::Seconds() - W0) * 1000.0);
	bRockAllNow = true;
	MakeRock(*Pending, false);
}

void ADeepCaves::MakeRock(FDeepRockBuild& B, bool bServer)
{
	const double T0 = FPlatformTime::Seconds();
	// (a build made after the join is turned into meshes a few blocks a frame, so the game does not stop for it; FinishRockNow makes the rest)
	const int32 Last = B.Blocks.Num();
	for (; B.Made < Last; ++B.Made)
	{
		FDeepRockBuild::FBlock& Bk = B.Blocks[B.Made];
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(RootComponent);
		PM->bUseAsyncCooking = true;
		PM->RegisterComponent();
		for (int32 s = 0; s < 2; ++s)
		{
			FDeepRockBuild::FSec& S = Bk.S[s];
			if (S.T.Num() == 0) continue;
			PM->CreateMeshSection_LinearColor(s, S.V, S.T, S.N, S.U0, S.U1, S.U2, TArray<FVector2D>(), S.C, TArray<FProcMeshTangent>(), true);
		}
		PM->SetCollisionProfileName(TEXT("BlockAll"));
		PM->ComponentTags.Add(FName(TEXT("JeebCave")));
		// (lighting channels below: channel 1, the torches and glows, light only the rock, the things in it and people)
		// (the sun gets in only at the mouths: the ground over the rest shadows it, so the rock deeper in casts none, which saves the sun's
		// shadow maps drawing 800 thousand hidden triangles)
		// (2026-12-11: all the rock casts shadows again, for the pool's shadowed torches (jeeb.Deep.Shadows). The rock deep in is on lighting
		// channel 1 only, and the engine pairs a light with a caster only when they share a channel (LightSceneInfo, the VSM pass too), so
		// the sun still never draws it.)
		PM->SetCastShadow(!bServer);
		// (2026-12-07 polish: rock away from the mouths casts no shadow, so it no longer takes the sun either (channel 0 off); see SunReaches)
		PM->SetLightingChannels(SunReaches(Bk.Box), true, false);
		PM->bCastShadowAsTwoSided = true;
		if (!bServer)
		{
			if (GroundMat) PM->SetMaterial(0, GroundMat);
			UMaterialInterface* Cave = (DeepRockMat && CVarDeepNewRock.GetValueOnGameThread() != 0) ? static_cast<UMaterialInterface*>(DeepRockMat) : GroundMat.Get();
			if (Cave) PM->SetMaterial(1, Cave);
			if (!Bk.bHood) { PM->SetCachedMaxDrawDistance(14000.f); PM->LDMaxDrawDistance = 14000.f; }
		}
		else PM->SetVisibility(false);
		Rock.Add(PM);
		RockCentres.Add(PM->Bounds.Origin);
		Bk = FDeepRockBuild::FBlock();   // (its arrays are in the mesh now)
		if (Pending.IsValid() && B.Made + 1 < Last && FPlatformTime::Seconds() - T0 > 0.012 && !bRockAllNow) { ++B.Made; B.MsMake += (FPlatformTime::Seconds() - T0) * 1000.0; return; }
	}
	// the hidden shadow shell (ComputeProxy): drawn only into shadows, of lights on channel 1 (the carried light, shadowed cave lights)
	for (FDeepRockBuild::FProxy& Px : B.Proxy)
	{
		if (Px.T.Num() == 0) continue;
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(RootComponent);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetGenerateOverlapEvents(false);
		PM->SetCanEverAffectNavigation(false);
		PM->SetVisibility(false);
		PM->bCastHiddenShadow = true;
		PM->bCastShadowAsTwoSided = true;
		PM->bAffectDynamicIndirectLighting = false;
		PM->bAffectDistanceFieldLighting = false;
		PM->CastShadow = true;
		PM->LightingChannels.bChannel0 = false; PM->LightingChannels.bChannel1 = true; PM->LightingChannels.bChannel2 = false;
		PM->ComponentTags.Add(FName(TEXT("JeebCaveShadow")));
		PM->RegisterComponent();
		PM->CreateMeshSection(0, Px.V, Px.T, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		RockProxy.Add(PM);
	}
	if (B.Proxy.Num()) UE_LOG(LogTemp, Log, TEXT("JEEBDEEP shadow shell: %d meshes, %d triangles (%.0f cm into the rock, %.0f cm grid), worked out in %.0f ms"),
		RockProxy.Num(), B.ProxyTris, CVarDeepProxyDepth.GetValueOnGameThread(), VS * FMath::Clamp(CVarDeepProxyGrid.GetValueOnGameThread(), 1, 4), B.MsProxy);
	B.Proxy.Empty();
	CasterMode = -1;   // (Tick sets who casts)
	B.MsMake += (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP seal: %d grid points of passage air near the ground closed to rock%s"), GSealed, GSealOff ? TEXT(" (OFF: -OldDeepRock)") : TEXT(""));
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mesh: %d chunks of %d, %d meshes, %d triangles, in %.0f ms; hash=%08x; %d speck triangles dropped"), B.ChunksUsed, B.ChunksAll, Rock.Num(), B.AllTris, B.MsWall + B.MsMake, B.MeshHash, B.Specks);
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP winding: %d quads wound by their cells' order where the old shape test turned them into the air (holes seen from below)%s"), B.Twisted, GOldWinding ? TEXT("; -DeepOldNormals: the old winding kept") : TEXT(""));
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP time: worked out in %.0f ms (cpu: field %.0f, surface %.0f, points %.0f ms; blocks %.0f ms), meshes made in %.0f ms on the game thread%s"),
		B.MsWall, B.MsField, B.MsMesh, B.MsVerts, B.MsBlocks, B.MsMake, Pending.IsValid() ? *FString::Printf(TEXT(", %.1f s after the join's world build"), FPlatformTime::Seconds() - PendingStart) : TEXT(""));
	if (!bServer)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEP normals: %d faces checked; %d had a corner's normal against the face (%d corners given their faces' mean, %d split at folds, %d given the face's own); after: %d; %d moss points on faces looking down (old rule)"),
			B.Faces, B.BadBefore, B.Reset, B.Split, B.Flat, B.BadAfter, B.MossDown);
		if (B.BadAfter > 0) UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP normals: %d faces still have a corner's normal against them: the cave rock will show lit specks"), B.BadAfter);
	}
	Pending.Reset();
	GRockMade = true;
}

void ADeepCaves::BuildThings(bool bServer)
{
	// the chests (server and players alike: HouseLoot names them by their spot)
	UStaticMesh* ChestMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Interior/Chest/SM_Int_Chest.SM_Int_Chest"));
	TArray<FProp> Props = GProps;
	for (int32 i = 0; i < GChests.Num(); ++i)
	{
		const FChest& Ch = GChests[i];
		JeebHouseLoot::AddBox(this, TEXT("Deeps"), i, JeebHouseLoot::EBoxKind::Chest, Ch.Xf, Ch.RoomMid, Ch.Xf.GetLocation().Z);
		FProp P; P.Mesh = TEXT("/Game/Interior/Chest/SM_Int_Chest.SM_Int_Chest"); P.Xf = Ch.Xf; P.bCollide = true; Props.Add(P);
	}
	(void)ChestMesh;
	// the props, one instanced set per mesh and look
	UMaterialInterface* ColorBase = bServer ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	UMaterialInterface* GlowBase = bServer ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_CaveCrystal.M_CaveCrystal"));
	UMaterialInterface* GemBase = bServer ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Caves/M_DeepGem.M_DeepGem"));   // (2026-12-09: crystals and mushroom caps)
	if (!GemBase) GemBase = GlowBase;
	TMap<FString, UInstancedStaticMeshComponent*> ByKey;
	int32 Missing = 0;
	auto SunAt = [](const FVector& P) { return SunReaches(FBox(P - FVector(300.f), P + FVector(300.f))); };   // (see SunReaches)
	auto SetFor = [&](const FString& MeshPath, const FString& Mat, const FLinearColor& Col, float Glow, bool bCollide, bool bSun) -> UInstancedStaticMeshComponent*
	{
		const FString K = FString::Printf(TEXT("%s|%s|%s|%.2f|%d|%d"), *MeshPath, *Mat, *Col.ToString(), Glow, bCollide ? 1 : 0, bSun ? 1 : 0);
		if (UInstancedStaticMeshComponent** F = ByKey.Find(K)) return *F;
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *MeshPath);
		if (!M) { ++Missing; UE_LOG(LogTemp, Warning, TEXT("JEEBDEEP missing mesh %s"), *MeshPath); ByKey.Add(K, nullptr); return nullptr; }
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this);
		I->SetupAttachment(RootComponent);
		I->SetStaticMesh(M);
		I->SetMobility(EComponentMobility::Static);
		I->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (bCollide) I->SetCollisionProfileName(TEXT("BlockAll"));
		I->SetCastShadow(false);
		I->SetLightingChannels(bSun, true, false);
		I->SetCachedMaxDrawDistance(7000.f); I->LDMaxDrawDistance = 7000.f;
		if (!bServer)
		{
			if (Mat == TEXT("color") && ColorBase) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorBase, this); D->SetVectorParameterValue(TEXT("Color"), Col); I->SetMaterial(0, D); }
			else if (Mat == TEXT("glow") && GlowBase) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(GlowBase, this); D->SetVectorParameterValue(TEXT("Tint"), Col); D->SetVectorParameterValue(TEXT("Color"), Col); D->SetScalarParameterValue(TEXT("Glow"), Glow); I->SetMaterial(0, D); }
			else if (Mat.StartsWith(TEXT("/Game"))) { if (UMaterialInterface* Mi = LoadObject<UMaterialInterface>(nullptr, *Mat)) for (int32 s = 0; s < FMath::Max(1, M->GetStaticMaterials().Num()); ++s) I->SetMaterial(s, Mi); }
		}
		else I->SetVisibility(false);
		I->RegisterComponent();
		Sets.Add(I);
		ByKey.Add(K, I);
		return I;
	};
	TMap<FString, FShroomBuf> Shrooms; TMap<FString, FLinearColor> ShroomCol; int32 NShroom = 0;
	for (const FProp& P : Props)
	{
		if (P.Mat == TEXT("shroom"))
		{
			if (bServer) continue;
			const FString K = P.Col.ToString();
			AddShroom(Shrooms.FindOrAdd(K), P.Xf, P.Xf.GetScale3D().Z > 60.f, 8311u + 97u * uint32(NShroom++));
			ShroomCol.Add(K, P.Col);
			continue;
		}
		if (P.Mesh == TEXT("water"))
		{
			if (bServer) continue;
			// (a still pool: a flat disc of the world's water)
			UProceduralMeshComponent* Wm = NewObject<UProceduralMeshComponent>(this);
			Wm->SetupAttachment(RootComponent);
			Wm->RegisterComponent();
			TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> U;
			V.Add(P.Xf.GetLocation()); N.Add(FVector::UpVector); U.Add(FVector2D(V[0].X / 1000.f, V[0].Y / 1000.f));
			constexpr int32 NR = 40;
			for (int32 k = 0; k < NR; ++k) { const FVector Q = P.Xf.TransformPosition(FVector(FMath::Cos(2.f * PI * k / NR), FMath::Sin(2.f * PI * k / NR), 0.f)); V.Add(Q); N.Add(FVector::UpVector); U.Add(FVector2D(Q.X / 1000.f, Q.Y / 1000.f)); }
			for (int32 k = 0; k < NR; ++k) T.Append({ 0, 1 + (k + 1) % NR, 1 + k });
			Wm->CreateMeshSection(0, V, T, N, U, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Wm->SetCastShadow(false);
			Wm->SetLightingChannels(SunAt(P.Xf.GetLocation()), true, false);
			if (UMaterialInterface* Wmat = JeebWaterLook::Material()) Wm->SetMaterial(0, Wmat);
			continue;
		}
		if (P.Mat == TEXT("color") || P.Mat == TEXT("glow") || P.Mat == TEXT("hidden"))
		{
			// (plain parts: M_Color and M_CaveCrystal are not made for instanced meshes)
			if (bServer && !P.bCollide) continue;
			UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *P.Mesh);
			if (!M) { ++Missing; continue; }
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(M);
			C->SetWorldTransform(P.Xf);
			C->SetCollisionEnabled(P.bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			if (P.bCollide) C->SetCollisionProfileName(TEXT("BlockAll"));
			C->SetCastShadow(false);
			C->SetLightingChannels(SunAt(P.Xf.GetLocation()), true, false);
			C->SetCachedMaxDrawDistance(7000.f); C->LDMaxDrawDistance = 7000.f;
			if (P.Mat == TEXT("hidden")) C->SetVisibility(false);   // (collision only: a tall mushroom's cap, drawn by its turned mesh)
			else if (!bServer)
			{
				UMaterialInterface* Base = P.Mat == TEXT("color") ? ColorBase : GlowBase;
				if (Base) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, this); D->SetVectorParameterValue(TEXT("Color"), P.Col); D->SetVectorParameterValue(TEXT("Tint"), P.Col); D->SetScalarParameterValue(TEXT("Glow"), P.Glow); C->SetMaterial(0, D); }
			}
			else C->SetVisibility(false);
			C->RegisterComponent();
			continue;
		}
		if (UInstancedStaticMeshComponent* I = SetFor(P.Mesh, P.Mat, P.Col, P.Glow, P.bCollide, SunAt(P.Xf.GetLocation()))) I->AddInstance(P.Xf, true);
	}
	// (2026-12-09) the mushrooms: one turned mesh per cap colour, the caps and gills glowing on M_DeepGem, the stems pale on M_Color
	int32 ShroomTris = 0;
	for (TPair<FString, FShroomBuf>& Sp : Shrooms)
	{
		FShroomBuf& Sb = Sp.Value;
		const FLinearColor Col = ShroomCol[Sp.Key];
		UProceduralMeshComponent* G = NewObject<UProceduralMeshComponent>(this);
		G->SetupAttachment(RootComponent);
		G->RegisterComponent();
		for (int32 s = 0; s < 2; ++s)
		{
			G->CreateMeshSection_LinearColor(s, Sb.V[s], Sb.T[s], Sb.N[s], TArray<FVector2D>(), Sb.C[s], TArray<FProcMeshTangent>(), false);
			ShroomTris += Sb.T[s].Num() / 3;
		}
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->SetCastShadow(false);
		G->SetLightingChannels(Sb.V[0].Num() ? SunAt(Sb.V[0][0]) : false, true, false);
		const FLinearColor Deep = FMath::Lerp(Col, JeebCaves::CrystalTint(Col), 0.5f);   // (between the soft cap colour and its pure tint: rich, not neon)
		if (GemBase)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(GemBase, this);
			M->SetVectorParameterValue(TEXT("Tint"), Deep); M->SetVectorParameterValue(TEXT("Color"), Deep);
			M->SetScalarParameterValue(TEXT("Glow"), 1.1f); M->SetScalarParameterValue(TEXT("Rough"), 0.45f); M->SetScalarParameterValue(TEXT("Rim"), 0.5f);
			G->SetMaterial(0, M);
		}
		if (ColorBase)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(ColorBase, this);
			M->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FLinearColor(0.6f, 0.57f, 0.5f), Deep, 0.08f));
			G->SetMaterial(1, M);
		}
	}
	if (NShroom) UE_LOG(LogTemp, Log, TEXT("JEEBDEEP mushrooms: %d turned (caps, gills, stems), %d triangles in %d meshes"), NShroom, ShroomTris, Shrooms.Num());
	// the wall torches and their flames (no collision, high on the wall)
	if (!bServer)
	{
		for (const FTransform& Xf : GTorches)
		{
			const bool bSun = SunAt(Xf.GetLocation());
			UInstancedStaticMeshComponent* Tm = SetFor(TEXT("/Game/TownDecor/SM_TorchWall.SM_TorchWall"), TEXT(""), FLinearColor::White, 0.f, false, bSun);
			UInstancedStaticMeshComponent* Fm = SetFor(TEXT("/Game/TownDecor/SM_TorchWallFlame.SM_TorchWallFlame"), TEXT(""), FLinearColor::White, 0.f, false, bSun);
			if (Tm) Tm->AddInstance(Xf, true);
			if (Fm) { Fm->AddInstance(Xf, true); Fm->SetCachedMaxDrawDistance(9000.f); Fm->LDMaxDrawDistance = 9000.f; }
		}
		// the crystals: six-sided prisms with a pointed tip (as the old caves')
		// (2026-12-08, AAA pass, the brief: "the pale crystals should glow with rich colour") they glowed at 2.5, which the cave's raised
		// exposure took past white: pale. Now a deeper tint (each channel of CrystalTint to the power 1.6), a gentler glow
		// (jeeb.Deep.CrystalGlow, live) and a glow that runs from dim at the foot to bright at the tip (vertex red 0.3 .. 1), so each
		// crystal holds its colour and reads as lit from inside.
		TMap<FString, int32> ByCol;
		TArray<TArray<FVector>> Vs, Ns; TArray<TArray<int32>> Ts; TArray<TArray<FLinearColor>> Cs; TArray<FLinearColor> Cols; TArray<bool> Suns;
		FRandomStream R(919);
		for (const FCrystal& Cr : GCrystals)
		{
			const bool bSun = SunAt(Cr.At);
			const FString K = Cr.Col.ToString() + (bSun ? TEXT("|sun") : TEXT(""));
			int32* Gi = ByCol.Find(K);
			if (!Gi) { Gi = &ByCol.Add(K, Vs.Num()); Vs.AddDefaulted(); Ns.AddDefaulted(); Ts.AddDefaulted(); Cs.AddDefaulted(); Cols.Add(Cr.Col); Suns.Add(bSun); }
			TArray<FVector>& V = Vs[*Gi]; TArray<FVector>& N = Ns[*Gi]; TArray<int32>& T = Ts[*Gi]; TArray<FLinearColor>& Cc = Cs[*Gi];
			const FVector Up = Cr.Up, Ax = FVector::CrossProduct(Up, FMath::Abs(Up.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), Ay = FVector::CrossProduct(Up, Ax);
			const float Rad = 14.f * Cr.Size * R.FRandRange(0.8f, 1.2f), Ln = 70.f * Cr.Size * R.FRandRange(0.8f, 1.3f), Tip = Ln * R.FRandRange(0.28f, 0.4f);
			const FVector Foot = Cr.At - Up * 12.f * Cr.Size, TopP = Foot + Up * Ln;
			const float Own = R.FRandRange(0.75f, 1.f);
			// (2026-12-09, agent banker: gems, not pale sticks. Each crystal is an uneven six-sided prism, a little narrower at the top, its point
			// off the middle; every facet has its own brightness (vertex green) and the last third glows toward a pale hot core (vertex blue),
			// on M_DeepGem, which lights the facets' edges more than their faces)
			const FVector Point = TopP + Up * Tip + (Ax * R.FRandRange(-0.25f, 0.25f) + Ay * R.FRandRange(-0.25f, 0.25f)) * Rad;
			const float Taper = R.FRandRange(0.72f, 0.88f);
			auto Along = [&](const FVector& P) { return FMath::Clamp(float(FVector::DotProduct(P - Foot, Up)) / (Ln + Tip), 0.f, 1.f); };
			auto Face = [&](const FVector& A, const FVector& B, const FVector& C, float Facet)
			{
				const FVector Nn = -FVector::CrossProduct(B - A, C - A).GetSafeNormal();
				const int32 I = V.Num();
				V.Append({ A, B, C }); N.Append({ Nn, Nn, Nn }); T.Append({ I, I + 1, I + 2 });
				for (const FVector* P : { &A, &B, &C })
				{
					const float Al = Along(*P);
					Cc.Add(FLinearColor(Own * FMath::Lerp(0.3f, 1.f, Al), Facet, 0.6f * Sm(0.72f, 1.f, Al), 1.f));
				}
			};
			const float Tw = R.FRandRange(0.f, PI);
			float Rk[6];
			for (int32 k = 0; k < 6; ++k) Rk[k] = Rad * R.FRandRange(0.85f, 1.15f);
			for (int32 k = 0; k < 6; ++k)
			{
				const float A0 = Tw + 2.f * PI * k / 6.f, A1 = Tw + 2.f * PI * (k + 1) / 6.f;
				const FVector D0 = Ax * FMath::Cos(A0) + Ay * FMath::Sin(A0), D1 = Ax * FMath::Cos(A1) + Ay * FMath::Sin(A1);
				const FVector F0 = Foot + D0 * Rk[k], F1 = Foot + D1 * Rk[(k + 1) % 6], T0 = TopP + D0 * Rk[k] * Taper, T1 = TopP + D1 * Rk[(k + 1) % 6] * Taper;
				const float Side = R.FRandRange(0.62f, 1.f), Cap = R.FRandRange(0.8f, 1.f);
				Face(F0, T0, T1, Side); Face(F0, T1, F1, Side); Face(T0, Point, T1, Cap);
			}
		}
		for (int32 g = 0; g < Vs.Num(); ++g)
		{
			UProceduralMeshComponent* G = NewObject<UProceduralMeshComponent>(this);
			G->SetupAttachment(RootComponent);
			G->RegisterComponent();
			G->CreateMeshSection_LinearColor(0, Vs[g], Ts[g], Ns[g], TArray<FVector2D>(), Cs[g], TArray<FProcMeshTangent>(), false);
			G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			G->SetCastShadow(false);
			G->SetLightingChannels(Suns[g], true, false);
			if (GemBase)
			{
				const FLinearColor Ti = JeebCaves::CrystalTint(Cols[g]);
				const FLinearColor Deep(FMath::Pow(Ti.R, 1.6f), FMath::Pow(Ti.G, 1.6f), FMath::Pow(Ti.B, 1.6f), 1.f);
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(GemBase, this);
				M->SetVectorParameterValue(TEXT("Tint"), Deep); M->SetVectorParameterValue(TEXT("Color"), Deep);
				M->SetScalarParameterValue(TEXT("Glow"), CVarDeepCrystalGlow.GetValueOnGameThread());
				G->SetMaterial(0, M);
				CrystalMats.Add(M);
			}
		}
		// (2026-12-08, AAA pass) a soft haze of light round each wall torch's flame (the game has no volumetric fog: a ball of soft glow,
		// brightest in its middle and gone at its rim, M_GlimmerOrb, 70 cm across, clear of the wall)
		if (UMaterialInterface* Orb = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_GlimmerOrb.M_GlimmerOrb")))
			if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				HaloMat = UMaterialInstanceDynamic::Create(Orb, this);
				HaloMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, 0.42f, 0.13f));
				HaloMat->SetScalarParameterValue(TEXT("Intensity"), 0.22f * CVarDeepHaze.GetValueOnGameThread());
				UInstancedStaticMeshComponent* Hz = NewObject<UInstancedStaticMeshComponent>(this);
				Hz->SetupAttachment(RootComponent);
				Hz->SetStaticMesh(Ball);
				Hz->SetMobility(EComponentMobility::Static);
				Hz->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Hz->SetCastShadow(false);
				Hz->SetMaterial(0, HaloMat);
				Hz->SetCachedMaxDrawDistance(5000.f); Hz->LDMaxDrawDistance = 5000.f;
				Hz->RegisterComponent();
				for (const FTransform& Xf : GTorches) Hz->AddInstance(FTransform(FRotator::ZeroRotator, Xf.TransformPosition(FVector(0.f, 50.f, 104.f)), FVector(0.66f, 0.66f, 0.8f)), true);
				Sets.Add(Hz);
			}
		// (2026-12-08, AAA pass) little stalactites and hanging roots just inside the mouths (looks only, high over the floor: no collision)
		{
			TArray<FVector> Sv, Sn, Rv, Rn; TArray<int32> St, Rt; TArray<FLinearColor> Sc; TArray<FVector2D> Su, Ru, Su2;
			for (const FHang& Hg : GHangs)
			{
				FRandomStream Rs(int32(Hg.Seed & 0x7fffffff));
				const bool bRoot = Hg.Kind == 1;
				const int32 Sides = bRoot ? 5 : 8, Rings = bRoot ? 9 : 6;
				// (a root wanders as it hangs; a stalactite leans a little)
				const FVector2D Lean(Rs.FRandRange(-0.12f, 0.12f), Rs.FRandRange(-0.12f, 0.12f));
				const float Ph = Rs.FRandRange(0.f, 2.f * PI), Wv = bRoot ? Rs.FRandRange(3.f, 9.f) : 0.f;
				float Near = 1.0e9f; for (const FMouth& M : GMouths) Near = FMath::Min(Near, FVector::Dist(Hg.At, M.At + FVector(0.f, 0.f, 200.f)));
				const float In = Sm(250.f, 900.f, Near);   // (how deep inside, as the rock's U2)
				TArray<FVector>& V = bRoot ? Rv : Sv; TArray<FVector>& N = bRoot ? Rn : Sn; TArray<int32>& T = bRoot ? Rt : St;
				const int32 Base = V.Num();
				for (int32 r = 0; r <= Rings; ++r)
				{
					const float F = float(r) / Rings;   // 0 at the roof (15 cm into the rock), 1 at the tip
					const float Z = -15.f + F * (Hg.Len + 15.f);
					const FVector C = Hg.At + FVector(Lean.X * Z + Wv * FMath::Sin(Ph + F * 5.f), Lean.Y * Z + Wv * FMath::Cos(Ph * 1.3f + F * 4.f), -Z);
					const float Rr = bRoot ? Hg.Rad * FMath::Lerp(1.f, 0.35f, F) : Hg.Rad * FMath::Pow(1.f - 0.93f * F, 1.4f) * (1.f + 0.12f * FMath::Sin(Ph + F * 9.f));
					for (int32 k = 0; k < Sides; ++k)
					{
						const float A = 2.f * PI * k / Sides;
						const FVector Rd(FMath::Cos(A), FMath::Sin(A), 0.f);
						const float Bump = bRoot ? 1.f : 1.f + 0.1f * FMath::Sin(A * 3.f + Ph);
						V.Add(C + Rd * Rr * Bump);
						N.Add((Rd + FVector(0.f, 0.f, bRoot ? 0.f : -0.35f)).GetSafeNormal());
						if (bRoot) Ru.Add(FVector2D(float(k) / Sides, F * Hg.Len / 40.f));
						else { Sc.Add(FLinearColor(0.f, FMath::Lerp(0.15f, 0.9f, F * F), 0.f, 0.f)); Su.Add(FVector2D::ZeroVector); Su2.Add(FVector2D(In, 0.f)); }
					}
				}
				// (the tip)
				const FVector TipAt = Hg.At + FVector(Lean.X * Hg.Len + Wv * FMath::Sin(Ph + 5.f), Lean.Y * Hg.Len + Wv * FMath::Cos(Ph * 1.3f + 4.f), -Hg.Len - (bRoot ? 1.f : 6.f));
				const int32 TipI = V.Add(TipAt); N.Add(FVector(0.f, 0.f, -1.f));
				if (bRoot) Ru.Add(FVector2D(0.5f, Hg.Len / 40.f)); else { Sc.Add(FLinearColor(0.f, 1.f, 0.f, 0.f)); Su.Add(FVector2D::ZeroVector); Su2.Add(FVector2D(In, 0.f)); }
				auto Tri = [&](int32 a, int32 b, int32 c, const FVector& Out)
				{
					// (wound so the face looks outward, as every mesh here: its normal is minus the cross product)
					if (FVector::DotProduct(-FVector::CrossProduct(V[b] - V[a], V[c] - V[a]), Out) < 0.f) Swap(b, c);
					T.Append({ a, b, c });
				};
				for (int32 r = 0; r < Rings; ++r)
					for (int32 k = 0; k < Sides; ++k)
					{
						const int32 a = Base + r * Sides + k, b = Base + r * Sides + (k + 1) % Sides, c = a + Sides, d = b + Sides;
						const FVector Out = N[a] + N[b];
						Tri(a, c, d, Out); Tri(a, d, b, Out);
					}
				for (int32 k = 0; k < Sides; ++k) Tri(Base + Rings * Sides + k, TipI, Base + Rings * Sides + (k + 1) % Sides, N[Base + Rings * Sides + k] + FVector(0.f, 0.f, -1.f));
			}
			auto Hang = [&](TArray<FVector>& V, TArray<int32>& T, TArray<FVector>& N, const TArray<FVector2D>& U, const TArray<FVector2D>& U2, const TArray<FLinearColor>& C, UMaterialInterface* Mat)
			{
				if (T.Num() == 0) return;
				UProceduralMeshComponent* G = NewObject<UProceduralMeshComponent>(this);
				G->SetupAttachment(RootComponent);
				G->RegisterComponent();
				G->CreateMeshSection_LinearColor(0, V, T, N, U, TArray<FVector2D>(), U2, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
				G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				G->SetCastShadow(true);
				G->SetLightingChannels(true, true, false);
				G->SetCachedMaxDrawDistance(6000.f); G->LDMaxDrawDistance = 6000.f;
				if (Mat) G->SetMaterial(0, Mat);
			};
			// (the stalactites in the cave rock's own material, wet toward the tip; the roots in the logs' bark, else a dark root brown)
			Hang(Sv, St, Sn, Su, Su2, Sc, DeepRockMat ? static_cast<UMaterialInterface*>(DeepRockMat) : GroundMat.Get());
			UMaterialInterface* Bark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_LogBark.M_LogBark"));
			if (!Bark && ColorBase) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorBase, this); D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.06f, 0.04f, 0.025f)); Bark = D; }
			Hang(Rv, Rt, Rn, Ru, TArray<FVector2D>(), TArray<FLinearColor>(), Bark);
		}
		// (2026-12-08, AAA pass) drips: a few drops falling near this machine's camera where there is light (TickLooks moves them; each a
		// moving component, so TSR has its motion and draws no ghost trail)
		if (UMaterialInterface* Orb = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_GlimmerOrb.M_GlimmerOrb")))
			if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				UMaterialInstanceDynamic* Dm = UMaterialInstanceDynamic::Create(Orb, this);
				Dm->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.75f, 0.85f, 1.f));
				Dm->SetScalarParameterValue(TEXT("Intensity"), 1.2f);
				for (int32 i = 0; i < 10; ++i)
				{
					UStaticMeshComponent* Dc = NewObject<UStaticMeshComponent>(this);
					Dc->SetupAttachment(RootComponent);
					Dc->SetStaticMesh(Ball);
					Dc->SetMobility(EComponentMobility::Movable);
					Dc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Dc->SetCastShadow(false);
					Dc->SetMaterial(0, Dm);
					Dc->SetVisibility(false);
					Dc->SetWorldScale3D(FVector(0.014f, 0.014f, 0.03f));
					Dc->RegisterComponent();
					DripBits.Add(Dc);
					Falls.AddDefaulted();
				}
			}
		// the pool of lights
		Srcs = GLights;
		const int32 NP = FMath::Clamp(CVarDeepLights.GetValueOnGameThread(), 0, 64);
		for (int32 i = 0; i < NP; ++i)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetupAttachment(RootComponent);
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetCastShadows(false);
			L->SetLightingChannels(false, true, false);
			L->SetSourceRadius(15.f);
			L->SetVisibility(false);
			L->RegisterComponent();
			Pool.Add(L); PoolSrc.Add(-1);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBDEEP things built: %d sets, %d chests, %d torches, %d light spots, pool of %d (%d meshes missing)"), Sets.Num(), GChests.Num(), GTorches.Num(), Srcs.Num(), Pool.Num(), Missing);
}

void ADeepCaves::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	const double FireT = GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (this machine's own view: looks, and when its own rock must be ready)
	// (2026-12-08, join time) the rock built after the join: its meshes a few blocks a frame once the worker threads are done; at once if this
	// player is near the caves (inside them, or within 90 m of a mouth) so its own collision is there before it can get in
	if (Pending.IsValid())
	{
		const APawn* Me = Pc ? Pc->GetPawn() : nullptr;
		bool bNear = false;
		if (Me)
		{
			const FVector P = Me->GetActorLocation();
			if (GAll.ExpandBy(9000.f).IsInside(P))
			{
				bNear = P.Z < H(P.X, P.Y) - 250.f;
				for (const FMouth& M : GMouths) bNear |= FVector::DistSquared(P, M.At) < FMath::Square(9000.f);
			}
		}
		if (bNear) FinishRockNow(TEXT("this player is near the caves"));
		else if (PendingTask.IsReady()) MakeRock(*Pending, false);
	}
	TickLooks(Dt);
	// (2026-12-11) who casts the caves' shadows: the drawn rock, or with jeeb.Light.CarryShadows 2 and a shell built (jeeb.Deep.ProxyDepth) the hidden shell.
	// The rock at the mouths (lighting channel 0, the sun's) always casts, for the sun.
	if (RockProxy.Num())
	{
		static IConsoleVariable* CarryCv = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Light.CarryShadows"));
		const int32 Mode = (CarryCv && CarryCv->GetInt() == 2) ? 0 : 1;   // (0 the shell, 1 the drawn rock)
		if (Mode != CasterMode)
		{
			CasterMode = Mode;
			for (UProceduralMeshComponent* R : Rock) if (R && !R->LightingChannels.bChannel0) R->SetCastShadow(Mode == 1);
			for (UProceduralMeshComponent* R : RockProxy) if (R) R->SetCastShadow(Mode == 0);
		}
	}
	if (!Pc || !Pc->PlayerCameraManager || Pool.Num() == 0) return;
	const FVector Cam = Pc->PlayerCameraManager->GetCameraLocation();
	const float Near = CVarDeepNear.GetValueOnGameThread();
	PickIn -= Dt;
	// (2026-12-11, owner: "Where is this light coming from in the cave?" -CaveCheck measured 658 of the 751 cave lights lighting rock that
	// faces them but is hidden from them by rock: the pool's lights cast no shadow, so a torch lit the far wall round a bend or of the next
	// passage through the rock, a sharp warm crescent in the dark. The first jeeb.Deep.Shadows slots of the pool now cast shadows and go
	// to the nearest sources (all the rock casts shadows now; deep rock is on lighting channel 1 only, and the engine draws a caster only
	// into the shadows of lights sharing a channel, so the sun's shadow maps still never draw it). A change of the count turns every light
	// off for one pick first: a light's shadows are never changed while it is lit.)
	const int32 NS = FMath::Clamp(CVarDeepShadows.GetValueOnGameThread(), 0, Pool.Num());
	if (NS != ShadowSlots && PickIn <= 0.f)
	{
		bool bAnyLit = false;
		for (int32 i = 0; i < Pool.Num(); ++i) if (PoolSrc[i] >= 0 || Pool[i]->IsVisible()) { bAnyLit = true; PoolSrc[i] = -1; Pool[i]->SetVisibility(false); }
		if (!bAnyLit) { for (int32 i = 0; i < Pool.Num(); ++i) Pool[i]->SetCastShadows(i < NS); ShadowSlots = NS; }
		PickIn = bAnyLit ? 0.05f : 0.f;
	}
	if (PickIn <= 0.f && NS == ShadowSlots)
	{
		PickIn = 0.2f;
		// the nearest sources get a light (the nearest NS a shadowed one); one that keeps its light keeps the same one (no blinking)
		TArray<TPair<float, int32>> Close;
		if (GAll.ExpandBy(Near).IsInside(Cam))
			for (int32 s = 0; s < Srcs.Num(); ++s) { const float D = FVector::DistSquared(Srcs[s].At, Cam); if (D < Near * Near) Close.Add({ D, s }); }
		Close.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
		if (Close.Num() > Pool.Num()) Close.SetNum(Pool.Num());
		TMap<int32, bool> Want; for (int32 k = 0; k < Close.Num(); ++k) Want.Add(Close[k].Value, k < NS);
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			if (PoolSrc[i] < 0) continue;
			const bool* W = Want.Find(PoolSrc[i]);
			if (!W || *W != (i < NS)) { PoolSrc[i] = -1; Pool[i]->SetVisibility(false); }
		}
		for (int32 k = 0; k < Close.Num(); ++k)
		{
			const TPair<float, int32>& C = Close[k];
			if (PoolSrc.Contains(C.Value)) continue;
			int32 Free = INDEX_NONE;
			for (int32 i = (k < NS ? 0 : NS); i < (k < NS ? NS : Pool.Num()); ++i) if (PoolSrc[i] < 0) { Free = i; break; }
			if (Free == INDEX_NONE) continue;
			PoolSrc[Free] = C.Value;
			UPointLightComponent* L = Pool[Free];
			const FLightSrc& S = Srcs[C.Value];
			L->SetWorldLocation(S.At);
			L->SetLightColor(S.Col);
			L->SetAttenuationRadius(CVarDeepTorchReach.GetValueOnGameThread() * S.Radius);
			L->SetVisibility(true);
		}
	}
	const float Lm = CVarDeepTorch.GetValueOnGameThread();
	for (int32 i = 0; i < Pool.Num(); ++i)
	{
		if (PoolSrc[i] < 0) continue;
		const FLightSrc& S = Srcs[PoolSrc[i]];
		const float Ph = PoolSrc[i] * 1.7f;
		const float Fire = JeebCaves::FireFlicker(FireT, Ph);
		const float Fl = S.bFlicker ? Fire : 1.f + 0.5f * (Fire - 1.f);   // (2026-12-06, owner: firelight flicker; the torches fully, the crystal lights half as much)
		const float Fade = 1.f - Sm(Near * 0.7f, Near, FVector::Dist(S.At, Cam));
		Pool[i]->SetIntensity(Lm * S.Lumens * Fl * Fade);
	}
}

// (2026-12-08, AAA cave pass) this machine's looks: the live settings (jeeb.Deep.*) into the materials, and the drips near the camera
void ADeepCaves::TickLooks(float Dt)
{
	if (IsNetMode(NM_DedicatedServer)) return;
	LookIn -= Dt;
	if (LookIn <= 0.f)
	{
		LookIn = 0.5f;
		const float Bo = FMath::Max(0.f, CVarDeepBounce.GetValueOnGameThread()), We = FMath::Max(0.f, CVarDeepWet.GetValueOnGameThread());
		const float Hz = FMath::Max(0.f, CVarDeepHaze.GetValueOnGameThread()), Gl = FMath::Max(0.f, CVarDeepCrystalGlow.GetValueOnGameThread());
		const int32 Nr = CVarDeepNewRock.GetValueOnGameThread() != 0 ? 1 : 0;
		if (DeepRockMat && (Bo != BounceNow || We != WetNow)) { DeepRockMat->SetScalarParameterValue(TEXT("Bounce"), Bo); DeepRockMat->SetScalarParameterValue(TEXT("Wet"), We); BounceNow = Bo; WetNow = We; }
		if (HaloMat && Hz != HazeNow) { HaloMat->SetScalarParameterValue(TEXT("Intensity"), 0.22f * Hz); HazeNow = Hz; }
		if (Gl != GlowNow) { for (UMaterialInstanceDynamic* M : CrystalMats) if (M) M->SetScalarParameterValue(TEXT("Glow"), Gl); GlowNow = Gl; }
		if (NewRockNow >= 0 && Nr != NewRockNow)
			for (UProceduralMeshComponent* PM : Rock) if (PM && PM->GetNumSections() > 1) PM->SetMaterial(1, (Nr && DeepRockMat) ? static_cast<UMaterialInterface*>(DeepRockMat) : GroundMat.Get());
		NewRockNow = Nr;
	}
	if (DripBits.Num() == 0) return;
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (this machine's own view: looks only)
	if (!Pc || !Pc->PlayerCameraManager) return;
	const FVector Cam = Pc->PlayerCameraManager->GetCameraLocation();
	const bool bOn = CVarDeepDrips.GetValueOnGameThread() != 0 && GAll.ExpandBy(2000.f).IsInside(Cam);
	DripPickIn -= Dt;
	if (DripPickIn <= 0.f)
	{
		DripPickIn = 0.5f;
		DripNear.Reset();
		if (bOn) for (int32 i = 0; i < GDrips.Num(); ++i) if (GDrips[i].bLit && FVector::DistSquared(GDrips[i].Top, Cam) < FMath::Square(1500.f)) DripNear.Add(i);
	}
	constexpr float Hang = 0.7f, Splash = 0.09f;
	for (int32 i = 0; i < DripBits.Num(); ++i)
	{
		FFall& F = Falls[i];
		UStaticMeshComponent* Dc = DripBits[i];
		if (!Dc) continue;
		if (F.Drip < 0)
		{
			if (Dc->IsVisible()) Dc->SetVisibility(false);
			if (!bOn) continue;
			F.Wait -= Dt;
			if (F.Wait > 0.f || DripNear.Num() == 0) continue;
			const int32 Pick = DripNear[FMath::RandRange(0, DripNear.Num() - 1)];
			bool bTaken = false; for (const FFall& O : Falls) bTaken |= O.Drip == Pick;
			if (bTaken) { F.Wait = 0.3f; continue; }
			F.Drip = Pick; F.T = 0.f;
		}
		const FDrip& D = GDrips[F.Drip];
		F.T += Dt;
		const float Drop = D.Top.Z - 4.f - D.FloorZ, Tf = FMath::Sqrt(FMath::Max(Drop, 1.f) / 490.f);
		FVector At(D.Top.X, D.Top.Y, D.Top.Z - 4.f);
		FVector Sc(0.014f, 0.014f, 0.022f);
		if (F.T < Hang) { const float G = F.T / Hang; Sc *= FMath::Lerp(0.3f, 1.f, G); At.Z -= 1.5f * G; }   // (swelling at the tip)
		else if (F.T < Hang + Tf) { const float Tt = F.T - Hang; At.Z -= 490.f * Tt * Tt; Sc.Z *= 1.f + FMath::Min(2.f, Tt * 3.f); }   // (falling, drawn out a little)
		else if (F.T < Hang + Tf + Splash) { At.Z = D.FloorZ + 1.f; const float G = (F.T - Hang - Tf) / Splash; Sc = FVector(0.03f + 0.05f * G, 0.03f + 0.05f * G, 0.004f); }   // (a flat splash)
		else { F.Drip = -1; F.Wait = FMath::FRandRange(0.4f, 2.2f); Dc->SetVisibility(false); continue; }
		Dc->SetWorldLocationAndRotation(At, FRotator::ZeroRotator);
		Dc->SetWorldScale3D(Sc);
		if (!Dc->IsVisible()) Dc->SetVisibility(true);
	}
}

// (2026-12-08, agent mouths: a tree stood 10 m in front of the Foot Mouth, blocking it) trees, bushes and stones keep off every mouth's apron
bool JeebDeep::Apron(float X, float Y)
{
	if (JeebDelve::Apron(X, Y)) return true;   // (2026-12-11: the Delve's mounds, SteeleDeep.h)
	for (int32 m = 0; m < GMouths.Num(); ++m)
	{
		const FMouth& M = GMouths[m];
		const FVector2D Q = FVector2D(X, Y) - XY(M.At);
		const float A = FVector2D::DotProduct(Q, M.D), L = FVector2D::DotProduct(Q, M.Lat());
		const float Out = FMath::Max(GPadLen.IsValidIndex(m) ? GPadLen[m] : 0.f, 800.f) + 300.f;   // (a cliff mouth: 11 m of its own, in front of the ledge)
		if (A > -M.Lip - Out && A < M.HoodLen + 200.f && FMath::Abs(L) < 800.f + 80.f * FMath::PerlinNoise2D(FVector2D(X, Y) / 300.f)) return true;
	}
	return false;
}
