#include "KnightAnimator.h"
#include "HitBoxes.h"
#include "Inventory.h"
#include "KnightDesign.h"
#include "KnightShieldRest.h"
#include "WeaponDesign.h"
#include "GripSolver.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "JeebTuning.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "GameFramework/Pawn.h"

using namespace JeebAnim;

namespace
{
	constexpr float MeshYawDeg = -90.f;   // the model looks along his +Y; the game's forward is +X
	const TCHAR* const BoneNames[B_Count] = { TEXT("Hips"), TEXT("Spine"), TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("Head"),
		TEXT("LeftShoulder"), TEXT("LeftArm"), TEXT("LeftForeArm"), TEXT("LeftHand"), TEXT("RightShoulder"), TEXT("RightArm"), TEXT("RightForeArm"), TEXT("RightHand"),
		TEXT("LeftUpLeg"), TEXT("LeftLeg"), TEXT("LeftFoot"), TEXT("LeftToeBase"), TEXT("RightUpLeg"), TEXT("RightLeg"), TEXT("RightFoot"), TEXT("RightToeBase") };

	// Every clip the animator uses, besides his rest pose, walk and run in /Game/NewSuit; a missing one is left out (Art/Knight Chainmail/Clips: Tools/ImportKnightClips.ps1).
	const TCHAR* const ClipNames[] = {
		TEXT("Idle"), TEXT("Idle_SS"), TEXT("WalkBack_SS"), TEXT("WalkL_SS"), TEXT("WalkR_SS"), TEXT("RunBack_SS"), TEXT("RunL_SS"), TEXT("RunR_SS"), TEXT("Sprint"),
		TEXT("FallIdle"), TEXT("FallLand"), TEXT("HardLand"), TEXT("StandRoll"),
		TEXT("SlashFore"), TEXT("SlashCross"), TEXT("SlashDown"), TEXT("SlashCrouch"), TEXT("ThrustSlash"), TEXT("KickSparta"),
		TEXT("HitHead"), TEXT("HitBody"), TEXT("HitBlocked"), TEXT("HitLargeF"), TEXT("HitSmallL"), TEXT("HitSmallR"), TEXT("HitSmallB"),
		TEXT("SweepFall"), TEXT("GetUpBack"), TEXT("FallDown"),
		TEXT("CrouchIdle"), TEXT("CrouchWalk"),
		TEXT("BowDraw"), TEXT("BowRecoil"), TEXT("AimIdle"), TEXT("AimWalkF"), TEXT("AimWalkB"), TEXT("AimWalkL"), TEXT("AimWalkR"),
		TEXT("WeightedRun"), TEXT("ChestBlock"), TEXT("Drink"),
		TEXT("HeavySwing"), TEXT("SlashWide"), TEXT("MinePick"), TEXT("CrossAim"), TEXT("CrossFire"), TEXT("CrossReload"), TEXT("CrossIdle"), TEXT("FishCast"), TEXT("FishIdle"), TEXT("Gather"), TEXT("PickUp"), TEXT("ClimbLadder"), TEXT("SitChair"), TEXT("SlideHold"), TEXT("SlashCombo"), TEXT("GreatCombo"),
		TEXT("WallHang"), TEXT("WallUp"), TEXT("WallDown"), TEXT("ShimmyL"), TEXT("ShimmyR"), TEXT("HopUp"), TEXT("HopDown"), TEXT("HopL"), TEXT("HopR"), TEXT("LedgeUp"), TEXT("VaultOver"), TEXT("ClimbOnto"), TEXT("VaultTwo"),
		TEXT("Swimming"), TEXT("TreadWater"),
		TEXT("EmoteWave"), TEXT("EmoteBow"), TEXT("EmoteCheer"), TEXT("EmoteClap"), TEXT("EmoteDance"), TEXT("EmoteSit"), TEXT("EmotePoint"), TEXT("EmoteSalute"),   // (emotes, 2026-11-18: JeebEmotes.h)
		TEXT("CastWand"), TEXT("CastPush"), TEXT("CastUp"),
		TEXT("TrollIdle"), TEXT("TrollWalk"), TEXT("TrollRun"), TEXT("TrollThrow"), TEXT("TrollSmash"), TEXT("TrollBackhand") };   // (the troll's own Mixamo clips, 2026-12-05: Mutant Breathing Idle, Mutant Walking, Mutant Run, Throw)   // (the wand's and staff's casts, 2026-11-18: KnightAnimatorCast.cpp)

	FVector ToRotVec(const FQuat& Q0)
	{
		FQuat Q = Q0;
		if (Q.W < 0.f) { Q.X = -Q.X; Q.Y = -Q.Y; Q.Z = -Q.Z; Q.W = -Q.W; }
		const FVector V(Q.X, Q.Y, Q.Z);
		const float S = V.Size();
		if (S < 1e-5f) return V * 2.f;
		return V * (2.f * FMath::Atan2(S, Q.W) / S);
	}
	FQuat FromRotVec(const FVector& V)
	{
		const float A = V.Size();
		if (A < 1e-5f) return FQuat(V.X * 0.5f, V.Y * 0.5f, V.Z * 0.5f, 1.f).GetNormalized();
		return FQuat(V / A, A);
	}
	FQuat Nlerp(const FQuat& A, const FQuat& B, float W)
	{
		const float S = (A | B) < 0.f ? -1.f : 1.f;
		FQuat Q(A.X + (B.X * S - A.X) * W, A.Y + (B.Y * S - A.Y) * W, A.Z + (B.Z * S - A.Z) * W, A.W + (B.W * S - A.W) * W);
		Q.Normalize();
		return Q;
	}
}

// ---------------- Clips ----------------

namespace
{
	FString BakedPath() { return FPaths::ProjectContentDir() / TEXT("Data/KnightClips.bin"); }
	constexpr int32 BakedVersion = 1;
	const TCHAR* const SuitMeshPath = TEXT("/Game/NewSuit/SK_NewSuit.SK_NewSuit");
}

const FClipLib& FClipLib::Get()
{
	static const FClipLib Lib;
	return Lib;
}

FClipLib::FClipLib()
{
	const double LoadFrom = FPlatformTime::Seconds();
	bool bLoaded = false;
#if WITH_EDITOR
	// (the editor keeps the file up to date: new clips imported since it was written, or none yet)
	if (!BakeIsStale()) bLoaded = LoadBaked();
	if (!bLoaded && BakeFromAssets()) { SaveBaked(); bLoaded = true; }
	if (!bLoaded) bLoaded = LoadBaked();
#else
	bLoaded = LoadBaked();
#endif
	if (!bLoaded) { UE_LOG(LogTemp, Error, TEXT("JEEBANIM no clips: Content/Data/KnightClips.bin is missing")); return; }
	Finalize();
	bReady = Clips.Contains(TEXT("Rest"));
	UE_LOG(LogTemp, Log, TEXT("JEEBANIM %d clips, %d bones, %d moves, %.0f ms to load"), Clips.Num(), Parents.Num(), Moves.Num(), (FPlatformTime::Seconds() - LoadFrom) * 1000.0);
}

// The skeleton and every clip as plain numbers: no engine assets, so a cooked server (which strips animations) can read it as well
bool FClipLib::LoadBaked()
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *BakedPath(), FILEREAD_Silent)) return false;
	FMemoryReader Ar(Bytes, true);
	int32 Version = 0;
	Ar << Version;
	if (Version != BakedVersion) return false;
	Ar << BoneName << Parents << RefPos << RefRot;
	int32 NumClips = 0;
	Ar << NumClips;
	const int32 N = Parents.Num();
	for (int32 c = 0; c < NumClips; ++c)
	{
		TUniquePtr<FClip> C = MakeUnique<FClip>();
		Ar << C->Name << C->NumFrames << C->Len << C->Rot << C->HipPos;
		if (Ar.IsError() || C->Rot.Num() != C->NumFrames * N) return false;
		FClip* Raw = C.Get();
		ClipStore.Add(MoveTemp(C));
		Clips.Add(Raw->Name, Raw);
	}
	return !Ar.IsError() && N > 0;
}

void FClipLib::Finalize()
{
	const int32 N = Parents.Num();
	UpperMask.Init(0, N);
	for (int32 i = 0; i < B_Count; ++i)
	{
		Bone[i] = INDEX_NONE;
		for (int32 b = 0; b < N; ++b)
		{
			const FString& Nm = BoneName[b];
			if (Nm == BoneNames[i] || Nm.EndsWith(FString(TEXT(":")) + BoneNames[i])) { Bone[i] = b; break; }
		}
		if (Bone[i] == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("JEEBANIM no bone %s"), BoneNames[i]); return; }
	}
	for (int32 i = Spine; i <= RHand; ++i) UpperMask[Bone[i]] = 1;
	ComputeRest();
	// (his own walk rides high against the rest pose: this puts its planted foot on the floor)
	if (FClip* const* W = Clips.Find(TEXT("Walking"))) for (FVector& H : (*W)->HipPos) H.Z -= 3.9f;
	for (TUniquePtr<FClip>& C : ClipStore) Measure(*C);
	LoadMoves();
	SolveGear();
	// Test pictures (-SuitLogClips): where the hand and foot go through each move's clip, the way to read off KnightMoves.csv's numbers
	if (FParse::Param(FCommandLine::Get(), TEXT("SuitLogClips")))
	{
		FPose P; P.Rot = RefRot; P.Hip = RefPos[Bone[Hips]];
		FString Rest = TEXT("JEEBSKEL bones at the bind pose, fwd,right,up:");
		for (int32 i = 0; i < B_Count; ++i) { const FVector X = BindInGame(P, i).GetLocation(); Rest += FString::Printf(TEXT(" %s %.0f,%.0f,%.0f"), BoneNames[i], X.X, X.Y, X.Z); }
		UE_LOG(LogTemp, Log, TEXT("%s"), *Rest);
		if (const FClip* RC = Find(TEXT("Rest")))
		{
			Sample(*RC, 0.f, P, false);
			Rest = TEXT("JEEBSKEL bones at rest, fwd,right,up:");
			for (int32 i = 0; i < B_Count; ++i) { const FVector X = BindInGame(P, i).GetLocation(); Rest += FString::Printf(TEXT(" %s %.0f,%.0f,%.0f"), BoneNames[i], X.X, X.Y, X.Z); }
			UE_LOG(LogTemp, Log, TEXT("%s"), *Rest);
		}
		for (const TPair<FString, FMove>& It : Moves)
			if (const FClip* C = Find(*It.Value.Clip))
			{
				FString Line = FString::Printf(TEXT("JEEBPATH %s %s (%.2f s; time: hand fwd,right,up / foot R up,fwd / hip up,fwd):"), *It.Key, *It.Value.Clip, C->Len);
				for (float T = 0.f; T <= C->Len + 0.001f; T += 0.1f)
				{
					Sample(*C, T, P, false);
					const FVector H = BonePos(P, RHand), F = BonePos(P, RFoot);
					Line += FString::Printf(TEXT(" | %.1f: %.0f,%.0f,%.0f / %.0f,%.0f / %.0f,%.0f"), T, H.Y, H.X, H.Z, F.Z, F.Y, P.Hip.Z, P.Hip.Y);
				}
				UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
			}
	}
}

#if WITH_EDITOR
bool FClipLib::BakeIsStale() const
{
	const FDateTime Baked = IFileManager::Get().GetTimeStamp(*BakedPath());
	if (Baked == FDateTime::MinValue()) return true;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(FPaths::ProjectContentDir() / TEXT("NewSuit/Clips/*.uasset")), true, false);
	for (const FString& F : Files)
		if (IFileManager::Get().GetTimeStamp(*(FPaths::ProjectContentDir() / TEXT("NewSuit/Clips") / F)) > Baked) return true;
	return IFileManager::Get().GetTimeStamp(*(FPaths::ProjectContentDir() / TEXT("NewSuit/SK_NewSuit.uasset"))) > Baked;
}

bool FClipLib::BakeFromAssets()
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, SuitMeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh) return false;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const int32 N = Ref.GetNum();
	BoneName.SetNum(N); Parents.SetNum(N); RefPos.SetNum(N); RefRot.SetNum(N);
	TArray<FName> Names;
	Names.SetNum(N);
	for (int32 b = 0; b < N; ++b)
	{
		Names[b] = Ref.GetBoneName(b);
		BoneName[b] = Names[b].ToString();
		Parents[b] = Ref.GetParentIndex(b);
		RefPos[b] = Ref.GetRefBonePose()[b].GetLocation();
		RefRot[b] = Ref.GetRefBonePose()[b].GetRotation();
	}
	for (const TCHAR* Nm : ClipNames) LoadClipAsset(Nm, TEXT("/Game/NewSuit/Clips/A_"), Names);
	LoadClipAsset(TEXT("Rest"), TEXT("/Game/NewSuit/A_"), Names);
	LoadClipAsset(TEXT("Walking"), TEXT("/Game/NewSuit/A_"), Names);
	return Clips.Contains(TEXT("Rest"));
}

const FClip* FClipLib::LoadClipAsset(const FString& Name, const TCHAR* Folder, const TArray<FName>& Names)
{
	const FString Path = FString(Folder) + Name + TEXT(".A_") + Name;
	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Seq || !Seq->GetSkeleton()) return nullptr;
	TUniquePtr<FClip> C = MakeUnique<FClip>();
	C->Name = Name;
	C->Len = FMath::Max(Seq->GetPlayLength(), 0.0333f);
	C->NumFrames = FMath::Max(FMath::RoundToInt(C->Len * 30.f) + 1, 2);
	const int32 N = Parents.Num();
	C->Rot.SetNum(C->NumFrames * N);
	C->HipPos.SetNum(C->NumFrames);
	const FReferenceSkeleton& SkelRef = Seq->GetSkeleton()->GetReferenceSkeleton();
	TArray<int32> Track;
	Track.SetNum(N);
	int32 HipB = INDEX_NONE;
	for (int32 b = 0; b < N; ++b)
	{
		Track[b] = SkelRef.FindBoneIndex(Names[b]);
		if (BoneName[b] == BoneNames[Hips] || BoneName[b].EndsWith(FString(TEXT(":")) + BoneNames[Hips])) HipB = b;
	}
	for (int32 f = 0; f < C->NumFrames; ++f)
	{
		const double T = C->Len * f / (C->NumFrames - 1);
		const FAnimExtractContext Ctx(T, false);
		for (int32 b = 0; b < N; ++b)
		{
			FTransform X;
			if (Track[b] != INDEX_NONE) Seq->GetBoneTransform(X, FSkeletonPoseBoneIndex(Track[b]), Ctx, false);
			else { X.SetRotation(RefRot[b]); X.SetLocation(RefPos[b]); }
			C->Rot[f * N + b] = X.GetRotation();
			if (b == HipB) C->HipPos[f] = X.GetLocation();
		}
	}
	FClip* Raw = C.Get();
	ClipStore.Add(MoveTemp(C));
	Clips.Add(Name, Raw);
	return Raw;
}

void FClipLib::SaveBaked() const
{
	TArray<uint8> Bytes;
	FMemoryWriter Ar(Bytes, true);
	int32 Version = BakedVersion;
	Ar << Version;
	FClipLib& Me = const_cast<FClipLib&>(*this);   // (the writer's << takes references; nothing is changed)
	Ar << Me.BoneName << Me.Parents << Me.RefPos << Me.RefRot;
	// (in a fixed order, so the same clips always make the same file)
	TArray<FClip*> Order;
	for (const TUniquePtr<FClip>& C : ClipStore) Order.Add(C.Get());
	Order.Sort([](const FClip& A, const FClip& B) { return A.Name < B.Name; });
	int32 NumClips = Order.Num();
	Ar << NumClips;
	for (FClip* C : Order) Ar << C->Name << C->NumFrames << C->Len << C->Rot << C->HipPos;
	FFileHelper::SaveArrayToFile(Bytes, *BakedPath());
	UE_LOG(LogTemp, Log, TEXT("JEEBANIM baked %d clips to KnightClips.bin (%d KB)"), NumClips, Bytes.Num() / 1024);
}
#endif

// How fast the planted foot moves, and when each foot is under him. All clips are in place, so a planted foot slides back under
// the body at exactly the speed the body should cover the ground.
void FClipLib::Measure(FClip& C)
{
	const int32 N = Parents.Num();
	FPose P;
	P.Rot.SetNum(N);
	TArray<FVector> L, R;
	L.SetNum(C.NumFrames); R.SetNum(C.NumFrames);
	float BestL = -1e9f, BestR = -1e9f;
	float MinL = 1e9f, MinR = 1e9f;
	for (int32 f = 0; f < C.NumFrames; ++f)
	{
		FMemory::Memcpy(P.Rot.GetData(), &C.Rot[f * N], sizeof(FQuat) * N);
		P.Hip = C.HipPos[f];
		L[f] = BonePos(P, LFoot);
		R[f] = BonePos(P, RFoot);
		MinL = FMath::Min(MinL, float(L[f].Z)); MinR = FMath::Min(MinR, float(R[f].Z));
		const float T = C.Len * f / (C.NumFrames - 1);
		if (float(R[f].Z - L[f].Z) > BestL) { BestL = R[f].Z - L[f].Z; C.MarkL = T; }
		if (float(L[f].Z - R[f].Z) > BestR) { BestR = L[f].Z - R[f].Z; C.MarkR = T; }
	}
	const float Df = C.Len / (C.NumFrames - 1);
	TArray<float> V;
	for (int32 f = 0; f + 1 < C.NumFrames; ++f)
	{
		if (L[f].Z < MinL + 3.f && L[f + 1].Z < MinL + 3.f) V.Add(FVector2D(L[f + 1] - L[f]).Size() / Df);
		if (R[f].Z < MinR + 3.f && R[f + 1].Z < MinR + 3.f) V.Add(FVector2D(R[f + 1] - R[f]).Size() / Df);
	}
	if (V.Num()) { V.Sort(); C.FootSpeed = V[V.Num() / 2]; }
	C.ContactL.SetNum(C.NumFrames); C.ContactR.SetNum(C.NumFrames);
	for (int32 f = 0; f < C.NumFrames; ++f) { C.ContactL[f] = L[f].Z < MinL + 5.f ? 1 : 0; C.ContactR[f] = R[f].Z < MinR + 5.f ? 1 : 0; }   // (5 cm: at 3 the touch-down frames slid before the lock caught them)
}

// Content/Data/KnightMoves.csv: Move,Clip,ClipStart,ClipHit,ClipFollow,ClipEnd,LegsFull,Blend,HipLock,SpineKeep
void FClipLib::LoadMoves()
{
	Moves.Reset();
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/KnightMoves.csv")))) { UE_LOG(LogTemp, Warning, TEXT("JEEBANIM no KnightMoves.csv")); return; }
	for (int32 i = 1; i < Lines.Num(); ++i)
	{
		TArray<FString> F;
		Lines[i].ParseIntoArray(F, TEXT(","), false);
		if (F.Num() < 8 || F[0].IsEmpty() || F[0].StartsWith(TEXT("#"))) continue;
		FMove M;
		M.Clip = F[1];
		M.ClipStart = FCString::Atof(*F[2]); M.ClipHit = FCString::Atof(*F[3]); M.ClipFollow = FCString::Atof(*F[4]); M.ClipEnd = FCString::Atof(*F[5]);
		M.LegsFull = FCString::Atof(*F[6]); M.Blend = FCString::Atof(*F[7]);
		if (F.Num() > 8) M.HipLock = FCString::Atof(*F[8]);
		if (F.Num() > 9) M.SpineKeep = FCString::Atof(*F[9]);
		Moves.Add(F[0], M);
	}
}

// ---------------- Sampling and blending ----------------

void FClipLib::Sample(const FClip& C, float T, FPose& Out, bool bLoop) const
{
	const int32 N = Parents.Num();
	float U = bLoop ? FMath::Fmod(T, C.Len) : FMath::Clamp(T, 0.f, C.Len);
	if (U < 0.f) U += C.Len;
	const float Fr = U / C.Len * (C.NumFrames - 1);
	const int32 F0 = FMath::Min(FMath::FloorToInt(Fr), C.NumFrames - 1), F1 = FMath::Min(F0 + 1, C.NumFrames - 1);
	const float W = Fr - F0;
	const FQuat* A = &C.Rot[F0 * N];
	const FQuat* B = &C.Rot[F1 * N];
	for (int32 b = 0; b < N; ++b) Out.Rot[b] = Nlerp(A[b], B[b], W);
	Out.Hip = FMath::Lerp(C.HipPos[F0], C.HipPos[F1], W);
}

float FClipLib::PhaseTime(const FClip& C, float P) const
{
	const float GapLR = FMath::Fmod(C.MarkR - C.MarkL + C.Len, C.Len);
	const float GapRL = C.Len - GapLR;
	return P < 0.5f ? C.MarkL + P * 2.f * GapLR : C.MarkR + (P - 0.5f) * 2.f * GapRL;
}

void FClipLib::Accum(const FPose& P, float W, FPose& Sum, float& SumW) const
{
	if (W <= 0.f) return;
	const int32 N = Parents.Num();
	if (SumW <= 0.f)
	{
		for (int32 b = 0; b < N; ++b) { const FQuat& Q = P.Rot[b]; Sum.Rot[b] = FQuat(Q.X * W, Q.Y * W, Q.Z * W, Q.W * W); }
		Sum.Hip = P.Hip * W;
	}
	else
	{
		for (int32 b = 0; b < N; ++b)
		{
			const FQuat& Q = P.Rot[b];
			const float S = (Sum.Rot[b] | Q) < 0.f ? -W : W;
			Sum.Rot[b].X += Q.X * S; Sum.Rot[b].Y += Q.Y * S; Sum.Rot[b].Z += Q.Z * S; Sum.Rot[b].W += Q.W * S;
		}
		Sum.Hip += P.Hip * W;
	}
	SumW += W;
}

void FClipLib::Finish(FPose& Sum, float SumW) const
{
	for (FQuat& Q : Sum.Rot) Q.Normalize();
	if (SumW > 0.f) Sum.Hip /= SumW;
}

// The raised shield: the clip's forearm points straight at it, fingers first. Turned this far it lies across behind the shield, towards his right, as a shield is worn.
static FQuat GuardForeTurn() { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(50.f)); }

// The turn of a bone's parent in the mesh's own space
FQuat FClipLib::ParentRot(const FPose& P, int32 B) const
{
	FQuat Q = FQuat::Identity;
	for (int32 p = Parents[Bone[B]]; p != INDEX_NONE; p = Parents[p]) Q = P.Rot[p] * Q;
	return Q;
}

// Turns one bone by Q as seen in the mesh's space (up is up, whatever the bones above it are doing)
void FClipLib::TurnInMesh(FPose& P, int32 B, const FQuat& Q) const
{
	const FQuat Pa = ParentRot(P, B);
	P.Rot[Bone[B]] = (Pa.Inverse() * Q * Pa * P.Rot[Bone[B]]).GetNormalized();
}

FVector FClipLib::BonePos(const FPose& P, int32 B, FQuat* OutRot) const
{
	const int32 Start = Bone[B];
	FVector Pos = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	for (int32 b = Start; b != INDEX_NONE; b = Parents[b])
	{
		const FVector Local = (b == Bone[Hips]) ? P.Hip : RefPos[b];
		Pos = P.Rot[b].RotateVector(Pos) + Local;
		Rot = P.Rot[b] * Rot;
	}
	if (OutRot) *OutRot = Rot;
	return Pos;
}

// Puts Over on Base: Upper for the bones above the waist, Lower for the hips and legs. The waist is kept in the mesh's frame: when the
// legs stay with Base, the chest still faces the way Over's chest faces, not the way Base's hips happen to swing.
void FClipLib::Overlay(FPose& B, const FPose& O, float Upper, float Lower) const
{
	const int32 N = Parents.Num();
	const int32 HipB = Bone[Hips], SpineB = Bone[Spine];
	const FQuat BaseHip = B.Rot[HipB], OverHip = O.Rot[HipB];
	const FQuat FinalHip = Lower > 0.f ? Nlerp(BaseHip, OverHip, Lower) : BaseHip;
	const FQuat SpineWant = FinalHip.Inverse() * (OverHip * O.Rot[SpineB]);
	const FQuat SpineKeep = FinalHip.Inverse() * (BaseHip * B.Rot[SpineB]);
	for (int32 b = 0; b < N; ++b)
	{
		if (b == SpineB || b == HipB) continue;
		const float W = UpperMask[b] ? Upper : Lower;
		if (W > 0.f) B.Rot[b] = Nlerp(B.Rot[b], O.Rot[b], W);
	}
	B.Rot[HipB] = FinalHip;
	B.Rot[SpineB] = Nlerp(SpineKeep, SpineWant, Upper);
	if (Lower > 0.f) B.Hip = FMath::Lerp(B.Hip, O.Hip, Lower);
}

// ---------------- Locomotion ----------------
// One phase for every direction and speed: 0 = the left foot under him, 0.5 = the right. It moves by distance covered, so
// whatever the mix of clips, the planted foot keeps pace with the ground. Standing is its own pose; starts and stops are inertial blends.
// (at file scope since 2026-12-07, so -ExecCmds can set it at the start; it was registered only when he first ran)
static TAutoConsoleVariable<float> CVarKnightRunStride(TEXT("jeeb.Knight.RunStride"), 1.7f,
	TEXT("The knight's and wizard's run and sprint: strides lengthened up to this much so the planted foot keeps pace with the ground (1 or 0: off, the old gliding run)."), ECVF_Default);
