#include "NpcBody.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "CoreGlobals.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"

namespace
{
	TAutoConsoleVariable<int32> CVarNpcModels(TEXT("jeeb.Npc.Models"), 1,
		TEXT("Townspeople's bodies: 1 the skinned Meshy characters (/Game/People, Content/Data/People.csv), 0 the old bodies built from simple shapes"));

	// A small CSV table: a header row, # notes, no commas inside cells
	struct FTable
	{
		TMap<FString, int32> Cols;
		TArray<TArray<FString>> Rows;
		bool Load(const TCHAR* Name)
		{
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data") / Name)))
			{
				UE_LOG(LogTemp, Warning, TEXT("JEEBPEOPLE cannot read Content/Data/%s"), Name);
				return false;
			}
			for (FString L : Lines)
			{
				L.TrimStartAndEndInline();
				if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
				TArray<FString> Cells;
				L.ParseIntoArray(Cells, TEXT(","), false);
				for (FString& C : Cells) C.TrimStartAndEndInline();
				if (Cols.Num() == 0) { for (int32 i = 0; i < Cells.Num(); ++i) Cols.Add(Cells[i].ToLower(), i); continue; }
				Rows.Add(Cells);
			}
			return Cols.Num() > 0;
		}
		FString S(const TArray<FString>& Row, const TCHAR* Col) const
		{
			const int32* C = Cols.Find(FString(Col).ToLower());
			return (C && Row.IsValidIndex(*C)) ? Row[*C] : FString();
		}
	};

	TMap<FString, JeebPeople::FModel>& Models()
	{
		static TMap<FString, JeebPeople::FModel> M;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			FTable T;
			if (T.Load(TEXT("People.csv")))
				for (const TArray<FString>& R : T.Rows)
				{
					JeebPeople::FModel Md;
					Md.Name = T.S(R, TEXT("Model"));
					if (Md.Name.IsEmpty()) continue;
					Md.WalkSpeed = FMath::Max(10.f, FCString::Atof(*T.S(R, TEXT("WalkSpeed"))));
					Md.WalkSink = FCString::Atof(*T.S(R, TEXT("WalkSink")));
					Md.GarmentLum = FMath::Max(0.005f, FCString::Atof(*T.S(R, TEXT("GarmentLum"))));
					const FString Y = T.S(R, TEXT("Yaw"));
					if (!Y.IsEmpty()) Md.Yaw = FCString::Atof(*Y);
					M.Add(Md.Name.ToLower(), Md);
				}
		}
		return M;
	}

	struct FWhoRow { FString Key, Model; FLinearColor Tint; float Scale = 1.f; FLinearColor Skin = FLinearColor(0.f, 0.f, 0.f, 0.f); };
	const TArray<FWhoRow>& WhoRows()
	{
		static TArray<FWhoRow> W;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			FTable T;
			if (T.Load(TEXT("PeopleWho.csv")))
				for (const TArray<FString>& R : T.Rows)
				{
					FWhoRow Row;
					Row.Key = T.S(R, TEXT("Who"));
					Row.Model = T.S(R, TEXT("Model"));
					Row.Tint = FLinearColor(-1.f, 0.f, 0.f);
					TArray<FString> P;
					T.S(R, TEXT("Tint")).ParseIntoArrayWS(P);
					if (P.Num() == 3) Row.Tint = FLinearColor(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
					// (2026-11-18) Scale and Skin, both optional
					const FString Sc = T.S(R, TEXT("Scale"));
					if (!Sc.IsEmpty()) Row.Scale = FMath::Clamp(FCString::Atof(*Sc), 0.5f, 2.f);
					TArray<FString> Sk;
					T.S(R, TEXT("Skin")).ParseIntoArrayWS(Sk);
					if (Sk.Num() == 3) Row.Skin = FLinearColor(FCString::Atof(*Sk[0]), FCString::Atof(*Sk[1]), FCString::Atof(*Sk[2]), 1.f);
					if (!Row.Key.IsEmpty()) W.Add(Row);
				}
		}
		return W;
	}
}

namespace JeebPeople
{
	int32 Setting() { return CVarNpcModels.GetValueOnGameThread(); }
	bool Enabled() { return Setting() != 0 && !IsRunningDedicatedServer(); }

	FWho Find(const TArray<FString>& Keys)
	{
		FWho Out;
		for (const FString& K : Keys)
		{
			if (K.IsEmpty()) continue;
			for (const FWhoRow& R : WhoRows())
				if (R.Key.Equals(K, ESearchCase::IgnoreCase)) { Out.Model = R.Model; Out.Tint = R.Tint; Out.Scale = R.Scale; Out.Skin = R.Skin; Out.bFound = true; return Out; }
		}
		return Out;
	}

	const FModel* Model(const FString& Name)
	{
		FModel* M = Models().Find(Name.ToLower());
		if (!M) return nullptr;
		if (!M->bLoaded)
		{
			M->bLoaded = true;
			const FString Base = TEXT("/Game/People/");
			M->Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%sSK_%s.SK_%s"), *Base, *M->Name, *M->Name));
			static const TCHAR* Keys[3] = { TEXT("Idle"), TEXT("Walk"), TEXT("Talk") };
			for (int32 i = 0; i < 3; ++i)
				M->Clips[i] = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%sA_%s_%s.A_%s_%s"), *Base, *M->Name, Keys[i], *M->Name, Keys[i]));
			// Kept alive for the whole run (2026-11-18): this cache outlives worlds, and the garbage collection between the menu
			// world and the game world freed the meshes, so an online client crashed on joining
			if (M->Mesh) M->Mesh->AddToRoot();
			for (int32 i = 0; i < 3; ++i) if (M->Clips[i]) M->Clips[i]->AddToRoot();
			UE_LOG(LogTemp, Log, TEXT("JEEBPEOPLE model %s: mesh %s, clips %d %d %d"), *M->Name, M->Mesh ? TEXT("ok") : TEXT("MISSING"),
				M->Clips[0] != nullptr, M->Clips[1] != nullptr, M->Clips[2] != nullptr);
		}
		return (M->Mesh && M->Clips[0]) ? M : nullptr;
	}
}

// ---- The animator

void UNpcAnimInstance::SetClips(UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Talk, float StartAt)
{
	Clip[0] = Idle; Clip[1] = Walk ? Walk : Idle; Clip[2] = Talk ? Talk : Idle; Clip[3] = Clip[4] = Clip[1];
	Start = StartAt;
	bNewClips = true;
}

void UNpcAnimInstance::SetGaits(UAnimSequence* Crouch, UAnimSequence* Sprint)
{
	if (Crouch) Clip[3] = Crouch;
	if (Sprint) Clip[4] = Sprint;
	bNewClips = true;
}

FAnimInstanceProxy* UNpcAnimInstance::CreateAnimInstanceProxy() { return new FNpcAnimProxy(this); }
void UNpcAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) { delete static_cast<FNpcAnimProxy*>(InProxy); }

void FNpcAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	UNpcAnimInstance* A = CastChecked<UNpcAnimInstance>(InAnimInstance);
	if (A->bNewClips)
	{
		A->bNewClips = false;
		for (int32 i = 0; i < 5; ++i)
		{
			Clip[i] = A->Clip[i];
			Time[i] = Clip[i] ? FMath::Fmod(A->Start, FMath::Max(Clip[i]->GetPlayLength(), 0.01f)) : 0.f;
			Weight[i] = (i == A->Want) ? 1.f : 0.f;
		}
	}
	// Cross-fade toward the wanted clip over 0.3 s, and run every clip that shows
	const float Step = DeltaSeconds / 0.3f;
	for (int32 i = 0; i < 5; ++i)
	{
		Weight[i] = (i == A->Want) ? FMath::Min(1.f, Weight[i] + Step) : FMath::Max(0.f, Weight[i] - Step);
		if (!Clip[i]) continue;
		if (Weight[i] > 0.f || i == A->Want)
		{
			const float Len = FMath::Max(Clip[i]->GetPlayLength(), 0.01f);
			Time[i] = FMath::Fmod(Time[i] + DeltaSeconds * ((i == 1 || i >= 3) ? A->Rate : 1.f), Len);
		}
		else if (i == 2) Time[i] = 0.f;   // (a talk starts from its beginning)
	}
	Head = FMath::FInterpTo(Head, A->Head, DeltaSeconds, 5.f);
	ClubEase = A->ClubEase; HandRefCS = A->HandRefCS; Blow = A->Blow;
	BlowW = FMath::FInterpTo(BlowW, A->Blow > 0.f ? 1.f : 0.f, DeltaSeconds, 30.f);
	if (A->ActClip && A->ActWant > 0.f) { ActClip = A->ActClip; ActTime = A->ActTime; }   // (fading out: the last clip and time stay)
	ActW = FMath::FInterpConstantTo(ActW, A->ActClip ? FMath::Clamp(A->ActWant, 0.f, 1.f) : 0.f, DeltaSeconds, 1.f / 0.15f);
	if (ActW <= 0.f && !A->ActClip) ActClip = nullptr;
	// (JeebFeet: what the game thread saw this frame)
	Rate = A->Rate; Dt = DeltaSeconds;
	VelWorld = A->FeetVel; FeetW = A->FeetW;
	for (int32 s = 0; s < 2; ++s) { Ground[s] = A->FeetGround[s]; GroundN[s] = A->FeetNormal[s]; }
}

