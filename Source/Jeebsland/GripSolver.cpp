// Grip points and the automatic grip (GripSolver.h). 2026-12-05, agent posecheck.
#include "GripSolver.h"
#include "KnightDesign.h"
#include "Inventory.h"
#include "JeebTuning.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#if WITH_EDITOR
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#endif

using namespace JeebAnim;

static TAutoConsoleVariable<int32> CVarGripAuto(TEXT("jeeb.Grip.Auto"), 0,
	TEXT("1: hands placed on measured grip lines (Content/Data/Grips.csv): the fist's hole on the handle, the elbow swung to the straightest wrist (GripSolver.cpp). 0: the old hand-tuned offsets (jeeb.Broom.HandL ...)."), ECVF_Default);

namespace JeebGrip
{
	bool Auto() { return CVarGripAuto.GetValueOnAnyThread() != 0; }

	static TArray<FGrip> GGrips;
	static bool GLoaded = false;
	static FVector Vec(const TArray<FString>& C, int32 i) { return FVector(FCString::Atof(*C[i]), FCString::Atof(*C[i + 1]), FCString::Atof(*C[i + 2])); }

	const TArray<FGrip>& All()
	{
		if (GLoaded) return GGrips;
		GLoaded = true;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Data/Grips.csv")))) { UE_LOG(LogTemp, Error, TEXT("JEEBGRIP no Content/Data/Grips.csv")); return GGrips; }
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (int32 n = 1; n < Lines.Num(); ++n)
		{
			if (Lines[n].StartsWith(TEXT("#"))) continue;
			TArray<FString> C; Lines[n].ParseIntoArray(C, TEXT(","), false);
			if (C.Num() < 19) continue;
			// Id,Mesh,Who,Kind,Hand,Type,CentreX,CentreY,CentreZ,AxisX,AxisY,AxisZ,Radius,First,Second,Len,Back,Measured,Note
			FGrip G;
			G.Id = C[0].TrimStartAndEnd(); G.Mesh = C[1].TrimStartAndEnd(); G.Who = C[2].TrimStartAndEnd();
			G.Kind = C[3].IsEmpty() ? -1 : FCString::Atoi(*C[3]);
			G.Hand = C[4] == TEXT("L") ? 1 : C[4] == TEXT("B") ? 2 : 0;
			G.Type = C[5] == TEXT("sphere") ? EType::Sphere : C[5] == TEXT("neck") ? EType::Neck : C[5] == TEXT("pinch") ? EType::Pinch : EType::Handle;
			G.Centre = Vec(C, 6); G.Axis = Vec(C, 9).GetSafeNormal(); if (G.Axis.IsNearlyZero()) G.Axis = FVector::ZAxisVector;
			G.Radius = FCString::Atof(*C[12]); G.First = FCString::Atof(*C[13]);
			G.bSecond = !C[14].IsEmpty(); G.Second = FCString::Atof(*C[14]);
			G.Len = FCString::Atof(*C[15]); G.Back = FCString::Atof(*C[16]);
			G.Note = C[18];
			GGrips.Add(G);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBGRIP %d grips"), GGrips.Num());
		return GGrips;
	}
	const FGrip* Find(const TCHAR* Id) { for (const FGrip& G : All()) if (G.Id == Id) return &G; return nullptr; }
	const FGrip* ForKind(int32 Kind, bool bTroll)
	{
		const FGrip* Any = nullptr;
		for (const FGrip& G : All())
			if (G.Kind == Kind)
			{
				if (G.Who == (bTroll ? TEXT("troll") : TEXT("knight"))) return &G;
				if (G.Who == TEXT("any")) Any = &G;
			}
		return Any;
	}

	FVector HoleInHand(const FClipLib& L, int32 Side, FVector* Axis)
	{
		const int32 HB = L.Bone[Side == 0 ? RHand : LHand];
		if (L.bTroll && !L.TrollClubFist.IsNearlyZero())
		{
			// (the troll's sculpted fist: TrollClubFist is mesh space, bind pose, from the right wrist; the left is its mirror across X)
			FVector F = L.TrollClubFist, B = L.RestRot[L.Bone[RHand]].RotateVector(L.BladeInHand);
			if (Side == 1) { F.X = -F.X; B.X = -B.X; }
			if (Axis) *Axis = L.RestRot[HB].Inverse().RotateVector(B).GetSafeNormal();
			return L.RestRot[HB].Inverse().RotateVector(F);
		}
		if (Side == 0)
		{
			if (Axis) *Axis = L.RightGrip.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
			return L.RightGrip.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR));
		}
		if (Axis) *Axis = L.LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)).GetSafeNormal();
		return L.LeftGrip.TransformPosition(KnightDesign::GripPos(true) - KnightDesign::PivotPos(KnightDesign::P_ElbowL));
	}

	FVector HoleInMesh(const FClipLib& L, const FPose& P, int32 Side, FVector* Axis)
	{
		FQuat HR; const FVector H = L.BonePos(P, Side == 0 ? RHand : LHand, &HR);
		FVector Ax; const FVector Hole = HoleInHand(L, Side, &Ax);
		if (Axis) *Axis = HR.RotateVector(Ax);
		return H + HR.RotateVector(Hole);
	}

	// (Tools/knight_fist.py: the fingers' middle curls round the grip line at Rm 2.9 cm; a finger is about 1 cm thick, so its inside lies 2.4 cm out)
	float FistInner(const FClipLib& L) { return L.bTroll ? -1.f : 2.4f; }

	// the hand's own axes, in its frame: Along (wrist to fingers, bind pose) and Palm (toward the palm)
	static void HandAxes(const FClipLib& L, int32 Side, FVector& Along, FVector& Palm)
	{
		FPose R0; R0.Rot = L.RefRot; R0.Hip = L.RefPos[L.Bone[Hips]];
		FQuat HR; const FVector H = L.BonePos(R0, Side == 0 ? RHand : LHand, &HR);
		const FVector E = L.BonePos(R0, Side == 0 ? RFore : LFore);
		Along = HR.UnrotateVector((H - E).GetSafeNormal());
		const FVector G = HoleInHand(L, Side);
		Palm = (G - Along * FVector::DotProduct(G, Along)).GetSafeNormal();
	}

	void WristBend(const FClipLib& L, const FPose& P, int32 Side, float& Flex, float& Dev)
	{
		static FVector A[2][2], N[2][2]; static bool bGot[2][2] = {};
		const int32 T = L.bTroll ? 1 : 0;
		if (!bGot[T][Side]) { HandAxes(L, Side, A[T][Side], N[T][Side]); bGot[T][Side] = true; }
		FQuat HR; const FVector H = L.BonePos(P, Side == 0 ? RHand : LHand, &HR);
		const FVector F = HR.UnrotateVector((H - L.BonePos(P, Side == 0 ? RFore : LFore)).GetSafeNormal());   // (the forearm's way, in the hand's frame)
		// (straight: F == Along. Bent toward the palm by t, the forearm seen from the hand leans away from the palm: F.Palm = -sin t)
		const FVector Sd = FVector::CrossProduct(A[T][Side], N[T][Side]);
		Flex = FMath::RadiansToDegrees(FMath::Atan2(-float(FVector::DotProduct(F, N[T][Side])), float(FVector::DotProduct(F, A[T][Side]))));
		Dev = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(float(FVector::DotProduct(F, Sd)), float(FVector::DotProduct(F, A[T][Side])))));
	}

	static float Strain(const FClipLib& L, const FPose& P, int32 Side)
	{
		float Fl, Dv; WristBend(L, P, Side, Fl, Dv);
		const JeebTune::FValues& V = JeebTune::V();
		const float Lim = Fl >= 0.f ? V.WristFlex : V.WristExtend;
		return FMath::Abs(Fl) / Lim + Dv / V.WristDeviate + 3.f * (FMath::Max(0.f, FMath::Abs(Fl) - Lim) / Lim + FMath::Max(0.f, Dv - V.WristDeviate) / V.WristDeviate);
	}

	// the hand turned so its hole runs along Dir, rolled about Dir so the wrist is as straight as it can be (BothHandsOnGrip's way)
	static void AlignHand(const FClipLib& L, FPose& P, int32 Side, const FVector& Dir)
	{
		const int32 Hand = Side == 0 ? RHand : LHand, Fore = Side == 0 ? RFore : LFore;
		FVector Al, Pm; HandAxes(L, Side, Al, Pm);
		FVector Ax; HoleInHand(L, Side, &Ax);
		FQuat HR; L.BonePos(P, Hand, &HR);
		FVector Now = HR.RotateVector(Ax).GetSafeNormal();
		if (FVector::DotProduct(Now, Dir) < 0.f) Now = -Now;   // (a handle runs both ways: whichever needs the smaller turn... the item's own way is the caller's)
		L.TurnInMesh(P, Hand, FQuat::FindBetweenNormals(HR.RotateVector(Ax).GetSafeNormal(), Dir));
		L.BonePos(P, Hand, &HR);
		const FVector ForeDir = (L.BonePos(P, Hand) - L.BonePos(P, Fore)).GetSafeNormal();
		const FVector Want = (ForeDir - Dir * FVector::DotProduct(ForeDir, Dir)).GetSafeNormal();
		const FVector Cur0 = HR.RotateVector(Al);
		const FVector Cur = (Cur0 - Dir * FVector::DotProduct(Cur0, Dir)).GetSafeNormal();
		if (!Want.IsNearlyZero() && !Cur.IsNearlyZero())
			L.TurnInMesh(P, Hand, FQuat(Dir, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Cur, Want), Dir)), float(FVector::DotProduct(Cur, Want)))));
	}

	float FistOnLine(const FClipLib& L, FPose& P, int32 Side, const FVector& At, const FVector& Dir0, float W)
	{
		if (W <= 0.001f) return 0.f;
		const FVector Dir = Dir0.GetSafeNormal();
		const int32 Arm = Side == 0 ? RArm : LArm, Fore = Side == 0 ? RFore : LFore, Hand = Side == 0 ? RHand : LHand;
		const FVector Sh = L.BonePos(P, Arm);
		const FVector Line = (At - Sh).GetSafeNormal();
		const FVector E0 = L.BonePos(P, Fore) - Sh;
		FVector Hint0 = (E0 - Line * FVector::DotProduct(E0, Line)).GetSafeNormal();
		if (Hint0.IsNearlyZero()) Hint0 = FVector(0.f, 0.f, -1.f);
		FPose Best; float BestScore = 1e9f, BestMiss = 0.f;
		for (int32 s = -6; s <= 6; ++s)   // (the elbow swung round the shoulder-to-grip line, 15 degrees a step)
		{
			FPose Q = P;
			const FVector Hint = FQuat(Line, FMath::DegreesToRadians(15.f * s)).RotateVector(Hint0);
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				AlignHand(L, Q, Side, Dir);
				FQuat HR; L.BonePos(Q, Hand, &HR);
				const FVector Wrist = At - HR.RotateVector(HoleInHand(L, Side));
				const FQuat Keep = HR;
				L.ReachTo(Q, Arm, Fore, Hand, Wrist, Hint);
				FQuat HR2; L.BonePos(Q, Hand, &HR2);
				L.TurnInMesh(Q, Hand, Keep * HR2.Inverse());   // (the hand keeps the turn it had in the mesh)
			}
			AlignHand(L, Q, Side, Dir);
			const float Miss = float(FVector::Dist(HoleInMesh(L, Q, Side), At));
			const float Score = Strain(L, Q, Side) + Miss * 0.2f + FMath::Abs(float(s)) * 0.02f;   // (ties go to the elbow where the clip had it)
			if (Score < BestScore) { BestScore = Score; Best = MoveTemp(Q); BestMiss = Miss; }
		}
		for (const int32 B : { Arm, Fore, Hand })
		{
			const int32 b = L.Bone[B];
			P.Rot[b] = W >= 0.999f ? Best.Rot[b] : FQuat::Slerp(P.Rot[b], Best.Rot[b], W).GetNormalized();
		}
		return BestMiss;
	}