void FKnightAnimator::Locomotion(float Dt, const FInput& In, FPose& Out)
{
	const FVector V = In.Vel;
	const float Speed = FVector2D(V.X, V.Y).Size();
	SmSpeed = FMath::FInterpTo(SmSpeed, Speed, Dt, 9.f);
	const bool bMoveNow = Speed > (bMoving ? 12.f : 25.f);
	if (bMoveNow != bMoving)
	{
		bMoving = bMoveNow;
		if (bMoving)
		{
			// the first step: start with one foot under him and the other swinging through, so it steps off at once. Every start uses the other foot.
			Phase = bPhaseLeft ? 0.f : 0.5f;
			bPhaseLeft = !bPhaseLeft;
			if (SmSpeed < 150.f) SmSpeed = FMath::Min(Speed, 230.f);
			// (from standing he sets off straight in the way he means to go, not swinging round through the other ways from where he last went)
			const FVector Lv = In.Rot.UnrotateVector(FVector(V.X, V.Y, 0.f));
			if (Speed > 1.f) { DirF = Lv.X / Speed; DirR = Lv.Y / Speed; }
			bLocoHand = false;
			TrollLocked[0] = TrollLocked[1] = false; TrollLiftT[0] = TrollLiftT[1] = 9.f;   // (no stale foot pin from the last time he moved)
		}
	}
	// the arms: what he holds
	const int32 Kind = In.Kind;
	const bool bBow = JeebItems::IsDrawnBow(Kind);
	float SumW = 0.f;
	if (!bMoving)
	{
		IdleT += Dt;
		// Just after a fight he stays on guard a moment, in the stance the sword clips start and end in, so one move runs into the next
		// without his feet moving; then he eases back to rest
		bOnGuard = CombatT > 0.f && !bBow && Kind != JeebItems::K_Staff;   // (2026-11-18: the staff has no sword stance; after a cast he stands at rest, the staff upright, the left arm down)
		// (2026-12-08: not the troll: the knight's crouched sword guard after his blows was half of his hunch; he stands in his own upright rest)
		if (bOnGuard && !(L.bTroll && TrollClipsOn() && TrollUprightGuard()))
			if (const FClip* G = Get(TEXT("Idle_SS"))) { Sample(*G, IdleT, Out, true); return; }
		// (2026-12-05, owner: "redo all the troll movement with mixamo") the troll stands in his own brute's idle (Mixamo Mutant Breathing Idle)
		if (L.bTroll && TrollClipsOn())
			if (const FClip* TI = Get(TEXT("TrollIdle"))) { Sample(*TI, IdleT, Out, true); TrollIdleTall(Out, *TI); return; }   // (the mutant stoops far over: most of it taken out, owner 2026-11-27 "remove the hunch")
		// Standing: the rest pose the owner chose (hands almost at his hips), breathing on top
		if (const FClip* C = Get(TEXT("Rest"))) Sample(*C, 0.f, Out, false);
		if (const FClip* I = Get(TEXT("Idle")))
		{
			Sample(*I, IdleT, Scratch, true);
			const int32 N = Parents.Num();
			const FQuat* Zero = &I->Rot[0];
			for (int32 i = Spine; i <= Head; ++i)
			{
				const int32 b = Bone[i];
				const FQuat Delta = Scratch.Rot[b] * Zero[b].Inverse();
				Out.Rot[b] = (Nlerp(FQuat::Identity, Delta, 0.5f) * Out.Rot[b]).GetNormalized();
			}
			for (const int32 i : { LArm, RArm })
			{
				const int32 b = Bone[i];
				const FQuat Delta = Scratch.Rot[b] * Zero[b].Inverse();
				Out.Rot[b] = (Nlerp(FQuat::Identity, Delta, 0.25f) * Out.Rot[b]).GetNormalized();
			}
		}
		return;
	}
	// the way he is going, in his own frame (strafe mode: he faces the camera; hips and legs turn up to 45 degrees toward the way he goes, as the old pose does)
	const FVector LV = In.Rot.UnrotateVector(FVector(V.X, V.Y, 0.f));
	if (Speed > 1.f)
	{
		const float Rate = 11.f;
		DirF = FMath::FInterpTo(DirF, LV.X / Speed, Dt, Rate);
		DirR = FMath::FInterpTo(DirR, LV.Y / Speed, Dt, Rate);
	}
	const float LegYaw = In.LegYaw;
	const float Ang = FMath::RadiansToDegrees(FMath::Atan2(DirR, DirF)) - LegYaw;
	const float CosA = FMath::Cos(FMath::DegreesToRadians(Ang)), SinA = FMath::Sin(FMath::DegreesToRadians(Ang));
	float WD[4] = { FMath::Max(CosA, 0.f), FMath::Max(SinA, 0.f), FMath::Max(-CosA, 0.f), FMath::Max(-SinA, 0.f) };   // ahead, right, back, left
	const float WS = WD[0] + WD[1] + WD[2] + WD[3];
	for (float& W : WD) W /= FMath::Max(WS, 0.01f);
	// walk, run and sprint by speed
	const float URun = FMath::SmoothStep(230.f, 400.f, SmSpeed);
	const float USprint = WD[0] > 0.7f ? FMath::SmoothStep(560.f, 700.f, SmSpeed) : 0.f;

	// (ahead he walks upright and runs on WeightedRun: arms bent in at the ribs, feet close but not in one line, owner 2026-11-05; the sword-and-shield clips only for going sideways and backing up)
	const TCHAR* Names[9] = { TEXT("Walking"), TEXT("WalkR_SS"), TEXT("WalkBack_SS"), TEXT("WalkL_SS"), TEXT("WeightedRun"), TEXT("RunR_SS"), TEXT("RunBack_SS"), TEXT("RunL_SS"), TEXT("Sprint") };
	const bool bTrollGait = L.bTroll && TrollClipsOn() && Get(TEXT("TrollRun")) && Get(TEXT("TrollWalk"));
	if (bTrollGait)   // (the troll's Mixamo walk and run; the run is his sprint too)
	{ Names[0] = TEXT("TrollWalk"); Names[4] = TEXT("TrollRun"); Names[8] = TEXT("TrollRun"); }
	float W[9];
	for (int32 i = 0; i < 4; ++i) { W[i] = WD[i] * (1.f - URun) * (1.f - USprint); W[i + 4] = WD[i] * URun * (1.f - USprint); }
	W[8] = USprint;
	// the distance one full cycle covers, for this mix
	float Stride = 0.f, TotalW = 0.f;
	const FClip* Use[9];
	for (int32 i = 0; i < 9; ++i)
	{
		Use[i] = W[i] > 0.001f ? Get(Names[i]) : nullptr;
		if (Use[i] && Use[i]->FootSpeed > 10.f) { Stride += W[i] * Use[i]->FootSpeed * Use[i]->Len; TotalW += W[i]; }
	}
	if (TotalW > 0.f) Stride /= TotalW; else Stride = 200.f;
	// (2026-12-06) the troll's drawn feet cover a different distance per cycle than the clips' measured stride: each gait's stride is scaled
	// by its measured fit (Tuning.ini TrollStrideFit*, from the pose check's "footsweep" ratio), so the cycle rate and the long-stride
	// stretch both come out right and the planted foot keeps pace with the ground
	if (L.bTroll)
	{
		const auto& Tn = JeebTune::V();
		const float WWalk = W[0] + W[1] + W[2] + W[3], WRun = W[4] + W[5] + W[6] + W[7], WSum = FMath::Max(WWalk + WRun + W[8], 0.001f);
		Stride *= (WWalk * Tn.TrollStrideFitWalk + WRun * Tn.TrollStrideFitRun + W[8] * Tn.TrollStrideFitSprint) / WSum;
	}
	// (never plays faster or slower than looks right)
	float CycleLen = 0.f;
	for (int32 i = 0; i < 9; ++i) if (Use[i]) CycleLen += W[i] * Use[i]->Len;
	CycleLen = FMath::Max(CycleLen / FMath::Max(TotalW, 0.01f), 0.1f);
	// (the troll's rush is 3x the knight's sprint, 2199 cm/s: at the 1.45x cap his feet slid about half the ground speed, so his cap lets the
	// cycle keep pace with the ground; 2026-11-27)
	float Rate = FMath::Clamp(Speed / FMath::Max(Stride, 1.f), 0.45f / CycleLen, (L.bTroll ? 4.5f : 1.45f) / CycleLen);   // (troll 4.5 since 2026-12-06: at 3.2 the rush's measured stride fit could not speed the cycle up)
	// The run plays 10% slower than the distance it covers asks for (owner, 2026-11-15); the run's ground speed is unchanged, so its
	// feet glide about 10% of the foot speed (log JEEBRUNRATE). The sprint and the walk keep their distance-timed rate.
	{
		const float RunShare = FMath::Clamp(W[4] + W[5] + W[6] + W[7], 0.f, 1.f);
		const float RateBefore = Rate;
		Rate *= 1.f - 0.10f * RunShare;
		static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));
		static float LogT = 0.f;
		if (bLog && (RunShare > 0.9f || USprint > 0.9f) && (LogT += Dt) > 1.f) { LogT = 0.f; UE_LOG(LogTemp, Log, TEXT("JEEBRUNRATE sprint %d speed %.0f stride %.0f cycle %.2f s: rate %.3f -> %.3f cycles/s (was period %.3f s, now %.3f s)"), USprint > 0.9f ? 1 : 0, Speed, Stride, CycleLen, RateBefore, Rate, 1.f / RateBefore, 1.f / Rate); }
	}
	// The troll's step rate (owner 2026-12-02: "at full sprint I want the troll to take slower steps by about 50% (and everything in between),
	// his legs move too fast"): from the clips' own rate standing, to TrollStepAtRun at his running speed, to TrollStepAtSprint at the rush's
	// top. The ground speed is the same, so his strides are lengthened by as much as it takes for the planted foot to keep pace (TrollStride).
	const float ForwardGait = W[0] + W[4] + W[8];
	float TrollMul = 1.f;
	if (L.bTroll)
	{
		const auto& Tn = JeebTune::V();
		const float Walk = FMath::Max(Tn.TrollWalkSpeed, 50.f), Top = FMath::Max(Tn.TrollSprintSpeed, Walk + 1.f);
		const float Step = Speed <= Walk ? FMath::Lerp(1.f, Tn.TrollStepAtRun, Speed / Walk) : FMath::Lerp(Tn.TrollStepAtRun, Tn.TrollStepAtSprint, FMath::Clamp((Speed - Walk) / (Top - Walk), 0.f, 1.f));
		Rate *= FMath::Clamp(Step, 0.3f, 1.f);
		if (bTrollGait && !In.bFalling)
			Rate /= FMath::Lerp(1.f, FMath::Max(1.f, Tn.TrollStrideLength), ForwardGait * (1.f - USprint));
		TrollMul = FMath::Clamp((Speed / FMath::Max(Stride, 1.f)) / FMath::Max(Rate, 0.01f), 1.f, 2.6f);   // (what the cycle now covers against the ground)
	}
	// (2026-12-06 polish, agent creatures) the knight's and wizard's run: the run clip's stride is a jog's (163 cm a cycle at 0.87 s), so at
	// 500 cm/s the 1.45x cadence cap left the planted foot sweeping back at 284 cm/s (pose check "footsweep ... run ratio 0.568": the feet
	// slid 43%). Instead of a faster cadence the strides are lengthened (the troll's TrollStride, with its planted-foot lock) by what the
	// cycle still falls short, up to jeeb.Knight.RunStride (1.7; 0 or 1 = off), so the legs keep their owner-set pace and the feet stay put.
	bool bKnightStride = false;
	if (!L.bTroll)
	{
		const float MaxM = CVarKnightRunStride.GetValueOnAnyThread();
		const float Share = FMath::Clamp(W[4] + W[5] + W[6] + W[7] + W[8], 0.f, 1.f);
		if (MaxM > 1.f && Share > 0.01f)
		{
			const float Need = FMath::Clamp((Speed / FMath::Max(Stride, 1.f)) / FMath::Max(Rate, 0.01f), 1.f, MaxM);
			TrollMul = FMath::Lerp(1.f, Need, Share);
			bKnightStride = TrollMul > 1.005f;
		}
	}
	// In the air nothing pushes on the ground, so the legs have no stride to keep up with: they carry on at half their pace and settle back on landing (owner, 2026-11-05; 50% more on 2026-11-06)
	AirLegs = FMath::FInterpTo(AirLegs, In.bFalling ? 0.5f : 1.f, Dt, In.bFalling ? 9.f : 14.f);
	Phase = FMath::Fmod(Phase + Rate * AirLegs * Dt, 1.f);
	// (2026-12-06) each foot's ground contact at this phase, from the clips' measured contact curves (FClip::ContactL/R), mixed like the pose:
	// the troll's planted-foot lock pins a foot while this is over a half (TrollStride)
	if (L.bTroll || bKnightStride)
	{
		float CW[2] = { 0.f, 0.f }, Tot = 0.f;
		for (int32 i = 0; i < 9; ++i)
			if (Use[i] && W[i] > 0.001f && Use[i]->ContactL.Num() == Use[i]->NumFrames && Use[i]->NumFrames > 1)
			{
				const int32 f = FMath::Clamp(FMath::RoundToInt(PhaseTime(*Use[i], Phase) / FMath::Max(Use[i]->Len, 0.01f) * (Use[i]->NumFrames - 1)), 0, Use[i]->NumFrames - 1);
				CW[0] += W[i] * Use[i]->ContactL[f]; CW[1] += W[i] * Use[i]->ContactR[f]; Tot += W[i];
			}
		TrollContact[0] = Tot > 0.f ? CW[0] / Tot : 0.f; TrollContact[1] = Tot > 0.f ? CW[1] / Tot : 0.f;
		TrollCycleRate = Rate * AirLegs;
	}

	for (int32 i = 0; i < 9; ++i)
		if (Use[i] && W[i] > 0.001f)
		{
			Sample(*Use[i], PhaseTime(*Use[i], Phase), Scratch, true);
			Accum(Scratch, W[i], Out, SumW);
		}
	Finish(Out, SumW);
	if (bTrollGait && W[4] + W[8] > 0.001f)
	{
		// Pitch the run's spine over the planted legs, and keep the clip's head carriage.
		const float Lean = FMath::DegreesToRadians(FMath::Clamp(JeebTune::V().TrollRunLean, 0.f, 35.f) * (W[4] + W[8]));
		TurnInMesh(Out, Spine, FQuat(FVector::XAxisVector, -Lean * 0.85f));
		TurnInMesh(Out, Spine2, FQuat(FVector::XAxisVector, -Lean * 0.15f));
		TurnInMesh(Out, Neck, FQuat(FVector::XAxisVector, Lean));
	}
	if (bTrollGait && !In.bFalling && ForwardGait > 0.01f && TrollFootLockOn())
	{
		// The hips turn by LegYaw after the feet are placed. Solve in that frame
		// so a diagonal step still sweeps along the actual ground velocity.
		const FVector Direction = FVector(-LV.Y, LV.X, 0.f).GetSafeNormal().RotateAngleAxis(-LegYaw, FVector::UpVector);
		TrollGaitFeet(Out, Direction, Speed, FMath::Max(URun, USprint), ForwardGait);
		TrollLocked[0] = TrollLocked[1] = false;
		TrollLiftT[0] = TrollLiftT[1] = 9.f;
		TrollStrideDrop = FMath::FInterpTo(TrollStrideDrop, 0.f, Dt, 8.f);
	}
	else if ((L.bTroll || bKnightStride) && !In.bFalling) TrollStride(Out, TrollMul, Speed > 1.f ? FVector(-LV.Y, LV.X, 0.f) / Speed : FVector(0.f, 1.f, 0.f), Speed, Dt);
	else if (!L.bTroll) { TrollLocked[0] = TrollLocked[1] = false; TrollLiftT[0] = TrollLiftT[1] = 9.f; TrollStrideDrop = FMath::FInterpTo(TrollStrideDrop, 0.f, Dt, 8.f); }   // (no stale foot lock when the knight's stride comes back)
	else TrollStrideDrop = FMath::FInterpTo(TrollStrideDrop, 0.f, Dt, 8.f);
	// (the hand differs most between his own walk and the sword-and-shield clips, and a mix of them swings it fast at the halfway point, with a blade in it: it
	// follows at a steady rate instead)
	{
		const int32 HandB = Bone[RHand];
		if (bLocoHand)
		{
			const float MaxTurn = FMath::DegreesToRadians(900.f) * Dt;
			const float Angle = float(LocoHand.AngularDistance(Out.Rot[HandB]));
			if (Angle > MaxTurn) Out.Rot[HandB] = FQuat::Slerp(LocoHand, Out.Rot[HandB], MaxTurn / Angle).GetNormalized();
		}
		LocoHand = Out.Rot[HandB];
		bLocoHand = true;
	}
	// Running, the clip's fist pumps the blade from level to straight up in front of his face: the wrist keeps it steady, out in front and a little up, and only part of the swing shows
	if (!bBow && Kind >= 0)
	{
		const float Steady = 0.8f * FMath::Max(URun, USprint);
		if (Steady > 0.01f)
		{
			FQuat HandRot;
			BonePos(Out, RHand, &HandRot);
			const FVector Dir = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
			static const FVector Want = FVector(-0.2f, 0.92f, 0.34f).GetSafeNormal();   // (in the mesh's frame: -X his right, +Y ahead, +Z up)
			const FQuat Turn = FQuat::FindBetweenNormals(Dir, Want);
			TurnInMesh(Out, RHand, Nlerp(FQuat::Identity, Turn, Steady));
		}
	}
	// The longbow swung too much in a sprint (owner 2026-11-06): the left arm that carries it keeps half of the sprint's swing, the rest is the standing pose (longbow only)
	if (Kind == JeebItems::K_Longbow && USprint > 0.01f)
		if (const FClip* Rs = Get(TEXT("Rest")))
		{
			Sample(*Rs, 0.f, Scratch, false);
			for (const int32 i : { LShoulder, LArm, LFore, LHand }) Out.Rot[Bone[i]] = Nlerp(Out.Rot[Bone[i]], Scratch.Rot[Bone[i]], 0.5f * USprint);
		}
	// The troll's run (owner 2026-11-23: "the troll's arms flail too much when he runs"): both arms keep only part of the clip's swing, the rest is the standing pose (Tuning.ini TrollRunArmCalm)
	if (L.bTroll && !TrollClipsOn() && JeebTune::V().TrollRunArmCalm > 0.f && Kind != JeebItems::K_Longbow)   // (not over his own Mixamo run, 2026-12-05: its arms are a brute's already)
		if (const FClip* Rs = Get(TEXT("Rest")))
		{
			Sample(*Rs, 0.f, Scratch, false);
			const float Calm = FMath::Clamp(JeebTune::V().TrollRunArmCalm, 0.f, 1.f) * FMath::Max(URun, USprint);
			for (const int32 i : { LShoulder, LArm, LFore, RShoulder, RArm, RFore }) Out.Rot[Bone[i]] = Nlerp(Out.Rot[Bone[i]], Scratch.Rot[Bone[i]], Calm);
			// ...and the hands ride up near the chest, never swinging back behind the torso (owner 2026-11-23; Tuning.ini TrollRunArmChest)
			const float Chest = FMath::Clamp(JeebTune::V().TrollRunArmChest, 0.f, 1.f) * FMath::Max(URun, USprint);
			if (Chest > 0.01f)
			{
				FPose Raised = Out;
				// (mesh frame: -X his right, +Y ahead, +Z up; each hand goes in front of the chest, below the shoulder)
				const FVector RS = L.BonePos(Raised, RArm), LS = L.BonePos(Raised, LArm);
				L.ReachTo(Raised, RArm, RFore, RHand, RS + FVector(-12.f, 34.f, -26.f), FVector(-0.6f, -0.2f, -1.f));
				L.ReachTo(Raised, LArm, LFore, LHand, LS + FVector(12.f, 34.f, -26.f), FVector(0.6f, -0.2f, -1.f));
				for (const int32 i : { LArm, LFore, RArm, RFore }) Out.Rot[Bone[i]] = Nlerp(Out.Rot[Bone[i]], Raised.Rot[Bone[i]], Chest);
			}
		}
	// the hips turn toward the way he goes, the chest stays square to the camera
	if (FMath::Abs(LegYaw) > 0.1f)
	{
		const float R = FMath::DegreesToRadians(LegYaw);
		TurnInMesh(Out, Hips, FQuat(FVector::UpVector, R));
		TurnInMesh(Out, Spine, FQuat(FVector::UpVector, -R * 0.45f));
		TurnInMesh(Out, Spine1, FQuat(FVector::UpVector, -R * 0.3f));
		TurnInMesh(Out, Spine2, FQuat(FVector::UpVector, -R * 0.25f));
	}
}

// ---------------- Inertial blending ----------------

void FKnightAnimator::StartBlend(const FPose& Target, float Seconds, float HandSeconds, float LegSeconds)
{
	if (!bHavePrev) return;
	const int32 N = Parents.Num();
	const float Dt = FMath::Max(PrevDt, 0.001f);
	for (int32 b = 0; b < N; ++b)
	{
		OffRot[b] = ToRotVec(Final.Rot[b] * Target.Rot[b].Inverse());
		FVector W = ToRotVec(Final.Rot[b] * PrevFinal.Rot[b].Inverse()) / Dt;
		OffRotV[b] = W.GetClampedToMaxSize(10.f);
	}
	OffHip = Final.Hip - Target.Hip;
	OffHipV = ((Final.Hip - PrevFinal.Hip) / Dt).GetClampedToMaxSize(300.f);
	BlendT = 0.f;
	BlendLambda = 4.7f / FMath::Max(Seconds, 0.02f);   // (down to 5% by then)
	BlendLambdaHand = FMath::Min(BlendLambda, 4.7f / FMath::Max(HandSeconds, 0.02f));
	BlendLambdaLegs = LegSeconds > 0.f ? FMath::Min(BlendLambda, 4.7f / LegSeconds) : BlendLambda;   // (a swing from rest: the arm goes at once, the hips and legs need longer to get under it)
	bBlending = true;
}

void FKnightAnimator::Inertialize(const FPose& Target, FPose& Out, float Dt)
{
	const int32 N = Parents.Num();
	Out.Hip = Target.Hip;
	if (!bBlending)
	{
		for (int32 b = 0; b < N; ++b) Out.Rot[b] = Target.Rot[b];
		return;
	}
	BlendT += Dt;
	const float Lam = BlendLambda, T = BlendT;
	const float LegLam = BlendLambdaLegs;
	const float E = FMath::Exp(-LegLam * T);
	if (FMath::Min(BlendLambdaHand, LegLam) * T > 8.f) bBlending = false;
	for (int32 b = 0; b < N; ++b)
	{
		// (the sword hand turns further than anything else between his own walk and the sword clips, and the blade makes it show: it takes a little longer)
		const float LH = b == Bone[RHand] ? BlendLambdaHand : Lam;
		const FVector Y = (OffRot[b] + (OffRotV[b] + OffRot[b] * LH) * T) * FMath::Exp(-LH * T);
		Out.Rot[b] = (FromRotVec(Y) * Target.Rot[b]).GetNormalized();
	}
	for (const int32 i : { LUp, LLeg, LFoot, LToe, RUp, RLeg, RFoot, RToe })
	{
		const int32 b = Bone[i];
		const FVector Y = (OffRot[b] + (OffRotV[b] + OffRot[b] * LegLam) * T) * E;
		Out.Rot[b] = (FromRotVec(Y) * Target.Rot[b]).GetNormalized();
	}
	Out.Hip = Target.Hip + (OffHip + (OffHipV + OffHip * LegLam) * T) * E;
}

// A low pose can put the point of the sword through the floor: the wrist lifts it just clear, keeping the way it points. Only as much as it takes, and it
// comes and goes with the pose, so it can't be seen happening.
void FKnightAnimator::KeepTipUp(FPose& P, const FInput& In, float Dt)
{
	if (JeebItems::IsShooter(In.Kind)) return;
	constexpr float Clear = 6.f;
	const float Reach = 9.f + WeaponDesign::BladeReach(In.Kind);   // (from the hand to the point)
	FQuat HandRot;
	const FVector HandAt = BonePos(P, JeebAnim::RHand, &HandRot);
	const FVector Dir = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	const float WantZ = FMath::Clamp((Clear - float(HandAt.Z)) / Reach, -1.f, 0.9f);
	const float FlatLen = FVector2D(Dir.X, Dir.Y).Size();
	const float Heading = FlatLen > 0.02f ? FMath::Atan2(float(Dir.Y), float(Dir.X)) : TipHeading;
	if (Dir.Z >= WantZ) { if (FlatLen > 0.3f) TipHeading = Heading; return; }
	// (a blade passing straight down has no real heading, and it can swap sides in a frame: lifted as it stands, the point would flash across. So the heading on the floor turns at the speed of a fast swing, no faster.)
	const float MaxTurn = FMath::DegreesToRadians(2200.f) * Dt;
	TipHeading = FMath::UnwindRadians(TipHeading + FMath::Clamp(FMath::FindDeltaAngleRadians(TipHeading, Heading), -MaxTurn, MaxTurn));
	const FVector Flat(FMath::Cos(TipHeading), FMath::Sin(TipHeading), 0.f);
	const FVector NewDir = Flat * FMath::Sqrt(1.f - WantZ * WantZ) + FVector::UpVector * WantZ;
	TurnInMesh(P, JeebAnim::RHand, FQuat::FindBetweenNormals(Dir, NewDir));
}

// A tool or battle axe has a wide head at the end of its haft where a sword has only a thin point: in the guard and on the way back to it, the sword's clips bring that end up by his cheek.
// The wrist turns just enough to keep the head off the helm, more the closer it would have come, so it never jumps. Chopping and mining have their own hands (TwoHandTool).
void FKnightAnimator::ToolHeadClear(FPose& P, const FInput& In) const
{
	if ((In.Kind != JeebItems::K_Axe && In.Kind != JeebItems::K_Pickaxe && In.Kind != JeebItems::K_BattleAxe) || TwoHandW > 0.f) return;
	constexpr float Need = 34.f;   // (from the helm's middle to the head's: the helm's 14 and the head's 17, and a little air)
	FQuat HandRot;
	const FVector HandAt = BonePos(P, JeebAnim::RHand, &HandRot);
	const FVector Dir = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	const FVector Helm = BonePos(P, JeebAnim::Head) + FVector(0.f, 0.f, 10.f);
	const FVector ToolHead = HandAt + Dir * (WeaponDesign::BladeReach(In.Kind) + 1.f);
	const FVector Away = ToolHead - Helm;
	const float Off = Away.Size();
	if (Off >= Need || Off < 1.f) return;
	TurnInMesh(P, JeebAnim::RHand, FQuat::FindBetweenNormals(Dir, (Helm + Away / Off * Need - HandAt).GetSafeNormal()));
}

// ---------------- The frame ----------------