// ------------------------------------------------------------------ the troll guard's club blow (2026-11-29)
// Owner: the guards' "lean-and-lunge" (the whole stiff body tipped back, then thrown forward from the feet) looked wrong. Now a real blow
// laid over the idle clip: a slow gather with the club raised high over his right shoulder, the chest coiled back and right and the left
// arm out ahead (the tell, 0.6 s), a fast drop to the hit with the chest crunched forward and turned in behind it, a held moment at the
// bottom (the weight of it), then a slow recovery. Keys in component space: +Y ahead, -X his right, +Z up.
namespace JeebPeople
{
	FBlow GuardBlow(float Phase)
	{
		struct FKey { float Pitch, Twist; FVector UpR, ForeR, Club, UpL, ForeL; };
		static const FKey Wind = { 16.f,  28.f, FVector(-0.30f, -0.15f, 0.94f), FVector(0.05f, -0.55f, 0.83f), FVector(0.05f, -0.75f, -0.66f), FVector(0.35f, 0.70f, -0.35f), FVector(-0.05f, 0.95f, 0.20f) };
		static const FKey Hit  = { -30.f, -22.f, FVector(-0.10f, 0.92f, -0.38f), FVector(0.00f, 0.75f, -0.66f), FVector(0.05f, 0.45f, -0.89f), FVector(0.40f, -0.25f, -0.88f), FVector(0.20f, 0.30f, -0.93f) };
		auto Dir = [](const FVector& A, const FVector& B, float T) { return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(A.GetSafeNormal(), B.GetSafeNormal()), T).RotateVector(A.GetSafeNormal()); };
		FBlow O;
		if (Phase <= 0.f) return O;
		FKey K = Wind;
		if (Phase < 1.f) O.W = FMath::SmoothStep(0.f, 0.85f, Phase);   // (gathered, then a breath at the top)
		else
		{
			const float F = FMath::Clamp((Phase - 1.f) / 0.22f, 0.f, 1.f), E = F * F;   // (slow off the top, fastest at the hit)
			K = { FMath::Lerp(Wind.Pitch, Hit.Pitch, E), FMath::Lerp(Wind.Twist, Hit.Twist, E), Dir(Wind.UpR, Hit.UpR, E), Dir(Wind.ForeR, Hit.ForeR, E), Dir(Wind.Club, Hit.Club, E), Dir(Wind.UpL, Hit.UpL, E), Dir(Wind.ForeL, Hit.ForeL, E) };
			O.W = Phase < 1.55f ? 1.f : 1.f - FMath::SmoothStep(1.55f, 2.f, Phase);   // (held at the bottom, then eased back up)
		}
		O.Pitch = K.Pitch; O.Twist = K.Twist; O.UpR = K.UpR; O.ForeR = K.ForeR; O.Club = K.Club; O.UpL = K.UpL; O.ForeL = K.ForeL;
		return O;
	}
}

static void NpcBlowLayer(FPoseContext& Output, const FVector& ClubEase, const FQuat& HandRefCS, float Blow, float BlowW)
{
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	auto Find = [&](const TCHAR* N) -> FCompactPoseBoneIndex
	{
		const int32 M = BC.GetPoseBoneIndexForBoneName(FName(N));
		return M == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(M));
	};
	auto CS = [&](FCompactPoseBoneIndex B) -> FTransform
	{
		FTransform T = FTransform::Identity;
		for (FCompactPoseBoneIndex b = B; b != INDEX_NONE; b = Output.Pose.GetParentBoneIndex(b)) T = T * Output.Pose[b];
		return T;
	};
	auto Turn = [&](FCompactPoseBoneIndex B, const FQuat& Q)   // (a turn in component space about the bone's own joint)
	{
		if (B == INDEX_NONE) return;
		const FCompactPoseBoneIndex P = Output.Pose.GetParentBoneIndex(B);
		const FQuat Pa = P != INDEX_NONE ? CS(P).GetRotation() : FQuat::Identity;
		FTransform& L = Output.Pose[B];
		L.SetRotation((Pa.Inverse() * Q * Pa * L.GetRotation()).GetNormalized());
	};
	auto Aim = [&](FCompactPoseBoneIndex B, FCompactPoseBoneIndex C, const FVector& Want, float W)   // (the bone turned to point at Want)
	{
		if (B == INDEX_NONE || C == INDEX_NONE || W < 0.001f) return;
		const FVector Now = (CS(C).GetLocation() - CS(B).GetLocation()).GetSafeNormal();
		if (Now.IsNearlyZero()) return;
		Turn(B, FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Now, Want.GetSafeNormal()), W));
	};
	const FCompactPoseBoneIndex Sp1 = Find(TEXT("Spine01")), Sp2 = Find(TEXT("Spine02")), Neck = Find(TEXT("neck"));
	const FCompactPoseBoneIndex RA = Find(TEXT("RightArm")), RF = Find(TEXT("RightForeArm")), RH = Find(TEXT("RightHand"));
	const FCompactPoseBoneIndex LA = Find(TEXT("LeftArm")), LF = Find(TEXT("LeftForeArm")), LH = Find(TEXT("LeftHand"));
	const JeebPeople::FBlow K = JeebPeople::GuardBlow(Blow);
	const float W = K.W * BlowW;
	if (W > 0.001f)
	{
		const FQuat Half = FQuat(FVector::UpVector, FMath::DegreesToRadians(0.5f * K.Twist * W)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(0.5f * K.Pitch * W));
		Turn(Sp1, Half);
		Turn(Sp2, Half);
		if (Neck != INDEX_NONE) Turn(Neck, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-0.6f * K.Pitch * W)) * FQuat(FVector::UpVector, FMath::DegreesToRadians(-0.5f * K.Twist * W)));   // (eyes kept on his man)
		Aim(RA, RF, K.UpR, W); Aim(RF, RH, K.ForeR, W);
		Aim(LA, LF, K.UpL, W); Aim(LF, LH, K.ForeL, W);
	}
	// the club's line: the hand is set so the club (attached to it with a fixed turn, ATrollGuard::BuildBody) lies along it
	if (RH != INDEX_NONE && !ClubEase.IsNearlyZero())
	{
		const FVector Want = W > 0.001f ? FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(ClubEase.GetSafeNormal(), K.Club.GetSafeNormal()), W).RotateVector(ClubEase.GetSafeNormal()) : ClubEase.GetSafeNormal();
		const FQuat HandWant = FQuat::FindBetweenNormals(FVector::UpVector, Want) * HandRefCS;
		const FCompactPoseBoneIndex P = Output.Pose.GetParentBoneIndex(RH);
		const FQuat Pa = P != INDEX_NONE ? CS(P).GetRotation() : FQuat::Identity;
		Output.Pose[RH].SetRotation((Pa.Inverse() * HandWant).GetNormalized());
	}
}

bool FNpcAnimProxy::Evaluate(FPoseContext& Output)
{
	float Sum = 0.f;
	for (int32 i = 0; i < 5; ++i) if (Clip[i]) Sum += Weight[i];
	if (Sum <= KINDA_SMALL_NUMBER) { Output.ResetToRefPose(); return true; }

	TArray<FCompactPose, TInlineAllocator<5>> Poses;
	TArray<FBlendedCurve, TInlineAllocator<5>> Curves;
	TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<5>> Attrs;
	TArray<float, TInlineAllocator<5>> W;
	for (int32 i = 0; i < 5; ++i)
	{
		if (!Clip[i] || Weight[i] <= 0.f) continue;
		FCompactPose& P = Poses.AddDefaulted_GetRef();
		P.SetBoneContainer(&Output.Pose.GetBoneContainer());
		FBlendedCurve& C = Curves.AddDefaulted_GetRef();
		C.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer& At = Attrs.AddDefaulted_GetRef();
		FAnimationPoseData PD(P, C, At);
		Clip[i]->GetAnimationPose(PD, FAnimExtractContext(double(Time[i]), false));
		W.Add(Weight[i] / Sum);
	}
	if (Poses.Num() == 1)
	{
		Output.Pose = Poses[0];
		Output.Curve = Curves[0];
	}
	else
	{
		FAnimationPoseData Out(Output);
		FAnimationRuntime::BlendPosesTogether(Poses, Curves, Attrs, W, Out);
	}

	// (the boss's blows, roar and death: one clip at the owner's time, over the gaits)
	if (ActClip && ActW > 0.001f)
	{
		FCompactPose P; P.SetBoneContainer(&Output.Pose.GetBoneContainer());
		FBlendedCurve C; C.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer At;
		FAnimationPoseData PD(P, C, At);
		ActClip->GetAnimationPose(PD, FAnimExtractContext(double(FMath::Clamp(ActTime, 0.f, ActClip->GetPlayLength())), false));
		if (ActW >= 0.999f) Output.Pose = P;
		else for (FCompactPoseBoneIndex B : Output.Pose.ForEachBoneIndex()) Output.Pose[B].BlendWith(P[B], ActW);
	}

	FeetPass(Output);   // (2026-12-08: the stride warp, the planted-foot lock, the ground under each foot)
	NpcBlowLayer(Output, ClubEase, HandRefCS, Blow, BlowW);   // (the troll guards' club and blow; nothing for other people)

	// The head (60%) and neck (40%) turn toward the player about the body's up axis
	if (FMath::Abs(Head) > 0.5f)
	{
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		const int32 NeckM = BC.GetPoseBoneIndexForBoneName(TEXT("neck")), HeadM = BC.GetPoseBoneIndexForBoneName(TEXT("Head"));
		if (NeckM != INDEX_NONE && HeadM != INDEX_NONE)
		{
			const FCompactPoseBoneIndex Neck = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(NeckM)), HeadB = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(HeadM));
			if (Neck != INDEX_NONE && HeadB != INDEX_NONE)
			{
				FCSPose<FCompactPose> CS;
				CS.InitPose(Output.Pose);
				const FCompactPoseBoneIndex NeckParent = Output.Pose.GetParentBoneIndex(Neck);
				const FQuat ParentQ = NeckParent != INDEX_NONE ? CS.GetComponentSpaceTransform(NeckParent).GetRotation() : FQuat::Identity;
				const float Rad = FMath::DegreesToRadians(Head);
				const FQuat QN(FVector::UpVector, Rad * 0.4f), QH(FVector::UpVector, Rad * 0.6f);
				FTransform& NL = Output.Pose[Neck];
				NL.SetRotation((ParentQ.Inverse() * QN * ParentQ * NL.GetRotation()).GetNormalized());
				const FQuat NeckQ = QN * CS.GetComponentSpaceTransform(Neck).GetRotation();   // (the neck's new turn)
				FTransform& HL = Output.Pose[HeadB];
				HL.SetRotation((NeckQ.Inverse() * QH * NeckQ * HL.GetRotation()).GetNormalized());
			}
		}
	}
	return true;
}