#if WITH_EDITOR
	void MeasureMeshes()
	{
		FString Out = TEXT("Id,Mesh,LongAxis,CentreX,CentreY,CentreZ,AxisX,AxisY,AxisZ,Radius,MinR,MaxR,AheadCm,BehindCm,Verts\n");
		for (const FGrip& G : All())
		{
			if (G.Mesh.IsEmpty()) continue;
			UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *G.Mesh);
			const FMeshDescription* D = M ? M->GetMeshDescription(0) : nullptr;
			if (!D) { Out += FString::Printf(TEXT("%s,%s,missing\n"), *G.Id, *G.Mesh); continue; }
			FStaticMeshConstAttributes Attr(*D);
			TVertexAttributesConstRef<FVector3f> Pos = Attr.GetVertexPositions();
			TArray<FVector> V;
			for (const FVertexID Id : D->Vertices().GetElementIDs()) V.Add(FVector(Pos[Id]));
			FBox Bx(V);
			const FVector Ext = Bx.GetExtent();
			int32 Ax = Ext.X >= Ext.Y && Ext.X >= Ext.Z ? 0 : Ext.Y >= Ext.Z ? 1 : 2;
			FVector Axis = FVector::ZeroVector; Axis[Ax] = 1.f;
			FVector C = FVector::ZeroVector; float R = 0.f, MinR = 1e9f, MaxR = 0.f; int32 N = 0;
			if (G.Type == EType::Sphere)
			{
				C = Bx.GetCenter();
				for (const FVector& P : V) { const float d = float(FVector::Dist(P, C)); R += d; MinR = FMath::Min(MinR, d); MaxR = FMath::Max(MaxR, d); ++N; }
				R /= FMath::Max(N, 1);
				Axis = FVector::ZAxisVector;
			}
			else
			{
				// the handle: the slice 2 cm either side of the grip (the origin, or the neck: the slimmest slice in the top half)
				float T0 = 0.f;
				if (G.Type == EType::Neck)
				{
					float Slim = 1e9f;
					for (float t = Bx.Min[Ax] + 0.5f * (Bx.Max[Ax] - Bx.Min[Ax]); t < Bx.Max[Ax] - 2.f; t += 1.f)
					{
						float Far = 0.f; FVector Mid = FVector::ZeroVector; int32 k = 0;
						for (const FVector& P : V) if (FMath::Abs(P[Ax] - t) < 1.f) { Mid += P; ++k; }
						if (k < 6) continue;
						Mid /= k;
						for (const FVector& P : V) if (FMath::Abs(P[Ax] - t) < 1.f) Far = FMath::Max(Far, float(FVector::Dist2D(FVector(P - Mid) * (FVector::OneVector - Axis), FVector::ZeroVector)));
						if (Far < Slim) { Slim = Far; T0 = t; }
					}
				}
				for (const FVector& P : V) if (FMath::Abs(P[Ax] - T0) < 2.f) { C += P; ++N; }
				if (N) C /= N;
				C[Ax] = T0;
				TArray<float> Rs;
				for (const FVector& P : V) if (FMath::Abs(P[Ax] - T0) < 2.f) { FVector d = P - C; d[Ax] = 0.f; Rs.Add(float(d.Size())); }
				Rs.Sort();
				if (Rs.Num()) { R = Rs[Rs.Num() * 3 / 4]; MinR = Rs[0]; MaxR = Rs.Last(); }   // (the 75th percentile: the handle's skin, not a strap's edge)
			}
			Out += FString::Printf(TEXT("%s,%s,%d,%.2f,%.2f,%.2f,%.0f,%.0f,%.0f,%.2f,%.2f,%.2f,%.1f,%.1f,%d\n"), *G.Id, *G.Mesh, Ax, C.X, C.Y, C.Z, Axis.X, Axis.Y, Axis.Z, R, MinR, MaxR,
				Bx.Max[Ax] - C[Ax], C[Ax] - Bx.Min[Ax], N);
		}
		FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("PoseCheck/grips_measured.csv")));
		UE_LOG(LogTemp, Display, TEXT("JEEBGRIP measured -> Saved/PoseCheck/grips_measured.csv"));
	}
