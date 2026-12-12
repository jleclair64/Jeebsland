// The playable troll's body (2026-11-19, Docs/TrollPlayablePlan.md).
//
// How the knight's moves reach the troll: both are Meshy rigs with the same 24 bones under other names (Tools/troll_rig_export.py
// wrote Content/Data/TrollRig.csv from the two .glb files). The troll's FClipLib (GetTroll) is the knight's own: the same bones, the
// same bone frames and the same clips, with only the bones' lengths and places changed to the troll's. So every move, hit box, grip
// and foot plant the animator works out comes out troll-sized, with no second set of clips. The troll's mesh (SK_Troll, its own
// skeleton) then copies the pose bone by bone: each bone is turned in the mesh's space by as much as ours has turned from the bind
// pose (TrollPose). Since our bind pose has exactly the troll's joint places, his joints land exactly where ours are.
// This was chosen over an IK Retargeter asset (the animator is code, not an Anim Blueprint, and reads no engine animation at run
// time: a cooked server must have the same pose) and over a Mixamo re-rig (same bones already; nothing to gain).
#include "KnightAnimator.h"
#include "JeebTuning.h"
#include "Inventory.h"
#include "GripSolver.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Components/PoseableMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "GameFramework/Actor.h"
#include "Terrain.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"

using namespace JeebAnim;

namespace
{
	// The 24 turns that take the axes onto the axes (no mirror)
	const TArray<FQuat>& AxisTurns()
	{
		static TArray<FQuat> Out;
		if (Out.Num()) return Out;
		const FVector Ax[3] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
		for (int32 i = 0; i < 3; ++i)
			for (int32 j = 0; j < 3; ++j)
			{
				if (j == i) continue;
				for (int32 si = -1; si <= 1; si += 2)
					for (int32 sj = -1; sj <= 1; sj += 2)
					{
						const FVector X = Ax[i] * si, Y = Ax[j] * sj, Z = FVector::CrossProduct(X, Y);
						FMatrix M = FMatrix::Identity;
						M.SetAxes(&X, &Y, &Z);
						Out.Add(FQuat(M));
					}
			}
		return Out;
	}
	// The turn (of AxisTurns) and scale that best lay the points A on the points B, about their middles; returns the mean miss (cm)
	float FitAxes(const TArray<FVector>& A, const TArray<FVector>& B, bool bScale, FQuat& OutQ, float& OutS, FVector& OutT)
	{
		const int32 N = A.Num();
		FVector MA = FVector::ZeroVector, MB = FVector::ZeroVector;
		for (int32 i = 0; i < N; ++i) { MA += A[i]; MB += B[i]; }
		MA /= FMath::Max(N, 1); MB /= FMath::Max(N, 1);
		double SA = 0.0, SB = 0.0;
		for (int32 i = 0; i < N; ++i) { SA += (A[i] - MA).SizeSquared(); SB += (B[i] - MB).SizeSquared(); }
		OutS = bScale && SA > 1e-8 ? float(FMath::Sqrt(SB / SA)) : 1.f;
		double Best = 1e30;
		for (const FQuat& Q : AxisTurns())
		{
			double E = 0.0;
			for (int32 i = 0; i < N; ++i) E += (Q.RotateVector((A[i] - MA) * OutS) - (B[i] - MB)).Size();
			if (E < Best) { Best = E; OutQ = Q; }
		}
		OutT = MB - OutQ.RotateVector(MA * OutS);
		return float(Best / FMath::Max(N, 1));
	}
	// A mirror front to back (Y): a point, and a turn seen in the mirror
	FVector MirP(const FVector& P) { return FVector(P.X, -P.Y, P.Z); }
	FQuat MirQ(const FQuat& Q) { return FQuat(-Q.X, Q.Y, -Q.Z, Q.W); }
	FString Short(const FString& Name) { int32 C; return Name.FindLastChar(TEXT(':'), C) ? Name.Mid(C + 1) : Name; }
}

void FClipLib::ComputeRest()
{
	const int32 N = Parents.Num();
	RestPos.SetNum(N); RestRot.SetNum(N);
	for (int32 b = 0; b < N; ++b)
	{
		const int32 p = Parents[b];
		if (p < 0) { RestRot[b] = RefRot[b]; RestPos[b] = RefPos[b]; }
		else { RestRot[b] = RestRot[p] * RefRot[b]; RestPos[b] = RestPos[p] + RestRot[p].RotateVector(RefPos[b]); }
	}
}

const FClipLib& FClipLib::GetTroll()
{
	static const FClipLib Lib(FClipLib::Get(), true);
	return Lib;
}

// Transfer the neutral carriage, keeping the mutant clip's changes around it. Correct
// the back joint by joint and take the arm carriage from the same reference so the
// upright chest doesn't turn the mutant's low arm swing into a reach at shoulder height.
static void MatchGaitCarriage(const FClipLib& L, FClip* Gait, const FClip* Reference)
{
	if (!Gait || !Reference) return;
	const int32 N = L.Parents.Num();
	auto Mean = [N](const FClip& C, int32 BoneIndex)
	{
		FQuat Sum(0, 0, 0, 0);
		for (int32 Frame = 0; Frame < FMath::Max(1, C.NumFrames - 1); ++Frame)
		{
			const FQuat& Q = C.Rot[Frame * N + BoneIndex];
			Sum += (Q | C.Rot[BoneIndex]) < 0.0 ? Q * -1.0 : Q;
		}
		return Sum.GetNormalized();
	};
	for (int32 Joint : { Hips, Spine, Spine1, Spine2, Neck, Head, LShoulder, LArm, LFore, RShoulder, RArm, RFore })
	{
		const int32 Index = L.Bone[Joint];
		const FQuat Offset = Mean(*Reference, Index) * Mean(*Gait, Index).Inverse();
		for (int32 Frame = 0; Frame < Gait->NumFrames; ++Frame)
		{
			FQuat* Pose = &Gait->Rot[Frame * N];
			const FQuat Old = Pose[Index];
			Pose[Index] = (Offset * Old).GetNormalized();
			if (Joint == Hips)
				for (int32 Thigh : { L.Bone[LUp], L.Bone[RUp] })
					Pose[Thigh] = (Pose[Index].Inverse() * Old * Pose[Thigh]).GetNormalized();
		}
	}
}

FClipLib::FClipLib(const FClipLib& K, bool)
{
	bTroll = true;
	for (int32 i = 0; i < B_Count; ++i) Bone[i] = INDEX_NONE;
	if (!K.bReady) return;
	BoneName = K.BoneName; Parents = K.Parents; RefRot = K.RefRot; RefPos = K.RefPos;
	const int32 N = Parents.Num();

	// The rig file: each bone's place in the knight's Blender rig and in the troll's
	TMap<FString, FVector> KB, TB;
	TMap<FString, FString> TName;
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/TrollRig.csv")))) { UE_LOG(LogTemp, Error, TEXT("JEEBTROLL no Content/Data/TrollRig.csv")); return; }
	for (int32 i = 1; i < Lines.Num(); ++i)
	{
		TArray<FString> F;
		Lines[i].ParseIntoArray(F, TEXT(","), false);
		if (F.Num() < 8 || F[0].StartsWith(TEXT("#"))) continue;
		KB.Add(F[0], FVector(FCString::Atof(*F[1]), FCString::Atof(*F[2]), FCString::Atof(*F[3])) * 100.f);
		TB.Add(F[0], FVector(FCString::Atof(*F[5]), FCString::Atof(*F[6]), FCString::Atof(*F[7])) * 100.f);
		TName.Add(F[0], F[4]);
	}
	// Blender's axes in our mesh's space: the turn that lays the knight's Blender joints on his joints here
	TArray<FVector> A, B;
	TArray<int32> Matched;
	int32 HipB = INDEX_NONE;
	for (int32 b = 0; b < N; ++b)
	{
		const FString S = Short(BoneName[b]);
		if (S == TEXT("Hips")) HipB = b;
		if (const FVector* P = KB.Find(S)) { A.Add(*P); B.Add(K.RestPos[b]); Matched.Add(b); }
	}
	if (HipB == INDEX_NONE || Matched.Num() < 20) { UE_LOG(LogTemp, Error, TEXT("JEEBTROLL the rig file does not fit the knight's bones (%d matched)"), Matched.Num()); return; }
	FQuat Q; float Sc; FVector T;
	float Miss = FitAxes(A, B, false, Q, Sc, T);
	const FQuat Q0 = Q;   // (the old plain-turn fit: the fist offsets below were tuned by pictures through it, so they keep it)
	const float Miss0 = Miss;
	// (2026-12-06, agent trollrig: the rig file was laid on our mesh back to front.) Blender's axes and ours differ by a mirror, not only
	// a turn: the knight's Blender joints fitted his own here with a 7 cm miss by a plain turn, which keeps his sides only by swapping
	// front and back. So the troll's knees, ankles and toes went in behind where his drawn mesh has them (knees 21 cm; at rest the drawn
	// hand up to 40 cm off the rig's). Each axis' mirror is tried too and the best fit kept.
	FVector Mir(1.f, 1.f, 1.f);
	for (int32 ax = 0; ax < 3; ++ax)
	{
		FVector Mi(1.f, 1.f, 1.f); Mi[ax] = -1.f;
		TArray<FVector> AM = A;
		for (FVector& P : AM) P *= Mi;
		FQuat Q2; float S2; FVector T2;
		const float M2 = FitAxes(AM, B, false, Q2, S2, T2);
		if (M2 < Miss - 0.5f) { Miss = M2; Q = Q2; T = T2; Mir = Mi; }
	}
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("TrollRigNoMirror"))) { Mir = FVector(1.f, 1.f, 1.f); Q = Q0; Miss = FitAxes(A, B, false, Q, Sc, T); }   // (before/after tests)
#endif
	UE_LOG(LogTemp, Log, TEXT("JEEBTROLL rig fit: plain turn %.2f cm, with mirror %s %.2f cm"), Miss0, *Mir.ToCompactString(), Miss);
	// The troll's joints in our mesh's space, his hips over the knight's (between the feet)
	TArray<FVector> TP;
	TP.Init(FVector::ZeroVector, N);
	TArray<bool> Has;
	Has.Init(false, N);
	TrollBone.Init(FString(), N);
	for (int32 b : Matched) { const FString S = Short(BoneName[b]); TP[b] = Q.RotateVector(TB[S] * Mir) + T; Has[b] = true; TrollBone[b] = TName[S]; }
	const FVector Shift(K.RestPos[HipB].X - TP[HipB].X, K.RestPos[HipB].Y - TP[HipB].Y, 0.f);
	for (int32 b : Matched) TP[b] += Shift;
	const float S = TP[HipB].Z / FMath::Max(K.RestPos[HipB].Z, 1.f);
	// The bones' lengths and places: the troll's, in the knight's bone frames
	for (int32 b = 0; b < N; ++b)
	{
		const int32 p = Parents[b];
		if (p < 0) RefPos[b] = Has[b] ? TP[b] : K.RefPos[b] * S;
		else if (Has[b] && Has[p]) RefPos[b] = K.RestRot[p].UnrotateVector(TP[b] - TP[p]);
		else RefPos[b] = K.RefPos[b] * S;
	}
	// The same clips; the hips' path scaled about the bind pose
	const FVector KH = K.RefPos[HipB], TH = RefPos[HipB];
	for (const TUniquePtr<FClip>& Src : K.ClipStore)
	{
		TUniquePtr<FClip> C = MakeUnique<FClip>(*Src);
		for (FVector& H : C->HipPos) H = TH + (H - KH) * S;
		if (C->Name == TEXT("Walking")) for (FVector& H : C->HipPos) H.Z += 3.9f;   // (Finalize lowers his walk 3.9 cm again; the knight's was already lowered, and scaled above)
		FClip* Raw = C.Get();
		ClipStore.Add(MoveTemp(C));
		Clips.Add(Raw->Name, Raw);
	}
	HurtScale = JeebTune::V().TrollHurtScale;
	// (2026-11-22, owner: "the troll isn't actually holding the club in his hand") His Meshy hand is 50 cm long and hangs about 40 cm
	// below the wrist joint, fingers curled; the knight's fist hole is 12 cm past his wrist, so the club hung from the troll's wrist
	// outside his fingers. The hole is the middle of his curled hand, measured in Blender on Troll_rigged.glb (the right hand's
	// vertices weighted over 0.6 to RightHand, from the RightHand joint, Blender metres). -TrollFist=X_Y_Z (cm, Blender axes) tries another.
	{
		// (2026-12-02, the new upright body of 2026-11-30: "the club is floating", the sack and rock not in his hands. His new hand is shorter
		// and curls forward: the middle of the fist is 29 cm from the wrist, not 40 cm straight down. Measured the same way on the new
		// Troll_rigged.glb; the left hand's mirror matches it to 1 cm. The old body's was -0.021, -0.066, -0.402.)
		FVector Fb(-0.005f, -0.152f, -0.249f);
		Fb *= 100.f;
#if !UE_BUILD_SHIPPING
		FString FS; TArray<FString> FP;
		if (FParse::Value(FCommandLine::Get(), TEXT("TrollFist="), FS) && FS.ParseIntoArray(FP, TEXT("_")) == 3) Fb = FVector(FCString::Atof(*FP[0]), FCString::Atof(*FP[1]), FCString::Atof(*FP[2]));
#endif
		TrollFistR = Q0.RotateVector(Fb);
		// (2026-12-05, owner: "the troll isn't holding the club still"; his picture: a closed fist, the handle beside it, behind and above the
		// knuckles, the pommel at his belly.) The mesh fist is shut; the club's grip point was what was wrong. Found by pictures of the club at
		// ease from the front, side and 3/4 (Tools/troll_fist_try.sh): the handle now runs down into the top of the fist. Rocks and the sack
		// keep TrollFistR. -TrollClubFist=X_Y_Z (cm, the same Blender axes) tries another.
		FVector Cb(-0.5f, 12.8f, 1.9f);
#if !UE_BUILD_SHIPPING
		if (FParse::Value(FCommandLine::Get(), TEXT("TrollClubFist="), FS) && FS.ParseIntoArray(FP, TEXT("_")) == 3) Cb = FVector(FCString::Atof(*FP[0]), FCString::Atof(*FP[1]), FCString::Atof(*FP[2]));
#endif
		TrollClubFist = Q0.RotateVector(Cb);
	}
	Finalize();
	MatchGaitCarriage(*this, Clips.FindRef(TEXT("TrollWalk")), Find(TEXT("Walking")));
	MatchGaitCarriage(*this, Clips.FindRef(TEXT("TrollRun")), Find(TEXT("WeightedRun")));
	bReady = Clips.Contains(TEXT("Rest"));
	UE_LOG(LogTemp, Log, TEXT("JEEBTROLL rig: knight's Blender joints fit his own to %.2f cm; troll %.2fx the knight at the hips, hips %.0f cm up, head top %.0f cm; %d clips, ready %d"),
		Miss, S, TP[HipB].Z, RestPos.Num() > 0 ? RestPos[Bone[Head] != INDEX_NONE ? Bone[Head] : 0].Z : 0.f, Clips.Num(), bReady ? 1 : 0);
}

// ---------------- The troll's own mesh ----------------

// (2026-12-10, owner: "the club's hit boxes must follow the drawn club ... fix that at the source") His drawn joints sit up to 40 cm from the
// rig file's, and only machines that draw him knew where: a dedicated server reached, cleared his arms and placed the club's hit boxes on
// the rig file's joints, so its blows landed 23 to 39 cm from the club players saw. Now the troll mesh's skeleton (bind places, parents, the
// fit to ours, the fingers) is read here on EVERY machine, with no component: TrollAt, TrollPose's fit and the club's grip are the same
// sums everywhere, and the hit boxes ride the club as it is drawn. MakeTrollMesh (players' machines) only adds the mesh that shows it.
void FKnightAnimator::MakeTrollRig()
{
	if (TrollPar.Num()) return;
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/People/SK_Troll.SK_Troll"));
	if (!Asset) { UE_LOG(LogTemp, Error, TEXT("JEEBTROLL no troll mesh (/Game/People/SK_Troll)")); return; }
	const FReferenceSkeleton& R = Asset->GetRefSkeleton();
	const int32 M = R.GetNum();
	TrollRefP = R.GetRefBonePose();
	TrollPar.SetNum(M);
	for (int32 m = 0; m < M; ++m) TrollPar[m] = R.GetParentIndex(m);
	TArray<FTransform> CS;
	CS.SetNum(M);
	for (int32 m = 0; m < M; ++m)
	{
		const int32 p = R.GetParentIndex(m);
		CS[m] = p >= 0 ? R.GetRefBonePose()[m] * CS[p] : R.GetRefBonePose()[m];
	}
	// The mesh's own space (as it was imported) laid on ours: a turn of the axes, a scale and an offset. (2026-11-21, owner: "the troll
	// is facing the wrong direction", "his hand behind his back".) Meshy rigged him back to front: his toe bones and head-front marker
	// point out of his back. Fitted with them, the joints matched only mirrored front to back (a -1 Y scale), which showed his skin
	// back to front: we saw his back as he walked at us, and an arm swung forward looked like it was behind him. Now those three markers
	// are left out of the fit: a plain turn (no mirror, 13 cm mean miss from his own slightly different build) puts his face ahead.
	// (-TrollOldMirror: the old fit, for before and after pictures.)
	auto Build = [&](bool bSwap, TArray<FVector>& OutA, TArray<FVector>& OutB, TArray<int32>& OutFrom)
	{
		OutA.Reset(); OutB.Reset(); OutFrom.Init(INDEX_NONE, M);
		for (int32 b = 0; b < L.TrollBone.Num(); ++b)
		{
			if (L.TrollBone[b].IsEmpty()) continue;
			FString Name = L.TrollBone[b];
			if (bSwap)
			{
				if (Name.Contains(TEXT("Left"))) Name = Name.Replace(TEXT("Left"), TEXT("Right"));
				else if (Name.Contains(TEXT("Right"))) Name = Name.Replace(TEXT("Right"), TEXT("Left"));
			}
			const int32 m = R.FindBoneIndex(FName(*Name));
			if (m == INDEX_NONE) continue;
			OutFrom[m] = b;
			// (2026-12-06: the toes, head-front and head-top are back in the fit: they only pointed backwards because the rig file was laid on us mirrored)
			OutA.Add(CS[m].GetLocation());
			OutB.Add(L.RestPos[b]);
		}
	};
	TArray<FVector> A, B; TArray<int32> From;
	Build(false, A, B, From);
	FQuat Q = FQuat::Identity; float S = 1.f; FVector T = FVector::ZeroVector;
	float Miss = FitAxes(A, B, true, Q, S, T);
	bTrollMirror = false;
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("TrollOldMirror")))   // (test pictures only: the old mirrored fit, before and after)
	{
		for (FVector& P : A) P = MirP(P);
		Miss = FitAxes(A, B, true, Q, S, T);
		bTrollMirror = true;
	}