// ------------------------------------------------------------------ JeebFeet: feet that stay on the ground (2026-12-08, agent creatures)
// Owner: "make it look AAA and more natural". Foot slide kept coming back (Grubnik 49%, the troll guards' run 47%, the goblin dash 37-40%), and
// each round retuned play rates by eye. Now it is fixed at the source, for every body this animator plays (townsfolk, goblins, troll guards,
// Grubnik, the cave troll):
//   1. each clip's planted-foot speed and per-frame foot contact are measured from the clip itself, once (log JEEBGAITCLIP), so rates come
//      from numbers, not guesses; UNpcAnimInstance::Move picks the walk or the run by speed and times it by them;
//   2. the stride warp: whatever the rate, each foot's reach ahead of and behind its hip is scaled along the clip's own forward line by the
//      body's real speed over what the clip covers at that rate, so one cycle covers the ground it should;
//   3. the planted-foot lock: while a foot is in contact (the clips' own contact curves, mixed like the pose) it is pinned in the world and the
//      leg reaches for it; at lift-off what is left of the pin is eased out over the first part of the swing, so a foot never snaps;
//   4. the ground under each foot (traced on the game thread against the world's static geometry): the hips drop for the lower foot and each
//      foot stands on its own ground, tipped to its slope (stairs, slopes, roots).
// Looks only, each machine its own (bodies are never made on a dedicated server; nothing here is replicated). jeeb.Npc.Feet (bits; 0 = the
// legs as before), jeeb.Npc.FeetRange (metres from the camera).
namespace
{
	TAutoConsoleVariable<int32> CVarNpcFeet(TEXT("jeeb.Npc.Feet"), 15,
		TEXT("People's and creatures' feet (looks only): bits 1 stride warp, 2 planted-foot lock, 4 ground under each foot, 8 legs picked and timed by each clip's measured speed. 15 all; 0 as before 2026-12-08."), ECVF_Default);
	TAutoConsoleVariable<float> CVarNpcFeetRange(TEXT("jeeb.Npc.FeetRange"), 40.f,
		TEXT("Metres from the camera within which people's and creatures' feet are placed (jeeb.Npc.Feet); eased out over the last fifth."), ECVF_Default);
}

struct FNpcClipFeet
{
	bool bOk = false;
	int32 N = 0;
	float Len = 0.f, Speed = -1.f, Leg = 0.f;
	FVector Fwd = FVector(0.f, 1.f, 0.f);
	TArray<FVector> P[2];
	TArray<uint8> C[2];
	TArray<uint8> CT[2];   // (the ball of the foot, LeftToeBase: still down after the heel has lifted)
	TArray<float> SW[2];   // (how far through its swing the foot is, 0 lift-off to 1 touch-down; -1 while down)
	float Lo[2] = { 0.f, 0.f };   // (the ankle's lowest in the clip)
	int32 Frame(float T) const { return N > 0 ? FMath::Clamp(FMath::FloorToInt(T / FMath::Max(Len, 0.001f) * N), 0, N - 1) : 0; }
};

namespace
{
	FCriticalSection GFeetLock;
	TMap<TPair<const UAnimSequence*, const UObject*>, TSharedPtr<FNpcClipFeet, ESPMode::ThreadSafe>> GFeetMap;
#if !UE_BUILD_SHIPPING
	// (the gait lab, -GaitLab: which feet are pinned now, per body, for the slide log to tell a pinned foot's slide from a free one's)
	FCriticalSection GFeetDbgLock;
	struct FFeetDbg { uint8 Fl = 0; float Miss[2] = { 0.f, 0.f }; FVector Pin[2]; int32 Locks = 0, Reach = 0; float W = 0.f; };
	TMap<const USkeletalMeshComponent*, FFeetDbg> GFeetDbg;
	bool FeetDbgOn() { static const bool b = FCString::Strifind(FCommandLine::Get(), TEXT("-GaitLab")) != nullptr; return b; }
#endif

	FCompactPoseBoneIndex PoseBone(const FBoneContainer& BC, const TCHAR* N)
	{
		const int32 M = BC.GetPoseBoneIndexForBoneName(FName(N));
		return M == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(M));
	}
	FTransform PoseCS(const FCompactPose& P, FCompactPoseBoneIndex B)
	{
		FTransform T = FTransform::Identity;
		for (FCompactPoseBoneIndex b = B; b != INDEX_NONE; b = P.GetParentBoneIndex(b)) T = T * P[b];
		return T;
	}
	void PoseTurn(FCompactPose& P, FCompactPoseBoneIndex B, const FQuat& Q)   // (a turn in component space about the bone's own joint)
	{
		if (B == INDEX_NONE) return;
		const FCompactPoseBoneIndex Pa = P.GetParentBoneIndex(B);
		const FQuat PaQ = Pa != INDEX_NONE ? PoseCS(P, Pa).GetRotation() : FQuat::Identity;
		P[B].SetRotation((PaQ.Inverse() * Q * PaQ * P[B].GetRotation()).GetNormalized());
	}
	// the knee bends until the foot is as far from the hip joint as the goal, then the thigh aims it there (the knee stays in its own plane)
	void PoseReach(FCompactPose& P, FCompactPoseBoneIndex Up, FCompactPoseBoneIndex Knee, FCompactPoseBoneIndex Foot, const FVector& Goal)
	{
		const FVector A = PoseCS(P, Up).GetLocation(), B = PoseCS(P, Knee).GetLocation(), C = PoseCS(P, Foot).GetLocation();
		const float La = float(FVector::Dist(A, B)), Lb = float(FVector::Dist(B, C));
		if (La < 0.01f || Lb < 0.01f) return;
		const float D = FMath::Clamp(float(FVector::Dist(A, Goal)), FMath::Abs(La - Lb) + 0.1f, La + Lb - 0.05f);
		const float Now = FMath::Acos(FMath::Clamp(float(FVector::DotProduct((A - B).GetSafeNormal(), (C - B).GetSafeNormal())), -1.f, 1.f));
		const float Then = FMath::Acos(FMath::Clamp((La * La + Lb * Lb - D * D) / (2.f * La * Lb), -1.f, 1.f));
		FVector Axis = FVector::CrossProduct(A - B, C - B);
		if (Axis.Normalize()) PoseTurn(P, Knee, FQuat(Axis, Then - Now));
		const FVector C2 = PoseCS(P, Foot).GetLocation();
		PoseTurn(P, Up, FQuat::FindBetweenNormals((C2 - A).GetSafeNormal(), (Goal - A).GetSafeNormal()));
	}

	// Measured once per clip and body, by whichever thread first plays it: the feet sampled 60 times a second through the clip; a foot is in
	// contact within 15% of its lift (at most 5% of the leg) of its lowest; the planted speed is the median ground speed inside contacts
	TSharedPtr<FNpcClipFeet, ESPMode::ThreadSafe> ClipFeet(const UAnimSequence* Clip, const FPoseContext& Like)
	{
		if (!Clip) return nullptr;
		const FBoneContainer& BC = Like.Pose.GetBoneContainer();
		const TPair<const UAnimSequence*, const UObject*> Key(Clip, BC.GetAsset());
		FScopeLock Lock(&GFeetLock);
		if (const TSharedPtr<FNpcClipFeet, ESPMode::ThreadSafe>* Had = GFeetMap.Find(Key)) return *Had;
		TSharedPtr<FNpcClipFeet, ESPMode::ThreadSafe> F = MakeShared<FNpcClipFeet, ESPMode::ThreadSafe>();
		GFeetMap.Add(Key, F);
		const FCompactPoseBoneIndex Ft[2] = { PoseBone(BC, TEXT("LeftFoot")), PoseBone(BC, TEXT("RightFoot")) };
		const FCompactPoseBoneIndex Up = PoseBone(BC, TEXT("LeftUpLeg")), Kn = PoseBone(BC, TEXT("LeftLeg"));
		const FCompactPoseBoneIndex Tb[2] = { PoseBone(BC, TEXT("LeftToeBase")), PoseBone(BC, TEXT("RightToeBase")) };
		TArray<float> TZ[2];
		if (Ft[0] == INDEX_NONE || Ft[1] == INDEX_NONE || Up == INDEX_NONE || Kn == INDEX_NONE) return F;
		F->Len = FMath::Max(Clip->GetPlayLength(), 0.01f);
		F->N = FMath::Clamp(FMath::RoundToInt(F->Len * 60.f), 16, 240);
		FCompactPose P; P.SetBoneContainer(&BC);
		FBlendedCurve Cv; Cv.InitFrom(Like.Curve);
		UE::Anim::FStackAttributeContainer At;
		for (int32 s = 0; s < F->N; ++s)
		{
			FAnimationPoseData PD(P, Cv, At);
			Clip->GetAnimationPose(PD, FAnimExtractContext(double(F->Len * s / F->N), false));
			for (int32 i = 0; i < 2; ++i) { F->P[i].Add(PoseCS(P, Ft[i]).GetLocation()); TZ[i].Add(Tb[i] != INDEX_NONE ? float(PoseCS(P, Tb[i]).GetLocation().Z) : 1e6f); }
			if (s == 0) F->Leg = float(FVector::Dist(PoseCS(P, Up).GetLocation(), PoseCS(P, Kn).GetLocation()) + FVector::Dist(PoseCS(P, Kn).GetLocation(), F->P[0][0]));
		}
		const float Step = F->Len / F->N;
		TArray<float> Sp; FVector Sum = FVector::ZeroVector;
		float Share[2] = { 0.f, 0.f };
		for (int32 i = 0; i < 2; ++i)
		{
			float Lo = 1e9f, Hi = -1e9f;
			for (const FVector& V : F->P[i]) { Lo = FMath::Min(Lo, float(V.Z)); Hi = FMath::Max(Hi, float(V.Z)); }
			const float Tol = FMath::Clamp(0.15f * (Hi - Lo), 1.5f, FMath::Max(1.5f, 0.05f * F->Leg));
			for (int32 s = 0; s < F->N; ++s) { F->C[i].Add(F->P[i][s].Z <= Lo + Tol ? 1 : 0); Share[i] += F->C[i][s]; }
			float TLo = 1e9f; for (float Z : TZ[i]) TLo = FMath::Min(TLo, Z);
			for (int32 s = 0; s < F->N; ++s) F->CT[i].Add(TZ[i][s] <= TLo + Tol ? 1 : 0);
			Share[i] /= F->N;
			for (int32 s = 0; s < F->N; ++s)
			{
				const int32 n = (s + 1) % F->N, p = (s + F->N - 1) % F->N;
				if (!F->C[i][s] || !F->C[i][n] || !F->C[i][p]) continue;   // (inside a contact, not its touch-down or lift-off frame)
				const FVector D = (F->P[i][n] - F->P[i][s]) / Step;
				Sp.Add(float(FVector2D(D.X, D.Y).Size())); Sum += FVector(D.X, D.Y, 0.f);
			}
		}
		if (Sp.Num() >= 4)
		{
			Sp.Sort();
			F->Speed = Sp[Sp.Num() / 2];
			F->Fwd = (-Sum).GetSafeNormal2D();   // (an in-place clip: the planted foot goes back under the body)
			if (F->Fwd.IsNearlyZero()) F->Fwd = FVector(0.f, 1.f, 0.f);
			F->bOk = F->Speed > 2.f && Share[0] > 0.05f && Share[1] > 0.05f && Share[0] < 0.95f && Share[1] < 0.95f;
			// the swing: how far through it each foot is, for the lift below (a squashed clip's foot skims the ground through it)
			for (int32 i = 0; i < 2; ++i)
			{
				F->Lo[i] = 1e9f; for (const FVector& V : F->P[i]) F->Lo[i] = FMath::Min(F->Lo[i], float(V.Z));
				F->SW[i].Init(-1.f, F->N);
				for (int32 s = 0; s < F->N; ++s)
				{
					if (F->C[i][s] || F->CT[i][s]) continue;
					int32 k = 1, m = 1;
					while (k < F->N && !(F->C[i][(s - k + F->N) % F->N] || F->CT[i][(s - k + F->N) % F->N])) ++k;
					while (m < F->N && !(F->C[i][(s + m) % F->N] || F->CT[i][(s + m) % F->N])) ++m;
					if (k < F->N) F->SW[i][s] = float(k) / float(k + m);
				}
			}
			// (2026-12-08, tried and dropped: also counting the foot as down while it is low and going back at about the clip's pace
			// pinned it longer but raised every goblin gait's slide by 5-7 points; the touch is judged by height alone)
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBGAITCLIP %s on %s: %.2f s, planted foot %.1f cm/s at rate 1 (mesh units), contact L %.0f%% R %.0f%%, ahead %.2f %.2f, leg %.0f%s"),
			*Clip->GetName(), BC.GetAsset() ? *BC.GetAsset()->GetName() : TEXT("?"), F->Len, F->Speed, 100.f * Share[0], 100.f * Share[1], F->Fwd.X, F->Fwd.Y, F->Leg,
			F->bOk ? TEXT("") : TEXT(" (no stepping: not used for timing)"));
		return F;
	}
}

