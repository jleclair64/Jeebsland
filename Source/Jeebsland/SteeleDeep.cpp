#include "SteeleDeep.h"
#include "SteeleDeepInternal.h"
#include "SteeleCreek.h"
#include "OpenWorld.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformTime.h"
#include "Algo/Reverse.h"

// Docs/DelvePlan.md. Nothing here reads anything but the finished height and fixed numbers: the same Delve on every machine.

namespace JeebDelve
{
namespace Detail
{
	bool GPrepared = false, GOk = false;
	TArray<FMouth> GMouths;
	TArray<FRoom> GRooms;
	TArray<FTunnel> GTun;
	TArray<FNode> GNodes;
	TArray<FSpot> GSpots;
	TArray<FSeg> GSegs;
	TArray<FSolid> GSolids;
	TArray<FHelix> GHelix;
	TMap<FIntVector, TArray<int32>> GGrid;
	FBox GAll(ForceInit);
	float GLevels[NL] = { -1000.f, -2400.f, -3800.f, -5200.f };
	TArray<FTorch> GTorches;
	TArray<FLightSrc> GLights;
	TArray<FProp> GProps;
	TArray<FSeam> GSeams;
	TArray<FMiner> GMinerList;
	TArray<FChest> GChests;
	bool GRockMade = false;
	uint32 GHash = 0;
	TArray<FVector2D> GCutZone;   // (each mouth's yard and mound: no trees, grass or fill; XY centre, radius in Z of the FVector)

	// ------------------------------------------------------------------------------------------------ the mound models
	// Measured on the community models as cleaned by Tools/worldprop_clean.py (origin the middle of the foot, the portal facing +X), at scale 1, cm.
	// PortalX: the portal's face, PortalY: the opening's middle across, PortalW/H: the opening, BackA: where the mound's back meets the ground
	// (from the portal's face), Hood: the hidden frame's middle and radii (inside the rock of the mound, a little smaller than it), Height:
	// the mound's own height over its foot (its rock face over the passage is checked against an ellipsoid this tall).
	struct FModelDef { const TCHAR* Name; const TCHAR* Mesh; float PortalX, PortalY, PortalW, PortalH, BackA; FVector HoodC, HoodR; float FrontX = 0.f; };
	const FModelDef MineHeadDef = { TEXT("MineHead"), TEXT("/Game/WorldProps/SM_MineHead.SM_MineHead"), 314.f, 100.f, 540.f, 430.f, 1376.f, FVector(-250.f, 100.f, -150.f), FVector(670.f, 840.f, 860.f) };
	const FModelDef AditDef = { TEXT("RockAdit"), TEXT("/Game/WorldProps/SM_RockAdit.SM_RockAdit"), -165.f, 42.f, 360.f, 400.f, 750.f, FVector(-60.f, 0.f, -150.f), FVector(640.f, 700.f, 1350.f), 520.f };   // (measured 2026-12-11 at 15 m tall, 838 cm a unit: the arch's face 520 cm in front of the origin, its own tunnel back to -176, 3.8 m wide, 4.3 m high; the passage starts at the tunnel's back wall, cut open)