static TAutoConsoleVariable<float> CVarRideRaise(TEXT("jeeb.Ride.Raise"), 100.f, TEXT("How far (cm) the seated pose is lifted when riding the horse, from the bench seat up to the saddle."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBroomRaise(TEXT("jeeb.Broom.Raise"), 40.f, TEXT("How far (cm) the seated pose is lifted on the wizard's broom (2026-11-22)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBroomHandR(TEXT("jeeb.Broom.HandR"), TEXT("24,-3,4"), TEXT("Right wrist on the broom: cm along the handle from the seat, cm to his left, cm above the handle (2026-11-24)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBroomWristL(TEXT("jeeb.Broom.WristL"), TEXT("-60,0,0"), TEXT("Left hand on the broom (2026-12-02, owner: wrap it round the handle; 2026-12-05 default -60 curls the fingers down over the front): degrees the hand turns after the reach, about his left (+X, curls the fingers under), ahead (+Y), up (+Z), mesh frame."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarBroomHandL(TEXT("jeeb.Broom.HandL"), TEXT("54,-4,2"), TEXT("Left wrist on the broom: cm along the handle from the seat, cm to his left, cm above the handle (2026-11-24)."), ECVF_Default);
static constexpr float GreatLeftBelow = 14.f;   // (the big sword: how far behind the right fist's grip point the left fist's goes, along the grip)

// Polished plate (owner 2026-11-15: "very shiny, reflective like a mirror"): live in Play through jeeb.Armour.Rough (the plate's roughness; the tier's own
// polish from Tiers.csv is overridden) and jeeb.Armour.Shine (brightness of the steel's base colour, 1 = as before; the metal itself is full metal).
// (owner 2026-11-15, later: "the armor is too shiny, please change it back": Rough -1, Glint 0 and jeeb.Sky.Ground 0 are the defaults again; the sliders stay to try)
static TAutoConsoleVariable<float> CVarArmourRough(TEXT("jeeb.Armour.Rough"), 0.1933f, TEXT("Roughness of metal plate armour (0 mirror, 0.3 satin); -1 gives the whole look before 2026-11-15 (every tier as Tiers.csv has it)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarArmourShine(TEXT("jeeb.Armour.Shine"), 0.6702f, TEXT("Brightness of metal plate armour's base colour (1 = the old grey; 2.6 bright polished silver; owner's Save1 default 0.6891, 2026-11-16)."), ECVF_Default);

static TAutoConsoleVariable<float> CVarArmourMetal(TEXT("jeeb.Armour.Metal"), 0.9664f, TEXT("How much of metal plate is pure mirror (1); below 1 some plain lit grey stays where the mirror shows something dark."), ECVF_Default);

static void ApplyDarkLook(UMaterialInstanceDynamic* M, const FLinearColor& Shade);   // (Dark Plate, below at Wear)
static void ApplyPlateLook(UMaterialInstanceDynamic* M, int32 Tier)
{
	const float R = CVarArmourRough.GetValueOnGameThread(), S = CVarArmourShine.GetValueOnGameThread();
	const bool bMetal = JeebItems::TierIsMetal(Tier) && R >= 0.f;   // (Rough -1: the look before 2026-11-15, every tier as Tiers.csv has it)
	M->SetScalarParameterValue(TEXT("MetalScale"), bMetal ? CVarArmourMetal.GetValueOnGameThread() : JeebItems::TierMetal(Tier) * 0.75f);
	M->SetScalarParameterValue(TEXT("TierRough"), bMetal ? R : JeebItems::TierRough(Tier));
	M->SetScalarParameterValue(TEXT("RoughMix"), bMetal ? 0.95f : 0.85f);
	M->SetScalarParameterValue(TEXT("Desat"), 1.f);
	M->SetScalarParameterValue(TEXT("DesatGain"), bMetal ? 2.3f * S : 2.3f);
}

void FKnightAnimator::Update(float Dt, const FInput& In, const FVector& Feet, float ActorYaw)
{
	if (!L.bReady) return;
	CurFeet = Feet; CurYaw = ActorYaw;
	TrollCarryW = FMath::FInterpTo(TrollCarryW, TrollCarryWant, Dt, 10.f); TrollCarryWant = 0.f; TrollRestArmW = FMath::FInterpTo(TrollRestArmW, TrollRestArmWant, Dt, 10.f); TrollRestArmWant = 0.f;   // (last frame's carry; TrollClubCarry sets it again)   // (the climb's scripted moves measure the capsule's travel)
	for (int32 p = 0; p < JeebAnim::Piece_Count; ++p)
		if (WornTiers[p] >= 0)
		{
			if (WornStyles[p] == JeebItems::AS_Dark && DarkMid[p]) ApplyDarkLook(DarkMid[p], PieceShade[p]);
			else if (PieceMid[p]) ApplyPlateLook(PieceMid[p], WornTiers[p]);   // (live tuning; a MID ignores an unchanged value)
		}
	Time += Dt;
	Locomotion(Dt, In, Base);
	Overlays(Dt, In, Base);
	float BlendFor = bMoving ? 0.26f : 0.28f;   // (he sets off at once, but the lean and stride build; a stop settles)
	const int32 Act = ChooseAction(Dt, In, Base, BlendFor);
	if (Act == 0 && StateKey >= 10) BlendFor = StateKey == 72 ? 0.45f : StateKey == 34 ? 0.6f : StateKey == 30 || StateKey == 31 ? 0.5f : StateKey >= 30 && StateKey < 40 ? 0.36f : 0.3f;   // (out of any move, back to walking or standing: the body eases up out of it, never pops; a jab ends far from the guard)
	if (Act == 0 && !bMoving && StateKey == 2 && !bOnGuard) BlendFor = 0.55f;   // (easing back to rest takes its time)
	if (Act == 0 && StateKey >= 100 && StateKey < 130) BlendFor = StateKey == 106 ? 0.7f : bMoving ? 0.3f : 0.45f;   // (out of an emote: up off the ground slowly; walking off, quicker)
	int32 Key = Act != 0 ? Act : (bMoving ? 1 : bOnGuard ? 2 : 0);
	StaffCarry(In, Base, Act, Dt);   // (the staff upright at his side, before the blend so every change of state eases: KnightAnimatorCast.cpp)
	// (2026-11-22) the wizard's off-hand item held out on his palm: a fixed pose (WizHoldArm), so walking and running never swing it; over every clip
	// but his attacks and moves (a cast keeps it through PlayKeepOffArm)
	WizHoldW = FMath::FInterpTo(WizHoldW, In.bWizHold && Act == 0 ? 1.f : 0.f, Dt, 7.f);
	if (WizHoldW > 0.005f)
	{
		const int32 Arm[4] = { LShoulder, LArm, LFore, LHand };
		for (int32 i = 0; i < 4; ++i) Base.Rot[Bone[Arm[i]]] = Nlerp(Base.Rot[Bone[Arm[i]]], In.bTorchHold ? L.TorchHoldArm[i] : L.WizHoldArm[i], WizHoldW);
	}
	if (In.bShotLog && In.bWizHold) { static int32 N = 0; if (++N % 120 == 1) UE_LOG(LogTemp, Log, TEXT("JEEBWIZHOLD w %.2f act %d"), WizHoldW, Act); }

	if (!ForcedClip.IsEmpty())
	{
		if (const FClip* C = Get(*ForcedClip))
			Sample(*C, ForcedPhase >= 0.f ? ForcedPhase * C->Len : Time, Base, true);
		Key = 999;
	}

	// (out of a climb or a mantle the body comes back upright slowly, never a snap to standing: from the ledge and the block, crouched, he stands over 0.6 s;
	// the floor holds for 0.4 s, so a key that follows at once (a frame of walking, the fall after letting go) can't cut the blend short)
	// (keys 92-95, the swim, the same way: out of the water he comes upright over 0.6 s)
	if (Key != StateKey && StateKey >= 80 && StateKey <= 95 && !(Key >= 80 && Key <= 95))
	{
		WallExitLeft = 0.4f;
		WallExitBlend = (StateKey == 89 || StateKey == 91 || StateKey >= 92) ? 0.6f : StateKey == 90 ? 0.4f : 0.5f;   // (letting go: the hang eases into the fall over half a second)
	}
	if (Key != StateKey && WallExitLeft > 0.f && !(Key >= 80 && Key <= 95)) BlendFor = FMath::Max(BlendFor, WallExitBlend);
	if (Key != StateKey && L.bTroll && Key == 1 && (StateKey == 0 || StateKey == 2)) BlendFor = FMath::Max(BlendFor, JeebTune::V().TrollStartEase);   // (the troll's stoop-to-stride start was a pop: his first steps ease in, 2026-12-06)
	if (Key != StateKey && Key >= 92 && Key <= 95) BlendFor = FMath::Max(BlendFor, Key == 95 ? 0.3f : 0.5f);   // (into the water, and between treading and swimming: the body tips slowly)
	if (Key != StateKey)
	{
		// (between his own walk and the sword-and-shield clips the hand turns furthest of all, and the blade shows it: never a whirl)
		// (out of the low sweep the blade rises from the floor to the guard: one slow arc, never three heights in a few frames)
		if (StateKey != -2) StartBlend(Base, BlendFor, Act == 0 ? (StateKey == 34 || StateKey == 31 || (bMoving && StateKey >= 30 && StateKey < 40) ? 0.48f : 0.34f) : Key == 31 ? 0.2f : 0.16f, Key == 30 ? 0.4f : Key == 31 ? 0.4f : Key == 34 ? 0.25f : 0.f);   // (the sweep's hips must be down by the cut, or the blade rides high; the second jab's feet stand elsewhere than the first's, and they get there over its whole wind-up)
		if ((StateKey >= 30 && StateKey < 40) || StateKey == 72) LiftWindow = 0.5f;
		// (between the two jabs the boots change stance, the second clip standing narrower than the first: the moving boot steps, lifted clear, instead of skating, LiftDraggedFeet)
		if ((Key == 31 && StateKey == 30) || (Key == 30 && StateKey == 31)) JabStepT = 0.35f;
		StateKey = Key;
	}
	// (the bow's phases are layers, not states: drawing, loosing and lowering still flow into each other)
	const int32 BowKey = In.BowMode + (In.Kind == JeebItems::K_Crossbow && In.BowMode == 3 && In.BowT >= 0.22f ? 10 : 0);   // (the crossbow's shot into its reload is a change of clip too)
	if (BowKey != LastBowKey && Key == StateKey) StartBlend(Base, BowKey == 13 ? 0.25f : 0.16f, BowKey == 13 ? 0.25f : 0.2f);
	LastBowKey = BowKey;
	PrevFinal = Final;
	PrevDt = Dt;
	Inertialize(Base, Final, Dt);
	if (In.bShotLog && (StateKey == 30 || StateKey == 31))   // (test pictures: the two swings' lunges side by side; mesh +Y ahead, -X right)
	{
		const FVector FL = BonePos(Final, LFoot), FR = BonePos(Final, RFoot), Kn = BonePos(Final, LLeg), Kr = BonePos(Final, RLeg), Th = BonePos(Final, LUp), Tr = BonePos(Final, RUp);
		auto Bend = [](const FVector& H, const FVector& K, const FVector& F) { return 180.f - FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct((H - K).GetSafeNormal(), (F - K).GetSafeNormal())), -1.f, 1.f))); };
		UE_LOG(LogTemp, Log, TEXT("JEEBLUNGE t %.3f key %d u %.2f hip up %.1f ahead %.1f feet L %.0f,%.0f R %.0f,%.0f stance %.0f knees L %.0f R %.0f"), Time, StateKey, In.MoveU, float(Final.Hip.Z), float(Final.Hip.Y),
			float(FL.Y), float(-FL.X), float(FR.Y), float(-FR.X), float(FVector2D(FL - FR).Size()), Bend(Th, Kn, FL), Bend(Tr, Kr, FR));
	}
	// (a part-way landing or a chest-only move can leave a boot sunk: the hips rise just enough. Floor clips lie lower.)
	{
		const float Sole = (StateKey >= 80 && StateKey <= 95) ? -100000.f : (StateKey == 10 || StateKey == 11 || StateKey == 20 || StateKey == 71 || StateKey == 72) ? 1.f : StateKey == 106 ? 6.f : 7.f;   // (106: the emote sitting on the ground: its clip sinks the boots, and the seat with them)
		const float Low = FMath::Min(float(BonePos(Final, LFoot).Z), float(BonePos(Final, RFoot).Z));
		if (Low < Sole) Final.Hip.Z += Sole - Low;
	}
	LiftDraggedFeet(Final, In, Dt);
	BowArmOut(Final, In, Dt);   // (before HandsOffThighs, which then pushes out only what is still missing)
	HandsOffThighs(Final, In, Dt);
	BroomHands(Final, In, Dt);   // (2026-11-24: both hands on the broom; the forward lean in the sprint)
	BowFistTurn(Final, In);   // (after the arm is placed: the wrist holds the bow steady against the forearm)
	LogBowGap(Final, In, Dt);
	GreatGripLine(Final, In, Dt);
	KeepTipUp(Final, In, Dt);
	ToolHeadClear(Final, In);
	TwoHandTool(Final, In, Dt);
	// (the crossbow in both hands, whatever the clip: owner 2026-11-11, the idle and running clips left the left hand off the stock)
	CrossW = FMath::FInterpConstantTo(CrossW, In.Kind == JeebItems::K_Crossbow && !In.Stowed() && !In.bSitting && !In.bDrinking ? 1.f : 0.f, Dt, 4.f);
	if (CrossW > 0.005f) L.CrossLeftHand(Final, FMath::SmoothStep(0.f, 1.f, CrossW));
	if (GreatW > 0.005f) L.BothHandsOnGrip(Final, FMath::SmoothStep(0.f, 1.f, GreatW), GreatLeftBelow);
	if (L.bTroll) TrollThrow(In, Final, Dt);   // (the troll's sack of rocks and his throw: KnightAnimatorTrollThrow.cpp)
	if (L.bTroll) TrollArmsClear(In, Final);   // (2026-12-05: no arm through his body, no wrist bent back on the club: KnightAnimatorTroll.cpp)
	GripAuto(In, Final, Dt);   // (2026-12-05: jeeb.Grip.Auto, GripSolver.cpp)
	SetFists(In, Dt);
	bHavePrev = true;

	ToWorld = WallFrame(In, FTransform(FRotator(0.f, ActorYaw + YawNow, 0.f), Feet), Dt);   // (on a rock face tilted along it: KnightAnimatorClimb.cpp)
	ClimbIK(In, Dt);
	FootIK(In, Dt);   // (2026-12-08: boots on slopes and stairs; players' machines only)
	const int32 N = Parents.Num();

	if (L.bTroll) TrollPose(In, Dt, TrollComp && (TrollComp->WasRecentlyRendered(0.25f) || In.bShotLog));   // (the sums on every machine; into his mesh only when he is seen)
	// Into the mesh (when it can be seen: the pose above is what the game reads)
	if (Comp)
	{
		Comp->SetWorldLocationAndRotation(ToWorld.GetLocation(), ToWorld.GetRotation() * FQuat(FRotator(0.f, MeshYawDeg, 0.f)));
		TArray<FTransform>& Bones = Comp->BoneSpaceTransforms;
		if (Bones.Num() == N && (Comp->WasRecentlyRendered(0.25f) || In.bShotLog))
		{
			const int32 HipB = Bone[Hips];
			for (int32 b = 0; b < N; ++b)
			{
				Bones[b].SetRotation(Final.Rot[b]);
				Bones[b].SetTranslation(b == HipB ? Final.Hip : RefPos[b]);
				Bones[b].SetScale3D(In.bDrinking && b == Bone[RHand] ? FVector(0.02f) : FVector::OneVector);   // (while he drinks the fist folds away: an open hand round the bottle takes its place, AKnightCharacter::DrinkHand)
			}
			Comp->MarkRefreshTransformDirty();
			Comp->RefreshBoneTransforms();
			static IConsoleVariable* Inset = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Knight.InsetShadow"));
			const bool bInset = !L.bTroll && Inset && Inset->GetInt() != 0;   // (live, see MakeMesh)
			if (Comp->bCastInsetShadow != bInset) { Comp->SetCastInsetShadow(bInset); Comp->bLightAttachmentsAsGroup = bInset; Comp->MarkRenderStateDirty(); }
		}
		if (TrollComp && L.bTroll && JeebAnim::TrollLogOn()) TrollLogLine(In);
		static const bool bHunchLog = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));
		if (L.bTroll && bHunchLog) TrollHunchLog(In);   // (2026-12-08, test runs: the blows' hunch in numbers, JEEBHUNCH)
	}

	// A check for the logs (test pictures only): the biggest jump of any bone between two frames: pops show here before they show in a picture
	if (In.bShotLog && bHavePrev)
	{
		float Worst = 0.f; int32 WorstB = 0;
		for (int32 b = 0; b < N; ++b)
		{
			const float A = FMath::RadiansToDegrees(ToRotVec(Final.Rot[b] * PrevFinal.Rot[b].Inverse()).Size());
			if (A > Worst) { Worst = A; WorstB = b; }
		}
		const float Sp = FVector2D(In.Vel.X, In.Vel.Y).Size();
		const FVector FL = BonePos(Final, LFoot), FR = BonePos(Final, RFoot);
		// how far a foot on the ground slides on the floor since the last frame (cm/s): body speed against its speed under the body
		FVector& PrevL = LogPrevL; FVector& PrevR = LogPrevR;
		const FVector VWorld = FRotator(0.f, -In.Rot.Yaw - MeshYawDeg, 0.f).RotateVector(FVector(In.Vel.X, In.Vel.Y, 0.f));
		const float SlideL = FL.Z < 14.f ? FVector2D((FL - PrevL) / FMath::Max(Dt, 0.001f) + VWorld).Size() : -1.f;
		const float SlideR = FR.Z < 14.f ? FVector2D((FR - PrevR) / FMath::Max(Dt, 0.001f) + VWorld).Size() : -1.f;
		PrevL = FL; PrevR = FR;
		FQuat HandRot; const FVector HandAt = BonePos(Final, RHand, &HandRot);
		const FVector TipAt = HandAt + HandRot.RotateVector(L.BladeInHand) * (9.f + WeaponDesign::BladeReach(In.Kind));
		const float TipZ = TipAt.Z;
		// The blade against his own body (owner, 2026-11-05: a jab stabbed his own chest and the sheets didn't show it): how far the blade's axis stays from the torso and helm
		// capsules (under about 0 means it is inside him), and how far ahead of his chest the point is (mesh +Y is ahead)
		if (In.Kind >= 0 && !JeebItems::IsShooter(In.Kind))
		{
			const FVector Hd = BonePos(Final, Head), Nk = BonePos(Final, Neck), Sp2 = BonePos(Final, Spine2), Hp = BonePos(Final, Hips);
			FVector P1, P2;
			FMath::SegmentDistToSegmentSafe(HandAt, TipAt, Hp, Sp2 + (Nk - Sp2) * 0.5f, P1, P2);
			const float ToBody = float((P1 - P2).Size()) - 17.f;   // (the torso capsule's radius, GatherHurt)
			const float AlongBody = float((P1 - HandAt).Size());
			FMath::SegmentDistToSegmentSafe(HandAt, TipAt, Nk, Hd + (Hd - Nk), P1, P2);
			const float ToHead = float((P1 - P2).Size()) - 13.f;
			UE_LOG(LogTemp, Log, TEXT("JEEBSELF t %.3f key %d body %.0f at %.0f head %.0f tipahead %.0f handahead %.0f tiphigh %.0f handhigh %.0f"), Time, StateKey, ToBody, AlongBody, ToHead, float(TipAt.Y - Sp2.Y), float(HandAt.Y - Sp2.Y), float(TipAt.Z), float(HandAt.Z));
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBANIM t %.3f key %d speed %.0f phase %.2f worst %.1f deg %s feet %.1f %.1f hip %.1f slide %.0f %.0f tip %.0f hand %.0f,%.0f,%.0f tipat %.0f,%.0f,%.0f"), Time, StateKey, Sp, Phase, Worst, *L.BoneName[WorstB], FL.Z, FR.Z, Final.Hip.Z, SlideL, SlideR, TipZ, HandAt.Y, -HandAt.X, HandAt.Z, TipAt.Y, -TipAt.X, TipAt.Z);
	}
}

// Test pictures (-SuitGallery): every picture is one clip shown as eight frozen knights in a row, across its length, with its name above
void FKnightAnimator::TickGallery(AActor* Owner, const FVector& Floor)
{
	if (!Comp) return;
	Comp->SetVisibility(false);
	if (GalleryComps.Num() == 0)
	{
		for (const TUniquePtr<FClip>& C : L.ClipStore) GalleryOrder.Add(C.Get());
		GalleryOrder.Sort([](const FClip& A, const FClip& B) { return A.Name < B.Name; });
		for (int32 i = 0; i < 8; ++i)
		{
			UPoseableMeshComponent* C = NewObject<UPoseableMeshComponent>(Owner);
			C->SetSkinnedAssetAndUpdate(Comp->GetSkinnedAsset());
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetBoundsScale(3.f);
			C->RegisterComponent();
			for (int32 m = 0; m < Comp->GetNumMaterials(); ++m) C->SetMaterial(m, Comp->GetMaterial(m));
			C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true);
			GalleryComps.Add(C);
		}
		GalleryLabel = NewObject<UTextRenderComponent>(Owner);
		GalleryLabel->RegisterComponent();
		GalleryLabel->SetUsingAbsoluteLocation(true); GalleryLabel->SetUsingAbsoluteRotation(true);
		GalleryLabel->SetHorizontalAlignment(EHTA_Center);
		GalleryLabel->SetWorldSize(40.f);
		GalleryLabel->SetTextRenderColor(FColor::Yellow);
	}
	int32 First = 0;
	FParse::Value(FCommandLine::Get(), TEXT("SuitGalleryFrom="), First);
	const int32 Shown = First + GalleryTick++ / 2;
	if (!GalleryOrder.IsValidIndex(Shown)) return;
	const FClip& Cl = *GalleryOrder[Shown];
	GalleryLabel->SetWorldLocationAndRotation(Floor + FVector(0.f, 0.f, 215.f), FRotator(0.f, 180.f, 0.f));
	GalleryLabel->SetText(FText::FromString(FString::Printf(TEXT("%s  %.2f s  (0 .. 7/8)"), *Cl.Name, Cl.Len)));
	FPose P;
	P.Rot = RefRot;
	for (int32 i = 0; i < 8; ++i)
	{
		Sample(Cl, Cl.Len * (i / 7.f), P, false);
		UPoseableMeshComponent* C = GalleryComps[i];
		C->SetWorldLocationAndRotation(Floor + FVector(0.f, (i - 3.5f) * 145.f, 0.f), FRotator(0.f, 90.f + MeshYawDeg, 0.f));
		for (int32 b = 0; b < Parents.Num(); ++b)
		{
			C->BoneSpaceTransforms[b].SetRotation(P.Rot[b]);
			C->BoneSpaceTransforms[b].SetTranslation(b == Bone[Hips] ? P.Hip : RefPos[b]);
		}
		C->MarkRefreshTransformDirty();
		C->RefreshBoneTransforms();
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBGALLERY %d %s"), Shown, *Cl.Name);
}

// ---------------- Layers over the walk: crouching, the raised shield, aiming ----------------
void FKnightAnimator::Overlays(float Dt, const FInput& In, FPose& B)
{
	const FVector V = In.Vel;
	const float Speed = FVector2D(V.X, V.Y).Size();
	const float MoveW = FMath::Clamp(Speed / 150.f, 0.f, 1.f);
	if (In.CrouchAlpha > 0.01f)
	{
		const FClip* C = bMoving ? Get(TEXT("CrouchWalk")) : Get(TEXT("CrouchIdle"));
		if (C)
		{
			Sample(*C, bMoving ? PhaseTime(*C, Phase) : Time, Over, true);
			Overlay(B, Over, In.CrouchAlpha * 0.75f, In.CrouchAlpha);
			// (the walking clip stands much taller than the crouch: mixing the crouch's legs back in keeps him low, with a shorter stride that suits the slow speed)
			if (bMoving)
				if (const FClip* Low = Get(TEXT("CrouchIdle")))
				{
					Sample(*Low, Time, Over, true);
					Overlay(B, Over, 0.f, In.CrouchAlpha * 0.55f);
				}
		}
	}
	// A shield is held out, not hung (owner 2026-11-06, with pictures of a viking and a templar): the forearm nearly level, square behind the shield. A fixed pose, so the walk doesn't swing it,
	// and what a sword clip leaves of the left arm comes from here too (PlayKeepOffArm).
	ShieldArmW = FMath::FInterpTo(ShieldArmW, In.bShieldArm ? 1.f : 0.f, Dt, 9.f);
	if (ShieldArmW > 0.005f)
	{
		const int32 Arm[4] = { LShoulder, LArm, LFore, LHand };
		for (int32 i = 0; i < 4; ++i) B.Rot[Bone[Arm[i]]] = Nlerp(B.Rot[Bone[Arm[i]]], L.ShieldArm[i], ShieldArmW);
	}
	if (In.BlockAlpha > 0.01f)
		if (const FMove* M = Moves.Find(TEXT("Block")))
			if (const FClip* C = Get(*M->Clip))
			{
				// (owner 2026-11-05: the shield close in front of his chest. ClipStart..ClipHit is the stretch that loops, ClipFollow how slowly: a guard, not a boxer's bounce.)
				Sample(*C, M->ClipStart + FMath::Fmod(Time * M->ClipFollow, FMath::Max(M->ClipHit - M->ClipStart, 0.1f)), Over, false);
				// (ChestBlock's right fist sits at his collar, which would lay the blade across his neck: that arm keeps the on-guard stance, sword out to the front)
				if (const FClip* G = Get(TEXT("Idle_SS")))
				{
					Sample(*G, Time, Scratch, true);
					for (const int32 i : { RShoulder, RArm, RFore, RHand }) Over.Rot[Bone[i]] = Scratch.Rot[Bone[i]];
				}
				TurnInMesh(Over, LFore, GuardForeTurn());
				Overlay(B, Over, In.BlockAlpha, In.BlockAlpha * (1.f - MoveW) * (1.f - In.CrouchAlpha) * (L.bTroll && TrollClipsOn() ? 0.f : 1.f));   // (the troll keeps his own idle's feet: the knight's block stance put his front foot 13 cm ahead of his hips, pose check 2026-12-06)
				// (owner 2026-11-06: a little down into the knees behind it, the chest over them: defensive)
				if (const FClip* Low = Get(TEXT("CrouchIdle")))
				{
					Sample(*Low, Time, Over, true);
					Overlay(B, Over, 0.f, In.BlockAlpha * (L.bTroll ? 0.f : 0.32f) * (1.f - In.CrouchAlpha));   // (the troll stands up in his block: review 2026-11-22, the crouch bent him double)
				}
				TurnInMesh(B, Spine, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-5.f * In.BlockAlpha)));
				if (L.bTroll) TrollBareGuard(In, B);   // (no shield for the troll: his bare left forearm is raised, KnightAnimatorTroll.cpp)
			}
	if (L.bTroll && JeebItems::IsClubKind(In.Kind)) TrollClubCarry(In, B);   // (2026-11-29: at ease the club rests on his shoulder, head up, not head-down by his knee)
	// (the crossbow is two-handed even at ease: held low across him, whatever his legs do)
	const bool bCross = In.Kind == JeebItems::K_Crossbow && !In.Stowed() && !In.bSitting;
	if (bCross)
		if (const FClip* I = Get(TEXT("CrossIdle"))) { Sample(*I, Time, Over, true); Overlay(B, Over, 1.f, 1.f - MoveW); }
	if (In.BowAimAlpha > 0.01f)
	{
		const float W = In.BowAimAlpha;
		const FClip* Upper = nullptr; float T = Time; bool bLoop = true;
		if (bCross)
		{
			constexpr float FireFor = 0.22f;
			if (In.BowMode == 1) Upper = Get(TEXT("CrossAim"));
			else if (In.BowMode == 3 && In.BowT < FireFor)
			{
				Upper = Get(TEXT("CrossFire")); bLoop = false;
				if (const FMove* M = Moves.Find(TEXT("CrossFire"))) T = FMath::Lerp(M->ClipStart, M->ClipEnd, In.BowT / FireFor);
			}
			else if (In.BowMode == 3)
			{
				Upper = Get(TEXT("CrossReload")); bLoop = false;
				if (const FMove* M = Moves.Find(TEXT("CrossReload"))) T = FMath::Lerp(M->ClipStart, M->ClipEnd, FMath::Clamp((In.BowT - FireFor) / FMath::Max(JeebTune::V().CrossReload - FireFor, 0.1f), 0.f, 1.f));
			}
			else Upper = Get(TEXT("CrossIdle"));
		}
		else if (In.BowMode == 1)
		{
			const FClip* D = Get(TEXT("BowDraw"));
			const FMove* M = Moves.Find(TEXT("BowDraw"));
			const float U = In.BowT / FMath::Max(In.BowDrawFor, 0.1f);
			if (D && M && U < 1.f) { Upper = D; T = FMath::Lerp(M->ClipStart, M->ClipEnd, U); bLoop = false; }
			else Upper = Get(TEXT("AimIdle"));
		}
		else if (In.BowMode == 2)
		{
			const FMove* M = Moves.Find(TEXT("BowRecoil"));
			Upper = Get(TEXT("BowRecoil")); bLoop = false;
			if (M) T = M->ClipStart + In.BowT * 1.2f;
		}
		else
		{
			// (the arms come down from where the loose left them)
			const FMove* M = Moves.Find(TEXT("BowRecoil"));
			Upper = Get(TEXT("BowRecoil")); bLoop = false;
			if (M) T = M->ClipEnd;
		}
		if (Upper)
		{
			Sample(*Upper, T, Over, bLoop);
			// (the rifle clip's reload holds it up by his face, where a crossbow's limbs reach the visor: nearer the low hold)
			if (bCross && In.BowMode == 3 && In.BowT >= 0.22f)
				if (const FClip* I = Get(TEXT("CrossIdle")))
				{
					Sample(*I, Time, Scratch, true);
					for (const int32 i : { RShoulder, RArm, RFore, RHand, LShoulder, LArm, LFore, LHand }) Over.Rot[Bone[i]] = Nlerp(Over.Rot[Bone[i]], Scratch.Rot[Bone[i]], 0.5f);
				}
			// (owner 2026-11-05: the clip's right hand first goes up and back for an arrow in a quiver. ClipHit is where it meets the string: until then the arm just waits there.)
			if (In.BowMode == 1 && !bLoop && !bCross)
				if (const FMove* M = Moves.Find(TEXT("BowDraw")))
					if (T < M->ClipHit)
					{
						Sample(*Upper, M->ClipHit, Scratch, false);
						for (const int32 i : { RShoulder, RArm, RFore, RHand }) Over.Rot[Bone[i]] = Scratch.Rot[Bone[i]];
					}
			Overlay(B, Over, W, W * (1.f - MoveW));
		}
		// moving, the legs walk his aiming stance's way, in step
		if (bMoving && MoveW > 0.01f)
		{
			const FVector LV = In.Rot.UnrotateVector(FVector(V.X, V.Y, 0.f));
			const float CosA = LV.X / FMath::Max(Speed, 1.f), SinA = LV.Y / FMath::Max(Speed, 1.f);
			const float WD[4] = { FMath::Max(CosA, 0.f), FMath::Max(SinA, 0.f), FMath::Max(-CosA, 0.f), FMath::Max(-SinA, 0.f) };
			const TCHAR* Nm[4] = { TEXT("AimWalkF"), TEXT("AimWalkR"), TEXT("AimWalkB"), TEXT("AimWalkL") };
			float Sum = 0.f;
			FPose& Tmp = ScratchSum;
			for (int32 i = 0; i < 4; ++i)
				if (WD[i] > 0.01f)
					if (const FClip* C = Get(Nm[i])) { Sample(*C, PhaseTime(*C, Phase), Scratch, true); Accum(Scratch, WD[i], Tmp, Sum); }
			if (Sum > 0.f)
			{
				Finish(Tmp, Sum);
				// (the crossbow up at its quick walk, or sprinting while it reloads: his own walk's and run's legs, in step, not an aiming shuffle skating at that speed)
				const float RunLegs = bCross ? FMath::SmoothStep(270.f, 340.f, Speed) : 0.f;
				Overlay(B, Tmp, 0.f, W * MoveW * (1.f - RunLegs));
			}
		}
		// the whole chest follows the camera up and down, so the bow's line stays on what he aims at
		{
			const FQuat Q(FVector::XAxisVector, FMath::DegreesToRadians(In.AimPitch * 0.5f * W));
			TurnInMesh(B, Spine1, Q);
			TurnInMesh(B, Spine2, Q);
		}
	}
	// Running with the crossbow (owner 2026-11-06): a two-handed carry stays in the hands, so the life comes from the body: the chest turns against the stride, the shoulders rock, the whole
	// upper body leans in and bobs with each step, the head stays on where he is going, and both forearms pump a little together. Fades in with speed; aiming never reaches it.
	if (bCross)
	{
		const float Run = FMath::SmoothStep(230.f, 640.f, SmSpeed);
		if (Run > 0.01f)
		{
			const float Stride = FMath::Sin(2.f * PI * Phase), Step = FMath::Sin(4.f * PI * Phase + 0.6f);
			const float Turn = FMath::DegreesToRadians(15.f * Stride * Run);   // (his right foot ahead, his right shoulder back)
			for (const int32 S : { Spine, Spine1, Spine2 }) TurnInMesh(B, S, FQuat(FVector::ZAxisVector, Turn / 3.f));
			TurnInMesh(B, Spine1, FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-3.f * FMath::Sin(2.f * PI * (Phase - 0.125f)) * Run)));
			TurnInMesh(B, Spine, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-(26.f + 1.5f * Step) * Run)));   // (owner 2026-11-06: leaning into the run, more than the clip's own lean, with a bob on each step)
			const FQuat Pump(FVector::XAxisVector, FMath::DegreesToRadians(6.f * Step * Run));
			TurnInMesh(B, RFore, Pump);
			TurnInMesh(B, LFore, Pump);
			TurnInMesh(B, Head, FQuat(FVector::ZAxisVector, -Turn * 0.7f));
			TurnInMesh(B, Head, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(14.f * Run)));   // (still looking where he is going)
		}
	}
}

// ---------------- What he is doing ----------------
// Plays a move's clip part way through: U runs 0..1 over the move in the game's own timing, UHit..UFollow its live frames. Each stretch
// of the game's timing takes its own stretch of the clip.
float FKnightAnimator::MoveClipTime(const FMove& M, float U, float UHit, float UFollow) const
{
	U = FMath::Clamp(U, 0.f, 1.f);
	if (U < UHit) return FMath::Lerp(M.ClipStart, M.ClipHit, U / FMath::Max(UHit, 0.001f));
	if (U < UFollow) return FMath::Lerp(M.ClipHit, M.ClipFollow, (U - UHit) / FMath::Max(UFollow - UHit, 0.001f));
	return FMath::Lerp(M.ClipFollow, M.ClipEnd, (U - UFollow) / FMath::Max(1.f - UFollow, 0.001f));
}

// Laid over InOut, at clip time T; returns false if the move or clip is missing (he keeps walking: the game goes on)
bool FKnightAnimator::PlayAt(const TCHAR* MoveName, float T, float Speed, FPose& InOut, float* OutBlend)
{
	const FMove* M = Moves.Find(MoveName);
	if (!M) return false;
	const FClip* C = Get(*M->Clip);
	if (!C) return false;
	Sample(*C, T, Over, false);
	Over.Hip.Z += PlayLift;
	PlayLift = 0.f;
	// (HipLock: how much of the clip's own travel is taken out, where the capsule does the travelling)
	if (M->HipLock > 0.f && C->HipPos.Num())
	{
		const FVector& H0 = C->HipPos[FMath::Clamp(FMath::RoundToInt(M->ClipStart / FMath::Max(C->Len, 0.01f) * (C->NumFrames - 1)), 0, C->NumFrames - 1)];
		Over.Hip.X = FMath::Lerp(Over.Hip.X, H0.X, M->HipLock);
		Over.Hip.Y = FMath::Lerp(Over.Hip.Y, H0.Y, M->HipLock);
	}
	// LegsFull: 2 = always the whole body; 1 = the legs too while he stands, his own walk while he moves; 0 = chest and arms only
	float Lower = M->LegsFull >= 2.f ? 1.f : M->LegsFull <= 0.f ? 0.f : 1.f - FMath::Clamp((FMath::Min(Speed, SmSpeed) - 40.f) / 140.f, 0.f, 1.f);
	if (M->LegsFull > 0.f && M->LegsFull < 2.f)
	{
		// (a step in the swing must not flip the legs from the clip's to his walk's in a frame: the feet would jump half a metre)
		LegsW = Time - LegsAt > 0.25f ? Lower : FMath::FInterpConstantTo(LegsW, Lower, PlayDt, 3.f);
		LegsAt = Time;
		Lower = LegsW;
	}
	// (SpineKeep: the chest stays partly with what he was doing, so a clip's big wind-round doesn't turn his back on what he hits)
	FQuat Keep[3];
	const float KeepW = M->SpineKeep > 0.f ? FMath::Lerp(M->SpineKeep, 0.7f, FMath::Clamp(Speed / 300.f, 0.f, 1.f)) : 0.f;
	if (KeepW > 0.f) { Keep[0] = InOut.Rot[Bone[Spine]]; Keep[1] = InOut.Rot[Bone[Spine1]]; Keep[2] = InOut.Rot[Bone[Spine2]]; }
	const int32 OffArm[4] = { LShoulder, LArm, LFore, LHand };
	FQuat OffKeep[4];
	if (PlayKeepOffArm > 0.f) for (int32 i = 0; i < 4; ++i) OffKeep[i] = InOut.Rot[Bone[OffArm[i]]];
	Overlay(InOut, Over, PlayUpper, Lower * PlayLower);
	if (PlayKeepOffArm > 0.f) for (int32 i = 0; i < 4; ++i) InOut.Rot[Bone[OffArm[i]]] = Nlerp(InOut.Rot[Bone[OffArm[i]]], OffKeep[i], PlayKeepOffArm);
	PlayKeepOffArm = 0.f;
	if (KeepW > 0.f)
	{
		InOut.Rot[Bone[Spine]] = Nlerp(InOut.Rot[Bone[Spine]], Keep[0], KeepW);
		InOut.Rot[Bone[Spine1]] = Nlerp(InOut.Rot[Bone[Spine1]], Keep[1], KeepW);
		InOut.Rot[Bone[Spine2]] = Nlerp(InOut.Rot[Bone[Spine2]], Keep[2], KeepW);
	}
	PlayUpper = PlayLower = 1.f;
	if (OutBlend) *OutBlend = M->Blend;
	return true;
}

// Opens the right elbow by Deg x W, the hand keeping its own turn: the arm reaches further out, and the blade, its trail and its hit boxes go with it (they read the pose)
void FKnightAnimator::ExtendArm(FPose& P, float Deg, float W) const
{
	if (W <= 0.001f) return;
	FQuat HandRot;
	const FVector F = BonePos(P, RHand, &HandRot);
	const FVector K = BonePos(P, RFore), H = BonePos(P, RArm);
	const float Now = FMath::Acos(FMath::Clamp(float(FVector::DotProduct((H - K).GetSafeNormal(), (F - K).GetSafeNormal())), -1.f, 1.f));
	const float Then = FMath::Min(Now + FMath::DegreesToRadians(Deg) * W, FMath::DegreesToRadians(172.f));
	FVector Axis = FVector::CrossProduct(H - K, F - K);
	if (Then <= Now || !Axis.Normalize()) return;
	TurnInMesh(P, RFore, FQuat(Axis, Then - Now));
	FQuat Turned;
	BonePos(P, RHand, &Turned);
	TurnInMesh(P, RHand, HandRot * Turned.Inverse());
}

// Both hands on a chopping or mining tool (owner 2026-11-06). These clips are made for a long two-handed weapon, so the arms need nothing: the haft lies on the line through the two fists' real grip
// points (measured, not guessed: a fist's grip point moves as the wrist turns, so this goes round a few times), each hand turning only the shortest way onto it. The tool then rolls in the fist about
// its own haft until its edge leads, and the hand has no part in that: turning the hand as well broke the wrist back into the forearm. And it slides back through the right fist until its butt is past
// the left: HeavySwing's hands are up to 34 cm apart, and an axe has 16 cm behind the grip.
static float ToolSlide(int32 Kind) { return Kind == JeebItems::K_Axe ? 30.f : 18.f; }
static float ToolEdgeSign(int32 Kind) { return Kind == JeebItems::K_Axe ? -1.f : 1.f; }   // (the axe's head is built on the -X side of its haft, so that it faces forward as he carries it)

static FVector GripInRightHand(const FTransform& RightGrip) { return RightGrip.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR)); }
static FVector GripInLeftHand(const FTransform& LeftGrip) { return LeftGrip.TransformPosition(KnightDesign::GripPos(true) - KnightDesign::PivotPos(KnightDesign::P_ElbowL)); }
FVector FKnightAnimator::LeftFistHole(FVector* Axis) const
{
	const FTransform H = BoneWorld(JeebAnim::LHand);
	if (Axis) *Axis = H.TransformVectorNoScale(L.LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1))).GetSafeNormal();
	return H.TransformPosition(GripInLeftHand(L.LeftGrip));
}

