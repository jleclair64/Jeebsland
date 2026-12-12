#include "SteeleDeep.h"
#include "SteeleDeepInternal.h"
#include "Caves.h"
#include "HouseLoot.h"
#include "WaterLook.h"
#include "MiningRock.h"
#include "SkillComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"

// The Delve's things (Docs/DelvePlan.md): the worked galleries' timber sets and rails, the torches, goblin lanterns and braziers, each room's
// props, the seams (mining rocks), the miners' spots, the chests and the quests' spots; and on players' machines the pool of lights.

namespace
{
	TAutoConsoleVariable<float> CVarDelveTorch(TEXT("jeeb.Delve.Torch"), 230.f, TEXT("The Delve: each torch's mean light (lumens)."));
	TAutoConsoleVariable<float> CVarDelveReach(TEXT("jeeb.Delve.TorchReach"), 950.f, TEXT("The Delve: each torch's reach (cm)."));
	TAutoConsoleVariable<int32> CVarDelveLights(TEXT("jeeb.Delve.Lights"), 18, TEXT("The Delve: how many of the nearest torches, lanterns and glows light the rock at once (shadowless, lighting channel 1)."));
	TAutoConsoleVariable<float> CVarDelveNear(TEXT("jeeb.Delve.LightsNear"), 6500.f, TEXT("The Delve: lights further than this from the camera (cm) give none."));
	TAutoConsoleVariable<float> CVarDelveTimber(TEXT("jeeb.Delve.TimberEvery"), 350.f, TEXT("The Delve (read at the world's build): a timber set every this many cm along the worked galleries."));
}

namespace JeebDelve
{
namespace Detail
{
	const FLinearColor Warm(1.f, 0.58f, 0.27f);
	const FLinearColor GoblinGreen(0.55f, 0.95f, 0.35f);
	const FLinearColor SilverGlow(0.7f, 0.82f, 1.f);
	const FLinearColor Ember(1.f, 0.42f, 0.14f);
	const TCHAR* BeamMesh = TEXT("/Game/Medieval_Tavern/Meshes/Modular/SM_Beam_001.SM_Beam_001");