namespace JeebFeet
{
	bool On(int32 Bit) { return (CVarNpcFeet.GetValueOnAnyThread() & Bit) != 0; }
	float Speed(const UAnimSequence* Clip, const UObject* MeshAsset)
	{
		FScopeLock Lock(&GFeetLock);
		const TSharedPtr<FNpcClipFeet, ESPMode::ThreadSafe>* F = GFeetMap.Find(TPair<const UAnimSequence*, const UObject*>(Clip, MeshAsset));
		return (F && (*F)->bOk) ? (*F)->Speed : -1.f;
	}
}

float UNpcAnimInstance::ClipSpeed(int32 Slot, float Fallback) const
{
	const USkeletalMeshComponent* M = GetSkelMeshComponent();
	if (!M || Slot < 0 || Slot > 4 || !Clip[Slot]) return Fallback;
	const float S = JeebFeet::Speed(Clip[Slot], M->GetSkeletalMeshAsset());
	return S > 0.f ? S * FMath::Abs(float(M->GetComponentScale().Z)) : Fallback;
}

float UNpcAnimInstance::Move(float Speed, bool bLow, float MaxRate, float HeadYaw, float RunFrom)
{
	const USkeletalMeshComponent* M = GetSkelMeshComponent();
	const float Sc = M ? FMath::Abs(float(M->GetComponentScale().Z)) : 1.f;
	if (bLow)
	{
		const float R = Speed > 20.f ? FMath::Clamp(Speed / FMath::Max(ClipSpeed(3, 80.f * Sc), 1.f), 0.3f, MaxRate) : 0.f;   // (still: held crouched)
		Drive(3, R, HeadYaw);
		return R;
	}
	if (Speed <= 20.f) { Drive(0, 1.f, HeadYaw); return 0.f; }
	const float WS = FMath::Max(ClipSpeed(1, 100.f * Sc), 1.f);
	const float RS = (Clip[4] && Clip[4] != Clip[1]) ? ClipSpeed(4, -1.f) : -1.f;
	if (RS <= 0.f) MoveGait = 1;
	else if (RunFrom > 0.f) MoveGait = Speed > (MoveGait == 4 ? 0.9f * RunFrom : RunFrom) ? 4 : 1;
	else
	{
		// whichever clip plays nearer its own pace (|log rate|), changing only when the other is clearly nearer
		const float CW = FMath::Abs(FMath::Loge(Speed / WS)), CR = FMath::Abs(FMath::Loge(Speed / RS));
		if (MoveGait == 4 ? CW + 0.15f < CR : CR + 0.15f < CW) MoveGait = MoveGait == 4 ? 1 : 4;
	}
	const float R = FMath::Clamp(Speed / (MoveGait == 4 ? RS : WS), 0.4f, MaxRate);
	Drive(MoveGait, R, HeadYaw);
	return R;
}

void UNpcAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	USkeletalMeshComponent* M = GetSkelMeshComponent();
	UWorld* W = GetWorld();
	if (!M || !W || DeltaSeconds <= 0.f) return;
	// the body's own ground speed (whatever moves it: the server's steps, a client's glide)
	const FVector Loc = M->GetComponentLocation();
	if (bFeetPrev)
	{
		FVector V = (Loc - FeetPrevLoc) / DeltaSeconds; V.Z = 0.f;
		if (V.SizeSquared() > FMath::Square(4000.f)) V = FeetVel;   // (a teleport)
		FeetVel = FMath::VInterpTo(FeetVel, V, DeltaSeconds, 12.f);
	}
	FeetPrevLoc = Loc; bFeetPrev = true;
	// near the camera only (a local look: the first player controller's camera, null-checked)
	float Show = 0.f;
	if (CVarNpcFeet.GetValueOnGameThread() != 0 && W->GetNetMode() != NM_DedicatedServer && M->WasRecentlyRendered(0.3f))
	{
		Show = 1.f;
		const float Range = FMath::Max(CVarNpcFeetRange.GetValueOnGameThread(), 1.f) * 100.f;
		if (const APlayerController* PC = W->GetFirstPlayerController())
			if (PC->PlayerCameraManager) Show = 1.f - FMath::SmoothStep(0.8f * Range, Range, float(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Loc)));
	}
	FeetW = FMath::FInterpConstantTo(FeetW, Show, DeltaSeconds, 2.f);
	// the ground under each foot against the ground under the body (three short traces down)
	float G[2] = { 0.f, 0.f };
	FVector N[2] = { FVector::UpVector, FVector::UpVector };
	if (FeetW > 0.f && JeebFeet::On(4))
	{
		if (FeetBone[0].IsNone())
		{
			FeetBone[0] = M->GetBoneIndex(TEXT("LeftFoot")) != INDEX_NONE ? FName(TEXT("LeftFoot")) : FName(TEXT("-"));
			FeetBone[1] = M->GetBoneIndex(TEXT("RightFoot")) != INDEX_NONE ? FName(TEXT("RightFoot")) : FName(TEXT("-"));
		}
		const float Sc = FMath::Abs(float(M->GetComponentScale().Z));
		FCollisionQueryParams Q(SCENE_QUERY_STAT(NpcFeet), false, M->GetOwner());
		const FCollisionObjectQueryParams Obj(ECC_WorldStatic);
		auto Down = [&](const FVector& At, FHitResult& Hit) { return W->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Loc.Z + 70.f * Sc), FVector(At.X, At.Y, Loc.Z - 90.f * Sc), Obj, Q); };
		FHitResult HC;
		const float GC = Down(Loc, HC) ? float(HC.ImpactPoint.Z) : float(Loc.Z);
		for (int32 s = 0; s < 2; ++s)
		{
			if (FeetBone[s] == FName(TEXT("-"))) continue;
			FHitResult H;
			if (Down(M->GetBoneLocation(FeetBone[s]), H) && H.ImpactNormal.Z > 0.5f) { G[s] = FMath::Clamp(float(H.ImpactPoint.Z) - GC, -60.f * Sc, 60.f * Sc); N[s] = H.ImpactNormal; }
		}
	}
	for (int32 s = 0; s < 2; ++s)
	{
		FeetGround[s] = FMath::FInterpTo(FeetGround[s], G[s], DeltaSeconds, 16.f);
		FeetNormal[s] = FMath::VInterpTo(FeetNormal[s], N[s], DeltaSeconds, 12.f).GetSafeNormal();
		if (FeetNormal[s].IsNearlyZero()) FeetNormal[s] = FVector::UpVector;
	}
}