#endif
	const bool bSwapped = false;
	TrollFrom = From;
	TrollQ = Q;
	TrollRestK.SetNum(M);
	for (int32 m = 0; m < M; ++m) TrollRestK[m] = Q * (bTrollMirror ? MirQ(CS[m].GetRotation()) : CS[m].GetRotation());
	UE_LOG(LogTemp, Log, TEXT("JEEBTROLL mesh: %d bones, %d follow ours; fits our bind pose to %.2f cm at scale %.3f, sides swapped %d, mirrored %d, turn %s"), M, A.Num(), Miss, S, bSwapped ? 1 : 0, bTrollMirror ? 1 : 0, *Q.Rotator().ToCompactString());
	// (2026-12-06, agent trollrig) His finger bones (Tools/troll_fingers.py: per hand a thumb and the four fingers as one, two bones and a
	// tip each, under the hand): each curls about the axis its own chain already bends round (finger: base to middle to tip; thumb: toward
	// the fingers' middle), so a positive turn closes the hand whatever the mesh's axes are. TrollPose turns them by the hand's FistW.
	TrollCurlAxis.Init(FVector::ZeroVector, M);
	TrollCurlHand.Init(-1, M);
	{
		int32 NCurl = 0;
		for (int32 h = 0; h < 2; ++h)
		{
			const FString Sd = h ? TEXT("Left") : TEXT("Right");
			auto At = [&](const TCHAR* K, int32 i) { return R.FindBoneIndex(FName(*FString::Printf(TEXT("%sHand%s%d"), *Sd, K, i))); };
			const int32 F1 = At(TEXT("Fingers"), 1), F2 = At(TEXT("Fingers"), 2), F3 = At(TEXT("Fingers"), 3), T1 = At(TEXT("Thumb"), 1), T2 = At(TEXT("Thumb"), 2), T3 = At(TEXT("Thumb"), 3);
			if (F1 == INDEX_NONE || F2 == INDEX_NONE || F3 == INDEX_NONE || T1 == INDEX_NONE || T2 == INDEX_NONE || T3 == INDEX_NONE) continue;
			auto P = [&](int32 m) { return CS[m].GetLocation(); };
			const FVector AxF = FVector::CrossProduct(P(F2) - P(F1), P(F3) - P(F2)).GetSafeNormal();
			const FVector AxT = FVector::CrossProduct(P(T2) - P(T1), P(F2) - P(T1)).GetSafeNormal();
			TrollHandM[h] = R.FindBoneIndex(FName(*(Sd + TEXT("Hand"))));
			if (R.GetParentIndex(F1) != TrollHandM[h] || R.GetParentIndex(T1) != TrollHandM[h]) TrollHandM[h] = INDEX_NONE;   // (the fit needs both chains straight under the hand)
			TrollFingM[h][0] = F1; TrollFingM[h][1] = F2; TrollFingM[h][2] = F3; TrollThumbM[h][0] = T1; TrollThumbM[h][1] = T2; TrollThumbM[h][2] = T3;
			for (int32 m : { F1, F2 }) { TrollCurlAxis[m] = CS[m].GetRotation().Inverse().RotateVector(AxF); TrollCurlHand[m] = int8(h); ++NCurl; }
			for (int32 m : { T1, T2 }) { TrollCurlAxis[m] = CS[m].GetRotation().Inverse().RotateVector(AxT); TrollCurlHand[m] = int8(h + 2); ++NCurl; }
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBTROLL fingers: %d curling bones"), NCurl);
	}
	TrollRel = FTransform(Q, T, FVector(S, bTrollMirror ? -S : S, S));
#if !UE_BUILD_SHIPPING
	bTrollOldSwing = FParse::Param(FCommandLine::Get(), TEXT("TrollOldSwing"));
	bTrollKnightSwing = FParse::Param(FCommandLine::Get(), TEXT("TrollKnightSwing"));
#endif
}

void FKnightAnimator::MakeTrollMesh(AActor* Owner)
{
	MakeTrollRig();
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/People/SK_Troll.SK_Troll"));
	if (!Asset || !Comp || !TrollPar.Num()) return;
	TrollComp = NewObject<UPoseableMeshComponent>(Owner);
	TrollComp->SetupAttachment(Comp);
	TrollComp->SetRelativeTransform(TrollRel);
	TrollComp->SetSkinnedAssetAndUpdate(Asset);
	TrollComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TrollComp->SetBoundsScale(2.5f);
	TrollComp->RegisterComponent();
	Comp->SetVisibility(false, false);   // (the knight's mesh keeps the pose for whatever reads it; only the troll is drawn)
	// (2026-11-21, owner: "a lot of weird smearing in the troll when he moves and swings".) A poseable mesh also rebuilds its bones in
	// its own tick whenever it was seen lately. The troll's mesh ticked after the pawn: TrollPose built this frame's pose, then the
	// mesh's own tick built the same pose a second time, which overwrote the remembered last-frame pose. His bones then wrote no
	// motion (the velocity buffer showed his limbs still while they swung; the club, a separate mesh, was fine), so TSR blended old
	// frames of his body in as ghosts. The pawn now always ticks after his mesh: the mesh's own rebuild comes first, from last frame's
	// pose, and ours is the last word, so the last-frame pose survives for the motion vectors. (The knight's mesh happened to tick
	// first already.) -TrollOldTick (test builds) leaves the old order for before/after films.
	bool bOldTick = false;
#if !UE_BUILD_SHIPPING
	bOldTick = FParse::Param(FCommandLine::Get(), TEXT("TrollOldTick"));
#endif
	if (!bOldTick) Owner->AddTickPrerequisiteComponent(TrollComp);
}

// The knight's sword cuts on the troll (2026-11-22): his belly is far bigger than the knight's and the club is 125 cm, so where a cut's
// follow-through brings the club across his front, the right hand is pushed straight out from his middle until every point along the
// club lies outside a round belly (an upright cylinder about his middle, live: jeeb.Troll.Belly). The hand keeps its turn, so the club's
// angle and the cut's path are the knight's. A pure function of the pose: the server's hit boxes (on the blade bone) see the same.
static TAutoConsoleVariable<FString> CVarTrollBelly(TEXT("jeeb.Troll.Belly"), TEXT("40_14"),
	TEXT("The troll's belly the club keeps clear of in his cuts: Radius_Forward (cm; an upright cylinder, centred that far ahead of his spine). 0_0: off."), ECVF_Default);

void FKnightAnimator::TrollClubClear(FPose& B)
{
	float Rad = 40.f, Fwd = 14.f;
	{
		TArray<FString> P;
		if (CVarTrollBelly.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 2) { Rad = FCString::Atof(*P[0]); Fwd = FCString::Atof(*P[1]); }
	}
	// (motion review 2026-11-22: his long arms and 50 cm hand took the knight's cut down to his hip and the club into the floor) the fist is
	// first lifted until it is no lower than his hips and the whole club clears the floor by 35 cm
	{
		FQuat HR;
		const FVector Hand = BonePos(B, RHand, &HR);
		const FVector Grip = Hand + HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollClubFist));
		const FVector Dir = HR.RotateVector(L.BladeInHand).GetSafeNormal();
		const float Floor = float(FMath::Min(BonePos(B, LToe).Z, BonePos(B, RToe).Z)) + 35.f;
		float Lift = FMath::Max(0.f, float(BonePos(B, Hips).Z) - float(Grip.Z));
		for (float s = 0.f; s <= 110.f; s += 10.f) Lift = FMath::Max(Lift, Floor - float((Grip + Dir * s).Z));
		if (Lift > 0.5f)
		{
			L.ReachTo(B, RArm, RFore, RHand, Hand + FVector(0.f, 0.f, Lift), FVector(-0.8f, -0.3f, -0.6f));
			FQuat Now;
			BonePos(B, RHand, &Now);
			TurnInMesh(B, RHand, HR * Now.Inverse());
		}
	}
	// (2026-12-02, review of the new body: the club passed through his head and right shoulder in the overhead blow) the club is kept out of
	// a ball round his head and one round his right shoulder: where any point along it (past the fist) is inside, the hand is pushed straight
	// out sideways from that ball's middle, keeping its turn, so the club passes beside him. A pure function of the pose, as above.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FQuat HR;
		const FVector Hand = BonePos(B, RHand, &HR);
		const FVector Grip = Hand + HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollClubFist));
		const FVector Dir = HR.RotateVector(L.BladeInHand).GetSafeNormal();
		const FVector Balls[2] = { BonePos(B, Head) + FVector(0.f, 0.f, 8.f), BonePos(B, RArm) };
		const float BallR[2] = { 40.f, 26.f };   // (2026-12-05 review: 32 let the club cover his face in the wind-up)
		FVector Push = FVector::ZeroVector;
		for (float s = 20.f; s <= 125.f; s += 5.f)
		{
			const FVector Pt = Grip + Dir * s;
			for (int32 i = 0; i < 2; ++i)
			{
				const FVector D3 = Pt - Balls[i];
				if (D3.SizeSquared() >= BallR[i] * BallR[i]) continue;
				FVector D(D3.X, D3.Y, 0.f);
				if (D.SizeSquared() < 1.f) D = FVector(-1.f, 0.f, 0.f);   // (straight over the middle: out to his right)
				D = D.GetSafeNormal();
				const float Need = FMath::Sqrt(FMath::Max(BallR[i] * BallR[i] - float(D3.Z * D3.Z), 0.f)) - float(FVector(D3.X, D3.Y, 0.f).Size());
				if (Need > Push.Size()) Push = D * Need;
			}
		}
		if (Push.IsNearlyZero(0.5f)) break;
		L.ReachTo(B, RArm, RFore, RHand, Hand + Push, FVector(-0.8f, -0.3f, -0.6f));
		FQuat Now;
		BonePos(B, RHand, &Now);
		TurnInMesh(B, RHand, HR * Now.Inverse());
	}
	if (Rad <= 1.f) return;
	const FVector Mid = BonePos(B, Spine1) + FVector(0.f, Fwd, 0.f);
	const float Lo = float(BonePos(B, Hips).Z) - 45.f, Hi = float(BonePos(B, Spine2).Z) + 10.f;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		FQuat HR;
		const FVector Hand = BonePos(B, RHand, &HR);
		const FVector Grip = Hand + HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollClubFist));   // (the fist's hole)
		const FVector Dir = HR.RotateVector(L.BladeInHand).GetSafeNormal();
		FVector Push = FVector::ZeroVector;
		for (float s = -15.f; s <= 100.f; s += 5.f)
		{
			const FVector Pt = Grip + Dir * s;
			if (Pt.Z < Lo || Pt.Z > Hi) continue;
			FVector D(Pt.X - Mid.X, Pt.Y - Mid.Y, 0.f);
			const float Dist = float(D.Size());
			if (Dist >= Rad) continue;
			if (Dist < 1.f) D = FVector(0.f, 1.f, 0.f); else D /= Dist;
			const FVector Need = D * (Rad - Dist);
			if (Need.SizeSquared() > Push.SizeSquared()) Push = Need;
		}
		if (Push.IsNearlyZero(0.5f)) return;
		L.ReachTo(B, RArm, RFore, RHand, Hand + Push, FVector(-0.8f, -0.3f, -0.6f));
		FQuat Now;
		BonePos(B, RHand, &Now);
		TurnInMesh(B, RHand, HR * Now.Inverse());   // (the club keeps its angle)
	}
}

// The troll's own shadow on himself (2026-11-21, owner: his body "isn't crisp"): the soft-shadow filter (PCSS) scatters its samples per
// pixel and leans on TSR history; on his big matte body the wide penumbra of his head and arms on his shoulders and back showed as a moving
// stipple whenever he moved. A per-object (inset) shadow map is drawn at a much finer resolution, so the same kernel covers a far narrower
// penumbra on him. 0 = the plain whole-scene shadow as before. Live; looks only.
static TAutoConsoleVariable<int32> CVarTrollInset(TEXT("jeeb.Troll.InsetShadow"), 1,
	TEXT("1: the troll casts a per-object (inset) shadow, finer on himself, so no soft-shadow stipple on his body; 0: the whole-scene shadow as before."), ECVF_Default);