	void PlaceThings()
	{
		GTorches.Reset(); GLights.Reset(); GProps.Reset(); GSpots.Reset(); GSeams.Reset(); GMinerList.Reset(); GChests.Reset();
		auto Prop = [&](const TCHAR* M, const FTransform& Xf, bool bCollide, const TCHAR* Mat = TEXT(""), FLinearColor Col = FLinearColor::White, float Glow = 0.f)
		{
			FProp P; P.Mesh = M; P.Xf = Xf; P.bCollide = bCollide; P.Mat = Mat; P.Col = Col; P.Glow = Glow; GProps.Add(P);
		};
		// a beam from A to B, this thick (built on the beam mesh's own long side, BuildThings)
		auto Beam = [&](const FVector& A, const FVector& B, float Thick, const TCHAR* Mat = TEXT(""), FLinearColor Col = FLinearColor::White)
		{
			FProp P; P.Mesh = TEXT("beam"); P.Mat = Mat; P.Col = Col;
			P.Xf = FTransform((B - A).Rotation(), A, FVector(FVector::Dist(A, B), Thick, Thick));
			GProps.Add(P);
		};
		auto Torch = [&](const FVector& At, const FVector2D& Inward)
		{
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Inward.Y, Inward.X)) - 90.f;
			const FTransform Xf(FRotator(0.f, Yaw, 0.f), At);
			GTorches.Add({ Xf, 0 });
			GLights.Add({ Xf.TransformPosition(FVector(0.f, 48.f, 104.f)), Warm, 1.f, 1.f, true });
		};
		auto Lantern = [&](const FVector& At)
		{
			GTorches.Add({ FTransform(FRotator::ZeroRotator, At), 1 });
			GLights.Add({ At + FVector(0.f, 0.f, -20.f), GoblinGreen, 0.7f, 0.85f, true });
		};
		auto Brazier = [&](const FVector& At)
		{
			GTorches.Add({ FTransform(FRotator::ZeroRotator, At), 2 });
			GLights.Add({ At + FVector(0.f, 0.f, 120.f), Warm, 1.6f, 1.35f, true });
		};
		auto WallSpot = [&](const FRoom& R, float Ang, float Up, float Back, FVector& Out, FVector2D& Inward) -> bool
		{
			const FVector2D D = Dir(Ang);
			if (!WallAlong(R.C + FVector(0.f, 0.f, Up), D, FMath::Max(R.Rx, R.Ry) * 1.6f, Back, Out)) return false;
			Inward = -D;
			return true;
		};
		auto Spot = [&](const FRoom& R, const TCHAR* Kind, const FVector& At, float Yaw, const TCHAR* Note = TEXT(""))
		{
			FSpot S; S.Room = RoomName(R.Kind); S.Kind = Kind; S.At = At; S.Yaw = Yaw; S.Note = Note; GSpots.Add(S);
		};
		auto FloorPt = [&](const FRoom& R, float U, float V) { FVector P = RoomPoint(R, U, V); P.Z = FloorUnder(P + FVector(0.f, 0.f, 200.f)); return P; };
		// ---- the passages: torches in the lit ones; timber sets every 3.5 m and rails down the middle in the worked galleries
		const float Every = FMath::Max(200.f, CVarDelveTimber.GetValueOnAnyThread());
		int32 LitLen = 0, AllLen = 0, Sets = 0, RailM = 0;
		for (int32 t = 0; t < GTun.Num(); ++t)
		{
			const FTunnel& T = GTun[t];
			float Len = 0.f;
			for (int32 i = 1; i < T.P.Num(); ++i) Len += FVector::Dist(T.P[i], T.P[i - 1]);
			AllLen += FMath::RoundToInt(Len / 100.f);
			const bool bWorked = T.Kind == 0 || T.Kind == 3;
			const bool bRails = T.Kind == 3 || (T.Kind == 0 && ((GNodes[T.A].Room >= 0 && GRooms[GNodes[T.A].Room].bWorked) || (GNodes[T.B].Room >= 0 && GRooms[GNodes[T.B].Room].bWorked)));
			if (T.bLit) LitLen += FMath::RoundToInt(Len / 100.f);
			float NextT = 500.f, NextS = 150.f, Run = 0.f; float Side = (t & 1) ? 1.f : -1.f;
			for (int32 i = 1; i < T.P.Num(); ++i)
			{
				const FVector A = T.P[i - 1], B = T.P[i];
				const float Sl = FVector::Dist(A, B);
				const FVector2D Tg = XY(B - A).GetSafeNormal(), Lt(-Tg.Y, Tg.X);
				// (no set or rail inside a room's own air: the rooms dress themselves)
				auto InRoom = [&](const FVector& P) { for (const FRoom& R : GRooms) if (R.Box.IsInside(P)) { float Dz; (void)Dz; const FVector Q = P - R.C; const float Cy = FMath::Cos(R.Yaw), Sy = FMath::Sin(R.Yaw); const float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy; if (FMath::Square(X / R.Rx) + FMath::Square(Y / R.Ry) < 1.2f) return true; } return false; };
				for (float s = 0.f; s < Sl; s += 25.f)
				{
					const float At = Run + s;
					const FVector C = FMath::Lerp(A, B, s / Sl);
					if (T.bLit && At >= NextT && At < Len - 450.f)
					{
						NextT = At + 1100.f;
						FVector W;
						if (!InRoom(C) && WallAlong(C + FVector(0.f, 0.f, 215.f), Lt * Side, 600.f, 4.f, W)) Torch(W, -Lt * Side);
						Side = -Side;
					}
					if (bWorked && At >= NextS && At < Len - 100.f && T.Kind != 2)
					{
						NextS = At + Every;
						if (InRoom(C) || MouthNear(C) < 450.f) continue;
						// the set: two posts against the walls and a cap across under the roof
						const float Hw = T.W - 40.f;
						const FVector L0 = C + V3(Lt * Hw, -10.f), R0 = C + V3(-Lt * Hw, -10.f);
						if (CaveField(L0 + FVector(0.f, 0.f, 200.f)) > -10.f || CaveField(R0 + FVector(0.f, 0.f, 200.f)) > -10.f) continue;   // (a wall bulging in: skip this one)
						const float Top = FMath::Min(RoofOver(C + FVector(0.f, 0.f, 150.f)) - 28.f, C.Z + T.Ht - 30.f);
						Beam(L0, V3(XY(L0), Top), 26.f); Beam(R0, V3(XY(R0), Top), 26.f);
						Beam(V3(XY(L0) + Lt * 18.f, Top + 4.f), V3(XY(R0) - Lt * 18.f, Top + 4.f), 30.f);
						++Sets;
					}
				}
				if (bRails && !InRoom(A) && !InRoom(B))
				{
					// two dark steel rails and a sleeper every 70 cm
					for (const float X : { -48.f, 48.f }) Beam(A + V3(Lt * X, 6.f), B + V3(Lt * X, 6.f), 7.f, TEXT("color"), FLinearColor(0.05f, 0.05f, 0.055f));
					for (float s = 35.f; s < Sl; s += 70.f) { const FVector C = FMath::Lerp(A, B, s / Sl) + FVector(0.f, 0.f, 2.f); Beam(C + V3(Lt * 75.f, 0.f), C - V3(Lt * 75.f, 0.f), 12.f); }
					RailM += FMath::RoundToInt(Sl / 100.f);
				}
				Run += Sl;
			}
		}
		// ---- the rooms
		int32 Seam = 0;
		auto AddSeam = [&](const FRoom& R, int32 r, float Ang, int32 Ore, uint8 MinerKind)
		{
			FVector W; FVector2D In;
			if (!WallSpot(R, Ang, 120.f, 170.f, W, In)) return;
			const FVector At(W.X, W.Y, FloorUnder(W + FVector(0.f, 0.f, 50.f)));
			FSeam S; S.At = At; S.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-In.Y, -In.X)); S.Ore = Ore; S.Room = r;
			GSeams.Add(S);
			if (MinerKind != 255)
			{
				const FVector Mp = At + V3(In * (MinerKind == 1 ? 120.f : 165.f) + FVector2D(-In.Y, In.X) * 40.f, 0.f);
				FMiner M; M.At = FVector(Mp.X, Mp.Y, FloorUnder(Mp + FVector(0.f, 0.f, 100.f))); M.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-In.Y, -In.X)); M.Kind = MinerKind; M.Room = r;
				GMinerList.Add(M);
			}
			++Seam;
		};
		for (int32 r = 0; r < GRooms.Num(); ++r)
		{
			const FRoom& R = GRooms[r];
			FRandomStream S(8200 + r * 37);
			const float Yd = FMath::RadiansToDegrees(R.Yaw);
			if (R.bLit && R.Kind != ERoom::Warren)
			{
				const int32 N = R.Kind == ERoom::OreHall ? 7 : 5;
				for (int32 k = 0; k < N; ++k) { FVector W; FVector2D In; if (WallSpot(R, R.Yaw + (k + 0.5f) * 2.f * PI / N + 0.3f, 215.f, 4.f, W, In)) Torch(W, In); }
			}
			auto Chest = [&](float U, float V)
			{
				const FVector P = FloorPt(R, U, V);
				const FVector2D Face = (XY(R.C) - XY(P)).GetSafeNormal();
				GChests.Add({ FTransform(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X)) - 90.f, 0.f), P), R.C });
			};
			switch (R.Kind)
			{
			case ERoom::ShaftBottom:
			{
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd, 0.f), FloorPt(R, 0.3f, -0.3f)), true);
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd + 8.f, 0.f), FloorPt(R, -0.15f, -0.35f)), true);
				for (int32 k = 0; k < 5; ++k) { const TCHAR* M = k % 3 == 0 ? TEXT("/Game/TownDecor/SM_Crate.SM_Crate") : k % 3 == 1 ? TEXT("/Game/TownDecor/SM_Barrel.SM_Barrel") : TEXT("/Game/TownDecor/SM_SackStack.SM_SackStack"); Prop(M, FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), FloorPt(R, 0.55f + 0.08f * (k % 2), -0.55f + 0.25f * k)), true); }
				Prop(TEXT("/Game/TownDecor/SM_RopeCoil.SM_RopeCoil"), FTransform(FRotator(0.f, 20.f, 0.f), FloorPt(R, -0.5f, 0.45f)), false);
				Spot(R, TEXT("quest"), FloorPt(R, -0.35f, 0.2f), Yd);
				break;
			}
			case ERoom::Gallery:
				AddSeam(R, r, R.Yaw + 0.4f, 0, 0); AddSeam(R, r, R.Yaw + 1.3f, 5, 0); AddSeam(R, r, R.Yaw + PI + 0.4f, 0, 1); AddSeam(R, r, R.Yaw + PI + 1.4f, 5, 255);
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd, 0.f), FloorPt(R, 0.f, 0.f)), true);
				Chest(-0.7f, 0.35f);
				Spot(R, TEXT("quest"), FloorPt(R, 0.25f, 0.2f), Yd);
				break;
			case ERoom::Camp:
			{
				const FVector Fire = FloorPt(R, 0.f, 0.f);
				Brazier(Fire);
				Prop(TEXT("/Game/TownDecor/SM_Firewood.SM_Firewood"), FTransform(FRotator(0.f, 30.f, 0.f), Fire), false);
				Prop(TEXT("/Game/TownDecor/SM_Cauldron.SM_Cauldron"), FTransform(FRotator(0.f, 0.f, 0.f), FloorPt(R, 0.18f, 0.1f)), true);
				for (int32 k = 0; k < 3; ++k) { const float A = R.Yaw + k * 2.1f; Prop(TEXT("/Game/TownDecor/SM_BenchCarved.SM_BenchCarved"), FTransform(FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, 0.f), FloorPt(R, 0.42f * FMath::Cos(A), 0.42f * FMath::Sin(A))), true); }
				for (int32 k = 0; k < 4; ++k) Prop(k % 2 ? TEXT("/Game/TownDecor/SM_Barrel.SM_Barrel") : TEXT("/Game/TownDecor/SM_SackWall.SM_SackWall"), FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), FloorPt(R, -0.7f, -0.45f + 0.3f * k)), true);
				Prop(TEXT("/Game/TownDecor/SM_TrestleTable.SM_TrestleTable"), FTransform(FRotator(0.f, Yd, 0.f), FloorPt(R, 0.6f, -0.3f)), true);
				Chest(0.72f, 0.4f);
				Spot(R, TEXT("quest"), FloorPt(R, 0.3f, -0.45f), Yd + 180.f, TEXT("Dorga"));
				Spot(R, TEXT("tally"), FloorPt(R, 0.55f, 0.05f), Yd + 160.f, TEXT("Tibbs"));
				{ FMiner M; M.At = FloorPt(R, -0.35f, 0.3f); M.Yaw = Yd - 40.f; M.Kind = 2; M.Room = r; GMinerList.Add(M); }
				{ FMiner M; M.At = FloorPt(R, -0.1f, -0.42f); M.Yaw = Yd + 80.f; M.Kind = 2; M.Room = r; GMinerList.Add(M); }
				break;
			}
			case ERoom::OreHall:
				for (int32 k = 0; k < 6; ++k) AddSeam(R, r, R.Yaw + 0.3f + k * 1.05f, k % 3 == 0 ? 0 : k % 3 == 1 ? 5 : 1, k < 4 ? 0 : 1);
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd, 0.f), FloorPt(R, 0.1f, 0.05f)), true);
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd + 90.f, 0.f), FloorPt(R, -0.15f, -0.2f)), true);
				for (int32 k = 0; k < 4; ++k) Prop(TEXT("/Game/TownDecor/SM_Crate.SM_Crate"), FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), FloorPt(R, 0.25f + 0.1f * k, -0.55f)), true);
				Chest(-0.62f, -0.5f);
				Spot(R, TEXT("quest"), FloorPt(R, 0.3f, 0.25f), Yd, TEXT("Tibbs"));
				{ FMiner M; M.At = FloorPt(R, 0.35f, 0.2f); M.Yaw = Yd + 200.f; M.Kind = 1; M.Room = r; GMinerList.Add(M); }
				break;
			case ERoom::River:
				for (int32 k = 0; k < 3; ++k)
				{
					FVector W; FVector2D In;
					if (WallSpot(R, R.Yaw + (k == 1 ? PI * 0.5f : -PI * 0.5f) + (k - 1) * 0.5f, 240.f, 30.f, W, In)) Lantern(W);
				}
				{ FProp P; P.Mesh = TEXT("river"); P.Xf = FTransform(FRotator(0.f, Yd, 0.f), R.C, FVector(R.Rx, R.Ry, R.Basin)); GProps.Add(P); }
				Spot(R, TEXT("item"), FloorPt(R, 0.7f, 0.55f), Yd, TEXT("shed scale"));
				break;
			case ERoom::Warren:
				for (int32 k = 0; k < 5; ++k) { const float A = R.Yaw + k * 1.25f; FVector W; FVector2D In; if (WallSpot(R, A, 260.f, 35.f, W, In)) Lantern(W); }
				AddSeam(R, r, R.Yaw + 0.2f, 1, 255); AddSeam(R, r, R.Yaw + 3.4f, 1, 255);
				Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(0.f, Yd + 30.f, 8.f), FloorPt(R, 0.35f, -0.1f)), true);
				for (int32 k = 0; k < 5; ++k) Prop(k % 2 ? TEXT("/Game/TownDecor/SM_SackPileOpen.SM_SackPileOpen") : TEXT("/Game/TownDecor/SM_CrateOpen.SM_CrateOpen"), FTransform(FRotator(0.f, S.FRandRange(0.f, 360.f), 0.f), FloorPt(R, -0.55f + 0.2f * k, 0.55f)), true);
				Spot(R, TEXT("item"), FloorPt(R, -0.5f, -0.4f), Yd, TEXT("ledger"));
				Spot(R, TEXT("item2"), FloorPt(R, 0.55f, 0.45f), Yd, TEXT("unmarked bars"));
				Spot(R, TEXT("band"), FloorPt(R, 0.f, 0.f), Yd);
				break;
			case ERoom::Silver:
				for (int32 k = 0; k < 4; ++k) AddSeam(R, r, R.Yaw + 0.5f + k * 1.6f, 1, 255);
				for (const FSeam& Sm2 : GSeams) if (Sm2.Room == r) GLights.Add({ Sm2.At + FVector(0.f, 0.f, 140.f), SilverGlow, 0.35f, 0.7f, false });
				Chest(0.f, 0.f);
				break;
			case ERoom::Hearth:
			{
				const FVector Hp = FloorPt(R, 0.f, 0.f);
				Prop(TEXT("/Game/SteeleCreek/SM_Anvil.SM_Anvil"), FTransform(FRotator(0.f, Yd, 0.f), FloorPt(R, 0.3f, 0.f)), true);
				GLights.Add({ Hp + FVector(0.f, 0.f, 60.f), Ember, 0.45f, 0.8f, false });
				Spot(R, TEXT("quest"), FloorPt(R, -0.3f, 0.2f), Yd);
				Spot(R, TEXT("item"), Hp, Yd, TEXT("hearthstone"));
				Chest(-0.6f, -0.4f);
				break;
			}
			case ERoom::Den:
				for (int32 k = 0; k < 3; ++k) Prop(TEXT("/Game/SteeleCreek/SM_MineCart.SM_MineCart"), FTransform(FRotator(S.FRandRange(-25.f, 25.f), S.FRandRange(0.f, 360.f), S.FRandRange(60.f, 110.f)), FloorPt(R, -0.6f + 0.55f * k, 0.6f) + FVector(0.f, 0.f, 40.f)), false);
				Spot(R, TEXT("boss"), FloorPt(R, 0.1f, 0.f), Yd);
				Spot(R, TEXT("quest"), FloorPt(R, -0.75f, 0.f), Yd);
				Chest(0.65f, -0.5f);
				break;
			default: break;
			}
		}
		// the Old Shaft's quest spot: just inside the Old Adit (the night shift's fall of rock is gnawed, the quest says)
		if (GMouths.Num() == 1)
		{
			// (no Old Adit could be placed: the night shift's fall is at the far dead end of the upper level instead, the farthest from the Mine Head)
			int32 Best = -1; float Bd = 0.f;
			for (int32 n = 0; n < GNodes.Num(); ++n)
			{
				const FNode& Nd = GNodes[n];
				if (Nd.Level != 0 || Nd.Room >= 0 || Nd.Mouth >= 0 || Nd.bHelix || Nd.Links.Num() != 1) continue;
				const float D = FVector::Dist2D(Nd.P, GMouths[0].At);
				if (D > Bd) { Bd = D; Best = n; }
			}
			if (Best >= 0) { FSpot S; S.Room = TEXT("DelveOldAdit"); S.Kind = TEXT("quest"); S.At = GNodes[Best].P; S.At.Z = FloorUnder(S.At + FVector(0.f, 0.f, 200.f)); S.Note = TEXT("dead end"); GSpots.Add(S); }
		}
		if (GMouths.Num() > 1) { FSpot S; S.Room = TEXT("DelveOldAdit"); S.Kind = TEXT("quest"); S.At = GMouths[1].At + V3(GMouths[1].D * 900.f, 0.f); S.At.Z = FloorUnder(S.At + FVector(0.f, 0.f, 300.f)); GSpots.Add(S); }
		if (GMouths.Num() > 0) { FSpot S; S.Room = TEXT("DelveMineHead"); S.Kind = TEXT("quest"); S.At = V3(XY(GMouths[0].At) - GMouths[0].D * 700.f + GMouths[0].Lat() * 450.f, 0.f); S.At.Z = H(XY(S.At)); S.Yaw = FMath::RadiansToDegrees(FMath::Atan2(GMouths[0].D.Y, GMouths[0].D.X)); GSpots.Add(S); }
		// the miners' names (looks only; a troll's or a goblin's, fixed by its index)
		static const TCHAR* TrollNames[] = { TEXT("Grub"), TEXT("Hakka"), TEXT("Mudge"), TEXT("Orsk"), TEXT("Bolla"), TEXT("Krag"), TEXT("Durna"), TEXT("Thug"), TEXT("Varga"), TEXT("Skorn") };
		static const TCHAR* GoblinNames[] = { TEXT("Pip Ledgerling"), TEXT("Nim Countwell"), TEXT("Sorrel Tickmark"), TEXT("Wizzle Slate"), TEXT("Tansy Abacus") };
		for (int32 i = 0, t = 0, g = 0; i < GMinerList.Num(); ++i) GMinerList[i].Name = GMinerList[i].Kind == 1 ? GoblinNames[g++ % UE_ARRAY_COUNT(GoblinNames)] : TrollNames[t++ % UE_ARRAY_COUNT(TrollNames)];
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE things: %d torches and lanterns, %d light spots, %d props, %d timber sets, %d m of rails, %d seams, %d miners, %d chests, %d spots; passages %d m, %d m lit (%.0f%%)"),
			GTorches.Num(), GLights.Num(), GProps.Num(), Sets, RailM, GSeams.Num(), GMinerList.Num(), GChests.Num(), GSpots.Num(), AllLen, LitLen, 100.f * LitLen / FMath::Max(AllLen, 1));
		for (const FSpot& Sp : GSpots) UE_LOG(LogTemp, Log, TEXT("JEEBDELVE spot %s:%s at %.0f %.0f %.0f %s"), *Sp.Room, *Sp.Kind, Sp.At.X, Sp.At.Y, Sp.At.Z, *Sp.Note);
	}
}
}

