// (2026-12-11, agent caves; owner: "Why is it snowing in the cave?", "Where is this light coming from in the cave? Please make sure there
// no holes in the caves") -CaveCheck, test builds: measures every cave instead of hunting by eye. Once this machine's cave rock is all made
// it collects every drawn cave triangle (The Deeps' blocks and the hill, sea and Trollmaw shells, tag JeebCave) and logs JEEBCAVECHECK:
//  - under:  points along every passage and room: the old inside share (InsideAt), the new under-rock test (JeebCaves::Underground), and
//            where snow could fall (snow on the ground over it, or Silver Point's summit snow) yet the old test let it show.
//  - holes:  rays from those points in 42 directions: a ray whose first face is seen from behind (culled: see-through), or that rises out
//            through the ground (the ground is drawn only from above) anywhere but a mouth.
//  - edges:  the drawn rock's open edges (a closed sheet has none): buried under the ground, at a mouth, or open (a crack).
//  - leaks:  every cave light (the Deeps' torches and glows, the hill caves' crystal lights and the Trollmaw's torches): rock within its
//            reach that faces it but is hidden from it by rock. The lights cast no shadows, so that rock is lit through the wall.
// Positions are logged with -ShotEyes eyes to look at them. Nothing here changes the game.
#include "Caves.h"
#if !UE_BUILD_SHIPPING
#include "DeepCaves.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OpenWorld.h"
#include "ProceduralMeshComponent.h"
#include "JeebTuning.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "Async/ParallelFor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	struct FTri { FVector3f A, B, C, Nv; };   // Nv: the drawn (visible) side, unit
	struct FGrid
	{
		static constexpr float Cell = 200.f;
		TArray<FTri> Tris;
		TMap<FIntVector, TArray<int32>> Cells;
		static FIntVector Key(const FVector3f& P) { return FIntVector(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell), FMath::FloorToInt(P.Z / Cell)); }
		void Build()
		{
			for (int32 i = 0; i < Tris.Num(); ++i)
			{
				const FTri& T = Tris[i];
				const FVector3f Lo = T.A.ComponentMin(T.B).ComponentMin(T.C), Hi = T.A.ComponentMax(T.B).ComponentMax(T.C);
				const FIntVector A = Key(Lo), B = Key(Hi);
				for (int32 x = A.X; x <= B.X; ++x) for (int32 y = A.Y; y <= B.Y; ++y) for (int32 z = A.Z; z <= B.Z; ++z) Cells.FindOrAdd(FIntVector(x, y, z)).Add(i);
			}
		}
	};
	// two-sided Moller-Trumbore: t along D (unit) or -1
	inline float HitT(const FTri& T, const FVector3f& O, const FVector3f& D)
	{
		const FVector3f E1 = T.B - T.A, E2 = T.C - T.A, Pv = FVector3f::CrossProduct(D, E2);
		const float Det = FVector3f::DotProduct(E1, Pv);
		if (FMath::Abs(Det) < 1.0e-6f) return -1.f;
		const float Inv = 1.f / Det;
		const FVector3f Tv = O - T.A;
		const float U = FVector3f::DotProduct(Tv, Pv) * Inv;
		if (U < 0.f || U > 1.f) return -1.f;
		const FVector3f Qv = FVector3f::CrossProduct(Tv, E1);
		const float V = FVector3f::DotProduct(D, Qv) * Inv;
		if (V < 0.f || U + V > 1.f) return -1.f;
		return FVector3f::DotProduct(E2, Qv) * Inv;
	}
	// walks the grid's cells along the ray (3D DDA); Visit(list, tExitOfCell) returns true to stop
	template <typename FVisit> void Walk(const FGrid& G, const FVector3f& O, const FVector3f& D, float TMax, FVisit&& Visit)
	{
		const float C = FGrid::Cell;
		FIntVector K = FGrid::Key(O);
		int32 St[3]; float Tm[3], Td[3];
		for (int32 a = 0; a < 3; ++a)
		{
			const float Da = D[a];
			St[a] = Da > 0.f ? 1 : -1;
			if (FMath::Abs(Da) < 1.0e-8f) { Tm[a] = Td[a] = 1.0e30f; continue; }
			const float Edge = (K[a] + (Da > 0.f ? 1 : 0)) * C;
			Tm[a] = (Edge - O[a]) / Da; Td[a] = C / FMath::Abs(Da);
		}
		for (int32 Guard = 0; Guard < 4096; ++Guard)
		{
			const float TExit = FMath::Min3(Tm[0], Tm[1], Tm[2]);
			if (const TArray<int32>* L = G.Cells.Find(K)) { if (Visit(*L, TExit)) return; }
			if (TExit > TMax) return;
			const int32 Ax = Tm[0] <= Tm[1] && Tm[0] <= Tm[2] ? 0 : (Tm[1] <= Tm[2] ? 1 : 2);
			K[Ax] += St[Ax]; Tm[Ax] += Td[Ax];
		}
	}
	struct FCast { float Front = 1.0e30f, Back = 1.0e30f; int32 FrontTri = -1; };
	FCast CastRay(const FGrid& G, const FVector3f& O, const FVector3f& D, float TMax)
	{
		FCast R;
		Walk(G, O, D, TMax, [&](const TArray<int32>& L, float TExit)
		{
			for (const int32 i : L)
			{
				const FTri& T = G.Tris[i];
				const float t = HitT(T, O, D);
				if (t <= 2.f || t > TMax) continue;
				if (FVector3f::DotProduct(D, T.Nv) < 0.f) { if (t < R.Front) { R.Front = t; R.FrontTri = i; } }
				else R.Back = FMath::Min(R.Back, t);
			}
			return R.Front <= TExit;
		});
		return R;
	}
	bool Blocked(const FGrid& G, const FVector3f& A, const FVector3f& B, int32 Skip)
	{
		const FVector3f Dv = B - A; const float Len = Dv.Size();
		if (Len < 10.f) return false;
		const FVector3f D = Dv / Len;
		bool bHit = false;
		Walk(G, A, D, Len, [&](const TArray<int32>& L, float)
		{
			for (const int32 i : L)
			{
				if (i == Skip) continue;
				const float t = HitT(G.Tris[i], A, D);
				if (t > 5.f && t < Len - 5.f) { bHit = true; return true; }
			}
			return false;
		});
		return bHit;
	}
	bool InMouthZone(const FVector& P, float Pad)
	{
		for (const JeebDeep::FMouth& M : JeebDeep::Mouths()) if (M.Box.ExpandBy(Pad).IsInside(P)) return true;
		for (const JeebCaves::FCave& C : JeebCaves::All())
		{
			if (C.St.Num() == 0) continue;
			const FVector2D Q = FVector2D(P.X, P.Y) - C.Mouth;
			const float Al = FVector2D::DotProduct(Q, C.D), La = FVector2D::DotProduct(Q, FVector2D(-C.D.Y, C.D.X));
			if (Al > -(JeebCaves::HoodEnd + Pad) && Al < 600.f + Pad && FMath::Abs(La) < C.St[0].HalfW + JeebCaves::HoodEnd + Pad) return true;
		}
		return false;
	}
	FString Eye(const FVector& At, const FVector& LookAt, float Phase = 0.f)
	{
		const FVector D = (LookAt - At).GetSafeNormal();
		return FString::Printf(TEXT("%.0f_%.0f_A%.0f_%.0f_%.0f_%g"), At.X, At.Y, At.Z, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(D.Z, -1.f, 1.f))), Phase);
	}
	// places counted in 10 m cells, the busiest first
	struct FPlaces
	{
		TMap<FIntVector, TPair<int32, FString>> M;
		void Add(const FVector& P, const FString& Note) { TPair<int32, FString>& E = M.FindOrAdd(FIntVector(FMath::FloorToInt(P.X / 1000.f), FMath::FloorToInt(P.Y / 1000.f), FMath::FloorToInt(P.Z / 1000.f))); if (E.Key++ == 0) E.Value = Note; }
		void Log(const TCHAR* What, int32 Max) const
		{
			TArray<TPair<int32, FString>> L; for (const auto& KV : M) L.Add(KV.Value);
			L.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key > B.Key; });
			for (int32 i = 0; i < FMath::Min(Max, L.Num()); ++i) UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK %s %d: x%d %s"), What, i, L[i].Key, *L[i].Value);
		}
	};
	struct FSample { FVector P; FString Cave; float FromMouth = 0.f; };

	void RunCheck(UWorld* World)
	{
		const double T0 = FPlatformTime::Seconds();
		// ---- every drawn cave triangle
		FGrid G;
		int32 Comps = 0;
		for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
		{
			UProceduralMeshComponent* PM = *It;
			if (!PM || PM->GetWorld() != World || !PM->ComponentHasTag(FName(TEXT("JeebCave"))) || !PM->IsVisible()) continue;
			++Comps;
			const FTransform Xf = PM->GetComponentTransform();
			for (int32 s = 0; s < PM->GetNumSections(); ++s)
			{
				const FProcMeshSection* S = PM->GetProcMeshSection(s);
				if (!S || !S->bSectionVisible) continue;
				const TArray<FProcMeshVertex>& V = S->ProcVertexBuffer; const TArray<uint32>& I = S->ProcIndexBuffer;
				for (int32 t = 0; t + 2 < I.Num(); t += 3)
				{
					FTri T;
					T.A = FVector3f(Xf.TransformPosition(V[I[t]].Position)); T.B = FVector3f(Xf.TransformPosition(V[I[t + 1]].Position)); T.C = FVector3f(Xf.TransformPosition(V[I[t + 2]].Position));
					const FVector3f Cr = FVector3f::CrossProduct(T.B - T.A, T.C - T.A);
					if (Cr.SizeSquared() < 1.0e-4f) continue;
					T.Nv = -Cr.GetSafeNormal();   // (wound with the cross product into the rock, as the ground: the drawn side faces the other way)
					G.Tris.Add(T);
				}
			}
		}
		G.Build();
		const double T1 = FPlatformTime::Seconds();
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK rock: %d meshes, %d triangles, %d cells, %.1f s"), Comps, G.Tris.Num(), G.Cells.Num(), T1 - T0);
		// (2026-12-11) the Deeps' hidden shadow shell (DeepCaves.cpp ComputeProxy, tag JeebCaveShadow): the leak check below also asks whether it
		// blocks each lit-through face (caught) and whether it wrongly blocks a face the light really reaches (a false shadow)
		FGrid SG;
		for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
		{
			UProceduralMeshComponent* PM = *It;
			if (!PM || PM->GetWorld() != World || !PM->ComponentHasTag(FName(TEXT("JeebCaveShadow")))) continue;
			const FTransform Xf = PM->GetComponentTransform();
			for (int32 s = 0; s < PM->GetNumSections(); ++s)
				if (const FProcMeshSection* S = PM->GetProcMeshSection(s))
					for (int32 t = 0; t + 2 < S->ProcIndexBuffer.Num(); t += 3)
					{
						FTri T;
						T.A = FVector3f(Xf.TransformPosition(S->ProcVertexBuffer[S->ProcIndexBuffer[t]].Position));
						T.B = FVector3f(Xf.TransformPosition(S->ProcVertexBuffer[S->ProcIndexBuffer[t + 1]].Position));
						T.C = FVector3f(Xf.TransformPosition(S->ProcVertexBuffer[S->ProcIndexBuffer[t + 2]].Position));
						T.Nv = FVector3f::CrossProduct(T.B - T.A, T.C - T.A).GetSafeNormal();
						SG.Tris.Add(T);
					}
		}
		SG.Build();

		// ---- the sample points: along every passage and room, at head height, in the air
		TArray<FSample> Smp;
		if (JeebDeep::Ready())
		{
			auto Near = [](const FVector& P) { float N = 1.0e9f; for (const JeebDeep::FMouth& M : JeebDeep::Mouths()) N = FMath::Min(N, float(FVector::Dist(P, M.At))); return N; };
			for (const JeebDeep::FTunnel& T : JeebDeep::Tunnels())
				for (int32 i = 0; i + 1 < T.P.Num(); ++i)
				{
					const float L = FVector::Dist(T.P[i], T.P[i + 1]);
					for (float a = 0.f; a < L; a += 300.f)
					{
						const FVector P = FMath::Lerp(T.P[i], T.P[i + 1], a / FMath::Max(L, 1.f)) + FVector(0.f, 0.f, FMath::Min(170.f, 0.5f * T.Ht));
						if (JeebDeep::Field(P) < -30.f) Smp.Add({ P, TEXT("Deeps"), Near(P) });
					}
				}
			for (const JeebDeep::FRoom& R : JeebDeep::Rooms())
				for (int32 k = 0; k < 9; ++k)
				{
					const float Ang = FMath::DegreesToRadians(R.Yaw + 45.f * k);
					const float F = k == 8 ? 0.f : 0.55f;
					const FVector P = R.C + FVector(FMath::Cos(Ang) * R.Rx * F, FMath::Sin(Ang) * R.Ry * F, 200.f);
					if (JeebDeep::Field(P) < -30.f) Smp.Add({ P, FString::Printf(TEXT("Deeps %s"), JeebDeep::RoomName(R.Kind)), Near(P) });
				}
		}
		for (const JeebCaves::FCave& C : JeebCaves::All())
			for (int32 s = 0; s < C.St.Num(); s += 2)
			{
				const JeebCaves::FStation& S = C.St[s];
				Smp.Add({ FVector(S.P.X, S.P.Y, S.Floor + FMath::Min(170.f, 0.5f * S.Height)), C.Name, S.A });
			}

		// ---- under: the old and the new under-rock test, and where snow could show
		{
			const FVector2D Mid = JeebOpen::SilverMid();
			int32 N = 0, OldLow = 0, NewLow = 0, SnowOld = 0, SnowNew = 0, Above = 0, NMouth = 0, SnowMouthOld = 0, SnowMouthNew = 0;
			FPlaces OldP, AboveP;
			for (const FSample& S : Smp)
			{
				const bool bMouthZ = InMouthZone(S.P, 0.f);   // (in a mouth's frame box: the light is meant to fade in there)
				if (!bMouthZ) ++N; else ++NMouth;
				const float Old = JeebCaves::InsideAt(S.P), New = JeebCaves::Underground(S.P);
				const float H = JeebTerrain::HeightAt(S.P.X, S.P.Y);
				const bool bSnow = JeebOpen::SnowOnGround(S.P.X, S.P.Y) > 0.05f
					|| (FVector2D::Distance(FVector2D(S.P.X, S.P.Y), Mid) < 17000.f && S.P.Z > JeebOpen::SilverTop - 4500.f);
				if (!bMouthZ && Old < 0.9f) { ++OldLow; OldP.Add(S.P, FString::Printf(TEXT("%s old %.2f new %.2f, %.1f m under the ground, %.0f m in, snow there %d, eye %s"), *S.Cave, Old, New, (H - S.P.Z) / 100.f, S.FromMouth / 100.f, bSnow ? 1 : 0, *Eye(S.P, S.P + FVector(300.f, 0.f, 0.f)))); }
				if (!bMouthZ && New < 0.9f) ++NewLow;
				if (bSnow && Old < 0.95f) ++(bMouthZ ? SnowMouthOld : SnowOld);
				if (bSnow && New < 0.95f) ++(bMouthZ ? SnowMouthNew : SnowNew);
				// (a flake is drawn only over its ground: a point of passage air over the ground is open to the snow, and a hole)
				for (const float Up : { 0.f, 200.f })
				{
					const FVector Q = S.P + FVector(0.f, 0.f, Up);
					if (Up > 0.f && JeebDeep::Ready() && S.Cave.StartsWith(TEXT("Deeps")) && JeebDeep::Field(Q) > -20.f) continue;
					if (!JeebCaves::UnderGround(Q, JeebTerrain::HeightAt(Q.X, Q.Y))) { ++Above; AboveP.Add(Q, FString::Printf(TEXT("%s %.1f m under the ground, eye %s"), *S.Cave, (JeebTerrain::HeightAt(Q.X, Q.Y) - Q.Z) / 100.f, *Eye(S.P, Q + FVector(0.f, 0.f, 300.f)))); }
				}
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK under: %d points past the mouths' frames: old inside under 0.9 at %d (snow could fall round the camera at %d), new under-rock test under 0.9 at %d (at %d); %d points in a mouth's frame: snow round the camera old %d, new %d; passage air not under the ground (flakes drawn there) at %d of all"),
				N, OldLow, SnowOld, NewLow, SnowNew, NMouth, SnowMouthOld, SnowMouthNew, Above);
			OldP.Log(TEXT("old-inside-low"), 10);
			AboveP.Log(TEXT("air-over-ground"), 10);
		}

		// ---- holes: rays from every point
		{
			TArray<FVector3f> Dirs;
			const int32 ND = 42;
			for (int32 i = 0; i < ND; ++i)
			{
				const float Z = 1.f - 2.f * (i + 0.5f) / ND, R = FMath::Sqrt(FMath::Max(0.f, 1.f - Z * Z)), Ph = i * 2.39996323f;
				Dirs.Add(FVector3f(R * FMath::Cos(Ph), R * FMath::Sin(Ph), Z));
			}
			struct FRes { int32 Rays = 0, Back = 0, Out = 0, Mouth = 0, Free = 0; TArray<TPair<FVector, FString>> Spots; };
			TArray<FRes> Res; Res.SetNum(Smp.Num());
			ParallelFor(Smp.Num(), [&](int32 si)
			{
				const FSample& S = Smp[si];
				FRes& R = Res[si];
				const FVector3f O(S.P);
				for (const FVector3f& D : Dirs)
				{
					++R.Rays;
					const float TMax = 4000.f;
					const FCast C = CastRay(G, O, D, TMax);
					const float TEnd = FMath::Min(C.Front, TMax);
					// does it rise out through the ground before its first drawn face?
					float TOut = -1.f;
					for (float t = 25.f; t < TEnd; t += 50.f)
					{
						const FVector3f Q = O + D * t;
						if (Q.Z > JeebTerrain::HeightAt(Q.X, Q.Y) + 30.f) { TOut = t; break; }
					}
					if (TOut > 0.f)
					{
						const FVector Q(O + D * TOut);
						if (InMouthZone(Q, 400.f)) ++R.Mouth;
						else { ++R.Out; R.Spots.Add({ Q, FString::Printf(TEXT("%s: out through the ground at %.0f %.0f %.0f, %.1f m from the point; eye %s"), *S.Cave, Q.X, Q.Y, Q.Z, TOut / 100.f, *Eye(S.P, Q)) }); }
					}
					else if (C.Back < C.Front)
					{
						const FVector Q(O + D * C.Back);
						if (InMouthZone(Q, 200.f)) ++R.Mouth;
						else { ++R.Back; R.Spots.Add({ Q, FString::Printf(TEXT("%s: a face seen from behind at %.0f %.0f %.0f, %.1f m from the point; eye %s"), *S.Cave, Q.X, Q.Y, Q.Z, C.Back / 100.f, *Eye(S.P, Q)) }); }
					}
					else if (C.FrontTri < 0)
					{
						++R.Free;   // (40 m down a straight passage: a long view, not a hole)
					}
				}
			});
			TMap<FString, FIntVector> PerCave;   // (points, rays out/back/free, ...)
			int32 Rays = 0, Back = 0, Out = 0, Mouth = 0, Free = 0;
			FPlaces Holes;
			for (int32 si = 0; si < Smp.Num(); ++si)
			{
				const FRes& R = Res[si];
				Rays += R.Rays; Back += R.Back; Out += R.Out; Mouth += R.Mouth; Free += R.Free;
				FString Cv = Smp[si].Cave; int32 Sp; if (Cv.FindChar(TEXT(' '), Sp) && Cv.StartsWith(TEXT("Deeps"))) Cv = TEXT("Deeps");
				FIntVector& E = PerCave.FindOrAdd(Cv); E.X += 1; E.Y += R.Out; E.Z += R.Back;
				for (const TPair<FVector, FString>& Sp2 : R.Spots) Holes.Add(Sp2.Key, Sp2.Value);
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK holes: %d points, %d rays: %d leave through the ground away from a mouth, %d see a face from behind, %d see 40 m down a passage, %d at a mouth (fine); holes=%d in %d places"),
				Smp.Num(), Rays, Out, Back, Free, Mouth, Out + Back, Holes.M.Num());
			for (const auto& KV : PerCave) UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK holes in %s: %d points, %d rays out through the ground, %d faces seen from behind"), *KV.Key, KV.Value.X, KV.Value.Y, KV.Value.Z);
			Holes.Log(TEXT("hole"), 16);
		}

		// ---- open edges of the drawn rock
		{
			TArray<FVector3f> Pts; TMap<FIntVector, int32> Weld;
			TArray<uint64> Edges; Edges.Reserve(G.Tris.Num() * 3);
			auto Id = [&](const FVector3f& P) { const FIntVector K(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)); if (const int32* F = Weld.Find(K)) return *F; Pts.Add(P); return Weld.Add(K, Pts.Num() - 1); };
			for (const FTri& T : G.Tris)
			{
				const int32 a = Id(T.A), b = Id(T.B), c = Id(T.C);
				for (const TPair<int32, int32>& E : { TPair<int32, int32>(a, b), TPair<int32, int32>(b, c), TPair<int32, int32>(c, a) })
					if (E.Key != E.Value) Edges.Add((uint64(FMath::Min(E.Key, E.Value)) << 32) | uint64(FMath::Max(E.Key, E.Value)));
			}
			Edges.Sort();
			int32 Open = 0, Buried = 0, Mouth = 0, Over = 0;
			float MouthHigh = -1.0e9f;
			FPlaces OpenP, MouthP;
			for (int32 i = 0; i < Edges.Num();)
			{
				int32 j = i + 1; while (j < Edges.Num() && Edges[j] == Edges[i]) ++j;
				const int32 N = j - i;
				if (N > 2) ++Over;
				if (N == 1)
				{
					const FVector M = FVector(Pts[int32(Edges[i] >> 32)] + Pts[int32(Edges[i] & 0xffffffff)]) * 0.5f;
					const float Up = M.Z - JeebTerrain::HeightAt(M.X, M.Y);
					if (Up < -50.f) ++Buried;
					else if (InMouthZone(M, 300.f)) { ++Mouth; if (Up > MouthHigh) MouthHigh = Up; if (Up > 0.f) MouthP.Add(M, FString::Printf(TEXT("open edge %.0f cm over the ground at %.0f %.0f %.0f"), Up, M.X, M.Y, M.Z)); }
					else { ++Open; OpenP.Add(M, FString::Printf(TEXT("open edge %.0f cm %s the ground at %.0f %.0f %.0f"), FMath::Abs(Up), Up > 0.f ? TEXT("over") : TEXT("under"), M.X, M.Y, M.Z)); }
				}
				i = j;
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK edges: %d edges, %d open: %d buried 50 cm or more under the ground (unseen), %d at a mouth (highest %.0f cm over the ground), %d elsewhere (cracks); %d shared by 3 or more faces"),
				Edges.Num(), Buried + Mouth + Open, Buried, Mouth, MouthHigh, Open, Over);
			OpenP.Log(TEXT("crack"), 10);
			MouthP.Log(TEXT("mouth-edge"), 8);
		}

		// ---- light leaks
		{
			struct FL { FVector P; float R; FString Who; bool bCarried = false; };
			TArray<FL> Ls;
			float Reach = 950.f;
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Deep.TorchReach"))) Reach = V->GetFloat();
			for (const JeebDeep::FLightSrc& S : JeebDeep::Lights()) Ls.Add({ S.At, Reach * S.Radius, S.bFlicker ? TEXT("Deeps torch") : TEXT("Deeps glow") });
			for (TActorIterator<ACaves> It(World); It; ++It)
			{
				TArray<UPointLightComponent*> Pl; It->GetComponents<UPointLightComponent>(Pl);
				for (const UPointLightComponent* L : Pl) if (L) Ls.Add({ L->GetComponentLocation(), L->AttenuationRadius, TEXT("cave light") });
			}
			// (2026-12-11) a carried torch (11.5 m) at every 8th Deeps passage point 1.7 m up, a Glimmer (22 m) at every 16th, 10 m or more in
			// from a mouth (where carried lights cast shadows): only for the shell's lines, not the leak lists above
			{
				int32 k = 0;
				for (const FSample& S : Smp)
					if (S.Cave == TEXT("Deeps") && S.FromMouth > 1000.f && (k++ % 8) == 0)
						Ls.Add({ S.P, (k % 16) == 1 ? JeebTune::V().GlimmerRadius : JeebTune::V().TorchRadius, (k % 16) == 1 ? TEXT("carried Glimmer") : TEXT("carried torch"), true });
			}
			struct FLR { int32 Leaks = 0, Other = 0, Corner = 0; float Nearest = 1.0e9f, Worst = 0.f, OtherNear = 1.0e9f, OtherWorst = 0.f; FVector At = FVector::ZeroVector; FVector3f N = FVector3f::ZeroVector; FVector OAt = FVector::ZeroVector; FVector3f ON = FVector3f::ZeroVector;
				int32 Caught = 0, Lit = 0, False = 0; float LeakW = 0.f, CaughtW = 0.f, LitW = 0.f, FalseW = 0.f; };
			TArray<FLR> LR; LR.SetNum(Ls.Num());
			ParallelFor(Ls.Num(), [&](int32 li)
			{
				const FL& L = Ls[li];
				const FVector3f Lp(L.P);
				TSet<int32> Seen;
				struct FLeak { FVector3f C, N; float D, W; }; TArray<FLeak> Lk;
				const FIntVector A = FGrid::Key(Lp - FVector3f(L.R)), B = FGrid::Key(Lp + FVector3f(L.R));
				for (int32 x = A.X; x <= B.X; ++x) for (int32 y = A.Y; y <= B.Y; ++y) for (int32 z = A.Z; z <= B.Z; ++z)
				{
					const TArray<int32>* Lst = G.Cells.Find(FIntVector(x, y, z));
					if (!Lst) continue;
					for (const int32 i : *Lst)
					{
						bool bDup = false; Seen.Add(i, &bDup); if (bDup) continue;
						const FTri& T = G.Tris[i];
						const FVector3f Cc = (T.A + T.B + T.C) / 3.f;
						const FVector3f To = Lp - Cc; const float D = To.Size();
						if (D > L.R || D < 40.f) continue;
						const float Face = FVector3f::DotProduct(T.Nv, To) / D;
						if (Face < 0.1f) continue;
						const bool bHidden = Blocked(G, Lp, Cc + T.Nv * 3.f, i);
						if (SG.Tris.Num())
						{
							const float Wt = FMath::Square(FMath::Clamp(1.f - FMath::Pow(D / L.R, 4.f), 0.f, 1.f)) * 40000.f / (D * D) * Face;
							const bool bShell = Blocked(SG, Lp, Cc + T.Nv * 3.f, -1);
							FLR& R = LR[li];
							if (bHidden) { R.LeakW += Wt; if (bShell) { ++R.Caught; R.CaughtW += Wt; } }
							else { ++R.Lit; R.LitW += Wt; if (bShell) { ++R.False; R.FalseW += Wt; } }
						}
						if (!bHidden) continue;
						FLR& R = LR[li];
						++R.Leaks;
						// (how bright: the engine's inverse square with its window at the reach, against the same light at 2 m)
						const float W = FMath::Square(FMath::Clamp(1.f - FMath::Pow(D / L.R, 4.f), 0.f, 1.f)) * 40000.f / (D * D) * Face;
						if (D < R.Nearest) R.Nearest = D;
						if (W > R.Worst) { R.Worst = W; R.At = FVector(Cc); R.N = T.Nv; }
						Lk.Add({ Cc, T.Nv, D, W });
					}
				}
				// (the Deeps: is the lit-through face round a corner of the light's own passage (its air joins the light's within the reach), or in
				// another passage whose air joins only further away: a flood of the field's air on a 50 cm grid inside the light's reach)
				if (Lk.Num() == 0 || !L.Who.StartsWith(TEXT("Deeps"))) return;
				constexpr float VS = 50.f;
				const int32 NR = FMath::CeilToInt(L.R / VS) + 1, NW = 2 * NR + 1;
				TArray<uint8> Vox; Vox.SetNumZeroed(NW * NW * NW);
				auto Ix = [&](const FIntVector& V) { return ((V.X + NR) * NW + (V.Y + NR)) * NW + (V.Z + NR); };
				TArray<FIntVector> Q; Q.Add(FIntVector(0)); Vox[Ix(FIntVector(0))] = 1;
				for (int32 h = 0; h < Q.Num(); ++h)
					for (int32 k = 0; k < 6; ++k)
					{
						FIntVector V = Q[h]; V[k >> 1] += (k & 1) ? 1 : -1;
						if (FMath::Abs(V.X) > NR || FMath::Abs(V.Y) > NR || FMath::Abs(V.Z) > NR || Vox[Ix(V)]) continue;
						if (FVector(V).Size() * VS > L.R + 100.f || JeebDeep::Field(L.P + FVector(V) * VS) >= 0.f) { Vox[Ix(V)] = 2; continue; }
						Vox[Ix(V)] = 1; Q.Add(V);
					}
				FLR& R = LR[li];
				for (const FLeak& F : Lk)
				{
					bool bJoined = false;
					for (const float Out : { 30.f, 60.f, 90.f })
					{
						const FVector Rel = (FVector(F.C + F.N * Out) - L.P) / VS;
						const FIntVector V(FMath::RoundToInt(Rel.X), FMath::RoundToInt(Rel.Y), FMath::RoundToInt(Rel.Z));
						if (FMath::Abs(V.X) <= NR && FMath::Abs(V.Y) <= NR && FMath::Abs(V.Z) <= NR && Vox[Ix(V)] == 1) { bJoined = true; break; }
					}
					if (bJoined) { ++R.Corner; continue; }
					++R.Other; R.OtherNear = FMath::Min(R.OtherNear, F.D); if (F.W > R.OtherWorst) { R.OtherWorst = F.W; R.OAt = FVector(F.C); R.ON = F.N; }
				}
			});
			int32 Leaky = 0, Tris = 0; int32 Hist[4] = { 0, 0, 0, 0 };
			TArray<int32> Order;
			// (the shell, per kind of light: of the lit-through faces' brightness, the share it blocks; of the truly lit faces', the share it darkens)
			if (SG.Tris.Num())
				for (const TCHAR* Kind : { TEXT("Deeps torch"), TEXT("Deeps glow"), TEXT("carried torch"), TEXT("carried Glimmer") })
				{
					int32 N = 0, Lk = 0, Ca = 0, Li = 0, Fa = 0; float LkW = 0.f, CaW = 0.f, LiW = 0.f, FaW = 0.f;
					for (int32 i = 0; i < Ls.Num(); ++i)
						if (Ls[i].Who == Kind) { ++N; Lk += LR[i].Leaks; Ca += LR[i].Caught; Li += LR[i].Lit; Fa += LR[i].False; LkW += LR[i].LeakW; CaW += LR[i].CaughtW; LiW += LR[i].LitW; FaW += LR[i].FalseW; }
					UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK shell %s: %d lights; lit through rock %d faces (brightness %.1f), the shell blocks %d (%.1f%% of the brightness); truly lit %d faces, the shell darkens %d (%.2f%% of the brightness)"),
						Kind, N, Lk, LkW, Ca, LkW > 0.f ? 100.f * CaW / LkW : 0.f, Li, Fa, LiW > 0.f ? 100.f * FaW / LiW : 0.f);
				}
			for (int32 i = 0; i < Ls.Num(); ++i)
				if (LR[i].Leaks > 0 && !Ls[i].bCarried)
				{
					++Leaky; Tris += LR[i].Leaks; Order.Add(i);
					Hist[LR[i].Nearest < 300.f ? 0 : LR[i].Nearest < 500.f ? 1 : LR[i].Nearest < 700.f ? 2 : 3]++;
				}
			Order.Sort([&](int32 a, int32 b) { return LR[a].Worst > LR[b].Worst; });
			float Sum = 0.f; for (const int32 i : Order) Sum += LR[i].Worst;
			{
				int32 OtherL = 0, OtherT = 0, CornerT = 0; float OtherSum = 0.f; int32 OH[4] = { 0, 0, 0, 0 };
				for (const FLR& R : LR) { CornerT += R.Corner; OtherT += R.Other; OtherSum += R.OtherWorst; if (R.Other > 0) { ++OtherL; OH[R.OtherNear < 300.f ? 0 : R.OtherNear < 500.f ? 1 : R.OtherNear < 700.f ? 2 : 3]++; } }
				UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK leaks (the Deeps' lights): %d lit-through faces round a corner of the light's own passage; %d lights shine through rock into another passage onto %d faces (nearest under 3 m: %d, 3-5 m: %d, 5-7 m: %d, further: %d), brightness sum %.2f"),
					CornerT, OtherL, OtherT, OH[0], OH[1], OH[2], OH[3], OtherSum);
				TArray<int32> Oo; for (int32 i = 0; i < LR.Num(); ++i) if (LR[i].Other > 0) Oo.Add(i);
				Oo.Sort([&](int32 a, int32 b) { return LR[a].OtherWorst > LR[b].OtherWorst; });
				for (int32 k = 0; k < FMath::Min(8, Oo.Num()); ++k)
				{
					const FLR& R = LR[Oo[k]];
					float T = 30.f; while (T < 600.f && JeebDeep::Field(R.OAt + FVector(R.ON) * T) < -20.f) T += 30.f;   // (across that passage to its near wall)
					const FVector EyeAt = R.OAt + FVector(R.ON) * FMath::Max(60.f, T - 60.f);
					UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK other-leak %d: %s at %.0f %.0f %.0f lights %d faces of another passage, brightest %.3f at %.0f %.0f %.0f; eye %s"),
						k, *Ls[Oo[k]].Who, Ls[Oo[k]].P.X, Ls[Oo[k]].P.Y, Ls[Oo[k]].P.Z, R.Other, R.OtherWorst, R.OAt.X, R.OAt.Y, R.OAt.Z, *Eye(EyeAt + FVector(0.f, 0.f, 40.f), R.OAt));
				}
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK leaks: %d lights, %d shine through rock onto %d faces (nearest lit-through face under 3 m: %d, 3-5 m: %d, 5-7 m: %d, further: %d); brightness sum %.2f (1 = the light itself at 2 m)"),
				Ls.FilterByPredicate([](const FL& L) { return !L.bCarried; }).Num(), Leaky, Tris, Hist[0], Hist[1], Hist[2], Hist[3], Sum);
			for (int32 k = 0; k < FMath::Min(12, Order.Num()); ++k)
			{
				const FL& L = Ls[Order[k]]; const FLR& R = LR[Order[k]];
				const FVector EyeAt = R.At + FVector(R.N) * 250.f;
				UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK leak %d: %s at %.0f %.0f %.0f (reach %.1f m) lights %d hidden faces, nearest %.1f m, brightest %.3f at %.0f %.0f %.0f; eye %s"),
					k, *L.Who, L.P.X, L.P.Y, L.P.Z, L.R / 100.f, R.Leaks, R.Nearest / 100.f, R.Worst, R.At.X, R.At.Y, R.At.Z, *Eye(EyeAt, R.At));
			}
		}
		// ---- every mouth from 15 m out (eyes for pictures)
		for (const JeebCaves::FCave& C : JeebCaves::All())
		{
			const FVector2D E2 = C.Mouth - C.D * 1500.f;
			const FVector E(E2.X, E2.Y, FMath::Max(JeebTerrain::HeightAt(E2.X, E2.Y), JeebWorld::SeaLevel) + 250.f);
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK mouth %s%s: eye %s"), *C.Name, C.bSea ? TEXT(" (sea)") : TEXT(""), *Eye(E, FVector(C.Mouth.X, C.Mouth.Y, C.Floor0 + 200.f)));
		}
		for (const JeebDeep::FMouth& M : JeebDeep::Mouths())
		{
			const FVector2D E2 = FVector2D(M.At.X, M.At.Y) - M.D * 1500.f;
			const FVector E(E2.X, E2.Y, FMath::Max(JeebTerrain::HeightAt(E2.X, E2.Y) + 250.f, M.At.Z + 200.f));
			UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK mouth Deeps %s (kind %d): eye %s"), *M.Name, M.Kind, *Eye(E, M.At + FVector(0.f, 0.f, 200.f)));
			// (the mouth's colour: what the world's ground material is given, the frame's points against the hillside's round it)
			struct FAcc { int32 N = 0; FVector4 C = FVector4(0, 0, 0, 0); FVector2D U1 = FVector2D::ZeroVector, U2 = FVector2D::ZeroVector; double Nz = 0.0, Steep = 0.0, FaceDot = 0.0; int32 Corners = 0, Against = 0, TanPar = 0; };
			FAcc Fr, Gd;
			const FBox Near = M.Box.ExpandBy(1200.f);
			for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
			{
				UProceduralMeshComponent* PM = *It;
				if (PM->GetWorld() != World || !PM->IsVisible() || !PM->Bounds.GetBox().Intersect(Near) || !PM->GetMaterial(0) || !PM->GetMaterial(0)->GetName().Contains(TEXT("Ground"))) continue;
				const bool bFrame = PM->GetOwner() && PM->GetOwner()->GetClass()->GetName().Contains(TEXT("DeepCaves"));
				const FTransform Xf = PM->GetComponentTransform();
				for (int32 s = 0; s < PM->GetNumSections(); ++s)
				{
					if (s > 0 && bFrame) break;   // (section 0 only: the world's ground material)
					const FProcMeshSection* Sec = PM->GetProcMeshSection(s);
					if (!Sec) continue;
					for (const FProcMeshVertex& Vx : Sec->ProcVertexBuffer)
					{
						const FVector P = Xf.TransformPosition(Vx.Position);
						if (!Near.IsInside(P)) continue;
						const bool bIn = M.Box.ExpandBy(100.f).IsInside(P);
						if (bFrame != bIn && bFrame) continue;   // (the frame: inside its box only)
						if (!bFrame && bIn) continue;            // (the hillside: round the box)
						FAcc& A = bFrame ? Fr : Gd;
						++A.N; A.C += FVector4(Vx.Color.R / 255.0, Vx.Color.G / 255.0, Vx.Color.B / 255.0, Vx.Color.A / 255.0); A.U1 += Vx.UV1; A.U2 += Vx.UV2;
						A.Nz += Vx.Normal.Z; A.Steep += FMath::Abs(Vx.Normal.Z) < 0.6f ? 1.0 : 0.0;
					}
						// (2026-12-11: the shading inputs too: each corner's normal against its face, the ground's winding, out of the rock;
						// and the tangent the mesh was given, against the normal)
						for (int32 t = 0; t + 2 < Sec->ProcIndexBuffer.Num(); t += 3)
						{
							const FProcMeshVertex* Vt[3] = { &Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[t]], &Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[t + 1]], &Sec->ProcVertexBuffer[Sec->ProcIndexBuffer[t + 2]] };
							const FVector P0 = Xf.TransformPosition(Vt[0]->Position);
							if (!Near.IsInside(P0) || (M.Box.ExpandBy(100.f).IsInside(P0) != bFrame)) continue;
							const FVector Gf = -FVector::CrossProduct(Vt[1]->Position - Vt[0]->Position, Vt[2]->Position - Vt[0]->Position).GetSafeNormal();
							FAcc& A = bFrame ? Fr : Gd;
							for (int32 c = 0; c < 3; ++c) { const double Dt = FVector::DotProduct(Vt[c]->Normal, Gf); ++A.Corners; A.FaceDot += Dt; A.Against += Dt < 0.0 ? 1 : 0; A.TanPar += FMath::Abs(FVector::DotProduct(Vt[c]->Tangent.TangentX, Vt[c]->Normal)) > 0.9 ? 1 : 0; }
						}
				}
			}
			for (int32 w = 0; w < 2; ++w)
			{
				const FAcc& A = w ? Gd : Fr;
				const double D = FMath::Max(1, A.N);
				UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK mouth-look %s %s: %d points, colour (bytes/255) %.2f %.2f %.2f %.2f, UV1 %.2f %.2f, UV2 %.2f, normal z %.2f, steep %.0f%%; corner normal against its face (out of the rock by the winding) mean %.2f, against %d of %d, tangent along the normal %d"),
					*M.Name, w ? TEXT("hillside") : TEXT("frame"), A.N, A.C.X / D, A.C.Y / D, A.C.Z / D, A.C.W / D, A.U1.X / D, A.U1.Y / D, A.U2.X / D, A.Nz / D, 100.0 * A.Steep / D, A.FaceDot / FMath::Max(1, A.Corners), A.Against, A.Corners, A.TanPar);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBCAVECHECK done in %.1f s"), FPlatformTime::Seconds() - T0);
	}
}

void JeebCaveCheck::Tick(UWorld* World)
{
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("CaveCheck"));
	static bool bDone = false;
	if (!bOn || bDone || !World || World->GetTimeSeconds() < 15.f) return;
	if (JeebDeep::Ready() && !JeebDeep::RockMade()) return;
	bDone = true;
	RunCheck(World);
}
#else
void JeebCaveCheck::Tick(UWorld*) {}
#endif