// (2026-12-06) How far his finger bones turn from the sculpted half-curl: open with an empty hand, shut round a grip (degrees per joint;
// the thumb a share of it). Looks only: the server has no drawn troll.
static TAutoConsoleVariable<float> CVarTrollFingerOpen(TEXT("jeeb.Troll.FingerOpen"), 15.f, TEXT("Troll fingers: degrees each joint opens past the sculpted curl with an empty hand."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollFingerShut(TEXT("jeeb.Troll.FingerShut"), 28.f, TEXT("Troll fingers: degrees each joint closes past the sculpted curl round a grip."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollThumbShare(TEXT("jeeb.Troll.ThumbShare"), 0.5f, TEXT("Troll fingers: the thumb's turn as a share of the fingers'."), ECVF_Default);

// (2026-12-09, owner, a repeat: "club handle still not in the troll's hand", "the rock isn't in the troll's hand") The fit of what he holds
// to his real, drawn finger bones (see FTrollGrip, KnightAnimator.h). Every earlier try placed the thing at a fixed offset from a hand bone,
// found by pictures; the club was not even on his drawn hand (jeeb.Grip.Auto was off: it sat on the rig file's fist, up to 40 cm away).
static TAutoConsoleVariable<int32> CVarTrollGripFit(TEXT("jeeb.Troll.GripFit"), 1,
	TEXT("1: the troll's club, rock and sack sit in the pocket of his drawn fingers, the fingers curled to their size and the hand turned along the handle (2026-12-09). 0: the old fixed offsets."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollFingerIn(TEXT("jeeb.Troll.FingerIn"), 5.f,
	TEXT("Troll grip fit: cm from his finger bones' line to the fingers' inner skin (measured in Blender: median 3.6, 75% 5.2, 90% 6.2)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollThumbIn(TEXT("jeeb.Troll.ThumbIn"), 3.5f, TEXT("Troll grip fit: cm from his thumb's tip joint to its inner skin."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollGripTurn(TEXT("jeeb.Troll.GripTurn"), 120.f, TEXT("Troll grip fit: the most his hand may turn at the wrist to lie along a handle (degrees; the sack hand is free)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarTrollSackAxis(TEXT("jeeb.Troll.SackAxis"), TEXT("0_0.55_0.83"), TEXT("Troll grip fit: the way the thumb side of his sack fist points (mesh: his left, ahead, up)."), ECVF_Default);

namespace
{
	bool TrollCircle(const FVector& A, const FVector& B, const FVector& C, FVector& OutC, float& OutR)
	{
		const FVector ab = B - A, ac = C - A, n = FVector::CrossProduct(ab, ac);
		const double n2 = n.SizeSquared();
		if (n2 < 1e-6) return false;
		OutC = A + (FVector::CrossProduct(n, ab) * ac.SizeSquared() + FVector::CrossProduct(ac, n) * ab.SizeSquared()) / (2.0 * n2);
		OutR = float(FVector::Dist(OutC, A));
		return true;
	}
}

static TAutoConsoleVariable<FString> CVarTrollPocketOut(TEXT("jeeb.Troll.PocketOut"), TEXT("0_10_0"),
	TEXT("The troll's held things moved out of the middle of his fingers' pocket straight off his palm: Handle_Ball_Neck (cm)."), ECVF_Default);

void FKnightAnimator::TrollPose(const FInput& In, float Dt, bool bDraw)
{
	// (2026-12-10: the sums run on every machine, drawn or not, so the pocket of his fingers, which the club and its hit boxes ride, is the same
	// on a server with no mesh; only writing the bones into the mesh waits for somebody to see him)
	const int32 M = TrollPar.Num(), N = Parents.Num();
	if (!M || TrollFrom.Num() != M) { TrollGrip[0].bOk = TrollGrip[1].bOk = false; return; }
	TArray<FTransform>* Bones = bDraw && TrollComp && TrollComp->BoneSpaceTransforms.Num() == M ? &TrollComp->BoneSpaceTransforms : nullptr;
	TArray<FQuat, TInlineAllocator<32>> W;
	W.SetNum(N);
	for (int32 b = 0; b < N; ++b) W[b] = Parents[b] >= 0 ? W[Parents[b]] * Final.Rot[b] : Final.Rot[b];
	// ---- the grip fit: what each hand holds, how thick it is and which way its handle runs (mesh space)
	const TArray<FTransform>& RefP = TrollRefP;
	const float RelS = FMath::Max(float(FMath::Abs(TrollRel.GetScale3D().X)), 0.01f);
	uint8 FitType[2] = { 0, 0 }; float FitR[2] = { 0.f, 0.f }; FVector FitAxis[2] = { FVector::ZeroVector, FVector::ZeroVector };
	if (CVarTrollGripFit.GetValueOnGameThread() != 0 && !bTrollMirror)
	{
		const auto& Tn = JeebTune::V();
		if (In.bRockSack)
		{
			static const JeebGrip::FGrip* Sack = JeebGrip::Find(TEXT("RockSack"));
			static const JeebGrip::FGrip* Rock = JeebGrip::Find(TEXT("TrollRock"));
			FitType[1] = 3; FitR[1] = (Sack ? Sack->Radius : 3.f) * FMath::Clamp(Tn.RockSackScale, 0.3f, 4.f);
			FitAxis[1] = FVector(0.f, 0.55f, 0.83f);
			TArray<FString> Pr;
			if (CVarTrollSackAxis.GetValueOnGameThread().ParseIntoArray(Pr, TEXT("_")) == 3) FitAxis[1] = FVector(FCString::Atof(*Pr[0]), FCString::Atof(*Pr[1]), FCString::Atof(*Pr[2]));
			FitAxis[1] = FitAxis[1].GetSafeNormal();
			if (In.RockMode != 2 && !In.bDrinking) { FitType[0] = 2; FitR[0] = (Rock ? Rock->Radius : 5.9f) * FMath::Clamp(Tn.RockHandScale, 0.3f, 4.f); }
		}
		else if (!In.Stowed() && !In.bSitting && !In.bDrinking && JeebItems::IsWeaponKind(In.Kind) && !JeebItems::IsDrawnBow(In.Kind))
		{
			const JeebGrip::FGrip* G = JeebGrip::ForKind(In.Kind, true);
			TrollHeldKind = In.Kind;
			TrollHeldScale = JeebItems::IsClubKind(In.Kind) ? FMath::Clamp(Tn.TrollClubScale, 0.5f, 3.f) : FMath::Clamp(Tn.TrollWeaponScale, 0.5f, 3.f) * (In.Kind == JeebItems::K_Dagger ? 1.6f : 1.f);
			FitType[0] = 1; FitR[0] = (G ? G->Radius : 2.4f) * TrollHeldScale;
			FitAxis[0] = W[Bone[RHand]].RotateVector(L.BladeInHand).GetSafeNormal();
		}
	}
	// the fingers' and the thumb's joints in the hand bone's own frame, each joint curled Deg past the sculpted curl
	auto Chain = [&](const int32* Idx, float Deg, FVector* P)
	{
		const float Rad = FMath::DegreesToRadians(Deg);
		const FQuat Q1 = RefP[Idx[0]].GetRotation() * FQuat(TrollCurlAxis[Idx[0]], Rad);
		P[0] = RefP[Idx[0]].GetLocation();
		P[1] = P[0] + Q1.RotateVector(RefP[Idx[1]].GetLocation());
		const FQuat Q2 = Q1 * RefP[Idx[1]].GetRotation() * FQuat(TrollCurlAxis[Idx[1]], Rad);
		P[2] = P[1] + Q2.RotateVector(RefP[Idx[2]].GetLocation());
	};
	float FitWs[2] = { 0.f, 0.f }; FVector ThumbSideL[2] = { FVector::ZeroVector, FVector::ZeroVector };
	for (int32 h = 0; h < 2; ++h)
	{
		TrollGrip[h].bOk = false;
		const bool bCan = TrollHandM[h] != INDEX_NONE;
		TrollFitW[h] = FMath::FInterpConstantTo(TrollFitW[h], bCan && FitType[h] ? 1.f : 0.f, Dt, 1.f / 0.15f);
		if (bCan && FitType[h]) { TrollFitType[h] = FitType[h]; TrollGrip[h].Want = FitR[h]; }
		if (!bCan || TrollFitW[h] <= 0.f) continue;
		FitWs[h] = FMath::SmoothStep(0.f, 1.f, TrollFitW[h]);
		FVector P0[3], T0[3];
		Chain(TrollFingM[h], 0.f, P0); Chain(TrollThumbM[h], 0.f, T0);
		const FVector N0 = FVector::CrossProduct(P0[1] - P0[0], P0[2] - P0[1]).GetSafeNormal();
		ThumbSideL[h] = FVector::DotProduct(N0, T0[0] - P0[0]) >= 0.f ? N0 : -N0;
		if (!FitType[h]) continue;   // (easing out: the curl solved for what he held is kept)
		const float Want = FitR[h] / RelS + CVarTrollFingerIn.GetValueOnGameThread();
		const float Key = Want * 8.f + FitType[h] + CVarTrollThumbIn.GetValueOnGameThread() * 0.001f;
		if (TrollFitKey[h] != Key)
		{
			TrollFitKey[h] = Key;
			float Best = 1e9f; TrollFitDeg[h] = 0.f;
			FVector P[3], C = FVector::ZeroVector; float Rc = 0.f;
			for (float Deg = -45.f; Deg <= 85.f; Deg += 0.5f)
			{
				Chain(TrollFingM[h], Deg, P);
				if (FVector::DotProduct(FVector::CrossProduct(P[1] - P[0], P[2] - P[1]), N0) <= 0.f || !TrollCircle(P[0], P[1], P[2], C, Rc)) continue;
				if (FMath::Abs(Rc - Want) < Best) { Best = FMath::Abs(Rc - Want); TrollFitDeg[h] = Deg; }
			}
			Chain(TrollFingM[h], TrollFitDeg[h], P);
			TrollCircle(P[0], P[1], P[2], C, Rc);
			// the thumb closes until its tip is on the thing too (a handle or neck: off its line; the ball: off its middle)
			const float WantT = FitR[h] / RelS + CVarTrollThumbIn.GetValueOnGameThread();
			Best = 1e9f; TrollFitThumb[h] = 0.f;
			for (float Deg = -35.f; Deg <= 60.f; Deg += 0.5f)
			{
				FVector T[3];
				Chain(TrollThumbM[h], Deg, T);
				// (2026-12-10: the nearest of the thumb's middle joint, tip and the bone between them, not the tip alone: the tip could sit on the
				// thing while the thumb's middle went through it)
				float Off = 1e9f;
				for (const FVector& Pt : { T[1], (T[1] + T[2]) * 0.5f, T[2] })
				{
					const FVector D = Pt - C;
					Off = FMath::Min(Off, FitType[h] == 2 ? float(D.Size()) : float((D - N0 * FVector::DotProduct(D, N0)).Size()));
				}
				if (FMath::Abs(Off - WantT) < Best) { Best = FMath::Abs(Off - WantT); TrollFitThumb[h] = Deg; }
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBFIST fit %s type %d: thing radius %.1f cm, fingers' circle wanted %.1f got %.1f at curl %.1f deg (sculpted 0), thumb %.1f deg"),
				h ? TEXT("left") : TEXT("right"), int32(FitType[h]), FitR[h], Want, Rc, TrollFitDeg[h], TrollFitThumb[h]);
		}
	}
	const FQuat QInv = TrollQ.Inverse();
	const FTransform& Rel = TrollRel;
	auto MirIf = [this](const FQuat& Q) { return bTrollMirror ? MirQ(Q) : Q; };
	TArray<FTransform, TInlineAllocator<64>> CT;
	CT.SetNum(M);
	for (int32 m = 0; m < M; ++m)
	{
		const int32 p = TrollPar[m];
		const FTransform& Ref = TrollRefP[m];
		const int32 b = TrollFrom[m];
		FQuat Rot = b != INDEX_NONE ? MirIf((QInv * (W[b] * L.RestRot[b].Inverse() * TrollRestK[m])).GetNormalized()) : (p >= 0 ? CT[p].GetRotation() * Ref.GetRotation() : Ref.GetRotation());
		if (b == INDEX_NONE && TrollCurlHand.IsValidIndex(m) && TrollCurlHand[m] >= 0)   // (a finger or thumb: curled by its hand's fist weight)
		{
			const int32 h = TrollCurlHand[m] & 1;
			const float Wf = FMath::SmoothStep(0.f, 1.f, FistW[h]);
			float Deg = FMath::Lerp(-CVarTrollFingerOpen.GetValueOnGameThread(), CVarTrollFingerShut.GetValueOnGameThread(), Wf);
			if (TrollCurlHand[m] >= 2) Deg *= CVarTrollThumbShare.GetValueOnGameThread();
			if (FitWs[h] > 0.f) Deg = FMath::Lerp(Deg, TrollCurlHand[m] >= 2 ? TrollFitThumb[h] : TrollFitDeg[h], FitWs[h]);   // (the fit: curled to what he holds)
			Rot = (Rot * FQuat(TrollCurlAxis[m], FMath::DegreesToRadians(Deg))).GetNormalized();
		}
		for (int32 h = 0; h < 2; ++h)   // (the fit: the hand turned at the wrist so the fingers' curl axis, thumb side, lies along the handle)
			if (m == TrollHandM[h] && FitWs[h] > 0.f && (TrollFitType[h] == 1 || TrollFitType[h] == 3) && !FitAxis[h].IsNearlyZero())
			{
				const FVector Now = Rot.RotateVector(ThumbSideL[h]), WantC = Rel.GetRotation().UnrotateVector(FitAxis[h]);
				FVector Ax; double Ang = 0.0;
				FQuat::FindBetweenNormals(Now, WantC).ToAxisAndAngle(Ax, Ang);
				TrollGrip[h].Turn = float(FMath::RadiansToDegrees(Ang));
				const float Max = TrollFitType[h] == 3 ? 180.f : FMath::Clamp(CVarTrollGripTurn.GetValueOnGameThread(), 0.f, 180.f);
				const FQuat Turn(Ax, FMath::Min(float(Ang), FMath::DegreesToRadians(Max)) * FitWs[h]);
				// (measured, not eyeballed: how much of that turn is a roll about his forearm, which a wrist does freely, and how much bends the wrist)
				if (p >= 0)
				{
					const FVector Fore = (CT[p].TransformPosition(Ref.GetLocation()) - CT[p].GetLocation()).GetSafeNormal();
					FQuat Sw, Tw;
					Turn.ToSwingTwist(Fore, Sw, Tw);
					TrollGrip[h].Bend = float(FMath::RadiansToDegrees(Sw.GetAngle())); TrollGrip[h].Roll = float(FMath::RadiansToDegrees(Tw.GetAngle()));
					if (TrollGrip[h].Bend > 180.f) TrollGrip[h].Bend = 360.f - TrollGrip[h].Bend;
					if (TrollGrip[h].Roll > 180.f) TrollGrip[h].Roll = 360.f - TrollGrip[h].Roll;
				}
				Rot = (Turn * Rot).GetNormalized();
			}
		const FVector Pos = (b != INDEX_NONE && b == Bone[Hips]) ? Rel.InverseTransformPosition(Final.Hip) : (p >= 0 ? CT[p].TransformPosition(Ref.GetLocation()) : Ref.GetLocation());
		CT[m] = FTransform(Rot, Pos);
		if (!Bones) continue;
		const FTransform Local = p >= 0 ? CT[m].GetRelativeTransform(CT[p]) : CT[m];
		(*Bones)[m].SetRotation(Local.GetRotation());
		(*Bones)[m].SetTranslation(Local.GetLocation());
		(*Bones)[m].SetScale3D(FVector::OneVector);
	}
	for (int32 h = 0; h < 2; ++h)   // (the fit: where the pocket of his fingers is now, for whatever is put in it)
	{
		if (FitWs[h] <= 0.f || !FitType[h]) continue;
		FVector P[3], C; float Rc;
		const float Wf = FMath::SmoothStep(0.f, 1.f, FistW[h]);
		const float Deg = FMath::Lerp(FMath::Lerp(-CVarTrollFingerOpen.GetValueOnGameThread(), CVarTrollFingerShut.GetValueOnGameThread(), Wf), TrollFitDeg[h], FitWs[h]);
		Chain(TrollFingM[h], Deg, P);
		if (!TrollCircle(P[0], P[1], P[2], C, Rc)) continue;
		{
			// (the thing sits a little out of the pocket's middle, away from the palm: measured, the heel of his palm and thumb's root were 4 to 6 cm inside it)
			float Out[3] = { 0.f, 0.f, 0.f }; TArray<FString> Pr;
			if (CVarTrollPocketOut.GetValueOnGameThread().ParseIntoArray(Pr, TEXT("_")) == 3) for (int32 i = 0; i < 3; ++i) Out[i] = FCString::Atof(*Pr[i]);
			const FVector Palm = P[0].GetSafeNormal();   // (the palm runs from the wrist, the hand bone's own place, to the knuckles)
			FVector D = C - Palm * FVector::DotProduct(C, Palm); D -= ThumbSideL[h] * FVector::DotProduct(D, ThumbSideL[h]);
			C += D.GetSafeNormal() * (Out[FMath::Clamp(int32(FitType[h]) - 1, 0, 2)] / RelS);
		}
		const FTransform& H = CT[TrollHandM[h]];
		FTrollGrip& G = TrollGrip[h];
		G.bOk = true; G.Type = FitType[h]; G.Curl = Deg; G.R = Rc * RelS;
		G.C = Rel.TransformPosition(H.TransformPosition(C));
		G.Axis = Rel.GetRotation().RotateVector(H.GetRotation().RotateVector(ThumbSideL[h]));
		G.Wrist = Rel.TransformPosition(H.GetLocation());
	}
	if (!Bones) return;
	TrollComp->MarkRefreshTransformDirty();
	TrollComp->RefreshBoneTransforms();
	const bool bInset = CVarTrollInset.GetValueOnGameThread() != 0;
	if (TrollComp->bCastInsetShadow != bInset) TrollComp->SetCastInsetShadow(bInset);
	if (WornTiers[Piece_Chest] >= 0 && WornStyles[Piece_Chest] == JeebItems::AS_Troll && TrollArmourMid[Piece_Chest] && TrollChestLookChanged()) WearTroll(Piece_Chest, WornTiers[Piece_Chest]);   // (live: jeeb.Troll.ChestLook)
}

// The troll's charged jump in the air (review 2026-11-19: he went straight from the crouch into the tuck). First a take-off stretch:
// the legs pushed out straight under and a little behind him, the arms swung up and forward; then over about a quarter second the
// stretch eases into the tuck (the knees drawn up, more for a bigger charge); the landing is the usual knee give. Returns the tuck share
// for the FallLand overlay. (mesh space: +X his left, +Y ahead, +Z up)
float FKnightAnimator::TrollLeapAir(const FInput& In, FPose& B)
{
	const float T = AirT;
	const float S = FMath::SmoothStep(0.f, 0.06f, T) * (1.f - FMath::SmoothStep(0.16f, 0.38f, T));   // the stretch
	const float Tuck = FMath::SmoothStep(0.16f, 0.42f, T) * (0.4f + 0.3f * FMath::Clamp(In.LeapFly, 0.f, 1.f));
	if (S > 0.005f)
	{
		// legs: the feet straight down from the hips and back, the left a little further (the last to leave the ground)
		const float Leg = float(RefPos[Bone[LLeg]].Size() + RefPos[Bone[LFoot]].Size());
		auto Straight = [&](int32 Up, int32 Mid, int32 End, float Back)
		{
			const FVector Hip = BonePos(B, Up), Now = BonePos(B, End);
			const FVector Want = Hip + FVector(0.f, -Back, -0.96f).GetSafeNormal() * Leg * 0.97f;
			L.ReachTo(B, Up, Mid, End, FMath::Lerp(Now, Want, S), FVector(0.f, 1.f, 0.f));   // (the knee ahead)
		};
		Straight(LUp, LLeg, LFoot, 0.32f);
		Straight(RUp, RLeg, RFoot, 0.12f);
		// arms: swung up and forward from the shoulders, elbows out
		const float Arm = float(RefPos[Bone[LFore]].Size() + RefPos[Bone[LHand]].Size());
		auto Swing = [&](int32 Up, int32 Mid, int32 End, float Side)
		{
			const FVector Sh = BonePos(B, Up), Now = BonePos(B, End);
			const FVector Want = Sh + FVector(0.3f * Side, 0.5f, 0.62f) * Arm;
			L.ReachTo(B, Up, Mid, End, FMath::Lerp(Now, Want, S), FVector(Side, -0.3f, -0.4f));
		};
		Swing(LArm, LFore, LHand, 1.f);
		Swing(RArm, RFore, RHand, -1.f);
		// the chest lifts and opens a little
		TurnInMesh(B, Spine2, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(6.f * S)));   // (about +X, his left: the chest's top goes back)
	}
	return Tuck;
}

// The troll's left punch, in the kick's place and on the kick's timing (Tuning.ini [Kick]): the sword's guard stance underneath, the
// left fist pulled back a little through the wind-up, driven straight out ahead of the left shoulder over the hit frames with the chest
// turning in behind it, held, then brought back to the guard. The hit boxes ride the left fist and forearm (TickHitboxes).
void FKnightAnimator::TrollPunch(const FInput& In, FPose& B, float& OutBlend)
{
	const auto& Tn = JeebTune::V();
	if (const FClip* G = Get(TEXT("Idle_SS"))) { Sample(*G, IdleT, Over, true); Overlay(B, Over, 1.f, 1.f); }
	const float U = In.MoveU, From = Tn.KickActiveFrom, To = Tn.KickActiveTo;
	const float Out = From + 0.35f * (To - From);   // (fully out a third of the way into the hit frames)
	float Ext;   // -1 pulled back, 0 at the guard, 1 the arm out straight
	if (U < From) Ext = -FMath::SmoothStep(0.f, From, U);
	else if (U < Out) Ext = FMath::Lerp(-1.f, 1.f, FMath::SmoothStep(From, Out, U));
	else { const float Hold = Out + 0.15f * (To - Out); Ext = U < Hold ? 1.f : 1.f - FMath::SmoothStep(Hold, 1.f, U); }   // (a moment at full stretch, then eased back: review 2026-11-19, it hung out too long)
	// the chest turns the left shoulder forward with the blow (mesh: +X his left, +Y ahead), back a little in the wind-up
	const float Twist = Ext >= 0.f ? Tn.TrollPunchTwist * Ext : -0.4f * Tn.TrollPunchTwist * -Ext;
	const FQuat Half(FVector::UpVector, FMath::DegreesToRadians(0.5f * Twist));
	TurnInMesh(B, Spine1, Half);
	TurnInMesh(B, Spine2, Half);
	const FVector Sh = BonePos(B, LArm);
	const float Arm = float(RefPos[Bone[LFore]].Size() + RefPos[Bone[LHand]].Size());
	const FVector Guard = Sh + FVector(-0.15f, 0.45f, -0.2f) * Arm;   // (in front of his chest, toward the middle)
	const FVector Back = Sh + FVector(-0.05f, 0.25f, -0.25f) * Arm;
	const FVector Hit = Sh + FVector(-0.15f, Tn.TrollPunchReach, -0.05f) * Arm;
	const FVector Target = Ext >= 0.f ? FMath::Lerp(Guard, Hit, Ext) : FMath::Lerp(Guard, Back, -Ext);
	L.ReachTo(B, LArm, LFore, LHand, Target, FVector(0.6f, -0.3f, -1.f));   // (the elbow out and down)
	OutBlend = 0.08f;
}

// The troll's club blows (owner 2026-11-21: in the sword's swing the club's follow-through crossed his belly). Made from the club's own
// poses instead of the sword's clips, in the same place and on the same timing (Jab1 / Jab2 rows of Tuning.ini: From..To are the hit
// frames, past 1 the still moment after), so the server's hit boxes (they ride the blade bone) and every other machine read the same
// MoveU. Swing 1: an overhead blow from over the right shoulder, down and forward, the club ending low and out beside the right hip.
// Swing 2: a flat sweep from the right side across the front, at arm's length ahead, ending out on the left. Both hands hold the haft:
// the right on the grip, the left a hand's breadth up it. The hand sits at least a little way ahead of or outside his middle through the
// whole blow, so the haft (125 cm) never lies through his belly. Mesh space: +X his left, +Y ahead, +Z up. Hand places are in arm lengths
// from the right shoulder, club directions are unit vectors; Twist is the chest's turn in degrees (+ to the right, right shoulder back).
namespace
{
	struct FClubKey { FVector Hand; FVector Dir; float Twist; };
	static FClubKey LerpKey(const FClubKey& A, const FClubKey& B, float W)
	{
		return { FMath::Lerp(A.Hand, B.Hand, W), FQuat::Slerp(FQuat::FindBetweenNormals(FVector::ForwardVector, A.Dir.GetSafeNormal()), FQuat::FindBetweenNormals(FVector::ForwardVector, B.Dir.GetSafeNormal()), W).RotateVector(FVector::ForwardVector), FMath::Lerp(A.Twist, B.Twist, W) };
	}
}

float FKnightAnimator::TrollClubSwing(const FInput& In, FPose& B, float& OutBlend, bool b2)
{
	const auto& Tn = JeebTune::V();
	if (const FClip* G = Get(TEXT("Idle_SS"))) { Sample(*G, IdleT, Over, true); Overlay(B, Over, 1.f, 1.f); }
	const float U = In.MoveU;
	const float From = b2 ? Tn.Jab2From : Tn.Jab1From, To = b2 ? Tn.Jab2To : Tn.Jab1To;
	const float UEnd = 1.f + (b2 ? Tn.Jab2Pause : Tn.Jab1Pause) / FMath::Max(b2 ? Tn.Jab2Share : Tn.Jab1Share, 0.05f);
	static const FClubKey Rest   = { FVector(-0.25f, 0.45f, -0.05f), FVector(-0.1f, 0.35f, 0.93f), 0.f };
	static const FClubKey Wind1  = { FVector(-0.35f, -0.05f, 0.80f), FVector(-0.2f, -0.75f, 0.62f), 28.f };    // over the right shoulder, the head tipped back
	static const FClubKey Hit1   = { FVector(-0.45f, 0.80f, -0.10f), FVector(-0.2f, 0.80f, -0.58f), -22.f };   // the head down in front, right of centre
	static const FClubKey End1   = { FVector(-1.00f, 0.45f, -0.45f), FVector(-0.80f, 0.45f, -0.40f), -34.f };  // out beside the right hip, head ahead and low, away from him
	static const FClubKey Wind2  = { FVector(-0.95f, 0.50f, 0.10f), FVector(-0.95f, -0.25f, 0.15f), 36.f };    // flat out on his right, the head behind
	static const FClubKey Hit2   = { FVector(-0.05f, 0.90f, 0.05f), FVector(0.90f, 0.40f, -0.05f), -14.f };    // the club across in front of him at arm's length
	static const FClubKey End2   = { FVector(0.70f, 0.60f, 0.05f), FVector(0.95f, 0.15f, -0.20f), -38.f };     // out on his left, ahead of the hip
	const FClubKey& K0 = b2 ? Wind2 : Wind1, &K1 = b2 ? Hit2 : Hit1, &K2 = b2 ? End2 : End1;
	FClubKey Now;
	if (U < From) { const float S = FMath::SmoothStep(0.f, From, U); Now = LerpKey(b2 ? End1 : Rest, K0, S); }
	else if (U < To) { const float F = (U - From) / FMath::Max(To - From, 0.01f); Now = LerpKey(K0, K1, FMath::Pow(F, 1.6f)); }   // (a heavy blow: slow to start, fastest at the hit)
	else { const float S = FMath::Clamp((U - To) / FMath::Max((UEnd - To) * 0.7f, 0.01f), 0.f, 1.f); Now = LerpKey(K1, K2, 1.f - FMath::Square(1.f - S)); }   // (it runs on and stops)
	// the chest
	const FQuat Half(FVector::UpVector, FMath::DegreesToRadians(0.5f * Now.Twist));
	TurnInMesh(B, Spine1, Half);
	TurnInMesh(B, Spine2, Half);
	// the right hand on the grip, then the club turned onto its line, then the left hand up the haft
	const FVector Sh = BonePos(B, RArm);
	const float Arm = float(RefPos[Bone[RFore]].Size() + RefPos[Bone[RHand]].Size());
	L.ReachTo(B, RArm, RFore, RHand, Sh + Now.Hand * Arm, FVector(-0.8f, -0.3f, -0.6f));
	FQuat HandRot;
	BonePos(B, RHand, &HandRot);
	const FVector Cur = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	TurnInMesh(B, RHand, FQuat::FindBetweenNormals(Cur, Now.Dir.GetSafeNormal()));
	FQuat Turned;
	const FVector RHandAt = BonePos(B, RHand, &Turned);
	const FVector Haft = Turned.RotateVector(L.BladeInHand).GetSafeNormal();
	L.ReachTo(B, LArm, LFore, LHand, RHandAt + Haft * (0.12f * Arm + 12.f) + FVector(0.f, 0.f, 0.f), FVector(0.8f, -0.3f, -0.6f));
	OutBlend = 0.12f;
	bTrollHaft = true;   // (both hands on the haft: the left fist closes)
	return 1.f;
}

// The troll's own one-handed blows (2026-11-24, owner: "his club swings need review (natural path, weight, follow-through)"). The knight's
// sword cuts bend the knight at the waist to reach; on the troll's long trunk that doubled him over until his chest was level with the
// floor and the club went round out of sight. These are made for him instead, on the same timing rows (Jab1 / Jab2 in Tuning.ini: From..To
// are the hit frames, past 1 the still moment after), so the server's hit boxes (they ride the blade bone) and every machine read the same
// MoveU. He stands up in both; the weight is in the trunk's coil and the slow start of each blow.
//   Blow 1: the club drawn back over his right shoulder with the chest coiled right, his weight back and the left arm out ahead as a
//           counterweight, then an overhand chop down and in across his middle line to his front left: he steps his weight in (hips
//           forward and down, feet planted), the chest comes through and leans in, the left arm swings back.
//   Blow 2: from there the club is carried up across to the left side of his chest, the chest coiled left, and swept back level across
//           his front at his chest height to end out wide on his right (a backhand), the chest uncoiling right.
// Measured on the still sparring knight (log JEEBTROLLTIP / JEEBDEAL): the club's head reaches 2.2 m (blow 1) and 2.1 m (blow 2) ahead of
// his middle and both blows land on a knight 1.7, 2.0 and 2.4 m off. (The knight's cuts on him carried the whole club 2.3 to 3 m out: they
// reached further but passed clean over a knight 2 m away.)
// The hand goes round the shoulder on an arc (its direction turned, its distance eased), the club is turned onto its line, and
// TrollClubClear then keeps the whole club off his belly and the floor. Hand places are from the right shoulder in arm lengths, club
// directions unit vectors, Twist the chest's turn (+ right shoulder back), Lean + back; mesh space: +X his left, +Y ahead, +Z up.
namespace
{
	struct FOneKey { FVector Hand; FVector Dir; float Twist; float Lean; FVector Left; float Lunge; };   // (Lunge: his hips' share of the step in, -1..1)
	static FVector ArcLerp(const FVector& A, const FVector& B, float W)
	{
		const FQuat Q = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(A.GetSafeNormal(), B.GetSafeNormal()), W);
		return Q.RotateVector(A.GetSafeNormal()) * FMath::Lerp(float(A.Size()), float(B.Size()), W);
	}
	static FOneKey LerpOne(const FOneKey& A, const FOneKey& B, float W)
	{
		return { ArcLerp(A.Hand, B.Hand, W), ArcLerp(A.Dir.GetSafeNormal(), B.Dir.GetSafeNormal(), W), FMath::Lerp(A.Twist, B.Twist, W), FMath::Lerp(A.Lean, B.Lean, W), FMath::Lerp(A.Left, B.Left, W), FMath::Lerp(A.Lunge, B.Lunge, W) };
	}
}

// The blows on an upright base (2026-12-08, the hunch's third approach; two rounds of key numbers and a trunk turned upright over the clip
// left him hunched). Measured (JEEBHUNCH, drawn mesh): the hunch was the Mixamo axe clips' own spine and neck curl (they bend a man over his
// axe) laid over the knight's crouched sword guard, and that guard again after every blow. Now, standing: his own upright rest is the base
// (legs, hips), the clip's trunk, neck and head keep their twists (the coil into the blow) but lose most of their bends, the trunk leans a
// set share of the clip's lean, and the right fist goes back exactly where the old pose put it, turned the same way, so the club runs on the
// same path and the server's hit boxes (they ride the rig's blade bone) see the same reach; where the straighter trunk leaves the fist out of
// reach, his hips step in toward it with the feet planted. A pure function of the pose: every machine draws the same.
static TAutoConsoleVariable<FString> CVarTrollSwingBase(TEXT("jeeb.Troll.SwingBase"), TEXT("1_0.85_12_0.3_45_30_6"),
	TEXT("The troll's blows on an upright base: On (0: as before, the clip's bent trunk over the sword guard, and that guard after a fight)_Straight (share of the clip's trunk, neck and head bends taken out; their twists stay)_MaxLean (degrees the trunk may lean ahead)_LeanShare (share of the clip's own lean kept)_Step (cm at most his hips step in so the fist keeps the club's path)_Stance (cm the left foot stands ahead of the right)_Sink (cm his hips go down)."), ECVF_Default);

namespace
{
	struct FSwingBase { bool bOn = true; float Straight = 0.85f, MaxLean = 12.f, LeanShare = 0.3f, Step = 45.f, Stance = 30.f, Sink = 6.f; };
	static FSwingBase ReadSwingBase()
	{
		FSwingBase S;
		TArray<FString> P;
		CVarTrollSwingBase.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_"));
		if (P.Num() >= 1) S.bOn = FCString::Atof(*P[0]) > 0.f;
		if (P.Num() >= 7)
		{
			S.Straight = FMath::Clamp(FCString::Atof(*P[1]), 0.f, 1.f); S.MaxLean = FCString::Atof(*P[2]); S.LeanShare = FCString::Atof(*P[3]);
			S.Step = FMath::Max(FCString::Atof(*P[4]), 0.f); S.Stance = FCString::Atof(*P[5]); S.Sink = FCString::Atof(*P[6]);
		}
		return S;
	}
}
bool JeebAnim::TrollUprightGuard() { return ReadSwingBase().bOn; }

// The weight into the blow (2026-12-09, review of the upright base: "the impact reads a little more arm-driven and lighter"). Only his body
// moves: the right fist still goes exactly where the old pose had it (TrollSwingUpright's last step), so the club's path, the hit window
// and the server's hit balls are as before. In the wind-up his hips go back over the rear (right) foot and up a little; they drive over the
// front (left) foot ahead of the arm (the hips lead, the club arrives last) and land there at the impact; the knees then give under the
// blow for a moment (a settle: the hips drop and come most of the way back up by the end of the hit window), the rear heel comes up off the
// floor as the weight leaves it, and the head and chest dip with the landing. Over the pause after the blow he eases back toward his stance.
// All pure functions of the blow's progress (U): every machine draws the same.
static TAutoConsoleVariable<FString> CVarTrollSwingWeight(TEXT("jeeb.Troll.SwingWeight"), TEXT("1_8_12_7_0.12_18_5_3_0.7_0.3"),
	TEXT("The troll's weight in his blows: On (0: as 2026-12-08)_Back (cm his hips go back over the rear foot in the wind-up)_Fwd (cm over the front foot at the impact)_Drop (cm the knees give at the impact)_Settle (share of the hit window the give takes to reach its lowest)_Heel (degrees the rear heel lifts)_Nod (degrees the head dips at the impact)_Crunch (degrees the chest dips)_Second (all of it times this for the backhand)_Hold (seconds: the step in and the lunge the fist needed ease back over this instead of springing back the next frame; 0 off)."), ECVF_Default);
namespace
{
	struct FSwingWeight { bool bOn = true; float Back = 8.f, Fwd = 12.f, Drop = 7.f, Settle = 0.12f, Heel = 18.f, Nod = 5.f, Crunch = 3.f, Second = 0.7f, Hold = 0.3f; };
	static FSwingWeight ReadSwingWeight()
	{
		FSwingWeight S;
		TArray<FString> P;
		CVarTrollSwingWeight.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_"));
		if (P.Num() >= 1) S.bOn = FCString::Atof(*P[0]) > 0.f;
		if (P.Num() >= 9)
		{
			S.Back = FCString::Atof(*P[1]); S.Fwd = FCString::Atof(*P[2]); S.Drop = FCString::Atof(*P[3]); S.Settle = FMath::Max(FCString::Atof(*P[4]), 0.02f);
			S.Heel = FCString::Atof(*P[5]); S.Nod = FCString::Atof(*P[6]); S.Crunch = FCString::Atof(*P[7]); S.Second = FCString::Atof(*P[8]);
			if (P.Num() >= 10) S.Hold = FMath::Max(FCString::Atof(*P[9]), 0.f);
		}
		return S;
	}
}

void FKnightAnimator::TrollSwingUpright(FPose& B, const FPose& Before, const FPose& Clip, float U, float From, float To, float UEnd, bool b2)
{
	const FSwingBase S = ReadSwingBase();
	// the weight's curves at this point of the blow: Shift (-1 back over the rear foot .. +1 over the front), Give (0..1, the knees under
	// the impact), HeelW (0..1, the rear heel up)
	FSwingWeight Wt = ReadSwingWeight();
	if (U < 0.f) Wt.bOn = false;
	float Shift = 0.f, Give = 0.f, HeelW = 0.f, LogStep = 0.f, LogDrop = 0.f;
	FQuat HeelQ = FQuat::Identity;
	if (Wt.bOn)
	{
		const float K = b2 ? Wt.Second : 1.f;
		Wt.Back *= K; Wt.Fwd *= K; Wt.Drop *= K; Wt.Heel *= K; Wt.Nod *= K; Wt.Crunch *= K;
		const float Ui = From + 0.7f * (To - From);   // (the impact: TrollSwingOneHand puts the clip's fastest frame here)
		if (U < From) Shift = -FMath::SmoothStep(0.f, From * 0.88f, U);
		else if (U < Ui) Shift = FMath::Lerp(-1.f, 1.f, FMath::SmoothStep(From, From + 0.85f * (Ui - From), U));   // (the hips land just before the club)
		else Shift = 1.f - 0.6f * FMath::SmoothStep(To, UEnd, U);
		const float Pk = Ui + Wt.Settle * (To - From);
		if (U > Ui - 0.04f && U <= Pk) Give = FMath::SmoothStep(Ui - 0.04f, Pk, U);
		else if (U > Pk) Give = 1.f - 0.75f * FMath::SmoothStep(Pk, To + 0.15f, U) - 0.25f * FMath::SmoothStep(To + 0.15f, UEnd, U);
		HeelW = FMath::SmoothStep(From + 0.3f * (Ui - From), Ui, U) * (1.f - FMath::SmoothStep(To, UEnd, U));
	}
	// what the old pose did with the club: the right fist's place and turn, the elbow's side
	FQuat HR0;
	const FVector G0 = BonePos(Before, RHand, &HR0);
	const FVector Hint0 = BonePos(Before, RFore) - (BonePos(Before, RArm) + G0) * 0.5f;
	// the clip's own lean (its hips to the base of its neck; + ahead)
	const FVector D0 = BonePos(Clip, Neck) - BonePos(Clip, Hips);
	const float Pitch0 = FMath::RadiansToDegrees(FMath::Atan2(float(D0.Y), float(D0.Z)));
	// the feet: where his rest stands them (on his drawn mesh), the left ahead and the right back by half the stance each
	FQuat FQ[2];
	FVector F[2] = { TrollAt(B, LFoot) + FVector(0.f, 0.5f * S.Stance, 0.f), TrollAt(B, RFoot) - FVector(0.f, 0.5f * S.Stance, 0.f) };
	BonePos(B, LFoot, &FQ[0]); BonePos(B, RFoot, &FQ[1]);
	const FVector Ball = TrollAt(B, RToe) - FVector(0.f, 0.5f * S.Stance, 0.f);   // (the rear foot's ball: its heel comes up about it)
	// the hips: the old pose's turn about the up axis (the chest's facing into the blow comes from it and the clip's coil), a little down
	{
		auto YawOf = [this](const FQuat& Q) { const FVector Fw = (Q * RefRot[Bone[Hips]].Inverse()).RotateVector(FVector(0.f, 1.f, 0.f)); return FMath::Atan2(float(-Fw.X), float(Fw.Y)); };   // (about +Z: + turns his front toward his right)
		const float Yaw = YawOf(Before.Rot[Bone[Hips]]) - YawOf(B.Rot[Bone[Hips]]);
		B.Rot[Bone[Hips]] = (FQuat(FVector::UpVector, Yaw) * B.Rot[Bone[Hips]]).GetNormalized();
		B.Hip.Z -= S.Sink;
	}
	// the weight: the hips over the rear foot (and up a little) in the wind-up, over the front foot at the impact, down as the knees give;
	// the rear heel up about the ball of the foot as the weight leaves it
	float HeelDeg = 0.f;
	if (Wt.bOn)
	{
		FVector ToFront = F[0] - (F[0] + F[1]) * 0.5f;
		ToFront.Z = 0.f;
		const FVector Dir = (FVector(0.f, 0.6f, 0.f) + 0.4f * ToFront.GetSafeNormal()).GetSafeNormal();
		B.Hip += Dir * (Shift >= 0.f ? Shift * Wt.Fwd : Shift * Wt.Back);
		B.Hip.Z += FMath::Max(-Shift, 0.f) * 0.3f * Wt.Drop - Give * Wt.Drop;
		HeelDeg = HeelW * Wt.Heel;
		if (HeelDeg > 0.1f)
		{
			FVector Side = FVector::CrossProduct(FVector::UpVector, FVector(Ball.X - F[1].X, Ball.Y - F[1].Y, 0.f));
			if (Side.Normalize())
			{
				FQuat Q(Side, FMath::DegreesToRadians(HeelDeg));
				if (FVector(Ball + Q.RotateVector(F[1] - Ball)).Z < F[1].Z) Q = FQuat(Side, -FMath::DegreesToRadians(HeelDeg));
				F[1] = Ball + Q.RotateVector(F[1] - Ball);
				FQ[1] = (Q * FQ[1]).GetNormalized();
				HeelQ = Q;
			}
		}
	}
	// the trunk, neck and head as the clip has them, each bone's bend off his upright bind pose cut by Straight, its twist about its own
	// length (the coil) kept
	for (const int32 E : { Spine, Spine1, Spine2, Neck, Head, LShoulder, LArm, LFore, LHand, RShoulder, RArm, RFore, RHand }) B.Rot[Bone[E]] = Clip.Rot[Bone[E]];
	const int32 Chain[5][2] = { { Spine, Spine1 }, { Spine1, Spine2 }, { Spine2, Neck }, { Neck, Head }, { Head, -1 } };
	for (const auto& C : Chain)
	{
		const int32 i = Bone[C[0]];
		FVector Ax = C[1] >= 0 ? RefPos[Bone[C[1]]] : RefRot[i].Inverse().RotateVector(RefPos[i]);
		if (!Ax.Normalize()) continue;
		const FQuat D = (RefRot[i].Inverse() * B.Rot[i]).GetNormalized();
		const FVector V = FVector(D.X, D.Y, D.Z);
		const FVector P = Ax * FVector::DotProduct(V, Ax);
		FQuat Tw(P.X, P.Y, P.Z, D.W);
		if (Tw.SizeSquared() < 1e-8f) Tw = FQuat::Identity; else Tw.Normalize();
		const FQuat Sw = (D * Tw.Inverse()).GetNormalized();
		B.Rot[i] = (RefRot[i] * FQuat::Slerp(FQuat::Identity, Sw, 1.f - S.Straight) * Tw).GetNormalized();
	}
	// then the lean into the blow: a share of the clip's own, never more than MaxLean ahead (or a third of it back)
	TrollStandTall(B, FMath::Clamp(Pitch0 * S.LeanShare, -S.MaxLean / 3.f, S.MaxLean), 1.f);
	// (the weight: the chest and head dip as the blow lands, + X tips back)
	if (Wt.bOn && Give > 0.001f)
	{
		TurnInMesh(B, Spine2, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Wt.Crunch * Give)));
		TurnInMesh(B, Head, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Wt.Nod * Give)));
	}
	// (the hold, 2026-12-09: measured, the step in below followed the fist frame by frame: 35 cm in and 11 down at the impact, back to 9 and
	// 0 four frames later, a spring back that read light. Now what the hips stepped and sank keeps, easing back over Hold seconds; the fist
	// still goes exactly where it went, and the step below adds whatever is still missing)
	const bool bHold = Wt.bOn && Wt.Hold > 0.f;
	FVector Held = FVector::ZeroVector, StepV = FVector::ZeroVector;
	float HeldDrop = 0.f;
	if (bHold)
	{
		const bool bGoing = TrollHoldFrame != 0 && GFrameCounter - TrollHoldFrame <= 2;
		const float K = bGoing ? FMath::Exp(-FMath::Max(PrevDt, 0.f) / Wt.Hold) : 0.f;
		Held = TrollHoldStep * K; HeldDrop = TrollHoldDrop * K;
		B.Hip += Held;
	}
	// the step in: if the fist can't reach the old grip place from the straighter shoulder, the hips go toward it (level) by what is missing
	const float Arm = float(FVector::Dist(BonePos(B, RArm), BonePos(B, RFore)) + FVector::Dist(BonePos(B, RFore), BonePos(B, RHand))) * 0.985f;
	{
		const FVector Sh = BonePos(B, RArm);
		const FVector D = G0 - Sh;
		FVector Flat(D.X, D.Y, 0.f);
		if (D.Size() > Arm && Flat.Normalize())
		{
			const float Bq = float(FVector::DotProduct(D, Flat)), Cq = float(D.SizeSquared()) - Arm * Arm, Disc = Bq * Bq - Cq;
			const float T = FMath::Clamp(Disc >= 0.f ? Bq - FMath::Sqrt(Disc) : Bq, 0.f, S.Step);
			// After the last live hit frame the arm can fold back. Chasing its
			// follow-through with the whole body made him lunge a second time.
			const float ReachWeight = U < 0.f ? 1.f : 1.f - FMath::SmoothStep(To, 1.f, U);
			StepV = Flat * (T * ReachWeight);
			B.Hip += StepV;
			LogStep = T * ReachWeight;
		}
	}
	// ...and down as far as the further foot needs to stay on the floor (a lunge: the knees bend, the trunk stays up)
	{
		const int32 Us[2] = { LUp, RUp }, Ks[2] = { LLeg, RLeg }, Fs[2] = { LFoot, RFoot };
		float Drop = 0.f;
		for (int32 i = 0; i < 2; ++i)
		{
			const float Leg = 0.97f * float(FVector::Dist(TrollBind[Us[i]], TrollBind[Ks[i]]) + FVector::Dist(TrollBind[Ks[i]], TrollBind[Fs[i]]));
			const FVector D = TrollAt(B, Us[i]) - F[i];
			const float H2 = float(D.X * D.X + D.Y * D.Y);
			if (Leg > 1.f && H2 < Leg * Leg) Drop = FMath::Max(Drop, float(D.Z) - FMath::Sqrt(Leg * Leg - H2));
		}
		Drop = FMath::Clamp(Drop, 0.f, 30.f);
		if (bHold) Drop = FMath::Max(Drop, HeldDrop);
		B.Hip.Z -= Drop;
		LogDrop = Drop;
		if (bHold) { TrollHoldStep = (Held + StepV).GetClampedToMaxSize(S.Step); TrollHoldDrop = Drop; TrollHoldFrame = GFrameCounter; }
	}
	// the feet stay planted: the legs reach for them (on his drawn mesh), the knees bending ahead, the soles keeping their turn
	{
		const int32 Us[2] = { LUp, RUp }, Ks[2] = { LLeg, RLeg }, Fs[2] = { LFoot, RFoot };
		for (int32 i = 0; i < 2; ++i)
		{
			TrollReach(B, Us[i], Ks[i], Fs[i], F[i], FVector(i ? -0.15f : 0.15f, 1.f, 0.f));
			FQuat Q;
			BonePos(B, Fs[i], &Q);
			TurnInMesh(B, Fs[i], FQ[i] * Q.Inverse());
		}
		if (HeelDeg > 0.1f) TurnInMesh(B, RToe, HeelQ.Inverse());   // (the toes stay flat on the floor while the heel is up)
	}
	// the right fist back on the old pose's place and turn: the club on the same path. The elbow is swung round the shoulder-to-fist line
	// (7 tries, 30 degrees apart, at most a quarter turn off the old side, so the elbow never swings up into an odd place) to the straightest wrist, so the last pass's wrist cap (TrollArmsClear) has nothing to bend: the club's
	// line stays the old one. A small preference for the old elbow's side breaks near-ties.
	{
		const FVector Sh = BonePos(B, RArm);
		const FVector Line = (G0 - Sh).GetSafeNormal();
		FVector H0 = Hint0 - Line * FVector::DotProduct(Hint0, Line);
		if (!H0.Normalize()) H0 = FVector(-1.f, 0.f, 0.f);
		FPose Best = B;
		float BestCost = 1e9f;
		for (int32 k = -3; k <= 3; ++k)
		{
			const float Deg = 30.f * k;
			FPose T = B;
			L.ReachTo(T, RArm, RFore, RHand, G0, FQuat(Line, FMath::DegreesToRadians(Deg)).RotateVector(H0));
			FQuat Now;
			const FVector Wr = BonePos(T, RHand, &Now);
			TurnInMesh(T, RHand, HR0 * Now.Inverse());
			const FVector Fore = (Wr - BonePos(T, RFore)).GetSafeNormal();
			const FVector Hand = HR0.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollFistR)).GetSafeNormal();
			const float Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(Fore, Hand)), -1.f, 1.f)));
			const float Cost = FMath::Max(Bend - 30.f, 0.f) + 0.05f * FMath::Abs(Deg);
			if (Cost < BestCost) { BestCost = Cost; Best = T; }
		}
		B = Best;
	}