// (2026-11-11) Where a held thing's grip runs through a closed fist, in the bind pose: the hands are bent shut round this line in the mesh (Tools/knight_fist.py; keep these
// two numbers equal to its GRIP_ALONG and GRIP_PALM, in cm). Hand: the hand bone, Along: forearm to hand, Blade: the way a blade leaves the fist; Side +1 right, -1 left.
static constexpr float FistAlong = 5.5f, FistPalm = 6.f;   // (FistAlong was 3: the fingers closed above the handle)
static constexpr float BowRestDrop = 5.f;   // (cm) how far down the bow's limbs it sits in the left fist while drawn, so the arrow lies on the index knuckle
static FVector FistHole(const FVector& Hand, const FVector& Along, const FVector& Blade, int32 Side)
{
	const FVector Palm = FVector::CrossProduct(Along, Blade.GetSafeNormal()).GetSafeNormal() * float(Side);   // (toward the palm: his palms face his thighs)
	return Hand + Along * (7.f + FistAlong) + Palm * FistPalm;
}

// (2026-11-11) Each hand closes into a fist only round something: the morph targets FistR / FistL on the suit's gauntlets and the bare mail hands (Tools/knight_fist.py),
// relaxed when the hand is empty. Built only from what every machine knows (what is in his hand, the shield on his arm, the bow's phase), so others see the same.
void FKnightAnimator::SetFists(const FInput& In, float Dt)
{
	const bool bStowed = In.Stowed() || In.bSitting;   // (the weapon and shield on his back)
	const bool bWeapon = !bStowed && JeebItems::IsWeaponKind(In.Kind);
	// the right hand: round any weapon or tool, but a bow only while drawing its string (at rest it hangs open; the crossbow's grip is always held)
	const float WantR = (bWeapon && (!JeebItems::IsDrawnBow(In.Kind) || In.BowMode == 1)) || (L.bTroll && In.bRockSack) ? 1.f : 0.f;   // (the troll: also round his rock, 2026-12-06)
	// the left: round the shield's grip, the bow, the katana's second blade, or the grip, haft or stock it has moved onto (eased already)
	const bool bLeftHolds = In.bTorchHold || (L.bTroll && In.bRockSack) || !bStowed && (In.bShieldArm || JeebItems::IsDrawnBow(In.Kind) || In.Kind == JeebItems::K_Katana);
	TrollHaftW = FMath::FInterpConstantTo(TrollHaftW, bTrollHaft ? 1.f : 0.f, Dt, 1.f / 0.1f); bTrollHaft = false;
	const float WantL = FMath::Max(bLeftHolds ? 1.f : 0.f, FMath::Max(FMath::Max3(CrossW, GreatW, TwoHandW), TrollHaftW));
	FistW[0] = FMath::FInterpConstantTo(FistW[0], WantR, Dt, 1.f / 0.15f);   // (about 0.15 s to close or open)
	FistW[1] = FMath::FInterpConstantTo(FistW[1], WantL, Dt, 1.f / 0.15f);
	if (!Comp) return;
	static const FName FistName[2] = { TEXT("FistR"), TEXT("FistL") };
	const float W[2] = { FMath::SmoothStep(0.f, 1.f, FistW[0]), FMath::SmoothStep(0.f, 1.f, FistW[1]) };
	// the suit (a poseable mesh runs no animation, so its morph weights are set here and go to the renderer with its bones, RefreshBoneTransforms)
	if (const USkeletalMesh* SM = L.bTroll ? nullptr : Cast<USkeletalMesh>(Comp->GetSkinnedAsset()))   // (not the troll's unseen knight mesh: no morph churn on a mesh nobody draws, 2026-12-05)
	{
		TMap<FName, float> Curves;
		for (int32 h = 0; h < 2; ++h) if (W[h] > 0.001f) Curves.Add(FistName[h], W[h]);
		Comp->ActiveMorphTargets.Reset();
		Comp->MorphTargetWeights.SetNumZeroed(SM->GetMorphTargets().Num());
		for (float& V : Comp->MorphTargetWeights) V = 0.f;
		if (Curves.Num()) FAnimationRuntime::AppendActiveMorphTargets(SM, Curves, Comp->ActiveMorphTargets, Comp->MorphTargetWeights);
	}
	// the mail body under empty slots follows Comp's bones and applies its own morph weights each tick (USkeletalMeshComponent::UpdateFollowerComponent)
	if (BareComp)
		for (int32 h = 0; h < 2; ++h) BareComp->SetMorphTarget(FistName[h], W[h]);
	// (2026-12-09) the wizard's hands are the knight's own bare hands with their FistR / FistL (Tools/wizard_export.py knight_hands), closed the
	// same way on his mesh: it follows Comp's bones but, as the Dark Plate below, needs its morph weights set on the component itself
	if (WizComp)
		if (const USkeletalMesh* WM = Cast<USkeletalMesh>(WizComp->GetSkinnedAsset()))
		{
			TMap<FName, float> WCurves;
			for (int32 h = 0; h < 2; ++h) if (W[h] > 0.001f) WCurves.Add(FistName[h], W[h]);
			// (2026-12-09, owner: "I can see the wizard's hair through his hat") the hair under the hat drawn in inside it while the hat is on
			// (Tools/wizard_export.py hat_hair: HatHair on the robed body, HatHairBase on the plain one; with the hat off his hair is as it was)
			if (WizardHatShown()) { WCurves.Add(TEXT("HatHair"), 1.f); WCurves.Add(TEXT("HatHairBase"), 1.f); }
			PitWeights(WCurves);
			WizComp->ActiveMorphTargets.Reset();
			WizComp->MorphTargetWeights.SetNumZeroed(WM->GetMorphTargets().Num());
			for (float& V : WizComp->MorphTargetWeights) V = 0.f;
			if (WCurves.Num()) FAnimationRuntime::AppendActiveMorphTargets(WM, WCurves, WizComp->ActiveMorphTargets, WizComp->MorphTargetWeights);
		}
	if (DarkComp)   // (the Dark Plate gauntlets close the same way, set on the component itself as the suit's own are above (2026-11-21: SetMorphTarget alone left this follower's weights at 0, so its hand stayed open beside the grip))
		if (const USkeletalMesh* DM = Cast<USkeletalMesh>(DarkComp->GetSkinnedAsset()))
		{
			TMap<FName, float> DCurves;
			for (int32 h = 0; h < 2; ++h) if (W[h] > 0.001f) DCurves.Add(FistName[h], W[h]);
			DarkComp->ActiveMorphTargets.Reset();
			DarkComp->MorphTargetWeights.SetNumZeroed(DM->GetMorphTargets().Num());
			for (float& V : DarkComp->MorphTargetWeights) V = 0.f;
			if (DCurves.Num()) FAnimationRuntime::AppendActiveMorphTargets(DM, DCurves, DarkComp->ActiveMorphTargets, DarkComp->MorphTargetWeights);
		}
}

float FClipLib::ToolPose(FPose& P, float W, int32 Kind) const
{
	const FVector RG = GripInRightHand(RightGrip), LG = GripInLeftHand(LeftGrip);
	const FVector LeftHole = LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)).GetSafeNormal();
	const FQuat R0 = P.Rot[Bone[RHand]], L0 = P.Rot[Bone[LHand]];
	FVector Dir = FVector::ZeroVector;
	FQuat HR, LR;
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector A = BonePos(P, RHand, &HR), B = BonePos(P, LHand, &LR);
		Dir = (A + HR.RotateVector(RG) - B - LR.RotateVector(LG)).GetSafeNormal();
		if (Dir.IsNearlyZero()) return 0.f;
		TurnInMesh(P, RHand, FQuat::FindBetweenNormals(HR.RotateVector(BladeInHand).GetSafeNormal(), Dir));
		TurnInMesh(P, LHand, FQuat::FindBetweenNormals(LR.RotateVector(LeftHole).GetSafeNormal(), Dir));
	}
	// (the edge: square to his right, so it leads in a swing up and down in front of him. Where the tool lies nearly along his right that means nothing, and it keeps the roll it has.)
	BonePos(P, RHand, &HR);
	const FVector Cross = FVector::CrossProduct(FVector(-1.f, 0.f, 0.f), Dir);
	const float Sure = FMath::SmoothStep(0.2f, 0.5f, float(Cross.Size()));
	const FVector Want = Cross.GetSafeNormal();
	FVector Now = HR.RotateVector(ToolEdgeInHand) * ToolEdgeSign(Kind);
	Now = (Now - Dir * FVector::DotProduct(Now, Dir)).GetSafeNormal();
	const float Roll = FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Now, Want), Dir)), float(FVector::DotProduct(Now, Want))) * Sure;
	P.Rot[Bone[RHand]] = Nlerp(R0, P.Rot[Bone[RHand]], W);
	P.Rot[Bone[LHand]] = Nlerp(L0, P.Rot[Bone[LHand]], W);
	return Roll * W;
}

FVector FClipLib::ToolStrike(const FTransform& Grip, int32 Kind) const
{
	// (from the grip. The axe as WeaponDesign builds it; the pickaxe's point measured on its model, Tools/prop_clean.py's Pickaxe.fbx: 68.5 down the haft, 24.7 out)
	const float HeadAlong = Kind == JeebItems::K_Pickaxe ? 68.5f : 64.f, EdgeOut = Kind == JeebItems::K_Pickaxe ? 24.7f : 17.f;
	return Grip.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR))
		+ Grip.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal() * HeadAlong
		+ Grip.TransformVectorNoScale(ToolEdgeTurn.RotateVector(FVector::ForwardVector)).GetSafeNormal() * EdgeOut * ToolEdgeSign(Kind);
}

// The tool's roll about its haft and its slide along it, applied to where the fist has it
static void PlaceToolInFist(FTransform& G, float Roll, float Slide)
{
	const FVector Along = G.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
	const FVector Pivot = G.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR));
	const FQuat Q(Along, Roll);
	G.SetLocation(Pivot + Q.RotateVector(G.GetLocation() - Pivot) - Along * Slide);
	G.SetRotation((Q * G.GetRotation()).GetNormalized());
}

FVector FKnightAnimator::MeshToWorld(const FVector& P) const { return ToWorld.TransformPosition(FRotator(0.f, MeshYawDeg, 0.f).RotateVector(P)); }

FTransform FKnightAnimator::RightGripRigWorld() const
{
	FTransform G = L.RightGrip * BoneWorld(JeebAnim::RHand);
	if (L.bTroll && TrollCarryW > 0.005f) G.AddToTranslation(G.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal() * (JeebAnim::TrollCarrySlide() * TrollCarryW));
	if (TwoHandW > 0.005f) PlaceToolInFist(G, ToolRoll, ToolSlide(ToolKind) * FMath::SmoothStep(0.f, 1.f, TwoHandW));
	return G;
}

FTransform FKnightAnimator::RightGripWorld() const
{
	FTransform G = L.RightGrip * BoneWorld(JeebAnim::RHand);
	// (2026-12-09, owner, a repeat: "club handle still not in the troll's hand") The club's grip point goes to the pocket of his DRAWN fingers
	// (TrollPose's fit), wherever the rig file's fist is; the club keeps the rig's direction. The carry's slide may not take the fist off the
	// end of the handle: the club has only Back x its scale behind the grip (17.5 x 1.4 cm) and the slide was 30.
	const bool bFit = L.bTroll && TrollGrip[0].bOk && TrollGrip[0].Type == 1;
	if (bFit)
	{
		const FVector Grip0 = G.TransformPosition(KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR));
		G.AddToTranslation(TrollGripWorld(0) - Grip0);
	}
	if (L.bTroll && TrollCarryW > 0.005f)
	{
		float Slide = JeebAnim::TrollCarrySlide();
		if (bFit) { const JeebGrip::FGrip* Gr = JeebGrip::ForKind(TrollHeldKind, true); if (Gr) Slide = FMath::Min(Slide, FMath::Max(0.f, Gr->Back * TrollHeldScale - 10.f)); }
		G.AddToTranslation(G.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal() * (Slide * TrollCarryW));   // (carried at ease: the club slid head-ward so his fist holds near its end)
	}
	if (TwoHandW > 0.005f) PlaceToolInFist(G, ToolRoll, ToolSlide(ToolKind) * FMath::SmoothStep(0.f, 1.f, TwoHandW));
	if (bFit) return G;
	if (L.bTroll && TrollComp && JeebGrip::Auto())   // (2026-12-05, jeeb.Grip.Auto: the held item moved from the rig file's fist to his DRAWN fist, which sits up to 40 cm elsewhere: GripSolver.h, Docs/PoseCheck.md)
		G.AddToTranslation(TrollFistWorld(false, 0.f).GetLocation() - BoneWorld(JeebAnim::RHand).TransformPosition(JeebGrip::HoleInHand(L, 0)));
	return G;
}

void FKnightAnimator::ToolHands(float& OutOffHaft, float& OutFromButt) const
{
	const FTransform Fist = L.RightGrip * BoneWorld(JeebAnim::RHand);
	const FVector Along = Fist.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
	const FVector Rg = BoneWorld(JeebAnim::RHand).TransformPosition(GripInRightHand(L.RightGrip)), Lg = BoneWorld(JeebAnim::LHand).TransformPosition(GripInLeftHand(L.LeftGrip));
	const float Back = float(FVector::DotProduct(Rg - Lg, Along));
	OutOffHaft = float(FVector::Dist(Lg + Along * Back, Rg));
	OutFromButt = 16.f + ToolSlide(ToolKind) - Back;   // (an axe has 16 cm of haft behind its grip)
}

void FKnightAnimator::TwoHandTool(FPose& P, const FInput& In, float Dt)
{
	const bool bOn = StateKey == 73 || StateKey == 74;
	TwoHandW = FMath::FInterpConstantTo(TwoHandW, bOn ? 1.f : 0.f, Dt, 3.3f);   // (about 0.3 s, eased: the tool turns from how he carries it into both hands without a jump)
	if (bOn) ToolKind = In.Kind;
	ToolRoll = TwoHandW >= 0.005f ? L.ToolPose(P, FMath::SmoothStep(0.f, 1.f, TwoHandW), ToolKind) : 0.f;
}

// A two-bone reach: the arm bends just enough, aims at the spot, then turns round the line from the shoulder to it until the elbow is on the side the hint says. The hand's own turn is the caller's to restore.
void FClipLib::ReachTo(FPose& P, int32 Upper, int32 Mid, int32 End, const FVector& Target, const FVector& ElbowHint) const
{
	const FVector S = BonePos(P, Upper), E = BonePos(P, Mid), H = BonePos(P, End);
	const float A = float(FVector::Dist(S, E)), C = float(FVector::Dist(E, H));
	const float D = FMath::Clamp(float(FVector::Dist(S, Target)), FMath::Abs(A - C) + 1.f, A + C - 0.5f);
	const float Now = FMath::Acos(FMath::Clamp(float(FVector::DotProduct((S - E).GetSafeNormal(), (H - E).GetSafeNormal())), -1.f, 1.f));
	const float Then = FMath::Acos(FMath::Clamp((A * A + C * C - D * D) / (2.f * A * C), -1.f, 1.f));
	FVector Axis = FVector::CrossProduct(S - E, H - E);
	if (Axis.Normalize()) TurnInMesh(P, Mid, FQuat(Axis, Then - Now));
	TurnInMesh(P, Upper, FQuat::FindBetweenNormals((BonePos(P, End) - S).GetSafeNormal(), (Target - S).GetSafeNormal()));
	const FVector Line = (Target - S).GetSafeNormal();
	const FVector ToElbow = BonePos(P, Mid) - S;
	const FVector Cur = (ToElbow - Line * FVector::DotProduct(ToElbow, Line)).GetSafeNormal();
	const FVector Want = (ElbowHint - Line * FVector::DotProduct(ElbowHint, Line)).GetSafeNormal();
	if (!Cur.IsNearlyZero() && !Want.IsNearlyZero())
		TurnInMesh(P, Upper, FQuat(Line, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Cur, Want), Line)), float(FVector::DotProduct(Cur, Want)))));
}

// The left fist on the grip behind the right (the big sword, owner 2026-11-06): the hole in the fist along the blade, the wrist as straight as that allows. If the right arm is out further than the left can
// reach (the one-handed sword's clips, the low sweep, the dash), the right comes in by what is missing and the blade comes with it, as it would with both hands on one grip.
void FClipLib::BothHandsOnGrip(FPose& P, float W, float Below) const
{
	const int32 Arms[6] = { LArm, LFore, LHand, RArm, RFore, RHand };
	FQuat Was[6];
	for (int32 i = 0; i < 6; ++i) Was[i] = P.Rot[Bone[Arms[i]]];
	const FVector RG = GripInRightHand(RightGrip), LG = GripInLeftHand(LeftGrip);
	const FVector LeftHole = LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)).GetSafeNormal();
	// (which way the forearm runs in the hand's own frame, with the wrist straight: from the bind pose)
	FPose R0;
	R0.Rot = RefRot;
	R0.Hip = RefPos[Bone[Hips]];
	FQuat BindHand;
	const FVector BindWrist = BonePos(R0, LHand, &BindHand);
	const FVector ForeInHand = BindHand.UnrotateVector((BindWrist - BonePos(R0, LFore)).GetSafeNormal());
	const float ArmLen = float(FVector::Dist(BonePos(P, LArm), BonePos(P, LFore)) + FVector::Dist(BonePos(P, LFore), BonePos(P, LHand)));
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		FQuat HR, LR;
		const FVector RWrist = BonePos(P, RHand, &HR);
		const FVector Dir = HR.RotateVector(BladeInHand).GetSafeNormal();
		const FVector Grip = RWrist + HR.RotateVector(RG) - Dir * Below;
		// the hand first: along the blade, then rolled about it so the wrist is as straight as it can be
		BonePos(P, LHand, &LR);
		TurnInMesh(P, LHand, FQuat::FindBetweenNormals(LR.RotateVector(LeftHole).GetSafeNormal(), Dir));
		BonePos(P, LHand, &LR);
		const FVector Fore = (Grip - LR.RotateVector(LG) - BonePos(P, LFore)).GetSafeNormal();
		const FVector WantFlat = (Fore - Dir * FVector::DotProduct(Fore, Dir)).GetSafeNormal();
		const FVector NowDir = LR.RotateVector(ForeInHand);
		const FVector NowFlat = (NowDir - Dir * FVector::DotProduct(NowDir, Dir)).GetSafeNormal();
		if (!WantFlat.IsNearlyZero() && !NowFlat.IsNearlyZero())
			TurnInMesh(P, LHand, FQuat(Dir, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(NowFlat, WantFlat), Dir)), float(FVector::DotProduct(NowFlat, WantFlat)))));
		BonePos(P, LHand, &LR);
		FVector Wrist = Grip - LR.RotateVector(LG);
		// the right arm comes in if the left can't get there
		const FVector Shoulder = BonePos(P, LArm);
		const float Over = float(FVector::Dist(Wrist, Shoulder)) - (ArmLen - 1.f);
		if (Over > 0.f)
		{
			const FVector Pull = (Shoulder - Wrist).GetSafeNormal() * Over;
			const FVector RS = BonePos(P, RArm);
			ReachTo(P, RArm, RFore, RHand, RWrist + Pull, BonePos(P, RFore) - RS);
			FQuat Turned;
			BonePos(P, RHand, &Turned);
			TurnInMesh(P, RHand, HR * Turned.Inverse());
			Wrist += Pull;
		}
		ReachTo(P, LArm, LFore, LHand, Wrist, FVector(0.7f, -0.2f, -1.f));
		FQuat Turned;
		BonePos(P, LHand, &Turned);
		TurnInMesh(P, LHand, LR * Turned.Inverse());
	}
	if (W < 0.999f) for (int32 i = 0; i < 6; ++i) P.Rot[Bone[Arms[i]]] = Nlerp(Was[i], P.Rot[Bone[Arms[i]]], W);
}

// The left fist onto the crossbow's stock, where the aiming clip holds it (the crossbow follows the right hand): the arm reaches with the elbow out and down, the hand turned as in that clip.
void FClipLib::CrossLeftHand(FPose& P, float W) const
{
	const int32 Arms[3] = { LArm, LFore, LHand };
	FQuat Was[3];
	for (int32 i = 0; i < 3; ++i) Was[i] = P.Rot[Bone[Arms[i]]];
	FQuat RQ;
	const FVector RW = BonePos(P, RHand, &RQ);
	const FTransform Want = LeftOnCross * CrossInHand * FTransform(RQ, RW);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		ReachTo(P, LArm, LFore, LHand, Want.GetLocation(), FVector(0.7f, -0.2f, -1.f));
		FQuat Turned;
		BonePos(P, LHand, &Turned);
		TurnInMesh(P, LHand, Want.GetRotation() * Turned.Inverse());
	}
	if (W < 0.999f) for (int32 i = 0; i < 3; ++i) P.Rot[Bone[Arms[i]]] = Nlerp(Was[i], P.Rot[Bone[Arms[i]]], W);
}

// When the big sword is in both hands: every attack, and on guard standing still. Walking or running, he carries it in the right. In its own swings (the two-handed clip) the blade lies on the line through his fists.
void FKnightAnimator::GreatGripLine(FPose& P, const FInput& In, float Dt)
{
	const bool bGreat = In.Kind == JeebItems::K_Broadsword && !L.bTroll;   // (2026-11-24: in the troll's fist it is a one-hand sword; his left hand's hole is 40 cm from the wrist and never found the grip)
	const bool bAttack = StateKey >= 30 && StateKey < 40;
	const bool bOwnClip = bGreat && (StateKey == 30 || StateKey == 31 || StateKey == 32 || StateKey == 37);
	GreatW = FMath::FInterpConstantTo(GreatW, bGreat && (bAttack || (bOnGuard && !bMoving && StateKey == 2)) ? 1.f : 0.f, Dt, bAttack ? 10.f : 4.f);
	GreatLineW = FMath::FInterpConstantTo(GreatLineW, bOwnClip ? 1.f : 0.f, Dt, 10.f);
	if (GreatLineW > 0.005f) L.ToolPose(P, FMath::SmoothStep(0.f, 1.f, GreatLineW), In.Kind);
}

// Holds a cut at a height, by how far each part must go: the upper arm brings the hand to HandWant, the wrist brings the point to TipWant. The way the blade points across the floor stays the clip's,
// no faster than a fast swing where it passes nearly straight up or down (there it has no real heading and could swap sides in a frame).
void FKnightAnimator::LevelCut(FPose& B, int32 Kind, float W, float HandWant, float TipWant, float Dt)
{
	if (W <= 0.001f) return;
	const FVector Sh = BonePos(B, RArm);
	const FVector ToHand = BonePos(B, RHand) - Sh;
	const float Len = FMath::Max(float(ToHand.Size()), 1.f);
	const FVector FlatArm = FVector(ToHand.X, ToHand.Y, 0.f).GetSafeNormal();
	if (!FlatArm.IsNearlyZero())
	{
		const float SinE = FMath::Clamp((HandWant - float(Sh.Z)) / Len, -0.98f, 0.98f);
		const FVector WantArm = FlatArm * FMath::Sqrt(1.f - SinE * SinE) + FVector::UpVector * SinE;
		TurnInMesh(B, RArm, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ToHand / Len, WantArm), W));
	}
	FQuat HandRot;
	const FVector HandAt = BonePos(B, RHand, &HandRot);
	const FVector Dir = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
	const float RawHeading = FVector2D(Dir.X, Dir.Y).Size() > 0.02f ? FMath::Atan2(float(Dir.Y), float(Dir.X)) : CutHeading;
	const float MaxTurn = FMath::DegreesToRadians(2600.f) * Dt;
	CutHeading = Time - CutAt > 0.1f ? RawHeading : FMath::UnwindRadians(CutHeading + FMath::Clamp(FMath::FindDeltaAngleRadians(CutHeading, RawHeading), -MaxTurn, MaxTurn));
	CutAt = Time;
	const FVector FlatDir(FMath::Cos(CutHeading), FMath::Sin(CutHeading), 0.f);
	const float SinB = FMath::Clamp((TipWant - float(HandAt.Z)) / (9.f + WeaponDesign::BladeReach(Kind)), -0.98f, 0.98f);
	const FVector WantDir = FlatDir * FMath::Sqrt(1.f - SinB * SinB) + FVector::UpVector * SinB;
	TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Dir, WantDir), W));
}

// How far the arm reaches out through a swing: U through it, From..To its hit frames
static float SwingReach(float U, float From, float To) { return FMath::SmoothStep(From * 0.3f, From + 0.1f, U) * (1.f - FMath::SmoothStep(To, 1.f, U)); }
static constexpr float Jab1Reach = 34.f, Jab2Reach = 34.f;   // (owner 2026-11-11: the second reaches as far as the first; in its cut the arm is already straight, so this only acts in the wind-up)
static constexpr float ChargeApexU = 0.25f;   // (AKnightCharacter::SmashApexT: where the first swing waits while the button decides)

// A boot flat on the floor being dragged across it, in a swing's recovery or rising from a slide, lifts for those frames: a small step, not a slide
void FKnightAnimator::LiftDraggedFeet(FPose& P, const FInput& In, float Dt)
{
	const bool bOn = !In.bFalling && StateKey != 72 && ((StateKey >= 30 && StateKey < 40) || LiftWindow > 0.f);
	LiftWindow = FMath::Max(0.f, LiftWindow - Dt);
	JabStepT = FMath::Max(0.f, JabStepT - Dt);
	if (!bOn && FootLift[0] <= 0.f && FootLift[1] <= 0.f) return;
	const FVector VW = FRotator(0.f, -In.Rot.Yaw - MeshYawDeg, 0.f).RotateVector(FVector(In.Vel.X, In.Vel.Y, 0.f));
	const int32 Foot[2] = { LFoot, RFoot }, Knee[2] = { LLeg, RLeg }, Thigh[2] = { LUp, RUp };
	for (int32 i = 0; i < 2; ++i)
	{
		FQuat FootRot;
		const FVector F = BonePos(P, Foot[i], &FootRot);
		const float Slide = F.Z < 14.f ? FVector2D((F - FootPrev[i]) / FMath::Max(Dt, 0.001f) + VW).Size() : 0.f;
		FootPrev[i] = F;
		const float Want = bOn && Dt < 0.05f ? FMath::Clamp((Slide - 60.f) * 0.12f, 0.f, JabStepT > 0.f ? 15.f : 9.f) : 0.f;   // (a step between the jabs lifts higher: a real step)
		FootLift[i] = FMath::FInterpTo(FootLift[i], Want, Dt, Want > FootLift[i] ? 12.f : 10.f);
		if (FootLift[i] < 0.2f) { FootLift[i] = Want > 0.f ? FootLift[i] : 0.f; continue; }
		// (the knee bends just enough, then the thigh aims the foot at the spot; the boot keeps its own angle)
		const FVector H = BonePos(P, Thigh[i]), K = BonePos(P, Knee[i]), T = F + FVector(0.f, 0.f, FootLift[i]);
		const float A = FVector::Dist(H, K), C = FVector::Dist(K, F);
		const float D = FMath::Clamp(float(FVector::Dist(H, T)), FMath::Abs(A - C) + 1.f, A + C - 0.5f);
		const float Now = FMath::Acos(FMath::Clamp(float(FVector::DotProduct((H - K).GetSafeNormal(), (F - K).GetSafeNormal())), -1.f, 1.f));
		const float Then = FMath::Acos(FMath::Clamp((A * A + C * C - D * D) / (2.f * A * C), -1.f, 1.f));
		FVector Axis = FVector::CrossProduct(H - K, F - K);
		if (Axis.Normalize()) TurnInMesh(P, Knee[i], FQuat(Axis, Then - Now));
		const FVector F2 = BonePos(P, Foot[i]);
		TurnInMesh(P, Thigh[i], FQuat::FindBetweenNormals((F2 - H).GetSafeNormal(), (T - H).GetSafeNormal()));
		FQuat Turned;
		BonePos(P, Foot[i], &Turned);
		TurnInMesh(P, Foot[i], FootRot * Turned.Inverse());
	}
}

// Feet on the ground (2026-12-08, agent creatures; the polish lead's JEEBFOOTGROUND found the long run stride sinking a toe on steep road, and
// he stood on stairs with one boot in the air). Every frame his mesh is drawn: a short trace down under each boot and one under his middle
// (the reference, so snow sink and the capsule's float cancel out); the hips drop by the lower boot's depth (never rise), each leg reaches
// its own ground (two-bone, the knee kept in its plane) and a boot near the ground tips to the slope (at most 25 degrees). Off in the air,
// rolling, climbing, swimming, sitting, riding, on the broom, knocked down, sliding and in emotes, eased in and out. Players' machines only
// (it needs the mesh): the server's pose and hit boxes never see it, and each machine does its own other players' knights.
static TAutoConsoleVariable<int32> CVarKnightFootIK(TEXT("jeeb.Knight.FootIK"), 1,
	TEXT("The knight's and wizard's boots on slopes and stairs (looks only): 1 on, 0 off, 2 the troll too."), ECVF_Default);
void FKnightAnimator::FootIK(const FInput& In, float Dt)
{
	UWorld* W = Comp ? Comp->GetWorld() : nullptr;
	if (!W || Dt <= 0.f) return;
	// players' bodies only (2026-12-08, online test: the town guards and foe knights that share this animator are updated only now and then
	// when far, and their feet jumped up to 86 cm between updates; they keep their clips' feet)
	if (!Cast<APawn>(Comp->GetOwner())) return;
	const int32 Mode = CVarKnightFootIK.GetValueOnGameThread();
	const bool bOn = Mode > 0 && (!L.bTroll || Mode >= 2) && !In.bFalling && !In.bRolling && !In.bClimbing && In.WallMode == 0 && In.SwimMode == 0
		&& !In.bSitting && !In.bMounted && !In.bBroom && !In.bKnockedDown && !In.bSliding && In.Emote == 0 && In.LeapFly < 0.f && StateKey != 999 && !(StateKey >= 80 && StateKey <= 95);
	FootIKW = FMath::FInterpConstantTo(FootIKW, bOn ? 1.f : 0.f, Dt, bOn ? 3.f : 6.f);
	if (FootIKW <= 0.001f) { FootIKHip = 0.f; FootIKG[0] = FootIKG[1] = 0.f; return; }
	const FTransform MW(ToWorld.GetRotation() * FQuat(FRotator(0.f, MeshYawDeg, 0.f)), ToWorld.GetLocation());
	const float FloorZ = float(ToWorld.GetLocation().Z);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KnightFootIK), false, Comp->GetOwner());
	FCollisionObjectQueryParams Obj; Obj.AddObjectTypesToQuery(ECC_WorldStatic); Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	auto Down = [&](const FVector& At, float& OutZ, FVector& OutN)
	{
		FHitResult H;
		if (!W->LineTraceSingleByObjectType(H, FVector(At.X, At.Y, FloorZ + 55.f), FVector(At.X, At.Y, FloorZ - 75.f), Obj, Q) || H.ImpactNormal.Z < 0.6f) return false;
		OutZ = float(H.ImpactPoint.Z); OutN = H.ImpactNormal; return true;
	};
	float GC = FloorZ; FVector NC = FVector::UpVector;
	const bool bMid = Down(ToWorld.GetLocation(), GC, NC);
	const int32 FB[2] = { LFoot, RFoot }, UB[2] = { LUp, RUp }, KB[2] = { LLeg, RLeg };
	FVector F[2]; FQuat FQ[2]; float GZ[2] = { GC, GC };
	for (int32 s = 0; s < 2; ++s)
	{
		F[s] = BonePos(Final, FB[s], &FQ[s]);
		float Z = GC; FVector Nw = FVector::UpVector;
		const bool bHit = bMid && Down(MW.TransformPosition(F[s]), Z, Nw);
		GZ[s] = bHit ? Z : GC;
		FootIKG[s] = FMath::FInterpTo(FootIKG[s], bHit ? FMath::Clamp(Z - GC, -45.f, 45.f) : 0.f, Dt, 20.f);
		FootIKN[s] = FMath::VInterpTo(FootIKN[s], bHit ? MW.InverseTransformVectorNoScale(Nw) : FVector::UpVector, Dt, 14.f).GetSafeNormal();
		if (FootIKN[s].IsNearlyZero()) FootIKN[s] = FVector::UpVector;
	}
	FootIKHip = FMath::FInterpTo(FootIKHip, FMath::Clamp(FMath::Min(FootIKG[0], FootIKG[1]), -35.f, 0.f), Dt, 12.f);
	const float Wt = FMath::SmoothStep(0.f, 1.f, FootIKW);
	Final.Hip.Z += FootIKHip * Wt;
	const float LowZ = FMath::Min(float(F[0].Z), float(F[1].Z));
	for (int32 s = 0; s < 2; ++s)
	{
		const FVector Goal = F[s] + FVector(0.f, 0.f, FootIKG[s] * Wt);
		if (FVector::DistSquared(Goal, BonePos(Final, FB[s])) > 0.01f) L.ReachTo(Final, UB[s], KB[s], FB[s], Goal, FVector(s ? -0.2f : 0.2f, 1.f, 0.2f));
		// the boot keeps the clip's turn, tipped to its ground while it is down
		FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, FootIKN[s]);
		const float Ang = float(Tilt.GetAngle());
		if (Ang > 0.44f) Tilt = FQuat::Slerp(FQuat::Identity, Tilt, 0.44f / Ang);
		const float TipW = Wt * (1.f - FMath::SmoothStep(4.f, 18.f, float(F[s].Z) - LowZ));
		const FQuat Want = (FQuat::Slerp(FQuat::Identity, Tilt, TipW) * FQ[s]).GetNormalized();
		FQuat Now; BonePos(Final, FB[s], &Now);
		TurnInMesh(Final, FB[s], Want * Now.Inverse());
	}