#endif
}

// The automatic grip, over the finished pose (FKnightAnimator::Update, after every other hand placement). Moves only arms, never a held item.
void FKnightAnimator::GripAuto(const FInput& In, FPose& P, float Dt)
{
	if (!JeebGrip::Auto()) return;
	if (L.bTroll) return;   // (2026-12-05: his rig file's joints (TrollRig.csv) sit up to 11 cm off his drawn ones; a troll grip must solve on TrollAt/TrollReach: not done yet, Docs/PoseCheck.md)
	using namespace JeebGrip;
	// 1) the broom: both fists' holes on the handle's line (the model sits as BroomHands assumes: 6 cm ahead of the hips, BroomSeatUp above, pitched up BroomPitch)
	if (BroomHandW > 0.001f)
	{
		if (const FGrip* G = Find(TEXT("Broom")))
		{
			const float Pr = FMath::DegreesToRadians(In.BroomPitch);
			const FVector Dir(0.f, FMath::Cos(Pr), FMath::Sin(Pr));   // (mesh space: +Y is his forward)
			const FVector Seat = L.BonePos(P, Hips) + FVector(0.f, 6.f, JeebTune::V().BroomSeatUp);
			const float W = FMath::SmoothStep(0.f, 1.f, BroomHandW);
			FistOnLine(L, P, 0, Seat + Dir * G->First, Dir, W);
			FistOnLine(L, P, 1, Seat + Dir * G->Second, Dir, W);
		}
		return;
	}
	// 2) anything held in one fist (weapon, tool, torch, club at ease): the item stays where the hand has it; the arm finds the straightest wrist that
	// still holds the hole there, along the same line
	const bool bStowed = In.Stowed() || In.bSitting;
	const bool bTwoHands = GreatW > 0.01f || TwoHandW > 0.01f || CrossW > 0.01f || TrollHaftW > 0.01f;
	if (!bStowed && !bTwoHands && !In.bDrinking && JeebItems::IsWeaponKind(In.Kind) && !JeebItems::IsShooter(In.Kind))
	{
		float Fl, Dv; WristBend(L, P, 0, Fl, Dv);
		if (Fl < -JeebTune::V().WristExtend * 0.8f || Fl > JeebTune::V().WristFlex * 0.8f || Dv > JeebTune::V().WristDeviate * 0.8f)
		{
			FVector Ax; const FVector Hole = HoleInMesh(L, P, 0, &Ax);
			FistOnLine(L, P, 0, Hole, Ax, 1.f);
		}
	}
	if (In.bTorchHold && !bStowed)
	{
		float Fl, Dv; WristBend(L, P, 1, Fl, Dv);
		if (Fl < -JeebTune::V().WristExtend * 0.8f || Fl > JeebTune::V().WristFlex * 0.8f || Dv > JeebTune::V().WristDeviate * 0.8f)
		{
			FVector Ax; const FVector Hole = HoleInMesh(L, P, 1, &Ax);
			FistOnLine(L, P, 1, Hole, Ax, 1.f);
		}
	}
}
