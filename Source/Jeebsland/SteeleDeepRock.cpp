#include "SteeleDeep.h"
#include "SteeleDeepInternal.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Async/ParallelFor.h"
#include "Async/Async.h"
#include "Tasks/Task.h"
#include "Misc/App.h"
#include "Async/TaskGraphInterfaces.h"
#include "JeebGameInstance.h"
#include <atomic>

// The Delve's rock: the field (SteeleDeep.cpp) meshed by surface nets on a 75 cm grid in 12 m chunks, grouped into 48 m blocks. The same
// method as The Deeps' (DeepCaves.cpp ComputeRock: the quads wound by their cells' order, specks dropped, normals checked against their faces).
// Section 0: the cave rock (drawn); section 1: the mounds' hidden frames (collision only, inside the community models).

namespace
{
	TAutoConsoleVariable<int32> CVarDelveAsync(TEXT("jeeb.Delve.BuildLater"), 1, TEXT("The Delve (players' machines; read at the world's build): 1 builds the rock on worker threads after joining (finished at once if this player is near it), 0 before joining."));
}

struct FDelveRockBuild
{
	struct FSec { TArray<FVector> V, N; TArray<FLinearColor> C; TArray<FVector2D> U0, U1, U2; TArray<int32> T; };
	struct FBlock { FSec S[2]; FBox Box = FBox(ForceInit); };
	TArray<FBlock> Blocks;
	uint32 MeshHash = 0;
	int32 AllTris = 0, Specks = 0, ChunksAll = 0, ChunksUsed = 0, Made = 0;
	int32 Faces = 0, BadBefore = 0, BadAfter = 0, Twisted = 0;
	bool bBackground = false;
	double MsWall = 0.0, MsMake = 0.0;
};