#if !UE_BUILD_SHIPPING
	// (online test, -FootIKJitter: the worst frame-to-frame change of the IK's hip drop and foot lift in each 2 s, for his own knight and for
	// others' (remote, moved by replication), so a remote body's IK can be checked for twitching; JEEBFOOTIKJIT)
	static const bool bJit = FParse::Param(FCommandLine::Get(), TEXT("FootIKJitter"));
	if (bJit)
	{
		const float Hp = FootIKHip * Wt, Gs = (FootIKG[0] + FootIKG[1]) * Wt;
		FootIKJit[2] = FMath::Max(FootIKJit[2], FMath::Max(FMath::Abs(Hp - FootIKJit[0]), FMath::Abs(Gs - FootIKJit[1])));
		FootIKJit[0] = Hp; FootIKJit[1] = Gs;
		if ((FootIKJit[3] += Dt) > 2.f)
		{
			const APawn* Pw = Cast<APawn>(Comp->GetOwner());
			UE_LOG(LogTemp, Display, TEXT("JEEBFOOTIKJIT %s %s w %.2f hips %.1f worst step %.2f cm speed %.0f"), Pw ? *Pw->GetName() : TEXT("?"),
				Pw && Pw->IsLocallyControlled() ? TEXT("local") : TEXT("remote"), Wt, Hp, FootIKJit[2], FVector2D(In.Vel.X, In.Vel.Y).Size());
			FootIKJit[2] = FootIKJit[3] = 0.f;
		}
	}
#endif
	// (test pictures, -JeebShot: each boot's height over its own ground before and after, cm; JEEBFOOTGROUND measures him on the road)
	if (In.bShotLog && (FootIKLogT += Dt) > 0.25f)
	{
		FootIKLogT = 0.f;
		const FVector A0 = MW.TransformPosition(BonePos(Final, LFoot)), A1 = MW.TransformPosition(BonePos(Final, RFoot));
		UE_LOG(LogTemp, Log, TEXT("JEEBFOOTIK w %.2f hips %.1f ground L %.1f R %.1f (cm from his middle's) boot over ground L %.1f -> %.1f R %.1f -> %.1f speed %.0f"),
			Wt, FootIKHip * Wt, FootIKG[0], FootIKG[1], float(MW.TransformPosition(F[0]).Z) - GZ[0], float(A0.Z) - GZ[0], float(MW.TransformPosition(F[1]).Z) - GZ[1], float(A1.Z) - GZ[1], FVector2D(In.Vel.X, In.Vel.Y).Size());
	}
}

int32 FKnightAnimator::ChooseAction(float Dt, const FInput& In, FPose& B, float& OutBlend)
{
	const FVector V = In.Vel;
	const float Speed = FVector2D(V.X, V.Y).Size();
	const bool bAir = In.bFalling;
	PlayDt = Dt;

	// landing and being hit are moments, not states: catch them here
	if (bAir) { AirT += Dt; PeakFall = FMath::Max(PeakFall, float(-V.Z)); bWasAir = true; }
	else
	{
		LandT = bWasAir ? 0.f : LandT + Dt;
		if (bWasAir)
		{
			bLandHard = PeakFall > 1250.f; LandStrength = FMath::Clamp(0.3f + PeakFall / 1200.f, 0.3f, 1.f); bWasAir = false; PeakFall = 0.f;
			LandFor = 0.f;
			if (const FMove* M = bLandHard ? Moves.Find(TEXT("LandHard")) : nullptr) LandFor = (M->ClipEnd - M->ClipStart) / FMath::Max(M->ClipHit, 0.1f);
		}
		AirT = 0.f;
	}
	if (In.StunLeft > PrevStun + 0.01f)
	{
		++HitSerial;
		// which way the blow pushed him picks the flinch
		const FVector LV = In.Rot.UnrotateVector(V);
		const bool bPushed = FVector2D(LV.X, LV.Y).Size() > 60.f;
		HitPick = In.StunLeft >= 0.5f ? 0 : (!bPushed || LV.X < -FMath::Abs(LV.Y)) ? 1 + (HitSerial % 2) : LV.X > FMath::Abs(LV.Y) ? 3 : LV.Y > 0.f ? 4 : 5;
	}
	PrevStun = In.StunLeft;
	if (In.bKnockedDown && !bWasDown) { bFallPushed = Speed > 100.f; }
	bWasDown = In.bKnockedDown;
	if (In.bKnockedDown && In.KnockPhase == 1 && RiseLeft <= 0.f) RiseLeft = 1.f;   // (the rising plays on a little past the locked part, unless he moves off)

	if (In.WallMode != WallModePrev) { WallModePrev = In.WallMode; WallModeT = 0.f; } else WallModeT += Dt;
	// Which state
	int32 Key = 0;
	if (In.SwimMode != 0) Key = SwimKey(Dt, In);   // (in the water nothing else plays: KnightAnimatorSwim.cpp)
	else if (In.bKnockedDown) Key = In.KnockPhase == 1 ? 11 : 10;
	else if (In.bRolling) Key = 20;
	else if (In.Move != EMove::None)
	{
		switch (In.Move)
		{
		case EMove::Rebound: Key = 36; break;
		case EMove::Kick: Key = 33; break;
		case EMove::Sweep: Key = 34; break;
		case EMove::Dash: Key = 35; break;
		case EMove::SmashCharge: Key = 32; break;
		case EMove::SmashSwing: case EMove::SmashEnd: Key = 37; break;
		case EMove::Jab2: Key = 31; break;
		case EMove::Thrust: Key = 38; break;
		case EMove::Cast: Key = 39; break;
		default: Key = 30; break;
		}
	}
	else if (In.StunLeft > 0.f) Key = 60 + HitSerial % 3;
	else if (RiseLeft > 0.f && !bMoving) Key = 11;
	else if (In.bDrinking) Key = 76;
	else if (In.WallMode != 0) Key = WallKey(Dt, In);   // (free climbing and the mantle)
	else if (In.bClimbing) Key = 70;
	else if (In.bSitting || In.bMounted) Key = 71;   // (riding uses the sitting pose, raised to the saddle: case 71)
	else if (In.bSliding) Key = 72;
	else if (In.bSwinging) Key = In.bSideways ? 73 : 74;
	else if (In.bFishing) Key = 75;
	else if (In.Emote != 0 && !bAir) Key = 100 + In.Emote;   // (an emote: KnightAnimatorEmote.cpp)
	else if (!bAir && bLandHard && LandT < LandFor && !bMoving && In.BowMode == 0) Key = 51;
	if (Key != 11) RiseLeft = 0.f;
	if ((Key >= 30 && Key < 40) || (Key >= 60 && Key < 70) || Key == 10 || Key == 11) CombatT = 4.f; else CombatT = FMath::Max(CombatT - Dt, 0.f);

	ActionT = Key == LastActionKey ? ActionT + Dt : 0.f;
	LastActionKey = Key;

	// Rolls go the way he rolls, whichever way he faces
	float YawWant = 0.f;
	bRollBack = false;
	if (Key == 20)
	{
		float A = In.RollYaw;
		if (FMath::Abs(A) > 135.f) { bRollBack = true; A = FMath::UnwindDegrees(A + 180.f); }
		YawWant = A;
	}
	YawNow = FMath::FInterpTo(YawNow, YawWant, Dt, Key == 20 ? 22.f : 12.f);

	// A jump is not a move (owner, 2026-11-05): he is lifted from whatever he is doing, so the legs keep the way they face, the arms keep drawing the bow or holding the guard, and no key
	// changes, so nothing resets. Only the legs answer: the knees come up a little in the air, a long fall eases into the falling pose, and landing the knees give by how fast he came down.
	AirShare = FMath::FInterpTo(AirShare, bAir ? 1.f : 0.f, Dt, bAir ? 7.f : 16.f);
	FallShare = FMath::FInterpTo(FallShare, bAir ? FMath::SmoothStep(0.55f, 1.2f, AirT) : 0.f, Dt, bAir ? 5.f : 12.f);
	if (Key == 0)
	{
		const float Tuck = (bAir && In.LeapFly >= 0.f) ? TrollLeapAir(In, B) : -1.f;   // (the troll's charged jump: stretched off the ground, then tucked)
		const float Knees = (Tuck >= 0.f ? Tuck : AirShare * 0.33f) + (LandT < 0.34f ? FMath::Sin(LandT / 0.34f * PI) * 0.8f * LandStrength : 0.f);
		if (Knees > 0.005f)
			if (const FClip* C = Get(TEXT("FallLand")))
			{
				Sample(*C, 0.5f, Over, false);
				Overlay(B, Over, 0.f, FMath::Min(Knees, 1.f));
			}
		if (FallShare > 0.005f)
			if (const FClip* C = Get(TEXT("FallIdle")))
			{
				Sample(*C, Time, Over, true);
				Overlay(B, Over, In.BowMode == 1 ? 0.f : 0.5f * FallShare, FallShare);   // (half at most: its arms go right up, which would throw the shield over his head)
			}
	}
	if (Key == 0) return 0;
	const auto& Tn = JeebTune::V();
	if (Key >= 80 && Key <= 91) { WallPlay(Key, In, B, OutBlend); return Key; }
	if (Key >= 92 && Key <= 95) { SwimPlay(Key, In, B, OutBlend); return Key; }
	if (Key >= 100 && Key < 130) { EmotePlay(Key, In, B, OutBlend); return Key; }
	switch (Key)
	{
	case 10:
	{
		const TCHAR* Nm = bFallPushed ? TEXT("FallPushed") : TEXT("FallDropped");
		if (const FMove* M = Moves.Find(Nm))
		{
			const float U = FMath::Clamp(ActionT / FMath::Max(M->ClipHit, 0.1f), 0.f, 1.f);
			PlayLift = 3.f * U;
			PlayAt(Nm, FMath::Lerp(M->ClipStart, M->ClipEnd, U), 1000.f, B, &OutBlend);   // (ClipHit: how long the fall shows)
			// (lying there, he breathes)
			TurnInMesh(B, Spine1, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(FMath::Sin(Time * 2.4f) * 1.2f * U)));
		}
		break;
	}
	case 11:
	{
		if (const FMove* M = Moves.Find(TEXT("Rise")))
		{
			// (ClipHit..ClipFollow: where the locked part ends in the clip; he is free to move after KnockRise)
			const float Show = FMath::Max(M->ClipFollow, 0.1f);
			const float T = FMath::Lerp(M->ClipStart, M->ClipEnd, FMath::Clamp(ActionT / Show, 0.f, 1.f));
			// (his boots sink through this clip's floor while he gathers himself: up on them, then out by the time he stands)
			PlayLift = FMath::Lerp(3.f, 9.f, FMath::SmoothStep(3.f, 4.f, T)) * (1.f - FMath::SmoothStep(4.8f, 5.6f, T));
			PlayKeepOffArm = 0.65f;   // (the clip pushes off an empty left hand; the shield on it would stand out to the side)
			PlayAt(TEXT("Rise"), T, 1000.f, B, &OutBlend);
			RiseLeft = Show - ActionT;
		}
		break;
	}
	case 20:
	{
		if (const FMove* M = Moves.Find(TEXT("Roll")))
		{
			const float U = FMath::Clamp(In.RollU, 0.f, 1.f);
			// (backward: the clip run in reverse, from the crouch where it comes up, right over his shoulders to his hands on the floor. He pushes up from there
			// in the blend out, because the clip's own start is a lean forward.)
			if (bRollBack) PlayUpper = PlayLower = 1.f - 0.5f * FMath::SmoothStep(0.75f, 1.f, U);
			PlayAt(TEXT("Roll"), bRollBack ? FMath::Lerp(M->ClipEnd - 0.3f, M->ClipStart + 0.2f, U) : FMath::Lerp(M->ClipStart, M->ClipEnd, U), 1000.f, B, &OutBlend);
		}
		break;
	}
	case 30: case 31:
	{
		const bool b2 = Key == 31;
		// (2026-11-22, owner: "I want the swing to be a one-handed swing like the knight": the troll swings the club with the knight's own sword
		// cuts, and TrollClubClear keeps the long club off his belly. -TrollOldSwing (test builds): his own two-handed blows of 2026-11-21.)
		if (L.bTroll && JeebItems::IsClubKind(In.Kind) && bTrollOldSwing) { TrollClubSwing(In, B, OutBlend, b2); break; }
		// (2026-11-24, owner: "his club swings need review (natural path, weight, follow-through)": on his body the knight's cuts doubled him over to the
		// floor. His own one-handed blows now, standing up: KnightAnimatorTroll.cpp TrollSwingOneHand. The broadsword, a one-hand sword in his fist, swings the same.)
		if (L.bTroll && (JeebItems::IsClubKind(In.Kind) || In.Kind == JeebItems::K_Broadsword) && !bTrollKnightSwing) { TrollSwingOneHand(In, B, OutBlend, b2); break; }
		const bool bGreat = In.Kind == JeebItems::K_Broadsword && !L.bTroll;   // (the big sword has its own two-handed rows; it has no shield to keep still)
		const TCHAR* Nm = b2 ? (bGreat ? TEXT("Great_Jab2") : TEXT("Jab2")) : (bGreat ? TEXT("Great_Jab1") : TEXT("Jab1"));
		if (const FMove* M = Moves.Find(Nm))
		{
			const float U = In.MoveU;   // (past 1: the still moment after the swing, Tuning.ini Jab1Pause / Jab2Pause)
			const float From = b2 ? Tn.Jab2From : Tn.Jab1From, To = b2 ? Tn.Jab2To : Tn.Jab1To;
			const float UEnd = 1.f + (b2 ? Tn.Jab2Pause : Tn.Jab1Pause) / FMath::Max(b2 ? Tn.Jab2Share : Tn.Jab1Share, 0.05f);
			// (owner 2026-11-06) The first swing and a charge start the same way, since nobody can tell yet which it is: the blade only comes up beside him, and the deep draw is the charge's
			// (case 32). It used to go on behind his back here and then come forward again for the charge. Let go, and it goes from there into the cut.
			float W = 1.f;
			if (!b2)
				if (const FMove* J = Moves.Find(bGreat ? TEXT("Great_JabCharge") : TEXT("JabCharge")))
				{
					W = FMath::SmoothStep(ChargeApexU, From + 0.12f, U);
					PlayKeepOffArm = bGreat ? 0.f : 0.6f;
					PlayAt(bGreat ? TEXT("Great_JabCharge") : TEXT("JabCharge"), MoveClipTime(*J, ChargeApexU, Tn.Jab1From, Tn.Jab1To), Speed, B, &OutBlend);
				}
			PlayKeepOffArm = bGreat ? 0.f : 0.6f;   // (the shield stays mostly where it is held)
			PlayUpper = PlayLower = W;
			// (owner 2026-11-11, Ocarina of Time's pace) After the cut the follow-through slows to a stop over most of the pause and holds there, instead of running on into
			// the recovery: a fast cut, then a still moment. The blend out (or the next swing) takes him on from that held end.
			float ClipT = MoveClipTime(*M, U, From, To);
			if (U > To)
			{
				const float S = FMath::Clamp((U - To) / FMath::Max((UEnd - To) * 0.7f, 0.01f), 0.f, 1.f);
				ClipT = FMath::Lerp(M->ClipFollow, M->ClipEnd, 1.f - FMath::Square(1.f - S));
			}
			PlayAt(Nm, ClipT, Speed, B, &OutBlend);
			if (!b2 && StateKey == 31) OutBlend = FMath::Max(OutBlend, 0.12f);   // (from the second swing's held end, high on his right, the blade has a long way round: not in one frame)
			// (the second swing's arm stays out through its pause, held at the end of its cut)
			const float ReachW = b2 ? FMath::SmoothStep(From * 0.3f, From + 0.1f, U) : SwingReach(U, From, To);
			if (!bGreat) ExtendArm(B, b2 ? Jab2Reach : Jab1Reach, ReachW);   // (owner 2026-11-06: the arm out further in both swings)
			if (L.bTroll) TrollClubClear(B);
		}
		break;
	}
	case 32: case 37:
	{
		const bool bGreat = In.Kind == JeebItems::K_Broadsword && !L.bTroll;
		const FClip* TrollRest = L.bTroll && JeebItems::IsClubKind(In.Kind) && !bTrollOldSwing && !bTrollKnightSwing
			&& TrollClipsOn() && TrollUprightGuard() ? Get(TEXT("TrollIdle")) : nullptr;
		const TCHAR* SmashRow = bGreat ? TEXT("Great_Smash") : TEXT("Smash");
		if (const FMove* M = Moves.Find(SmashRow))
		{
			if (In.Move == EMove::SmashCharge)
			{
				// (owner 2026-11-06) It starts exactly where the swing was holding, with the blade up beside him, and draws back into the big wind-up over the whole charge, never forward. The shake
				// is in the hand and a little of the forearm, across the blade, so the shoulders stay still.
				const float C = FMath::Clamp(In.SmashCharge, 0.f, 1.f), Creep = C * C * (3.f - 2.f * C);
				if (const FMove* J = Moves.Find(bGreat ? TEXT("Great_JabCharge") : TEXT("JabCharge")))
				{
					PlayKeepOffArm = bGreat ? 0.f : 0.6f;
					PlayAt(bGreat ? TEXT("Great_JabCharge") : TEXT("JabCharge"), MoveClipTime(*J, ChargeApexU, Tn.Jab1From, Tn.Jab1To), Speed, B, nullptr);
					if (!bGreat) ExtendArm(B, Jab1Reach, SwingReach(In.MoveU, Tn.Jab1From, Tn.Jab1To) * (1.f - Creep));
				}
				PlayKeepOffArm = bGreat ? 0.f : 0.7f;
				PlayUpper = PlayLower = Creep;
				PlayAt(SmashRow, M->ClipHit, Speed, B, &OutBlend);
				ShakePhase = FMath::Fmod(ShakePhase + Dt * (7.3f + 8.1f * C), 2.f * PI);
				FQuat HandRot;
				BonePos(B, RHand, &HandRot);
				const FVector Across = FVector::CrossProduct(HandRot.RotateVector(L.BladeInHand), FVector::UpVector).GetSafeNormal();
				if (!Across.IsNearlyZero())
				{
					const float Shake = FMath::DegreesToRadians((1.5f + 2.5f * C) * FMath::SmoothStep(0.f, 0.1f, C)) * FMath::Sin(ShakePhase);
					TurnInMesh(B, RFore, FQuat(Across, Shake * 0.35f));
					TurnInMesh(B, RHand, FQuat(Across, Shake * 0.65f));
				}
			}
			else
			{
				float T = M->ClipHit;
				if (In.Move == EMove::SmashSwing)
					T = FMath::Lerp(M->ClipHit, M->ClipFollow, In.SmashSwingU);
				else
					// (the clip loops, so it reaches its end still at full speed: he slows into the stance instead of stopping dead)
					T = FMath::Lerp(M->ClipFollow, M->ClipEnd, FMath::Sin(In.SmashEndU * HALF_PI));
				PlayKeepOffArm = bGreat ? 0.f : 0.7f;   // (the clip lays the shield out flat like a tray: it stays mostly where the stance has it)
				PlayAt(SmashRow, T, Speed, B, &OutBlend);
				OutBlend = FMath::Lerp(0.2f, 0.05f, In.SmashCharge);   // (from the held wind-up into the swing: let go early and he is still nearer the small pull-back, and has further to come)
			}
			if (TrollRest)
			{
				// SlashDown supplies the charged club's forward arc. Build the body on
				// the troll's own stance and reach for that arc from an upright spine.
				const FPose Charged = B;
				const float KeepArm = TrollRestArmWant;
				Sample(*TrollRest, IdleT, B, true);
				TrollIdleTall(B, *TrollRest);
				TrollRestArmWant = KeepArm;
				const float End = 1.f + Tn.Jab1Pause / FMath::Max(Tn.Jab1Share, 0.05f);
				const float U = In.Move == EMove::SmashCharge ? FMath::Lerp(ChargeApexU, Tn.Jab1From, In.SmashCharge)
					: In.Move == EMove::SmashSwing ? FMath::Lerp(Tn.Jab1From, Tn.Jab1To, In.SmashSwingU) : FMath::Lerp(Tn.Jab1To, End, In.SmashEndU);
				TrollSwingUpright(B, Charged, Charged, U, Tn.Jab1From, Tn.Jab1To, End);
			}
		}
		break;
	}
	case 33:
		if (L.bTroll) { TrollPunch(In, B, OutBlend); break; }   // (the troll: a left punch in place of the kick, KnightAnimatorTroll.cpp)
		if (const FMove* M = Moves.Find(TEXT("Kick")))
			PlayAt(TEXT("Kick"), MoveClipTime(*M, In.MoveU, Tn.KickActiveFrom, Tn.KickActiveTo), 1000.f, B, &OutBlend);
		break;
	case 34:
		if (const FMove* M = Moves.Find(TEXT("Sweep")))
		{
			// (from the end of the cut the clip waits, the hand stays on the side the cut finished, and only the wrist moves: one curl up, then the slow way back to the guard with the tip already high)
			PlayKeepOffArm = 0.7f;   // (as in the smash: the clip lays the shield out flat)
			PlayAt(TEXT("Sweep"), MoveClipTime(*M, FMath::Min(In.MoveU, Tn.SweepActiveTo), Tn.SweepActiveFrom, Tn.SweepActiveTo), 1000.f, B, &OutBlend);
			// The clip cuts at his waist, and this is a cut at the ankles (owner, 2026-11-05, with a line drawn on a screenshot): over the hit frames the chest leans in, the arm drops and
			// the wrist points the blade down, so the tip skims just over the floor and curls back up at the end. By how far each must go, so that it fades in and out with the move.
			const float W = FMath::SmoothStep(Tn.SweepActiveFrom - 0.24f, Tn.SweepActiveFrom, In.MoveU) * (1.f - 0.6f * FMath::SmoothStep(Tn.SweepActiveTo, 1.f, In.MoveU));
			const float Curl = FMath::SmoothStep(Tn.SweepActiveTo - 0.08f, 1.f, In.MoveU);
			if (W > 0.001f)
			{
				constexpr float LeanDeg = 20.f, HandWant = 44.f, TipWant = 12.f;
				TurnInMesh(B, Spine, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-LeanDeg * W)));
				ExtendArm(B, 45.f, W);   // (owner 2026-11-06: stretched well out; the blade and its hit boxes go with the hand)
				const FVector Sh = BonePos(B, RArm);
				const FVector ToHand = BonePos(B, RHand) - Sh;
				const float Len = FMath::Max(float(ToHand.Size()), 1.f);
				const FVector FlatArm = FVector(ToHand.X, ToHand.Y, 0.f).GetSafeNormal();
				if (!FlatArm.IsNearlyZero() && ToHand.Z / Len > (HandWant - Sh.Z) / Len)
				{
					const float SinE = FMath::Clamp((HandWant - float(Sh.Z)) / Len, -0.98f, 0.98f);
					const FVector WantArm = FlatArm * FMath::Sqrt(1.f - SinE * SinE) + FVector::UpVector * SinE;
					TurnInMesh(B, RArm, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ToHand / Len, WantArm), W));
				}
				FQuat HandRot;
				const FVector HandAt = BonePos(B, RHand, &HandRot);
				const FVector Dir = HandRot.RotateVector(L.BladeInHand).GetSafeNormal();
				// (the clip's blade passes nearly straight up or down on the way in, where it has no real heading and can swap sides in a frame: the heading across the floor turns no faster than a fast swing)
				const float RawHeading = FVector2D(Dir.X, Dir.Y).Size() > 0.02f ? FMath::Atan2(float(Dir.Y), float(Dir.X)) : SweepHeading;
				const float MaxHeadingTurn = FMath::DegreesToRadians(W < 0.999f ? 1500.f : 2600.f) * Dt;   // (slower on the way in: the point comes round once, never back and forth)
				SweepHeading = Time - SweepAt > 0.1f ? RawHeading : FMath::UnwindRadians(SweepHeading + FMath::Clamp(FMath::FindDeltaAngleRadians(SweepHeading, RawHeading), -MaxHeadingTurn, MaxHeadingTurn));
				SweepAt = Time;
				const FVector FlatDir(FMath::Cos(SweepHeading), FMath::Sin(SweepHeading), 0.f);
				const float Reach = 9.f + WeaponDesign::BladeReach(In.Kind);
				{
					const float SinB = FMath::Lerp(FMath::Clamp((TipWant - float(HandAt.Z)) / Reach, -0.98f, 0.98f), 0.8f, Curl);
					const FVector WantDir = FlatDir * FMath::Sqrt(1.f - SinB * SinB) + FVector::UpVector * SinB;
					TurnInMesh(B, RHand, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Dir, WantDir), FMath::Max(W, Curl)));
				}
			}
		}
		break;
	case 35:
		if (const FMove* M = Moves.Find(TEXT("Dash")))
		{
			// (the end lag: he draws himself back up out of the lunge, not all at once at the end. DashFrom/DashTo: its hit frames as shares of the move)
			PlayUpper = PlayLower = 1.f - FMath::SmoothStep(0.5f, 1.f, In.MoveU);
			PlayAt(TEXT("Dash"), MoveClipTime(*M, In.MoveU, In.DashFrom, In.DashTo), 1000.f, B, &OutBlend);
		}
		break;
	case 36:
		if (const FMove* M = Moves.Find(TEXT("Rebound")))
			PlayAt(TEXT("Rebound"), FMath::Lerp(M->ClipStart, M->ClipEnd, FMath::Clamp(In.ReboundU, 0.f, 1.f)), Speed, B, &OutBlend);
		break;
	case 51:   // a hard landing from standing: the knees take it, his arms stay his own
		if (const FMove* M = Moves.Find(TEXT("LandHard")))
		{
			PlayUpper = 0.35f;
			PlayAt(TEXT("LandHard"), M->ClipStart + LandT * M->ClipHit, Speed, B, &OutBlend);
		}
		break;
	case 76:   // drinking a potion: the arm brings the bottle up, the off arm stays where it is, the legs keep walking
		if (const FMove* M = Moves.Find(TEXT("Drink")))
		{
			PlayKeepOffArm = 1.f;
			PlayAt(TEXT("Drink"), FMath::Lerp(M->ClipStart, M->ClipEnd, FMath::Clamp(In.DrinkU, 0.f, 1.f)), Speed, B, &OutBlend);
		}
		break;
	case 39:   // a wand's or staff's cast (2026-11-18: its own Mixamo clips, KnightAnimatorCast.cpp)
		// (2026-11-23 owner: "the wizard starts running in mid-air when he casts a spell while on the broom": a rider casts from the seat, so the seated pose goes down first and the cast then plays over the arms and chest only, as CastPose keeps the legs as they are)
		if (In.bMounted) if (const FMove* Sit = Moves.Find(TEXT("Sit")))
		{
			PlayAt(TEXT("Sit"), Sit->ClipHit, 1000.f, B, &OutBlend);
			B.Hip.Z += In.bBroom ? CVarBroomRaise.GetValueOnGameThread() + In.BroomBob : CVarRideRaise.GetValueOnGameThread();
		}
		if (Moves.Contains(TEXT("Cast_Wand"))) { CastPose(In, B, OutBlend); break; }
		[[fallthrough]];   // (no cast rows: the spear's lunge below)
	case 38:   // the spear's thrust: the sword's lunge with the arms only
		if (const FMove* M = Moves.Find(TEXT("Dash")))
		{
			PlayLower = 0.f;
			PlayUpper = 1.f - FMath::SmoothStep(0.6f, 1.f, In.MoveU);
			PlayAt(TEXT("Dash"), MoveClipTime(*M, In.MoveU, 0.35f, 0.6f), Speed, B, &OutBlend);
		}
		break;
	case 70:   // up a ladder: hand over hand with how far he has climbed
		if (const FMove* M = Moves.Find(TEXT("Climb")))
		{
			const float U = FMath::Fmod(FMath::Abs(In.ClimbPhase) / (2.f * PI), 1.f);
			PlayAt(TEXT("Climb"), FMath::Lerp(M->ClipStart, M->ClipEnd, U), 1000.f, B, &OutBlend);
			B.Hip.Z -= 68.f;   // (the clip climbs on the spot well above its own floor: his hips where they are standing)
			// (Mixamo's climber faces the other way from every other clip: he has to face the ladder)
			TurnInMesh(B, Hips, FQuat(FVector::UpVector, PI));
			B.Hip.X = -B.Hip.X; B.Hip.Y = -B.Hip.Y;
		}
		break;
	case 71:   // sitting: down into the seat over ClipStart..ClipHit, then held
		if (const FMove* M = Moves.Find(TEXT("Sit")))
			PlayAt(TEXT("Sit"), FMath::Min(M->ClipStart + ActionT, M->ClipHit), 1000.f, B, &OutBlend);
		if (In.bMounted) B.Hip.Z += In.bBroom ? CVarBroomRaise.GetValueOnGameThread() + In.BroomBob : CVarRideRaise.GetValueOnGameThread();   // (riding: up from the bench seat to the saddle; on the broom only up to it, plus the hover's bob)
		break;
	case 72:   // sliding: into the slide over ClipStart..ClipHit, then held
		if (const FMove* M = Moves.Find(TEXT("Slide")))
		{
			PlayAt(TEXT("Slide"), FMath::Min(M->ClipStart + ActionT, M->ClipHit), 1000.f, B, &OutBlend);
			// (the left arm from one still pose, on guard, not from a walk cycle that keeps running under him and swings the shield)
			if (const FClip* G = Get(TEXT("Idle_SS")))
			{
				Sample(*G, 0.f, Scratch, false);
				for (const int32 i : { LShoulder, LArm, LFore, LHand }) B.Rot[Bone[i]] = Scratch.Rot[Bone[i]];
			}
			// (the pose tips his shoulders down to his right, which from the camera behind him reads as falling over: mesh +Y is ahead, so this lifts him back towards his left)
			TurnInMesh(B, Spine, FQuat(FVector::YAxisVector, FMath::DegreesToRadians(24.f)));
			TurnInMesh(B, Spine2, FQuat(FVector::YAxisVector, FMath::DegreesToRadians(10.f)));
		}
		break;
	case 73: case 74:   // a tool at work (owner 2026-11-06: it was a quick draw back and a very fast blow). Each swing starts with the tool up (ClipStart): a blow that gathers speed down to ClipFollow,
	{                   // a moment stuck in the rock, then a long unhurried lift back up. ClipHit is not used here. (Both hands on the tool: the shield goes on his back meanwhile.)
		const TCHAR* Nm = Key == 73 ? TEXT("Chop") : TEXT("Mine");
		if (const FMove* M = Moves.Find(Nm))
		{
			constexpr float BlowEnds = 0.32f, LiftFrom = 0.42f;
			const float U = In.SwingU;
			const float A = U < BlowEnds ? FMath::Pow(U / BlowEnds, 2.f) : U < LiftFrom ? 1.f : 1.f - FMath::SmoothStep(LiftFrom, 1.f, U);
			PlayAt(Nm, FMath::Lerp(M->ClipStart, M->ClipFollow, A), Speed, B, &OutBlend);
		}
		break;
	}
	case 75:   // fishing: the cast, then waiting
		if (const FMove* M = Moves.Find(TEXT("FishCast")))
		{
			if (ActionT < M->ClipEnd - M->ClipStart) { PlayKeepOffArm = 1.f; PlayAt(TEXT("FishCast"), M->ClipStart + ActionT, 1000.f, B, &OutBlend); }
			else if (const FClip* C = Get(TEXT("FishIdle")))
			{
				const int32 OffArm[4] = { LShoulder, LArm, LFore, LHand };
				FQuat OffKeep[4];
				for (int32 i = 0; i < 4; ++i) OffKeep[i] = B.Rot[Bone[OffArm[i]]];
				Sample(*C, Time, Over, true);
				Overlay(B, Over, 1.f, 1.f);
				for (int32 i = 0; i < 4; ++i) B.Rot[Bone[OffArm[i]]] = OffKeep[i];
			}
		}
		break;
	default:   // 60-62: flinching
	{
		static const TCHAR* const Flinch[6] = { TEXT("HitLarge"), TEXT("HitBody"), TEXT("HitHead"), TEXT("HitBack"), TEXT("HitRight"), TEXT("HitLeft") };
		const TCHAR* Nm = Flinch[FMath::Clamp(HitPick, 0, 5)];
		if (const FMove* M = Moves.Find(Nm))
			PlayAt(Nm, FMath::Min(M->ClipStart + ActionT * FMath::Max(M->ClipHit, 0.1f), M->ClipEnd), 1000.f, B, &OutBlend);
		break;
	}
	}
	return Key;
}