#if !UE_BUILD_SHIPPING
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));
	if (bLog && U >= 0.f)   // (test runs: the weight and what the reach still needed; Miss: how far the fist ended from the old pose's, the club's path)
	{
		const FVector Mid = (F[0] + F[1]) * 0.5f, Hp = TrollAt(B, Hips);
		UE_LOG(LogTemp, Log, TEXT("JEEBWEIGHT blow %d u %.3f shift %.2f give %.2f heel %.1f step %.1f drop %.1f hipZ %.1f hipAhead %.1f overFront %.2f miss %.1f w %d"),
			b2 ? 2 : 1, U, Shift, Give, HeelDeg, LogStep, LogDrop, float(B.Hip.Z), float(Hp.Y - Mid.Y), float(FVector::DotProduct(FVector(Hp.X - F[1].X, Hp.Y - F[1].Y, 0.f), FVector(F[0].X - F[1].X, F[0].Y - F[1].Y, 0.f)) / FMath::Max(float(FVector(F[0].X - F[1].X, F[0].Y - F[1].Y, 0.f).SizeSquared()), 1.f)),
			float(FVector::Dist(BonePos(B, RHand), G0)), Wt.bOn ? 1 : 0);
	}
#endif
}

// (test pictures, -JeebShot) His hunch in numbers, on his drawn mesh (our mesh space: +Y ahead, +Z up): Lean the hips-to-neck line's angle
// ahead of upright, Upper the chest-to-neck line's, NeckA the neck-to-head line's (a head hung forward of the hump reads high here), HeadOverSh
// how far his head joint stands above his shoulder joints (the hump), and where the club's head is (the rig's: what the hit boxes ride).
void FKnightAnimator::TrollHunchLog(const FInput& In)
{
	const bool bSwing = StateKey == 30 || StateKey == 31;
	static int32 Skip = 0;
	if (!bSwing && (++Skip % 30) != 0) return;
	const FVector Hp = TrollAt(Final, Hips), Ch = TrollAt(Final, Spine2), Nk = TrollAt(Final, Neck), Hd = TrollAt(Final, Head), LS = TrollAt(Final, LArm), RS = TrollAt(Final, RArm);
	auto Ahead = [](const FVector& D) { return FMath::RadiansToDegrees(FMath::Atan2(float(D.Y), float(D.Z))); };
	FQuat HR;
	const FVector Hand = BonePos(Final, RHand, &HR);
	const FVector Grip = Hand + HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollClubFist));
	const FVector Tip = Grip + HR.RotateVector(L.BladeInHand).GetSafeNormal() * 110.f;
	const FVector RigD = BonePos(Final, Neck) - BonePos(Final, Hips);
	UE_LOG(LogTemp, Log, TEXT("JEEBHUNCH key %d u %.3f lean %.1f upper %.1f neck %.1f headZ %.1f headOverSh %.1f headAhead %.1f hipZ %.1f rigLean %.1f tip %.1f/%.1f/%.1f base %d"),
		StateKey, In.MoveU, Ahead(Nk - Hp), Ahead(Nk - Ch), Ahead(Hd - Nk), float(Hd.Z), float(Hd.Z - 0.5f * (LS.Z + RS.Z)), float(Hd.Y - Hp.Y), float(Final.Hip.Z),
		Ahead(RigD), float(Tip.X), float(Tip.Y), float(Tip.Z), ReadSwingBase().bOn ? 1 : 0);
}