namespace JeebDelve
{
namespace Detail
{
	struct FLookGrid
	{
		TMap<FIntVector, TArray<FVector>> Torches;   // 10 m cells
		static FIntVector C10(const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / 1000.f), FMath::FloorToInt(P.Y / 1000.f), FMath::FloorToInt(P.Z / 1000.f)); }
		void Make() { for (const FLightSrc& L : GLights) if (L.bFlicker) Torches.FindOrAdd(C10(L.At)).Add(L.At); }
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
			// by the Underground River: its channel and the walls just over it
			for (const FRoom& R : GRooms)
			{
				if (R.Kind != ERoom::River || !R.Box.ExpandBy(300.f).IsInside(P)) continue;
				W = FMath::Max(W, Sm(260.f, 40.f, P.Z - R.C.Z));
			}
			// seeps down the walls of the Coil's burrows (the lower levels), a few in the galleries
			const float Sn = FMath::PerlinNoise3D(FVector(P.X / 240.f, P.Y / 240.f, P.Z / 1600.f) + FVector(-3.7f, 1.1f, 5.3f));
			const float Big = FMath::PerlinNoise3D(P / 3100.f + FVector(4.3f, -2.6f, 1.4f));
			const float Deep = P.Z < GLevels[1] - 600.f ? 1.f : 0.5f;
			W = FMath::Max(W, Sm(0.3f, 0.52f, Sn) * Sm(-0.25f, 0.2f, Big) * (1.f - Sm(0.55f, 0.8f, FMath::Abs(N.Z))) * 0.85f * Deep);
			return W;
		}
	};
	float Crevice(const FVector& P, const FVector& N)
	{
		const float A = FMath::Clamp(-CaveField(P + N * 70.f) / 70.f, 0.f, 1.f), B = FMath::Clamp(-CaveField(P + N * 180.f) / 180.f, 0.f, 1.f);
		return Sm(0.12f, 0.7f, 1.f - 0.4f * A - 0.6f * B);
	}
	// a corner whose normal points against a face round it takes its faces' mean (as The Deeps' FixNormals, without the splitting: logged)
	void FixNormals(const TArray<FVector>& V, TArray<FVector>& N, const TArray<int32>& T, const TArray<int32>& Weld, int32 NWeld, FDelveRockBuild& B)
	{
		const int32 NT = T.Num() / 3;
		TArray<FVector> Fa; Fa.SetNumUninitialized(NT);
		for (int32 t = 0; t < NT; ++t) Fa[t] = -FVector::CrossProduct(V[T[3 * t + 1]] - V[T[3 * t]], V[T[3 * t + 2]] - V[T[3 * t]]);
		TArray<FVector> Acc; Acc.SetNumZeroed(NWeld);
		TArray<uint8> Fix; Fix.SetNumZeroed(V.Num());
		for (int32 t = 0; t < NT; ++t)
		{
			if (Fa[t].SizeSquared() < 1.f) continue;
			++B.Faces;
			bool bBad = false;
			for (int32 c = 0; c < 3; ++c) { const int32 v = T[3 * t + c]; Acc[Weld[v]] += Fa[t]; if (FVector::DotProduct(Fa[t], N[v]) < 0.f) { Fix[v] = 1; bBad = true; } }
			B.BadBefore += bBad ? 1 : 0;
		}
		for (int32 v = 0; v < V.Num(); ++v) if (Fix[v]) { const FVector M = Acc[Weld[v]].GetSafeNormal(); if (!M.IsNearlyZero()) N[v] = M; }
		for (int32 t = 0; t < NT; ++t)
		{
			if (Fa[t].SizeSquared() < 1.f) continue;
			bool bBad = false;
			for (int32 c = 0; c < 3; ++c) bBad |= FVector::DotProduct(Fa[t], N[T[3 * t + c]]) < 0.f;
			B.BadAfter += bBad ? 1 : 0;
		}
	}
	void DelveParallel(int32 Num, TFunctionRef<void(int32)> Body, bool bBackground)
	{
		if (FApp::ShouldUseThreadingForPerformance()) { ParallelFor(Num, Body, bBackground ? EParallelForFlags::BackgroundPriority : EParallelForFlags::None); return; }
		std::atomic<int32> Next{ 0 };
		auto Work = [&Next, Num, &Body]() { for (int32 i = Next++; i < Num; i = Next++) Body(i); };
		TArray<UE::Tasks::FTask> Ts;
		const int32 NT = FMath::Clamp(FTaskGraphInterface::Get().GetNumWorkerThreads(), 1, 8);
		for (int32 k = 0; k < NT; ++k) Ts.Add(UE::Tasks::Launch(TEXT("DelveRock"), [&Work]() { Work(); }));
		Work();
		UE::Tasks::Wait(Ts);
	}

	void ComputeRock(FDelveRockBuild& B, bool bServer)
	{
		const double T0 = FPlatformTime::Seconds();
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
		for (const FMouth& M : GMouths) AddBox(M.Box);
		TArray<FIntVector> Chunks = Want.Array();
		Chunks.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		struct FOut { TArray<FVector> V, N; TArray<uint8> K; TArray<FLinearColor> D; TArray<float> In; TArray<int32> T; };
		TArray<FOut> Outs; Outs.SetNum(Chunks.Num());
		FLookGrid Looks;
		if (!bServer) Looks.Make();
		volatile int32 Twisted = 0;
		DelveParallel(Chunks.Num(), [&](int32 ci)
		{
			const FIntVector Ck = Chunks[ci];
			constexpr int32 NP = CN + 3;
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
					Acc += FMath::Lerp(FVector(p & 1, (p >> 1) & 1, (p >> 2) & 1), FVector(q & 1, (q >> 1) & 1, (q >> 2) & 1), T); ++Nn;
				}
				const FVector Lp = Acc / Nn;
				const FVector W((I0.X + a + Lp.X) * VS, (I0.Y + b + Lp.Y) * VS, (I0.Z + c + Lp.Z) * VS);
				FVector G(
					(Cv[1] - Cv[0]) + (Cv[3] - Cv[2]) + (Cv[5] - Cv[4]) + (Cv[7] - Cv[6]),
					(Cv[2] - Cv[0]) + (Cv[3] - Cv[1]) + (Cv[6] - Cv[4]) + (Cv[7] - Cv[5]),
					(Cv[4] - Cv[0]) + (Cv[5] - Cv[1]) + (Cv[6] - Cv[2]) + (Cv[7] - Cv[3]));
				const FVector N = (-G).GetSafeNormal();
				CellV[Cx(a, b, c)] = O.V.Add(W);
				O.N.Add(N.IsNearlyZero() ? FVector::UpVector : N);
			}
			TArray<int32> Tri;
			for (int32 a = 1; a <= CN; ++a) for (int32 b = 1; b <= CN; ++b) for (int32 c = 1; c <= CN; ++c)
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
					// (wound by the four cells' order round the grid edge: a quad turns round exactly when its edge's low end is rock; The Deeps' fix)
					FVector Rock = FVector::ZeroVector; Rock[Axis] = F0 >= 0.f ? -1.f : 1.f;
					const FVector Cr = FVector::CrossProduct(O.V[Q[1]] - O.V[Q[0]], O.V[Q[2]] - O.V[Q[0]]);
					if ((FVector::DotProduct(Cr, Rock) < 0.f) != (F0 >= 0.f)) FPlatformAtomics::InterlockedIncrement(&Twisted);
					if (F0 >= 0.f) Swap(Q[1], Q[3]);
					if (FVector::DistSquared(O.V[Q[0]], O.V[Q[2]]) <= FVector::DistSquared(O.V[Q[1]], O.V[Q[3]])) Tri.Append({ Q[0], Q[1], Q[2], Q[0], Q[2], Q[3] });
					else Tri.Append({ Q[1], Q[2], Q[3], Q[1], Q[3], Q[0] });
				}
			}
			// what each point is: the caves' wall (1), a mound's hidden frame (2), or the hidden ground (0, left out)
			O.K.SetNumZeroed(O.V.Num()); O.D.SetNumZeroed(O.V.Num()); O.In.SetNumZeroed(O.V.Num());
			for (int32 v = 0; v < O.V.Num(); ++v)
			{
				const FVector P = O.V[v];
				const float Cf = CaveField(P), Hd = HoodIn(P);
				// (the portal's own face and the first 1.2 m in: the mound model shows there, so the rock is the hidden frame, not drawn over it)
				bool bFace = false;
				for (const FMouth& M : GMouths) bFace |= M.Box.IsInside(P) && FVector2D::DotProduct(XY(P) - XY(M.At), M.D) < 120.f;
				const bool bCave = Cf < 400.f && !bFace;
				const bool bHood = !bCave && (Hd > -400.f || (bFace && Cf < 400.f));
				O.K[v] = bCave ? 1 : bHood ? 2 : 0;
				O.In[v] = bCave ? Sm(250.f, 900.f, MouthNear(P)) : 0.f;
				if (bServer || !bCave) continue;
				O.D[v] = FLinearColor(Cf > -150.f ? 1.f : 0.f, Looks.Wet(P, O.N[v]), Crevice(P, O.N[v]), Looks.Warm(P));
			}
			for (int32 t = 0; t + 2 < Tri.Num(); t += 3) if (O.K[Tri[t]] || O.K[Tri[t + 1]] || O.K[Tri[t + 2]]) O.T.Append({ Tri[t], Tri[t + 1], Tri[t + 2] });
		}, B.bBackground);
		B.Twisted = Twisted;
		// one mesh per 48 m block
		TMap<FIntVector, TArray<int32>> Blocks;
		for (int32 ci = 0; ci < Chunks.Num(); ++ci) if (Outs[ci].T.Num()) Blocks.FindOrAdd(FIntVector(FMath::FloorToInt(Chunks[ci].X / 4.f), FMath::FloorToInt(Chunks[ci].Y / 4.f), FMath::FloorToInt(Chunks[ci].Z / 4.f))).Add(ci);
		TArray<FIntVector> Keys; Blocks.GetKeys(Keys);
		Keys.Sort([](const FIntVector& A, const FIntVector& Bb) { return A.X != Bb.X ? A.X < Bb.X : A.Y != Bb.Y ? A.Y < Bb.Y : A.Z < Bb.Z; });
		B.ChunksAll = Chunks.Num(); B.ChunksUsed = Outs.FilterByPredicate([](const FOut& O) { return O.T.Num() > 0; }).Num();
		for (const FIntVector& Key : Keys)
		{
			TArray<FVector> V, N; TArray<uint8> K; TArray<FLinearColor> D; TArray<float> In; TArray<int32> T;
			for (const int32 ci : Blocks[Key])
			{
				const FOut& O = Outs[ci];
				const int32 Base = V.Num();
				V.Append(O.V); N.Append(O.N); K.Append(O.K); D.Append(O.D); In.Append(O.In);
				for (const int32 t : O.T) T.Add(Base + t);
				B.MeshHash = FCrc::MemCrc32(O.V.GetData(), O.V.Num() * sizeof(FVector), B.MeshHash);
				B.MeshHash = FCrc::MemCrc32(O.T.GetData(), O.T.Num() * sizeof(int32), B.MeshHash);
			}
			// (pieces of fewer than 16 triangles that do not reach the block's edge are dropped, on the server too: floating flakes)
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
			FDelveRockBuild::FBlock& Out = B.Blocks.AddDefaulted_GetRef();
			for (const FVector& P : V) Out.Box += P;
			B.AllTris += T.Num() / 3;
			if (!bServer) FixNormals(V, N, T, Id, WeldMap.Num(), B);
			TArray<float> MinFz; MinFz.Init(1.f, V.Num());
			for (int32 t = 0; t + 2 < T.Num(); t += 3)
			{
				const float Fz = (-FVector::CrossProduct(V[T[t + 1]] - V[T[t]], V[T[t + 2]] - V[T[t]])).GetSafeNormal().Z;
				for (int32 c = 0; c < 3; ++c) MinFz[T[t + c]] = FMath::Min(MinFz[T[t + c]], Fz);
			}
			auto Proj = [](const FVector& P, const FVector& Nn)
			{
				const FVector An = Nn.GetAbs();
				return (An.Z >= An.X && An.Z >= An.Y) ? FVector2D(P.X / 1000.f, P.Y / 1000.f) : An.X >= An.Y ? FVector2D(P.Y / 1000.f, P.Z / 1000.f) : FVector2D(P.X / 1000.f, P.Z / 1000.f);
			};
			// the two sections: a face with a cave corner is drawn rock; one all on a mound's frame (or the hidden ground beside it) the hidden frame
			TArray<int32> Map[2]; Map[0].Init(-1, V.Num()); Map[1].Init(-1, V.Num());
			for (int32 t = 0; t + 2 < T.Num(); t += 3)
			{
				bool bCave = false;
				for (int32 c = 0; c < 3; ++c) bCave |= K[T[t + c]] == 1;
				const int32 s = bCave ? 0 : 1;
				FDelveRockBuild::FSec& S = Out.S[s];
				for (int32 c = 0; c < 3; ++c)
				{
					const int32 v = T[t + c];
					if (Map[s][v] < 0)
					{
						Map[s][v] = S.V.Add(V[v]);
						S.N.Add(N[v]);
						if (!bServer)
						{
							S.U0.Add(Proj(V[v], N[v]));
							S.U1.Add(FVector2D::ZeroVector);
							S.U2.Add(FVector2D(In[v], 0.f));
							const bool bFloor = K[v] == 1 && D[v].R > 0.f && MinFz[v] > 0.2f;
							S.C.Add(FLinearColor(bFloor ? Sm(0.55f, 0.85f, N[v].Z) : 0.f, D[v].G, D[v].B, D[v].A));
						}
					}
					S.T.Add(Map[s][v]);
				}
			}
		}
		B.MsWall = (FPlatformTime::Seconds() - T0) * 1000.0;
	}
}
}