// ---------------- Gear on the bones ----------------

// Where bone B sits in the game's frame (forward +X, right +Y, up +Z; origin between his feet), for pose P
FTransform FClipLib::BindInGame(const FPose& P, int32 B) const
{
	FQuat R;
	const FVector Pos = BonePos(P, B, &R);
	return FTransform(R, Pos) * FTransform(FRotator(0.f, MeshYawDeg, 0.f));
}

static FTransform BowRestInHand(const FClipLib& L);   // (below, with its live settings)
void FClipLib::SolveGear()
{
	FPose P;
	P.Rot = RefRot;
	P.Hip = RefPos[Bone[Hips]];
	// The sword hand. The old wrist's frame was the game's own at rest: the blade leaves the fist forward past the thumb (KnightDesign::BladeDir).
	// Turned as the forearm's rest direction differs, and moved so the grip sits in the new fist.
	{
		const FTransform Hand = BindInGame(P, RHand), Fore = BindInGame(P, RFore);
		const FVector NewF = (Hand.GetLocation() - Fore.GetLocation()).GetSafeNormal();
		const FVector OldF = (KnightDesign::WristPos(1) - KnightDesign::PivotPos(KnightDesign::P_ElbowR)).GetSafeNormal();
		const FQuat Q = FQuat::FindBetweenNormals(OldF, NewF);
		const FVector G = KnightDesign::GripPos(false) - KnightDesign::PivotPos(KnightDesign::P_WristR);
		FVector Along(7.f, 0.f, 0.f); FRotator Turn(0.f, 0.f, 0.f);
		FString S; TArray<FString> Pr;   // (test pictures: -SuitGrip=Along_Side_Fwd_Pitch_Yaw_Roll tries another grip without a rebuild)
		if (FParse::Value(FCommandLine::Get(), TEXT("SuitGrip="), S) && S.ParseIntoArray(Pr, TEXT("_")) == 6)
		{ Along = FVector(FCString::Atof(*Pr[0]), FCString::Atof(*Pr[1]), FCString::Atof(*Pr[2])); Turn = FRotator(FCString::Atof(*Pr[3]), FCString::Atof(*Pr[4]), FCString::Atof(*Pr[5])); }
		FQuat Rot = Turn.Quaternion() * Q;
		// (owner 2026-11-21: the crossguard lay nearly across the hand; the sword is twisted about its own blade line, so grip, fist and blade stay where they were; test pictures: -SwordRoll=<degrees>)
		float SwordRollDeg = 40.f;
		if (!UE_BUILD_SHIPPING) FParse::Value(FCommandLine::Get(), TEXT("SwordRoll="), SwordRollDeg);
		Rot = FQuat(Rot.RotateVector(KnightDesign::BladeDir(1)).GetSafeNormal(), FMath::DegreesToRadians(SwordRollDeg)) * Rot;
		// (2026-11-11) The grip sits in the hole of the closed fist: both hands are bent shut round this line in the mesh (Tools/knight_fist.py), in front of the palm at the base of the fingers
		FVector Fist = FistHole(Hand.GetLocation(), NewF, Rot.RotateVector(KnightDesign::BladeDir(1)), 1) + NewF * (Along.X - 7.f) + FVector(0.f, Along.Y, 0.f) + FVector(Along.Z, 0.f, 0.f);
		if (bTroll && !TrollClubFist.IsNearlyZero())   // (the troll's big hand: the middle of his curled fingers, KnightAnimatorTroll.cpp)
			Fist = Hand.TransformPosition(RestRot[Bone[RHand]].Inverse().RotateVector(TrollClubFist)) + NewF * (Along.X - 7.f) + FVector(0.f, Along.Y, 0.f) + FVector(Along.Z, 0.f, 0.f);
		RightGrip = FTransform(Rot, Fist - Rot.RotateVector(G)) * Hand.Inverse();
		// The real grip, measured on Mixamo's own Paladin W/Prop, who holds a sword on these clips (2026-11-05, Tools/knight_ref_grip.py).
		// In his T-pose the blade leaves the fist forward, 14 degrees out and a little down; carried through the same line-up the clips use (knight_clip_retarget.py), that is
		// SwordInBind on our knight's bind pose. So in every sword clip the hand turns just far enough to bring the fist's own hole onto that line, and the blade then follows the
		// Paladin's exactly. (His rest pose, walk and run were made on his own skeleton: those keep the fist as it is.)
		BladeInHand = RightGrip.TransformVectorNoScale(KnightDesign::BladeDir(1)).GetSafeNormal();
		{
			const FVector E = KM::DownTo(KnightDesign::BladeDir(1));   // (a tool is built with its haft along -Z and its edge along +X, turned onto the blade's line as FistPlace does)
			ToolEdgeTurn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(E.Z)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(E.Y)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(E.X));
			ToolEdgeInHand = RightGrip.TransformVectorNoScale(ToolEdgeTurn.RotateVector(FVector::ForwardVector)).GetSafeNormal();
		}
		static const FVector SwordInBind = FVector(-0.2543f, 0.9586f, 0.1285f).GetSafeNormal();
		FQuat HandBind;
		BonePos(P, RHand, &HandBind);
		const FVector TrueInHand = HandBind.Inverse().RotateVector(SwordInBind);
		const FQuat Fit = FQuat::FindBetweenNormals(BladeInHand, TrueInHand);
		UE_LOG(LogTemp, Log, TEXT("JEEBANIM grip: the fist's hole against the real sword %.1f deg"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(BladeInHand, TrueInHand)), -1.f, 1.f))));
		const int32 NB = Parents.Num(), HandB = Bone[RHand];
		for (TPair<FString, FClip*>& It : Clips)
		{
			if (It.Key == TEXT("Rest") || It.Key == TEXT("Walking")) continue;
			FClip& C = *It.Value;
			for (int32 f = 0; f < C.NumFrames; ++f) C.Rot[f * NB + HandB] = (C.Rot[f * NB + HandB] * Fit).GetNormalized();
		}
		// The open hand round a bottle (owner 2026-11-06). There are no finger bones, so it is a hand of its own (BuildOpenHand), and this is where it goes on the hand bone. Its frame: Z along the
		// bottle with the cork at -Z, X from the bottle's axis out through the palm, Y the way the fingers run; the wrist is at DrinkWrist. Read off the real hand's axes in the T-pose,
		// carried through Fit as every clip's are: fingers along the arm, palm down, thumb forward.
		{
			const FVector F = NewF;
			const FVector T = (FVector::ForwardVector - F * FVector::DotProduct(FVector::ForwardVector, F)).GetSafeNormal();
			const FVector Pa = FVector::CrossProduct(F, T);   // (palm down, and T = Pa x F)
			const FQuat ToHand = Fit.Inverse() * Hand.GetRotation().Inverse();
			FVector Wrist(9.5f, -8.5f, 0.f); FRotator HandTurn(0.f, 0.f, -20.f);   // (the wrist bent so the cork comes to his visor's mouth: the clip was made for a small cup)
			FString HS; TArray<FString> HP;   // (test pictures: -HandFit=X_Y_Z_Pitch_Yaw_Roll)
			if (!UE_BUILD_SHIPPING && FParse::Value(FCommandLine::Get(), TEXT("HandFit="), HS) && HS.ParseIntoArray(HP, TEXT("_")) == 6)
			{ Wrist = FVector(FCString::Atof(*HP[0]), FCString::Atof(*HP[1]), FCString::Atof(*HP[2])); HandTurn = FRotator(FCString::Atof(*HP[3]), FCString::Atof(*HP[4]), FCString::Atof(*HP[5])); }
			const FQuat HQ = FQuat(FMatrix(ToHand.RotateVector(-Pa), ToHand.RotateVector(F), ToHand.RotateVector(-T), FVector::ZeroVector)) * HandTurn.Quaternion();
			DrinkInHand = FTransform(HQ, -HQ.RotateVector(Wrist));
		}
	}
	// His mouth, in the head bone's frame: a little up and out to the front of the visor
	{
		const FTransform HeadAt = BindInGame(P, JeebAnim::Head);
		MouthInHead = HeadAt.InverseTransformPosition(HeadAt.GetLocation() + FVector(13.f, 0.f, 8.f));
	}
	// The left hand's joint, the same way, for a second blade (the katana's): the blade leaves the fist forward as the forearm lies at rest
	{
		const FTransform Hand = BindInGame(P, LHand), Fore = BindInGame(P, LFore);
		const FVector NewF = (Hand.GetLocation() - Fore.GetLocation()).GetSafeNormal();
		const FVector OldF = (KnightDesign::WristPos(-1) - KnightDesign::PivotPos(KnightDesign::P_ElbowL)).GetSafeNormal();
		const FQuat Q = FQuat::FindBetweenNormals(OldF, NewF);
		const FVector G = KnightDesign::GripPos(true) - KnightDesign::PivotPos(KnightDesign::P_ElbowL);
		LeftGrip = FTransform(Q, FistHole(Hand.GetLocation(), NewF, Q.RotateVector(KnightDesign::BladeDir(-1)), -1) - Q.RotateVector(G)) * Hand.Inverse();
		UE_LOG(LogTemp, Log, TEXT("JEEBANIM fist holes in the bind pose (cm, forward right up): right %s, left %s"), *BindInGame(P, RHand).TransformPosition(GripInRightHand(RightGrip)).ToString(), *Hand.TransformPosition(GripInLeftHand(LeftGrip)).ToString());
	}
	// The shield: at rest on the outside of the forearm as the old rest pose had it; raised, facing straight ahead in front of the forearm at the guard pose
	{
		const FVector Strap(14.f, -41.f, -8.f);
		const FClip* RestC = Find(TEXT("Rest"));
		if (RestC) Sample(*RestC, 0.f, P, false);
		{
			const FTransform Fore = BindInGame(P, LFore), Hand = BindInGame(P, LHand);
			// (owner 2026-11-06: strapped to the outside of the forearm as a real shield is, its long axis along the bone and its back against the arm; it had come from the old knight's rest pose and hung off the back of the hand)
			float Share = 0.5f, Out = 8.f, TurnFwd = 20.f, Tilt = 0.f;
			FString S; TArray<FString> Pr;   // (test pictures: -ShieldRestTune=Share_Out_Turn_Tilt)
			if (!UE_BUILD_SHIPPING && FParse::Value(FCommandLine::Get(), TEXT("ShieldRestTune="), S) && S.ParseIntoArray(Pr, TEXT("_")) == 4)
			{ Share = FCString::Atof(*Pr[0]); Out = FCString::Atof(*Pr[1]); TurnFwd = FCString::Atof(*Pr[2]); Tilt = FCString::Atof(*Pr[3]); }
			const FVector Mid = FMath::Lerp(Fore.GetLocation(), Hand.GetLocation(), Share);
			const FVector Along = (Hand.GetLocation() - Fore.GetLocation()).GetSafeNormal();
			FVector Face = (FVector(0.f, -1.f, 0.f) - Along * FVector::DotProduct(FVector(0.f, -1.f, 0.f), Along)).GetSafeNormal();   // (straight out to his left)
			Face = FQuat(Along, -FMath::DegreesToRadians(TurnFwd)).RotateVector(Face);   // (and a little toward the front, as the arm hangs)
			// (owner 2026-11-23: the resting shield leaned out at the top; "adjust the shield angle to be the red line" = upright. ShieldRestUpright: 0 = long axis along the forearm as before, 1 = standing upright; read at start)
			const FVector Vert = (FVector::UpVector - Face * FVector::DotProduct(FVector::UpVector, Face)).GetSafeNormal();
			const FVector Lean = FMath::Lerp(-Along, Vert, FMath::Clamp(JeebTune::V().ShieldRestUpright, 0.f, 1.f)).GetSafeNormal();
			// (owner 2026-11-23: "swing the bottom in toward his body": the top turns out along Face, so the bottom edge tucks toward him and the shield hangs close beside the fist)
			const FVector Tucked = (Lean + Face * FMath::Tan(FMath::DegreesToRadians(JeebTune::V().ShieldRestBottomIn))).GetSafeNormal();
			const FVector Up = FQuat(Face, FMath::DegreesToRadians(Tilt)).RotateVector(Tucked);
			const FQuat Q = FRotationMatrix::MakeFromXZ(Face, Up).ToQuat();
			ShieldAtRest = FTransform(Q, Mid + Face * Out - Q.RotateVector(Strap)) * Fore.Inverse();
		}
		// Held out (owner 2026-11-06, with a drawing over a picture): the elbow well out to his left, the forearm level and running forward and in across him, thumb up, and the shield flush along the
		// outside of the forearm, parallel to it and centred on it. These bones' turns are the pose every frame takes (ShieldArm); the same strap serves any clip with the forearm up.
		{
			if (RestC) Sample(*RestC, 0.f, P, false);
			auto ToMesh = [](const FVector& G) { return FVector(-G.Y, G.X, G.Z); };   // (game frame to mesh frame)
			FVector ArmGame(0.30f, -0.65f, -0.68f), ForeGame(0.75f, 0.66f, 0.06f);
			float OutFromFore = 8.f;
			FString S; TArray<FString> Pr;   // (test pictures: -ShieldArmTune=ArmX_ArmY_ForeX_ForeY_ForeZ_Out)
			if (!UE_BUILD_SHIPPING && FParse::Value(FCommandLine::Get(), TEXT("ShieldArmTune="), S) && S.ParseIntoArray(Pr, TEXT("_")) == 6)
			{ ArmGame = FVector(FCString::Atof(*Pr[0]), FCString::Atof(*Pr[1]), -0.68f); ForeGame = FVector(FCString::Atof(*Pr[2]), FCString::Atof(*Pr[3]), FCString::Atof(*Pr[4])); OutFromFore = FCString::Atof(*Pr[5]); }
			const FVector ArmDir = ToMesh(ArmGame.GetSafeNormal()), ForeDir = ToMesh(ForeGame.GetSafeNormal());
			TurnInMesh(P, LArm, FQuat::FindBetweenNormals((BonePos(P, LFore) - BonePos(P, LArm)).GetSafeNormal(), ArmDir));
			TurnInMesh(P, LFore, FQuat::FindBetweenNormals((BonePos(P, LHand) - BonePos(P, LFore)).GetSafeNormal(), ForeDir));
			// (thumb up: the way a blade would leave this fist stands as upright as a forearm this level allows)
			FQuat LR;
			BonePos(P, LHand, &LR);
			FVector Thumb = LR.RotateVector(LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)));
			Thumb = (Thumb - ForeDir * FVector::DotProduct(Thumb, ForeDir)).GetSafeNormal();
			const FVector Upright = (FVector::UpVector - ForeDir * FVector::DotProduct(FVector::UpVector, ForeDir)).GetSafeNormal();
			TurnInMesh(P, LFore, FQuat(ForeDir, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Thumb, Upright), ForeDir)), float(FVector::DotProduct(Thumb, Upright)))));
			const int32 Arm[4] = { LShoulder, LArm, LFore, LHand };
			for (int32 i = 0; i < 4; ++i) ShieldArm[i] = P.Rot[Bone[Arm[i]]];
			const FTransform Fore = BindInGame(P, LFore), Hand = BindInGame(P, LHand);
			const FVector Along = (Hand.GetLocation() - Fore.GetLocation()).GetSafeNormal();
			FVector Face = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal();   // (level, square to the forearm, on its outer side: forward and to his left)
			// (owner 2026-11-21: "more flush with the wrist": rolled about the forearm (-14 deg: positive leans the top away) so the top leans in toward the arm and the face lies along the wrist)
			float TiltIn = -14.f;
			if (!UE_BUILD_SHIPPING) FParse::Value(FCommandLine::Get(), TEXT("ShieldFlushTilt="), TiltIn);
			const FQuat Roll(Along, FMath::DegreesToRadians(TiltIn));
			Face = Roll.RotateVector(Face);
			const FQuat Q = FRotationMatrix::MakeFromXZ(Face, Roll.RotateVector(FVector::UpVector)).ToQuat();
			ShieldAtGuard = FTransform(Q, FMath::Lerp(Fore.GetLocation(), Hand.GetLocation(), 0.72f) + Face * OutFromFore - Q.RotateVector(Strap)) * Fore.Inverse();
		}
		// The wizard's off hand held out (2026-11-22, owner: the book "open and held upright in his left hand", the crystal ball "floats above his open left hand",
		// with pictures of wizards holding a book or an orb out on an open palm): the upper arm down by his side and a little forward, the forearm forward and
		// rising a touch, in a little toward his middle, and the hand turned palm up (its thumb out to his left). A fixed pose (WizHoldArm), so walking and
		// running never swing it; what sits on the palm is placed by AKnightCharacter::PlaceWizardOffHand.
		{
			if (RestC) Sample(*RestC, 0.f, P, false);
			auto ToMesh = [](const FVector& G) { return FVector(-G.Y, G.X, G.Z); };   // (game frame to mesh frame)
			FVector ArmGame(0.22f, -0.30f, -0.93f), ForeGame(0.86f, 0.22f, 0.30f);
			FString S; TArray<FString> Pr;   // (test pictures: -WizHoldTune=ArmX_ArmY_ArmZ_ForeX_ForeY_ForeZ)
			if (!UE_BUILD_SHIPPING && FParse::Value(FCommandLine::Get(), TEXT("WizHoldTune="), S) && S.ParseIntoArray(Pr, TEXT("_")) == 6)
			{ ArmGame = FVector(FCString::Atof(*Pr[0]), FCString::Atof(*Pr[1]), FCString::Atof(*Pr[2])); ForeGame = FVector(FCString::Atof(*Pr[3]), FCString::Atof(*Pr[4]), FCString::Atof(*Pr[5])); }
			const FVector ArmDir = ToMesh(ArmGame.GetSafeNormal()), ForeDir = ToMesh(ForeGame.GetSafeNormal());
			TurnInMesh(P, LArm, FQuat::FindBetweenNormals((BonePos(P, LFore) - BonePos(P, LArm)).GetSafeNormal(), ArmDir));
			TurnInMesh(P, LFore, FQuat::FindBetweenNormals((BonePos(P, LHand) - BonePos(P, LFore)).GetSafeNormal(), ForeDir));
			if (RefRot.IsValidIndex(Bone[LHand])) P.Rot[Bone[LHand]] = RefRot[Bone[LHand]];   // (a straight wrist, as at bind: the rest clip's hand bends up)
			FQuat LR;
			BonePos(P, LHand, &LR);
			FVector Thumb = LR.RotateVector(LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)));
			Thumb = (Thumb - ForeDir * FVector::DotProduct(Thumb, ForeDir)).GetSafeNormal();
			const FVector OutL = ToMesh(FVector(0.f, -1.f, 0.f));
			const FVector Want = (OutL - ForeDir * FVector::DotProduct(OutL, ForeDir)).GetSafeNormal();   // (thumb out to his left: the palm faces up)
			TurnInMesh(P, LFore, FQuat(ForeDir, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(Thumb, Want), ForeDir)), float(FVector::DotProduct(Thumb, Want)))));
			const int32 Arm[4] = { LShoulder, LArm, LFore, LHand };
			for (int32 i = 0; i < 4; ++i) WizHoldArm[i] = P.Rot[Bone[Arm[i]]];
			// (2026-11-28, owner: "his hand goes around the torch, not the torch going through his hand") the torch: the same arm, the forearm rolled so the
			// thumb's end of the fist's hole points straight up, a handshake grip; the torch stands in that hole (PlaceLights) and the fist closes round it (SetFists)
			{
				FQuat LR2;
				BonePos(P, LHand, &LR2);
				FVector T2 = LR2.RotateVector(LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)));
				T2 = (T2 - ForeDir * FVector::DotProduct(T2, ForeDir)).GetSafeNormal();
				const FVector UpM(0.f, 0.f, 1.f);
				const FVector W2 = (UpM - ForeDir * FVector::DotProduct(UpM, ForeDir)).GetSafeNormal();
				FPose P2 = P;
				TurnInMesh(P2, LFore, FQuat(ForeDir, FMath::Atan2(float(FVector::DotProduct(FVector::CrossProduct(T2, W2), ForeDir)), float(FVector::DotProduct(T2, W2)))));
				for (int32 i = 0; i < 4; ++i) TorchHoldArm[i] = P2.Rot[Bone[Arm[i]]];
			}
		}
			// Held up to guard (the Block row of KnightMoves.csv): facing straight ahead, tilted back a touch, in the middle of his chest
			if (const FMove* M = Moves.Find(TEXT("Block")))
				if (const FClip* C = Find(*M->Clip))
				{
					Sample(*C, M->ClipStart, P, false);
					TurnInMesh(P, LFore, GuardForeTurn());
					const FTransform Fore = BindInGame(P, LFore), Hand = BindInGame(P, LHand);
					const FVector Mid = FMath::Lerp(Fore.GetLocation(), Hand.GetLocation(), 0.5f);
					const FVector Face = FRotator(6.f, 0.f, 0.f).Vector();
					const FQuat Q = FRotationMatrix::MakeFromXZ(Face, FVector::UpVector).ToQuat();
					FVector At = Mid + Face * 13.f;   // (the forearm lies across behind it, strapped on: GuardForeTurn)
					At.Y = 0.f;   // (owner 2026-11-05: square in front of him, not off to the left)
					ShieldAtBlock = FTransform(Q, At - Q.RotateVector(Strap)) * Fore.Inverse();
					ShieldInGuard = At;
				}
	}
	// The bow: at rest as the old rest pose had it, in the left fist; aiming upright with the string toward the drawing hand. X is along the limbs, Z toward the string.
	{
		const FClip* RestC = Find(TEXT("Rest"));
		if (RestC) Sample(*RestC, 0.f, P, false);
		{
			const FTransform Hand = BindInGame(P, LHand);
			BowRestBase = FTransform(KnightBowRestQuat(), Hand.TransformPosition(GripInLeftHand(LeftGrip)));   // (in the closed fist's hole, 2026-11-11; its turn is rebuilt live from the forearm's line: BowRestInHand)
			BowRestHandInv = Hand.Inverse();
			BowRestFore = (Hand.GetLocation() - BindInGame(P, LFore).GetLocation()).GetSafeNormal();   // (elbow to wrist as he stands at rest, game frame)
			BowAtRest = BowRestBase * BowRestHandInv;
		}
		const FClip* AimC = Find(TEXT("AimIdle"));
		if (AimC) Sample(*AimC, AimC->Len * 0.5f, P, true);
		{
			const FTransform Hand = BindInGame(P, LHand), Other = BindInGame(P, RHand);
			const FVector At = Hand.TransformPosition(GripInLeftHand(LeftGrip));   // (in the closed fist's hole, 2026-11-11)
			const FVector ToString = (Other.GetLocation() - At).GetSafeNormal();
			const FVector Up = (FVector::UpVector - ToString * FVector::DotProduct(FVector::UpVector, ToString)).GetSafeNormal();
			const FQuat Q = FRotationMatrix::MakeFromXZ(Up, ToString).ToQuat();
			BowAtAim = FTransform(Q, At - Up * BowRestDrop) * Hand.Inverse();   // (the bow sits lower in the fist so the arrow rests on it: the reviewer measured the grip wrap 5-6 cm above the fist at full draw)
			const FVector Hole = LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1)).GetSafeNormal();
			auto Off = [&Hole](const FTransform& Bow) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Abs(FVector::DotProduct(Bow.GetRotation().RotateVector(FVector::ForwardVector), Hole)))); };
			UE_LOG(LogTemp, Log, TEXT("JEEBANIM grip: the bow's limbs against the left fist's hole: %.0f deg at rest, %.0f deg aiming"), Off(BowRestInHand(*this)), Off(BowAtAim));
		}
	}
	P.Rot = RefRot;
	P.Hip = RefPos[Bone[Hips]];
	// The quiver and the belt flask hang from the hips; where exactly is live (jeeb.Knight.Quiver, jeeb.Knight.Flask: QuiverWorld, BeltFlaskWorld),
	// measured from where the old hips carried them (their rest heights differ little)
	{
		const FTransform Hip = BindInGame(P, Hips);
		OnHipsFrom = KnightDesign::PivotPos(KnightDesign::P_Body) + FVector(0.f, 0.f, 96.f);
		HipsRestInv = Hip.Inverse();
	}
	// The crossbow in the right hand: as the rifle lies in the aiming clip, along the line from the right fist to the left
	if (const FClip* C = Find(TEXT("CrossAim")))
	{
		Sample(*C, 0.f, P, false);
		const FTransform RH = BindInGame(P, RHand), LH = BindInGame(P, LHand);
		const FVector At = RH.TransformPosition(GripInRightHand(RightGrip));   // (both in the closed fists' holes, 2026-11-11)
		const FVector Front = LH.TransformPosition(GripInLeftHand(LeftGrip));
		const FVector Line = (Front - At).GetSafeNormal();
		CrossInHand = FTransform(FRotationMatrix::MakeFromXZ(Line, FVector::UpVector).ToQuat(), At + Line * 12.f) * RH.Inverse();   // (12 cm ahead: the left fist stays behind the prod, the right on the stock's wrist)
		// (the left fist where the aiming clip has it, turned about its hole so the stock runs through the closed fist, not across an open palm: CrossLeftHand keeps it there in every other clip)
		FTransform LHOn = LH;
		{
			const FVector Hole = LH.TransformVectorNoScale(LeftGrip.TransformVectorNoScale(KnightDesign::BladeDir(-1))).GetSafeNormal();
			const FQuat Turn = FQuat::FindBetweenNormals(Hole, FVector::DotProduct(Hole, Line) >= 0.f ? Line : -Line);
			LHOn.SetRotation(Turn * LH.GetRotation());
			LHOn.SetLocation(Front + Turn.RotateVector(LH.GetLocation() - Front));
		}
		LeftOnCross = LHOn * (CrossInHand * RH).Inverse();
		P.Rot = RefRot;
		P.Hip = RefPos[Bone[Hips]];
	}
	// The chest at rest: the frame the cape is pinned in, and gear goes on his back in
	if (const FClip* RestC = Find(TEXT("Rest"))) Sample(*RestC, 0.f, P, false);
	ChestRest = BindInGame(P, Spine2).GetRotation();
}

FKnightAnimator::FKnightAnimator(bool bTroll)
	: L(bTroll ? FClipLib::GetTroll() : FClipLib::Get()), Bone(L.Bone), Parents(L.Parents), RefPos(L.RefPos), RefRot(L.RefRot), Moves(L.Moves)
{
	for (int32 i = 0; i < Piece_Count; ++i) { PieceMat[i] = INDEX_NONE; PieceMid[i] = nullptr; }
	if (!L.bReady) return;
	const int32 N = Parents.Num();
	for (FPose* P : { &Scratch, &ScratchSum, &Base, &Over, &Final, &PrevFinal }) { P->Rot = RefRot; P->Hip = RefPos[Bone[Hips]]; }
	if (const FClip* C = Get(TEXT("Rest"))) { Sample(*C, 0.f, Final, false); PrevFinal = Final; }
	OffRot.Init(FVector::ZeroVector, N);
	OffRotV.Init(FVector::ZeroVector, N);
}