void FNpcAnimProxy::FeetPass(FPoseContext& Output)
{
	const int32 Bits = CVarNpcFeet.GetValueOnAnyThread();
	auto Reset = [this]() { bLock[0] = bLock[1] = false; LiftT[0] = LiftT[1] = 9.f; HipOff = ReachDrop = 0.f; WarpNow = 1.f; };
	if (Bits == 0 || FeetW <= 0.001f || Dt <= 0.f) { Reset(); return; }
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	const FCompactPoseBoneIndex Up[2] = { PoseBone(BC, TEXT("LeftUpLeg")), PoseBone(BC, TEXT("RightUpLeg")) };
	const FCompactPoseBoneIndex Kn[2] = { PoseBone(BC, TEXT("LeftLeg")), PoseBone(BC, TEXT("RightLeg")) };
	const FCompactPoseBoneIndex Ft[2] = { PoseBone(BC, TEXT("LeftFoot")), PoseBone(BC, TEXT("RightFoot")) };
	const FCompactPoseBoneIndex Hips = PoseBone(BC, TEXT("Hips"));
	for (int32 s = 0; s < 2; ++s) if (Up[s] == INDEX_NONE || Kn[s] == INDEX_NONE || Ft[s] == INDEX_NONE) { Reset(); return; }
	// the moving clips' measured feet, mixed like the pose
	float Sum = 0.f;
	for (int32 k = 0; k < 5; ++k) if (Clip[k]) Sum += Weight[k];
	float MW = 0.f, CSp = 0.f, Con[2] = { 0.f, 0.f }, ConT[2] = { 0.f, 0.f }, CycleT = 0.f, Leg = 0.f, Arc[2] = { 0.f, 0.f }, LoC[2] = { 0.f, 0.f };
	FVector Fwd = FVector::ZeroVector;
	for (int32 k : { 1, 3, 4 })
	{
		if (FeetClip[k] != Clip[k]) { FeetClip[k] = Clip[k]; FeetData[k] = Clip[k] ? ClipFeet(Clip[k], Output) : nullptr; }
		if (!Clip[k] || Weight[k] <= 0.f || !FeetData[k].IsValid() || !FeetData[k]->bOk) continue;
		const FNpcClipFeet& C = *FeetData[k];
		const float W = Weight[k];
		const int32 f = C.Frame(Time[k]);
		MW += W; CSp += W * C.Speed * Rate; Con[0] += W * C.C[0][f]; Con[1] += W * C.C[1][f]; ConT[0] += W * C.CT[0][f]; ConT[1] += W * C.CT[1][f]; CycleT += W * C.Len; Fwd += W * C.Fwd;
		for (int32 i = 0; i < 2; ++i) { Arc[i] += W * (C.SW[i][f] >= 0.f ? FMath::Sin(PI * C.SW[i][f]) : 0.f); LoC[i] += W * C.Lo[i]; }
		Leg = FMath::Max(Leg, C.Leg);
	}
	if (MW > 0.f) { CSp /= MW; Con[0] /= MW; Con[1] /= MW; ConT[0] /= MW; ConT[1] /= MW; CycleT /= MW; for (int32 i = 0; i < 2; ++i) { Arc[i] /= MW; LoC[i] /= MW; } }
	MW = Sum > 0.f ? MW / Sum : 0.f;
	MW *= 1.f - ActW;   // (a boss's blow or roar plays over the legs: no stepping)
	Fwd = Fwd.GetSafeNormal2D();
	const FTransform CompT = GetComponentTransform();
	const float Sc = FMath::Max(FMath::Abs(float(CompT.GetScale3D().Z)), 0.01f);
	FVector VC = CompT.InverseTransformVector(VelWorld); VC.Z = 0.f;
	const float SpeedC = float(VC.Size());

	FVector UpP[2], FtP[2], Goal[2], ToeV[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FQuat FtQ[2];
	const FCompactPoseBoneIndex Tb[2] = { PoseBone(BC, TEXT("LeftToeBase")), PoseBone(BC, TEXT("RightToeBase")) };
	for (int32 s = 0; s < 2; ++s)
	{
		UpP[s] = PoseCS(Output.Pose, Up[s]).GetLocation();
		if (Tb[s] == INDEX_NONE) ConT[s] = 0.f;
		const FTransform T = PoseCS(Output.Pose, Ft[s]);
		FtP[s] = T.GetLocation(); FtQ[s] = T.GetRotation();
		if (Tb[s] != INDEX_NONE) ToeV[s] = PoseCS(Output.Pose, Tb[s]).GetLocation() - FtP[s];   // (ball of the foot from the ankle, as the clip turns the foot)
	}
	if (Leg <= 0.f) Leg = float(FVector::Dist(UpP[0], PoseCS(Output.Pose, Kn[0]).GetLocation()) + FVector::Dist(PoseCS(Output.Pose, Kn[0]).GetLocation(), FtP[0]));
	Leg = FMath::Max(Leg, 1.f);
	const float LowZ = FMath::Min(float(FtP[0].Z), float(FtP[1].Z));

	// 1. the stride warp: one cycle covers what the body really travels
	float WantWarp = 1.f;
	if ((Bits & 1) && MW > 0.05f && CSp > 5.f && !Fwd.IsNearlyZero())
		WantWarp = FMath::Lerp(1.f, FMath::Clamp(float(FVector::DotProduct(VC, Fwd)) / CSp, 0.6f, 1.8f), FMath::Clamp(MW, 0.f, 1.f));
	WarpNow = FMath::FInterpTo(WarpNow, WantWarp, Dt, 10.f);
	for (int32 s = 0; s < 2; ++s)
	{
		const FVector Rel = FtP[s] - UpP[s];
		const float Along = float(FVector::DotProduct(FVector(Rel.X, Rel.Y, 0.f), Fwd));
		const float StretchW = WarpNow > 1.f ? 1.f - FMath::SmoothStep(0.08f * Leg, 0.25f * Leg, float(FtP[s].Z) - LowZ) : 1.f;   // (a foot kicked up high behind is not pushed further back)
		Goal[s] = FtP[s] + Fwd * Along * (WarpNow - 1.f) * StretchW;
	}

	// 2. the planted-foot lock
	int32 DbgLocks = 0, DbgReach = 0;   // (gait lab log: new pins and reach let-gos this pass)
	const bool bCanLock = (Bits & 2) && MW > 0.5f && SpeedC > 10.f && Rate > 0.05f;
	const float SwingT = 0.3f * FMath::Max(CycleT, 0.2f) / FMath::Max(Rate, 0.2f);
	// standing (idle, talking): both feet stay where they stand while the body turns on the spot; when one has been twisted out of place by
	// more than 6% of the leg it takes a short step back under the body (0.3 s, lifted a little), one foot at a time (no more gliding round)
	const bool bIdle = (Bits & 2) && MW < 0.15f && SpeedC < 10.f && ActW < 0.5f;
	// the foot's heading (ankle to ball, in the world) is held while it is pinned, so it no longer turns on its planted heel as the clip
	// twists it (2026-12-08, gait lab: the troll run's pinned ankle moved 13 cm/s but its toe 129), and eased back to the clip's after it lifts
	float Dy[2] = { 0.f, 0.f }, YawNow[2] = { 0.f, 0.f };
	bool bYaw[2] = { false, false };
	for (int32 s = 0; s < 2; ++s)
	{
		const FVector Tw = CompT.TransformVectorNoScale(ToeV[s]);
		bYaw[s] = (Bits & 2) && Tb[s] != INDEX_NONE && Tw.Size() > 0.01f && FVector2D(Tw.X, Tw.Y).Size() > 0.5f * Tw.Size();
		if (!bYaw[s]) continue;
		YawNow[s] = FMath::Atan2(float(Tw.Y), float(Tw.X));
		if (bLock[s]) Dy[s] = LockYaw[s] < 100.f ? FMath::FindDeltaAngleRadians(YawNow[s], LockYaw[s]) : 0.f;
		else { const float T = bIdle ? 0.3f : SwingT; Dy[s] = LiftT[s] < T ? YawOff[s] * (1.f - FMath::SmoothStep(0.f, 1.f, LiftT[s] / T)) : 0.f; }
		Dy[s] = FMath::Clamp(Dy[s], -1.2f, 1.2f);
		const FQuat DQ(FVector::UpVector, Dy[s]);
		ToeV[s] = DQ.RotateVector(ToeV[s]); FtQ[s] = (DQ * FtQ[s]).GetNormalized();
	}
	auto PinYaw = [&](int32 s) { LockYaw[s] = bYaw[s] ? YawNow[s] + Dy[s] : 1e9f; };
	auto FreeYaw = [&](int32 s) { YawOff[s] = Dy[s]; };	if (bIdle)
	{
		constexpr float StepT = 0.3f;
		float Pull[2] = { 0.f, 0.f };
		FVector G[2] = { Goal[0], Goal[1] };
		for (int32 s = 0; s < 2; ++s)
		{
			if (!bLock[s] && LiftT[s] >= StepT) { LockAt[s] = CompT.TransformPosition(Goal[s]); bLock[s] = true; bToe[s] = false; PinYaw(s); }
			if (bLock[s] && bToe[s]) { LockAt[s] = CompT.TransformPosition(CompT.InverseTransformPosition(LockAt[s]) - ToeV[s]); bToe[s] = false; }   // (stopped on the ball of a foot: the pin back to its ankle)
			if (bLock[s]) { G[s] = CompT.InverseTransformPosition(LockAt[s]); G[s].Z = Goal[s].Z; Pull[s] = FMath::Max(float(FVector::Dist2D(G[s], Goal[s])), 0.06f * Leg * FMath::Abs(Dy[s]) / 0.5f); }   // (or turned 30 degrees from the body's way)
		}
		const int32 Far = Pull[0] >= Pull[1] ? 0 : 1;
		if (bLock[0] && bLock[1] && Pull[Far] > 0.06f * Leg) { bLock[Far] = false; LiftOff[Far] = G[Far] - Goal[Far]; LiftOff[Far].Z = 0.f; LiftT[Far] = 0.f; FreeYaw(Far); }
		for (int32 s = 0; s < 2; ++s)
		{
			if (bLock[s]) { Goal[s] = G[s]; continue; }
			LiftT[s] = FMath::Min(LiftT[s] + Dt, 9.f);
			const float U = FMath::Clamp(LiftT[s] / StepT, 0.f, 1.f);
			Goal[s] += LiftOff[s] * (1.f - FMath::SmoothStep(0.f, 1.f, U));
			Goal[s].Z += 0.06f * Leg * FMath::Sin(PI * U) * FMath::Clamp(LiftOff[s].Size() / (0.06f * Leg), 0.f, 1.f);
		}
	}
	else for (int32 s = 0; s < 2; ++s)
	{
		// the pin is the ball of the foot whenever it is down (the foot rolls over it as the heel lifts), the ankle only while the heel alone is
		// down (2026-12-08: the ankle pinned through a flat foot left the toe, the lowest point, sliding 60-130 cm/s as the foot pitched)
		const bool bBall = ConT[s] > 0.5f, bHeel = !bBall && Con[s] > 0.5f;
		if (!bHeel && !bBall) bSpent[s] = false;   // (a foot let go for reach stays free until its next touch-down: no pin, let go, pin again every frame)
		if (bCanLock && (bHeel || bBall) && !bSpent[s])
		{
			const FVector PinV = bBall ? ToeV[s] : FVector::ZeroVector;
			if (!bLock[s])   // (touch-down: pinned where it is shown, with whatever of the last lift-off is still being eased out: no jump)
			{
				const float A = LiftT[s] < SwingT ? 1.f - FMath::SmoothStep(0.f, 1.f, LiftT[s] / SwingT) : 0.f;
				const FVector Carry = LiftOff[s] * A;
				LockAt[s] = CompT.TransformPosition(Goal[s] + Carry + PinV);
				// (the pin holds that leftover now: it is not eased out again, and the reach allows for it. 2026-12-08: measured in the gait lab, a
				// leftover already past the reach let the foot go at once, carried it into the next pin, and so on every frame: the foot skated)
				PinSlack[s] = float(FVector2D(Carry.X, Carry.Y).Size()); LiftOff[s] = FVector::ZeroVector; LiftT[s] = 9.f;
				bLock[s] = true; bToe[s] = bBall; ++DbgLocks; PinYaw(s);
			}
			else if (bToe[s] != bBall)   // (heel to ball or back: the new pin where it is now, so the foot does not move)
			{
				const FVector Was = CompT.InverseTransformPosition(LockAt[s]) - (bToe[s] ? ToeV[s] : FVector::ZeroVector);
				LockAt[s] = CompT.TransformPosition(Was + PinV);
				bToe[s] = bBall;
			}
			FVector G = CompT.InverseTransformPosition(LockAt[s]) - PinV; G.Z = Goal[s].Z;
			if (FVector::Dist2D(G, Goal[s]) > 0.3f * Leg + PinSlack[s]) { ++DbgReach; bSpent[s] = true; bLock[s] = false; LiftOff[s] = G - Goal[s]; LiftOff[s].Z = 0.f; LiftT[s] = 0.f; FreeYaw(s); }   // (out of reach: let go, eased out)
			else Goal[s] = G;
		}
		else if (bLock[s])
		{
			FVector G = CompT.InverseTransformPosition(LockAt[s]) - (bToe[s] ? ToeV[s] : FVector::ZeroVector);
			LiftOff[s] = G - Goal[s]; LiftOff[s].Z = 0.f; LiftT[s] = 0.f; bLock[s] = false; FreeYaw(s);
		}
		if (!bLock[s])
		{
			LiftT[s] = FMath::Min(LiftT[s] + Dt, 9.f);
			if (LiftT[s] < SwingT) Goal[s] += LiftOff[s] * (1.f - FMath::SmoothStep(0.f, 1.f, LiftT[s] / SwingT));
			// a swinging foot clears the ground by at least a tenth of the leg at mid-swing (squashed walk clips skim along it, which reads as skating)
			if ((Bits & 2) && MW > 0.f && Arc[s] > 0.f) Goal[s].Z = FMath::Max(float(Goal[s].Z), float(Goal[s].Z) + (LoC[s] + 0.1f * Leg * Arc[s] - float(Goal[s].Z)) * FMath::Clamp(MW, 0.f, 1.f));
		}
	}

	// 3. the ground under each foot: the hips drop for the lower one (and for a long planted stride), each foot onto its own ground
	float Gd[2] = { 0.f, 0.f };
	FVector Nc[2] = { FVector::UpVector, FVector::UpVector };
	if (Bits & 4)
		for (int32 s = 0; s < 2; ++s)
		{
			Gd[s] = FMath::Clamp(Ground[s] / Sc, -0.45f * Leg, 0.45f * Leg);
			Nc[s] = CompT.InverseTransformVectorNoScale(GroundN[s]).GetSafeNormal();
			if (Nc[s].IsNearlyZero()) Nc[s] = FVector::UpVector;
			Goal[s].Z += Gd[s];
		}
	const float HipWant = FMath::Clamp(FMath::Min(Gd[0], Gd[1]), -0.4f * Leg, 0.15f * Leg);
	float Need = 0.f;
	for (int32 s = 0; s < 2; ++s)
		if (bLock[s] || float(FtP[s].Z) - LowZ < 0.05f * Leg)
		{
			const FVector D = Goal[s] - (UpP[s] + FVector(0.f, 0.f, HipWant));
			const float H = float(FVector2D(D.X, D.Y).Size()), Dz = float(-D.Z), R = 0.97f * Leg;
			if (D.Size() > R) Need = FMath::Max(Need, H < R ? Dz - FMath::Sqrt(R * R - H * H) : 0.12f * Leg);
		}
	ReachDrop = FMath::FInterpTo(ReachDrop, FMath::Clamp(Need, 0.f, 0.12f * Leg), Dt, 10.f);
	HipOff = FMath::FInterpTo(HipOff, HipWant - ReachDrop, Dt, 12.f);

	// into the pose, by how much shows
	const float Wt = FMath::Clamp(FeetW, 0.f, 1.f);
	if (Hips != INDEX_NONE && FMath::Abs(HipOff * Wt) > 0.01f)
	{
		const FCompactPoseBoneIndex Pa = Output.Pose.GetParentBoneIndex(Hips);
		const FTransform PaT = Pa != INDEX_NONE ? PoseCS(Output.Pose, Pa) : FTransform::Identity;
		Output.Pose[Hips].AddToTranslation(PaT.InverseTransformVector(FVector(0.f, 0.f, HipOff * Wt)));
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const FVector Want = FMath::Lerp(FtP[s], Goal[s], Wt);
		if (FVector::DistSquared(Want, PoseCS(Output.Pose, Ft[s]).GetLocation()) > 0.0025f) PoseReach(Output.Pose, Up[s], Kn[s], Ft[s], Want);
		// the foot keeps the clip's own turn, tipped to its slope while it is down (at most 30 degrees)
		FQuat Q = FtQ[s];
		if (Bits & 4)
		{
			FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Nc[s]);
			const float Ang = float(Tilt.GetAngle());
			if (Ang > 0.52f) Tilt = FQuat::Slerp(FQuat::Identity, Tilt, 0.52f / Ang);
			const float TipW = Wt * (1.f - FMath::SmoothStep(0.05f * Leg, 0.2f * Leg, float(FtP[s].Z) - LowZ));
			Q = (FQuat::Slerp(FQuat::Identity, Tilt, TipW) * Q).GetNormalized();
		}
		const FCompactPoseBoneIndex Pa = Output.Pose.GetParentBoneIndex(Ft[s]);
		const FQuat PaQ = Pa != INDEX_NONE ? PoseCS(Output.Pose, Pa).GetRotation() : FQuat::Identity;
		Output.Pose[Ft[s]].SetRotation((PaQ.Inverse() * Q).GetNormalized());
	}
#if !UE_BUILD_SHIPPING
	if (FeetDbgOn())
	{
		FFeetDbg D; { FScopeLock L0(&GFeetDbgLock); if (const FFeetDbg* Was = GFeetDbg.Find(GetSkelMeshComponent())) { D.Locks = Was->Locks; D.Reach = Was->Reach; } }
		D.Locks += DbgLocks; D.Reach += DbgReach; D.Pin[0] = LockAt[0]; D.Pin[1] = LockAt[1]; D.W = Wt;
		D.Fl = uint8((bLock[0] ? 1 : 0) | (bLock[1] ? 2 : 0) | (bToe[0] ? 4 : 0) | (bToe[1] ? 8 : 0));
		for (int32 s = 0; s < 2; ++s) D.Miss[s] = float(FVector::Dist(PoseCS(Output.Pose, Ft[s]).GetLocation(), FMath::Lerp(FtP[s], Goal[s], Wt))) * Sc;
		FScopeLock L(&GFeetDbgLock); GFeetDbg.FindOrAdd(GetSkelMeshComponent()) = D;
	}
#endif
}