using namespace JeebDelve;
using namespace JeebDelve::Detail;

void ASteeleDeep::BuildThings(bool bServer)
{
	const double T0 = FPlatformTime::Seconds();
	// the mounds (the community models): drawn on players' machines; their collision is the rock's hidden frame
	for (const FMouth& M : GMouths)
	{
		const TCHAR* Path = M.Model == TEXT("MineHead") ? TEXT("/Game/WorldProps/SM_MineHead.SM_MineHead") : TEXT("/Game/WorldProps/SM_RockAdit.SM_RockAdit");
		UStaticMesh* Sm = bServer ? nullptr : LoadObject<UStaticMesh>(nullptr, Path);
		if (!Sm) { if (!bServer) UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE missing mound model %s"), Path); continue; }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Sm);
		C->SetWorldTransform(FTransform(FRotator(0.f, M.Yaw, 0.f), M.ModelAt, FVector(M.Scale)));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetLightingChannels(true, true, false);
		C->RegisterComponent();
		Mounds.Add(C);
	}
	for (int32 i = 0; i < GChests.Num(); ++i) JeebHouseLoot::AddBox(this, TEXT("Delve"), i, JeebHouseLoot::EBoxKind::Chest, GChests[i].Xf, GChests[i].RoomMid, GChests[i].Xf.GetLocation().Z);
	TArray<FProp> Props = GProps;
	for (const FChest& Ch : GChests) { FProp P; P.Mesh = TEXT("/Game/Interior/Chest/SM_Int_Chest.SM_Int_Chest"); P.Xf = Ch.Xf; P.bCollide = true; Props.Add(P); }
	UMaterialInterface* ColorBase = bServer ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	UStaticMesh* BeamM = LoadObject<UStaticMesh>(nullptr, BeamMesh);
	// the beam mesh's own frame: its long side and its box, so a beam prop's scale (length, thick, thick) maps onto it
	FVector BMin = FVector::ZeroVector, BSize = FVector(100.f);
	int32 LongAx = 0;
	if (BeamM) { const FBox Bb = BeamM->GetBoundingBox(); BMin = Bb.Min; BSize = Bb.GetSize(); LongAx = BSize.X >= BSize.Y && BSize.X >= BSize.Z ? 0 : BSize.Y >= BSize.Z ? 1 : 2; }
	auto BeamXf = [&](const FTransform& P) -> FTransform
	{
		// world = Rp * (Sc * (Rm * (v - o))): Rm turns the mesh's long side onto +X (a turn by quarters, so the scale stays on the mesh's own
		// axes), Sc the length and thickness, o the middle of the mesh's near end
		const FVector Sc = P.GetScale3D();   // (length, thick, thick)
		const FRotator Rm = LongAx == 0 ? FRotator::ZeroRotator : LongAx == 1 ? FRotator(0.f, -90.f, 0.f) : FRotator(-90.f, 0.f, 0.f);
		FVector S3;
		for (int32 a = 0; a < 3; ++a) S3[a] = (a == LongAx ? Sc.X : Sc.Y) / FMath::Max(1.f, float(BSize[a]));
		FVector O = BMin + 0.5f * BSize; O[LongAx] = BMin[LongAx];
		const FQuat Q = P.GetRotation() * Rm.Quaternion();
		return FTransform(Q, P.GetLocation() - Q.RotateVector(S3 * O), S3);
	};
	TMap<FString, UInstancedStaticMeshComponent*> ByKey;
	int32 Missing = 0;
	auto SunAt = [](const FVector& P) { for (const FMouth& M : GMouths) if (M.Box.ExpandBy(1500.f).IsInside(P)) return true; return false; };
	auto SetFor = [&](UStaticMesh* M, const FString& Name, const FString& Mat, const FLinearColor& Col, bool bCollide, bool bSun) -> UInstancedStaticMeshComponent*
	{
		const FString K = FString::Printf(TEXT("%s|%s|%s|%d|%d"), *Name, *Mat, *Col.ToString(), bCollide ? 1 : 0, bSun ? 1 : 0);
		if (UInstancedStaticMeshComponent** F = ByKey.Find(K)) return *F;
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
			if (Mat == TEXT("color") && ColorBase) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorBase, this); D->SetVectorParameterValue(TEXT("Color"), Col); for (int32 s = 0; s < FMath::Max(1, M->GetStaticMaterials().Num()); ++s) I->SetMaterial(s, D); }
		}
		else I->SetVisibility(false);
		I->RegisterComponent();
		Sets.Add(I);
		ByKey.Add(K, I);
		return I;
	};
	for (const FProp& P : Props)
	{
		if (P.Mesh == TEXT("river"))
		{
			if (bServer) continue;
			// the Underground River: a ribbon of the world's water down the channel, a hand under the channel's banks
			UProceduralMeshComponent* Wm = NewObject<UProceduralMeshComponent>(this);
			Wm->SetupAttachment(RootComponent);
			Wm->RegisterComponent();
			const FVector Sc = P.Xf.GetScale3D();   // (Rx, Ry, Basin)
			TArray<FVector> V; TArray<int32> T; TArray<FVector> N; TArray<FVector2D> U;
			constexpr int32 NS = 48;
			for (int32 i = 0; i <= NS; ++i)
			{
				const float X = FMath::Lerp(-0.92f, 0.92f, float(i) / NS) * Sc.X;
				const float Wig = 0.22f * Sc.Y * FMath::Sin(X / Sc.X * 2.3f + 0.7f);
				const float Hw = 0.55f * Sc.Y * (1.f - Sm(0.8f, 0.95f, FMath::Abs(X) / Sc.X));
				for (const float S : { -1.f, 1.f })
				{
					const FVector Q = P.Xf.TransformPositionNoScale(FVector(X, Wig + S * Hw, -Sc.Z + 40.f));
					V.Add(Q); N.Add(FVector::UpVector); U.Add(FVector2D(Q.X / 1000.f, Q.Y / 1000.f));
				}
				if (i > 0) { const int32 b = 2 * i; T.Append({ b - 2, b, b - 1, b - 1, b, b + 1 }); }
			}
			Wm->CreateMeshSection(0, V, T, N, U, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Wm->SetCastShadow(false);
			Wm->SetLightingChannels(false, true, false);
			if (UMaterialInterface* Wmat = JeebWaterLook::Material()) Wm->SetMaterial(0, Wmat);
			continue;
		}
		if (P.Mesh == TEXT("beam"))
		{
			if (!BeamM) { ++Missing; continue; }
			if (UInstancedStaticMeshComponent* I = SetFor(BeamM, TEXT("beam"), P.Mat, P.Col, false, SunAt(P.Xf.GetLocation()))) I->AddInstance(BeamXf(P.Xf), true);
			continue;
		}
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *P.Mesh);
		if (!M) { ++Missing; UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE missing mesh %s"), *P.Mesh); continue; }
		if (bServer && !P.bCollide) continue;
		if (UInstancedStaticMeshComponent* I = SetFor(M, P.Mesh, P.Mat, P.Col, P.bCollide, SunAt(P.Xf.GetLocation()))) I->AddInstance(P.Xf, true);
	}
	if (!bServer)
	{
		// torches (wall torch and flame), goblin lanterns, braziers
		UStaticMesh* TorchM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_TorchWall.SM_TorchWall"));
		UStaticMesh* FlameM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_TorchWallFlame.SM_TorchWallFlame"));
		UStaticMesh* LanternM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_LanternOil.SM_LanternOil"));
		UStaticMesh* BrazierM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TownDecor/SM_TorchBlazing.SM_TorchBlazing"));
		for (const FTorch& Tc : GTorches)
		{
			const bool bSun = SunAt(Tc.Xf.GetLocation());
			if (Tc.Kind == 0) { if (TorchM) SetFor(TorchM, TEXT("torch"), TEXT(""), FLinearColor::White, false, bSun)->AddInstance(Tc.Xf, true); if (FlameM) SetFor(FlameM, TEXT("flame"), TEXT(""), FLinearColor::White, false, bSun)->AddInstance(Tc.Xf, true); }
			else if (Tc.Kind == 1 && LanternM) SetFor(LanternM, TEXT("lantern"), TEXT(""), FLinearColor::White, false, bSun)->AddInstance(Tc.Xf, true);
			else if (Tc.Kind == 2 && BrazierM) SetFor(BrazierM, TEXT("brazier"), TEXT(""), FLinearColor::White, false, bSun)->AddInstance(Tc.Xf, true);
		}
		// a soft haze round each wall torch's flame (as The Deeps')
		if (UMaterialInterface* Orb = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_GlimmerOrb.M_GlimmerOrb")))
			if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				HaloMat = UMaterialInstanceDynamic::Create(Orb, this);
				HaloMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, 0.42f, 0.13f));
				HaloMat->SetScalarParameterValue(TEXT("Intensity"), 0.22f);
				UInstancedStaticMeshComponent* Hz = NewObject<UInstancedStaticMeshComponent>(this);
				Hz->SetupAttachment(RootComponent);
				Hz->SetStaticMesh(Ball);
				Hz->SetMobility(EComponentMobility::Static);
				Hz->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Hz->SetCastShadow(false);
				Hz->SetMaterial(0, HaloMat);
				Hz->SetCachedMaxDrawDistance(5000.f); Hz->LDMaxDrawDistance = 5000.f;
				Hz->RegisterComponent();
				for (const FTorch& Tc : GTorches) if (Tc.Kind == 0) Hz->AddInstance(FTransform(FRotator::ZeroRotator, Tc.Xf.TransformPosition(FVector(0.f, 50.f, 104.f)), FVector(0.66f, 0.66f, 0.8f)), true);
				Sets.Add(Hz);
			}
		Srcs = GLights;
		const int32 NP = FMath::Clamp(CVarDelveLights.GetValueOnGameThread(), 0, 48);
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
	UE_LOG(LogTemp, Log, TEXT("JEEBDELVE things built: %d mounds, %d sets, %d chests, %d torches, %d light spots, pool of %d (%d meshes missing), %.0f ms"), Mounds.Num(), Sets.Num(), GChests.Num(), GTorches.Num(), Srcs.Num(), Pool.Num(), Missing, (FPlatformTime::Seconds() - T0) * 1000.0);
}

