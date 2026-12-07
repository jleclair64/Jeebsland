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

void JeebSlip::Sample(const UObject* Key, USkeletalMeshComponent* Body, const FString& Label, float BodySpeed, float Rate, float Dt)
{
#if !UE_BUILD_SHIPPING
	if (!Body || Dt <= 0.f) return;
	struct FSlip { TArray<FName> Bones; FVector Last = FVector::ZeroVector; FName LastBone; double Sum = 0.0, SumBody = 0.0; float N = 0.f; float Floor = 1e9f; };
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
	if (!Low.IsNone() && Low == Sl.LastBone && LowP.Z < Sl.Floor + 3.f)
	{
		Sl.Sum += FVector2D(LowP - Sl.Last).Size() / Dt; Sl.SumBody += BodySpeed; Sl.N += 1.f;
		if (Sl.N >= 30.f)
		{
			UE_LOG(LogTemp, Log, TEXT("JEEBNPCSLIP %s planted %.0f cm/s body %.0f cm/s slide %.0f%% rate %.2f"), *Label, Sl.Sum / Sl.N, Sl.SumBody / Sl.N,
				100.0 * Sl.Sum / FMath::Max(1.0, Sl.SumBody), Rate);
			Sl.Sum = Sl.SumBody = 0.0; Sl.N = 0.f;
		}
	}
	Sl.Last = LowP; Sl.LastBone = Low;
#endif
}
