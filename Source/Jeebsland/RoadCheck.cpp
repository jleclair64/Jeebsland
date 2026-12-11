// The roads check (2026-12-11): -RoadCheck. What it measures: RoadCheck.h.
#include "RoadCheck.h"
#include "Terrain.h"
#include "Paths.h"
#include "OpenWorld.h"
#include "SilverPoint.h"
#include "Meadow.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	int64 Key2(float X, float Y) { return (int64(FMath::FloorToInt(X / 200.f)) << 32) ^ int64(uint32(FMath::FloorToInt(Y / 200.f))); }
	// Silver Point's mountain and the open road that climbs it from the end of Oak Hill's north road (JeebOpen::RoadLines()[0]; owned by
	// the mountain's own work, counted apart): 1, else 0
	int32 Area(float X, float Y)
	{
		static const TSet<int64> SilverRoad = []()
		{
			TSet<int64> S;
			const TArray<TArray<FVector2D>>& L = JeebOpen::RoadLines();
			if (L.Num() > 0) for (const FVector2D& P : L[0]) for (int32 dx = -6; dx <= 6; ++dx) for (int32 dy = -6; dy <= 6; ++dy) S.Add(Key2(P.X + dx * 200.f, P.Y + dy * 200.f));
			return S;
		}();
		return JeebOpen::SilverMountW(X, Y) > 0.f || SilverRoad.Contains(Key2(X, Y)) ? 1 : 0;
	}
	const TCHAR* AreaName[2] = { TEXT("other roads"), TEXT("Silver Point's road and mountain") };

	void SideReport()
	{
		const TArray<JeebTerrain::FPathDef>& Defs = JeebTerrain::PathDefs();
		struct FBad { float Side, Grade, Bank; FVector2D P; int32 Def; int32 Ar; };
		TArray<FBad> All;
		double Metres[2] = { 0.0, 0.0 }, Over15[2] = { 0.0, 0.0 }, Over20[2] = { 0.0, 0.0 }, Over25[2] = { 0.0, 0.0 }, Grade8[2] = { 0.0, 0.0 };
		float MaxSide[2] = { 0.f, 0.f }, MaxGrade[2] = { 0.f, 0.f };
		// (2026-12-11, agent silverroad) the road's own bench: the drawn ground across its middle 3 m and across 8 m (the road and its
		// shoulders). The 30 m side slope above is the hillside's; a road benched into a mountain is level across these instead
		struct FTilt { float Own; FVector2D P, Nr; int32 Def; }; TArray<FTilt> Tilted;
		double Own5[2] = { 0.0, 0.0 }, Own10[2] = { 0.0, 0.0 }, Wide15[2] = { 0.0, 0.0 }; float MaxOwn[2] = { 0.f, 0.f }, MaxWide[2] = { 0.f, 0.f }; FVector2D OwnAt[2] = { FVector2D::ZeroVector, FVector2D::ZeroVector };
		auto Deg = [](float Rise, float Run) { return FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Rise) / Run)); };
		for (int32 d = 0; d < Defs.Num(); ++d)
		{
			const JeebTerrain::FPathDef& Def = Defs[d];
			if (Def.Kind == 4 || Def.Pts.Num() < 2) continue;   // (the bridge's deck)
			const int32 N = Def.Pts.Num(), Segs = Def.bClosed ? N : N - 1;
			double DM = 0.0, D20 = 0.0; float DMax = 0.f;
			for (int32 i = 0; i < Segs; ++i)
			{
				const FVector2D A = Def.Pts[i], B = Def.Pts[(i + 1) % N];
				const float L = FVector2D::Distance(A, B);
				if (L < 1.f) continue;
				const FVector2D T = (B - A) / L, Nr(-T.Y, T.X);
				for (float s = 0.f; s < L; s += 100.f)
				{
					const FVector2D P = A + T * s;
					const float W = FMath::Min(100.f, L - s) / 100.f;
					auto H = [](const FVector2D& Q) { return JeebTerrain::DrawnHeight(Q.X, Q.Y); };
					const float Hc = H(P);
					const float Side = Deg(H(P + Nr * 1500.f) - H(P - Nr * 1500.f), 3000.f);
					const float Grade = Deg(H(P + T * 500.f) - H(P - T * 500.f), 1000.f);
					const float Bank = FMath::Max(H(P + Nr * 1000.f), H(P - Nr * 1000.f)) - Hc;
					const int32 Ar = Area(P.X, P.Y);
					Metres[Ar] += W; DM += W;
					if (Side > 15.f) Over15[Ar] += W;
					if (Side > 20.f) { Over20[Ar] += W; D20 += W; }
					if (Side > 25.f) Over25[Ar] += W;
					if (Grade > 8.f) Grade8[Ar] += W;
					const float Own = Deg(H(P + Nr * 150.f) - H(P - Nr * 150.f), 300.f), Wide = Deg(H(P + Nr * 400.f) - H(P - Nr * 400.f), 800.f);
					if (Own > 5.f) Own5[Ar] += W;
					if (Own > 10.f) Own10[Ar] += W;
					if (Wide > 15.f) Wide15[Ar] += W;
					if (Own > MaxOwn[Ar]) { MaxOwn[Ar] = Own; OwnAt[Ar] = P; }
					if (Ar == 1 && Own > 10.f) Tilted.Add({ Own, P, Nr, d });
					MaxWide[Ar] = FMath::Max(MaxWide[Ar], Wide);
					MaxSide[Ar] = FMath::Max(MaxSide[Ar], Side); MaxGrade[Ar] = FMath::Max(MaxGrade[Ar], Grade); DMax = FMath::Max(DMax, Side);
					if (Side > 15.f) All.Add({ Side, Grade, Bank, P, d, Ar });
				}
			}
			if (D20 > 0.0)
				UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK side road %d (kind %d, from %.0f %.0f): %.0f m long, %.0f m past 20 degrees, steepest side %.1f"),
					d, Def.Kind, Def.Pts[0].X, Def.Pts[0].Y, DM / 1.0, D20, DMax);
		}
		All.Sort([](const FBad& A, const FBad& B) { return A.Side > B.Side; });
		TArray<FBad> Worst;
		for (const FBad& B : All)
		{
			bool bNear = false;
			int32 InArea = 0;
			for (const FBad& W : Worst) { if (FVector2D::DistSquared(W.P, B.P) < FMath::Square(4000.f)) { bNear = true; break; } InArea += W.Ar == B.Ar; }
			if (!bNear && InArea < (B.Ar ? 5 : 15)) Worst.Add(B);
		}
		for (int32 i = 0; i < Worst.Num(); ++i)
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK side worst %d: %.1f degrees across, grade %.1f, bank %.1f m, at %.0f %.0f (road %d kind %d; %s)"),
				i + 1, Worst[i].Side, Worst[i].Grade, Worst[i].Bank / 100.f, Worst[i].P.X, Worst[i].P.Y, Worst[i].Def, Defs[Worst[i].Def].Kind, AreaName[Worst[i].Ar]);
		for (int32 a = 0; a < 2; ++a)
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK side total, %s: %.0f m of road, side slope past 15 degrees %.0f m, past 20 %.0f m, past 25 %.0f m, steepest %.1f; grade past 8 degrees %.0f m, steepest %.1f"),
				AreaName[a], Metres[a], Over15[a], Over20[a], Over25[a], MaxSide[a], Grade8[a], MaxGrade[a]);
		for (int32 a = 0; a < 2; ++a)
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK bench, %s: across its middle 3 m past 5 degrees %.0f m, past 10 %.0f m, steepest %.1f (at %.0f %.0f); across 8 m past 15 degrees %.0f m, steepest %.1f"),
				AreaName[a], Own5[a], Own10[a], MaxOwn[a], OwnAt[a].X, OwnAt[a].Y, Wide15[a], MaxWide[a]);
		// (where the mountain road tilts across its middle: the height function's and the drawn ground's heights 1.5 m either side, so a
		// tilt in the shape tells from one in the mesh)
		Tilted.Sort([](const FTilt& A, const FTilt& B) { return A.Own > B.Own; });
		TArray<FTilt> Shown;
		for (const FTilt& T : Tilted)
		{
			bool bNear = false; for (const FTilt& S : Shown) bNear |= FVector2D::DistSquared(S.P, T.P) < FMath::Square(4000.f);
			if (bNear) continue;
			Shown.Add(T);
			const FVector2D L = T.P - T.Nr * 150.f, R = T.P + T.Nr * 150.f;
			float Dm = 1.0e9f; for (const FVector2D& Q : JeebOpen::SilverRoadLine()) Dm = FMath::Min(Dm, float(FVector2D::Distance(Q, T.P)));
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK bench tilt %d is on road %d, %.0f cm from the mountain road's line, mountain share %.2f"), Shown.Num(), T.Def, Dm, JeebOpen::SilverMountW(T.P.X, T.P.Y));
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK bench tilt %d: %.1f degrees at %.0f %.0f: height %.0f / %.0f / %.0f, drawn %.0f / %.0f / %.0f, 4 m out %.0f / %.0f"), Shown.Num(), T.Own, T.P.X, T.P.Y,
				JeebTerrain::HeightAt(L.X, L.Y), JeebTerrain::HeightAt(T.P.X, T.P.Y), JeebTerrain::HeightAt(R.X, R.Y), JeebTerrain::DrawnHeight(L.X, L.Y), JeebTerrain::DrawnHeight(T.P.X, T.P.Y), JeebTerrain::DrawnHeight(R.X, R.Y),
				JeebTerrain::HeightAt(T.P.X - T.Nr.X * 400.f, T.P.Y - T.Nr.Y * 400.f), JeebTerrain::HeightAt(T.P.X + T.Nr.X * 400.f, T.P.Y + T.Nr.Y * 400.f));
			if (Shown.Num() >= 12) break;
		}
	}

	struct FTri { FVector A, B, C; int32 Comp; FVector RA; };   // (RA: the vertices' red, for the litter, whose red 0 draws nothing)

	void PokeReport(UWorld* World, TSet<int64>& RoadCells)
	{
		UProceduralMeshComponent* Ribbon = nullptr;
		for (TActorIterator<APaths> It(World); It && !Ribbon; ++It) Ribbon = It->FindComponentByClass<UProceduralMeshComponent>();
		if (!Ribbon || Ribbon->GetNumSections() == 0) { UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK pokes: no ribbons")); return; }
		const FProcMeshSection* RS = Ribbon->GetProcMeshSection(0);
		const FTransform RX = Ribbon->GetComponentTransform();
		// the ribbon's sample points: every vertex and the middle of every cell (on the shared diagonal of its two triangles)
		TArray<FVector> Pts;
		for (const FProcMeshVertex& V : RS->ProcVertexBuffer) Pts.Add(RX.TransformPosition(V.Position));
		const int32 NV = Pts.Num();
		for (int32 t = 0; t + 5 < RS->ProcIndexBuffer.Num(); t += 6)   // (A, C, B, B, C, D: the cell's middle is halfway along B-C)
			Pts.Add(0.5f * (Pts[RS->ProcIndexBuffer[t + 1]] + Pts[RS->ProcIndexBuffer[t + 2]]));
		for (const FVector& P : Pts) RoadCells.Add(Key2(P.X, P.Y));

		// every up-facing triangle of every other procedural mesh over a road cell
		TArray<FString> CompName;
		TSet<int32> Litter;
		TArray<FTri> Tris;
		TMap<int64, TArray<int32>> Cells;
		for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
		{
			UProceduralMeshComponent* C = *It;
			if (C == Ribbon || C->GetWorld() != World || !C->IsRegistered() || !C->IsVisible()) continue;
			const FTransform X = C->GetComponentTransform();
			bool bNamed = false;
			for (int32 s = 0; s < C->GetNumSections(); ++s)
			{
				const FProcMeshSection* S = C->GetProcMeshSection(s);
				if (!S || !S->bSectionVisible) continue;
				const UMaterialInterface* M = C->GetMaterial(s);
				const FString MN = M ? M->GetName() : FString();
				if (MN.Contains(TEXT("Water")) || MN.Contains(TEXT("Mist")) || MN.Contains(TEXT("Flake")) || MN.Contains(TEXT("Fog"))) continue;
				int32 Comp = CompName.Num();
				if (MN.Contains(TEXT("Litter"))) Litter.Add(bNamed ? CompName.Num() - 1 : Comp);
				if (!bNamed) { CompName.Add(FString::Printf(TEXT("%s.%s (%s)"), C->GetOwner() ? *C->GetOwner()->GetClass()->GetName() : TEXT("?"), *C->GetName(), *MN)); bNamed = true; }
				else Comp = CompName.Num() - 1;
				const TArray<uint32>& I = S->ProcIndexBuffer;
				for (int32 t = 0; t + 2 < I.Num(); t += 3)
				{
					const FVector A = X.TransformPosition(S->ProcVertexBuffer[I[t]].Position), B = X.TransformPosition(S->ProcVertexBuffer[I[t + 1]].Position), Cc = X.TransformPosition(S->ProcVertexBuffer[I[t + 2]].Position);
					// facing: Unreal's front faces wind clockwise seen from the front, so up-facing triangles have (C-A)x(B-A) pointing up
					const float Nz = FVector::CrossProduct(Cc - A, B - A).Z;
					if (Nz <= 0.f) continue;
					const float X0 = FMath::Min3(A.X, B.X, Cc.X), X1 = FMath::Max3(A.X, B.X, Cc.X), Y0 = FMath::Min3(A.Y, B.Y, Cc.Y), Y1 = FMath::Max3(A.Y, B.Y, Cc.Y);
					const int32 I0 = FMath::FloorToInt(X0 / 200.f), I1 = FMath::FloorToInt(X1 / 200.f), J0 = FMath::FloorToInt(Y0 / 200.f), J1 = FMath::FloorToInt(Y1 / 200.f);
					int32 Idx = -1;
					for (int32 i = I0; i <= I1; ++i)
						for (int32 j = J0; j <= J1; ++j)
						{
							const int64 K = (int64(i) << 32) ^ int64(uint32(j));
							if (!RoadCells.Contains(K)) continue;
							if (Idx < 0) { Idx = Tris.Num(); Tris.Add({ A, B, Cc, Comp, FVector(S->ProcVertexBuffer[I[t]].Color.R, S->ProcVertexBuffer[I[t + 1]].Color.R, S->ProcVertexBuffer[I[t + 2]].Color.R) / 255.f }); }
							Cells.FindOrAdd(K).Add(Idx);
						}
				}
			}
		}
		struct FPoke { float Depth; FVector P; int32 Comp; int32 Ar; };
		TArray<FPoke> Pokes;
		TMap<FString, int32> ByComp;
		int32 Deep5[2] = { 0, 0 }, NPoke[2] = { 0, 0 }, NOn[2] = { 0, 0 };
		for (int32 p = 0; p < Pts.Num(); ++p)
		{
			const FVector& P = Pts[p];
			const TArray<int32>* L = Cells.Find(Key2(P.X, P.Y));
			if (!L) continue;
			float Best = 0.f; int32 BestC = -1;
			for (int32 t : *L)
			{
				const FTri& T = Tris[t];
				// barycentric in XY
				const FVector2D a(T.A), b(T.B), c(T.C), q(P.X, P.Y);
				const float Den = (b.Y - c.Y) * (a.X - c.X) + (c.X - b.X) * (a.Y - c.Y);
				if (FMath::Abs(Den) < 1.e-3f) continue;
				const float wa = ((b.Y - c.Y) * (q.X - c.X) + (c.X - b.X) * (q.Y - c.Y)) / Den;
				const float wb = ((c.Y - a.Y) * (q.X - c.X) + (a.X - c.X) * (q.Y - c.Y)) / Den;
				const float wc = 1.f - wa - wb;
				if (wa < -1.e-4f || wb < -1.e-4f || wc < -1.e-4f) continue;
				if (Litter.Contains(T.Comp) && wa * T.RA.X + wb * T.RA.Y + wc * T.RA.Z < 0.05f) continue;   // (the litter draws nothing where its red is 0: ForestFloor.cpp)
				const float Z = wa * T.A.Z + wb * T.B.Z + wc * T.C.Z;
				const float D = Z - P.Z;
				if (D > 1.f && D < 200.f && D > Best) { Best = D; BestC = T.Comp; }
			}
			if (BestC >= 0)
			{
				const int32 Ar = Area(P.X, P.Y);
				Pokes.Add({ Best, P, BestC, Ar }); ++NPoke[Ar]; if (Best > 5.f) ++Deep5[Ar]; if (JeebTerrain::PathClearance(P.X, P.Y) < 0.f) ++NOn[Ar];   // (on the road itself, inside its edge: the ribbon is 1.4 times as wide, its outer band frayed by M_Dirt)
				FString Cls; CompName[BestC].Split(TEXT("."), &Cls, nullptr);
				ByComp.FindOrAdd(FString::Printf(TEXT("%s, %s"), AreaName[Ar], *Cls))++;
			}
		}
		Pokes.Sort([](const FPoke& A, const FPoke& B) { return A.Depth > B.Depth; });
		TArray<FPoke> Worst;
		for (const FPoke& K : Pokes)
		{
			bool bNear = false;
			int32 InArea = 0;
			for (const FPoke& W : Worst) { if (FVector2D::DistSquared(FVector2D(W.P), FVector2D(K.P)) < FMath::Square(1500.f)) { bNear = true; break; } InArea += W.Ar == K.Ar; }
			if (!bNear && InArea < (K.Ar ? 5 : 12)) Worst.Add(K);
		}
		for (const TPair<FString, int32>& B : ByComp) UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK pokes by %s: %d"), *B.Key, B.Value);
		for (int32 i = 0; i < Worst.Num(); ++i)
		{
			const FPoke& K = Worst[i];
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK pokes worst %d: %.1f cm over the ribbon at %.0f %.0f %.0f (DrawnHeight %.0f, HeightAt %.0f, world 8 m mesh %.0f; %s)"), i + 1, K.Depth, K.P.X, K.P.Y, K.P.Z,
				JeebTerrain::DrawnHeight(K.P.X, K.P.Y), JeebTerrain::HeightAt(K.P.X, K.P.Y), JeebTerrain::WorldMeshHeight(K.P.X, K.P.Y), *(CompName[K.Comp] + TEXT("; ") + AreaName[K.Ar]));
		}
		for (int32 a = 0; a < 2; ++a)
			UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK pokes total, %s: %d ribbon points have something drawn over them (%d by more than 5 cm), %d of them on the road inside its edge: %s"), AreaName[a], NPoke[a], Deep5[a], NOn[a], NOn[a] == 0 ? TEXT("PASS") : TEXT("FAIL"));
		UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK pokes: %d ribbon points (%d vertices), %d triangles near roads from %d meshes"), Pts.Num(), NV, Tris.Num(), CompName.Num());
	}

	void GrassReport(UWorld* World, const TSet<int64>& RoadCells)
	{
		int32 Tufts = 0, Near = 0, On = 0;
		FVector2D First(0.f, 0.f);
		for (TActorIterator<AMeadow> It(World); It; ++It)
		{
			TArray<UInstancedStaticMeshComponent*> Comps; It->GetComponents(Comps);
			for (UInstancedStaticMeshComponent* C : Comps)
				for (int32 i = 0; i < C->GetInstanceCount(); ++i)
				{
					FTransform T; C->GetInstanceTransform(i, T, true);
					const FVector P = T.GetLocation();
					++Tufts;
					if (!RoadCells.Contains(Key2(P.X, P.Y))) continue;
					++Near;
					if (JeebTerrain::PathClearance(P.X, P.Y) < -40.f) { if (On++ == 0) First = FVector2D(P); }
				}
		}
		UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK grass: %d tufts built, %d on road cells, %d more than 40 cm inside a road's edge (first at %.0f %.0f): %s"),
			Tufts, Near, On, First.X, First.Y, On == 0 ? TEXT("PASS") : TEXT("FAIL"));
	}
}

void JeebRoadCheck::Run(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("RoadCheck"))) return;
	const double T0 = FPlatformTime::Seconds();
	SideReport();
	TSet<int64> RoadCells;
	PokeReport(World, RoadCells);
	GrassReport(World, RoadCells);
	UE_LOG(LogTemp, Display, TEXT("JEEBROADCHECK done in %.0f ms"), (FPlatformTime::Seconds() - T0) * 1000.0);
}