void FKnightAnimator::TrollSwingOneHand(const FInput& In, FPose& B, float& OutBlend, bool b2)
{
	const auto& Tn = JeebTune::V();
	const FPose In0 = B;   // (the pose under the blow: the upright base starts from it)
	if (const FClip* G = Get(TEXT("Idle_SS"))) { Sample(*G, IdleT, Over, true); Overlay(B, Over, 1.f, 1.f); }
	const float U = In.MoveU;
	const float From = b2 ? Tn.Jab2From : Tn.Jab1From, To = b2 ? Tn.Jab2To : Tn.Jab1To;
	const float UEnd = 1.f + (b2 ? Tn.Jab2Pause : Tn.Jab1Pause) / FMath::Max(b2 ? Tn.Jab2Share : Tn.Jab1Share, 0.05f);
	// (2026-12-05, owner: "the swing looks awful with his arms going through his body"; the hand-placed keys below could not fix it.) The
	// blows now play Mixamo's one-handed axe attacks on his trunk and both arms: blow 1 Standing Melee Attack Downward (an overhead smash),
	// blow 2 Standing Melee Attack Backhand. Each clip's impact (the hand's fastest frame) lands 70% of the way through the hit frames, as
	// the keys' did, so the server's hit boxes see the club on its line in the same window; the wind-up holds the clip's furthest-back frame.
	// The legs keep the guard stance; TrollClubClear and TrollArmsClear (with the wrist cap) go on top. jeeb.Troll.Clips 0: the keys below.
	if (const FClip* SC = TrollClipsOn() ? Get(b2 ? TEXT("TrollBackhand") : TEXT("TrollSmash")) : nullptr)
	{
		static const FClip* Measured[2] = { nullptr, nullptr };
		static float TWind[2] = { 0.f, 0.f }, TImp[2] = { 0.f, 0.f };
		const int32 k = b2 ? 1 : 0;
		if (Measured[k] != SC)
		{
			Measured[k] = SC;
			FPose P;
			P.Rot.SetNum(Parents.Num());
			const float Df = SC->Len / FMath::Max(SC->NumFrames - 1, 1);
			TArray<FVector> Hs;
			float Best = -1.f;
			FVector Way = FVector::ZeroVector;
			for (int32 f = 0; f < SC->NumFrames; ++f)
			{
				Sample(*SC, f * Df, P, false);
				Hs.Add(BonePos(P, RHand) - BonePos(P, RArm));
				if (f > 0) { const float Sp = float((Hs[f] - Hs[f - 1]).Size()); if (Sp > Best) { Best = Sp; TImp[k] = f * Df; Way = (Hs[f] - Hs[f - 1]).GetSafeNormal(); } }
			}
			float MinD = 1e9f;
			for (int32 f = 0; f < Hs.Num() && f * Df <= TImp[k]; ++f) { const float D = float(FVector::DotProduct(Hs[f], Way)); if (D < MinD) { MinD = D; TWind[k] = f * Df; } }
			UE_LOG(LogTemp, Log, TEXT("JEEBTROLL swing clip %s: %.2f s, wind-up %.2f s, impact %.2f s"), *SC->Name, SC->Len, TWind[k], TImp[k]);
		}
		float CT;
		if (U < From) CT = FMath::Lerp(TWind[k] * 0.35f, TWind[k], FMath::SmoothStep(0.f, From * 0.88f, U));
		else if (U < To) { const float F = (U - From) / FMath::Max(To - From, 0.01f); CT = F < 0.7f ? FMath::Lerp(TWind[k], TImp[k], F / 0.7f) : TImp[k] + 0.5f * (F - 0.7f); }
		else CT = TImp[k] + 0.15f + 0.45f * FMath::Clamp((U - To) / FMath::Max(UEnd - To, 0.01f), 0.f, 1.f);
		FPose P;
		P.Rot.SetNum(Parents.Num());
		Sample(*SC, FMath::Min(CT, SC->Len), P, false);
		for (const int32 i : { Spine, Spine1, Spine2, Neck, Head, LShoulder, LArm, LFore, LHand, RShoulder, RArm, RFore, RHand }) B.Rot[Bone[i]] = P.Rot[Bone[i]];
		if (ReadSwingBase().bOn)   // (2026-12-08: his own upright rest under the blow, also while the blow carries him on (the knight's guard legs were there before too), the club on the same path; above TrollSwingUpright)
		{
			FPose Old = B;
			Old.Hip = Over.Hip;   // (the old pose stood on the sword guard's hips: with the guard gone from under him, they come from its clip)
			// The authored arm path includes the clip's pelvis turn. The sword guard
			// faced 54 degrees right, which displaced the drawn club off the hit line.
			Old.Rot[Bone[Hips]] = P.Rot[Bone[Hips]];
			TrollClubClear(Old);   // (the old club path as it was drawn and hit, kept clear of his head, belly and the floor by the old body, and the arm
			TrollArmsClear(In, Old);   // out of the old trunk with the wrist capped, as the last pass did to it: the fist goes there)
			B = In0;
			if (const FClip* TI = Get(TEXT("TrollIdle")))
			{
				const float KeepArm = TrollRestArmWant;   // (his free arm is the clip's here, not the rest's hanging one)
				Sample(*TI, IdleT, B, true);
				TrollIdleTall(B, *TI);
				TrollRestArmWant = KeepArm;
			}
			// (2026-12-09, the weight into the blow: the club's path is the one the body without the weight gives, so the hit balls the
			// server uses don't move. The club is cleared once on that body (TrollClubClear), the weighted body's fist goes exactly there, and
			// through the hit frames the last pass (TrollArmsClear) gives the club hand that body's turn: measured with JEEBFIST, its wrist cap
			// turned the club after the impact on the unweighted arm and not on the weighted one, 45 cm at the club's head.)
			if (ReadSwingWeight().bOn)
			{
				FPose Ref = B;
				TrollSwingUpright(Ref, Old, P);   // (no U: no weight)
				TrollClubClear(Ref);
				{
					FPose T = Ref;
					TrollClubHandFrame = 0;
					FQuat Pre;
					BonePos(T, RHand, &Pre);
					TrollArmsClear(In, T);
					BonePos(T, RHand, &TrollClubHandQ);
					TrollClubHandTurn = TrollClubHandQ * Pre.Inverse();   // (what that pass turned the hand by)
					// (only around the hit frames: before them the blend into the blow is still easing his hand, after them his own wrist again)
					TrollClubHandW = FMath::SmoothStep(From - 0.12f, From, U) * (1.f - FMath::SmoothStep(To, To + 0.12f, U));
					TrollClubHandFrame = GFrameCounter;
				}
				TrollSwingUpright(B, Ref, P, U, From, To, UEnd, b2);
				OutBlend = 0.12f;
				return;
			}
			TrollSwingUpright(B, Old, P, U, From, To, UEnd, b2);
		}
		TrollClubClear(B);
		OutBlend = 0.12f;
		return;
	}
	static const FOneKey Rest  = { FVector(-0.25f, 0.45f, -0.05f), FVector(-0.10f, 0.35f, 0.93f),   0.f,   0.f, FVector(0.10f, 0.35f, -0.50f), 0.f };
	// (2026-12-02, owner: "I want the swings from left click to be like the knight's swing planes, not vertical.") The knight's combo is a wide
	// forehand (SlashWide) that sweeps from high on his right, down across his front at about 30 degrees, to low on his left, then a rising
	// backhand (SlashCross) from low on his left, flatter, up to high on his right. The troll's blows now lie on the same two planes: the hand
	// goes round him at the side (the arc is mostly about the up axis), never up over his head and straight down as the old chop did, and
	// the club points out from the arc (it lags a little behind the hand going in and runs ahead of it after the hit).
	// Blow 1: the forehand, coiled right, the club out behind his right shoulder and well wide of his head
	static const FOneKey Wind1 = { FVector(-0.78f, -0.08f, 0.30f), FVector(-0.62f, -0.55f, 0.56f),  40.f,   5.f, FVector(0.10f, 0.62f, -0.10f), -0.25f };
	// across his front at a knight's chest on his middle line (the head about 1.4 m up, 2.2 m out), still falling at about 30 degrees
	static const FOneKey Hit1  = { FVector(0.02f, 0.96f, -0.08f), FVector(0.22f, 0.93f, -0.30f), -24.f, -8.f, FVector(0.42f, -0.02f, -0.50f), 1.f };
	static const FOneKey End1  = { FVector(0.68f, 0.50f, -0.42f), FVector(0.82f, 0.22f, -0.53f), -42.f, -8.f, FVector(0.48f, -0.25f, -0.45f), 0.7f };   // run on low and wide to his left, clear of his left leg
	// Blow 2: the backhand, coiled left with the club behind him on his left at hip height, swept up and flatter across his front
	// (at a knight's chest and head, about 1.3-1.5 m) to end high and wide on his right
	static const FOneKey Wind2 = { FVector(0.55f, 0.35f, -0.30f), FVector(0.70f, -0.62f, -0.05f), -46.f,  -4.f, FVector(0.50f, -0.20f, -0.45f), 0.2f };
	static const FOneKey Hit2  = { FVector(-0.22f, 0.92f, -0.30f), FVector(-0.22f, 0.96f, 0.10f),   10.f,  -6.f, FVector(0.50f, 0.05f, -0.45f), 1.f };
	static const FOneKey End2  = { FVector(-0.90f, 0.28f, 0.05f), FVector(-0.70f, -0.30f, 0.65f),   42.f,  -2.f, FVector(0.30f, 0.50f, -0.30f), 0.4f };
	const FOneKey& K0 = b2 ? Wind2 : Wind1, &K1 = b2 ? Hit2 : Hit1, &K2 = b2 ? End2 : End1;
	FOneKey Now;
	if (U < From) Now = LerpOne(b2 ? End1 : Rest, K0, FMath::SmoothStep(0.f, From * 0.88f, U));   // (drawn back, and a breath there: the weight gathers)
	// (hit check on the sparring knight 2 m off: with the blow only arriving at the last hit frame, blow 1 never touched him. The club is on
	// its hit line 70% of the way through the hit frames and carries on a third of the way into the follow-through while they last.)
	const FOneKey Through = LerpOne(K1, K2, 0.35f);
	if (U < From) {}
	else if (U < To)
	{
		const float F = (U - From) / FMath::Max(To - From, 0.01f);
		Now = F < 0.7f ? LerpOne(K0, K1, FMath::Pow(F / 0.7f, 1.6f)) : LerpOne(K1, Through, (F - 0.7f) / 0.3f);   // (a heavy blow: slow to start, fastest at the hit)
	}
	else { const float S = FMath::Clamp((U - To) / FMath::Max((UEnd - To) * 0.75f, 0.01f), 0.f, 1.f); Now = LerpOne(Through, K2, 1.f - FMath::Square(1.f - S)); }   // (it runs on and stops)
	// the step in (hit check: standing bolt upright his club reached 1.8 m, no further than a knight's sword): his hips go forward and down
	// with the blow, back a little in the wind-up, and both legs are bent to keep his feet where they stand, turned as they were
	if (FMath::Abs(Now.Lunge) > 0.01f)
	{
		FQuat LQ, RQ;
		const FVector LF = BonePos(B, LFoot, &LQ), RF = BonePos(B, RFoot, &RQ);
		B.Hip += FVector(0.f, 36.f * Now.Lunge, -6.f * FMath::Abs(Now.Lunge));   // (2026-11-27: 6 down, was 10, and the forward leans in the keys about halved: "remove the hunch")
		L.ReachTo(B, LUp, LLeg, LFoot, LF, FVector(0.2f, 1.f, 0.2f));
		L.ReachTo(B, RUp, RLeg, RFoot, RF, FVector(-0.2f, 1.f, 0.2f));
		FQuat Q;
		BonePos(B, LFoot, &Q); TurnInMesh(B, LFoot, LQ * Q.Inverse());
		BonePos(B, RFoot, &Q); TurnInMesh(B, RFoot, RQ * Q.Inverse());
	}
	// the trunk (2026-11-29, the hunch's new approach): the 2026-11-27 fixed +14 degrees could not undo a bend that is in his body and the
	// retargeted idle, not in the keys. His trunk is now measured each frame (hips to the base of his neck) and turned onto a set upright
	// line first, the neck taking the turn back so his face stays where it looked; the keys' own lean and coil then go on top of that.
	// then the coil shared up the spine, the head turned back by most of it so he keeps his eyes on what he hits
	const float Yaw = FMath::DegreesToRadians(Now.Twist), Lean = FMath::DegreesToRadians(Now.Lean);
	static const float Share[3] = { 0.22f, 0.36f, 0.42f };
	const int32 SpineB[3] = { Spine, Spine1, Spine2 };
	for (int32 i = 0; i < 3; ++i) TurnInMesh(B, SpineB[i], FQuat(FVector::UpVector, Yaw * Share[i]) * FQuat(FVector::XAxisVector, Lean * Share[i]));
	TurnInMesh(B, Neck, FQuat(FVector::UpVector, -Yaw * 0.35f));
	TurnInMesh(B, Head, FQuat(FVector::UpVector, -Yaw * 0.35f));
	TrollStandTall(B, 4.f + 0.5f * FMath::Max(0.f, -Now.Lean), 1.f);   // (review 2026-11-30: after the keys' lean and coil, so nothing folds him over again; a little of the key's forward lean kept)
	// the right hand, then the club turned onto its line
	const float Arm = float(RefPos[Bone[RFore]].Size() + RefPos[Bone[RHand]].Size());
	const FVector Sh = BonePos(B, RArm);
	L.ReachTo(B, RArm, RFore, RHand, Sh + Now.Hand * Arm, FVector(-0.8f, -0.3f, -0.6f));
	FQuat HandRot;
	BonePos(B, RHand, &HandRot);
	TurnInMesh(B, RHand, FQuat::FindBetweenNormals(HandRot.RotateVector(L.BladeInHand).GetSafeNormal(), Now.Dir.GetSafeNormal()));
	// the left arm: his balance
	const FVector ShL = BonePos(B, LArm), NowL = BonePos(B, LHand);
	L.ReachTo(B, LArm, LFore, LHand, FMath::Lerp(NowL, ShL + Now.Left * Arm, 0.85f), FVector(0.8f, -0.4f, -0.5f));
	TrollClubClear(B);
	OutBlend = 0.12f;
}