using namespace JeebDelve;
using namespace JeebDelve::Detail;

ASteeleDeep::ASteeleDeep()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ASteeleDeep::BeginPlay()
{
	Super::BeginPlay();
	if (!JeebDelve::Ready()) { SetActorTickEnabled(false); return; }
	if (UJeebGameInstance::InMenu(this)) { UE_LOG(LogTemp, Log, TEXT("JEEBDELVE menu: the rock is built on joining a world")); SetActorTickEnabled(false); return; }
	const bool bServer = IsNetMode(NM_DedicatedServer);
	BuildRock(bServer);
	BuildThings(bServer);
	SpawnSeams();
	if (!bServer)
	{
		// the peaceful miners and tally goblins: looks only, on each player's machine (SteeleDeepFolk.cpp)
		int32 i = 0;
		for (const FMiner& M : JeebDelve::Miners())
			if (ADelveMiner* A = GetWorld()->SpawnActor<ADelveMiner>(M.At, FRotator(0.f, M.Yaw, 0.f))) A->Setup(M, i++);
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE miners: %d built"), i);
	}
	if (bServer) SetActorTickEnabled(false);
}

void ASteeleDeep::EndPlay(const EEndPlayReason::Type Why)
{
	if (PendingTask.IsValid()) PendingTask.Wait();
	Pending.Reset();
	Super::EndPlay(Why);
}