UPoseableMeshComponent* FKnightAnimator::MakeMesh(AActor* Owner, USceneComponent* Parent)
{
	if (!L.bReady || !Owner) return nullptr;
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, SuitMeshPath);
	if (!Asset) { UE_LOG(LogTemp, Error, TEXT("JEEBANIM no suit mesh")); return nullptr; }
	Comp = NewObject<UPoseableMeshComponent>(Owner);
	Comp->SetupAttachment(Parent);
	Comp->SetUsingAbsoluteLocation(true);
	Comp->SetUsingAbsoluteRotation(true);
	Comp->SetSkinnedAssetAndUpdate(Asset);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetBoundsScale(2.5f);   // (a roll or a kick reaches well past the standing bounds)
	Comp->SetLightingChannels(true, true, false);   // (channel 1: the sun's glint on polished plate, ADayNight's Glint light; the world's sun gives no shine, 2026-11-15)
	Comp->RegisterComponent();
	// (2026-11-21, ReviewLessons "troll smear") our pose must be the last word each frame: a poseable mesh that ticks after us rebuilds the
	// same pose twice, loses last frame's bones and writes no motion vectors (TSR ghosts him). The knight only ticked first by luck.
	if (!L.bTroll) Owner->AddTickPrerequisiteComponent(Comp);
	// (2026-11-21, owner: the knight's shadow on the path "a checkerboard") his own per-object (inset) shadow map, as the troll's: far finer
	// texels than the sun's 1024 cascade, so the soft-shadow scatter no longer shows as a coarse checker. jeeb.Knight.InsetShadow 0: the old way.
	{
		static IConsoleVariable* Inset = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Knight.InsetShadow"));
		if (!Inset) Inset = IConsoleManager::Get().RegisterConsoleVariable(TEXT("jeeb.Knight.InsetShadow"), 1, TEXT("1: the knight casts his own fine per-object shadow (read when his mesh is made)"), ECVF_Default);
	}
	if (L.bTroll) { MakeTrollMesh(Owner); return Comp; }
	if (bWizard) { MakeWizardMesh(Owner); return Comp; }   // (the wizard: his own body on these bones; no plate, no mail)
	//   // (the troll: his own mesh shows, the knight's carries the pose unseen; no armour yet)
	// Each piece is a material slot of the suit (Tools/knight_suit_import.py); the dark cloth under the skirt is always there
	static const TCHAR* const SlotNames[Piece_Count] = { TEXT("Chest"), TEXT("Legs"), TEXT("Helmet"), TEXT("Gauntlets"), TEXT("Shoulders") };
	const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
	for (int32 m = 0; m < Slots.Num(); ++m)
		for (int32 i = 0; i < Piece_Count; ++i)
			if (Slots[m].MaterialSlotName.ToString().Contains(SlotNames[i])) PieceMat[i] = m;
	// His mail, always there under the plate (owner 2026-11-06: an arm seen from below or a helmet seen through its visor looked hollow). Tools/knight_under_export.py keeps it from ever showing through:
	// its bone weights are the nearest plate's, and its material moves it a few centimetres away from the camera as it draws.
	if (USkeletalMesh* Under = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/NewSuit/SK_NewSuitUnder.SK_NewSuitUnder")))
	{
		UnderComp = NewObject<USkeletalMeshComponent>(Owner);
		UnderComp->SetupAttachment(Comp);
		UnderComp->SetSkinnedAssetAndUpdate(Under);
		UnderComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		UnderComp->SetCastShadow(false);
		UnderComp->SetBoundsScale(2.5f);
		UnderComp->RegisterComponent();
		UnderComp->SetLeaderPoseComponent(Comp);
		if (!UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(), TEXT("ShotUnderRed")))   // (test pictures: anything red coming through a plate is wrong)
			if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(UnderComp->GetMaterial(0), UnderComp))
			{
				M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(3.f, 0.f, 0.f));
				UnderComp->SetMaterial(0, M);
			}
	}
	else UE_LOG(LogTemp, Warning, TEXT("JEEBANIM no under mesh"));
	return Comp;
}

void FKnightAnimator::Wear(int32 Piece, int32 Tier, int32 Style)
{
	if (bWizard) { if (Piece >= 0 && Piece < Piece_Count) { bWizWorn[Piece] = Tier >= 0; WornTiers[Piece] = Tier; WornStyles[Piece] = Style; RefreshWizard(); } return; }
	if (L.bTroll) { if (Piece >= 0 && Piece < Piece_Count) { WornTiers[Piece] = Tier; WornStyles[Piece] = Style; WearTroll(Piece, Style == JeebItems::AS_Troll ? Tier : -1); } return; }   // (his own armour: KnightAnimatorTrollThrow.cpp)
	if (!Comp|| Piece < 0 || Piece >= Piece_Count || PieceMat[Piece] == INDEX_NONE) return;
	const int32 Mat = PieceMat[Piece];
	WornTiers[Piece] = Tier;
	WornStyles[Piece] = Style;
	ShowDark(Piece, Tier >= 0 && Style == JeebItems::AS_Dark);
	const bool bDark = Tier >= 0 && Style == JeebItems::AS_Dark && DarkComp && DarkMat[Piece] != INDEX_NONE;   // (no Dark Plate model: the suit's own plate instead)
	if (const FSkeletalMeshRenderData* R = Comp->GetSkinnedAsset() ? Comp->GetSkinnedAsset()->GetResourceForRendering() : nullptr)
		if (R->LODRenderData.Num() > 0)
		{
			const TArray<FSkelMeshRenderSection>& Secs = R->LODRenderData[0].RenderSections;
			for (int32 i = 0; i < Secs.Num(); ++i)
				if (Secs[i].MaterialIndex == Mat) ShowSection(Comp, Mat, i, Tier >= 0 && !bDark, 0);
		}
	ShowBare(Piece, Tier < 0);
	if (Tier < 0 || bDark) return;
	if (!PieceMid[Piece]) PieceMid[Piece] = Comp->CreateDynamicMaterialInstance(Mat, Comp->GetMaterial(Mat));
	if (UMaterialInstanceDynamic* M = PieceMid[Piece])
	{
		// The tier's colour and shine (Tiers.csv). Meshy painted this steel dark, so it is greyed and lifted before the tint. MetalShare: at Tiers.csv's full metal it mirrors the dark surroundings and looks nearly black.
		const FLinearColor Steel(0.90f, 0.97f, 1.0f), C = JeebItems::Palette(Tier, 0);
		const FLinearColor& Sh = PieceShade[Piece];   // (white, but for foes dressed apart: a bandit's dark hood, SetShade)
		M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FMath::Min(C.R / Steel.R, 2.f) * Sh.R, FMath::Min(C.G / Steel.G, 2.f) * Sh.G, FMath::Min(C.B / Steel.B, 2.f) * Sh.B, 1.f));
		ApplyPlateLook(M, Tier);
	}
}

// The Dark Plate set (2026-11-21, Tools/BuildDarkPlate.ps1 and ImportDarkPlate.ps1): its own skinned mesh on the suit's skeleton, one material slot per piece named as the suit's.
// It follows Comp's bones like the mail; each worn piece shows its section in one colour, whatever the tier (the tier still sets its numbers).
static TAutoConsoleVariable<float> CVarDarkLift(TEXT("jeeb.Armour.DarkLift"), 0.55f, TEXT("Dark Plate armour: how much its own dark paint is lifted, x the plate armour's (1 = as bright as the other armour, lower is blacker)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarDarkTint(TEXT("jeeb.Armour.DarkTint"), TEXT("0.82_0.86_0.98"), TEXT("Dark Plate armour's tint, R_G_B (a touch of cold blue steel)."), ECVF_Default);

static void ApplyDarkLook(UMaterialInstanceDynamic* M, const FLinearColor& Shade)
{
	TArray<FString> P; CVarDarkTint.GetValueOnGameThread().ParseIntoArray(P, TEXT("_"));
	const FLinearColor T(P.Num() > 0 ? FCString::Atof(*P[0]) : 1.f, P.Num() > 1 ? FCString::Atof(*P[1]) : 1.f, P.Num() > 2 ? FCString::Atof(*P[2]) : 1.f, 1.f);
	M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(T.R * Shade.R, T.G * Shade.G, T.B * Shade.B, 1.f));
	ApplyPlateLook(M, JeebItems::T_Iron);   // (steel's shine, from the plate armour's own sliders)
	M->SetScalarParameterValue(TEXT("DesatGain"), 2.3f * CVarArmourShine.GetValueOnGameThread() * CVarDarkLift.GetValueOnGameThread());
}

static TAutoConsoleVariable<int32> CVarSectionSkip(TEXT("jeeb.Anim.SectionSkip"), 1,
	TEXT("1: a mesh section is shown or hidden only when that really changes (each call rebuilds the mesh's render state; the 2026-12-05 respawn crash). 0: the old way, every call (tests)."), ECVF_Default);

void FKnightAnimator::ShowSection(USkinnedMeshComponent* C, int32 Mat, int32 Section, bool bShow, int32 Lod)
{
	if (!C || !C->GetSkinnedAsset()) return;
	if (CVarSectionSkip.GetValueOnGameThread() != 0)
	{
		int32 Use = Mat;   // (the same material routing as USkinnedMeshComponent::ShowMaterialSection)
		if (const FSkeletalMeshLODInfo* SI = C->GetSkinnedAsset()->GetLODInfo(Lod))
			if (SI->LODMaterialMap.IsValidIndex(Section) && SI->LODMaterialMap[Section] != INDEX_NONE) Use = SI->LODMaterialMap[Section];
		const bool bHiddenNow = C->LODInfo.IsValidIndex(Lod) && C->LODInfo[Lod].HiddenMaterials.IsValidIndex(Use) && C->LODInfo[Lod].HiddenMaterials[Use];
		if (bHiddenNow == !bShow) return;   // (nothing changes: no render state rebuild)
	}
	C->ShowMaterialSection(Mat, Section, bShow, Lod);
}

void FKnightAnimator::ShowDarkSection(USkeletalMeshComponent* C, int32 Mat, bool bShow)
{
	if (const FSkeletalMeshRenderData* R = C->GetSkinnedAsset() ? C->GetSkinnedAsset()->GetResourceForRendering() : nullptr)
		if (R->LODRenderData.Num() > 0)
		{
			const TArray<FSkelMeshRenderSection>& Secs = R->LODRenderData[0].RenderSections;
			for (int32 i = 0; i < Secs.Num(); ++i)
				if (Secs[i].MaterialIndex == Mat) ShowSection(C, Mat, i, bShow, 0);
		}
}

void FKnightAnimator::ShowDark(int32 Piece, bool bShow)
{
	if (L.bTroll || !Comp) return;
	if (!DarkComp)
	{
		if (!bShow) return;
		USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/DarkPlate/SK_DarkPlate.SK_DarkPlate"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Asset) { UE_LOG(LogTemp, Warning, TEXT("JEEBANIM no Dark Plate mesh: the suit's own plate is worn instead")); return; }
		DarkComp = NewObject<USkeletalMeshComponent>(Comp->GetOwner());
		DarkComp->SetupAttachment(Comp);
		DarkComp->SetSkinnedAssetAndUpdate(Asset);
		DarkComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DarkComp->SetBoundsScale(2.5f);
		DarkComp->SetLightingChannels(true, true, false);   // (as the suit: the sun's glint, channel 1)
		DarkComp->RegisterComponent();
		DarkComp->SetLeaderPoseComponent(Comp);
		static const TCHAR* const SlotNames[Piece_Count] = { TEXT("Chest"), TEXT("Legs"), TEXT("Helmet"), TEXT("Gauntlets"), TEXT("Shoulders") };
		const TArray<FSkeletalMaterial>& Slots = Asset->GetMaterials();
		for (int32 m = 0; m < Slots.Num(); ++m)
			for (int32 i = 0; i < Piece_Count; ++i)
				if (Slots[m].MaterialSlotName.ToString().Contains(SlotNames[i])) DarkMat[i] = m;
		for (int32 i = 0; i < Piece_Count; ++i) if (DarkMat[i] != INDEX_NONE) ShowDarkSection(DarkComp, DarkMat[i], false);
		UE_LOG(LogTemp, Log, TEXT("JEEBANIM Dark Plate mesh: %d slots"), Slots.Num());
	}
	const int32 Mat = DarkMat[Piece];
	if (Mat != INDEX_NONE)
	{
		ShowDarkSection(DarkComp, Mat, bShow);
		if (bShow)
		{
			if (!DarkMid[Piece]) DarkMid[Piece] = DarkComp->CreateDynamicMaterialInstance(Mat, DarkComp->GetMaterial(Mat));
			if (DarkMid[Piece]) ApplyDarkLook(DarkMid[Piece], PieceShade[Piece]);
		}
	}
	bool bAny = false;
	for (int32 i = 0; i < Piece_Count; ++i) bAny |= WornTiers[i] >= 0 && WornStyles[i] == JeebItems::AS_Dark;
	DarkComp->SetVisibility(bAny);
}

// An empty slot shows the mail body underneath. It is a whole mesh of its own, since the suit has no mail under its plate (it never shows through); it is drawn only while some slot is empty.
// A join between two pieces (owner 2026-11-06: the shoulder with chest and gauntlets on, the neck with the helmet on and the chest off) belongs to both, so its mail shows when either of them is off:
// the plates that are still on cover their own part of it, and what is between them is filled.
void FKnightAnimator::ShowBare(int32 Piece, bool bShow)
{
	if (L.bTroll) return;   // (the troll has no mail body: nothing to wear yet)
	if (bBare[Piece] == bShow) return;
	bBare[Piece] = bShow;
	if (!BareComp)
	{
		if (!bShow) return;
		USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/NewSuit/SK_NewSuitBare.SK_NewSuitBare"));
		if (!Asset) { UE_LOG(LogTemp, Warning, TEXT("JEEBANIM no bare mesh")); return; }
		BareComp = NewObject<USkeletalMeshComponent>(Comp->GetOwner());
		BareComp->SetupAttachment(Comp);
		BareComp->SetSkinnedAssetAndUpdate(Asset);
		BareComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BareComp->SetBoundsScale(2.5f);
		BareComp->RegisterComponent();
		BareComp->SetLeaderPoseComponent(Comp);
		// (Meshy painted the mail nearly black, like the plate: greyed and lifted the same way)
		if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(BareComp->GetMaterial(0), BareComp))
		{
			M->SetScalarParameterValue(TEXT("Desat"), 1.f);
			M->SetScalarParameterValue(TEXT("DesatGain"), 2.3f);
			M->SetScalarParameterValue(TEXT("MetalScale"), 0.5f);
			for (int32 m = 0; m < BareComp->GetNumMaterials(); ++m) BareComp->SetMaterial(m, M);
		}
	}
	const FSkeletalMeshRenderData* R = BareComp->GetSkinnedAsset()->GetResourceForRendering();
	if (!R || R->LODRenderData.Num() == 0) return;
	const TArray<FSkelMeshRenderSection>& Secs = R->LODRenderData[0].RenderSections;
	const bool bChest = bBare[Piece_Chest], bHelm = bBare[Piece_Helmet], bArms = bBare[Piece_Arms], bSh = bBare[Piece_Shoulders];
	const struct { const TCHAR* Slot; bool bOn; } Regions[] = {
		{ TEXT("Bare_Helmet"), bHelm },
		{ TEXT("Bare_Neck"), bHelm || bChest },
		{ TEXT("Bare_Chest"), bChest },
		{ TEXT("Bare_Collar"), bChest || bSh },
		{ TEXT("Bare_UpperArm"), bArms || bSh || bChest },
		{ TEXT("Bare_Gauntlets"), bArms },
		{ TEXT("Bare_Legs"), bBare[Piece_Legs] },
		{ TEXT("Bare_Waist"), bChest || bBare[Piece_Legs] } };
	bool bAny = false;
	for (const auto& Rg : Regions)
	{
		bAny |= Rg.bOn;
		const int32 Mat = BareComp->GetMaterialIndex(FName(Rg.Slot));
		if (Mat == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("JEEBANIM bare slot %s missing"), Rg.Slot); continue; }   // (a section nobody hides stays visible: mail through the armour)
		for (int32 i = 0; i < Secs.Num(); ++i)
			if (Secs[i].MaterialIndex == Mat) ShowSection(BareComp, Mat, i, Rg.bOn, 0);
	}
	BareComp->SetVisibility(bAny);
}

void FKnightAnimator::MoveTo(const FVector& Feet, float ActorYaw)
{
	ToWorld = WallRel * FTransform(FRotator(0.f, ActorYaw + YawNow, 0.f), Feet);
	ToWorld.AddToTranslation(WallOff);
}

// (rings, 2026-11-21) The hand bone's own axes: along the fingers (forearm bone to hand bone) and toward the palm (where the grip line lies off that), measured once per side.
bool FKnightAnimator::HandFrame(int32 Side, FVector& OutAlong, FVector& OutPalm) const
{
	static FVector A[2], N[2]; static bool bGot[2] = { false, false };
	if (!bGot[Side])
	{
		const FTransform H = BoneWorld(Side == 0 ? JeebAnim::RHand : JeebAnim::LHand), E = BoneWorld(Side == 0 ? JeebAnim::RFore : JeebAnim::LFore);
		const FVector Al = H.InverseTransformVectorNoScale((H.GetLocation() - E.GetLocation()).GetSafeNormal());
		const FVector G = Side == 0 ? GripInRightHand(L.RightGrip) : GripInLeftHand(L.LeftGrip);
		const FVector Pl = (G - Al * FVector::DotProduct(G, Al)).GetSafeNormal();
		if (Al.IsNearlyZero() || Pl.IsNearlyZero()) return false;
		A[Side] = Al; N[Side] = Pl; bGot[Side] = true;
		UE_LOG(LogTemp, Log, TEXT("JEEBRING hand %d frame: along %s palm %s grip %s"), Side, *Al.ToString(), *Pl.ToString(), *G.ToString());
	}
	OutAlong = A[Side]; OutPalm = N[Side];
	return true;
}

FTransform FKnightAnimator::BoneWorld(int32 B) const
{
	return L.BindInGame(Final, B) * ToWorld;
}

FTransform FKnightAnimator::ChestWorld() const
{
	const FTransform Chest = L.BindInGame(Final, Spine2);
	FQuat Q = Chest.GetRotation() * L.ChestRest.Inverse();
	// On the rock and in the climb-ups and mantles the clips arch the top of the spine back while the shoulders curl forward, and what is on his back
	// (shield, weapon, cape) stood off it like a plank: there it lies along the back's line, hips to neck, eased in and out (BackLineW)
	if (BackLineW > 0.f)
	{
		const FVector Up = (L.BindInGame(Final, Neck).GetLocation() - L.BindInGame(Final, Hips).GetLocation()).GetSafeNormal();
		if (!Up.IsNearlyZero()) Q = FQuat::Slerp(Q, FRotationMatrix::MakeFromZX(Up, Q.GetAxisX()).ToQuat(), BackLineW);
	}
	return FTransform(Q, Chest.GetLocation()) * ToWorld;
}

float FKnightAnimator::StowPull() const
{
	// (measured on film, round 3: flat over the top of the rock the shield stood 15-25 cm off his back, on the rock itself a few cm; -StowPull=<cm> tries others)
	static float PullCm = -1.f;
	if (PullCm < 0.f)
	{
		PullCm = 18.f;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("StowPull="), PullCm);
#endif
	}
	if (BackLineW <= 0.f) return 0.f;
	const FVector Up = (L.BindInGame(Final, Neck).GetLocation() - L.BindInGame(Final, Hips).GetLocation()).GetSafeNormal();
	const float Flat = FMath::Clamp((0.8f - float(Up.Z)) / 0.6f, 0.f, 1.f);   // (within 37 degrees of upright: none; within 12 of flat: all)
	return PullCm * Flat * BackLineW;
}

// The bottle's cork stays aimed at his mouth all through the drink (owner 2026-11-06), the hand turning about the wrist. The turn moves the bottle's middle a little, so it takes a couple of steps.
FTransform FKnightAnimator::DrinkWorld() const
{
	FTransform G = L.DrinkInHand * BoneWorld(JeebAnim::RHand);
	const FVector Wrist = BoneAt(JeebAnim::RHand), Mouth = MouthWorld();
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector C = G.GetLocation();
		const FVector Cork = -G.GetRotation().GetAxisZ();
		const FQuat Q = FQuat::FindBetweenNormals(Cork.GetSafeNormal(), (Mouth - C).GetSafeNormal());
		G.SetLocation(Wrist + Q.RotateVector(C - Wrist));
		G.SetRotation((Q * G.GetRotation()).GetNormalized());
	}
	return G;
}

FVector FKnightAnimator::ToolHeadWorld(int32 Kind) const { return L.ToolStrike(RightGripWorld(), Kind); }

FVector FClipLib::ToolContact(bool bChop, int32 Kind, float Share) const
{
	const FMove* M = Moves.Find(bChop ? TEXT("Chop") : TEXT("Mine"));
	const FClip* C = M ? Find(*M->Clip) : nullptr;
	if (!C) return FVector(100.f, 0.f, 100.f);
	FPose P;
	P.Rot = RefRot;
	Sample(*C, FMath::Lerp(M->ClipStart, M->ClipFollow, Share), P, false);
	const float Roll = ToolPose(P, 1.f, Kind);
	FTransform G = RightGrip * BindInGame(P, RHand);
	PlaceToolInFist(G, Roll, ToolSlide(Kind));
	return ToolStrike(G, Kind);
}