// The troll's block with no shield (owner 2026-11-21: "just have him put his hand up as if he's trying to block with just his bare arm").
// The left forearm is raised across in front of his chest and face, the elbow down and out, the fist up; the right arm keeps the guard the
// block overlay left it. Placed by reach (like the punch), blended in by the block's own alpha, so the pose is a pure function of
// In.BlockAlpha, which every machine derives from the replicated block flag: others see it too. Mesh space: +X his left, +Y ahead, +Z up.
static TAutoConsoleVariable<FString> CVarTrollGuard(TEXT("jeeb.Troll.Guard"), TEXT("0.0_0.7_-0.45_90"),
	TEXT("The troll's bare-hand block: Across_Ahead_Up (his left wrist from his head, in arm lengths; + his left, ahead, up) _Roll (degrees the hand turns about its fingers)."), ECVF_Default);

void FKnightAnimator::TrollBareGuard(const FInput& In, FPose& B)
{
	const float W = FMath::Clamp(In.BlockAlpha * (1.f - In.CrouchAlpha), 0.f, 1.f);
	if (W < 0.01f) return;
	// (2026-11-22, owner: "his hand in front of his face with his palm facing away from his head, as if he's trying to block sunlight from
	// his eyes", picture pt23/134.) The left hand is raised in front of his face, fingers up and leaning a little across to his right,
	// palm out (ahead). His hand mesh runs 50 cm on from the wrist joint, so the wrist is placed below and ahead of the face and the hand
	// stands up from it. Live: jeeb.Troll.Guard = Across_Ahead_Up (the wrist from his head, arm lengths) _Roll (degrees about the fingers).
	float Ax = 0.f, Ah = 0.7f, Up = -0.45f, Roll = 90.f;
	{
		TArray<FString> P;
		if (CVarTrollGuard.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 4) { Ax = FCString::Atof(*P[0]); Ah = FCString::Atof(*P[1]); Up = FCString::Atof(*P[2]); Roll = FCString::Atof(*P[3]); }
	}
	const FVector HeadAt = BonePos(B, Head);
	const FVector Now = BonePos(B, LHand);
	const float Arm = float(RefPos[Bone[LFore]].Size() + RefPos[Bone[LHand]].Size());
	const FVector Want = HeadAt + FVector(Ax, Ah, Up + JeebTune::V().TrollGuardUp) * Arm;
	FQuat Was;
	BonePos(B, LHand, &Was);
	L.ReachTo(B, LArm, LFore, LHand, FMath::Lerp(Now, Want, W), FVector(0.6f, -0.1f, -1.f));   // (the elbow down and out)
	// the hand's own turn: its fingers (wrist to the middle of the hand, in the bind pose) up, its palm (the bind pose's down side) ahead
	const FQuat Rest = L.RestRot[Bone[LHand]];
	const FVector FingL = Rest.Inverse().RotateVector(FVector(L.TrollFistR.X * -1.f, L.TrollFistR.Y, L.TrollFistR.Z).GetSafeNormal());   // (the left hand: the right's mirror across X)
	FVector PalmM = FVector(0.f, 0.f, -1.f);
	{
		const FVector Fm = Rest.RotateVector(FingL);
		PalmM = (PalmM - Fm * FVector::DotProduct(PalmM, Fm)).GetSafeNormal();
	}
	const FVector PalmL = Rest.Inverse().RotateVector(PalmM);
	FQuat Cur;
	BonePos(B, LHand, &Cur);
	const FVector FingWant = FVector(-0.30f, 0.12f, 1.f).GetSafeNormal();   // (up, leaning a little across to his right)
	FVector PalmWant = FVector(0.f, 1.f, 0.f);
	PalmWant = FQuat(FingWant, FMath::DegreesToRadians(Roll)).RotateVector((PalmWant - FingWant * FVector::DotProduct(PalmWant, FingWant)).GetSafeNormal());
	const FQuat CurFrame = FRotationMatrix::MakeFromXZ(Cur.RotateVector(FingL), Cur.RotateVector(PalmL)).ToQuat();
	const FQuat WantFrame = FRotationMatrix::MakeFromXZ(FingWant, PalmWant).ToQuat();
	TurnInMesh(B, LHand, FQuat::Slerp(FQuat::Identity, WantFrame * CurFrame.Inverse(), W));
	// (2026-11-27, "club across the chest in the block") the right hand no longer keeps the block overlay's sword guard, which laid the
	// club across his chest: it holds the weapon in a clean guard out at his right side, fist at belt height a little ahead, the club up
	// and leaning forward past his shoulder, ready to swing (near the club blows' own rest key, a touch further out)
	const float ArmR = float(RefPos[Bone[RFore]].Size() + RefPos[Bone[RHand]].Size());
	const FVector ShR = BonePos(B, RArm), NowR = BonePos(B, RHand);
	L.ReachTo(B, RArm, RFore, RHand, FMath::Lerp(NowR, ShR + FVector(-0.35f, 0.45f, -0.30f) * ArmR, W), FVector(-0.8f, -0.4f, -0.5f));
	FQuat HandRot;
	BonePos(B, RHand, &HandRot);
	const FVector ClubNow = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ClubNow, FVector(-0.18f, 0.40f, 0.90f).GetSafeNormal()), W));
	TrollClubClear(B);
}

// The swing's upright base (2026-11-29, the hunch's new approach). Two rounds of key tuning (2026-11-24/27) left him hunched because the
// bend is in his own Meshy body and the knight's idle retargeted onto it, not in the blow's keys. So it is measured: the line from his hips
// to the base of his neck is turned onto an upright line LeanDeg ahead of straight up (mesh: +Y ahead, +Z up), shared up the three spine
// bones in two passes (each bone turns about its own joint, so one pass falls short), and the neck and head take the turn back so his face
// keeps the way it looked. W blends it in. A pure function of the pose: every machine draws the same.
void FKnightAnimator::TrollStandTall(FPose& B, float LeanDeg, float W)
{
	if (W < 0.01f) return;
	FQuat Head0;
	BonePos(B, Head, &Head0);
	const FVector Want(0.f, FMath::Sin(FMath::DegreesToRadians(LeanDeg)), FMath::Cos(FMath::DegreesToRadians(LeanDeg)));
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FVector Dir = (BonePos(B, Neck) - BonePos(B, Hips)).GetSafeNormal();
		if (Dir.IsNearlyZero()) return;
		const FQuat R = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Dir, Want), W);
		const FQuat Third = FQuat::Slerp(FQuat::Identity, R, 1.f / 3.f);
		TurnInMesh(B, Spine, Third);
		TurnInMesh(B, Spine1, Third);
		TurnInMesh(B, Spine2, Third);
	}
	FQuat Head1;
	BonePos(B, Head, &Head1);
	TurnInMesh(B, Neck, FQuat::Slerp(FQuat::Identity, (Head0 * Head1.Inverse()).GetNormalized(), 0.6f));
	BonePos(B, Head, &Head1);
	TurnInMesh(B, Head, (Head0 * Head1.Inverse()).GetNormalized());
}