void JeebSlip::Sample(const UObject* Key, USkeletalMeshComponent* Body, const FString& Label, float BodySpeed, float Rate, float Dt)
{
#if !UE_BUILD_SHIPPING
	if (!Body || Dt <= 0.f) return;
	struct FSlip { TArray<FName> Bones; FVector Last = FVector::ZeroVector; FName LastBone; double Sum = 0.0, SumBody = 0.0; float N = 0.f; float Floor = 1e9f; double SumLk = 0.0, SumFr = 0.0, SumAnk = 0.0, SumMiss = 0.0; float NLk = 0.f, NToe = 0.f, NBall = 0.f; FVector AnkLast = FVector::ZeroVector; int32 AnkSide = -1; double SumPin = 0.0, SumW = 0.0; FVector PinLast = FVector::ZeroVector; int32 Locks0 = -1, Reach0 = 0, LocksNow = 0, ReachNow = 0; float T = 0.f; };
	static TMap<const UObject*, FSlip> GSlip;
	FSlip& Sl = GSlip.FindOrAdd(Key);
	// (measured bodies update their bones every frame: with the update-rate optimisation a far body's pose lags its moving root, which reads as slide)
	if (Body->bEnableUpdateRateOptimizations) { Body->bEnableUpdateRateOptimizations = false; Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones; }
	if (Sl.Bones.Num() == 0)
		for (int32 b = 0; b < Body->GetNumBones(); ++b)
		{
			const FString Bn = Body->GetBoneName(b).ToString();
			if (Bn.Contains(TEXT("toe")) || Bn.Contains(TEXT("foot"))) Sl.Bones.Add(Body->GetBoneName(b));
		}
	FName Low; FVector LowP(0.f, 0.f, 1e9f);
	for (const FName& Bn : Sl.Bones) { const FVector P = Body->GetBoneLocation(Bn); if (P.Z < LowP.Z) { LowP = P; Low = Bn; } }
	// only frames with the foot on the ground count (within 3 cm of the lowest it has been lately; the floor rises 30 cm/s for slopes): a run's
	// flight phase has no planted foot
	Sl.Floor = FMath::Min(float(LowP.Z), Sl.Floor + 30.f * Dt);
	Sl.T += Dt;
	if (!Low.IsNone() && Low == Sl.LastBone && LowP.Z < Sl.Floor + 3.f)
	{
		Sl.Sum += FVector2D(LowP - Sl.Last).Size() / Dt; Sl.SumBody += BodySpeed; Sl.N += 1.f;
		{
			const float V = float(FVector2D(LowP - Sl.Last).Size() / Dt);
			const FString Bs = Low.ToString();
			const int32 Side = Bs.Contains(TEXT("Left")) ? 0 : 1;
			FFeetDbg Db; { FScopeLock L(&GFeetDbgLock); if (const FFeetDbg* D = GFeetDbg.Find(Body)) Db = *D; }
			const uint8 Fl = Db.Fl;
			const FVector Ank = Body->GetBoneLocation(Side ? FName(TEXT("RightFoot")) : FName(TEXT("LeftFoot")));
			if (Fl & (1 << Side)) { Sl.SumLk += V; Sl.NLk += 1.f; if (Fl & (4 << Side)) Sl.NBall += 1.f; if (Sl.AnkSide == Side) Sl.SumAnk += FVector2D(Ank - Sl.AnkLast).Size() / Dt; Sl.SumMiss += Db.Miss[Side]; } else Sl.SumFr += V;
			if ((Fl & (1 << Side)) && Sl.AnkSide == Side) Sl.SumPin += FVector2D(Db.Pin[Side] - Sl.PinLast).Size() / Dt;
			Sl.PinLast = Db.Pin[Side]; Sl.SumW += Db.W;
			Sl.AnkLast = Ank; Sl.AnkSide = Side;
			if (Sl.Locks0 < 0) { Sl.Locks0 = Db.Locks; Sl.Reach0 = Db.Reach; Sl.T = 0.f; }
			Sl.LocksNow = Db.Locks; Sl.ReachNow = Db.Reach;
			if (Bs.Contains(TEXT("Toe"))) Sl.NToe += 1.f;
		}
		if (Sl.N >= 30.f)
		{
			// (2026-12-08) "/old" while jeeb.Npc.Feet is 0 (the legs as before), and a running median per label every 5 lines (JEEBSLIPSUM)
			const FString Lb = CVarNpcFeet.GetValueOnGameThread() == 0 ? Label + TEXT("/old") : Label;
			const float Pct = float(100.0 * Sl.Sum / FMath::Max(1.0, Sl.SumBody));
			UE_LOG(LogTemp, Log, TEXT("JEEBNPCSLIP %s planted %.0f cm/s body %.0f cm/s slide %.0f%% rate %.2f | pinned %.0f%% of frames at %.0f cm/s (on the ball %.0f%%), free at %.0f cm/s, toe lowest %.0f%% | pinned ankle %.0f cm/s, IK miss %.1f cm | pin moves %.0f cm/s, pins %.1f/s, reach let-gos %.1f/s, shown %.2f"), *Lb, Sl.Sum / Sl.N, Sl.SumBody / Sl.N, Pct, Rate,
				100.f * Sl.NLk / Sl.N, Sl.NLk > 0.f ? Sl.SumLk / Sl.NLk : 0.0, Sl.NLk > 0.f ? 100.f * Sl.NBall / Sl.NLk : 0.f, Sl.N > Sl.NLk ? Sl.SumFr / (Sl.N - Sl.NLk) : 0.0, 100.f * Sl.NToe / Sl.N, Sl.NLk > 0.f ? Sl.SumAnk / Sl.NLk : 0.0, Sl.NLk > 0.f ? Sl.SumMiss / Sl.NLk : 0.0, Sl.NLk > 0.f ? Sl.SumPin / Sl.NLk : 0.0, (Sl.LocksNow - Sl.Locks0) / FMath::Max(Sl.T, 0.01f), (Sl.ReachNow - Sl.Reach0) / FMath::Max(Sl.T, 0.01f), Sl.SumW / Sl.N);
			static TMap<FString, TArray<float>> GAll;
			TArray<float>& All = GAll.FindOrAdd(Lb);
			All.Add(Pct);
			if (All.Num() % 5 == 0)
			{
				TArray<float> S = All; S.Sort();
				UE_LOG(LogTemp, Log, TEXT("JEEBSLIPSUM %s lines %d median %.0f%% (quartiles %.0f-%.0f%%)"), *Lb, S.Num(), S[S.Num() / 2], S[S.Num() / 4], S[(3 * S.Num()) / 4]);
			}
			Sl.Sum = Sl.SumBody = Sl.SumLk = Sl.SumFr = Sl.SumAnk = Sl.SumMiss = Sl.SumPin = Sl.SumW = 0.0; Sl.Locks0 = -1; Sl.N = Sl.NLk = Sl.NToe = Sl.NBall = 0.f;
		}
	}
	Sl.Last = LowP; Sl.LastBone = Low;
#endif
}