void ASteeleDeep::BuildRock(bool bServer)
{
	if (!bServer)
	{
		if (UMaterialInterface* Dm = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Caves/M_DeepRock.M_DeepRock")))
		{
			RockMat = UMaterialInstanceDynamic::Create(Dm, this);
			// (the Delve's own rock: dark slate ironstone, warmer and darker than The Deeps' pale hill rock)
			RockMat->SetVectorParameterValue(TEXT("CaveTint"), FLinearColor(0.62f, 0.5f, 0.44f));
		}
	}
	if (IsNetMode(NM_Client) && CVarDelveAsync.GetValueOnGameThread() != 0)
	{
		Pending = MakeShared<FDelveRockBuild, ESPMode::ThreadSafe>();
		PendingStart = FPlatformTime::Seconds();
		TSharedPtr<FDelveRockBuild, ESPMode::ThreadSafe> P = Pending;
		P->bBackground = true;
		PendingTask = Async(EAsyncExecution::Thread, [P]() { ComputeRock(*P, false); });
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE rock: building on worker threads after the join"));
		return;
	}
	FDelveRockBuild B;
	ComputeRock(B, bServer);
	MakeRock(B, bServer);
}

void ASteeleDeep::FinishRockNow(const TCHAR* Why)
{
	if (!Pending.IsValid()) return;
	const double W0 = FPlatformTime::Seconds();
	if (PendingTask.IsValid()) PendingTask.Wait();
	UE_LOG(LogTemp, Log, TEXT("JEEBDELVE rock: finished now (%s): waited %.0f ms"), Why, (FPlatformTime::Seconds() - W0) * 1000.0);
	TSharedPtr<FDelveRockBuild, ESPMode::ThreadSafe> Keep = Pending;
	Pending.Reset();   // (so MakeRock makes every block left now)
	MakeRock(*Keep, false);
}

void ASteeleDeep::MakeRock(FDelveRockBuild& B, bool bServer)
{
	const double T0 = FPlatformTime::Seconds();
	for (; B.Made < B.Blocks.Num(); ++B.Made)
	{
		FDelveRockBuild::FBlock& Bk = B.Blocks[B.Made];
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(RootComponent);
		PM->bUseAsyncCooking = true;
		PM->RegisterComponent();
		for (int32 s = 0; s < 2; ++s)
		{
			FDelveRockBuild::FSec& S = Bk.S[s];
			if (S.T.Num() == 0) continue;
			PM->CreateMeshSection_LinearColor(s, S.V, S.T, S.N, S.U0, S.U1, S.U2, TArray<FVector2D>(), S.C, TArray<FProcMeshTangent>(), true);
			if (s == 1) PM->SetMeshSectionVisible(1, false);   // (the mounds' hidden frames: collision only, the models are drawn)
		}
		PM->SetCollisionProfileName(TEXT("BlockAll"));
		PM->ComponentTags.Add(FName(TEXT("JeebCave")));
		PM->SetCastShadow(!bServer);
		// (lighting: the deep rock takes only the torches and the carried light, channel 1; the blocks by a mouth the sun too)
		bool bSun = false;
		for (const FMouth& M : GMouths) bSun |= Bk.Box.Intersect(M.Box.ExpandBy(2000.f));
		PM->SetLightingChannels(bSun, true, false);
		PM->bCastShadowAsTwoSided = true;
		if (!bServer) { if (RockMat) PM->SetMaterial(0, RockMat); PM->SetCachedMaxDrawDistance(14000.f); PM->LDMaxDrawDistance = 14000.f; }
		else PM->SetVisibility(false);
		Rock.Add(PM);
		Bk = FDelveRockBuild::FBlock();
		if (Pending.IsValid() && B.Made + 1 < B.Blocks.Num() && FPlatformTime::Seconds() - T0 > 0.012) { ++B.Made; B.MsMake += (FPlatformTime::Seconds() - T0) * 1000.0; return; }
	}
	B.MsMake += (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogTemp, Log, TEXT("JEEBDELVE mesh: %d chunks of %d, %d meshes, %d triangles, worked out in %.0f ms, made in %.0f ms; hash=%08x; %d speck triangles dropped; winding fixed %d"),
		B.ChunksUsed, B.ChunksAll, Rock.Num(), B.AllTris, B.MsWall, B.MsMake, B.MeshHash, B.Specks, B.Twisted);
	if (!bServer) UE_LOG(LogTemp, Log, TEXT("JEEBDELVE normals: %d faces; %d with a corner against them, after: %d"), B.Faces, B.BadBefore, B.BadAfter);
	Pending.Reset();
	GRockMade = true;
}