// The club at ease (2026-11-29, owner: it hung head-down by his knee). Standing and walking, the right fist comes up in front of his right
// shoulder and the club lies back over it, head up behind the shoulder: how a troll carries a log. Both clubs (Spiked and Goblin). Off in the
// block (its own guard), crouched, and whenever the weapon is stowed or he sits; a blow starts from it and takes the arm over at once.
static TAutoConsoleVariable<FString> CVarTrollCarry(TEXT("jeeb.Troll.Carry"), TEXT("-0.28_0.50_-0.30_0.45_-0.60_0.66"),
	TEXT("The troll's club at ease: HandX_Y_Z (from the right shoulder, arm lengths; + his left, ahead, up) _DirX_Y_Z (the club's line). Empty: off (as before)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarTrollCarrySlide(TEXT("jeeb.Troll.CarrySlide"), 30.f,
	TEXT("cm the carried club slides along itself toward its head (only at ease), so his fist holds near the handle's end. The swing grip is unchanged."), ECVF_Default);
float JeebAnim::TrollCarrySlide() { return CVarTrollCarrySlide.GetValueOnAnyThread(); }
static TAutoConsoleVariable<float> CVarTrollIdleStraight(TEXT("jeeb.Troll.IdleStraight"), 0.99f, TEXT("The troll at rest: how straight his legs may get, as a share of their length (0.8 to 0.99)."), ECVF_Default);
float JeebAnim::TrollIdleStraight() { return CVarTrollIdleStraight.GetValueOnAnyThread(); }

// The mutant idle stood up (2026-12-05, owner: "he crouches deeply"; reference: a man standing tall, club on his shoulder). The clip's
// breathing is kept: his hips are raised by Raise x (bind-pose hip height - the clip's first-frame hip height), so the bob stays, the feet
// keep their places and the legs reach for them (knees nearly straight), then the trunk is turned upright to Lean degrees ahead.
static TAutoConsoleVariable<FString> CVarTrollIdleTall(TEXT("jeeb.Troll.IdleTall"), TEXT("1_0_1"),
	TEXT("The troll's idle stood up: Raise (0..1 of the clip's crouch taken out of his hips)_Lean (degrees ahead of upright)_W (trunk upright blend)."), ECVF_Default);

static TAutoConsoleVariable<FString> CVarTrollIdleBind(TEXT("jeeb.Troll.IdleBind"), TEXT("0.85_0.85"),
	TEXT("The troll at rest: Legs_Trunk, how far (0..1) his legs and hips, and his trunk, neck, head and shoulders, go toward his upright bind pose; the clip's breathing stays."), ECVF_Default);

// (round 3, 2026-12-05, owner: "why are his feet sticking out in front of him like that from the side view?") Seen from the side he is one
// upright line: each foot is put under its own hip joint (as far ahead of it as in his bind pose, + FeetCm), his head over his chest (as in
// the bind pose, + HeadCm), and the free left arm hangs at his side instead of the mutant's raised fist.
static TAutoConsoleVariable<FString> CVarTrollIdleLine(TEXT("jeeb.Troll.IdleLine"), TEXT("1_0_1_0"),
	TEXT("The troll at rest from the side: FeetW (0..1 each foot under its hip)_FeetCm (+ ahead)_HeadW (0..1 head over the chest)_HeadCm (+ ahead)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarTrollIdleArm(TEXT("jeeb.Troll.IdleArm"), TEXT("1_22_2_0.96"),
	TEXT("The troll at rest, his free left arm hanging: W (0..1)_Out cm_Ahead cm (the wrist from under the shoulder)_Reach (share of the arm's length)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarTrollLog(TEXT("jeeb.Test.TrollLog"), 0, TEXT("Test: 1 logs the troll's joints once a second (JEEBTROLLLINE: pose and drawn mesh, cm, ahead/up)."), ECVF_Default);
bool JeebAnim::TrollLogOn() { return CVarTrollLog.GetValueOnAnyThread() != 0; }

void FKnightAnimator::CacheTrollBind()
{
	if (!bTrollBind)
	{
		FPose R0;
		R0.Rot = RefRot; R0.Hip = RefPos[Bone[Hips]];
		for (int32 i = 0; i < B_Count; ++i) TrollBind[i] = TrollAt(R0, i);
		bTrollBind = TrollPar.Num() > 0;
	}
}

void FKnightAnimator::TrollIdleTall(FPose& B, const FClip& Clip)
{
	float Raise = 1.f, Lean = 0.f, W = 1.f;
	{
		TArray<FString> P;
		if (CVarTrollIdleTall.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 3) { Raise = FCString::Atof(*P[0]); Lean = FCString::Atof(*P[1]); W = FCString::Atof(*P[2]); }
	}
	float FeetW = 1.f, FeetCm = 0.f, HeadW = 1.f, HeadCm = 0.f;
	{
		TArray<FString> P;
		if (CVarTrollIdleLine.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 4) { FeetW = FCString::Atof(*P[0]); FeetCm = FCString::Atof(*P[1]); HeadW = FCString::Atof(*P[2]); HeadCm = FCString::Atof(*P[3]); }
	}
	Sample(Clip, 0.f, Scratch, false);
	// (round 2, 2026-12-05: the clip's wide sumo stance can't be stood up by raising the hips alone. Legs, hips and trunk go most of the way
	// to his bind pose (straight legs at hip width, upright spine, head over the chest), keeping only the clip's breathing: each bone's
	// change from the clip's first frame is laid on top. jeeb.Troll.IdleBind = legs_trunk (0..1).)
	{
		float WL = 0.85f, WS = 0.85f;
		TArray<FString> P;
		if (CVarTrollIdleBind.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 2) { WL = FCString::Atof(*P[0]); WS = FCString::Atof(*P[1]); }
		const int32 Legs[] = { LUp, LLeg, LFoot, LToe, RUp, RLeg, RFoot, RToe }, Trunk[] = { Hips, Spine, Spine1, Spine2, Neck, Head, LShoulder, RShoulder };
		for (int32 E : Legs) { const int32 i = Bone[E]; B.Rot[i] = FQuat::Slerp(B.Rot[i], RefRot[i], WL).GetNormalized(); }
		for (int32 E : Trunk)
		{
			const int32 i = Bone[E];
			const FQuat Breath = Scratch.Rot[i].Inverse() * B.Rot[i];
			B.Rot[i] = FQuat::Slerp(B.Rot[i], (RefRot[i] * Breath).GetNormalized(), WS).GetNormalized();
		}
		const FVector Bob = B.Hip - Scratch.Hip;
		B.Hip = FMath::Lerp(B.Hip, RefPos[Bone[Hips]] + FVector(0.f, 0.f, Bob.Z), WL);
	}
	float Up = Raise * float(RefPos[Bone[Hips]].Z - B.Hip.Z);
	FQuat FQ[2], Q;
	FVector F0 = TrollAt(B, LFoot), F1 = TrollAt(B, RFoot);
	BonePos(B, LFoot, &FQ[0]); BonePos(B, RFoot, &FQ[1]);
	// (round 3: the legs are measured on his own mesh's joints (TrollAt), not on the rig file's, which sit up to 30 cm from them at the
	// knees and ankles: reaching with the rig file's legs is what left his drawn feet 26 cm ahead of his hips. Each ankle goes where it is
	// in his bind pose from its own hip joint, on the bind pose's floor, the sole flat.)
	CacheTrollBind();
	const float FW = FMath::Clamp(FeetW, 0.f, 1.f);
	if (FW > 0.01f)
	{
		const int32 Us[2] = { LUp, RUp }, Fs[2] = { LFoot, RFoot };
		FVector* F[2] = { &F0, &F1 };
		for (int32 i = 0; i < 2; ++i)
		{
			const FVector Want = TrollAt(B, Us[i]) + (TrollBind[Fs[i]] - TrollBind[Us[i]]) + FVector(0.f, FeetCm, 0.f);
			F[i]->X = FMath::Lerp(F[i]->X, Want.X, FW);
			F[i]->Y = FMath::Lerp(F[i]->Y, Want.Y, FW);
			F[i]->Z = FMath::Lerp(F[i]->Z, TrollBind[Fs[i]].Z, FW);
			FQ[i] = FQuat::Slerp(FQ[i], L.RestRot[Bone[Fs[i]]], FW).GetNormalized();
		}
	}
	{
		// (never past the legs' reach: a leg pulled straight past it kicks its foot out; MaxStraight of the leg's length at most)
		const float Leg = float(FVector::Dist(TrollBind[LUp], TrollBind[LLeg]) + FVector::Dist(TrollBind[LLeg], TrollBind[LFoot])) * FMath::Clamp(JeebAnim::TrollIdleStraight(), 0.8f, 0.99f);
		const FVector Ups[2] = { TrollAt(B, LUp), TrollAt(B, RUp) }, Fs[2] = { F0, F1 };
		float Most = 1000.f;
		for (int32 i = 0; i < 2; ++i)
		{
			const FVector D = Ups[i] - Fs[i];
			const float H2 = float(D.X * D.X + D.Y * D.Y);
			const float Room = H2 < Leg * Leg ? FMath::Sqrt(Leg * Leg - H2) - float(D.Z) : 0.f;
			Most = FMath::Min(Most, Room);
		}
		Up = FW > 0.01f ? FMath::Min(Up, Most) : FMath::Min(Up, FMath::Max(Most, 0.f));   // (with the feet placed, the hips also come down where a leg would not reach)
	}
	if (Up > 0.5f || FW > 0.01f)
	{
		B.Hip.Z += Up;
		// (the knees bend the way they do in his bind pose)
		for (int32 i = 0; i < 2; ++i)
		{
			const int32 U = i ? RUp : LUp, K = i ? RLeg : LLeg, F = i ? RFoot : LFoot;
			const FVector Line = (TrollBind[F] - TrollBind[U]).GetSafeNormal(), ToK = TrollBind[K] - TrollBind[U];
			FVector Hint = ToK - Line * FVector::DotProduct(ToK, Line);
			if (Hint.SizeSquared() < 1.f) Hint = FVector(0.f, 1.f, 0.f);
			TrollReach(B, U, K, F, i ? F1 : F0, Hint);
		}
		BonePos(B, LFoot, &Q); TurnInMesh(B, LFoot, FQ[0] * Q.Inverse());
		BonePos(B, RFoot, &Q); TurnInMesh(B, RFoot, FQ[1] * Q.Inverse());
	}
	TrollStandTall(B, Lean, W);
	// (the head over the chest: the neck is turned until the head's joint is as far ahead of the chest's as in the bind pose; the face keeps its way)
	if (HeadW > 0.01f)
	{
		FQuat H0, H1;
		const FVector Nk = BonePos(B, Neck), Hd = BonePos(B, Head, &H0);
		const FVector D = Hd - Nk;
		const float Len = float(D.Size());
		const float WantY = float(BonePos(B, Spine2).Y + (L.RestPos[Bone[Head]].Y - L.RestPos[Bone[Spine2]].Y) + HeadCm - Nk.Y);
		FVector Want(D.X, FMath::Clamp(WantY, -0.8f * Len, 0.8f * Len), 0.f);
		Want.Z = FMath::Sqrt(FMath::Max(Len * Len - float(Want.X * Want.X + Want.Y * Want.Y), 1.f));
		if (Len > 1.f)
		{
			TurnInMesh(B, Neck, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(D / Len, Want.GetSafeNormal()), FMath::Min(HeadW, 1.f)));
			BonePos(B, Head, &H1);
			TurnInMesh(B, Head, (H0 * H1.Inverse()).GetNormalized());
		}
	}
	// (the free arm hangs at his side: the wrist a little out from and ahead of the point under the shoulder, the elbow slightly bent and
	// pointing back, the hand in line with the forearm; it rides the shoulder, so it breathes with him)
	{
		float AW = 1.f, Out = 22.f, Fwd = 2.f, Reach = 0.96f;
		TArray<FString> P;
		if (CVarTrollIdleArm.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 4) { AW = FCString::Atof(*P[0]); Out = FCString::Atof(*P[1]); Fwd = FCString::Atof(*P[2]); Reach = FCString::Atof(*P[3]); }
		AW = FMath::Clamp(AW, 0.f, 1.f);
		TrollRestArmWant = AW;
		if (AW > 0.01f)
		{
			const float Arm = float(FVector::Dist(TrollBind[LArm], TrollBind[LFore]) + FVector::Dist(TrollBind[LFore], TrollBind[LHand])) * FMath::Clamp(Reach, 0.7f, 0.995f);
			const FVector Sh = TrollAt(B, LArm), Now = TrollAt(B, LHand);
			const float Drop = FMath::Sqrt(FMath::Max(Arm * Arm - Out * Out - Fwd * Fwd, 1.f));
			TrollReach(B, LArm, LFore, LHand, FMath::Lerp(Now, Sh + FVector(Out, Fwd, -Drop), AW), FVector(0.35f, -1.f, 0.f));
			const int32 h = Bone[LHand];
			B.Rot[h] = FQuat::Slerp(B.Rot[h], RefRot[h], AW).GetNormalized();
		}
	}
}

// Where one of his joints really is (2026-12-05, round 3): on the troll's own mesh, in our mesh space (+X his left, +Y ahead, +Z up), for
// a pose that has not been drawn yet. The clip library's troll (FClipLib) has the rig file's joints, which sit up to 30 cm from the drawn
// mesh's at the knees, ankles and wrists (TrollPose hands the mesh only turns, so each bone keeps the mesh's own length and bend); a foot
// or hand placed by BonePos lands somewhere else on the troll that is seen. The same sums as TrollPose. No troll mesh: BonePos.
FVector FKnightAnimator::TrollAt(const FPose& P, int32 E) const
{
	const int32 M = TrollPar.Num(), N = Parents.Num();   // (2026-12-10: his mesh's skeleton, kept on every machine, MakeTrollRig: a server's reach is the drawn troll's too)
	if (!M || TrollFrom.Num() != M || P.Rot.Num() != N) return BonePos(P, E);
	TArray<FQuat, TInlineAllocator<96>> W;
	W.SetNum(N);
	for (int32 b = 0; b < N; ++b) W[b] = Parents[b] >= 0 ? W[Parents[b]] * P.Rot[b] : P.Rot[b];
	const FQuat QInv = TrollQ.Inverse();
	TArray<FTransform, TInlineAllocator<64>> CT;
	CT.SetNum(M);
	for (int32 m = 0; m < M; ++m)
	{
		const int32 p = TrollPar[m];
		const FTransform& Ref = TrollRefP[m];
		const int32 b = TrollFrom[m];
		FQuat Rot = b != INDEX_NONE ? (QInv * (W[b] * L.RestRot[b].Inverse() * TrollRestK[m])).GetNormalized() : (p >= 0 ? CT[p].GetRotation() * Ref.GetRotation() : Ref.GetRotation());
		if (b != INDEX_NONE && bTrollMirror) Rot = MirQ(Rot);
		const FVector Pos = (b != INDEX_NONE && b == Bone[Hips]) ? TrollRel.InverseTransformPosition(P.Hip) : (p >= 0 ? CT[p].TransformPosition(Ref.GetLocation()) : Ref.GetLocation());
		CT[m] = FTransform(Rot, Pos);
		if (b != INDEX_NONE && b == Bone[E]) return TrollRel.TransformPosition(Pos);
	}
	return BonePos(P, E);
}

// FClipLib::ReachTo on his own mesh's joints (TrollAt): the end joint (ankle, wrist) goes to Target, the middle one bends toward Hint.
void FKnightAnimator::TrollReach(FPose& P, int32 Upper, int32 Mid, int32 End, const FVector& Target, const FVector& Hint)
{
	const FVector S = TrollAt(P, Upper), E = TrollAt(P, Mid), H = TrollAt(P, End);
	const float A = float(FVector::Dist(S, E)), C = float(FVector::Dist(E, H));
	if (A < 1.f || C < 1.f) return;
	const float D = FMath::Clamp(float(FVector::Dist(S, Target)), FMath::Abs(A - C) + 1.f, A + C - 0.5f);
	const float Now = FMath::Acos(FMath::Clamp(float(FVector::DotProduct((S - E).GetSafeNormal(), (H - E).GetSafeNormal())), -1.f, 1.f));
	const float Then = FMath::Acos(FMath::Clamp((A * A + C * C - D * D) / (2.f * A * C), -1.f, 1.f));
	FVector Axis = FVector::CrossProduct(S - E, H - E);
	if (Axis.Normalize()) TurnInMesh(P, Mid, FQuat(Axis, Then - Now));
	TurnInMesh(P, Upper, FQuat::FindBetweenNormals((TrollAt(P, End) - S).GetSafeNormal(), (Target - S).GetSafeNormal()));
	const FVector Line = (Target - S).GetSafeNormal();
	const FVector ToElbow = TrollAt(P, Mid) - S;
	const FVector Cur = (ToElbow - Line * FVector::DotProduct(ToElbow, Line)).GetSafeNormal();
	const FVector Want = (Hint - Line * FVector::DotProduct(Hint, Line)).GetSafeNormal();
	if (!Cur.IsNearlyZero() && !Want.IsNearlyZero())
		TurnInMesh(P, Upper, FQuat(Line, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Cur, Want), Line)), float(FVector::DotProduct(Cur, Want)))));
}

// (test, jeeb.Test.TrollLog 1) Where his joints are once a second: the pose's (mesh space: ahead Y, up Z) and the drawn troll mesh's own
// bones (his actor's space: ahead X, up Z), so a pose that looks wrong from the side can be measured instead of guessed at.
void FKnightAnimator::TrollLogLine(const FInput& In)
{
	static double Last = 0.0;
	const double T = FPlatformTime::Seconds();
	if (T - Last < 1.0) return;
	Last = T;
	const int32 Es[] = { Hips, LUp, LLeg, LFoot, LToe, RUp, RLeg, RFoot, RToe, Spine2, Neck, Head, LArm, LFore, LHand, RArm, RHand };
	const TCHAR* Ns[] = { TEXT("Hips"), TEXT("LUp"), TEXT("LKnee"), TEXT("LFoot"), TEXT("LToe"), TEXT("RUp"), TEXT("RKnee"), TEXT("RFoot"), TEXT("RToe"), TEXT("Chest"), TEXT("Neck"), TEXT("Head"), TEXT("LSh"), TEXT("LElb"), TEXT("LHand"), TEXT("RSh"), TEXT("RHand") };
	FString A, M, R, Tr, TrB;
	const AActor* Owner = TrollComp ? TrollComp->GetOwner() : nullptr;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Es); ++i)
	{
		const FVector P = BonePos(Final, Es[i]);
		A += FString::Printf(TEXT(" %s %.0f/%.0f/%.0f"), Ns[i], P.X, P.Y, P.Z);
		const FVector Rp = L.RestPos[Bone[Es[i]]], Tp = TrollAt(Final, Es[i]), Tb = TrollBind[Es[i]];
		R += FString::Printf(TEXT(" %s %.0f/%.0f/%.0f"), Ns[i], Rp.X, Rp.Y, Rp.Z);
		Tr += FString::Printf(TEXT(" %s %.0f/%.0f/%.0f"), Ns[i], Tp.X, Tp.Y, Tp.Z);
		TrB += FString::Printf(TEXT(" %s %.0f/%.0f/%.0f"), Ns[i], Tb.X, Tb.Y, Tb.Z);
		if (Owner && L.TrollBone.IsValidIndex(Bone[Es[i]]) && !L.TrollBone[Bone[Es[i]]].IsEmpty())
		{
			const FVector Wp = Owner->GetActorTransform().InverseTransformPosition(TrollComp->GetBoneLocation(FName(*L.TrollBone[Bone[Es[i]]]), EBoneSpaces::WorldSpace));
			M += FString::Printf(TEXT(" %s %.0f/%.0f/%.0f"), Ns[i], Wp.X, Wp.Y, Wp.Z);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("JEEBTROLLLINE pose (left/ahead/up):%s"), *A);
	UE_LOG(LogTemp, Display, TEXT("JEEBTROLLLINE mesh (ahead/right/up, actor):%s"), *M);
	UE_LOG(LogTemp, Display, TEXT("JEEBTROLLLINE rigbind (left/ahead/up):%s"), *R);
	UE_LOG(LogTemp, Display, TEXT("JEEBTROLLLINE true (left/ahead/up):%s"), *Tr);
	UE_LOG(LogTemp, Display, TEXT("JEEBTROLLLINE truebind (left/ahead/up):%s"), *TrB);
	// (2026-12-06, owner: "he still steps through the floor at Silver Point") his drawn ankles and toes against the ground under each: the
	// solid ground a trace finds and the ground as drawn (JeebTerrain::DrawnHeight; Silver Point's cobbles lie 3 cm over it). Bind heights
	// over his soles: ankle 20 cm, toe joint 6 cm.
	if (Owner && Owner->GetWorld())
	{
		FString G;
		const TCHAR* FN[] = { TEXT("LeftFoot"), TEXT("LeftToeBase"), TEXT("RightFoot"), TEXT("RightToeBase") };
		FCollisionQueryParams Qp(SCENE_QUERY_STAT(TrollFeet), false, Owner);
		for (const TCHAR* Nm : FN)
		{
			const FVector P = TrollComp->GetBoneLocation(FName(Nm), EBoneSpaces::WorldSpace);
			FHitResult H;
			const bool bHit = Owner->GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, 100), P - FVector(0, 0, 300), ECC_Visibility, Qp);
			const float Dz = JeebTerrain::DrawnHeight(float(P.X), float(P.Y));
			G += FString::Printf(TEXT(" %s z %.1f over-solid %.1f over-drawn %.1f (%s);"), Nm, P.Z, bHit ? float(P.Z - H.ImpactPoint.Z) : -999.f, float(P.Z - Dz), bHit && H.GetActor() ? *H.GetActor()->GetName() : TEXT("-"));
		}
		const float CapBot = float(Owner->GetActorLocation().Z) - Owner->GetSimpleCollisionHalfHeight();
		UE_LOG(LogTemp, Display, TEXT("JEEBTROLLFEET capsule floor %.1f, drawn ground at actor %.1f:%s"), CapBot, JeebTerrain::DrawnHeight(float(Owner->GetActorLocation().X), float(Owner->GetActorLocation().Y)), *G);
	}
}

void FKnightAnimator::TrollClubCarry(const FInput& In, FPose& B)
{
	if (In.Stowed() || In.bSitting || In.bMounted || In.bRockSack) return;   // (2026-12-02: the club is put away while the rocks are out; his right hand holds a rock)
	const float W = FMath::Clamp((1.f - In.BlockAlpha) * (1.f - In.CrouchAlpha), 0.f, 1.f);
	if (W < 0.01f) return;
	FVector Hand(-0.28f, 0.50f, -0.30f), Dir(0.45f, -0.60f, 0.66f);   // (2026-12-06, owner pictures 53/54: the fist lower and ahead of the shoulder, not in it; the club steeper, further out and back
	// along the shoulder, clear of the neck. Measured by Tools/pose_check.sh (JEEBPOSE carry): club line 37.7 cm from the neck joint (was 22.4),
	// 34.0 from the head joint (22.7), fist 37.3 cm from the shoulder joint (25.6); his neck and deltoid surfaces lie about 20 cm out.)
	{
		const FString S = CVarTrollCarry.GetValueOnAnyThread();
		if (S.IsEmpty()) return;
		TArray<FString> P;
		if (S.ParseIntoArray(P, TEXT("_")) == 6)
		{
			Hand = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
			Dir = FVector(FCString::Atof(*P[3]), FCString::Atof(*P[4]), FCString::Atof(*P[5]));
		}
	}
	TrollCarryWant = In.Move == EMove::None ? W : 0.f;   // (the slide along the club is only for the carry: a blow keeps the swing grip)
	const float Arm = float(RefPos[Bone[RFore]].Size() + RefPos[Bone[RHand]].Size());
	const FVector Sh = BonePos(B, RArm), NowR = BonePos(B, RHand);
	L.ReachTo(B, RArm, RFore, RHand, FMath::Lerp(NowR, Sh + Hand * Arm, W), FVector(-0.8f, -0.2f, -0.6f));   // (the elbow out and down)
	FQuat HandRot;
	BonePos(B, RHand, &HandRot);
	const FVector ClubNow = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ClubNow, Dir.GetSafeNormal()), W));
}

// The troll's long stride (2026-12-02, owner: "at full sprint I want the troll to take slower steps by about 50% (and everything in
// between)"). Locomotion plays his legs' cycle slower (Tuning.ini TrollStepAtRun / TrollStepAtSprint) at the same ground speed, so each
// cycle must cover Mul times the clips' own distance: every foot's place ahead of or behind its hip, along the way he goes, is stretched by
// Mul (sideways and up are left alone), and the legs reach for it, the feet keeping their turn. Since the planted foot's travel back under
// him is stretched by the same Mul, it keeps pace with the ground at the slower rate. Where the planted (lower) foot would then be out of
// the leg's reach, his hips sink a little (at most TrollStrideDrop cm, eased) so it still bears his weight: the bounding run of a heavy
// body. Looks only. Mesh space: +X his left, +Y ahead, +Z up; DirM the way he goes, flat and unit.
static TAutoConsoleVariable<float> CVarTrollFootLock(TEXT("jeeb.Troll.FootLock"), 1.f,
	TEXT("The troll's planted-foot placement: 1 on, 0 off (or -TrollFootLock=0 on the command line)."), ECVF_Default);