// How far each shield model moves in toward the forearm (cm, along its face) so its back rests on the forearm plate: hanging, strapped on a raised
// forearm, held up to guard. Measured on the real meshes (JEEBSHIELDGAP, -ShotShieldGap), not guessed: each model's back is at its own depth, the
// kite and round dish away from the arm and the tower's handle stands off its back. Owner 2026-11-17: "make sure the shields are up against the
// knight's arm and not floating slightly in front of it". Live: jeeb.Knight.ShieldSnug "kiteRest_kiteGuard_kiteBlock_round..._tower...".
static const TArray<float>& CVarNumbers(const TAutoConsoleVariable<FString>& V, const TCHAR* Default, FString& Last, TArray<float>& Nums, int32 Want);   // (below)
// Measured 2026-11-17 (Silver suit; the arm piece is one model for every armour style and tier): before, raised on the forearm the kite and round stood
// 2.7 cm off the plate and the tower's handle sank 2 cm into it; held up to guard the kite stood 6.2 cm off, the round 3.2, the tower 4.7 (at -2.3).
// Each now leaves about 0.3 cm. Hanging (forearm down) uses the raised numbers: the same strap, and the arm piece is round there.
static const TCHAR* const ShieldSnugDefault = TEXT("2.4_2.4_5.9_2.35_2.35_2.9_-2.3_-2.3_2.05");
static TAutoConsoleVariable<float> CVarShieldSnugSwing(TEXT("jeeb.Knight.ShieldSnugSwing"), 1.f, TEXT("While the shield swings up to guard or down again, how much of ShieldSnug is let go (1: all of it half way, the shield's old place; 0: none)."), ECVF_Default);
static const TCHAR* const ShieldSwingOutDefault = TEXT("0_1.5_3");
static TAutoConsoleVariable<FString> CVarShieldSwingOut(TEXT("jeeb.Knight.ShieldSwingOut"), ShieldSwingOutDefault, TEXT("cm each shield (kite_round_tower) stands further off the forearm half way through swinging up to guard or down, so the moving arm never passes into it."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarShieldSnug(TEXT("jeeb.Knight.ShieldSnug"), ShieldSnugDefault, TEXT("cm each shield model moves in toward the left forearm (kite, round, tower; each hanging_strapped_guarding): 9 numbers, measured so the back rests on the forearm plate."), ECVF_Default);

static float ShieldUpOf(const FVector& ForeDir) { return 1.f - FMath::SmoothStep(0.45f, 0.85f, float(-ForeDir.Z)); }

FTransform FKnightAnimator::ShieldWorld(float BlockAlpha, int32 Style) const
{
	// (at his side with the forearm hanging it hangs too, tip down; once the forearm comes up, as in every sword clip, it sits as strapped)
	const FVector ForeDir = (BonePos(Final, LHand) - BonePos(Final, LFore)).GetSafeNormal();
	const float Up = ShieldUpOf(ForeDir);
	FTransform Strap;
	Strap.Blend(L.ShieldAtRest, L.ShieldAtGuard, Up);
	if (BlockAlpha > 0.f) { const FTransform Open = Strap; Strap.Blend(Open, L.ShieldAtBlock, BlockAlpha); }
	// (in toward the arm along the shield's own face axis, by as much as this style's model stands off it in this pose)
	static FString Last; static TArray<float> N;
	const TArray<float>& S = CVarNumbers(CVarShieldSnug, ShieldSnugDefault, Last, N, 9);
	const int32 B = FMath::Clamp(Style, 0, 2) * 3;
	const float A = FMath::Clamp(BlockAlpha, 0.f, 1.f);
	float In = FMath::Lerp(FMath::Lerp(S[B], S[B + 1], Up), S[B + 2], A);
	// (while it swings up to guard or back down, the forearm moves through where the blend carries it: let the snug go, back to the old place half way)
	// and the round and tower stand off a little more half way: measured, the forearm passes 1.2 cm (round) and 2.6 cm (tower) into where the blend carries them
	if (A > 0.f && A < 1.f)
	{
		const float K = FMath::Sqrt(FMath::Sin(PI * A));
		if (In > 0.f) In *= 1.f - FMath::Clamp(CVarShieldSnugSwing.GetValueOnAnyThread(), 0.f, 1.f) * K;
		static FString LastOut; static TArray<float> NOut;
		In -= CVarNumbers(CVarShieldSwingOut, ShieldSwingOutDefault, LastOut, NOut, 3)[FMath::Clamp(Style, 0, 2)] * K;
	}
	FTransform W = FTransform(FVector(-In, 0.f, 0.f)) * Strap * BoneWorld(LFore);
	// (owner 2026-11-24, third try: the shield is fixed to the forearm, which hangs forward and out in the idle pose, so it flared at the bottom whatever the bind-pose numbers said.
	// Hanging, it is now turned in the world about its strap point: long axis straight down, bottom swung in toward his body by ShieldRestBottomIn degrees; fades out as the forearm comes up)
	// (the sword-in-hand idle has the forearm only 30-45 degrees below level, which ShieldUpOf already reads as mostly "strapped": the hanging fix has its own, wider window: jeeb.Knight.ShieldHang = lo, hi of the forearm's downward slope)
	static TAutoConsoleVariable<FString> CVarHang(TEXT("jeeb.Knight.ShieldHang"), TEXT("-0.5,-0.25"), TEXT("Hanging shield: the forearm's downward slope (0 level, 1 straight down) below which the shield stays as strapped (lo) and above which it hangs fully plumb (hi)."), ECVF_Default);
	float HangLo = -0.5f, HangHi = -0.25f;
	{ TArray<FString> HP; CVarHang.GetValueOnAnyThread().ParseIntoArray(HP, TEXT(",")); if (HP.Num() >= 2) { HangLo = FCString::Atof(*HP[0]); HangHi = FCString::Atof(*HP[1]); } }
	const float Hang = FMath::SmoothStep(HangLo, HangHi, float(-ForeDir.Z)) * (1.f - FMath::Clamp(BlockAlpha, 0.f, 1.f));
#if !UE_BUILD_SHIPPING
	{ static int32 HN = 0; if (BlockAlpha <= 0.f && ++HN % 90 == 1) UE_LOG(LogTemp, Log, TEXT("JEEBSHIELDHANG forearm down-slope %.2f up %.2f hang %.2f"), -ForeDir.Z, Up, Hang); }
#endif
	if (Hang > 0.f)
	{
		static TAutoConsoleVariable<float> CVarRestIn(TEXT("jeeb.Knight.ShieldRestIn"), -1.f, TEXT("Test pictures: degrees the hanging shield's bottom is swung in (-1: use Tuning.ini ShieldRestBottomIn)."), ECVF_Default);
		const float Deg = CVarRestIn.GetValueOnAnyThread() >= 0.f ? CVarRestIn.GetValueOnAnyThread() : JeebTune::V().ShieldRestBottomIn;
		const FVector StrapPt(14.f, -41.f, -8.f);
		const FQuat Q0 = W.GetRotation();
		FVector Face = Q0.GetAxisX(); Face.Z = 0.f; Face = Face.GetSafeNormal();   // (level: the forearm tilts the face up a little, and a plumb shield wants a plumb face)
		const FVector Vert = (FVector::UpVector - Face * FVector::DotProduct(FVector::UpVector, Face)).GetSafeNormal();
		const FVector Want = (Vert + Face * FMath::Tan(FMath::DegreesToRadians(Deg))).GetSafeNormal();
		const FQuat Qn = FQuat::Slerp(Q0, FRotationMatrix::MakeFromXZ(Face, Want).ToQuat(), Hang);
		const FVector C = W.TransformPosition(StrapPt);
		W.SetRotation(Qn); W.SetTranslation(C - Qn.RotateVector(StrapPt));
	}
	return W;
}

#if !UE_BUILD_SHIPPING
float FKnightAnimator::ShieldUpShare() const { return ShieldUpOf((BonePos(Final, LHand) - BonePos(Final, LFore)).GetSafeNormal()); }

// (test pictures, 2026-11-17) The model's back as a height field: the least X (its face looks along +X) over its faces, in 1 cm cells of (Y, Z), kept
// per mesh. The forearm's mesh as posed (the arm piece of the suit, or the mail body where the arms are off), within 16 cm of the elbow-to-hand line;
// each of its points under the shield's outline gives back - x. The least is the gap.
float FKnightAnimator::ShieldGap(const UStaticMeshComponent* Model, FVector& At, int32& Arm) const
{
	At = FVector::ZeroVector; Arm = 0;
	const UStaticMesh* SM = Model ? Model->GetStaticMesh() : nullptr;
	if (!Comp || !SM) return 1e4f;
	static TMap<const UStaticMesh*, TMap<FIntPoint, float>> Backs;
	TMap<FIntPoint, float>* Back = Backs.Find(SM);
	if (!Back)
	{
		Back = &Backs.Add(SM);
		const FStaticMeshRenderData* RD = SM->GetRenderData();
		if (!RD || RD->LODResources.Num() == 0) return 1e4f;
		const FStaticMeshLODResources& LOD = RD->LODResources[0];
		const FPositionVertexBuffer& PB = LOD.VertexBuffers.PositionVertexBuffer;
		const FIndexArrayView Idx = LOD.IndexBuffer.GetArrayView();
		if (PB.GetNumVertices() == 0 || Idx.Num() == 0) { UE_LOG(LogTemp, Warning, TEXT("JEEBSHIELDGAP no CPU copy of %s"), *SM->GetName()); return 1e4f; }
		for (int32 t = 0; t + 2 < Idx.Num(); t += 3)
		{
			const FVector3f A = PB.VertexPosition(Idx[t]), Bv = PB.VertexPosition(Idx[t + 1]), C = PB.VertexPosition(Idx[t + 2]);
			const float Len = FMath::Max3((Bv - A).Size(), (C - A).Size(), (C - Bv).Size());
			const int32 Steps = FMath::Clamp(FMath::CeilToInt(Len / 0.4f), 1, 300);
			for (int32 i = 0; i <= Steps; ++i)
				for (int32 j = 0; i + j <= Steps; ++j)
				{
					const FVector3f P = A + (Bv - A) * (float(i) / Steps) + (C - A) * (float(j) / Steps);
					const FIntPoint Cell(FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
					float& M = Back->FindOrAdd(Cell, 1e4f);
					M = FMath::Min(M, P.X);
				}
		}
	}
	const FTransform ModelT = Model->GetComponentTransform();
	const FVector E = BoneAt(LFore), H = BoneAt(LHand);
	const FVector Hx = H + (H - E).GetSafeNormal() * 8.f;   // (the gauntlet's cuff and the back of the fist)
	float Best = 1e4f;
	auto Test = [&](USkinnedMeshComponent* M, int32 Mat)
	{
		if (!M || !M->GetSkinnedAsset() || !M->IsVisible()) return;
		const FSkeletalMeshRenderData* R = M->GetSkinnedAsset()->GetResourceForRendering();
		FSkinWeightVertexBuffer* W = M->GetSkinWeightBuffer(0);
		if (!R || R->LODRenderData.Num() == 0 || !W) return;
		const FSkeletalMeshLODRenderData& LD = R->LODRenderData[0];
		TArray<FMatrix44f> RefToLocal;
		M->CacheRefToLocalMatrices(RefToLocal);
		TArray<FVector3f> Pos;
		USkinnedMeshComponent::ComputeSkinnedPositions(M, Pos, RefToLocal, LD, *W);
		const FTransform CT = M->GetComponentTransform();
		for (const FSkelMeshRenderSection& Sec : LD.RenderSections)
		{
			if (Mat >= 0 && Sec.MaterialIndex != Mat) continue;
			for (uint32 v = Sec.BaseVertexIndex; v < Sec.BaseVertexIndex + Sec.NumVertices && int32(v) < Pos.Num(); ++v)
			{
				const FVector Wp = CT.TransformPosition(FVector(Pos[v]));
				if (FMath::PointDistToSegment(Wp, E, Hx) > 16.f) continue;
				const FVector Lp = ModelT.InverseTransformPosition(Wp);
				const float* Bk = Back->Find(FIntPoint(FMath::FloorToInt(Lp.Y), FMath::FloorToInt(Lp.Z)));
				if (!Bk) continue;   // (not under the shield)
				++Arm;
				if (*Bk - Lp.X < Best) { Best = *Bk - Lp.X; At = Lp; }
			}
		}
	};
	if (!bBare[JeebAnim::Piece_Arms]) Test(Comp, PieceMat[JeebAnim::Piece_Arms]);
	else Test(BareComp, -1);
	return Best;
}
#endif

// Where the bow rests in his fist, the quiver and the belt flask: live in Play (owner 2026-11-15: the quiver floated off his hip, the flask leant out,
// the resting bow's string went through his hip). Quiver "X_Y_Z_Pitch_Yaw_Roll" and Flask "X_Y_Z_Pitch_Yaw_Roll_Scale" are cm and degrees in his
// own frame at rest (X ahead, Y to his right, Z up), from where the old hips carried them.
// The resting bow's turn in the fist, thought through in 3D (owner 2026-11-16, with a drawing from behind: "I need the bow rotated in the knight's hand so that the
// string is between his wrist/forearm and his upper left hip/abs"). Three lines meet at the fist: the forearm (elbow to wrist, hanging nearly straight down), the fist's
// hole (fore and aft, thumb ahead, like a suitcase handle) and the line in toward his body. The grip sits 12 cm past the wrist bone and 6 cm toward the palm.
// The bow's limbs (its X) must lie along the fist's hole or he is not holding it, so the only real freedom is turning the bow about its own grip: that swings the
// string (the bow's Z, 16.5 cm from the grip, 20.5 on the longbow) round the fist in the plane of the forearm and the inward line. Straight in (the old
// jeeb.Knight.BowRestRoll -85..-110, a turn about his forward axis) laid the string level with the fist or below it, against the thigh plates, and the whole arm had
// to open 20 degrees to clear them: "down by the thigh". Straight up the forearm puts it on the gauntlet. The owner's place is between the two: UP the forearm and
// tipped a little in (Tilt 15), so the string runs fore and aft at wrist height, about 10 cm in from the forearm's line (6 of palm + 16.5 x sin 15): 4-5 cm off the
// gauntlet and 8 off the hip plates with the arm hardly opened. Splay -6 brings the back tip in toward his body, so from behind the whole string shows in the gap
// between forearm and hip instead of crossing the wrist. (History: 2026-11-15 a roll about his forward axis of 130 put the string far outside the forearm, 60 through
// the hip, 95 outside the hip; -85/-110 level toward the body.)
static TAutoConsoleVariable<float> CVarBowRestTilt(TEXT("jeeb.Knight.BowRestTilt"), 15.f, TEXT("Degrees the resting bow's string side tips in toward his body from straight up his left forearm (0: the string lies along the forearm, 90: level toward his hip; the bow turns about its own grip, in his fist)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBowRestTip(TEXT("jeeb.Knight.BowRestTip"), 0.f, TEXT("Degrees the resting bow's front limb tips up."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBowRestSplay(TEXT("jeeb.Knight.BowRestSplay"), -6.f, TEXT("Degrees the resting bow's front limb turns in toward his body (the back limb out)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBowRestFollow(TEXT("jeeb.Knight.BowRestFollow"), 0.2f, TEXT("How far the resting bow leans with his left forearm as the arm swings (0: it hangs level in the fist, 1: square to the forearm)."), ECVF_Default);
// (owner 2026-11-15: "move the location of the quiver so that it's the same height, but sits on the right side of the right thigh, not behind him on his butt": same height,
// beside the thigh's outer face (X 0, Y 28), turned 90 degrees so its broad side lies against the thigh)
// (owner 2026-11-15: "Yellow is where the quiver currently is, and red is where I want it to be": higher, top at the belt by his hanging gauntlet, slanting top forward / bottom back, ending mid-thigh clear of the knee: Z -11, roll -42)
static const TCHAR* const QuiverDefault = TEXT("3_28_-11_-5_90_-42");
static const TCHAR* const FlaskDefault = TEXT("-16.5_-16.5_14_13_0_172_0.8");
static TAutoConsoleVariable<FString> CVarQuiver(TEXT("jeeb.Knight.Quiver"), QuiverDefault, TEXT("The quiver on his right hip: X_Y_Z_Pitch_Yaw_Roll (cm, degrees; X ahead, Y right, Z up)."), ECVF_Default);
static TAutoConsoleVariable<FString> CVarFlask(TEXT("jeeb.Knight.Flask"), FlaskDefault, TEXT("The flask on his belt, back left: X_Y_Z_Pitch_Yaw_Roll_Scale (cm, degrees; X ahead, Y right, Z up)."), ECVF_Default);

// A cvar's "a_b_c..." into numbers, kept until the text changes (game thread only)
static const TArray<float>& CVarNumbers(const TAutoConsoleVariable<FString>& V, const TCHAR* Default, FString& Last, TArray<float>& Nums, int32 Want)
{
	const FString Now = V.GetValueOnGameThread();
	if (Now != Last || Nums.Num() != Want)
	{
		Last = Now;
		TArray<FString> P; Now.ParseIntoArray(P, TEXT("_"));
		if (P.Num() < Want) FString(Default).ParseIntoArray(P, TEXT("_"));   // (a typo: the default)
		Nums.SetNumZeroed(Want);
		for (int32 i = 0; i < Want && i < P.Num(); ++i) Nums[i] = FCString::Atof(*P[i]);
	}
	return Nums;
}

FTransform FKnightAnimator::QuiverWorld() const
{
	static FString Last; static TArray<float> N;
	const TArray<float>& V = CVarNumbers(CVarQuiver, QuiverDefault, Last, N, 6);
	return FTransform(FRotator(V[3], V[4], V[5]), FVector(V[0], V[1], V[2]) + L.OnHipsFrom) * L.HipsRestInv * BoneWorld(JeebAnim::Hips);
}

FTransform FKnightAnimator::BeltFlaskWorld() const
{
	static FString Last; static TArray<float> N;
	const TArray<float>& V = CVarNumbers(CVarFlask, FlaskDefault, Last, N, 7);
	return FTransform(FRotator(V[3], V[4], V[5]).Quaternion(), FVector(V[0], V[1], V[2]) + L.OnHipsFrom, FVector(V[6])) * L.HipsRestInv * BoneWorld(JeebAnim::Hips);
}

// (the resting bow in the left hand's frame)
// (the resting bow's turn in the game's frame for a forearm running down A: X the limbs, Z toward the string)
static FQuat BowRestQuatFor(const FVector& A)
{
	// the limbs: ahead and level, leaning only Follow of the way with the forearm (square to a forearm swung forward they stood on end and the string's back end
	// went down through his thigh: the wrist hinges, the bow hangs level like a carried case)
	FVector B = FVector::CrossProduct(A, FVector::RightVector);   // ahead, square to the forearm
	if (B.SizeSquared() < 0.01f) B = FVector::ForwardVector;      // (the forearm straight out sideways: no carry does that)
	B.Normalize();
	const float Follow = FMath::Clamp(CVarBowRestFollow.GetValueOnGameThread(), 0.f, 1.f);
	const FVector X0 = (FVector::ForwardVector * (1.f - Follow) + B * Follow).GetSafeNormal();
	const FVector In = (FVector::RightVector - X0 * FVector::DotProduct(FVector::RightVector, X0)).GetSafeNormal();   // in toward his body (his right)
	const float Tilt = FMath::DegreesToRadians(CVarBowRestTilt.GetValueOnGameThread()), Tip = FMath::DegreesToRadians(CVarBowRestTip.GetValueOnGameThread()), Splay = FMath::DegreesToRadians(CVarBowRestSplay.GetValueOnGameThread());
	const FVector Fw = X0 * FMath::Cos(Splay) + In * FMath::Sin(Splay);
	const FVector In2 = In * FMath::Cos(Splay) - X0 * FMath::Sin(Splay);
	FVector U = -A + FVector::UpVector * 0.7f;                    // up the forearm (and up, so a level forearm still leaves the string above the fist)
	U = (U - Fw * FVector::DotProduct(U, Fw)); U = (U - In2 * FVector::DotProduct(U, In2)).GetSafeNormal();
	const FVector X = (Fw * FMath::Cos(Tip) + U * FMath::Sin(Tip)).GetSafeNormal();      // the limbs: through the fist's hole, fore and aft, the front tip up
	FVector Z = U * FMath::Cos(Tilt) + In2 * FMath::Sin(Tilt);                           // the string's side: up the forearm, tipped in
	Z = (Z - X * FVector::DotProduct(Z, X)).GetSafeNormal();
	return FQuat(FMatrix(X, FVector::CrossProduct(Z, X), Z, FVector::ZeroVector));
}

// (the resting bow in the left hand's frame: fixed in the fist, as the rest pose holds it)
static FTransform BowRestInHand(const FClipLib& L)
{
	return FTransform(BowRestQuatFor(L.BowRestFore.IsNearlyZero() ? FVector(0.f, 0.f, -1.f) : L.BowRestFore), L.BowRestBase.GetLocation()) * L.BowRestHandInv;
}

FTransform FKnightAnimator::BowWorld(float AimAlpha) const
{
	FTransform Hold;
	Hold.Blend(BowRestInHand(L), L.BowAtAim, AimAlpha);
	return Hold * BoneWorld(LHand);
}

// The resting bow's arm. The bow stays in the closed fist (owner 2026-11-16: "the knight isn't holding the bow anymore", when it was slid 14 cm out of it), so
// room for the string between forearm and hip is made with the arm, and only as much as is needed (the first try, a fixed 20 degrees out, read as a mild A-pose and
// still left the string by the thigh): the left fist is kept at least jeeb.Knight.BowFistOut cm out from his middle. Standing that is about 2 cm more than the
// arm hangs anyway; walking, the clip swings the fist forward and IN across his body (to 22 cm from his middle), which carried the string's back end into his hip, so
// there the arm opens up to about 15 degrees and the fist swings straight ahead instead, as an arm carrying something does. The elbow eases a little forward too.
// The hand keeps its own turn here; BowFistTurn then sets it. Aiming, any move, sitting, drinking or climbing turn all this off (eased).
static TAutoConsoleVariable<float> CVarBowFistOut(TEXT("jeeb.Knight.BowFistOut"), 40.f, TEXT("cm his left fist is kept out from his middle, at least, while he carries a bow at ease (the arm opens only as far as that needs; the bow stays in his fist, its string between the forearm and his hip)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBowArmBend(TEXT("jeeb.Knight.BowArmBend"), 6.f, TEXT("Degrees the left elbow bends a little further forward while he carries a bow at ease."), ECVF_Default);

void FKnightAnimator::BowArmOut(FPose& P, const FInput& In, float Dt)
{
	const bool bOn = JeebItems::IsDrawnBow(In.Kind) && !In.Stowed() && !In.bSitting && !In.bDrinking && StateKey < 10;
	const float Want = bOn ? 1.f - FMath::Clamp(In.BowAimAlpha, 0.f, 1.f) : 0.f;
	BowArmW = FMath::FInterpTo(BowArmW, Want, Dt, 9.f);
	BowArmDeg = 0.f;
	if (BowArmW > 0.005f)
	{
		const float W = FMath::SmoothStep(0.f, 1.f, BowArmW);
		FQuat HandRot;
		BonePos(P, LHand, &HandRot);
		// the elbow: the forearm a little toward ahead (mesh +Y)
		const FVector El = BonePos(P, LFore), Hd = BonePos(P, LHand);
		const FVector BendAxis = FVector::CrossProduct((Hd - El).GetSafeNormal(), FVector(0.f, 1.f, 0.f)).GetSafeNormal();
		if (!BendAxis.IsNearlyZero()) TurnInMesh(P, LFore, FQuat(BendAxis, FMath::DegreesToRadians(CVarBowArmBend.GetValueOnGameThread() * W)));
		// the upper arm: the fist out to his left (mesh +X) about the shoulder, as far as it is short of BowFistOut (twice: the second pass takes up what the arc left)
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const FVector Sh = BonePos(P, LArm), Fist = BonePos(P, LHand);
			const float Short = CVarBowFistOut.GetValueOnGameThread() - float(Fist.X - BonePos(P, Hips).X);
			const FVector OutAxis = FVector::CrossProduct((Fist - Sh).GetSafeNormal(), FVector(1.f, 0.f, 0.f)).GetSafeNormal();
			if (Short <= 0.05f || OutAxis.IsNearlyZero()) break;
			const float Deg = FMath::Min(22.f - BowArmDeg, FMath::RadiansToDegrees(Short / FMath::Max(25.f, float(FVector::Dist(Sh, Fist))))) * W;
			TurnInMesh(P, LArm, FQuat(OutAxis, FMath::DegreesToRadians(Deg)));
			BowArmDeg += Deg;
		}
		FQuat Turned;
		BonePos(P, LHand, &Turned);
		TurnInMesh(P, LHand, HandRot * Turned.Inverse());
	}
}

// The bow is fixed in the fist, so wherever a clip turns the hand the string goes too: the walk turns his palms back, which swung the string in through his hip and
// thigh (JEEBBOWGAP -12 walking) though it stood clear at rest. A man carrying a bow keeps his wrist still. So, carrying a bow at ease, the left hand is turned at the
// wrist until the bow in it lies as BowRestQuatFor says for the forearm as it is now: the string stays up the inside of the forearm, between it and his body, standing,
// walking and running (when the forearm pumps ahead the bow stands upright in front of him, string toward his chest). The fist turns with the bow: it stays closed on it.
static TAutoConsoleVariable<float> CVarBowFistTurn(TEXT("jeeb.Knight.BowFistTurn"), 1.f, TEXT("1: carrying a bow at ease, his left wrist holds the bow steady against the forearm (string between forearm and body) whatever the clip does with the hand; 0: the hand as the clip has it."), ECVF_Default);
void FKnightAnimator::BowFistTurn(FPose& P, const FInput& In)
{
	const float W = FMath::SmoothStep(0.f, 1.f, BowArmW) * FMath::Clamp(CVarBowFistTurn.GetValueOnGameThread(), 0.f, 1.f);
	if (W < 0.005f) return;
	const FTransform Hand = L.BindInGame(P, LHand);
	const FVector A = (Hand.GetLocation() - L.BindInGame(P, LFore).GetLocation()).GetSafeNormal();
	if (A.IsNearlyZero()) return;
	const FQuat Now = (BowRestInHand(L) * Hand).GetRotation();
	FQuat D = BowRestQuatFor(A) * Now.Inverse();   // (the turn still needed, in the game's frame)
	D.Normalize();
	FVector Axis; float Angle;
	D.ToAxisAndAngle(Axis, Angle);
	if (Angle > PI) Angle -= 2.f * PI;
	TurnInMesh(P, LHand, FQuat(FVector(-Axis.Y, Axis.X, Axis.Z), Angle * W));   // (game frame to mesh frame)
}

void FKnightAnimator::LogBowGap(const FPose& P, const FInput& In, float Dt)
{
	// (test pictures: how far the string stays from his hip (thigh and torso plates) and from his forearm, cm, the least over each second; under 0 is through it)
	if (In.bShotLog && JeebItems::IsDrawnBow(In.Kind) && In.BowAimAlpha < 0.01f)
	{
		const bool bLong = In.Kind == JeebItems::K_Longbow;
		const float TipX = bLong ? JeebProps::LongTipX : JeebProps::BowTipX, Brace = bLong ? JeebProps::LongBrace : JeebProps::BowBrace;
		const FTransform Hand = L.BindInGame(P, LHand);
		const FTransform Bow = BowRestInHand(L) * Hand;
		const FVector SA = Bow.TransformPosition(FVector(-TipX, 0.f, Brace)), SB = Bow.TransformPosition(FVector(TipX, 0.f, Brace));
		auto Gap = [&](const FVector& A, const FVector& B, float R) { FVector P1, P2; FMath::SegmentDistToSegmentSafe(SA, SB, A, B, P1, P2); return float((P1 - P2).Size()) - R; };
		const FVector Hp = L.BindInGame(P, Hips).GetLocation(), S2 = L.BindInGame(P, Spine2).GetLocation();
		const float Hip = FMath::Min(Gap(L.BindInGame(P, LUp).GetLocation(), L.BindInGame(P, LLeg).GetLocation(), 13.f), Gap(Hp + FVector(0.f, 0.f, -2.f), S2, 17.f));
		const float Arm = Gap(L.BindInGame(P, LFore).GetLocation(), Hand.GetLocation(), 6.f);
		BowGapMin[0] = FMath::Min(BowGapMin[0], Hip); BowGapMin[1] = FMath::Min(BowGapMin[1], Arm);
		if ((BowGapT += Dt) >= 1.f)
		{
			const FVector Hp0 = L.BindInGame(P, Hips).GetLocation();
			const FVector Mid = (SA + SB) * 0.5f - Hp0, Wr = Hand.GetLocation() - Hp0, Elb = L.BindInGame(P, LFore).GetLocation() - Hp0;
			UE_LOG(LogTemp, Log, TEXT("JEEBBOWGAP t %.2f key %d speed %.0f tilt %.0f tip %.0f splay %.0f follow %.1f fist out %.0f (arm %.1f deg) bend %.1f on %.2f: string to hip %.1f, to forearm %.1f (cm, least over the last second); from the hip bone (ahead, right, up) string middle %.0f %.0f %.0f, wrist %.0f %.0f %.0f, elbow %.0f %.0f %.0f"), Time, StateKey,
				FVector2D(In.Vel.X, In.Vel.Y).Size(), CVarBowRestTilt.GetValueOnGameThread(), CVarBowRestTip.GetValueOnGameThread(), CVarBowRestSplay.GetValueOnGameThread(), CVarBowRestFollow.GetValueOnGameThread(), CVarBowFistOut.GetValueOnGameThread(), BowArmDeg, CVarBowArmBend.GetValueOnGameThread(), BowArmW, BowGapMin[0], BowGapMin[1],
				Mid.X, Mid.Y, Mid.Z, Wr.X, Wr.Y, Wr.Z, Elb.X, Elb.Y, Elb.Z);
			BowGapT = 0.f; BowGapMin[0] = BowGapMin[1] = 1e4f;
		}
	}
}

// ---------------- Hurt boxes: capsules on the bones, the size of the plates on them (owner, 2026-11-05: fat old ones did not match) ----------------
namespace
{
	constexpr float HelmFrom = 8.f, HelmTo = 18.f, HelmR = 13.f;     // along the head from the head bone; the helm's top is HelmTo + HelmR above it
	constexpr float TorsoR = 17.f, UpperArmR = 8.f, ForearmR = 7.f, ThighR = 10.f, ShinR = 8.f, FootR = 7.f;
}

void FKnightAnimator::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	using namespace JeebHit;
	uint8 Zone = Z_None;
	auto Add = [&](const FVector& A, const FVector& B, float R) { FCapsule C; C.A = A; C.B = B; C.R = R * L.HurtScale; C.Zone = Zone; Out.Add(C); };
	const FVector Hd = BoneAt(Head), Nk = BoneAt(Neck);
	const FVector HeadUp = (Hd - Nk).GetSafeNormal();
	Zone = Z_Head;
	Add(Hd + HeadUp * HelmFrom * L.HurtScale, Hd + HeadUp * HelmTo * L.HurtScale, HelmR);
	Zone = Z_Torso;
	Add(BoneAt(Hips) + FVector(0.f, 0.f, -2.f), BoneAt(Spine2) + (Nk - BoneAt(Spine2)) * 0.5f, TorsoR);
	const int32 Sides[2][7] = { { LArm, LFore, LHand, LUp, LLeg, LFoot, LToe }, { RArm, RFore, RHand, RUp, RLeg, RFoot, RToe } };
	for (const auto& S : Sides)
	{
		const FVector Sh = BoneAt(S[0]), El = BoneAt(S[1]), Wr = BoneAt(S[2]), Hp = BoneAt(S[3]), Kn = BoneAt(S[4]), An = BoneAt(S[5]), To = BoneAt(S[6]);
		Zone = Z_UpperArm;
		Add(Sh, El, UpperArmR);
		Zone = Z_Forearm;
		Add(El, Wr + (Wr - El).GetSafeNormal() * 9.f, ForearmR);   // (to the knuckles)
		Zone = Z_Leg;
		Add(Hp, Kn, ThighR);
		Add(Kn, An, ShinR);
		Add(An, To + (To - An).GetSafeNormal() * 6.f, FootR);
	}
}

float FKnightAnimator::HelmTopZ() const
{
	const FVector Hd = BoneAt(Head);
	return float(Hd.Z) + (FMath::Max(0.f, float((Hd - BoneAt(Neck)).GetSafeNormal().Z)) * HelmTo + HelmR) * L.HurtScale;
}

// His raised shield as hit boxes see it: the same band as ever, moved so that its middle lies where the raised shield really is (owner, 2026-11-05)
JeebHit::FShieldWedge FKnightAnimator::ShieldWedge(const FVector& Centre, const FVector& Forward) const
{
	JeebHit::FShieldWedge W = JeebHit::KnightShield(Centre, Forward, HelmTopZ());
	const float Mid = 0.5f * (W.Inner + W.Radius);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, W.Fwd);
	constexpr float SideShare = 0.5f;   // (half way over to the shield's side: the far edge of the band still covers his sword arm)
	W.Apex = Centre + W.Fwd * (L.ShieldInGuard.X - Mid) + Right * (L.ShieldInGuard.Y * SideShare);
	return W;
}

// Owner 2026-11-14: at rest (Mixamo's idle, the combat idle, slow walks) a gauntlet swung into the thigh plate.
// Each arm turns out about the shoulder just enough that the gauntlet keeps ThighGap clear of the thigh plate, eased so it never pops.
// Measured on the bones: the thigh plate a capsule hip to knee (13 cm: the cuisse flares past the hurt box), the gauntlet balls at the wrist and toward the knuckles.
// The clip's pose is measured each frame before the turn, so the wanted turn is absolute and fades as the clip swings clear.
void FKnightAnimator::HandsOffThighs(FPose& P, const FInput& In, float Dt)
{
	constexpr float ThighPlateR = 13.f, GauntR = 6.5f, KnuckleAhead = 8.f, ThighGap = 6.f, MaxOut = 14.f;
	static const bool bNoFix = FParse::Param(FCommandLine::Get(), TEXT("NoThighFix"));   // (test pictures: the clip as it is, for before and after)
	const bool bOff = bNoFix || StateKey >= 10 || In.bSitting || In.bDrinking;   // (only standing, walking and the guard idle: every move, climb and swim places its own hands)
	const int32 Arm[2] = { JeebAnim::LArm, JeebAnim::RArm }, Fore[2] = { JeebAnim::LFore, JeebAnim::RFore }, Hand[2] = { JeebAnim::LHand, JeebAnim::RHand };
	const int32 Up[2] = { JeebAnim::LUp, JeebAnim::RUp }, Knee[2] = { JeebAnim::LLeg, JeebAnim::RLeg };
	auto Clear = [&](int32 i, FVector* OutPush, FVector* OutPt)
	{
		const FVector F = BonePos(P, Fore[i]), Hd = BonePos(P, Hand[i]);
		const FVector Kn = Hd + (Hd - F).GetSafeNormal() * KnuckleAhead;
		float Best = 1e4f;
		for (int32 s = 0; s < 2; ++s)
		{
			const FVector A = BonePos(P, Up[s]), B = BonePos(P, Knee[s]);
			for (const FVector& Pt : { Hd, Kn })
			{
				const FVector C = FMath::ClosestPointOnSegment(Pt, A, B);
				const float D = float(FVector::Dist(Pt, C)) - ThighPlateR - GauntR;
				if (D < Best)
				{
					Best = D;
					if (OutPush) *OutPush = FVector(i == 0 ? 1.f : -1.f, 0.f, 0.f);   // (always straight out to his side, mesh +X left: never flips)
					if (OutPt) *OutPt = Pt;
				}
			}
		}
		return Best;
	};
	for (int32 i = 0; i < 2; ++i)
	{
		FVector Push = FVector::ZeroVector, Pt = FVector::ZeroVector;
		const float Raw = Clear(i, &Push, &Pt);
		const FVector Sh = BonePos(P, Arm[i]);
		const float Lever = FMath::Max(20.f, float(FVector::Dist(Sh, Pt)));
		const float Want = (!bOff && Raw < ThighGap) ? FMath::Min(MaxOut, FMath::RadiansToDegrees((ThighGap - Raw) / Lever)) * FMath::Clamp(1.f - 2.f * In.CrouchAlpha, 0.f, 1.f) : 0.f;   // (crouched the thighs come forward under the hands: pushing out sideways would not clear them, so it fades out)
		ThighOut[i] = FMath::FInterpTo(ThighOut[i], Want, Dt, bOff ? 25.f : Want > ThighOut[i] ? 14.f : 5.f);   // (switched off by a new move it fades in about 0.1 s, under that move's own blend: never a one-frame drop)
		if (ThighOut[i] > 0.01f && !Push.IsNearlyZero())
		{
			const FVector Axis = FVector::CrossProduct((Pt - Sh).GetSafeNormal(), Push).GetSafeNormal();
			if (!Axis.IsNearlyZero()) TurnInMesh(P, Arm[i], FQuat(Axis, FMath::DegreesToRadians(ThighOut[i])));
		}
		if (In.bShotLog)
		{
			ThighMinRaw[i] = FMath::Min(ThighMinRaw[i], Raw);
			ThighMin[i] = FMath::Min(ThighMin[i], Clear(i, nullptr, nullptr));
		}
	}
	if (In.bShotLog && (ThighLogT += Dt) >= 1.f)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBTHIGH t %.2f key %d clip L %.1f R %.1f after L %.1f R %.1f out L %.1f R %.1f (cm, min over the last second)"), Time, StateKey, ThighMinRaw[0], ThighMinRaw[1], ThighMin[0], ThighMin[1], ThighOut[0], ThighOut[1]);
		ThighLogT = 0.f; ThighMin[0] = ThighMin[1] = ThighMinRaw[0] = ThighMinRaw[1] = 1e4f;
	}
}

// (2026-11-24, owner) On the broom both hands hold the handle, the right one near him and the left one in front of it, in the hover and the sprint. In the
// sprint (In.bBroomSprint) the spine leans forward over the broom, BroomSprintLean degrees, the head kept up. The wrists are reached to points along the broom's own
// line (it sits at the hips, pitched In.BroomPitch: see UpdateBroomModel), measured from the hips; mesh frame: +X his left, +Y ahead, Z up.
void FKnightAnimator::BroomHands(FPose& P, const FInput& In, float Dt)
{
	const bool bOn = In.bBroom && StateKey == 71;
	BroomHandW = FMath::FInterpConstantTo(BroomHandW, bOn ? 1.f : 0.f, Dt, 6.f);
	BroomLeanW = FMath::FInterpTo(BroomLeanW, bOn && In.bBroomSprint ? 1.f : 0.f, Dt, 4.f);
	if (BroomHandW <= 0.001f && BroomLeanW <= 0.001f) return;
	if (BroomLeanW > 0.001f)
	{
		const float Lean = JeebTune::V().BroomSprintLean * BroomLeanW;
		TurnInMesh(P, Spine, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Lean * 0.35f)));
		TurnInMesh(P, Spine1, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Lean * 0.35f)));
		TurnInMesh(P, Spine2, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Lean * 0.30f)));
		TurnInMesh(P, Neck, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Lean * 0.45f)));   // (his head stays up to see where he flies)
	}
	if (BroomHandW <= 0.001f) return;
	// (2026-12-02, owner: "he's facing down if traveling down or facing up if traveling up": his whole body turns with the broom about his hips, which the broom
	// pivots at; nose up is a lean back. The hands below are then put on the tilted handle)
	const float Tilt = FMath::Clamp(In.BroomBodyPitch, -60.f, 60.f) * FMath::SmoothStep(0.f, 1.f, BroomHandW);
	if (FMath::Abs(Tilt) > 0.01f) TurnInMesh(P, Hips, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Tilt)));
	const FVector HipAt = BonePos(P, Hips);
	const float Pr = FMath::DegreesToRadians(In.BroomPitch), Cs = FMath::Cos(Pr), Sn = FMath::Sin(Pr);
	auto Wrist = [&](const FString& S)
	{
		TArray<FString> V; S.ParseIntoArray(V, TEXT(","));
		const float D = V.Num() > 0 ? FCString::Atof(*V[0]) : 0.f, Side = V.Num() > 1 ? FCString::Atof(*V[1]) : 0.f, Lift = V.Num() > 2 ? FCString::Atof(*V[2]) : 0.f;
		const float Fwd = 6.f + D * Cs - Lift * Sn, Up = JeebTune::V().BroomSeatUp + D * Sn + Lift * Cs;   // (the broom's pivot is 6 cm ahead of the hips and BroomSeatUp above them)
		return HipAt + FVector(Side, Fwd, Up);
	};
	const int32 Arms[6] = { LArm, LFore, LHand, RArm, RFore, RHand };
	FQuat Was[6];
	for (int32 i = 0; i < 6; ++i) Was[i] = P.Rot[L.Bone[Arms[i]]];
	L.ReachTo(P, LArm, LFore, LHand, Wrist(CVarBroomHandL.GetValueOnGameThread()), FVector(0.6f, -0.3f, -1.f));
	L.ReachTo(P, RArm, RFore, RHand, Wrist(CVarBroomHandR.GetValueOnGameThread()), FVector(-0.6f, -0.3f, -1.f));
	const float W = FMath::SmoothStep(0.f, 1.f, BroomHandW);
	for (int32 i = 0; i < 6; ++i) { FQuat& R = P.Rot[L.Bone[Arms[i]]]; R = FQuat::Slerp(Was[i], R, W); }
	{
		TArray<FString> V; CVarBroomWristL.GetValueOnGameThread().ParseIntoArray(V, TEXT(","));
		const float Ax = V.Num() > 0 ? FCString::Atof(*V[0]) : 0.f, Ay = V.Num() > 1 ? FCString::Atof(*V[1]) : 0.f, Az = V.Num() > 2 ? FCString::Atof(*V[2]) : 0.f;
		const FQuat Q = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Az * W)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Ay * W)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Ax * W));
		if (!Q.Equals(FQuat::Identity, 1e-5f)) TurnInMesh(P, LHand, Q);
	}
}