	FIntVector CellOf(const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / GridC), FMath::FloorToInt(P.Y / GridC), FMath::FloorToInt(P.Z / GridC)); }

	// ------------------------------------------------------------------------------------------------ the field
	float SegD(const FSeg& S, const FVector& P, float& Dz)
	{
		const FVector2D A = XY(S.A), AB = XY(S.B) - A;
		const float L2 = AB.SizeSquared();
		const float Tu = L2 > 1.f ? float(FVector2D::DotProduct(XY(P) - A, AB)) / L2 : 0.f;
		const float T = FMath::Clamp(Tu, 0.f, 1.f);
		const FVector Q = S.A + (S.B - S.A) * T;
		const float Dl = FVector2D::Distance(XY(P), XY(Q));
		Dz = P.Z - FMath::Max(Q.Z, S.A.Z + (S.B.Z - S.A.Z) * FMath::Clamp(Tu, -1.f, 2.f));   // (as The Deeps': past either end the floor keeps the slope, only ever raised)
		float E;
		if (S.Prof == 0)
		{
			// a worked gallery: straight sides, a flat-topped roof with rounded corners
			const float R = 0.42f * S.W;
			const float Qx = Dl - (S.W - R), Qz = Dz - (S.Ht - R);
			E = (Qx > 0.f && Qz > 0.f) ? FMath::Sqrt(Qx * Qx + Qz * Qz) - R : FMath::Max(Dl - S.W, Dz - S.Ht);
		}
		else
		{
			const float Hm = 0.45f * S.Ht;
			if (Dz <= Hm) E = Dl - S.W;
			else { const float U = Dl / S.W, V = (Dz - Hm) / (S.Ht - Hm); E = (FMath::Sqrt(U * U + V * V) - 1.f) * FMath::Min(S.W, S.Ht - Hm); }
		}
		return FMath::Max(E, -Dz);
	}
	float RoomD(const FRoom& R, const FVector& P, float& Dz)
	{
		const FVector Q = P - R.C;
		const float Cy = FMath::Cos(R.Yaw), Sy = FMath::Sin(R.Yaw);
		const float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy;
		const float N = FMath::Sqrt(FMath::Square(X / R.Rx) + FMath::Square(Y / R.Ry));
		float Fz = 0.f;
		if (R.Basin > 0.f)
		{
			// (the Underground River: a winding channel down the room's length, not a round basin)
			const float Wig = 0.22f * R.Ry * FMath::Sin(X / R.Rx * 2.3f + 0.7f);
			Fz = -R.Basin * (1.f - Sm(0.38f, 0.72f, FMath::Abs(Y - Wig) / R.Ry)) * (1.f - Sm(0.8f, 0.97f, FMath::Abs(X) / R.Rx));
		}
		Dz = Q.Z - Fz;
		const float M = FMath::Min(R.Rx, R.Ry), Hm = (R.bWorked ? 0.55f : 0.3f) * R.Ht;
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
			const float Rcol = Zr < 0.f ? S.R.X : Rz;
			return FMath::Max3(float(FVector2D(Q.X, Q.Y).Size()) - Rcol, -Zr - 100.f, Zr - float(S.R.Z)) * 0.8f;
		}
		default: return FVector2D(Q.X, Q.Y).Size() - S.R.X;
		}
	}
	// the water-worn burrows and the natural rooms: The Deeps' wall noise, at other offsets
	float WallNoise(const FVector& P)
	{
		const FVector Q(P.X * 0.799f - P.Y * 0.602f, P.X * 0.602f + P.Y * 0.799f, P.Z * 1.13f);
		return 40.f * FMath::PerlinNoise3D(P / 430.f + FVector(-4.1f, 2.2f, 6.3f)) + 24.f * FMath::PerlinNoise3D(Q / 160.f + FVector(7.3f, -1.5f, 2.9f))
			+ 9.f * FMath::PerlinNoise3D(P / 61.f + FVector(1.4f, 8.2f, -5.6f)) + 28.f * FMath::PerlinNoise3D(FVector(P.X / 1200.f, P.Y / 1200.f, P.Z / 320.f) + FVector(5.1f, -3.4f, 0.4f));
	}
	// the worked galleries: hewn, not worn: low and broad, with tilted layers the picks followed (two sizes, one turned)
	float HewnNoise(const FVector& P)
	{
		const FVector Q(P.X * 0.866f + P.Y * 0.5f, -P.X * 0.5f + P.Y * 0.866f, P.Z);
		return 13.f * FMath::PerlinNoise3D(P / 260.f + FVector(2.6f, 3.3f, -1.2f)) + 7.f * FMath::PerlinNoise3D(Q / 95.f + FVector(-6.6f, 0.9f, 4.4f))
			+ 6.f * FMath::Sin((P.Z + 0.35f * Q.X) / 42.f + 2.f * FMath::PerlinNoise3D(P / 700.f));
	}

	float AirD(const FVector& P, float& Dz, float& Rough, bool& bHewn)
	{
		float Best = 1000.f; Dz = 1000.f; Rough = 1.f; bHewn = false;
		if (const TArray<int32>* L = GGrid.Find(CellOf(P)))
			for (const int32 i : *L) { float Dzi; const float D = SegD(GSegs[i], P, Dzi); if (D < Best) { Best = D; Dz = Dzi; Rough = 1.f; bHewn = GSegs[i].Prof == 0; } }
		for (const FRoom& R : GRooms)
		{
			if (!R.Box.IsInside(P)) continue;
			float Dzi; const float D = RoomD(R, P, Dzi);
			if (D < Best) { Best = D; Dz = Dzi; Rough = R.bWorked ? 0.9f : 1.5f; bHewn = R.bWorked; }
		}
		for (const FSolid& S : GSolids) if (S.Box.IsInside(P)) Best = FMath::Max(Best, -SolidD(S, P));
		return Best;
	}
	float CaveField(const FVector& P)
	{
		if (!GAll.IsInside(P)) return 1000.f;
		float Dz, Rough; bool bHewn;
		const float D = AirD(P, Dz, Rough, bHewn);
		if (D > 320.f || D < -320.f) return D;
		const float W = Sm(25.f, 150.f, Dz);
		return D + W * Rough * (bHewn ? HewnNoise(P) : WallNoise(P)) + (1.f - W) * 5.f * FMath::PerlinNoise3D(P / 420.f + FVector(1.7f, 4.4f, -2.2f));
	}
	// > 0 inside a mound's hidden frame (an upright ellipsoid cut off at the portal's face), -1e9 outside every frame's box
	float HoodIn(const FVector& P)
	{
		float Best = -1.0e9f;
		for (const FMouth& M : GMouths)
		{
			if (!M.Box.IsInside(P)) continue;
			const FVector2D Q = XY(P) - XY(M.HoodC);
			const float A = FVector2D::DotProduct(Q, M.D), L = FVector2D::DotProduct(Q, M.Lat()), Z = P.Z - M.HoodC.Z;
			const float N = FMath::Sqrt(FMath::Square(A / M.HoodR.X) + FMath::Square(L / M.HoodR.Y) + FMath::Square(Z / M.HoodR.Z));
			const float Ell = (1.f - N) * M.HoodR.GetMin();
			const float Face = FVector2D::DotProduct(XY(P) - XY(M.At), M.D) + 10.f;   // (> 0 behind the portal's face)
			float Cut = Face;
			if (M.Front > 0.f)
			{
				// (the model's own tunnel in front of the portal stays open: the frame is cut by a box round it, the rest of the mound is frame)
				const float Lt = FMath::Abs(FVector2D::DotProduct(XY(P) - XY(M.At), M.Lat())), Up = P.Z - M.At.Z;
				const float InBox = FMath::Min3(Face + M.Front + 60.f, 0.5f * M.TunW + 40.f - Lt, M.TunH + 40.f - Up);
				Cut = -InBox;
			}
			Best = FMath::Max(Best, FMath::Min(Ell, Cut));
		}
		return Best;
	}
	constexpr float SealRock = 160.f, SealSide = 220.f;
	FSealCol SealColumn(float X, float Y, float GroundZ)
	{
		FSealCol S;
		float Fade = 1.f;
		for (const FMouth& M : GMouths)
		{
			const FVector2D Q(X, Y), Lo = XY(M.Box.Min), Hi = XY(M.Box.Max);
			const float Dx = FMath::Max3(float(Lo.X - Q.X), 0.f, float(Q.X - Hi.X)), Dy = FMath::Max3(float(Lo.Y - Q.Y), 0.f, float(Q.Y - Hi.Y));
			Fade = FMath::Min(Fade, Sm(0.f, 800.f, FMath::Sqrt(Dx * Dx + Dy * Dy)));
		}
		S.Fade = Fade;
		S.Soil = FMath::Lerp(35.f, Soil, Fade);
		if (Fade <= 0.f) return S;
		float G = GroundZ;
		for (int32 k = 0; k < 8; ++k) { const FVector2D O = Dir(k * PI / 4.f) * SealSide; G = FMath::Min(G, H(X + O.X, Y + O.Y)); }
		S.G = G;
		return S;
	}
	inline float Sealed(const FVector& P, const FSealCol& S, float Cf)
	{
		if (Cf > 240.f || S.Fade <= 0.f) return Cf;
		const float Room = S.G - Soil - SealRock - P.Z;
		return FMath::Max(Cf, -Room * S.Fade);
	}
	float Full(const FVector& P, float GroundZ, const FSealCol& S)
	{
		return FMath::Min(Sealed(P, S, CaveField(P)), FMath::Max(GroundZ - S.Soil - P.Z, HoodIn(P)));
	}
	float MouthNear(const FVector& P)
	{
		float Near = 1.0e9f;
		for (const FMouth& M : GMouths) Near = FMath::Min(Near, float(FVector::Dist(P, M.At + FVector(0.f, 0.f, 200.f))));
		return Near;
	}

	// ------------------------------------------------------------------------------------------------ placing it
	bool Wet(const FVector2D& P, float Margin) { return JeebWorld::NearRiver(P.X, P.Y, Margin) || JeebWorld::WaterEdge(P.X, P.Y) < Margin; }
	float CoverAt(const FVector2D& P, const FVector2D& Lat, float Z, float Ht, float W)
	{
		float Least = 1.0e9f;
		for (const float X : { -1.f, 0.f, 1.f }) Least = FMath::Min(Least, H(P + Lat * (X * (W + 60.f))) - (Z + Ht));
		return Least;
	}
	bool NodeOk(const FVector2D& P, float Z, float Ht, float R)
	{
		if (Wet(P, R + 700.f)) return false;
		if (H(P) - (Z + Ht) < NeedCover) return false;
		for (int32 k = 0; k < 8; ++k) if (H(P + Dir(k * PI / 4.f) * R) - (Z + Ht) < NeedCover) return false;
		return true;
	}
	float PathCover(const TArray<FVector>& P, float Ht, float W, int32 SkipFirst)
	{
		float Least = 1.0e9f;
		for (int32 i = SkipFirst; i < P.Num(); ++i)
		{
			const FVector2D T = XY(P[FMath::Min(i + 1, P.Num() - 1)] - P[FMath::Max(i - 1, 0)]).GetSafeNormal();
			Least = FMath::Min(Least, CoverAt(XY(P[i]), FVector2D(-T.Y, T.X), P[i].Z, Ht, W));
			if (Wet(XY(P[i]), W + 700.f)) Least = FMath::Min(Least, -1.f);   // (never under the creek: its water would take the passage for river)
		}
		return Least;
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
	void HelixPoints(const FHelix& Hx, TArray<FVector>& Out)
	{
		const int32 N = FMath::Max(8, FMath::CeilToInt(Hx.Sweep * Rh / 250.f));
		for (int32 i = 0; i <= N; ++i)
		{
			const float T = float(i) / N;
			Out.Add(V3(Hx.C + Dir(Hx.A0 + Hx.Sweep * T) * Rh, FMath::Lerp(Hx.Z0, Hx.Z1, T)));
		}
	}
	bool HelixOk(const FHelix& Hx)
	{
		TArray<FVector> P; HelixPoints(Hx, P);
		return PathCover(P, 480.f, 240.f, 0) >= NeedCover && H(Hx.C) - (FMath::Max(Hx.Z0, Hx.Z1) + 480.f) >= NeedCover;
	}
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
	int32 AddTunnel(TArray<FVector>&& Pts, int32 A, int32 B, uint8 Kind, float W, float Ht)
	{
		FTunnel T; T.P = MoveTemp(Pts); T.A = A; T.B = B; T.Kind = Kind; T.W = W; T.Ht = Ht;
		const int32 I = GTun.Add(T);
		if (A >= 0) { GNodes[A].Tun.Add(I); if (B >= 0) GNodes[A].Links.Add(B); }
		if (B >= 0) { GNodes[B].Tun.Add(I); if (A >= 0) GNodes[B].Links.Add(A); }
		return I;
	}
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

	// ---- the mouths: a mound model on level enough ground outside the palisade, its portal facing out, the passage going in and down
	struct FMouthTry { FMouth M; float Score = -1.0e9f; float Slope = 0.f; TArray<FVector> Way; };
	// the way in from a portal: level for 2 m, then down at the least grade (18 to 45%) that keeps the passage's roof inside the mound and
	// then 1.6 m under the ground, until it is 4 m under; then on down at 18% to the given floor, at most MaxRun cm in all. False if none does.
	bool DeclineFrom(const FMouth& M, const FModelDef& Def, float ToZ, float MaxRun, float& OutSlope, TArray<FVector>& Out)
	{
		const FVector2D In = M.D, L = M.Lat();
		constexpr float Ht = 450.f, W = 220.f;
		// the mound's rock face over the passage: the frame's ellipsoid grown by a seventh (the model stands that much outside it)
		auto MoundTop = [&](float A, float X) -> float
		{
			const FVector2D Q = XY(M.At) + In * A + L * X - XY(M.HoodC);
			const float a = FVector2D::DotProduct(Q, M.D) / (M.HoodR.X * 1.15f), l = FVector2D::DotProduct(Q, M.Lat()) / (M.HoodR.Y * 1.15f);
			const float R2 = 1.f - a * a - l * l;
			return R2 <= 0.f ? -1.0e9f : M.HoodC.Z + M.HoodR.Z * 1.15f * FMath::Sqrt(R2);
		};
		for (float S1 = 0.18f; S1 <= 0.451f; S1 += 0.03f)
		{
			TArray<FVector> P;
			float Z = M.At.Z, A = -60.f;
			bool bOk = true, bUnder = false;
			P.Add(V3(XY(M.At) + In * A, Z));
			for (A = 0.f; A <= MaxRun; A += 100.f)
			{
				const float Rate = !bUnder ? (A <= 200.f ? 0.f : S1) : 0.18f;
				Z -= Rate * 100.f;
				if (Z <= ToZ) { Z = ToZ; }
				P.Add(V3(XY(M.At) + In * A, Z));
				// the roof, its middle and both upper corners, against the mound and the ground
				for (const float X : { -W, 0.f, W })
				{
					const float Top = Z + (X == 0.f ? Ht : Ht - 0.42f * W) + 30.f;
					const float G = H(XY(M.At) + In * A + L * X);
					const float Mt = MoundTop(A, X);
					if (A < 150.f) continue;   // (the portal's frame stands over its first metre and a half)
					if (Top > G - 160.f && Top > Mt - 60.f) { bOk = false; break; }
				}
				if (!bOk) break;
				if (Wet(XY(M.At) + In * A, W + 700.f)) { bOk = false; break; }
				if (!bUnder && A > 200.f && CoverAt(XY(M.At) + In * A, L, Z, Ht, W) >= 400.f) bUnder = true;
				if (Z <= ToZ && bUnder) break;
			}
			if (!bOk || !bUnder) continue;
			OutSlope = S1; Out = MoveTemp(P);
			return true;
		}
		return false;
	}
	void FinishMouth(FMouth& M, const FModelDef& Def)
	{
		M.Model = Def.Name;
		const FVector2D Out = -M.D;   // the portal faces out; the model's +X is its portal's way out
		M.Yaw = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X));
		// the model's origin: the portal's face lies PortalX in front of it, its opening PortalY to the side
		const FVector2D Side(-Out.Y, Out.X);
		const FVector2D O = XY(M.At) - Out * (Def.PortalX * M.Scale) - Side * (Def.PortalY * M.Scale);
		M.ModelAt = V3(O, M.At.Z - 3.f);
		M.HoodC = V3(O + Out * (Def.HoodC.X * M.Scale) + Side * (Def.HoodC.Y * M.Scale), M.ModelAt.Z + Def.HoodC.Z * M.Scale);
		M.HoodR = Def.HoodR * M.Scale;
		if (Def.FrontX > 0.f) { M.Front = (Def.FrontX - Def.PortalX) * M.Scale; M.TunW = Def.PortalW * M.Scale; M.TunH = Def.PortalH * M.Scale; }
		M.Box = FBox(ForceInit);
		M.Box += M.HoodC - M.HoodR.GetMax() * FVector(1.f, 1.f, 1.f);
		M.Box += M.HoodC + M.HoodR.GetMax() * FVector(1.f, 1.f, 1.f);
		M.Box += M.At + FVector(-600.f, -600.f, -400.f); M.Box += M.At + FVector(600.f, 600.f, 700.f);
		M.Box = M.Box.ExpandBy(260.f);
		M.Outside = V3(XY(M.At) - M.D * 900.f, 0.f);
		M.Outside.Z = H(XY(M.Outside));
	}
	bool FindMouth(const FModelDef& Def, float Scale, const FVector2D& Target, const FVector2D& Face, float MinFrom, TFunctionRef<float(const FVector2D&)> Extra, FMouthTry& Best)
	{
		using namespace JeebSteele;
		const float Rm = 0.95f * FMath::Max(Def.HoodR.X, Def.HoodR.Y) * Scale / 0.85f;   // (the mound's footprint radius, about)
		// (the roads' and streets' points near the search, once: the world's roads are long)
		TArray<FVector2D> Roads; TArray<FVector2D> StreetP; TArray<float> StreetW;
		for (const TArray<FVector2D>& Ln : JeebOpen::RoadLines()) for (int32 i = 0; i < Ln.Num(); i += 2) if (FVector2D::DistSquared(Ln[i], Target) < FMath::Square(14000.f)) Roads.Add(Ln[i]);
		for (const FStreet& S : Streets()) for (int32 i = 0; i < S.Pts.Num(); i += 3) if (FVector2D::DistSquared(S.Pts[i], Target) < FMath::Square(14000.f)) { StreetP.Add(S.Pts[i]); StreetW.Add(S.Width); }
		int32 Tried = 0;
		for (float Dx = -9000.f; Dx <= 9000.f; Dx += 400.f)
			for (float Dy = -9000.f; Dy <= 9000.f; Dy += 400.f)
			{
				const FVector2D C = Target + FVector2D(Dx, Dy);   // (the mound's middle)
				if (FVector2D::Distance(C, Target) > 9000.f) continue;
				const float E = (C.Y - PosY) / 100.f, N = (C.X - PosX) / 100.f;
				const float K = FMath::Sqrt(FMath::Square((E - RingE) / RingRE) + FMath::Square((N - RingN) / RingRN));
				if ((K - 1.f) * FMath::Min(RingRE, RingRN) * 100.f < Rm + 600.f) continue;   // (outside the palisade, with room)
				if (Wet(C, Rm + 1500.f)) continue;
				bool bFar = true;
				for (const FPlot& Pl : Plots()) bFar &= FVector2D::Distance(C, Pl.Centre) > Pl.Reach + Rm + 500.f;
				for (int32 i = 0; i < StreetP.Num() && bFar; ++i) bFar &= FVector2D::Distance(C, StreetP[i]) > Rm + 0.5f * StreetW[i] + 300.f;
				for (const FRockDef& Rk : RockDefs) bFar &= FVector2D::Distance(C, ToWorld(Rk.E, Rk.N)) > Rm + 400.f;
				for (int32 i = 0; i < Roads.Num() && bFar; ++i) bFar &= FVector2D::Distance(C, Roads[i]) > Rm + 700.f;
				for (const FMouth& O : GMouths) bFar &= FVector2D::Distance(C, XY(O.At)) > MinFrom;
				if (!bFar) continue;
				const float Gc = H(C);
				for (int32 k = 0; k < 16; ++k)
				{
					const FVector2D Out = Dir(k * PI / 8.f), Side(-Out.Y, Out.X);   // (the portal faces Out)
					// the portal's floor: on the ground in front of it, which must be level across the yard (the model's foot is flat)
					const FVector2D Pm = C + Out * (Def.PortalX * Scale) + Side * (Def.PortalY * Scale);
					const float F = H(Pm);
					bool bLevel = true;
					for (const float A : { 0.f, 300.f, 600.f, 900.f })
						for (const float X : { -600.f, 0.f, 600.f })
						{
							const float Hs = H(Pm + Out * A + Side * X);
							bLevel &= Hs > F - 70.f && Hs < F + 60.f;
						}
					// the foot round the mound's sides: not falling away (it would float), may rise (it then stands in the hill)
					for (int32 j = 0; j < 12 && bLevel; ++j) bLevel &= H(C + Dir(j * PI / 6.f) * Rm * 0.8f) > F - 90.f;
					if (!bLevel) continue;
					++Tried;
					FMouth M; M.At = V3(Pm, F + 3.f); M.D = -Out; M.Scale = Scale;
					FinishMouth(M, Def);
					float Slope = 0.f; TArray<FVector> Way;
					if (!DeclineFrom(M, Def, GLevels[0], 9000.f, Slope, Way)) continue;
					const float Sc = -FVector2D::Distance(C, Target) - 3000.f * (Slope - 0.18f) + 400.f * FVector2D::DotProduct(Out, Face) - 0.5f * FMath::Abs(Gc - F) + Extra(C);
					if (Sc > Best.Score) { Best.Score = Sc; Best.M = M; Best.Slope = Slope; Best.Way = MoveTemp(Way); }
				}
			}
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE mouth search %s: %d level spots tried, best %.0f"), Def.Name, Tried, Best.Score);
		return Best.Score > -1.0e8f;
	}

	bool Build()
	{
		using namespace JeebSteele;
		GMouths.Reset(); GRooms.Reset(); GTun.Reset(); GNodes.Reset(); GHelix.Reset();
		const FVector2D Town = ToWorld(0.f, 0.f);
		const FVector2D Mid = ToWorld(18.f, 30.f);   // (the plan: the middle about 40 m north-east of the town's, under the quarry's slope)
		// ---- the mouths
		TArray<TArray<FVector>> Ways;
		{
			// the Mine Head: just outside the mine track's gate, its portal facing the track
			FVector2D T = ToWorld(55.f, 50.f), Face = FVector2D(-1.f, 0.f);
			const TArray<FGateSpot>& Gs = Gates();
			if (Gs.Num() >= 4) { T = Gs[3].Centre + Gs[3].Out * 2600.f; Face = -Gs[3].Out; }
			FMouthTry Bt;
			if (FindMouth(MineHeadDef, 1.0f, T, Face, 0.f, [](const FVector2D&) { return 0.f; }, Bt))
			{
				Bt.M.Name = TEXT("Mine Head"); GMouths.Add(Bt.M); Ways.Add(Bt.Way);
				UE_LOG(LogTemp, Log, TEXT("JEEBDELVE mouth %s: portal %.0f %.0f floor %.1f m, facing %.0f, way in %.0f%% down, %.0f m from the gate's spot"), *Bt.M.Name, Bt.M.At.X, Bt.M.At.Y, Bt.M.At.Z / 100.f, Bt.M.Yaw, Bt.Slope * 100.f, FVector2D::Distance(XY(Bt.M.At), T) / 100.f);
			}
			else UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE no spot for the Mine Head near the mine track's gate %.0f %.0f"), T.X, T.Y);
		}
		{
			// the Old Adit: on the far side, about 110 m from the middle, facing the town
			const FVector2D Away = GMouths.Num() ? (Mid - XY(GMouths[0].At)).GetSafeNormal() : FVector2D(1.f, 0.f);
			const FVector2D T = Mid + Away * 11000.f;
			FMouthTry Bt;
			if (FindMouth(AditDef, 1.0f, T, (Town - T).GetSafeNormal(), 12000.f, [](const FVector2D&) { return 0.f; }, Bt))
			{
				Bt.M.Name = TEXT("Old Adit"); GMouths.Add(Bt.M); Ways.Add(Bt.Way);
				UE_LOG(LogTemp, Log, TEXT("JEEBDELVE mouth %s: portal %.0f %.0f floor %.1f m, facing %.0f, way in %.0f%% down"), *Bt.M.Name, Bt.M.At.X, Bt.M.At.Y, Bt.M.At.Z / 100.f, Bt.M.Yaw, Bt.Slope * 100.f);
			}
			else UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE no spot for the Old Adit near %.0f %.0f"), T.X, T.Y);
		}
		if (GMouths.Num() == 0) return false;

		// ---- the levels' grid points
		const float RMax[NL] = { 11000.f, 12000.f, 11000.f, 8500.f };
		TArray<TMap<FIntPoint, int32>> GridOf; GridOf.SetNum(NL);
		for (int32 k = 0; k < NL; ++k)
		{
			const float Th = 0.47f * k + 0.35f;
			const FVector2D Ax = Dir(Th), Ay = Dir(Th + 0.5f * PI);
			const int32 N = FMath::CeilToInt(RMax[k] / Spacing);
			for (int32 i = -N; i <= N; ++i)
				for (int32 j = -N; j <= N; ++j)
				{
					const uint32 Hs = uint32(k * 7919 + (i + 50) * 104729 + (j + 50) * 1299709);
					const float Jit = k <= 1 ? 600.f : 1100.f;   // (the worked levels lie straighter)
					const FVector2D P = Mid + Ax * (i * Spacing + (Hash01(Hs, 1) - 0.5f) * Jit) + Ay * (j * Spacing + (Hash01(Hs, 2) - 0.5f) * Jit);
					if (FVector2D::Distance(P, Mid) > RMax[k]) continue;
					const float Z = GLevels[k] + (Hash01(Hs, 3) - 0.5f) * (k <= 1 ? 120.f : 260.f);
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
		TArray<TPair<int32, int32>> Must;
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
		// ---- the spirals between the levels: two between each pair, round a rock pillar beside a point of the upper level
		for (int32 k = 0; k + 1 < NL; ++k)
		{
			int32 Made = 0;
			TArray<int32> Cands;
			for (const TPair<FIntPoint, int32>& G : GridOf[k]) Cands.Add(G.Value);
			Cands.Sort([&](int32 A, int32 B) { return Hash01(A * 31 + k, 17) < Hash01(B * 31 + k, 17); });
			const int32 Want = k + 2 < NL ? 2 : 1;
			for (const int32 n : Cands)
			{
				if (Made >= Want || Gone[n] || GNodes[n].bHelix) continue;
				bool bFar = true;
				for (const FHelix& O : GHelix) bFar &= FVector2D::Distance(O.C, XY(GNodes[n].P)) > 4500.f;
				for (const FMouth& M : GMouths) bFar &= FVector2D::Distance(XY(M.At), XY(GNodes[n].P)) > 3000.f;
				if (!bFar) continue;
				for (int32 q = 0; q < 4; ++q)
				{
					const float Aout = 0.47f * k + 0.35f + q * 0.5f * PI;
					const FVector2D C = XY(GNodes[n].P) + Dir(Aout) * Rh;
					int32 Dn = -1; float Bd = 1.0e18f;
					for (const TPair<FIntPoint, int32>& G : GridOf[k + 1])
					{
						const float D = FVector2D::Distance(XY(GNodes[G.Value].P), C);
						if (D > 2400.f && D < Bd && !Gone[G.Value]) { Bd = D; Dn = G.Value; }
					}
					if (Dn < 0) continue;
					const FVector2D Tu = XY(GNodes[Dn].P) - C;
					const FHelix Hx0 = MakeHelix(C, GNodes[n].P.Z, Aout + PI, GLevels[k + 1], FMath::Atan2(Tu.Y, Tu.X));
					if (!HelixOk(Hx0)) continue;
					Exclude(C, k, n, 2200.f); Exclude(C, k + 1, -1, 2200.f);
					if (Gone[Dn]) continue;
					FHelix Hx = Hx0;
					FNode Port; Port.P = V3(C + Dir(Hx.A0 + Hx.Sweep) * Rh, GLevels[k + 1]); Port.Level = k + 1; Port.bHelix = true;
					const int32 Pi = GNodes.Add(Port); Gone.Add(false);
					GNodes[n].bHelix = true;
					Hx.Lo = n; Hx.Hi = Pi;
					GHelix.Add(Hx);
					TArray<FVector> Pts; HelixPoints(Hx, Pts);
					Must.Add({ n, Pi }); MustPath.Add(Pts); MustKind.Add(2);
					TArray<FVector> Out; Out.Add(Port.P); Out.Add(V3(XY(Port.P) + (XY(GNodes[Dn].P) - XY(Port.P)).GetSafeNormal() * 300.f, Port.P.Z));
					Bowed(Out.Last(), GNodes[Dn].P, 0.f, Out); Out.RemoveAt(2);
					Must.Add({ Pi, Dn }); MustPath.Add(Out); MustKind.Add(k + 1 <= 1 ? 0 : 1);
					++Made;
					UE_LOG(LogTemp, Log, TEXT("JEEBDELVE spiral %d-%d at %.0f %.0f: %.1f to %.1f m, %.2f turns"), k, k + 1, C.X, C.Y, Hx.Z0 / 100.f, Hx.Z1 / 100.f, Hx.Sweep / (2.f * PI));
					break;
				}
			}
			if (Made < Want) UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE only %d spirals from level %d down (of %d points there)"), Made, k, Cands.Num());
		}
		// ---- the mouths' passages: the way in found with the mouth, on to the nearest point of level 0
		for (int32 m = 0; m < GMouths.Num(); ++m)
		{
			FMouth& M = GMouths[m];
			FNode Mn; Mn.P = M.At; Mn.Level = -1; Mn.Mouth = m;
			M.Node = GNodes.Add(Mn); Gone.Add(false);
			TArray<FVector> Pts = Ways[m];
			const FVector End = Pts.Last();
			int32 To = -1; TArray<FVector> Rest; float BestCover = -1.0e9f;
			TArray<int32> Cand;
			for (int32 n = 0; n < GNodes.Num(); ++n)
			{
				if (GNodes[n].Level != 0 || GNodes[n].bHelix || GNodes[n].Mouth >= 0 || Gone[n]) continue;
				const float D = FVector2D::Distance(XY(GNodes[n].P), XY(End));
				if (D >= 600.f && D < 9000.f && FMath::Abs(GNodes[n].P.Z - End.Z) <= 0.2f * D + 100.f) Cand.Add(n);
			}
			Cand.Sort([&](int32 A, int32 B) { return FVector2D::Distance(XY(GNodes[A].P), XY(End)) < FVector2D::Distance(XY(GNodes[B].P), XY(End)); });
			for (const int32 n : Cand)
			{
				for (const float Bow : { 0.f, 0.12f, -0.12f, 0.3f, -0.3f })
				{
					TArray<FVector> Try; Bowed(End, GNodes[n].P, Bow, Try);
					const float Cv = PathCover(Try, 480.f, 240.f, 2);
					if (Cv > BestCover) { BestCover = Cv; To = n; Rest = MoveTemp(Try); }
					if (BestCover >= NeedCover) break;
				}
				if (BestCover >= NeedCover) break;
			}
			if (To < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE %s: no point of level 0 near its way in"), *M.Name); continue; }
			Rest.RemoveAt(0);
			Pts.Append(Rest);
			Must.Add({ M.Node, To }); MustPath.Add(Pts); MustKind.Add(3);
			UE_LOG(LogTemp, Log, TEXT("JEEBDELVE %s: way in %d points, then %.0f m to level 0 with %.1f m of rock over it at the least"), *M.Name, Ways[m].Num(), FVector2D::Distance(XY(End), XY(GNodes[To].P)) / 100.f, BestCover / 100.f);
		}
		// ---- the maze on each level: a random depth-first walk over the grid, then a few loops
		auto EdgeOk = [&](int32 A, int32 B) -> bool
		{
			const FVector Pa = GNodes[A].P, Pb = GNodes[B].P;
			for (const FHelix& Hx : GHelix)
			{
				const FVector2D Ab = XY(Pb) - XY(Pa);
				for (float T = 0.f; T <= 1.f; T += 0.05f)
				{
					const FVector2D Q = XY(Pa) + Ab * T;
					if (FVector2D::Distance(Q, Hx.C) >= 1800.f) continue;
					if ((Hx.Lo == A && T < 0.25f) || (Hx.Lo == B && T > 0.75f)) continue;
					const float Z = FMath::Lerp(Pa.Z, Pb.Z, T);
					if (Z < FMath::Min(Hx.Z0, Hx.Z1) - 900.f || Z > FMath::Max(Hx.Z0, Hx.Z1) + 900.f) continue;
					return false;
				}
			}
			TArray<FVector> P; Bowed(Pa, Pb, 0.f, P);
			return PathCover(P, 520.f, 260.f, 0) >= NeedCover;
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
		FRandomStream Rs(2771);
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
		for (int32 k = 0; k < NL; ++k)
		{
			TArray<int32> Order; for (const TPair<FIntPoint, int32>& G : GridOf[k]) Order.Add(G.Value);
			Order.Sort();
			for (const int32 n : Order) if (!Seen[n] && !Gone[n] && Cand[n].Num() > 0) Walk(n);
		}
		TArray<TPair<int32, int32>> Loops;
		for (int32 a = 0; a < Cand.Num(); ++a)
			for (const int32 b : Cand[a])
				if (a < b && Seen[a] && !Joined.Contains(Key(a, b)) && Hash01(a * 977 + b, 77) < 0.15f) { Loops.Add({ a, b }); Joined.Add(Key(a, b)); }
		// ---- the passages
		for (int32 i = 0; i < Must.Num(); ++i)
		{
			const uint8 Kd = MustKind[i];
			AddTunnel(MoveTemp(MustPath[i]), Must[i].Key, Must[i].Value, Kd, Kd == 1 ? 250.f : 220.f, Kd == 1 ? 520.f : 450.f);
		}
		int32 Dropped = 0;
		auto Edge = [&](int32 A, int32 B, bool bLoop)
		{
			const bool bWorked = GNodes[A].Level <= 1;
			const float Bow = bWorked ? (Hash01(A * 31 + B, 5) - 0.5f) * 0.08f : (Hash01(A * 31 + B, 5) - 0.5f) * 0.5f;
			const float W = bWorked ? 220.f : 225.f + 45.f * Hash01(A + B * 13, 6), Ht = bWorked ? 450.f : 470.f + 90.f * Hash01(A * 7 + B, 8);
			TArray<FVector> P; Bowed(GNodes[A].P, GNodes[B].P, Bow, P);
			if (PathCover(P, Ht + 40.f, W, 0) < NeedCover) { P.Reset(); Bowed(GNodes[A].P, GNodes[B].P, 0.f, P); }
			if (bLoop && PathCover(P, Ht + 40.f, W, 0) < NeedCover) { ++Dropped; return; }
			AddTunnel(MoveTemp(P), A, B, bWorked ? 0 : 1, W, Ht);
		};
		for (const TPair<int32, int32>& E : TreeEdges) Edge(E.Key, E.Value, false);
		for (const TPair<int32, int32>& E : Loops) Edge(E.Key, E.Value, true);
		// (join every walked piece no mouth reaches to the first mouth's piece by the nearest pair of points on one level)
		{
			TArray<bool> NoJoin; NoJoin.Init(false, GNodes.Num());
			const int32 Root = GMouths[0].Node;
			for (int32 Pass = 0; Pass < 40 && Root >= 0; ++Pass)
			{
				TArray<int32> Comp; Comp.Init(-1, GNodes.Num());
				{ TArray<int32> Q; Q.Add(Root); Comp[Root] = 0; while (Q.Num()) { const int32 C = Q.Pop(); for (const int32 O : GNodes[C].Links) if (Comp[O] < 0) { Comp[O] = 0; Q.Add(O); } } }
				int32 Lost = -1;
				for (const FMouth& M : GMouths) if (M.Node >= 0 && Comp[M.Node] < 0 && !NoJoin[M.Node]) { Lost = M.Node; break; }
				for (int32 n = 0; n < GNodes.Num() && Lost < 0; ++n) if (Comp[n] < 0 && !NoJoin[n] && GNodes[n].Level >= 0 && GNodes[n].Links.Num() > 0) Lost = n;
				if (Lost < 0) break;
				{ TArray<int32> Q; Q.Add(Lost); Comp[Lost] = 1; while (Q.Num()) { const int32 C = Q.Pop(); for (const int32 O : GNodes[C].Links) if (Comp[O] < 0) { Comp[O] = 1; Q.Add(O); } } }
				int32 Ba = -1, Bb = -1; float Bd = 1.0e18f;
				for (const float Reach : { 7000.f, 12000.f, 20000.f }) if (Ba < 0)
					for (int32 a = 0; a < GNodes.Num(); ++a)
					{
						if (Comp[a] != 0 || GNodes[a].Mouth >= 0 || GNodes[a].Level < 0) continue;
						for (int32 b = 0; b < GNodes.Num(); ++b)
						{
							if (Comp[b] != 1 || GNodes[b].Mouth >= 0 || GNodes[b].Level != GNodes[a].Level) continue;
							const float D = FVector::DistSquared(GNodes[a].P, GNodes[b].P);
							if (D >= Bd || D > FMath::Square(Reach)) continue;
							TArray<FVector> P; Bowed(GNodes[a].P, GNodes[b].P, 0.f, P);
							if (PathCover(P, 520.f, 250.f, 0) < NeedCover) continue;
							Bd = D; Ba = a; Bb = b;
						}
					}
				if (Ba < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE a piece joins nothing else (no near pair with rock enough)")); for (int32 n = 0; n < GNodes.Num(); ++n) if (Comp[n] == 1) NoJoin[n] = true; continue; }
				TArray<FVector> P; Bowed(GNodes[Ba].P, GNodes[Bb].P, 0.f, P);
				AddTunnel(MoveTemp(P), Ba, Bb, GNodes[Ba].Level <= 1 ? 0 : 1, 230.f, 480.f);
				UE_LOG(LogTemp, Log, TEXT("JEEBDELVE joined a cut-off piece: level %d, %.0f m"), GNodes[Ba].Level, FMath::Sqrt(Bd) / 100.f);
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
		struct FRk { ERoom K; int32 Level; float Rx, Ry, Ht, Basin; bool bLit, bWorked; int32 Want; /* 0 any, 1 a dead end, 2 a crossing, 3 near the Mine Head */ };
		const FRk Kinds[] = {
			{ ERoom::ShaftBottom, 0, 1000.f, 800.f, 650.f, 0.f, true, true, 3 }, { ERoom::Gallery, 0, 1500.f, 750.f, 600.f, 0.f, true, true, 2 },
			{ ERoom::OreHall, 1, 1900.f, 1450.f, 1000.f, 0.f, true, true, 2 }, { ERoom::Camp, 1, 1250.f, 1050.f, 700.f, 0.f, true, true, 0 },
			{ ERoom::River, 2, 3000.f, 850.f, 750.f, 95.f, false, false, 0 }, { ERoom::Warren, 2, 1400.f, 1150.f, 650.f, 0.f, true, false, 1 }, { ERoom::Silver, 2, 1150.f, 950.f, 800.f, 0.f, false, false, 0 },
			{ ERoom::Hearth, 3, 950.f, 850.f, 650.f, 0.f, false, false, 0 }, { ERoom::Den, 3, 1700.f, 1500.f, 1100.f, 0.f, false, false, 1 },
		};
		for (const FRk& Rk : Kinds)
		{
			int32 Pick = -1; float Bs = -1.0e9f;
			for (int32 Pass = 0; Pass < 2 && Pick < 0; ++Pass)
			for (int32 n = 0; n < GNodes.Num(); ++n)
			{
				const FNode& N = GNodes[n];
				if (N.Level != Rk.Level || N.bHelix || N.Mouth >= 0 || N.Room >= 0 || N.Tun.Num() == 0) continue;
				bool bMouthNode = false;
				for (const int32 o : N.Links) bMouthNode |= GNodes[o].Mouth >= 0;
				if (bMouthNode && Rk.Want != 3) continue;
				bool bFar = true;
				for (const FRoom& O : GRooms) bFar &= FVector::Dist(O.C, N.P) > (Pass == 0 ? 4500.f : 3200.f) + 0.5f * (FMath::Max(O.Rx, O.Ry) + FMath::Max(Rk.Rx, Rk.Ry)) - 2000.f;
				for (const FHelix& Hx : GHelix) bFar &= FVector2D::Distance(Hx.C, XY(N.P)) > 2300.f + FMath::Max(Rk.Rx, Rk.Ry);
				if (!bFar) continue;
				FRoom R; R.Kind = Rk.K; R.C = N.P; R.Rx = Rk.Rx; R.Ry = Rk.Ry; R.Yaw = Hash01(n, 9) * PI; R.Ht = Rk.Ht;
				bool bCover = H(XY(N.P)) - (N.P.Z + Rk.Ht) >= NeedCover && !Wet(XY(N.P), FMath::Max(Rk.Rx, Rk.Ry) + 700.f);
				for (int32 a = 0; a < 8 && bCover; ++a) { const FVector P = RoomPoint(R, 1.1f * FMath::Cos(a * PI / 4.f), 1.1f * FMath::Sin(a * PI / 4.f)); bCover &= H(XY(P)) - (N.P.Z + Rk.Ht * 0.75f) >= NeedCover; }
				if (!bCover) continue;
				float S = Hash01(n, 11) * 100.f;
				const int32 Deg = N.Tun.Num();
				if (Rk.Want == 1) S += Deg == 1 ? 1000.f : 0.f;
				if (Rk.Want == 2) S += Deg >= 3 ? 1000.f : Deg == 2 ? 300.f : 0.f;
				if (Rk.Want == 3) S -= FVector::Dist(GMouths[0].At, N.P) / 10.f;
				if (S > Bs) { Bs = S; Pick = n; }
			}
			if (Pick < 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE no place for the %s on level %d"), RoomName(Rk.K), Rk.Level); continue; }
			FRoom R; R.Kind = Rk.K; R.C = GNodes[Pick].P; R.Rx = Rk.Rx; R.Ry = Rk.Ry; R.Yaw = Hash01(Pick, 9) * PI; R.Ht = Rk.Ht; R.bLit = Rk.bLit; R.bWorked = Rk.bWorked; R.Level = Rk.Level; R.Node = Pick; R.Basin = Rk.Basin;
			GNodes[Pick].Room = GRooms.Add(R);
		}
		// ---- which passages are lit: the worked levels about three in four, the Coil's about one in four; the mouths' ways lit
		for (FTunnel& T : GTun)
		{
			const FVector Mp = T.P[T.P.Num() / 2];
			const float N = FMath::PerlinNoise2D(FVector2D(Mp.X / 5200.f - 2.1f, Mp.Y / 5200.f + 4.6f + Mp.Z / 3000.f));
			const int32 Lv = FMath::Max(GNodes[T.A].Level, GNodes[T.B].Level);
			T.bLit = Lv <= 1 ? N > -0.25f : N > 0.22f;
			if (T.Kind == 3) T.bLit = true;
			if (T.Kind == 2) T.bLit = Lv <= 1;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE maze: %d points, %d passages (%d tree, %d loops tried, %d loops dropped for thin rock, %d unreached left out), %d spirals, %d rooms"),
			GNodes.Num(), GTun.Num(), TreeEdges.Num(), Loops.Num(), Dropped, Unreached, GHelix.Num(), GRooms.Num());
		return GTun.Num() > 0;
	}

	// lumps, cones and pillars in the natural rooms; timber-propped pillars of rock left standing in the Ore Hall
	void AddSolids()
	{
		GSolids.Reset();
		auto Add = [&](uint8 T, const FVector& C, const FVector& R)
		{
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
			FRandomStream S(4400 + r * 53);
			const FVector Mid(R.C.X, R.C.Y, R.C.Z + 0.4f * R.Ht);
			if (R.Kind == ERoom::Silver || R.Kind == ERoom::Den || R.Kind == ERoom::Hearth || R.Kind == ERoom::Warren)
			{
				const int32 N = R.Kind == ERoom::Den ? 10 : 6;
				for (int32 k = 0; k < N; ++k)
				{
					const float A = S.FRandRange(0.f, 2.f * PI), F = S.FRandRange(0.6f, 0.92f);
					const FVector P = RoomPoint(R, F * FMath::Cos(A), F * FMath::Sin(A));
					const float Hh = S.FRandRange(90.f, 0.3f * R.Ht);
					const FVector Mp(P.X, P.Y, Mid.Z);
					if (k & 1) Add(1, FVector(P.X, P.Y, FloorUnder(Mp) - 20.f), FVector(FMath::Max(Hh * S.FRandRange(0.22f, 0.34f), 1.5f * VS), 0.f, Hh));
					else Add(2, FVector(P.X, P.Y, RoofOver(Mp) + 20.f), FVector(FMath::Max(Hh * S.FRandRange(0.18f, 0.28f), 1.5f * VS), 0.f, Hh * 0.8f));
				}
			}
			if (R.Kind == ERoom::OreHall)
				for (int32 k = 0; k < 2; ++k) Add(3, RoomPoint(R, k == 0 ? -0.42f : 0.42f, k == 0 ? 0.25f : -0.25f) - FVector(0.f, 0.f, 50.f), FVector(170.f, 0.f, 0.f));
		}
	}

	void BuildGrid()
	{
		GSegs.Reset(); GGrid.Reset(); GAll = FBox(ForceInit);
		for (const FTunnel& T : GTun)
			for (int32 i = 0; i + 1 < T.P.Num(); ++i)
			{
				FSeg S; S.A = T.P[i]; S.B = T.P[i + 1]; S.W = T.W; S.Ht = T.Ht; S.Prof = (T.Kind == 0 || T.Kind == 3 || (T.Kind == 2 && T.bLit)) ? 0 : 1;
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
}
}

using namespace JeebDelve;
using namespace JeebDelve::Detail;

const TCHAR* JeebDelve::RoomName(ERoom K)
{
	switch (K)
	{
	case ERoom::ShaftBottom: return TEXT("DelveShaftBottom");
	case ERoom::Gallery: return TEXT("DelveGallery");
	case ERoom::Camp: return TEXT("DelveCamp");
	case ERoom::OreHall: return TEXT("DelveOreHall");
	case ERoom::River: return TEXT("DelveRiver");
	case ERoom::Warren: return TEXT("DelveWarren");
	case ERoom::Silver: return TEXT("DelveSilver");
	case ERoom::Hearth: return TEXT("DelveHearth");
	case ERoom::Den: return TEXT("DelveDen");
	default: return TEXT("?");
	}
}

bool JeebDelve::On()
{
#if !UE_BUILD_SHIPPING
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NoDelve"));
	if (bOff) return false;
#endif
	return JeebSteele::Enabled();
}
bool JeebDelve::Ready() { return GOk; }
const TArray<FMouth>& JeebDelve::Mouths() { return GMouths; }
const TArray<FRoom>& JeebDelve::Rooms() { return GRooms; }
const TArray<FTunnel>& JeebDelve::Tunnels() { return GTun; }
const TArray<FSpot>& JeebDelve::Spots() { return GSpots; }
const TArray<FSeam>& JeebDelve::Seams() { return GSeams; }
const TArray<FMiner>& JeebDelve::Miners() { return GMinerList; }
const TArray<FLightSrc>& JeebDelve::Lights() { return GLights; }
uint32 JeebDelve::Hash() { return GHash; }
bool JeebDelve::RockMade() { return GRockMade; }

const FRoom* JeebDelve::FindRoom(ERoom K) { return GRooms.FindByPredicate([K](const FRoom& R) { return R.Kind == K; }); }

bool JeebDelve::SpotAt(const FString& Room, const FString& Kind, FVector& Out, float* Yaw)
{
	for (const FSpot& S : GSpots)
		if (S.Room.Equals(Room, ESearchCase::IgnoreCase) && S.Kind.Equals(Kind, ESearchCase::IgnoreCase)) { Out = S.At; if (Yaw) *Yaw = S.Yaw; return true; }
	return false;
}

void JeebDelve::Prepare(UWorld* World)
{
	if (GPrepared) return;
	GPrepared = true;
	if (!On() || !World || !World->GetMapName().Contains(TEXT("Field"))) { UE_LOG(LogTemp, Log, TEXT("JEEBDELVE none (switched off, or not the real map)")); return; }
	const double T0 = FPlatformTime::Seconds();
	if (!Build()) { GMouths.Reset(); GTun.Reset(); GRooms.Reset(); UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE not built")); return; }
	BuildGrid();
	AddSolids();
	BuildGrid();   // (the solids' boxes are their own; GAll only needs the passages, rooms and mouths)
	{
		int32 Thin = 0; float Worst = 1.0e9f; FVector WorstAt = FVector::ZeroVector;
		for (const FTunnel& T : GTun)
			for (int32 i = 0; i < T.P.Num(); ++i)
			{
				bool bNearMouth = false;
				for (const FMouth& M : GMouths) bNearMouth |= M.Box.ExpandBy(1500.f).IsInside(T.P[i]);
				if (bNearMouth) continue;
				const FVector2D Tg = XY(T.P[FMath::Min(i + 1, T.P.Num() - 1)] - T.P[FMath::Max(i - 1, 0)]).GetSafeNormal();
				const float C = CoverAt(XY(T.P[i]), FVector2D(-Tg.Y, Tg.X), T.P[i].Z, T.Ht, T.W);
				if (C < 350.f) ++Thin;
				if (C < Worst) { Worst = C; WorstAt = T.P[i]; }
			}
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE rock over the roofs: least %.1f m at %.0f %.0f %.0f; %d points under 3.5 m"), Worst / 100.f, WorstAt.X, WorstAt.Y, WorstAt.Z, Thin);
	}
	PlaceThings();
	GHash = 0;
	for (const FNode& N : GNodes) GHash = FCrc::MemCrc32(&N.P, sizeof(FVector), GHash);
	for (const FTunnel& T : GTun) GHash = FCrc::MemCrc32(T.P.GetData(), T.P.Num() * sizeof(FVector), GHash);
	for (const FRoom& R : GRooms) GHash = FCrc::MemCrc32(&R.C, sizeof(FVector), GHash);
	for (const FSpot& S : GSpots) GHash = FCrc::MemCrc32(&S.At, sizeof(FVector), GHash);
	for (const FSeam& S : GSeams) GHash = FCrc::MemCrc32(&S.At, sizeof(FVector), GHash);
	for (const FMouth& M : GMouths) GHash = FCrc::MemCrc32(&M.ModelAt, sizeof(FVector), GHash);
	GOk = true;
	float Len = 0.f; for (const FTunnel& T : GTun) for (int32 i = 1; i < T.P.Num(); ++i) Len += FVector::Dist(T.P[i], T.P[i - 1]);
	UE_LOG(LogTemp, Log, TEXT("JEEBDELVE all: %d mouths, %d rooms, %d passages (%.0f m), %d spirals, %d seams, %d miners, box %.0f x %.0f x %.0f m, in %.0f ms; hash=%08x"), GMouths.Num(), GRooms.Num(), GTun.Num(), Len / 100.f, GHelix.Num(),
		GSeams.Num(), GMinerList.Num(), GAll.GetSize().X / 100.f, GAll.GetSize().Y / 100.f, GAll.GetSize().Z / 100.f, (FPlatformTime::Seconds() - T0) * 1000.0, GHash);
	for (const FRoom& R : GRooms)
	{
		const FVector E = RoomPoint(R, -0.8f, 0.f) + FVector(0.f, 0.f, 260.f);
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE room %s (level %d, %s) at %.0f %.0f floor %.1f m, %.0f x %.0f x %.0f m; eye %.0f_%.0f_A%.0f_%.0f_-8_0"), RoomName(R.Kind), R.Level, R.bLit ? TEXT("lit") : TEXT("dark"), R.C.X, R.C.Y, R.C.Z / 100.f,
			2.f * R.Rx / 100.f, 2.f * R.Ry / 100.f, R.Ht / 100.f, E.X, E.Y, E.Z, FMath::RadiansToDegrees(R.Yaw));
	}
	for (const FMouth& M : GMouths)
	{
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(M.D.Y, M.D.X));
		const FVector2D O = XY(M.At) - M.D * 2200.f + M.Lat() * 700.f, O2 = XY(M.At) - M.D * 1000.f, I = XY(M.At) + M.D * 900.f;
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE eyes %s: outside %.0f_%.0f_A%.0f_%.0f_-8_0 near %.0f_%.0f_A%.0f_%.0f_-5_0 inside %.0f_%.0f_A%.0f_%.0f_-12_0 back %.0f_%.0f_A%.0f_%.0f_5_0"), *M.Name,
			O.X, O.Y, FMath::Max(H(O), M.At.Z) + 500.f, FMath::RadiansToDegrees(FMath::Atan2((XY(M.At) - O).Y, (XY(M.At) - O).X)),
			O2.X, O2.Y, H(O2) + 180.f, Yaw,
			I.X, I.Y, M.At.Z + 120.f, Yaw, I.X, I.Y, M.At.Z - 50.f, Yaw + 180.f);
	}
	int32 NLit = 0, NDark = 0;
	for (const FTunnel& T : GTun)
	{
		if (T.Kind > 1 || T.P.Num() < 8) continue;
		if ((T.bLit ? NLit : NDark) >= 2) continue;
		(T.bLit ? NLit : NDark)++;
		const FVector A = T.P[T.P.Num() / 2 - 2], B = T.P[T.P.Num() / 2 + 1];
		UE_LOG(LogTemp, Log, TEXT("JEEBDELVE eyes %s %s passage: %.0f_%.0f_A%.0f_%.0f_-4_0"), T.bLit ? TEXT("lit") : TEXT("dark"), T.Kind == 0 ? TEXT("gallery") : TEXT("burrow"), A.X, A.Y, A.Z + 180.f, FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)));
	}
}

float JeebDelve::Field(const FVector& P) { return GOk ? CaveField(P) : 1.0e9f; }

bool JeebDelve::CutsTri(const FVector& A, const FVector& B, const FVector& C)
{
	if (!GOk) return false;
	for (const FMouth& M : GMouths)
	{
		if (!M.Box.IsInsideXY(A) && !M.Box.IsInsideXY(B) && !M.Box.IsInsideXY(C)) continue;
		int32 InHood = 0; bool bAir = false;
		for (const FVector& V : { A, B, C })
		{
			const float Cf = CaveField(V);
			if (Cf < 0.f) bAir = true;
			if (Cf < 0.f || HoodIn(V) > 0.f) ++InHood;
		}
		if (bAir || InHood == 3) return true;
	}
	return false;
}

bool JeebDelve::Covered(float X, float Y)
{
	for (const FMouth& M : GMouths)
	{
		const FVector2D Q = FVector2D(X, Y) - XY(M.ModelAt);
		if (Q.SizeSquared() < FMath::Square(1.15f * FMath::Max(M.HoodR.X, M.HoodR.Y) / 0.85f)) return true;   // (the mound and its foot)
		const float A = FVector2D::DotProduct(FVector2D(X, Y) - XY(M.At), M.D), L = FVector2D::DotProduct(FVector2D(X, Y) - XY(M.At), M.Lat());
		if (A > -1200.f && A < 0.f && FMath::Abs(L) < 400.f) return true;   // (a trodden way out from the portal)
	}
	return false;
}

bool JeebDelve::Apron(float X, float Y)
{
	for (const FMouth& M : GMouths)
	{
		const FVector2D Q = FVector2D(X, Y) - XY(M.ModelAt);
		if (Q.SizeSquared() < FMath::Square(1.15f * FMath::Max(M.HoodR.X, M.HoodR.Y) / 0.85f + 1400.f)) return true;   // (wide: a big tree's crown must not hang over the mound)
		const float A = FVector2D::DotProduct(FVector2D(X, Y) - XY(M.At), M.D), L = FVector2D::DotProduct(FVector2D(X, Y) - XY(M.At), M.Lat());
		if (A > -2000.f && A < 0.f && FMath::Abs(L) < 900.f) return true;
	}
	return false;
}

float JeebDelve::InsideAt(const FVector& P)
{
	if (!GOk || !GAll.IsInside(P)) return 0.f;
	if (CaveField(P) > 120.f) return 0.f;
	return Sm(250.f, 1100.f, MouthNear(P));
}

bool JeebDelve::Underground(const FVector& P)
{
	return GOk && GAll.ExpandBy(500.f).IsInside(P) && P.Z < H(P.X, P.Y) - 400.f;
}

float JeebDelve::FloorAt(const FVector& P) { return FloorUnder(P); }

bool JeebDelve::Route(int32 FromMouth, int32 ToMouth, TArray<FVector>& Out)
{
	Out.Reset();
	if (!GMouths.IsValidIndex(FromMouth) || !GMouths.IsValidIndex(ToMouth)) return false;
	const int32 S = GMouths[FromMouth].Node, E = GMouths[ToMouth].Node;
	if (S < 0 || E < 0) return false;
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
	for (int32 C = E; C != S; C = Prev[C]) Chain.Add(C);
	Algo::Reverse(Chain);
	Out.Add(GMouths[FromMouth].Outside);
	int32 Cur = S;
	for (const int32 Nx : Chain)
	{
		const FTunnel& T = GTun[PrevT[Nx]];
		TArray<FVector> P = T.P;
		if (T.A != Cur) Algo::Reverse(P);
		for (const FVector& V : P) Out.Add(V + FVector(0.f, 0.f, 10.f));
		Cur = Nx;
	}
	Out.Add(GMouths[ToMouth].Outside);
	return true;
}