bool FKnightAnimator::TrollFootLockOn() const
{
	static float CmdLock = -1.f;
	static const bool bCmd = FParse::Value(FCommandLine::Get(), TEXT("TrollFootLock="), CmdLock);
	return L.bTroll && (bCmd ? CmdLock : CVarTrollFootLock.GetValueOnAnyThread()) > 0.f;
}

// One cycle is the distance between successive contacts of the same foot. Give each
// planted ankle a reachable segment of that distance and return it while it is lifted.
void FKnightAnimator::TrollGaitFeet(FPose& B, const FVector& Direction, float Speed, float Run, float Weight)
{
	const float Cycle = Speed / FMath::Max(TrollCycleRate, 0.01f);
	CacheTrollBind();
	const float Leg = float(FVector::Dist(TrollBind[LUp], TrollBind[LLeg]) + FVector::Dist(TrollBind[LLeg], TrollBind[LFoot]));
	const float Contact = FMath::Min(FMath::Lerp(0.52f, 0.36f, Run), 1.32f * Leg / FMath::Max(Cycle, 1.f));
	const float Half = Cycle * Contact * 0.5f;
	const int32 Thighs[] = { LUp, RUp }, Knees[] = { LLeg, RLeg }, Ankles[] = { LFoot, RFoot };
	FVector Goals[2];
	FQuat Soles[2];
	float Drop = 0.f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Foot = Ankles[Side];
		const float T = FMath::Frac(Phase + 0.5f * (Contact + Side));
		float Along = Half - T * Cycle, Lift = 0.f;
		if (T > Contact)
		{
			const float U = (T - Contact) / (1.f - Contact);
			Lift = FMath::Sin(PI * U);
			// Keep nearly the same speed as the ground as the sole leaves or meets it.
			// A cubic return with a fast-decaying tangent was already sweeping forward
			// while the boot was still within 2 cm of the floor.
			const float Return = U * U * U * (10.f + U * (6.f * U - 15.f));
			const float Back = U * (1.f - FMath::SmoothStep(0.025f, 0.14f, U));
			const float Front = (1.f - U) * FMath::SmoothStep(0.86f, 0.975f, U);
			Along = FMath::Lerp(-Half, Half, Return) + Cycle * (1.f - Contact) * (Front - Back);
		}
		const FVector Bind = TrollBind[Foot];
		FVector Goal(Bind.X, L.RestPos[Bone[Hips]].Y, Bind.Z);
		Goal += Direction * Along;
		Goal.Z += Lift * Leg * FMath::Lerp(0.20f, 0.43f, Run);
		FQuat ClipFoot;
		BonePos(B, Foot, &ClipFoot);
		const FVector FootAt = TrollAt(B, Foot);
		Goals[Side] = FMath::Lerp(FootAt, Goal, Weight);
		Soles[Side] = FQuat::Slerp(ClipFoot, L.RestRot[Bone[Foot]], Weight * (1.f - FMath::SmoothStep(0.04f, 0.65f, Lift)));
		const FVector D = TrollAt(B, Thighs[Side]) - Goals[Side];
		const float Reach = Leg * 0.985f;
		const float Up = FMath::Sqrt(FMath::Max(1.f, Reach * Reach - float(D.SizeSquared2D())));
		Drop = FMath::Max(Drop, float(D.Z) - Up);
	}
	B.Hip.Z -= FMath::Clamp(Drop, 0.f, FMath::Max(0.f, JeebTune::V().TrollStrideDrop)) * Weight;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TrollReach(B, Thighs[Side], Knees[Side], Ankles[Side], Goals[Side], FVector(Side ? -0.2f : 0.2f, 1.f, 0.f));
		FQuat Turn;
		BonePos(B, Ankles[Side], &Turn);
		TurnInMesh(B, Ankles[Side], Soles[Side] * Turn.Inverse());
	}
}

void FKnightAnimator::TrollStride(FPose& B, float Mul, const FVector& DirM, float Speed, float Dt)
{
	const auto& Tn = JeebTune::V();
	const float Leg = float(RefPos[Bone[LLeg]].Size() + RefPos[Bone[LFoot]].Size());
	FVector Want[2], Was[2];
	FQuat FootQ[2];
	const int32 Ups[2] = { LUp, RUp }, Mids[2] = { LLeg, RLeg }, Feet[2] = { LFoot, RFoot };
	float Need = 0.f;
	const int32 Low = BonePos(B, LFoot).Z <= BonePos(B, RFoot).Z ? 0 : 1;
	for (int32 i = 0; i < 2; ++i)
	{
		Was[i] = BonePos(B, Feet[i], &FootQ[i]);
		const FVector Up = BonePos(B, Ups[i]);
		const float Along = float(FVector::DotProduct(Was[i] - Up, DirM));
		Want[i] = Was[i] + DirM * Along * (Mul - 1.f);
		// (2026-12-06, the knight's run) only a foot near the ground is stretched: his run kicks the trailing foot high, and pushing that back
		// laid the leg out flat behind him
		if (!L.bTroll && i != Low && Was[i].Z > BonePos(B, Feet[Low]).Z + 8.f) Want[i] = Was[i];
		if (i == Low)
		{
			const FVector D = Want[i] - Up;
			const float H = float(FVector(D.X, D.Y, 0.f).Size()), Dz = float(-D.Z), Reach = 0.98f * Leg;
			if (D.Size() > Reach && H < Reach) Need = Dz - FMath::Sqrt(Reach * Reach - H * H);
			else if (H >= Reach) Need = Dz;
		}
	}
	const float Cap = FMath::Max(Tn.TrollStrideDrop, 0.f) * FMath::Clamp((Mul - 1.f) * 4.f, 0.f, 1.f);
	TrollStrideDrop = FMath::FInterpTo(TrollStrideDrop, FMath::Clamp(Need, 0.f, Cap), Dt, 10.f);
	if (Mul > 1.005f)
	{
		B.Hip.Z -= TrollStrideDrop;
		L.ReachTo(B, LUp, LLeg, LFoot, Want[0], FVector(0.2f, 1.f, 0.2f));
		L.ReachTo(B, RUp, RLeg, RFoot, Want[1], FVector(-0.2f, 1.f, 0.2f));
		for (int32 i = 0; i < 2; ++i) { FQuat Q; BonePos(B, Feet[i], &Q); TurnInMesh(B, Feet[i], FootQ[i] * Q.Inverse()); }
	}
	// The planted-foot lock (2026-12-06, pose check: planted feet slid up to 414 cm/s). Contact comes from the clips themselves: each clip's
	// per-frame foot contact (FClip::ContactL/R, measured once at load), mixed at this phase (TrollContact). While a foot is in contact its
	// place is pinned where it is shown and carried back under him at exactly the ground speed; the leg reaches for it. At lift-off the pin's
	// offset from the clip's foot is kept and blended away over the first half of the swing (in the air), so the foot never snaps and is on the
	// clip's own path again before it lands. jeeb.Troll.FootLock 0 (or -TrollFootLock=0) turns it off. Looks only, like the stride above.
	{
		const bool bOn = TrollFootLockOn();   // (the troll only: the knight's clips' contact curves dragged his feet far behind)
		const int32 FB[2] = { LFoot, RFoot }, UB[2] = { LUp, RUp }, MB[2] = { LLeg, RLeg };
		const float SwingT = 0.5f / FMath::Max(TrollCycleRate, 0.2f);
		for (int32 s = 0; s < 2; ++s)
		{
			FQuat FQ;
			const FVector FP = BonePos(B, FB[s], &FQ);
			const float OtherZ = float(BonePos(B, FB[1 - s]).Z);   // (also down whenever it is clearly the lower foot: the clips' right-foot contact ran short of where the right foot carries him)
			const bool bContact = bOn && Speed > 30.f && (TrollContact[s] > 0.5f || float(FP.Z) < OtherZ - 3.f);
			FVector Goal = FP;
			if (bContact)
			{
				if (!TrollLocked[s])   // (touch-down: pinned where it is shown, any lift-off offset still left included, so no jump)
				{
					const float A = TrollLiftT[s] < SwingT ? 1.f - FMath::SmoothStep(0.f, 1.f, TrollLiftT[s] / SwingT) : 0.f;
					TrollLockAt[s] = FP + TrollLiftOff[s] * A;
					TrollLocked[s] = true;
				}
				else TrollLockAt[s] -= DirM * Speed * Dt;
				TrollLockAt[s].Z = FP.Z;
				Goal = TrollLockAt[s];
			}
			else
			{
				if (TrollLocked[s]) { TrollLocked[s] = false; TrollLiftOff[s] = TrollLockAt[s] - FP; TrollLiftOff[s].Z = 0.f; TrollLiftT[s] = 0.f; }
				if (!bOn || Speed <= 30.f) TrollLiftT[s] = 9.f;
				TrollLiftT[s] += Dt;
				if (TrollLiftT[s] < SwingT) Goal = FP + TrollLiftOff[s] * (1.f - FMath::SmoothStep(0.f, 1.f, TrollLiftT[s] / SwingT));
			}
			if (FVector::DistSquared(Goal, FP) > 0.01f)
			{
				L.ReachTo(B, UB[s], MB[s], FB[s], Goal, FVector(s ? -0.2f : 0.2f, 1.f, 0.2f));
				FQuat Q; BonePos(B, FB[s], &Q); TurnInMesh(B, FB[s], FQ * Q.Inverse());
			}
		}
	}
	// the foot-slide log (-JeebShot): the planted foot should go back under him at his ground speed; the leftover is the slide (cm/s)
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));
	if (!bLog) return;
	const int32 Lo = BonePos(B, LFoot).Z <= BonePos(B, RFoot).Z ? 0 : 1;
	const FVector Now = BonePos(B, Feet[Lo]);
	if (Lo == TrollPlantFoot && Dt > 0.f && Speed > 50.f)
	{
		const FVector V = (Now - TrollPlantPrev) / Dt + DirM * Speed;
		TrollSlideSum += float(FVector(V.X, V.Y, 0.f).Size()); ++TrollSlideN;
	}
	TrollPlantFoot = Lo; TrollPlantPrev = Now;
	if ((TrollSlideT += Dt) > 0.5f && TrollSlideN > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBTROLLSTRIDE speed %.0f stride x%.2f hips down %.1f cm planted-foot slide %.0f cm/s (%.0f%% of speed)"), Speed, Mul, TrollStrideDrop, TrollSlideSum / TrollSlideN, 100.f * TrollSlideSum / TrollSlideN / FMath::Max(Speed, 1.f));
		TrollSlideT = 0.f; TrollSlideSum = 0.f; TrollSlideN = 0;
	}
}

// Both arms kept out of his trunk, and the club's wrist kept from bending back (2026-12-05, owner: "the swing looks awful with his arms going
// through his body", "the left arm goes inside his body when he's running", "his hand is bending backwards holding the club at a super
// unnatural angle"). Last over the whole pose (run, swings, throw, carry), so whatever put an arm there, it comes out:
//   - his trunk is an upright cylinder about his middle (live: jeeb.Troll.ArmClear = Radius_Forward, cm); wherever the elbow, the wrist or
//     the middle of the fist is inside it, the hand is moved straight out from the middle by the deepest miss and the elbow bent outward, the
//     hand keeping its turn (so the club keeps its line);
//   - holding a club, the wrist bends at most jeeb.Troll.WristMax degrees off the forearm's line: past that, the hand is turned back toward
//     the forearm by the excess (the club's line gives way a little, the joint never folds back).
// A pure function of the pose: every machine, the server's hit boxes too, see the same.
static TAutoConsoleVariable<FString> CVarTrollArmClear(TEXT("jeeb.Troll.ArmClear"), TEXT("48_12"),
	TEXT("The troll's trunk his arms keep out of: Radius_Forward (cm; an upright cylinder about his middle, that far ahead of his spine). 0_0: off."), ECVF_Default);
static TAutoConsoleVariable<float> CVarTrollWristMax(TEXT("jeeb.Troll.WristMax"), 40.f,
	TEXT("How far (degrees) the troll's wrist may bend off his forearm's line while he holds a club. 0: no limit."), ECVF_Default);

void FKnightAnimator::TrollArmsClear(const FInput& In, FPose& B)
{
	FQuat ClubHandIn;   // (the club hand's turn coming in: a weighted blow turns it as this pass did on the body without the weight, at the end)
	BonePos(B, RHand, &ClubHandIn);
	float Rad = 48.f, Fwd = 12.f;
	{
		TArray<FString> P;
		if (CVarTrollArmClear.GetValueOnAnyThread().ParseIntoArray(P, TEXT("_")) == 2) { Rad = FCString::Atof(*P[0]); Fwd = FCString::Atof(*P[1]); }
	}
	const bool bClub = JeebItems::IsClubKind(In.Kind) && !In.Stowed() && !In.bRockSack;
	if (Rad > 1.f && !In.bSitting && !In.bMounted && !In.Stowed())
	{
		const FVector Mid = BonePos(B, Spine1) + FVector(0.f, Fwd, 0.f);
		const float Lo = float(BonePos(B, Hips).Z) - 30.f, Hi = float(BonePos(B, Spine2).Z) + 12.f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Up = Side ? RArm : LArm, Md = Side ? RFore : LFore, Hd = Side ? RHand : LHand;
			const float Out = Side ? -1.f : 1.f;   // (+X his left)
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				FQuat HR;
				const FVector Wrist = BonePos(B, Hd, &HR);
				FVector Fist = L.TrollClubFist;
				if (!Side) Fist.X = -Fist.X;
				const FVector ElbowAt = BonePos(B, Md);
				const FVector FistAt = Wrist + HR.RotateVector(L.RestRot[Bone[Hd]].Inverse().RotateVector(Fist));
				// (2026-12-06: and the club itself, 25/50/75 cm up its line from the fist: a few jab frames ran it 13 cm into his trunk, pose check)
				const FVector ClubDir = Side && bClub ? HR.RotateVector(L.BladeInHand).GetSafeNormal() : FVector::ZeroVector;
				const FVector Pts[7] = { ElbowAt, (ElbowAt + Wrist) * 0.5f, Wrist, FistAt, FistAt + ClubDir * 25.f, FistAt + ClubDir * 50.f, FistAt + ClubDir * 75.f };
				FVector Push = FVector::ZeroVector;
				bool bElbow = false;
				for (int32 i = 0; i < (Side && bClub ? 7 : 4); ++i)
				{
					const FVector& Pt = Pts[i];
					if (Pt.Z < Lo || Pt.Z > Hi) continue;
					FVector D(Pt.X - Mid.X, Pt.Y - Mid.Y, 0.f);
					const float Dist = float(D.Size());
					if (Dist >= Rad) continue;
					D = Dist < 1.f ? FVector(Out, 0.f, 0.f) : D / Dist;
					// (straight back from the middle would go out of his back: an arm comes out at its own side instead)
					if (D.Y < 0.f && D.X * Out < 0.3f) D = FVector(Out, FMath::Max(D.Y, -0.5f), 0.f).GetSafeNormal();
					const FVector Need = D * (Rad - Dist);
					if (Need.SizeSquared() > Push.SizeSquared()) Push = Need;
					bElbow |= i == 0;
				}
				if (!Side) Push *= 1.f - FMath::Clamp(TrollRestArmW, 0.f, 1.f);   // (at rest his free arm hangs where TrollIdleTall measured it on his own mesh; this pass measures the rig file's arm, which pushed it out and back)
				if (Push.IsNearlyZero(0.5f)) break;
				// (an elbow inside: the hand goes out half as far and the elbow is bent out to his side)
				L.ReachTo(B, Up, Md, Hd, Wrist + Push * (bElbow ? 0.5f : 1.f), FVector(Out * 1.f, -0.3f, -0.5f).GetSafeNormal());
				FQuat Now;
				BonePos(B, Hd, &Now);
				TurnInMesh(B, Hd, HR * Now.Inverse());
			}
		}
	}
	const float MaxDeg = CVarTrollWristMax.GetValueOnAnyThread();
	if ((bClub || In.bRockSack) && MaxDeg > 1.f && In.BlockAlpha < 0.5f)
	{
		FQuat HR;
		const FVector Wrist = BonePos(B, RHand, &HR);
		const FVector Fore = (Wrist - BonePos(B, RFore)).GetSafeNormal();
		const FVector Hand = HR.RotateVector(L.RestRot[Bone[RHand]].Inverse().RotateVector(L.TrollFistR)).GetSafeNormal();   // (wrist to his knuckles' middle)
		const float Ang = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(Fore, Hand)), -1.f, 1.f)));
		if (Ang > MaxDeg && !Fore.IsNearlyZero() && !Hand.IsNearlyZero())
		{
			const FVector Axis = FVector::CrossProduct(Hand, Fore).GetSafeNormal();
			if (!Axis.IsNearlyZero()) TurnInMesh(B, RHand, FQuat(Axis, FMath::DegreesToRadians(Ang - MaxDeg)));
		}
	}
	// (a weighted club blow, this frame: the club hand takes the turn this pass gave it on the body without the weight, not the turn it
	// gives the weighted arm, so the club's line, and the hit balls on it, stay that body's; eased back to his own after the hit frames.
	// The caller of TrollSwingUpright sets it.)
	if (bClub && TrollClubHandFrame == GFrameCounter && TrollClubHandW > 0.001f)
	{
		FQuat Now;
		BonePos(B, RHand, &Now);
		TurnInMesh(B, RHand, FQuat::Slerp(Now, TrollClubHandTurn * ClubHandIn, FMath::Clamp(TrollClubHandW, 0.f, 1.f)) * Now.Inverse());
	}
}

// The troll's own Mixamo clips (2026-12-05, owner: "redo all the troll movement with mixamo"): Mutant Breathing Idle (standing), Mutant
// Walking and Mutant Run (moving ahead; the run is his sprint too, played slower by TrollStride), Throw (the rock throw's arm and trunk).
// 0: the knight's clips and the old hand-placed throw, as before (before/after pictures).
static TAutoConsoleVariable<int32> CVarTrollClips(TEXT("jeeb.Troll.Clips"), 1,
	TEXT("1: the troll plays his own Mixamo clips (idle, walk, run, throw); 0: the knight's clips and the old hand-placed throw."), ECVF_Default);
bool JeebAnim::TrollClipsOn() { return CVarTrollClips.GetValueOnAnyThread() != 0; }