// ------------------------------------------------------------------ the gait lab (2026-12-08, test builds)
// -GaitLab[=X_Y]: every creature's every gait on its own straight lane at its game speed (lanes along +X, 300 cm apart in +Y, -GaitLabLen
// long, 2400; from X Y, or 500 cm ahead of the player), back and forth, logging JEEBNPCSLIP / JEEBSLIPSUM for each (-PeopleLog not needed).
// The first -GaitLabPhase seconds (30) play the legs as before 2026-12-08 (jeeb.Npc.Feet 0, each owner's old rate: labels end "/old"),
// the next as now (jeeb.Npc.Feet 15, UNpcAnimInstance::Move as the owners call it); then the run ends (-GaitLabStay keeps it going).
// -GaitLabOnly=<label,label>: only those lanes. -GaitLabStairs: four 18 cm steps up and down across every lane's middle (pictures; the slide
// numbers are taken on the flat). -GaitLabStand: a townsman, a troll guard and Grubnik standing still astride a step's edge, and the player's
// knight too (foot placement pictures), at X+300 / Y-400 or -GaitLabStandAt=X_Y; -GaitLabFeet=N fixes jeeb.Npc.Feet for the whole run instead
// of the two phases; -GaitLabFree leaves jeeb.Npc.Feet alone (set it per eye with -ShotEyesSet) and plays old or new by it. Pictures:
// -GaitLabShort (each lane 1.2 s of its own travel, 3-10 m), -GaitLabStairs=<label,label> (steps on those lanes only), -GaitLabGap (300 cm).
// Tools/gait_lab.sh runs the numbers.
#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
namespace
{
	struct FLabCfg { const TCHAR* Label; const TCHAR* Model; const TCHAR* Crouch; const TCHAR* Run; float Scale, Speed, MaxRate, RunFrom; bool bLow; int32 OldSlot; float OldRate; };
	// (OldRate: as each owner played it before 2026-12-08; negative: speed / People.csv WalkSpeed, 0.4..3, the townsfolk's rule)
	const FLabCfg GLabCfgs[] = {
		{ TEXT("Goblin_creep"), TEXT("Goblin"), TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"), TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint"), 1.f, 170.f, 3.f, 330.f, true, 3, 170.f / 79.2f },
		{ TEXT("Goblin_scurry"), TEXT("Goblin"), TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"), TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint"), 1.f, 420.f, 4.5f, 330.f, false, 1, 420.f / 225.2f },
		{ TEXT("Goblin_dash"), TEXT("Goblin"), TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"), TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint"), 1.f, 1100.f, 4.5f, 330.f, false, 4, 4.5f },
		{ TEXT("GoblinKing_walk"), TEXT("Goblin"), TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"), TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint"), 1.8f, 330.f, 4.5f, 650.f, false, 1, 330.f / (225.2f * 1.8f) },
		{ TEXT("GoblinKing_sprint"), TEXT("Goblin"), TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch"), TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint"), 1.8f, 800.f, 4.5f, 650.f, false, 4, 800.f / (195.8f * 1.8f) },
		{ TEXT("Guard_walk"), TEXT("TrollWarrior"), nullptr, TEXT("/Game/TrollWarrior/A_TrollWarrior_Run.A_TrollWarrior_Run"), 1.f, 130.f, 3.f, 230.f, false, 1, 3.f },
		{ TEXT("Guard_run"), TEXT("TrollWarrior"), nullptr, TEXT("/Game/TrollWarrior/A_TrollWarrior_Run.A_TrollWarrior_Run"), 1.f, 560.f, 3.f, 230.f, false, 4, 560.f / 536.1f },
		{ TEXT("Townsman_walk"), TEXT("Townsman"), nullptr, nullptr, 1.f, 95.f, 3.f, -1.f, false, 1, -1.f },
		{ TEXT("Townswoman_walk"), TEXT("Townswoman"), nullptr, nullptr, 1.f, 95.f, 3.f, -1.f, false, 1, -1.f },
		{ TEXT("TrollRunt_walk"), TEXT("TrollRunt"), nullptr, nullptr, 1.f, 330.f, 3.f, -1.f, false, 1, -1.f },
		// (2026-12-08: the runt's old Run_02 walk, kept for before/after: Tools/trollrunt_walk_export.py Run02, played from the Run slot)
		{ TEXT("TrollRunt_run02"), TEXT("TrollRunt"), nullptr, TEXT("/Game/People/A_TrollRunt_Run02.A_TrollRunt_Run02"), 1.f, 330.f, 3.f, 1.f, false, 1, -1.f },
		// (2026-12-09: the upright alternative, jeeb.Runt.Walk 1: Walking_Woman on his rig, played from the Run slot the same way)
		{ TEXT("TrollRunt_upright"), TEXT("TrollRunt"), nullptr, TEXT("/Game/People/A_TrollRunt_Upright.A_TrollRunt_Upright"), 1.f, 330.f, 3.f, 1.f, false, 1, -1.f },
	};
	struct FLabWalker
	{
		TWeakObjectPtr<AActor> Actor; TWeakObjectPtr<USkeletalMeshComponent> Body;
		const FLabCfg* Cfg = nullptr; const JeebPeople::FModel* M = nullptr;
		FVector2D From = FVector2D::ZeroVector; float Len = 2400.f, X = 0.f, Dir = 1.f, SinceTurn = 0.f; bool bStill = false;
	};
	struct FGaitLab
	{
		TArray<FLabWalker> W; float Clock = 0.f, Phase = 30.f; bool bBuilt = false, bStay = false, bDone = false; int32 FixedFeet = -1;
		FVector2D Origin = FVector2D::ZeroVector; bool bOrigin = false; float BaseZ = 0.f;
		TWeakObjectPtr<UWorld> World;

		float GroundAt(UWorld* Wd, float X, float Y) const
		{
			FHitResult H;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(GaitLab), false);
			for (const FLabWalker& L : W) if (L.Actor.IsValid()) Q.AddIgnoredActor(L.Actor.Get());
			if (APawn* P = UGameplayStatics::GetPlayerPawn(Wd, 0)) Q.AddIgnoredActor(P);
			return Wd->LineTraceSingleByObjectType(H, FVector(X, Y, BaseZ + 800.f), FVector(X, Y, BaseZ - 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q) ? float(H.ImpactPoint.Z) : BaseZ;
		}
		AActor* Box(UWorld* Wd, const FVector& Centre, const FVector& Size)
		{
			static UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			AActor* A = Wd->SpawnActor<AActor>(Centre, FRotator::ZeroRotator);
			if (!A || !Cube) return A;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
			C->SetStaticMesh(Cube); C->SetWorldScale3D(Size / 100.f); C->SetCollisionProfileName(TEXT("BlockAll"));
			A->SetRootComponent(C); C->RegisterComponent(); C->SetWorldLocation(Centre);
			return A;
		}
		FLabWalker* Make(UWorld* Wd, const FLabCfg& Cfg, const FVector2D& At, float Len, float Yaw)
		{
			const JeebPeople::FModel* M = JeebPeople::Model(Cfg.Model);
			if (!M || !M->Mesh) { UE_LOG(LogTemp, Warning, TEXT("JEEBGAITLAB no body %s"), Cfg.Model); return nullptr; }
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* A = Wd->SpawnActor<AActor>(FVector(At.X, At.Y, GroundAt(Wd, At.X, At.Y)), FRotator(0.f, Yaw, 0.f), SP);
			if (!A) return nullptr;
			USceneComponent* Root = NewObject<USceneComponent>(A);
			A->SetRootComponent(Root); Root->RegisterComponent();
			USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(A);
			S->SetupAttachment(Root);
			S->SetRelativeRotation(FRotator(0.f, M->Yaw, 0.f));
			S->SetRelativeScale3D(FVector(Cfg.Scale));
			S->SetSkeletalMesh(M->Mesh);
			S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
			S->RegisterComponent();
			S->SetWorldLocationAndRotation(A->GetActorLocation(), FRotator(0.f, Yaw + M->Yaw, 0.f));
			if (UNpcAnimInstance* AI = Cast<UNpcAnimInstance>(S->GetAnimInstance()))
			{
				AI->SetClips(M->Clips[0], M->Clips[1], M->Clips[2], 0.f);
				AI->SetGaits(Cfg.Crouch ? LoadObject<UAnimSequence>(nullptr, Cfg.Crouch) : nullptr, Cfg.Run ? LoadObject<UAnimSequence>(nullptr, Cfg.Run) : nullptr);
			}
			FLabWalker& L = W.AddDefaulted_GetRef();
			L.Actor = A; L.Body = S; L.Cfg = &Cfg; L.M = M; L.From = At; L.Len = Len;
			return &L;
		}
		void Build(UWorld* Wd)
		{
			bBuilt = true;
			const APawn* Me = UGameplayStatics::GetPlayerPawn(Wd, 0);
			BaseZ = Me ? float(Me->GetActorLocation().Z) - 90.f : 0.f;
			if (!bOrigin) Origin = Me ? FVector2D(Me->GetActorLocation()) + FVector2D(500.f, 0.f) : FVector2D::ZeroVector;
			float Len = 2400.f, Gap = 300.f; FParse::Value(FCommandLine::Get(), TEXT("GaitLabLen="), Len); FParse::Value(FCommandLine::Get(), TEXT("GaitLabGap="), Gap);
			FString Only; FParse::Value(FCommandLine::Get(), TEXT("GaitLabOnly="), Only, false);
			TArray<FString> OnlyL; Only.ParseIntoArray(OnlyL, TEXT(","));
			FString StairL; const bool bStairsVal = FParse::Value(FCommandLine::Get(), TEXT("GaitLabStairs="), StairL, false);
			const bool bStairsAll = !bStairsVal && FParse::Param(FCommandLine::Get(), TEXT("GaitLabStairs"));
			const bool bShort = FParse::Param(FCommandLine::Get(), TEXT("GaitLabShort"));   // (pictures: each lane only 1.2 s of its own travel long, 3-10 m)
			int32 Lane = 0;
			for (const FLabCfg& C : GLabCfgs)
			{
				if (OnlyL.Num() > 0 && !OnlyL.Contains(C.Label)) continue;
				const FVector2D At = Origin + FVector2D(0.f, Gap * Lane++);
				const bool bStair = bStairsAll || (bStairsVal && StairL.Contains(C.Label));
				const float LaneLen = bShort ? FMath::Clamp(1.2f * C.Speed, bStair ? 900.f : 300.f, 1000.f) : Len;
				if (bStair)   // (four 18 cm steps up, a 1.2 m landing, four down; the lane runs through their middle)
				{
					const float G = GroundAt(Wd, At.X + LaneLen * 0.5f, At.Y);
					for (int32 s = 1; s <= 4; ++s)   // (stacked slabs, each 60 cm shorter than the one under it: 30 cm treads)
						Box(Wd, FVector(At.X + LaneLen * 0.5f, At.Y, G + 18.f * s - 9.f), FVector(120.f + 60.f * (4 - s), 200.f, 18.f));
				}
				if (Make(Wd, C, At, LaneLen, 0.f)) UE_LOG(LogTemp, Log, TEXT("JEEBGAITLAB lane %s at %.0f %.0f to X %.0f ground %.0f speed %.0f"), C.Label, At.X, At.Y, At.X + LaneLen, GroundAt(Wd, At.X, At.Y), C.Speed);
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("GaitLabStand")))
			{
				// still bodies astride a step's edge (the edge along +X, the step on the +Y side): one foot up, one down
				FVector2D S0 = Origin + FVector2D(300.f, -400.f);
				{ FString SA; TArray<FString> SP; if (FParse::Value(FCommandLine::Get(), TEXT("GaitLabStandAt="), SA) && SA.ParseIntoArray(SP, TEXT("_")) >= 2) S0 = FVector2D(FCString::Atof(*SP[0]), FCString::Atof(*SP[1])); }
				const float G = GroundAt(Wd, S0.X, S0.Y);
				Box(Wd, FVector(S0.X + 800.f, S0.Y + 150.f, G + 9.f), FVector(2200.f, 300.f, 18.f));   // (an 18 cm step, its edge at S0.Y)
				static const FLabCfg Townsman = { TEXT("Stand_Townsman"), TEXT("Townsman"), nullptr, nullptr, 1.f, 0.f, 3.f, -1.f, false, 0, 1.f };
				static const FLabCfg Guard = { TEXT("Stand_Guard"), TEXT("TrollWarrior"), nullptr, nullptr, 1.f, 0.f, 3.f, -1.f, false, 0, 1.f };
				static const FLabCfg King = { TEXT("Stand_King"), TEXT("Goblin"), nullptr, nullptr, 1.8f, 0.f, 3.f, -1.f, false, 0, 1.f };
				int32 i = 0;
				for (const FLabCfg* C : { &Townsman, &Guard, &King })
					if (FLabWalker* L = Make(Wd, *C, S0 + FVector2D(500.f * i++, 0.f), 0.f, 0.f)) L->bStill = true;
				if (APawn* P = UGameplayStatics::GetPlayerPawn(Wd, 0))
				{
					const FVector2D K = S0 + FVector2D(1600.f, 0.f);
					P->SetActorLocationAndRotation(FVector(K.X, K.Y, GroundAt(Wd, K.X, K.Y) + 110.f), FRotator(0.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
					if (APlayerController* PC = Cast<APlayerController>(P->GetController())) PC->SetControlRotation(FRotator(0.f, 0.f, 0.f));
				}
				UE_LOG(LogTemp, Log, TEXT("JEEBGAITLAB stand: step edge along X at Y %.0f from X %.0f (townsman, guard, Grubnik 500 cm apart, the knight at X %.0f), ground %.0f"), S0.Y, S0.X, S0.X + 1600.f, G);
			}
		}
		void Tick(UWorld* Wd, float Dt)
		{
			if (bDone || Dt <= 0.f) return;
			Clock += Dt;
			if (!bBuilt) { if (Clock > 2.f) Build(Wd); return; }
			IConsoleVariable* FeetVar = IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Npc.Feet"));
			const bool bNew = FixedFeet == -2 ? (FeetVar && FeetVar->GetInt() != 0) : FixedFeet >= 0 ? FixedFeet != 0 : Clock > 2.f + Phase;   // (-2, -GaitLabFree: whatever jeeb.Npc.Feet is, e.g. set per eye)
			if (IConsoleVariable* V = FixedFeet == -2 ? nullptr : FeetVar)
			{
				const int32 Want = FixedFeet >= 0 ? FixedFeet : (bNew ? 15 : 0);
				if (V->GetInt() != Want) { V->Set(Want, ECVF_SetByConsole); UE_LOG(LogTemp, Log, TEXT("JEEBGAITLAB t %.1f jeeb.Npc.Feet %d"), Clock, Want); }
			}
			for (FLabWalker& L : W)
			{
				AActor* A = L.Actor.Get(); USkeletalMeshComponent* B = L.Body.Get();
				if (!A || !B) continue;
				UNpcAnimInstance* AI = Cast<UNpcAnimInstance>(B->GetAnimInstance());
				if (!AI) continue;
				const FLabCfg& C = *L.Cfg;
				if (L.bStill) { AI->Drive(0, 1.f, 0.f); continue; }
				// measured first (this frame's evaluated pose at last frame's place), then moved
				float Rate = 1.f;
				if (bNew) Rate = AI->Move(C.Speed, C.bLow, C.MaxRate, 0.f, C.RunFrom);
				else
				{
					Rate = C.OldRate > 0.f ? C.OldRate : FMath::Clamp(C.Speed / FMath::Max(L.M->WalkSpeed * C.Scale, 1.f), 0.4f, 3.f);
					AI->Drive(C.OldSlot, Rate, 0.f);
				}
				L.SinceTurn += Dt;
				if (L.SinceTurn > 1.0f && Clock > 4.f + (bNew ? Phase : 0.f)) JeebSlip::Sample(A, B, C.Label, C.Speed, Rate, Dt);
				L.X += L.Dir * C.Speed * Dt;
				if (L.X > L.Len) { L.X = L.Len; L.Dir = -1.f; L.SinceTurn = 0.f; }
				else if (L.X < 0.f) { L.X = 0.f; L.Dir = 1.f; L.SinceTurn = 0.f; }
				const FVector2D P = L.From + FVector2D(L.X, 0.f);
				const float Z = GroundAt(Wd, P.X, P.Y);
				const FVector Was = A->GetActorLocation();
				const float Zs = FMath::Abs(Was.Z - Z) > 100.f ? Z : FMath::FInterpTo(float(Was.Z), Z, Dt, 12.f);   // (eased over steps, as townsfolk are)
				A->SetActorLocationAndRotation(FVector(P.X, P.Y, Zs), FRotator(0.f, L.Dir > 0.f ? 0.f : 180.f, 0.f));
			}
			if (!bStay && Clock > 2.f + 2.f * Phase + 1.f && FixedFeet == -1) { bDone = true; UE_LOG(LogTemp, Log, TEXT("JEEBGAITLAB done")); FPlatformMisc::RequestExit(false); }
		}
	};
	struct FGaitLabHook
	{
		FGaitLabHook()
		{
			FWorldDelegates::OnWorldPostActorTick.AddLambda([](UWorld* Wd, ELevelTick, float Dt)
			{
				static FString Arg; static const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("GaitLab="), Arg) || FParse::Param(FCommandLine::Get(), TEXT("GaitLab"));
				if (!bOn || !Wd || !Wd->IsGameWorld() || Wd->GetNetMode() == NM_DedicatedServer) return;
				static FGaitLab Lab;
				if (Lab.World.Get() != Wd)
				{
					Lab = FGaitLab(); Lab.World = Wd;
					TArray<FString> P; Arg.ParseIntoArray(P, TEXT("_"));
					if (P.Num() >= 2) { Lab.Origin = FVector2D(FCString::Atof(*P[0]), FCString::Atof(*P[1])); Lab.bOrigin = true; }
					FParse::Value(FCommandLine::Get(), TEXT("GaitLabPhase="), Lab.Phase);
					FParse::Value(FCommandLine::Get(), TEXT("GaitLabFeet="), Lab.FixedFeet);
					Lab.bStay = FParse::Param(FCommandLine::Get(), TEXT("GaitLabStay"));
					if (FParse::Param(FCommandLine::Get(), TEXT("GaitLabFree"))) Lab.FixedFeet = -2;
				}
				Lab.Tick(Wd, FMath::Min(Dt, 0.1f));
			});
		}
	} GGaitLabHook;
}
#endif