// the seams: mining rocks on every machine, matched online by where they stand (as the quarry's)
void ASteeleDeep::SpawnSeams()
{
	UWorld* World = GetWorld();
	const EItemType Ores[6] = { EItemType::IronOre, EItemType::SilverOre, EItemType::GoldOre, EItemType::Emerald, EItemType::Diamond, EItemType::Coal };
	int32 N = 0;
	for (const FSeam& S : GSeams)
	{
		const FTransform Xf(FRotator(0.f, S.Yaw, 0.f), S.At - FVector(0.f, 0.f, 8.f));
		if (AMiningRock* Mr = World->SpawnActorDeferred<AMiningRock>(AMiningRock::StaticClass(), Xf))
		{
			Mr->SetOre(Ores[FMath::Clamp(S.Ore, 0, 5)]);
			Mr->SetSeam();   // (a seam in the wall, not a boulder: MiningRock.cpp)
			UE_LOG(LogTemp, Log, TEXT("JEEBMINE seam %d ore %d at %.0f %.0f %.0f yaw %.0f"), N, S.Ore, S.At.X, S.At.Y, S.At.Z, S.Yaw);
			Mr->FinishSpawning(Xf);
			TInlineComponentArray<UPrimitiveComponent*> Parts(Mr);
			for (UPrimitiveComponent* P : Parts) P->SetLightingChannels(false, true, false);
			++N;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBDELVE seams: %d mining rocks"), N);
}

void ASteeleDeep::Tick(float Dt)
{
	Super::Tick(Dt);
	const double FireT = GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (this machine's own view: looks only, and when its own rock must be ready)
	if (Pending.IsValid())
	{
		const APawn* Me = Pc ? Pc->GetPawn() : nullptr;
		bool bNear = false;
		if (Me)
		{
			const FVector P = Me->GetActorLocation();
			bNear = JeebDelve::Underground(P) || MouthNear(P) < 7000.f;
		}
		if (bNear) FinishRockNow(TEXT("this player is near the Delve"));
		else if (PendingTask.IsReady()) MakeRock(*Pending, false);
	}
	if (!Pc || !Pc->PlayerCameraManager) return;
	const FVector Cam = Pc->PlayerCameraManager->GetCameraLocation();
	// (nothing of the Delve but its mounds is drawn while the camera is above the ground and away from the mouths)
	const bool bShow = GAll.ExpandBy(3000.f).IsInside(Cam) && (Cam.Z < H(Cam.X, Cam.Y) - 150.f || MouthNear(Cam) < 5000.f);
	if (bShow != bShown)
	{
		bShown = bShow;
		for (UProceduralMeshComponent* R : Rock) if (R) R->SetVisibility(bShow);
		for (UInstancedStaticMeshComponent* S : Sets) if (S) S->SetVisibility(bShow);
	}
	if (Pool.Num() == 0) return;
	const float Near = CVarDelveNear.GetValueOnGameThread();
	PickIn -= Dt;
	if (PickIn <= 0.f)
	{
		PickIn = 0.2f;
		TArray<TPair<float, int32>> Close;
		if (bShow)
			for (int32 s = 0; s < Srcs.Num(); ++s) { const float D = FVector::DistSquared(Srcs[s].At, Cam); if (D < Near * Near) Close.Add({ D, s }); }
		Close.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
		if (Close.Num() > Pool.Num()) Close.SetNum(Pool.Num());
		TSet<int32> Want; for (const TPair<float, int32>& C : Close) Want.Add(C.Value);
		for (int32 i = 0; i < Pool.Num(); ++i) if (PoolSrc[i] >= 0 && !Want.Contains(PoolSrc[i])) { PoolSrc[i] = -1; Pool[i]->SetVisibility(false); }
		for (const TPair<float, int32>& C : Close)
		{
			if (PoolSrc.Contains(C.Value)) continue;
			const int32 Free = PoolSrc.IndexOfByKey(-1);
			if (Free == INDEX_NONE) break;
			PoolSrc[Free] = C.Value;
			UPointLightComponent* L = Pool[Free];
			const FLightSrc& S = Srcs[C.Value];
			L->SetWorldLocation(S.At);
			L->SetLightColor(S.Col);
			L->SetAttenuationRadius(CVarDelveReach.GetValueOnGameThread() * S.Radius);
			L->SetVisibility(true);
		}
	}
	const float Lm = CVarDelveTorch.GetValueOnGameThread();
	for (int32 i = 0; i < Pool.Num(); ++i)
	{
		if (PoolSrc[i] < 0) continue;
		const FLightSrc& S = Srcs[PoolSrc[i]];
		const float Fire = JeebCaves::FireFlicker(FireT, PoolSrc[i] * 1.7f);
		const float Fl = S.bFlicker ? Fire : 1.f + 0.3f * (Fire - 1.f);
		const float Fade = 1.f - Sm(Near * 0.7f, Near, FVector::Dist(S.At, Cam));
		Pool[i]->SetIntensity(Lm * S.Lumens * Fl * Fade);
	}
}
