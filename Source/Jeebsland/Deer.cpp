#include "Deer.h"
#include "JeebRecords.h"
#include "JeebTuning.h"
#include "FoeData.h"
#include "FoeCamps.h"
#include "HealthComponent.h"
#include "KnightCharacter.h"
#include "Stealth.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "Deeds.h"
#include "Loot.h"
#include "Inventory.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "OakHill.h"
#include "TownLab.h"
#include "Eagle.h"
#include "PvpZones.h"
#include "Canopy.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

static TAutoConsoleVariable<int32> CVarDeer(TEXT("jeeb.Deer"), 1,
	TEXT("1: the server places the herds (AnimalHerds.csv) when the world is built; 0: no animals. Read once, on the server."), ECVF_Default);
static TAutoConsoleVariable<float> CVarDeerMeshYaw(TEXT("jeeb.Deer.MeshYaw"), -90.f,
	TEXT("Degrees the animal's model is turned to face the way it walks (looks only)."), ECVF_Default);

namespace
{
	// One kind's body, loaded on first use and kept for the whole run (the cache outlives worlds: see NpcBody.cpp)
	struct FDeerModel { bool bTried = false; USkeletalMesh* Mesh = nullptr; UAnimSequence* Clips[JeebDeer::C_Count] = {}; };
	const FDeerModel* ModelOf(const FString& Name)
	{
		static TMap<FString, FDeerModel> All;
		FDeerModel& M = All.FindOrAdd(Name);
		if (!M.bTried)
		{
			M.bTried = true;
			const FString Base = TEXT("/Game/Animals/");
			M.Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%sSK_%s.SK_%s"), *Base, *Name, *Name));
			static const TCHAR* Keys[JeebDeer::C_Count] = { TEXT("Idle"), TEXT("Idle2"), TEXT("Walk"), TEXT("Run"), TEXT("Graze"), TEXT("Alert"), TEXT("Death"), TEXT("Attack") };
			int32 Got = 0;
			for (int32 i = 0; i < JeebDeer::C_Gallop; ++i)   // (no gallop clip: only the horse has one)
			{
				M.Clips[i] = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%sA_%s_%s.A_%s_%s"), *Base, *Name, Keys[i], *Name, Keys[i]));
				if (M.Clips[i]) { M.Clips[i]->AddToRoot(); ++Got; }
			}
			if (M.Mesh) M.Mesh->AddToRoot();
			UE_LOG(LogTemp, Log, TEXT("JEEBDEER model %s: mesh %s, %d of %d clips"), *Name, M.Mesh ? TEXT("ok") : TEXT("MISSING"), Got, int32(JeebDeer::C_Count));
		}
		return (M.Mesh && M.Clips[JeebDeer::C_Idle]) ? &M : nullptr;
	}

	const JeebFoes::FAnimalDef& DefOf(int32 Kind)
	{
		static const JeebFoes::FAnimalDef Plain;
		return JeebFoes::Animals().IsValidIndex(Kind) ? JeebFoes::Animals()[Kind] : Plain;
	}

	AKnightCharacter* HitterOf(AActor* From)
	{
		if (!From) return nullptr;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From)) return K;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From->GetInstigator())) return K;
		return Cast<AKnightCharacter>(From->GetOwner());
	}

	bool NearRoad(float X, float Y, float Pad)   // a quick box test before PathClearance (as FoeCamps.cpp)
	{
		for (const JeebTerrain::FPathDef& P : JeebTerrain::PathDefs())
			if (P.Bounds.ExpandBy(P.MaxHalf + Pad).IsInside(FVector2D(X, Y))) return true;
		return false;
	}
	bool InWorld(const FVector2D& P, float Margin)
	{
		return P.X > JeebWorld::MinX + Margin && P.X < JeebWorld::MaxX - Margin && P.Y > JeebWorld::MinY + Margin && P.Y < JeebWorld::MaxY - Margin;
	}
	constexpr float TownKeep = 2500.f;   // a fleeing animal never comes nearer a town than this
}

// ---------------------------------------------------------------------------------------------- the animator

void UDeerAnimInstance::SetClips(UAnimSequence* const* In, float StartAt)
{
	for (int32 i = 0; i < JeebDeer::C_Count; ++i) Clip[i] = In[i] ? In[i] : In[JeebDeer::C_Idle];
	Start = StartAt;
	bNewClips = true;
}

FAnimInstanceProxy* UDeerAnimInstance::CreateAnimInstanceProxy() { return new FDeerAnimProxy(this); }
void UDeerAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) { delete static_cast<FDeerAnimProxy*>(InProxy); }

static TAutoConsoleVariable<int32> CVarFootIK(TEXT("jeeb.Horse.FootIK"), 1, TEXT("1: each horse hoof is bent onto the ground under it (foot IK, looks only); 0: the clip's legs as they are."), ECVF_Default);

void UDeerAnimInstance::SetLegs(const FReferenceSkeleton& RS, const FName (&InLegs)[4][4])
{
	bFootIK = true;
	for (int32 l = 0; l < 4; ++l)
	{
		for (int32 k = 0; k < 4; ++k) { Legs[l][k] = InLegs[l][k]; if (RS.FindBoneIndex(InLegs[l][k]) == INDEX_NONE) bFootIK = false; }
		FTransform T = FTransform::Identity;
		for (int32 i = RS.FindBoneIndex(InLegs[l][3]); i != INDEX_NONE; i = RS.GetParentIndex(i)) T = T * RS.GetRefBonePose()[i];
		HoofRefZ[l] = T.GetLocation().Z;
	}
	bNewClips = true;   // (the proxy copies the legs with the clips)
}

void FDeerAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	UDeerAnimInstance* A = CastChecked<UDeerAnimInstance>(InAnimInstance);
	Owner = A;
	Dt = DeltaSeconds;
	if (A->bFootIK)
	{
		// the ground under each hoof where it stood last frame (game thread; the heights are this machine's own drawn ground)
		bool bOn = CVarFootIK.GetValueOnGameThread() != 0;
#if !UE_BUILD_SHIPPING
		static float IKAt = -1.f; static const bool bAt = FParse::Value(FCommandLine::Get(), TEXT("HoofIKAt="), IKAt);   // (test: IK off until then)
		if (bAt && InAnimInstance->GetWorld() && InAnimInstance->GetWorld()->GetTimeSeconds() < IKAt) bOn = false;
#endif
		const float WantA = bOn ? A->IKWant : 0.f;
		IKAlpha = FMath::FInterpConstantTo(IKAlpha, WantA, DeltaSeconds, 5.f);
		bIK = true;   // (at alpha 0 FootIK only measures: the test log)
		bGround = false;
		if (USkeletalMeshComponent* C = InAnimInstance->GetSkelMeshComponent(); C && C->GetComponentSpaceTransforms().Num() > 0)
		{
			bGround = true;
			for (int32 l = 0; l < 4; ++l)
			{
				for (int32 k = 0; k < 4; ++k) Legs[l][k] = A->Legs[l][k];
				if (!bSole) RefZ[l] = A->HoofRefZ[l];
				const FVector H = C->GetBoneLocation(Legs[l][3]);
				GroundZ[l] = JeebFoes::Ground(H.X, H.Y);
			}
		}
	}
	else bIK = false;
	const int32 N = JeebDeer::C_Count;
	if (A->bNewClips)
	{
		A->bNewClips = false;
		for (int32 i = 0; i < N; ++i)
		{
			Clip[i] = A->Clip[i];
			Time[i] = Clip[i] ? FMath::Fmod(A->Start, FMath::Max(Clip[i]->GetPlayLength(), 0.01f)) : 0.f;
			Weight[i] = (i == A->Want) ? 1.f : 0.f;
		}
		bSync = A->bGaitSync;
		for (int32 i = 0; i < N; ++i) GOff[i] = A->GaitOff[i];
		if (bSync && Clip[A->Want]) GaitPhase = FMath::Frac(Time[A->Want] / FMath::Max(Clip[A->Want]->GetPlayLength(), 0.01f) - GOff[A->Want]);
	}
	// Cross-fade toward the wanted clip (0.3 s; into a run 0.18 s, it bolts; into the fall 0.5 s), and run every clip that shows
	const float Fade = A->Want == JeebDeer::C_Run ? 0.18f : A->Want == JeebDeer::C_Death ? 0.5f : A->Want == JeebDeer::C_Attack ? 0.12f : 0.3f;
	const float Step = DeltaSeconds / Fade;
	// gait sync (the horse): walk, canter and gallop all follow one stride phase, advanced by the wanted gait's own rate and length, so a
	// cross-fade between two gaits blends their matching foot positions (each clip's GaitOff: where its leading forefoot lands)
	auto IsGait = [](int32 i) { return i == JeebDeer::C_Walk || i == JeebDeer::C_Run || i == JeebDeer::C_Gallop; };
	const bool bGait = bSync && IsGait(A->Want) && Clip[A->Want];
	if (bGait)
	{
		const float LenW = FMath::Max(Clip[A->Want]->GetPlayLength(), 0.01f);
		if (!IsGait(LastWant)) GaitPhase = FMath::Frac(Time[A->Want] / LenW - GOff[A->Want]);   // (from a stand: carry on where the clip is)
		GaitPhase = FMath::Frac(GaitPhase + DeltaSeconds * A->Rate / LenW);
	}
	if (A->Want != LastWant && A->Want == JeebDeer::C_Attack) Time[JeebDeer::C_Attack] = 0.f;   // (every strike from its start)
	LastWant = A->Want;
	for (int32 i = 0; i < N; ++i)
	{
		Weight[i] = (i == A->Want) ? FMath::Min(1.f, Weight[i] + Step) : FMath::Max(0.f, Weight[i] - Step);
		if (!Clip[i]) continue;
		const float Len = FMath::Max(Clip[i]->GetPlayLength(), 0.01f);
		if (bGait && IsGait(i) && (Weight[i] > 0.f || i == A->Want)) { Time[i] = FMath::Frac(GaitPhase + GOff[i]) * Len; continue; }
		if (Weight[i] > 0.f || i == A->Want)
		{
			const float R = (i == JeebDeer::C_Walk || i == JeebDeer::C_Run || i == JeebDeer::C_Gallop || i == JeebDeer::C_Attack) ? A->Rate : 1.f;
			Time[i] = (i == JeebDeer::C_Attack) ? FMath::Min(Time[i] + DeltaSeconds * R, Len - 0.01f) : (i == JeebDeer::C_Death) ?FMath::Min(Time[i] + DeltaSeconds, Len - 0.01f) : FMath::Fmod(Time[i] + DeltaSeconds * R, Len);
		}
		else if (i == JeebDeer::C_Death || i == JeebDeer::C_Graze || i == JeebDeer::C_Alert) Time[i] = 0.f;   // (these start from their beginning)
	}
}

bool FDeerAnimProxy::Evaluate(FPoseContext& Output)
{
	const int32 N = JeebDeer::C_Count;
	float Sum = 0.f;
	for (int32 i = 0; i < N; ++i) if (Clip[i]) Sum += Weight[i];
	if (Sum <= KINDA_SMALL_NUMBER) { Output.ResetToRefPose(); return true; }
	TArray<FCompactPose, TInlineAllocator<4>> Poses;
	TArray<FBlendedCurve, TInlineAllocator<4>> Curves;
	TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<4>> Attrs;
	TArray<float, TInlineAllocator<4>> W;
	Poses.Reserve(N); Curves.Reserve(N); Attrs.Reserve(N);   // (no growing while poses are held)
	for (int32 i = 0; i < N; ++i)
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
	if (Poses.Num() == 1) { Output.Pose = Poses[0]; Output.Curve = Curves[0]; }
	else
	{
		FAnimationPoseData Out(Output);
		FAnimationRuntime::BlendPosesTogether(Poses, Curves, Attrs, W, Out);
	}
	if (bIK && bGround) FootIK(Output);
	return true;
}

// Each hoof onto the ground under it: the clip's lift over its own floor is kept (a swinging hoof still swings), planted hooves stand on the
// drawn ground, the whole body drops when a planted hoof can't reach (down a slope), and each leg bends at its two upper joints to get there.
void FDeerAnimProxy::FootIK(FPoseContext& Output)
{
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	FCompactPoseBoneIndex Ix[4][4] = {};
	for (int32 l = 0; l < 4; ++l) for (int32 k = 0; k < 4; ++k)
	{
		const int32 Mi = BC.GetPoseBoneIndexForBoneName(Legs[l][k]);
		if (Mi == INDEX_NONE) return;
		Ix[l][k] = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mi));
		if (Ix[l][k] == INDEX_NONE) return;
	}
	const FTransform Ct = GetComponentTransform();
	const float S = Ct.GetScale3D().Z;
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	float Delta[4], Plant[4];
	// each hoof's standing height: where it is in the idle clip, which stands on level ground (the rest pose doesn't: its hind hooves sit
	// about 28 cm lower than the clips' standing hooves, measured 2026-11-26). Taken once, the first time the idle clip plays alone.
	if (!bSole)
	{
		if (Weight[JeebDeer::C_Idle] < 0.999f) return;
		for (int32 l = 0; l < 4; ++l) { RefZ[l] = CS.GetComponentSpaceTransform(Ix[l][3]).GetLocation().Z; if (Owner) Owner->HoofRefZ[l] = RefZ[l]; }
		bSole = true;
	}
	float Short = 0.f; bool bAny = false;
	for (int32 l = 0; l < 4; ++l)
	{
		const FVector Hc = CS.GetComponentSpaceTransform(Ix[l][3]).GetLocation();
		// the clip's floor for this hoof: the lowest it has been lately (rising 15 cm/s), so a clip that plants a hoof a little higher or lower
		// than the idle clip still plants it on the ground, and its lift over that is kept while it swings
		const float Raw = (Hc.Z - RefZ[l]) * S;
		Floor[l] = bFloor ? FMath::Min(Raw, Floor[l] + 15.f * Dt) : Raw;
		const float Lift = FMath::Max(0.f, Raw - Floor[l]);
		Plant[l] = 1.f - FMath::SmoothStep(3.f, 14.f, Lift);
		Delta[l] = FMath::Clamp(GroundZ[l] + RefZ[l] * S + Lift - Ct.TransformPosition(Hc).Z, -60.f, 60.f);
		if (Owner) Owner->DebugLift[l] = Lift;
		if (Plant[l] > 0.5f)
		{
			// how far short a fully stretched leg would fall: the body comes down that much
			const FVector A = CS.GetComponentSpaceTransform(Ix[l][0]).GetLocation(), B = CS.GetComponentSpaceTransform(Ix[l][1]).GetLocation(), C = CS.GetComponentSpaceTransform(Ix[l][2]).GetLocation();
			const FVector T = C + Ct.InverseTransformVector(FVector(0.f, 0.f, Delta[l]));
			Short = FMath::Max(Short, ((T - A).Size() - 0.97f * ((B - A).Size() + (C - B).Size())) * S);
			bAny = true;
		}
	}
	bFloor = true;
	// the body: down as far as the planted leg that can't reach needs (never more than 35 cm)
	if (bAny) BodyOff = FMath::FInterpTo(BodyOff, -FMath::Clamp(Short, 0.f, 35.f), Dt, 10.f);
	if (Owner) Owner->DebugBody = BodyOff * IKAlpha;
	if (IKAlpha <= 0.f) return;
	const float Off = BodyOff * IKAlpha;
	if (FMath::Abs(Off) > 0.01f)
	{
		Output.Pose[FCompactPoseBoneIndex(0)].AddToTranslation(Ct.InverseTransformVector(FVector(0.f, 0.f, Off)));
		CS.InitPose(Output.Pose);
	}
	for (int32 l = 0; l < 4; ++l)
	{
		const float D = (Delta[l] - Off) * IKAlpha * FMath::Lerp(0.5f, 1.f, Plant[l]);
		if (FMath::Abs(D) < 0.05f) continue;
		FTransform TA = CS.GetComponentSpaceTransform(Ix[l][0]), TB = CS.GetComponentSpaceTransform(Ix[l][1]), TC = CS.GetComponentSpaceTransform(Ix[l][2]);
		const FVector A = TA.GetLocation(), B = TB.GetLocation(), C = TC.GetLocation();
		const FVector T = C + Ct.InverseTransformVector(FVector(0.f, 0.f, D));
		const float La = (B - A).Size(), Lb = (C - B).Size();
		if (La < 0.1f || Lb < 0.1f) continue;
		const FVector AT = T - A;
		const float Dd = FMath::Clamp(AT.Size(), FMath::Abs(La - Lb) + 0.1f, (La + Lb) * 0.999f);
		const FVector U = AT.GetSafeNormal();
		FVector Pole = (B - A) - U * FVector::DotProduct(B - A, U);
		if (Pole.SizeSquared() < 1e-4f) continue;
		Pole.Normalize();
		const float CosA = FMath::Clamp((La * La + Dd * Dd - Lb * Lb) / (2.f * La * Dd), -1.f, 1.f);
		const FVector NB = A + U * (La * CosA) + Pole * (La * FMath::Sqrt(1.f - CosA * CosA));
		const FVector NC = A + U * Dd;
		TA.SetRotation(FQuat::FindBetweenNormals((B - A).GetSafeNormal(), (NB - A).GetSafeNormal()) * TA.GetRotation());
		TB.SetLocation(NB);
		TB.SetRotation(FQuat::FindBetweenNormals((C - B).GetSafeNormal(), (NC - NB).GetSafeNormal()) * TB.GetRotation());
		TC.SetLocation(NC);
		TArray<FBoneTransform> Out; Out.Reserve(3);
		Out.Add(FBoneTransform(Ix[l][0], TA)); Out.Add(FBoneTransform(Ix[l][1], TB)); Out.Add(FBoneTransform(Ix[l][2], TC));
		CS.LocalBlendCSBoneTransforms(Out, 1.f);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
}

// ---------------------------------------------------------------------------------------------- one animal

ADeer::ADeer()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);   // (RepMove instead: players' machines glide between updates and stand it on their own ground)
	SetNetUpdateFrequency(20.f);
	SetNetCullDistanceSquared(FMath::Square(16000.f));   // players further than 160 m are never sent it

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	JBody = CreateDefaultSubobject<USceneComponent>(TEXT("JBody")); JBody->SetupAttachment(Root);
	JNeck = CreateDefaultSubobject<USceneComponent>(TEXT("JNeck")); JNeck->SetupAttachment(Root);
	JHead = CreateDefaultSubobject<USceneComponent>(TEXT("JHead")); JHead->SetupAttachment(Root);

	Stealth = CreateDefaultSubobject<UStealthSense>(TEXT("Stealth"));
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = 24;
	Hp->BarHeight = 215.f;
	Hp->HitHeight = 105.f;
	Hp->HitRadius = 90.f;
	Rand.Initialize(977);
}

void ADeer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADeer, RepKind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADeer, RepSize, COND_InitialOnly);
	DOREPLIFETIME(ADeer, RepMove);
	DOREPLIFETIME(ADeer, RepState);
}

void ADeer::SetupDeer(int32 InKind, int32 InHerd, ADeerHerds* InHerds, const FVector2D& InHome, int32 Seed, float Size)
{
	RepKind = uint8(FMath::Clamp(InKind, 0, 255));
	RepSize = uint8(FMath::Clamp(FMath::RoundToInt((Size - 0.92f) / 0.16f * 255.f), 0, 255));
	Herd = InHerd; Herds = InHerds; Home = InHome;
	Rand.Initialize(Seed);
	const JeebFoes::FAnimalDef& D = DefOf(InKind);
	Hp->Max = Hp->Cur = D.Hp;
	RespawnSecs = D.Respawn;
	bFights = D.Temper == 2 || (D.Temper == 3 && Rand.FRand() < 0.5f);   // (a moose's temper is rolled once, here: Docs/AnimalsPlan2.md)
}

namespace
{
	AKnightCharacter* NearestKnight(UWorld* W, const FVector2D& P, float Max)
	{
		AKnightCharacter* Best = nullptr;
		float BestD = Max;
		for (TActorIterator<AKnightCharacter> It(W); It; ++It)
		{
			if (It->GetHealth() <= 0.f) continue;
			const float Dd = FVector2D::Distance(FVector2D(It->GetActorLocation()), P);
			if (Dd < BestD) { BestD = Dd; Best = *It; }
		}
		return Best;
	}
}

bool ADeer::WillFight() const { return bFights || AngryT > 0.f; }

void ADeer::Attack(AKnightCharacter* K, const TCHAR* Why)
{
	if (!K || IsDown() || !HasAuthority()) return;
	Target = K;
	if (StateNow() != EDeerState::Chase && StateNow() != EDeerState::Strike) { CalmT = 0.f; SetState(EDeerState::Chase, Why); }
}

// (server) running at its target and striking; it gives up past its leash (or a cornered boar once its anger cools), walks home and heals
void ADeer::TickFight(float Dt)
{
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	AngryT -= Dt; CoolT -= Dt;
	AKnightCharacter* K = Target.Get();
	const FVector2D Me(GetActorLocation());
	if (!K || K->GetHealth() <= 0.f || FVector2D::Distance(Me, Home) > D.Leash || !WillFight() || JeebFoes::InTown(K->GetActorLocation().X, K->GetActorLocation().Y, TownKeep))
	{
		Target = nullptr;
		AngryT = 0.f;
		if (D.Temper == 1) { CalmT = 0.f; SetState(EDeerState::Flee, TEXT("its anger is spent")); return; }
		Hp->Cur = Hp->Max;
		bGoHome = true; Goal = Home;
		SetState(EDeerState::Walk, TEXT("gives up the chase"));
		return;
	}
	const FVector2D P(K->GetActorLocation());
	const float Dd = FVector2D::Distance(Me, P);
	auto Face = [&]()
	{
		const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(P.Y - Me.Y, P.X - Me.X));
		SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, WantYaw, 360.f * Dt), 0.f));
	};
	if (StateNow() == EDeerState::Strike)
	{
		Speed = FMath::FInterpTo(Speed, 0.f, Dt, 8.f);
		Face();
		if (!bStruck && StateT >= D.Windup)
		{
			bStruck = true;
			const bool bHit = Dd < D.Reach * 1.3f && FMath::Abs(K->GetActorLocation().Z - GetActorLocation().Z) < 250.f;
			if (bHit) K->Hurt(D.Damage, this);
			UE_LOG(LogTemp, Log, TEXT("JEEBDEER %s strikes %s at %.1f m: %s (%d)"), *D.Name, *K->GetName(), Dd / 100.f, bHit ? TEXT("hit") : TEXT("missed"), bHit ? D.Damage : 0);
		}
		if (StateT >= D.Windup + 0.45f) { CoolT = D.Cool; SetState(EDeerState::Chase, TEXT("after its strike")); }
		return;
	}
	if (Dd < D.Reach && CoolT <= 0.f) { bStruck = false; SetState(EDeerState::Strike, TEXT("strikes")); return; }
	if (Dd < D.Reach * 0.75f) { Speed = FMath::FInterpTo(Speed, 0.f, Dt, 8.f); Face(); return; }
	const float Run = D.RunSpeed * Tire.SpeedMul() * (Dd < D.Reach * 2.5f ? 0.65f : 1.f);
	if (!Step((P - Me).GetSafeNormal(), Run, 540.f, Dt)) { StuckT += Dt; if (StuckT > 3.f) { StuckT = 0.f; Target = nullptr; } }
	else StuckT = 0.f;
}

float ADeer::Scale() const { return DefOf(RepKind).Scale * (0.92f + 0.16f * RepSize / 255.f); }

void ADeer::BeginPlay()
{
	Super::BeginPlay();
	const float S = Scale();
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	Hp->BarHeight = 198.f * S * D.BoxTall; Hp->HitHeight = 82.f * S * D.BoxTall; Hp->HitRadius = 70.f * S * FMath::Sqrt(D.BoxLong * D.BoxTall);
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	if (HasAuthority())
	{
		Hp->OnDamaged = [this](AActor* From) { OnHurt(From); };
		const FVector L = GetActorLocation();
		SetActorLocation(FVector(L.X, L.Y, JeebFoes::Ground(L.X, L.Y)));
		Goal = FVector2D(L);
		// each starts somewhere else in its day
		RepState = uint8(Rand.FRand() < 0.6f ? EDeerState::Graze : EDeerState::Idle);
		StateFor = Rand.FRandRange(3.f, 12.f);
		SendMove();
	}
	BuildBody();
	TickLook(0.f, 0.f);
}

void ADeer::BuildBody()
{
	if (IsRunningDedicatedServer() || Body) return;   // (the server needs no body: its hurt boxes are worked out from where it stands)
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	const FDeerModel* M = ModelOf(D.Model);
	if (!M) return;
	USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(this, TEXT("Body"));
	C->SetupAttachment(Root);
	C->SetRelativeRotation(FRotator(0.f, CVarDeerMeshYaw.GetValueOnGameThread(), 0.f));
	C->SetRelativeScale3D(FVector(Scale()));
	C->SetSkeletalMesh(M->Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	// cheap when far or unseen: no pose updates off screen, fewer at a distance, gone past 160 m (the server stops sending it there too)
	C->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	C->bEnableUpdateRateOptimizations = true;
	C->LDMaxDrawDistance = 16000.f;
	C->CachedMaxDrawDistance = 16000.f;
	C->bAffectDynamicIndirectLighting = false;
	C->SetAnimInstanceClass(UDeerAnimInstance::StaticClass());
	C->RegisterComponent();
	Anim = Cast<UDeerAnimInstance>(C->GetAnimInstance());
	if (Anim)
	{
		Anim->SetClips(M->Clips, Rand.FRandRange(0.f, 5.f) + float(GetTypeHash(GetFName()) % 100u) * 0.05f);
		Anim->Drive(IsDown() ? JeebDeer::C_Death : JeebDeer::C_Idle, 1.f);
	}
	Body = C;
}

void ADeer::OnRep_Move()
{
	MoveAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!bPlaced)   // (the first word of it: stand there at once)
	{
		bPlaced = true;
		SetActorLocationAndRotation(FVector(RepMove.Loc.X, RepMove.Loc.Y, JeebFoes::Ground(RepMove.Loc.X, RepMove.Loc.Y)), FRotator(0.f, RepMove.Yaw * (360.f / 65536.f), 0.f));
	}
}

void ADeer::OnRep_State()
{
	if (StateNow() != EDeerState::Dead) { DeadFor = 0.f; }
}

void ADeer::SendMove()
{
	const FVector L = GetActorLocation();
	RepMove.Loc = L;
	RepMove.Yaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(GetActorRotation().Yaw) * (65536.f / 360.f)) & 0xFFFF);
	RepMove.Speed = uint16(FMath::Clamp(FMath::RoundToInt(Speed), 0, 65535));
}

void ADeer::SetSleeping(bool bSleep)
{
	if (bSleeping == bSleep) return;
	bSleeping = bSleep;
	SetActorTickInterval(bSleep ? 1.f : 0.f);
	SetNetUpdateFrequency(bSleep ? 1.f : 20.f);
	if (!bSleep) ForceNetUpdate();
}

void ADeer::SetState(EDeerState S, const TCHAR* Why)
{
	if (StateNow() == S) return;
	static const TCHAR* const Names[] = { TEXT("graze"), TEXT("idle"), TEXT("look"), TEXT("walk"), TEXT("alert"), TEXT("flee"), TEXT("dead"), TEXT("chase"), TEXT("strike") };
	if (S == EDeerState::Flee) Tire.Chase();   // (StateNow() != S here: a new chase)
	const bool bLoud = S == EDeerState::Alert || S == EDeerState::Flee || S == EDeerState::Dead || S == EDeerState::Chase || StateNow() == EDeerState::Flee || StateNow() == EDeerState::Dead;
	if (bLoud) UE_LOG(LogTemp, Log, TEXT("JEEBDEER %s (herd %d) %s -> %s: %s; at %.0f %.0f, %.0f m from home, health %d/%d"), *GetName(), Herd,
		Names[RepState], Names[uint8(S)], Why, GetActorLocation().X, GetActorLocation().Y, FVector2D::Distance(FVector2D(GetActorLocation()), Home) / 100.f, Hp->Cur, Hp->Max);
	RepState = uint8(S);
	StateT = 0.f;
	if (S == EDeerState::Alert) CalmT = 0.f;
	ForceNetUpdate();
}

// The hurt boxes, from where it stands (the same sums on the server and on players' machines): body, neck, head, two pairs of legs
void ADeer::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	if (IsDown()) return;
	const float S = Scale();
	const FTransform Xf(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	const FVector Fit(D.BoxLong, FMath::Sqrt(D.BoxLong * D.BoxTall), D.BoxTall);   // (the stag's boxes stretched to this animal's shape)
	const float FitR = FMath::Sqrt(D.BoxLong * D.BoxTall);
	auto Cap = [&](const FVector& A, const FVector& B, float R, uint8 Zone)
	{
		JeebHit::FCapsule C; C.A = Xf.TransformPosition(A * Fit * S); C.B = Xf.TransformPosition(B * Fit * S); C.R = R * FitR * S; C.Zone = Zone;
		Out.Add(C);
	};
	const float G = HeadDown;
	const FVector NeckTop = FMath::Lerp(FVector(46.f, 0.f, 122.f), FVector(72.f, 0.f, 34.f), G);
	const FVector Head = FMath::Lerp(FVector(57.f, 0.f, 128.f), FVector(84.f, 0.f, 16.f), G);
	Cap(FVector(26.f, 0.f, 84.f), FVector(-44.f, 0.f, 85.f), 24.f, JeebHit::Z_Torso);
	Cap(FVector(30.f, 0.f, 96.f), NeckTop, 12.f, JeebHit::Z_Torso);
	Cap(Head, Head, 14.f, JeebHit::Z_Head);
	Cap(FVector(24.f, 0.f, 62.f), FVector(22.f, 0.f, 8.f), 10.f, JeebHit::Z_Leg);
	Cap(FVector(-48.f, 0.f, 62.f), FVector(-50.f, 0.f, 8.f), 10.f, JeebHit::Z_Leg);
}

// Every machine: the clip, the head's height (for the hurt boxes and the joints arrows stick to), the lean on a slope, the fall
void ADeer::TickLook(float Dt, float MoveSpeed)
{
	const EDeerState St = StateNow();
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	const float S = Scale();
	HeadDown = FMath::FInterpConstantTo(HeadDown, St == EDeerState::Graze ? 1.f : 0.f, Dt, 1.2f);
	if (St == EDeerState::Dead) { DeadFor += Dt; Fall = FMath::FInterpConstantTo(Fall, 1.f, Dt, 2.f); }
	else Fall = FMath::FInterpConstantTo(Fall, 0.f, Dt, 4.f);
	const float Hd = FMath::SmoothStep(0.f, 1.f, HeadDown);
	const FVector Fit(D.BoxLong, 1.f, D.BoxTall);
	JBody->SetRelativeLocation(FVector(-8.f, 0.f, FMath::Lerp(85.f, 24.f, Fall)) * Fit * S);
	JNeck->SetRelativeLocation(FMath::Lerp(FVector(38.f, 0.f, 110.f), FVector(52.f, 0.f, 64.f), Hd) * Fit * S);
	JHead->SetRelativeLocation(FMath::Lerp(FVector(57.f, 0.f, 128.f), FVector(84.f, 0.f, 16.f), Hd) * Fit * S);
	if (!Body) return;
	int32 Clip = JeebDeer::C_Idle;
	float Rate = 1.f;
	switch (St)
	{
	case EDeerState::Graze: Clip = JeebDeer::C_Graze; break;
	case EDeerState::Look:  Clip = JeebDeer::C_Look; break;
	case EDeerState::Alert: Clip = JeebDeer::C_Alert; break;
	case EDeerState::Dead:  Clip = JeebDeer::C_Death; break;
	case EDeerState::Strike: Clip = JeebDeer::C_Attack; Rate = 2.4f; break;   // (the pounce clips are slow: its leap lands about 0.6 s in)
	default: break;
	}
	if (St != EDeerState::Dead && St != EDeerState::Strike && MoveSpeed > 25.f)
	{
		const bool bRun = MoveSpeed > D.WalkSpeed * 2.4f;
		Clip = bRun ? JeebDeer::C_Run : JeebDeer::C_Walk;
		Rate = FMath::Clamp(MoveSpeed / ((bRun ? D.RunClip : D.WalkClip) * S), 0.3f, 4.f);
	}
	if (Anim) Anim->Drive(Clip, Rate);
	// lean with the ground under it, and lie on it when down (the lying pose is modelled 42 cm up)
	const FVector L = GetActorLocation();
	const FVector Fw = GetActorForwardVector();
	const float Ahead = JeebFoes::Ground(L.X + Fw.X * 55.f * S, L.Y + Fw.Y * 55.f * S), Back = JeebFoes::Ground(L.X - Fw.X * 55.f * S, L.Y - Fw.Y * 55.f * S);
	SlopePitch = FMath::FInterpTo(SlopePitch, FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Ahead - Back, 110.f * S)), -22.f, 22.f), Dt, 6.f);
	const float Sink = (St == EDeerState::Dead && DeadFor > 20.f) ? FMath::Min(DeadFor - 20.f, 1.6f) * 70.f : 0.f;   // (after a while it sinks away; the server hides it then)
	Body->SetRelativeLocation(FVector(0.f, 0.f, -D.LieDrop * S * FMath::SmoothStep(0.f, 1.f, Fall) - Sink));
	// (the mesh is yawed to face forward, so its own roll axis is the animal's pitch)
	const float MeshYaw = CVarDeerMeshYaw.GetValueOnGameThread();
	Body->SetRelativeRotation((FRotator(SlopePitch, 0.f, 0.f).Quaternion() * FRotator(0.f, MeshYaw, 0.f).Quaternion()).Rotator());
	// a shadow only within 60 m of this machine's own view (far ones cost the most and show the least)
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())   // (looks only: this machine's own camera)
	{
		FVector CamL; FRotator CamR;
		PC->GetPlayerViewPoint(CamL, CamR);
		const bool bShadow = FVector::DistSquared(CamL, L) < FMath::Square(6000.f);
		if (Body->CastShadow != bShadow) Body->SetCastShadow(bShadow);
	}
}

void ADeer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 1.2f);
	if (HasAuthority())
	{
		if (IsDown()) TickDown(Dt);
		else TickMind(Dt);
		SendMove();
		TickLook(FMath::Min(Dt, 0.1f), Speed);
		return;
	}
	// A player's machine: glide toward where the server says it is by now, on this machine's own ground
	if (!bPlaced) return;
	if (!Body) BuildBody();
	const UWorld* W = GetWorld();
	const float Yaw = RepMove.Yaw * (360.f / 65536.f);
	const float Since = FMath::Min(float(W->GetTimeSeconds() - MoveAt), 0.25f);
	const FVector2D Fw(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	const FVector2D GlideTo = FVector2D(RepMove.Loc.X, RepMove.Loc.Y) + Fw * (float(RepMove.Speed) * Since);
	FVector2D Me(GetActorLocation());
	if (FVector2D::DistSquared(Me, GlideTo) > FMath::Square(900.f)) Me = GlideTo;   // (it came back to life somewhere else: no gliding across the map)
	else Me += (GlideTo - Me) * (1.f - FMath::Exp(-14.f * Dt));
	const float NewYaw = FMath::FixedTurn(GetActorRotation().Yaw, Yaw, 720.f * Dt);
	SetActorLocationAndRotation(FVector(Me.X, Me.Y, JeebFoes::Ground(Me.X, Me.Y)), FRotator(0.f, NewYaw, 0.f));
	TickLook(FMath::Min(Dt, 0.1f), float(RepMove.Speed));
}

// ---------------------------------------------------------------------------------------------- the server's side

bool ADeer::Sense(FVector2D& OutAt, float& OutDist) const
{
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	const FVector2D Me(GetActorLocation());
	const FVector2D Fw(GetActorForwardVector());
	const bool bHeadDown = StateNow() == EDeerState::Graze;
	OutDist = 1.0e9f;
	// (2026-11-26) through the shared detection meter (Stealth.h): sight in front and to the sides (a deer sees most of the way round), less
	// behind and with its head in the grass; hearing by how fast you move; crouching, the Stealth skill, the night and cover as the meter says
	if (!Stealth) return false;
	(void)Fw;
	FStealthSenses S;
	S.Sight = D.Sight; S.Behind = D.Behind; S.FrontDot = -0.45f;
	S.HearRun = D.HearRun; S.HearWalk = D.HearWalk; S.HearStill = D.HearSneak;
	S.SightMul = bHeadDown ? 0.75f : 1.f;
	S.EyeZ = FMath::Max(60.f, Hp ? Hp->BarHeight * 0.6f : 130.f);
	if (Stealth->LogName.IsEmpty() || Stealth->LogName == GetName()) Stealth->LogName = FString::Printf(TEXT("%s (%s)"), *D.Name, *GetName());
	float Dist = 0.f;
	AKnightCharacter* K = Stealth->Update(0.2f, S, Dist);   // (called every 0.2 s: SenseT)
	if (!K) return false;
	OutDist = Dist; OutAt = FVector2D(K->GetActorLocation());
	return true;
}

bool ADeer::Clear(const FVector2D& From, const FVector2D& To) const
{
	if (!InWorld(To, 1500.f)) return false;
	if (JeebFoes::InTown(To.X, To.Y, TownKeep) && !JeebFoes::InTown(From.X, From.Y, TownKeep)) return false;   // never toward a town (one already near may walk off)
	if (JeebFoes::DeepWater(To.X, To.Y) && !JeebFoes::DeepWater(From.X, From.Y)) return false;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DeerStep), false, this);
	const FVector A(From.X, From.Y, JeebFoes::Ground(From.X, From.Y) + 130.f), B(To.X, To.Y, JeebFoes::Ground(To.X, To.Y) + 130.f);
	FHitResult Hit;
	return !(GetWorld()->SweepSingleByObjectType(Hit, A, B, FQuat::Identity, Obj, FCollisionShape::MakeSphere(45.f), Q) && !Hit.bStartPenetrating);
}

bool ADeer::Step(const FVector2D& Dir, float Want, float TurnRate, float Dt)
{
	const FVector2D At(GetActorLocation());
	// which way is open: straight, or round whatever stands in the way (the side changes at most every 0.6 s, so it never jitters)
	const double NowT = GetWorld()->GetTimeSeconds();
	const float Look = FMath::Clamp(Want * 0.45f, 120.f, 420.f);
	static const float Turns[] = { 0.f, 35.f, 70.f, 110.f, 150.f };
	FVector2D Open = Dir;
	bool bFound = false;
	for (int32 i = 0; i < 9 && !bFound; ++i)
	{
		const float Ang = (i == 0) ? 0.f : Turns[(i + 1) / 2] * ((i & 1) ? StepSide : -StepSide);
		if (i >= 2 && i % 2 == 0 && NowT - StepSideAt < 0.6) continue;
		const FVector2D Dd = Dir.GetRotated(Ang);
		if (!Clear(At, At + Dd * Look)) continue;
		if (i >= 2 && i % 2 == 0) { StepSide = -StepSide; StepSideAt = NowT; }
		Open = Dd; bFound = true;
	}
	const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(Open.Y, Open.X));
	const float Yaw = FMath::FixedTurn(GetActorRotation().Yaw, WantYaw, TurnRate * Dt);
	const FVector2D Fw(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	// forward along its own nose, slower while it still turns (no sliding sideways)
	const float Align = FMath::Clamp(FVector2D::DotProduct(Fw, Open), 0.f, 1.f);
	const float Go = bFound ? Want * FMath::Lerp(0.25f, 1.f, Align * Align) : 0.f;
	Speed = FMath::FInterpTo(Speed, Go, Dt, Want > 400.f ? 5.f : 3.f);
	FVector2D N = At + Fw * Speed * Dt;
	if (Speed * Dt > 0.5f && !Clear(At, At + Fw * FMath::Max(Speed * Dt, 60.f))) { N = At; Speed = 0.f; }
	SetActorLocationAndRotation(FVector(N.X, N.Y, JeebFoes::Ground(N.X, N.Y)), FRotator(0.f, Yaw, 0.f));
	return bFound;
}

void ADeer::Startle(const FVector2D& From, bool bBolt, const FVector2D& HerdDir)
{
	if (IsDown() || !HasAuthority()) return;
	ThreatAt = From;
	if (bBolt && WillFight())
	{
		if (StateNow() != EDeerState::Chase && StateNow() != EDeerState::Strike) Attack(NearestKnight(GetWorld(), From, 600.f), TEXT("the pack goes in"));
		return;
	}
	if (bBolt)
	{
		HerdFlee = HerdDir;
		CalmT = 0.f;
		SetState(EDeerState::Flee, TEXT("the herd bolts"));
	}
	else if (StateNow() != EDeerState::Flee && StateNow() != EDeerState::Alert)
	{
		AlertD0 = FVector2D::Distance(From, FVector2D(GetActorLocation()));
		SetState(EDeerState::Alert, TEXT("the herd looks up"));
	}
}

void ADeer::TickMind(float Dt)
{
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	StateT += Dt;
	Tire.Tick(Dt);
#if !UE_BUILD_SHIPPING
	if (LabRole >= 0)   // (test pictures: no mind, a fixed part to play)
	{
		const FVector2D Me(GetActorLocation());
		if (LabRole == 0)
		{
			static const EDeerState Order[] = { EDeerState::Graze, EDeerState::Idle, EDeerState::Look, EDeerState::Alert };
			RepState = uint8(Order[FMath::FloorToInt(GetWorld()->GetTimeSeconds() / 6.f) % 4]);
			Speed = 0.f;
		}
		else if (LabRole == 1 || LabRole == 2)
		{
			if (FVector2D::Distance(Me, Goal) < 150.f) Goal = (FVector2D::Distance(Goal, LabA) < 10.f) ? LabB : LabA;
			RepState = uint8(LabRole == 1 ? EDeerState::Flee : EDeerState::Walk);
			Step((Goal - Me).GetSafeNormal(), LabRole == 1 ? D.RunSpeed : D.WalkSpeed, LabRole == 1 ? 420.f : 200.f, Dt);
		}
		else { Speed = 0.f; if (GetWorld()->GetTimeSeconds() > 16.f) Hp->ApplyDamage(999, nullptr, false); }
		if (FMath::FloorToInt(GetWorld()->GetTimeSeconds() / 4.f) != FMath::FloorToInt((GetWorld()->GetTimeSeconds() - Dt) / 4.f))
			UE_LOG(LogTemp, Log, TEXT("JEEBDEER lab %s role %d at %s yaw %.0f state %d speed %.0f; body %s, bounds %s r %.0f, seen %d, scale %.2f"), *GetName(), LabRole, *GetActorLocation().ToCompactString(), GetActorRotation().Yaw,
				int32(RepState), Speed, Body ? (Body->IsVisible() ? TEXT("visible") : TEXT("hidden")) : TEXT("NONE"), Body ? *Body->Bounds.Origin.ToCompactString() : TEXT("-"), Body ? Body->Bounds.SphereRadius : 0.f,
				Body && Body->WasRecentlyRendered(0.5f) ? 1 : 0, Scale());
		return;
	}
#endif
	if (bSleeping)   // nobody within reach: it stands where it is
	{
		Speed = 0.f;
		if (Stealth && Stealth->Mark() != 0) Stealth->Clear();
		if (StateNow() == EDeerState::Flee || StateNow() == EDeerState::Alert || StateNow() == EDeerState::Walk || StateNow() == EDeerState::Chase || StateNow() == EDeerState::Strike)
		{ Target = nullptr; AngryT = 0.f; SetState(EDeerState::Graze, TEXT("nobody near")); }
		return;
	}
	if (StateNow() == EDeerState::Chase || StateNow() == EDeerState::Strike) { TickFight(Dt); return; }
	const FVector2D Me(GetActorLocation());
	SenseT -= Dt;
	FVector2D At = ThreatAt; float Dist = 1.0e9f;
	bool bSensed = false;
	const bool bSenseNow = SenseT <= 0.f;
	if (bSenseNow) { SenseT = 0.2f; bSensed = Sense(At, Dist); if (bSensed) ThreatAt = At; }
	const EDeerState St = StateNow();

	if (St == EDeerState::Flee)
	{
		// away from whoever it ran from, with the herd; slower when badly hurt
		if (bSenseNow) { if (bSensed) CalmT = 0.f; }
		CalmT += Dt;
		const float Far = FVector2D::Distance(Me, ThreatAt);
		const float FleeMul = FMath::Max(0.5f, JeebTune::V().AnimalFleeMul) * Tire.FleeMul();   // (2026-11-23 owner: "run further away after being alerted": every animal runs this many times as long and as far as its Animals.csv Calm and Sight say)
		if (CalmT > D.Calm * FleeMul || (StateT > 4.f * FleeMul && Far > D.Sight * 2.2f * FleeMul && CalmT > 2.5f * FleeMul))
		{
			bGoHome = true;
			StateFor = Rand.FRandRange(4.f, 8.f);
			SetState(EDeerState::Look, TEXT("it has got away"));
			return;
		}
		FVector2D Away = (Me - ThreatAt).GetSafeNormal();
		if (Away.IsNearlyZero()) Away = FVector2D(GetActorForwardVector());
		const FVector2D Dir = (Away * 0.6f + HerdFlee * 0.4f).GetSafeNormal();
		const float Run = D.RunSpeed * (Hp->Cur * 2 < Hp->Max ? 0.8f : 1.f) * Tire.SpeedMul();
		if (!Step(Dir.IsNearlyZero() ? Away : Dir, Run, 520.f, Dt)) { StuckT += Dt; if (StuckT > 0.6f) { StuckT = 0.f; StepSide = -StepSide; HerdFlee = Away.GetRotated(Rand.FRandRange(-80.f, 80.f)); } }
		else StuckT = 0.f;
		return;
	}

	if (bSenseNow && bSensed)
	{
		if (Dist < D.FleeAt && WillFight())   // (wolves, bears, a fighting moose: they come for you, and the pack with them)
		{
			Attack(NearestKnight(GetWorld(), At, 300.f), TEXT("goes for a player"));
			if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, true);
			return;
		}
		if (Dist < D.FleeAt)
		{
			if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, true);
			else Startle(At, true, (Me - At).GetSafeNormal());
			return;
		}
		if (St != EDeerState::Alert)
		{
			AlertD0 = Dist;
			SetState(EDeerState::Alert, TEXT("notices a player"));
			if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, false);
			return;
		}
	}
	if (St == EDeerState::Alert)
	{
		// stands and watches, turning to face; bolts if he keeps coming (3 m nearer than when first noticed) or stays in plain view too long
		Speed = FMath::FInterpTo(Speed, 0.f, Dt, 6.f);
		const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(ThreatAt.Y - Me.Y, ThreatAt.X - Me.X));
		SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, WantYaw, 150.f * Dt), 0.f));
		if (bSenseNow && bSensed)
		{
			CalmT = 0.f;
			if (Dist < AlertD0 - 300.f || (StateT > 6.f && Dist < D.FleeAt * 1.5f))
			{
				if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, true);
				else Startle(At, true, (Me - At).GetSafeNormal());
				return;
			}
		}
		CalmT += Dt;
		if (CalmT > 4.f) { StateFor = Rand.FRandRange(2.f, 4.f); SetState(EDeerState::Look, TEXT("nothing there")); }
		return;
	}

	// (2026-12-09) no animal stays inside a town (it cannot walk or be chased in: Clear; this is the last net): straight home
	if (!bGoHome && JeebFoes::InTown(Me.X, Me.Y, 0.f)) { bGoHome = true; Goal = Home; SetState(EDeerState::Walk, TEXT("it is inside a town: goes home")); return; }
	// The quiet life: graze, stand, look round, amble to a new patch near the herd's home (or back to it after a flight)
	if (St == EDeerState::Walk)
	{
		const float Left = FVector2D::Distance(Me, Goal);
		const bool bFar = bGoHome && Left > D.Roam * 2.f;
		if (Left < 70.f || StateT > (bGoHome ? 240.f : 25.f)) { bGoHome = false; StateFor = Rand.FRandRange(6.f, 16.f); SetState(EDeerState::Graze, TEXT("there")); return; }
		if (!Step((Goal - Me).GetSafeNormal(), D.WalkSpeed * (bFar ? 1.7f : 1.f), 160.f, Dt)) { StuckT += Dt; if (StuckT > 2.f) { StuckT = 0.f; StateFor = 4.f; SetState(EDeerState::Idle, TEXT("no way through")); } }
		else StuckT = 0.f;
		return;
	}
	Speed = FMath::FInterpTo(Speed, 0.f, Dt, 6.f);
	if (StateT < StateFor) return;
	const float FromHome = FVector2D::Distance(Me, Home);
	const float R = Rand.FRand();
	if (bGoHome || FromHome > D.Roam * 1.3f || (St == EDeerState::Graze && R < 0.45f) || (St != EDeerState::Graze && R < 0.3f))
	{
		// a new patch: a few tries for clear, dry ground within the herd's range
		for (int32 t = 0; t < 6; ++t)
		{
			const float A = Rand.FRandRange(0.f, 2.f * PI), Rr = D.Roam * FMath::Sqrt(Rand.FRandRange(0.05f, 1.f));
			const FVector2D P = Home + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr;
			if (!bGoHome && FromHome < D.Roam && FVector2D::Distance(P, Me) > 900.f) continue;   // (a short amble, not a march across the meadow)
			if (JeebFoes::DeepWater(P.X, P.Y) || JeebWorld::InWater(P.X, P.Y)) continue;
			Goal = P;
			SetState(EDeerState::Walk, TEXT("ambles"));
			return;
		}
	}
	if (St == EDeerState::Graze) { StateFor = Rand.FRandRange(2.7f, 6.f); SetState(R < 0.72f ? EDeerState::Idle : EDeerState::Look, TEXT("lifts its head")); }
	else { StateFor = Rand.FRandRange(6.f, 16.f); SetState(EDeerState::Graze, TEXT("grazes")); }
	StateT = 0.f;
}

void ADeer::OnHurt(AActor* From)
{
	if (Hp->Cur <= 0) { Die(From); return; }
	// hit and still standing: the whole herd runs from whoever did it
	AKnightCharacter* K = HitterOf(From);
	const FVector2D Me(GetActorLocation());
	const FVector2D At = K ? FVector2D(K->GetActorLocation()) : (From ? FVector2D(From->GetActorLocation()) : Me - FVector2D(GetActorForwardVector()) * 500.f);
	// a cornered boar turns on whoever hurt it from close by (for a while); a fighter goes for whoever hurt it
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	if (K && D.Temper == 1 && FVector2D::Distance(At, Me) < 800.f) AngryT = 10.f;
	if (K && WillFight())
	{
		if (StateNow() != EDeerState::Chase && StateNow() != EDeerState::Strike) Attack(K, TEXT("is hurt and turns"));
		else Target = K;
		if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, true);
		return;
	}
	if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, At, true);
	else Startle(At, true, (Me - At).GetSafeNormal());
}

void ADeer::Die(AActor* From)
{
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	AKnightCharacter* K = HitterOf(From);
	const FVector2D Me(GetActorLocation());
	Speed = 0.f;
	DeadFor = 0.f;
	RespawnT = RespawnSecs;
	SetState(EDeerState::Dead, TEXT("is brought down"));
	// the rest of the herd runs
	if (ADeerHerds* H = Herds.Get()) H->Alarm(Herd, this, K ? FVector2D(K->GetActorLocation()) : Me, true);
	// Loot (the server's roll from Animals.csv), each thing lying beside the body
	TArray<FInvSlot> Items;
	int32 Ingots = 0;
	JeebFoes::RollLoot(D.Loot, Rand, Items, Ingots);
	// Meat and bones: how many, by the killer's Hunting level (HuntDrops.csv), each rolled on its own
	USkillComponent* KSk = K ? K->FindComponentByClass<USkillComponent>() : nullptr;
	const int32 HuntLv = KSk ? KSk->GetLevel(ESkillType::Hunting) : 1;
	int32 MeatN = 0, BoneN = 0;
	if (D.MeatId > 0) { MeatN = JeebFoes::HuntCount(D.DropTable, HuntLv, Rand); Items.Add(FInvSlot(D.MeatId, MeatN)); }
	if (D.BonesId > 0) { BoneN = JeebFoes::HuntCount(D.DropTable, HuntLv, Rand); Items.Add(FInvSlot(D.BonesId, BoneN)); }
	UDeedsComponent::NoteLoot(K, D.Key, Items);   // (2026-12-08: the keepsakes, Deeds.h)
	FString What;
	const FVector2D Side(-GetActorForwardVector().Y, GetActorForwardVector().X);
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FVector2D P = Me + Side * (105.f * Scale()) + FVector2D(GetActorForwardVector()) * ((i - (Items.Num() - 1) * 0.5f) * 70.f);   // (behind its back as it lies: its legs point the other way)
		if (ALootDrop* Drop = GetWorld()->SpawnActor<ALootDrop>(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)), FRotator::ZeroRotator))
			Drop->Setup(ELootLook::Item, TArray<FInvSlot>{ Items[i] }, 0);
		What += FString::Printf(TEXT("%s%d %s"), i ? TEXT(", ") : TEXT(""), Items[i].Count, *JeebItems::ItemName(Items[i].Id));
	}
	// (2026-11-26) A stag's antlers have points (JeebRecords.h: mean 8, a trophy at 14): counted for the killer's records and the boards
	if (K && D.Key == FName(TEXT("Stag")) && Items.ContainsByPredicate([](const FInvSlot& S) { return S.Id == JeebItems::MaterialId(EItemType::Antlers); }))
	{
		const float Points = JeebRecords::RollSize(JeebRecords::S_Antlers);
		FString Key, Who, Note;
		JeebRecords::WhoIs(K, Key, Who);
		JeebRecords::Record(GetWorld(), Key, Who, JeebRecords::S_Antlers, Points, Note);
		if (USkillComponent* Sk = K->FindComponentByClass<USkillComponent>())
			Sk->Say(5.f, FColor(255, 215, 90), FString::Printf(TEXT("Its antlers carry %d points.%s%s"), FMath::RoundToInt(Points), Note.IsEmpty() ? TEXT("") : TEXT(" "), *Note));
	}
	// The kill's XP: Archery from range, Attack up close (the XP for every hit came with the hits)
	const bool bRanged = K && FVector2D::Distance(FVector2D(K->GetActorLocation()), Me) > 450.f;
	if (USkillComponent* Sk = K ? K->FindComponentByClass<USkillComponent>() : nullptr)
	{
		if (D.XP > 0) Sk->AddXP(bRanged ? ESkillType::Archery : ESkillType::Attack, D.XP);
		if (D.HuntXP > 0) Sk->AddXP(ESkillType::Hunting, D.HuntXP);
		Sk->Say(4.f, FColor(255, 210, 120), D.XP > 0 ? FString::Printf(TEXT("You brought down a %s! (+%d %s XP)"), *D.Name, D.XP, bRanged ? TEXT("Archery") : TEXT("Attack"))
			: FString::Printf(TEXT("You brought down a %s!"), *D.Name));
	}
	UE_LOG(LogTemp, Log, TEXT("JEEBDEER %s (%s, herd %d) brought down by %s at %.0f %.0f: drops %s (meat %d, bones %d at Hunting %d); +%d %s XP, +%d Hunting XP; back in %.0f s"), *D.Name, *GetName(), Herd,
		K ? *K->GetName() : TEXT("nobody"), Me.X, Me.Y, What.IsEmpty() ? TEXT("nothing") : *What, MeatN, BoneN, HuntLv, K ? D.XP : 0, bRanged ? TEXT("Archery") : TEXT("Attack"), K ? D.HuntXP : 0, RespawnSecs);
	AEagle::OnKill(GetWorld(), FVector(Me.X, Me.Y, JeebFoes::Ground(Me.X, Me.Y)));   // (2026-11-26) an eagle nearby may come down to the body
	if (AActor* By = K ? static_cast<AActor*>(K) : From)
	{
		UQuestComponent::OnFoeBeaten(By, *D.Key.ToString());
		if (!D.Group.IsNone() && D.Group != D.Key) UQuestComponent::OnFoeBeaten(By, *D.Group.ToString());
	}
}

void ADeer::TickDown(float Dt)
{
	Speed = 0.f;
	RespawnT -= Dt;
	if (DeadFor > 21.6f && !IsHidden()) SetActorHiddenInGame(true);   // (it has sunk away: TickLook)
	if (RespawnT > 0.f) return;
	// back at the herd's home, but never where a player could watch it appear
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		if (FVector2D::Distance(FVector2D(It->GetActorLocation()), Home) < 6000.f) { RespawnT = 2.f; return; }
	Rise();
}

void ADeer::Rise()
{
	const JeebFoes::FAnimalDef& D = DefOf(RepKind);
	FVector2D P = Home;
	for (int32 t = 0; t < 8; ++t)
	{
		const float A = Rand.FRandRange(0.f, 2.f * PI);
		const FVector2D Q = Home + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rand.FRandRange(150.f, D.Roam * 0.6f);
		if (ADeerHerds::GoodGround(GetWorld(), Q, 400.f)) { P = Q; break; }
	}
	Hp->Reset();
	Hp->Cur = Hp->Max;
	DeadFor = 0.f; Fall = 0.f; CalmT = 0.f; bGoHome = false; Tire.Reset();
	Target = nullptr; AngryT = 0.f; CoolT = 0.f;
	SetActorLocationAndRotation(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)), FRotator(0.f, Rand.FRandRange(0.f, 360.f), 0.f));
	SetActorHiddenInGame(false);
	StateFor = Rand.FRandRange(4.f, 10.f);
	SetState(EDeerState::Graze, TEXT("a new one has come"));
	ForceNetUpdate();
}

// ---------------------------------------------------------------------------------------------- the herds

ADeerHerds::ADeerHerds()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = false;   // (the animals replicate on their own; players' machines keep this only for the test's log)
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool ADeerHerds::GoodGround(UWorld* World, const FVector2D& P, float MaxSpread, float TownMargin)
{
	if (!InWorld(P, 3000.f)) return false;
	if (JeebFoes::InTown(P.X, P.Y, TownMargin)) return false;
	if (JeebWorld::InWater(P.X, P.Y) || JeebFoes::DeepWater(P.X, P.Y)) return false;
	float Half = 0.f;
	const float Rd = JeebWorld::RiverDistance(P.X, P.Y, Half);   // (call, then compare: ReviewLessons "Code pitfalls")
	if (Rd - Half < 1500.f) return false;
	if (NearRoad(P.X, P.Y, 1500.f) && JeebTerrain::PathClearance(P.X, P.Y) < 1500.f) return false;
	float Lo = JeebFoes::Ground(P.X, P.Y), Hi = Lo;
	for (int32 a = 0; a < 8; ++a)
	{
		const FVector2D Q = P + FVector2D(FMath::Cos(a * PI / 4.f), FMath::Sin(a * PI / 4.f)) * 700.f;
		if (JeebWorld::InWater(Q.X, Q.Y) || JeebFoes::DeepWater(Q.X, Q.Y)) return false;
		const float H = JeebFoes::Ground(Q.X, Q.Y);
		Lo = FMath::Min(Lo, H); Hi = FMath::Max(Hi, H);
	}
	if (Hi - Lo > MaxSpread) return false;
	if (Lo < JeebWorld::RiverLevel + 60.f) return false;   // (not on a beach or a river flat)
	if (World)
	{
		FCollisionObjectQueryParams Obj;
		Obj.AddObjectTypesToQuery(ECC_WorldStatic);
		const FVector C(P.X, P.Y, JeebFoes::Ground(P.X, P.Y) + 220.f);
		if (World->OverlapAnyTestByObjectType(C, FQuat::Identity, Obj, FCollisionShape::MakeSphere(160.f))) return false;
	}
	return true;
}

void ADeerHerds::BeginPlay()
{
	Super::BeginPlay();
	bool bTest = false, bLab = false;
#if !UE_BUILD_SHIPPING
	bTest = FParse::Param(FCommandLine::Get(), TEXT("JeebDeerTest"));
	bLab = FCString::Strifind(FCommandLine::Get(), TEXT("DeerLab=")) != nullptr;
#endif
	const bool bServer = HasAuthority() && GetNetMode() != NM_Client;
	if (JeebTownLab::Active() || (JeebHit::InMoveLab(GetWorld()) && !bLab)) { SetActorTickEnabled(false); return; }
	// (the herds are placed a moment later, from Tick: overlap tests made in the same frame as the world build do not see the trees and
	// rocks that were just made, ReviewLessons 2026-11-19)
	bWantBuild = bServer;
	if (!bServer && !bTest) SetActorTickEnabled(false);
}

void ADeerHerds::SpawnHerd(FName Key, int32 Kind, const FVector2D& Home, int32 Count, int32 Seed)
{
	FRandomStream R(Seed);
	FHerd H;
	H.Key = Key; H.Kind = Kind; H.Home = Home; H.Origin = Home;
	const int32 HerdIdx = Herds.Num();
	float TestRespawn = 0.f;
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("DeerRespawn="), TestRespawn);   // (tests: a quicker respawn)
#endif
	for (int32 i = 0; i < Count; ++i)
	{
		FVector2D P = Home;
		for (int32 t = 0; t < 10; ++t)
		{
			const float A = 2.f * PI * (i + R.FRandRange(-0.3f, 0.3f)) / Count, Rr = R.FRandRange(250.f, 750.f);
			P = Home + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr;
			FCollisionObjectQueryParams Obj;
			Obj.AddObjectTypesToQuery(ECC_WorldStatic);
			if (!JeebFoes::DeepWater(P.X, P.Y) && !GetWorld()->OverlapAnyTestByObjectType(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y) + 150.f), FQuat::Identity, Obj, FCollisionShape::MakeSphere(70.f))) break;
			P = Home;
		}
		const FTransform Xf(FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)));
		ADeer* Dr = GetWorld()->SpawnActorDeferred<ADeer>(ADeer::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Dr) continue;
		Dr->SetupDeer(Kind, HerdIdx, this, Home, Seed * 31 + i * 7 + 1, i == 0 ? 1.06f : R.FRandRange(0.92f, 1.04f));   // (the first is the big one)
		if (TestRespawn > 0.f) Dr->RespawnSecs = TestRespawn;
		Dr->FinishSpawning(Xf);
		H.Deer.Add(Dr);
	}
	Herds.Add(H);
}

// Where a kind may live (AnimalHerds.csv Biome, 2026-12-09): words joined by "+", all of which must hold.
//   any (or blank), north (THE FROZEN NORTH and the land north of it and of Silver Point's foot), south (well south of Oak Hill),
//   woods (trees stand round it), open (no trees over it), wet (within 130 m of a river or lake), high (mountains and rocky hills allowed)
namespace
{
	struct FBiome
	{
		bool bNorth = false, bSouth = false, bWoods = false, bOpen = false, bWet = false, bHigh = false;
		explicit FBiome(const FString& S)
		{
			TArray<FString> Words;
			S.ParseIntoArray(Words, TEXT("+"));
			for (FString W : Words)
			{
				W.TrimStartAndEndInline();
				bNorth |= W == TEXT("north"); bSouth |= W == TEXT("south"); bWoods |= W == TEXT("woods");
				bOpen |= W == TEXT("open"); bWet |= W == TEXT("wet"); bHigh |= W == TEXT("high");
			}
		}
		static bool North(const FVector2D& P)
		{
			static const int32 Zone = JeebPvp::Zones().IndexOfByPredicate([](const JeebPvp::FZone& Z) { return Z.Name == TEXT("Snowy North"); });
			return P.X > 45000.f || (Zone != INDEX_NONE && JeebPvp::Zones()[Zone].Contains(P.X, P.Y));
		}
		static float Trees(const FVector2D& P)   // the share of nine spots within 12 m that stand under a canopy
		{
			int32 N = JeebCanopy::Cover(P.X, P.Y) > 0.2f ? 1 : 0;
			for (int32 a = 0; a < 8; ++a) N += JeebCanopy::Cover(P.X + FMath::Cos(a * PI / 4.f) * 1200.f, P.Y + FMath::Sin(a * PI / 4.f) * 1200.f) > 0.2f ? 1 : 0;
			return N / 9.f;
		}
		bool Fits(const FVector2D& P) const
		{
			if (bNorth && !North(P)) return false;
			if (bSouth && P.X > JeebOakHill::PosX - 30000.f) return false;
			if (bWet && JeebWorld::WaterEdge(P.X, P.Y) > 13000.f) return false;
			if (bWoods || bOpen)
			{
				const float T = Trees(P);
				if (bWoods && T < 0.3f) return false;
				if (bOpen && T > 0.15f) return false;
			}
			return true;
		}
	};
}

void ADeerHerds::Build()
{
	const double T0 = FPlatformTime::Seconds();
	const TArray<JeebFoes::FHerdDef>& Defs = JeebFoes::Herds();
	TArray<FVector2D> Camps;
	for (TActorIterator<AFoeCamps> It(GetWorld()); It; ++It) for (const AFoeCamps::FCamp& C : It->GetCamps()) Camps.Add(C.At);
	// (2026-12-09, the placement fix) Spacing is per kind. The old rule kept every herd 250 m from EVERY other herd: 21 such circles
	// cover 4.1 km2, more than the whole 3.9 km2 map, so the 19 stag herds placed first left room for nothing else (0 wolves, bears,
	// boar, moose and wild foxes). Now two herds of the SAME animal keep Apart, herds of different animals only 60 m.
	enum { R_Biome, R_Hills, R_Near, R_Camp, R_Ground, R_Count };
	int32 Why[R_Count] = {};
	auto Ok = [&](const FVector2D& P, int32 Kind, float Apart, float Others, float MaxSpread, float TownMargin) -> bool
	{
		for (const FHerd& H : Herds) if (FVector2D::DistSquared(H.Home, P) < FMath::Square(H.Kind == Kind ? Apart : Others)) { ++Why[R_Near]; return false; }
		for (const FVector2D& C : Camps) if (FVector2D::DistSquared(C, P) < FMath::Square(9000.f)) { ++Why[R_Camp]; return false; }
		if (!GoodGround(GetWorld(), P, MaxSpread, TownMargin)) { ++Why[R_Ground]; return false; }
		return true;
	};
	const FVector2D Plaza(JeebOakHill::PosX, JeebOakHill::PosY);
	int32 Total = 0, Short = 0;
	TArray<int32> KindHerds, KindAnimals;
	KindHerds.SetNumZeroed(JeebFoes::Animals().Num()); KindAnimals.SetNumZeroed(JeebFoes::Animals().Num());
	for (int32 d = 0; d < Defs.Num(); ++d)
	{
		const JeebFoes::FHerdDef& D = Defs[d];
		const JeebFoes::FAnimalDef& A = DefOf(D.Animal);
		// the animals that attack live further from the towns: 150 m past a town's edge (the others 70 m)
		const float TownMargin = A.Temper >= 2 ? 15000.f : 7000.f;
		FRandomStream R(9101 + d * 53);
		if (!D.bWild)
		{
			// the nearest good ground to its spot, on fixed rings
			bool bFound = false;
			FVector2D At = D.Near;
			FMemory::Memzero(Why);
			for (int32 Pass = 0; Pass < 2 && !bFound; ++Pass)
				for (float Rr = 0.f; Rr <= 30000.f && !bFound; Rr += 400.f)   // (2026-12-10: out to 300 m, was 80: OakFar found nothing within 150)
				{
					const int32 N = Rr < 1.f ? 1 : FMath::Max(6, FMath::RoundToInt(2.f * PI * Rr / 500.f));
					for (int32 k = 0; k < N; ++k)
					{
						const float Ang = 2.f * PI * k / N + Rr * 0.00041f;
						const FVector2D P = D.Near + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rr;
						if (Ok(P, D.Animal, 12000.f, 6000.f, Pass == 0 ? 200.f : 380.f, TownMargin)) { At = P; bFound = true; break; }
					}
				}
			if (!bFound) { ++Short; UE_LOG(LogTemp, Error, TEXT("JEEBDEER CHECK FAIL %s: no good ground within 300 m of its spot (%.0f %.0f); left out; turned down: %d too near a herd, %d near a camp, %d poor ground (town, road, water, slope, trees)"), *D.Key.ToString(), D.Near.X, D.Near.Y, Why[R_Near], Why[R_Camp], Why[R_Ground]); continue; }
			const int32 Count = R.RandRange(D.Min, D.Max);
			SpawnHerd(D.Key, D.Animal, At, Count, 9101 + d * 53);
			Total += Count; ++KindHerds[D.Animal]; KindAnimals[D.Animal] += Count;
			UE_LOG(LogTemp, Log, TEXT("JEEBDEER herd %s at %.0f %.0f (%.0f m north, %.0f m east of Oak Hill's plaza; %.0f m from its spot): %d %s"), *D.Key.ToString(), At.X, At.Y,
				(At.X - Plaza.X) / 100.f, (At.Y - Plaza.Y) / 100.f, FVector2D::Distance(At, D.Near) / 100.f, Count, *A.Name);
			continue;
		}
		// wild herds: spread over the kind's own country (Biome), off the mountains and the rocky hills unless it says "high"
		const FBiome Biome(D.Biome);
		for (int32& W : Why) W = 0;
		int32 Made = 0, Tries = 0;
		// two rounds: the full rule, then (only if the kind is still short) half the spacing to its own kind and rougher ground
		for (int32 Round = 0; Round < 2 && Made < D.Herds; ++Round)
			for (int32 Try = 0; Try < 6000 && Made < D.Herds; ++Try)
			{
				++Tries;
				const FVector2D P(R.FRandRange(JeebWorld::MinX + 6000.f, JeebWorld::MaxX - 6000.f), R.FRandRange(JeebWorld::MinY + 6000.f, JeebWorld::MaxY - 6000.f));
				if (!Biome.Fits(P)) { ++Why[R_Biome]; continue; }
				if (!Biome.bHigh && (JeebWorld::MountainMask(P) > 0.25f || JeebWorld::RockMask(P) > 0.35f)) { ++Why[R_Hills]; continue; }
				if (!Ok(P, D.Animal, Round == 0 ? D.Apart : D.Apart * 0.5f, 6000.f, (Biome.bHigh ? 420.f : 220.f) * (Round == 0 ? 1.f : 1.5f), TownMargin)) continue;
				const int32 Count = R.RandRange(D.Min, D.Max);
				const FName Key(*FString::Printf(TEXT("%s%d"), *D.Key.ToString(), Made + 1));
				SpawnHerd(Key, D.Animal, P, Count, 9101 + d * 53 + Made * 17);
				Herds.Last().Range = D.Range;
				Herds.Last().DriftT = R.FRandRange(60.f, 240.f);
				++Made; Total += Count; ++KindHerds[D.Animal]; KindAnimals[D.Animal] += Count;
				UE_LOG(LogTemp, Log, TEXT("JEEBDEER herd %s at %.0f %.0f (%.0f m north, %.0f m east of Oak Hill's plaza): %d %s"), *Key.ToString(), P.X, P.Y,
					(P.X - Plaza.X) / 100.f, (P.Y - Plaza.Y) / 100.f, Count, *A.Name);
			}
		// the check (the last run placed 0 of most kinds and nothing said so loudly): under half its herds is a FAIL
		const bool bFail = Made * 2 < D.Herds;
		Short += bFail ? 1 : 0;
		const FString Line = FString::Printf(TEXT("JEEBDEER CHECK %s %s: %d of %d wild herds (biome \"%s\", %.0f m apart) in %d tries; turned down: %d not its country, %d mountain or rock, %d too near a herd, %d near a camp, %d poor ground"),
			bFail ? TEXT("FAIL") : (Made < D.Herds ? TEXT("SHORT") : TEXT("PASS")), *D.Key.ToString(), Made, D.Herds, *D.Biome, D.Apart / 100.f, Tries, Why[R_Biome], Why[R_Hills], Why[R_Near], Why[R_Camp], Why[R_Ground]);
		if (bFail) { UE_LOG(LogTemp, Error, TEXT("%s"), *Line); }
		else { UE_LOG(LogTemp, Log, TEXT("%s"), *Line); }
	}
	FString Counts;
	for (int32 k = 0; k < KindHerds.Num(); ++k) Counts += FString::Printf(TEXT("%s%s %d in %d"), k ? TEXT(", ") : TEXT(""), *DefOf(k).Key.ToString(), KindAnimals[k], KindHerds[k]);
	UE_LOG(LogTemp, Log, TEXT("JEEBDEER counts (animals in herds): %s"), *Counts);
	UE_LOG(LogTemp, Log, TEXT("JEEBDEER %d animals in %d herds, placed in %.1f ms"), Total, Herds.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
	if (Short > 0) { UE_LOG(LogTemp, Error, TEXT("JEEBDEER CHECK placement FAIL: %d herd rows got under half their herds (see the CHECK FAIL lines)"), Short); }
	else { UE_LOG(LogTemp, Log, TEXT("JEEBDEER CHECK placement PASS: every herd row has at least half its herds")); }
	{   // (2026-11-26) the eagles fly over the herds' homes (Eagle.cpp)
		TArray<FVector2D> Homes;
		for (const FHerd& H : Herds) Homes.Add(H.Home);
		AEagle::SpawnAll(GetWorld(), Homes);
	}
}

void ADeerHerds::Alarm(int32 Herd, const ADeer* By, const FVector2D& From, bool bBolt)
{
	if (!Herds.IsValidIndex(Herd)) return;
	const FVector2D Src = By ? FVector2D(By->GetActorLocation()) : From;
	FVector2D Mid = FVector2D::ZeroVector; int32 N = 0;
	for (const TWeakObjectPtr<ADeer>& D : Herds[Herd].Deer) if (D.IsValid() && !D->IsDown()) { Mid += FVector2D(D->GetActorLocation()); ++N; }
	if (N == 0) return;
	Mid /= float(N);
	FVector2D Dir = (Mid - From).GetSafeNormal();
	if (Dir.IsNearlyZero()) Dir = (Src - From).GetSafeNormal();
	// (copy the list: Startle may log, never changes the herd)
	for (const TWeakObjectPtr<ADeer>& D : Herds[Herd].Deer)
		if (D.IsValid() && !D->IsDown() && FVector2D::Distance(FVector2D(D->GetActorLocation()), Src) < 4500.f) D->Startle(From, bBolt, Dir);
}

void ADeerHerds::TickSleep()
{
	TArray<FVector2D> Players;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) Players.Add(FVector2D(It->GetActorLocation()));
	for (FHerd& H : Herds)
	{
		if (H.Key == TEXT("Lab")) continue;   // (test pictures: always awake)
		float Near = 1.0e9f;
		for (const FVector2D& P : Players)
		{
			Near = FMath::Min(Near, FVector2D::Distance(P, H.Home));
			for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid()) Near = FMath::Min(Near, FVector2D::Distance(P, FVector2D(D->GetActorLocation())));
		}
		const bool bAwake = H.bAwake ? Near < SleepRange + 2000.f : Near < SleepRange;
		if (bAwake != H.bAwake)
		{
			H.bAwake = bAwake;
			if (Near < 1.0e8f) { UE_LOG(LogTemp, Log, TEXT("JEEBDEER herd %s %s (nearest player %.0f m)"), *H.Key.ToString(), bAwake ? TEXT("wakes") : TEXT("sleeps"), Near / 100.f); }   // (not the first pass on an empty server)
		}
		for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid()) D->SetSleeping(!bAwake);
		// (2026-12-09) a roaming herd (AnimalHerds.csv Range): every few minutes, while it is quiet, its home moves to other good ground
		// within Range of its first spot. Awake, the animals walk there; asleep (nobody within 180 m of it or of the new place) they are there.
		if (H.Range > 0.f && (H.DriftT -= 0.5f) <= 0.f)
		{
			H.DriftT = FMath::FRandRange(100.f, 260.f);
			bool bQuiet = true;
			for (const TWeakObjectPtr<ADeer>& D : H.Deer)
				if (D.IsValid()) { const EDeerState S = D->StateNow(); bQuiet &= !(S == EDeerState::Flee || S == EDeerState::Alert || S == EDeerState::Chase || S == EDeerState::Strike); }
			for (int32 t = 0; t < 6 && bQuiet; ++t)
			{
				const float A = FMath::FRandRange(0.f, 2.f * PI);
				const FVector2D Q = H.Origin + FVector2D(FMath::Cos(A), FMath::Sin(A)) * H.Range * FMath::Sqrt(FMath::FRandRange(0.05f, 1.f));
				if (FVector2D::Distance(Q, H.Home) < 2500.f || !GoodGround(GetWorld(), Q, 420.f, DefOf(H.Kind).Temper >= 2 ? 15000.f : 7000.f)) continue;
				bool bFree = true;
				for (const FHerd& O : Herds) bFree &= (&O == &H) || FVector2D::DistSquared(O.Home, Q) > FMath::Square(6000.f);
				if (!bAwake) for (const FVector2D& P : Players) bFree &= FVector2D::DistSquared(P, Q) > FMath::Square(SleepRange + 2000.f);
				if (!bFree) continue;
				UE_LOG(LogTemp, Log, TEXT("JEEBDEER herd %s moves on %.0f m to %.0f %.0f (%.0f m from its first spot; %s)"), *H.Key.ToString(), FVector2D::Distance(Q, H.Home) / 100.f, Q.X, Q.Y,
					FVector2D::Distance(Q, H.Origin) / 100.f, bAwake ? TEXT("walking: players are near") : TEXT("unseen"));
				H.Home = Q;
				int32 i = 0;
				for (const TWeakObjectPtr<ADeer>& D : H.Deer)
				{
					if (!D.IsValid()) continue;
					D->Home = Q;
					++i;
					if (D->IsDown()) continue;
					if (bAwake) { D->bGoHome = true; continue; }
					const float Ang = 2.4f * i;
					const FVector2D P = Q + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * (250.f + 110.f * i);
					D->SetActorLocation(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y)));
					D->Goal = P; D->SendMove();
				}
				break;
			}
		}
	}
}

#if !UE_BUILD_SHIPPING
// ===================================================================================================
// Test helpers (test builds only, never Shipping).
//  -DeerLab=X_Y_Yaw (with -JeebShot -ShotEyes=...): no herds; four stags with fixed parts at that spot for pictures and films: one standing
//   that goes through graze, idle, look, alert every 6 s; one running laps along a 30 m line (Yaw); one walking laps beside it; one that
//   falls at 16 s.
//  jeeb.Test.GoDeer N (console, single player): puts you 30 m from herd N, facing it.
//  -JeebDeerTest (a world server and one or two players' machines): the server stands the first player far from a herd (does it graze?),
//   then 22 m in front (does it look up?), then 9 m (does the whole herd bolt, and get away?), shoots a stag with a real arrow from the
//   player and finishes it with the player's own damage call (falls, loot, XP), waits for it to come back. A second player stands by and
//   watches. Every step logs JEEBDEERTEST PASS or FAIL; players' machines log what reaches them (JEEBDEERCLIENT) and take pictures.
// ===================================================================================================
static TAutoConsoleVariable<int32> CVarGoDeer(TEXT("jeeb.Test.GoDeer"), 0, TEXT("Test builds, single player: N puts you 30 m from herd N (1 = the first in AnimalHerds.csv), facing it."));

void ADeerHerds::BuildLab()
{
	FString V;
	FParse::Value(FCommandLine::Get(), TEXT("DeerLab="), V, false);
	TArray<FString> P;
	V.ParseIntoArray(P, TEXT("_"));
	if (P.Num() < 2 || JeebFoes::Animals().Num() == 0) return;
	const FVector2D At(FCString::Atof(*P[0]), FCString::Atof(*P[1]));
	const float Yaw = P.Num() > 2 ? FCString::Atof(*P[2]) : 0.f;
	const FVector2D Fw(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), Rt(-Fw.Y, Fw.X);
	// (2026-11-24) -DeerLabKind=Wolf: the lab holds that Animals.csv row instead of the first
	int32 LabKind = 0;
	FString KindKey;
	if (FParse::Value(FCommandLine::Get(), TEXT("DeerLabKind="), KindKey))
		for (int32 k = 0; k < JeebFoes::Animals().Num(); ++k) if (JeebFoes::Animals()[k].Key.ToString() == KindKey) LabKind = k;
	FHerd H; H.Key = TEXT("Lab"); H.Home = At;
	const FVector2D Spots[4] = { At, At + Rt * 500.f - Fw * 1500.f, At + Rt * 900.f - Fw * 800.f, At - Rt * 450.f };
	for (int32 i = 0; i < 4; ++i)
	{
		const FTransform Xf(FRotator(0.f, i == 0 ? Yaw + 90.f : i == 3 ? Yaw + 60.f : Yaw, 0.f), FVector(Spots[i].X, Spots[i].Y, JeebFoes::Ground(Spots[i].X, Spots[i].Y)));
		ADeer* Dr = GetWorld()->SpawnActorDeferred<ADeer>(ADeer::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Dr) continue;
		Dr->SetupDeer(LabKind, 0, this, At, 500 + i, i == 0 ? 1.06f : 1.f);
		Dr->LabRole = i;
		Dr->LabA = Spots[i]; Dr->LabB = Spots[i] + Fw * 3000.f;
		Dr->FinishSpawning(Xf);
		Dr->Goal = Dr->LabB;
		H.Deer.Add(Dr);
	}
	Herds.Add(H);
	if (FParse::Param(FCommandLine::Get(), TEXT("EagleLab"))) AEagle::SpawnLab(GetWorld(), At, Fw);   // (2026-11-26) two low eagles for pictures; the falling stag's body brings one down
	UE_LOG(LogTemp, Log, TEXT("JEEBDEER lab: four stags at %.0f %.0f (ground %.0f), laps toward yaw %.0f"), At.X, At.Y, JeebFoes::Ground(At.X, At.Y), Yaw);
}

#include "Projectile.h"
#include "KnightGameMode.h"
#include "KnightPlayerController.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"

struct FDeerTestDriver
{
	static void Log(const FString& S) { UE_LOG(LogTemp, Log, TEXT("JEEBDEERTEST %s"), *S); }
	static void Place(AKnightCharacter* K, const FVector2D& P, const FVector2D& LookAt)
	{
		if (!K) return;
		const FRotator R(0.f, FMath::RadiansToDegrees(FMath::Atan2(LookAt.Y - P.Y, LookAt.X - P.X)), 0.f);
		K->TeleportTo(FVector(P.X, P.Y, JeebFoes::Ground(P.X, P.Y) + 120.f), R, false, true);
		if (APlayerController* PC = Cast<APlayerController>(K->GetController())) PC->ClientSetRotation(FRotator(-6.f, R.Yaw, 0.f));
	}
	static FString States(const ADeerHerds::FHerd& H, const FVector2D& From)
	{
		static const TCHAR* const Names[] = { TEXT("graze"), TEXT("idle"), TEXT("look"), TEXT("walk"), TEXT("alert"), TEXT("flee"), TEXT("dead"), TEXT("chase"), TEXT("strike") };
		FString S;
		for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid()) S += FString::Printf(TEXT(" [%s %.0f m hp %d]"), Names[uint8(D->StateNow())], FVector2D::Distance(FVector2D(D->GetActorLocation()), From) / 100.f, D->Hp->Cur);
		return S;
	}
	static int32 Count(const ADeerHerds::FHerd& H, EDeerState S) { int32 N = 0; for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid() && D->StateNow() == S) ++N; return N; }
	static int32 Alive(const ADeerHerds::FHerd& H) { int32 N = 0; for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid() && !D->IsDown()) ++N; return N; }
	static FVector2D Mid(const ADeerHerds::FHerd& H) { FVector2D M(0, 0); int32 N = 0; for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid() && !D->IsDown()) { M += FVector2D(D->GetActorLocation()); ++N; } return N ? M / float(N) : H.Home; }
	static ADeer* Nearest(const ADeerHerds::FHerd& H, const FVector2D& P) { ADeer* B = nullptr; float Bd = 1.0e18f; for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid() && !D->IsDown()) { const float Dd = FVector2D::DistSquared(FVector2D(D->GetActorLocation()), P); if (Dd < Bd) { Bd = Dd; B = D.Get(); } } return B; }
	static int32 DropsNear(UWorld* W, const FVector& P, float R, FString* What)
	{
		int32 N = 0;
		for (TActorIterator<ALootDrop> It(W); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), P) < R) { ++N; if (What) *What += FString::Printf(TEXT(" [%s]"), *It->Describe()); }
		return N;
	}

	static void Server(ADeerHerds* C, float Dt)
	{
		static TWeakObjectPtr<AKnightCharacter> P1, P2;
		static TWeakObjectPtr<ADeer> Prey;
		static float StageT = 0.f, Far0 = 0.f;
		static int32 Passes = 0, Fails = 0, XP0 = 0, Hp0 = 0, Phase = 0;
		static FVector PreyAt = FVector::ZeroVector;
		C->TestClock += Dt; StageT += Dt;
		if (C->TestClock < C->TestNext || C->Herds.Num() == 0) return;
		UWorld* W = C->GetWorld();
		auto Next = [&](float Wait) { ++C->TestStage; StageT = 0.f; Phase = 0; C->TestNext = C->TestClock + Wait; };
		auto Check = [&](bool bOk, const FString& What) { Log(FString::Printf(TEXT("%s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What)); (bOk ? Passes : Fails)++; };
		AKnightCharacter* K = P1.Get();
		ADeerHerds::FHerd& H = C->Herds[0];
		const int32 Want = FMath::Max(1, []() { int32 N = 1; FParse::Value(FCommandLine::Get(), TEXT("DeerTestPlayers="), N); return N; }());
		const FVector2D HerdMid = Mid(H);
		switch (C->TestStage)
		{
		case 0:
		{
			TArray<AKnightCharacter*> Ks;
			for (TActorIterator<AKnightCharacter> It(W); It; ++It) if (It->GetController()) Ks.Add(*It);
			if ((Ks.Num() < Want && C->TestClock < 150.f) || Ks.Num() == 0) { C->TestNext = C->TestClock + 1.f; StageT = 0.f; return; }
			if (StageT < 8.f) return;
			P1 = Ks[0]; P2 = Ks.Num() > 1 ? Ks[1] : nullptr;
			int32 All = 0, Asleep = 0;
			for (const ADeerHerds::FHerd& Hh : C->Herds) for (const TWeakObjectPtr<ADeer>& D : Hh.Deer) if (D.IsValid()) { ++All; Asleep += D->IsSleeping() ? 1 : 0; }
			Log(FString::Printf(TEXT("start: %d players, %d herds, %d animals, %d asleep; herd %s at %.0f %.0f:%s"), Ks.Num(), C->Herds.Num(), All, Asleep, *H.Key.ToString(), H.Home.X, H.Home.Y, *States(H, H.Home)));
			Check(All > 0, FString::Printf(TEXT("%d animals in %d herds"), All, C->Herds.Num()));
			Next(0.5f); return;
		}
		case 1:   // far off (70 m), standing still: the herd grazes on
		{
			const FVector2D Away = (FVector2D(JeebOakHill::PosX, JeebOakHill::PosY) - H.Home).GetSafeNormal();
			Place(K, H.Home + Away * 7000.f, H.Home);
			if (P2.IsValid()) Place(P2.Get(), H.Home + Away * 7000.f + FVector2D(-Away.Y, Away.X) * 400.f, H.Home);
			Next(8.f); return;
		}
		case 2:
			Check(Count(H, EDeerState::Flee) == 0 && Count(H, EDeerState::Alert) == 0 && Alive(H) == H.Deer.Num(), FString::Printf(TEXT("players 70 m off: the herd is awake and calm:%s"), *States(H, FVector2D(K->GetActorLocation()))));
			{
				ADeer* D = Nearest(H, FVector2D(K->GetActorLocation()));
				if (!D) { C->TestStage = 900; return; }
				// 24 m in front of the nearest: inside its sight, outside the distance it bolts at
				const FVector2D Dp(D->GetActorLocation()), Fw(D->GetActorForwardVector());
				Place(K, Dp + Fw * 2400.f, Dp);
				Prey = D;
			}
			Next(0.2f); return;
		case 3:
			if (Count(H, EDeerState::Alert) > 0) { Check(true, FString::Printf(TEXT("a player 24 m in front: it looks up after %.1f s, and %d of %d watch:%s"), StageT, Count(H, EDeerState::Alert), Alive(H), *States(H, FVector2D(K->GetActorLocation())))); Next(1.5f); return; }
			if (Count(H, EDeerState::Flee) > 0) { Check(false, FString::Printf(TEXT("a player 24 m in front: it bolted without looking up first:%s"), *States(H, FVector2D(K->GetActorLocation())))); C->TestStage = 5; StageT = 0.f; return; }
			if (StageT > 12.f) { Check(false, FString::Printf(TEXT("a player 24 m in front is noticed within 12 s:%s"), *States(H, FVector2D(K->GetActorLocation())))); Next(0.2f); return; }
			C->TestNext = C->TestClock + 0.2f; return;
		case 4:   // nearer: 9 m
		{
			ADeer* D = Prey.IsValid() && !Prey->IsDown() ? Prey.Get() : Nearest(H, FVector2D(K->GetActorLocation()));
			if (!D) { C->TestStage = 900; return; }
			const FVector2D Dp(D->GetActorLocation());
			const FVector2D Dir = (FVector2D(K->GetActorLocation()) - Dp).GetSafeNormal();
			Place(K, Dp + Dir * 900.f, Dp);
			Far0 = 900.f;
			Next(0.2f); return;
		}
		case 5:
			if (Phase == 0)
			{
				if (Count(H, EDeerState::Flee) == Alive(H)) { Check(true, FString::Printf(TEXT("a player 9 m off: the whole herd bolts after %.1f s:%s"), StageT, *States(H, FVector2D(K->GetActorLocation())))); Phase = 1; StageT = 0.f; }
				else if (StageT > 5.f) { Check(false, FString::Printf(TEXT("the whole herd bolts within 5 s of a player 9 m off:%s"), *States(H, FVector2D(K->GetActorLocation())))); Phase = 1; StageT = 0.f; }
			}
			else if (StageT > 6.f)
			{
				const float Far = FVector2D::Distance(HerdMid, FVector2D(K->GetActorLocation()));
				Check(Far > 3500.f, FString::Printf(TEXT("6 s later the herd is %.0f m from the player (it runs %.1f m/s):%s"), Far / 100.f, DefOf(H.Kind).RunSpeed / 100.f, *States(H, FVector2D(K->GetActorLocation()))));
				Next(0.2f); return;
			}
			C->TestNext = C->TestClock + 0.2f; return;
		case 6:   // they calm down once nobody is near (the players stand still, far behind)
			if (Count(H, EDeerState::Flee) == 0) { Check(true, FString::Printf(TEXT("the herd stops running %.1f s later, %.0f m from the player and %.0f m from home:%s"), StageT, FVector2D::Distance(HerdMid, FVector2D(K->GetActorLocation())) / 100.f, FVector2D::Distance(HerdMid, H.Home) / 100.f, *States(H, FVector2D(K->GetActorLocation())))); Next(0.5f); return; }
			if (StageT > 40.f) { Check(false, FString::Printf(TEXT("the herd calms within 40 s:%s"), *States(H, FVector2D(K->GetActorLocation())))); Next(0.5f); return; }
			C->TestNext = C->TestClock + 0.5f; return;
		case 7:   // a real arrow from 20 m straight behind one of them (standing still there he is neither seen nor heard)
		{
			ADeer* D = Nearest(H, HerdMid);
			if (!D) { C->TestStage = 900; return; }
			Prey = D;
			const FVector2D Dp(D->GetActorLocation()), Fw(D->GetActorForwardVector());
			const FVector2D Side(-Fw.Y, Fw.X);
			Place(K, Dp - Fw * 2000.f, Dp);
			if (P2.IsValid()) Place(P2.Get(), Dp - Fw * 2300.f + Side * 1500.f, Dp);
			Hp0 = D->Hp->Cur;
			XP0 = K->FindComponentByClass<USkillComponent>()->GetXPTotal(ESkillType::Archery);
			Next(0.6f); return;
		}
		case 8:
		{
			ADeer* D = Prey.Get();
			if (!D) { C->TestStage = 900; return; }
			if (Phase == 0)
			{
				// the arrow the bow would loose: from the player's chest at the body's middle, 35 m/s, 8 damage
				const FVector Start = K->GetActorLocation() + FVector(0.f, 0.f, 40.f);
				const FVector Aim = D->GetActorLocation() + FVector(0.f, 0.f, 85.f * D->Scale()) + D->GetActorForwardVector() * (-8.f);
				FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AProjectile* P = W->SpawnActor<AProjectile>(AProjectile::StaticClass(), Start, (Aim - Start).Rotation(), SP))
					P->Launch(K, (Aim - Start).GetSafeNormal(), 3500.f, 6000.f, 8, false, ESkillType::Archery, false, 1, 0, 0.f, 6000.f);
				Log(FString::Printf(TEXT("an arrow loosed at %s from %.1f m (it is %s, health %d)"), *D->GetName(), FVector::Dist(Start, Aim) / 100.f, *States(H, FVector2D(K->GetActorLocation())).Left(60), Hp0));
				Phase = 1; StageT = 0.f;
			}
			else if (D->Hp->Cur < Hp0 || StageT > 3.f)
			{
				Check(D->Hp->Cur < Hp0, FString::Printf(TEXT("the arrow hit it through its hurt boxes: health %d -> %d"), Hp0, D->Hp->Cur));
				Phase = 0;
				Next(1.0f); return;
			}
			C->TestNext = C->TestClock + 0.1f; return;
		}
		case 9:
			Check(Count(H, EDeerState::Flee) == Alive(H), FString::Printf(TEXT("hit, the whole herd runs:%s"), *States(H, FVector2D(K->GetActorLocation()))));
			if (ADeer* D = Prey.Get())
			{
				// finished with the player's own damage call (what an arrow's hit calls on the server), from where he stands
				PreyAt = D->GetActorLocation();
				K->DealDamage(D->Hp, 999, false, ESkillType::Archery, true);
				PreyAt = D->GetActorLocation();
			}
			Next(1.0f); return;
		case 10:
		{
			ADeer* D = Prey.Get();
			FString What;
			const int32 N = DropsNear(W, PreyAt, 400.f, &What);
			const int32 XP = K->FindComponentByClass<USkillComponent>()->GetXPTotal(ESkillType::Archery);
			Check(D && D->IsDown(), TEXT("the stag is down"));
			Check(N > 0, FString::Printf(TEXT("%d drops beside it:%s"), N, *What));
			Check(XP > XP0, FString::Printf(TEXT("Archery XP %d -> %d"), XP0, XP));
			// the player walks up to look (and the second player's machine photographs it)
			Place(K, FVector2D(PreyAt) + FVector2D(450.f, 250.f), FVector2D(PreyAt));
			if (P2.IsValid()) Place(P2.Get(), FVector2D(PreyAt) + FVector2D(-300.f, 520.f), FVector2D(PreyAt));
			Next(6.f); return;
		}
		case 11:   // everyone leaves; it comes back at home (the test's -DeerRespawn=)
			Place(K, H.Home + (FVector2D(JeebOakHill::PosX, JeebOakHill::PosY) - H.Home).GetSafeNormal() * 9000.f, H.Home);
			if (P2.IsValid()) Place(P2.Get(), H.Home + (FVector2D(JeebOakHill::PosX, JeebOakHill::PosY) - H.Home).GetSafeNormal() * 9300.f, H.Home);
			Next(1.f); return;
		case 12:
		{
			ADeer* D = Prey.Get();
			if (D && !D->IsDown() && !D->IsHidden()) { Check(FVector2D::Distance(FVector2D(D->GetActorLocation()), H.Home) < 1500.f, FString::Printf(TEXT("a new stag stands %.0f m from the herd's home after %.0f s, health %d/%d"), FVector2D::Distance(FVector2D(D->GetActorLocation()), H.Home) / 100.f, StageT, D->Hp->Cur, D->Hp->Max)); Next(0.5f); return; }
			if (StageT > 90.f) { Check(false, TEXT("the stag is back within 90 s")); Next(0.5f); return; }
			C->TestNext = C->TestClock + 1.f; return;
		}
		case 13:
			Place(K, FVector2D(JeebOakHill::SpawnX, JeebOakHill::SpawnY), FVector2D(JeebOakHill::PosX, JeebOakHill::PosY));
			if (P2.IsValid()) Place(P2.Get(), FVector2D(JeebOakHill::SpawnX + 300.f, JeebOakHill::SpawnY), FVector2D(JeebOakHill::PosX, JeebOakHill::PosY));
			Next(4.f); return;
		case 14:
		{
			int32 All = 0, Asleep = 0;
			for (const ADeerHerds::FHerd& Hh : C->Herds) for (const TWeakObjectPtr<ADeer>& D : Hh.Deer) if (D.IsValid()) { ++All; Asleep += D->IsSleeping() ? 1 : 0; }
			Check(Asleep == All, FString::Printf(TEXT("everyone back in Oak Hill: %d of %d animals sleep"), Asleep, All));
			Log(FString::Printf(TEXT("DONE: %d passed, %d failed"), Passes, Fails));
			C->TestStage = 1000; return;
		}
		case 900:
			Log(FString::Printf(TEXT("STOPPED early: %d passed, %d failed"), Passes, Fails));
			C->TestStage = 1000; return;
		default: return;
		}
	}

	// (2026-12-09) -JeebDeerTest -DeerTestWolves: the animals that attack, online. The first player is stood 12 m from a wolf pack (the
	// second 60 m off, watching): does the pack come, does a bite take health off him, does his blow bring one down with the XP and the
	// drops his, and do they give up once he stands in a town. Counts by kind of what each player should have been sent are logged for
	// the players' own JEEBDEERCLIENT counts to be checked against.
	static FString KindsNear(ADeerHerds* C, const FVector& At, float R)
	{
		TMap<FString, int32> N;
		for (const ADeerHerds::FHerd& Hh : C->Herds) for (const TWeakObjectPtr<ADeer>& D : Hh.Deer) if (D.IsValid() && FVector::Dist(D->GetActorLocation(), At) < R) N.FindOrAdd(DefOf(D->Kind()).Key.ToString())++;
		N.KeySort([](const FString& A, const FString& B) { return A < B; });
		FString S;
		for (const TPair<FString, int32>& P : N) S += FString::Printf(TEXT(" %s %d"), *P.Key, P.Value);
		return S.IsEmpty() ? TEXT(" none") : S;
	}
	static void Wolves(ADeerHerds* C, float Dt)
	{
		static TWeakObjectPtr<AKnightCharacter> P1, P2;
		static TWeakObjectPtr<ADeer> Prey;
		static float StageT = 0.f, Hp0 = 0.f;
		static int32 Passes = 0, Fails = 0, XP0 = 0, Hunt0 = 0, Pack = INDEX_NONE;
		C->TestClock += Dt; StageT += Dt;
		if (C->TestClock < C->TestNext || C->Herds.Num() == 0) return;
		UWorld* W = C->GetWorld();
		auto Next = [&](float Wait) { ++C->TestStage; StageT = 0.f; C->TestNext = C->TestClock + Wait; };
		auto Check = [&](bool bOk, const FString& What) { Log(FString::Printf(TEXT("%s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What)); (bOk ? Passes : Fails)++; };
		AKnightCharacter* K = P1.Get();
		const int32 Want = FMath::Max(1, []() { int32 N = 1; FParse::Value(FCommandLine::Get(), TEXT("DeerTestPlayers="), N); return N; }());
		if (C->TestStage > 0 && C->TestStage < 900 && (!K || !C->Herds.IsValidIndex(Pack))) { C->TestStage = 900; }
		switch (C->TestStage)
		{
		case 0:
		{
			TArray<AKnightCharacter*> Ks;
			for (TActorIterator<AKnightCharacter> It(W); It; ++It) if (It->GetController()) Ks.Add(*It);
			if ((Ks.Num() < Want && C->TestClock < 150.f) || Ks.Num() == 0) { C->TestNext = C->TestClock + 1.f; StageT = 0.f; return; }
			if (StageT < 8.f) return;
			P1 = Ks[0]; P2 = Ks.Num() > 1 ? Ks[1] : nullptr;
			FString KindKey = TEXT("Wolf");
			FParse::Value(FCommandLine::Get(), TEXT("DeerTestKind="), KindKey);
			for (int32 h = 0; h < C->Herds.Num() && Pack == INDEX_NONE; ++h) if (DefOf(C->Herds[h].Kind).Key.ToString() == KindKey) Pack = h;
			Check(Pack != INDEX_NONE, FString::Printf(TEXT("a %s herd exists (%d herds in all)"), *KindKey, C->Herds.Num()));
			if (Pack == INDEX_NONE) { C->TestStage = 900; return; }
			Next(0.5f); return;
		}
		case 1:
		{
			const ADeerHerds::FHerd& H = C->Herds[Pack];
			// from the side away from the nearest town, so nothing of a town's stands between them
			FVector2D Away(1.f, 0.f);
			for (int32 a = 0; a < 8; ++a) { const FVector2D Dir(FMath::Cos(a * PI / 4.f), FMath::Sin(a * PI / 4.f)); if (ADeerHerds::GoodGround(W, H.Home + Dir * 1200.f, 500.f)) { Away = Dir; break; } }
			Place(K, H.Home + Away * 1200.f, H.Home);
			if (P2.IsValid()) Place(P2.Get(), H.Home + Away * 6000.f, H.Home);
			Hp0 = K->GetHealth();
			Log(FString::Printf(TEXT("%s stands 12 m from pack %s (home %.0f %.0f) with %.0f health:%s"), *K->GetName(), *H.Key.ToString(), H.Home.X, H.Home.Y, Hp0, *States(H, FVector2D(K->GetActorLocation()))));
			Next(1.f); return;
		}
		case 2:
		{
			const ADeerHerds::FHerd& H = C->Herds[Pack];
			const int32 Coming = Count(H, EDeerState::Chase) + Count(H, EDeerState::Strike);
			if (Coming > 0) { Check(true, FString::Printf(TEXT("%d of the pack come for him %.1f s later:%s"), Coming, StageT, *States(H, FVector2D(K->GetActorLocation())))); Next(0.5f); return; }
			if (StageT > 20.f) { Check(false, FString::Printf(TEXT("the pack comes within 20 s:%s"), *States(H, FVector2D(K->GetActorLocation())))); C->TestStage = 900; return; }
			C->TestNext = C->TestClock + 0.5f; return;
		}
		case 3:
		{
			const ADeerHerds::FHerd& H = C->Herds[Pack];
			if (K->GetHealth() < Hp0) { Check(true, FString::Printf(TEXT("a bite landed %.1f s later: his health %.0f -> %.0f (the server took it off)"), StageT, Hp0, K->GetHealth())); Next(0.2f); return; }
			if (StageT > 25.f) { Check(false, FString::Printf(TEXT("a bite lands within 25 s:%s"), *States(H, FVector2D(K->GetActorLocation())))); Next(0.2f); return; }
			C->TestNext = C->TestClock + 0.25f; return;
		}
		case 4:   // his blow: the server's own damage call, from him, enough to bring the nearest one down
		{
			const ADeerHerds::FHerd& H = C->Herds[Pack];
			ADeer* D = Nearest(H, FVector2D(K->GetActorLocation()));
			if (!D) { C->TestStage = 900; return; }
			Prey = D;
			USkillComponent* Sk = K->FindComponentByClass<USkillComponent>();
			XP0 = Sk->GetXPTotal(ESkillType::Attack) + Sk->GetXPTotal(ESkillType::Archery); Hunt0 = Sk->GetXPTotal(ESkillType::Hunting);
			const int32 Was = D->Hp->Cur;
			const int32 Half = D->Hp->ApplyDamage(Was / 2, K, false);
			Log(FString::Printf(TEXT("his first blow on %s takes %d of %d; it is %s"), *D->GetName(), Half, Was, D->IsDown() ? TEXT("down") : TEXT("standing")));
			D->Hp->ApplyDamage(999, K, false);
			Next(1.5f); return;
		}
		case 5:
		{
			ADeer* D = Prey.Get();
			USkillComponent* Sk = K->FindComponentByClass<USkillComponent>();
			const int32 XP = Sk->GetXPTotal(ESkillType::Attack) + Sk->GetXPTotal(ESkillType::Archery) - XP0, Hunt = Sk->GetXPTotal(ESkillType::Hunting) - Hunt0;
			FString What;
			const int32 Drops = D ? DropsNear(W, D->GetActorLocation(), 400.f, &What) : 0;
			Check(D && D->IsDown() && XP > 0 && Hunt > 0 && Drops > 0, FString::Printf(TEXT("it is down and the kill is his: +%d fighting XP, +%d Hunting XP, %d drops beside it%s"), XP, Hunt, Drops, *What));
			Log(FString::Printf(TEXT("sent to %s (within 160 m):%s"), *K->GetName(), *KindsNear(C, K->GetActorLocation(), 16000.f)));
			if (P2.IsValid()) Log(FString::Printf(TEXT("sent to %s (within 160 m):%s"), *P2->GetName(), *KindsNear(C, P2->GetActorLocation(), 16000.f)));
			Next(6.f); return;
		}
		case 6:   // into a town: they give up
		{
			const FVector2D Town(JeebOakHill::PosX, JeebOakHill::PosY);
			Place(K, Town, Town + FVector2D(100.f, 0.f));
			Next(3.f); return;
		}
		case 7:
		{
			const ADeerHerds::FHerd& H = C->Herds[Pack];
			const int32 Coming = Count(H, EDeerState::Chase) + Count(H, EDeerState::Strike);
			float Far = 0.f;
			for (const TWeakObjectPtr<ADeer>& D : H.Deer) if (D.IsValid() && !D->IsDown()) Far = FMath::Max(Far, float(FVector2D::Distance(FVector2D(D->GetActorLocation()), H.Home)));
			Check(Coming == 0 && Far < DefOf(H.Kind).Leash + 500.f, FString::Printf(TEXT("with him in Oak Hill none chase, and none is further than its leash from home (%.0f m of %.0f):%s"), Far / 100.f, DefOf(H.Kind).Leash / 100.f, *States(H, H.Home)));
			int32 InTowns = 0, All = 0;
			for (const ADeerHerds::FHerd& Hh : C->Herds) for (const TWeakObjectPtr<ADeer>& D : Hh.Deer) if (D.IsValid()) { ++All; InTowns += JeebFoes::InTown(D->GetActorLocation().X, D->GetActorLocation().Y, 0.f) ? 1 : 0; }
			Check(InTowns == 0, FString::Printf(TEXT("%d of %d animals stand inside a town"), InTowns, All));
			Log(FString::Printf(TEXT("DONE: %d passed, %d failed"), Passes, Fails));
			C->TestStage = 1000; return;
		}
		case 900:
			Log(FString::Printf(TEXT("STOPPED early: %d passed, %d failed"), Passes, Fails));
			C->TestStage = 1000; return;
		default: return;
		}
	}

	// A player's machine: what reaches it
	static void Client(ADeerHerds* C, float Dt)
	{
		static float Clock = 0.f, NextLog = 0.f, QuitAt = -1.f;
		static TMap<TWeakObjectPtr<ADeer>, uint8> Seen;
		static bool bHerdShot = false, bFleeShot = false, bDownShot = false;
		Clock += Dt;
		APlayerController* PC = C->GetWorld()->GetFirstPlayerController();   // (test pictures and logs only: this machine's own view)
		AKnightCharacter* K = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
		if (QuitAt < 0.f) { float S = 300.f; FParse::Value(FCommandLine::Get(), TEXT("DeerTestClientTime="), S); QuitAt = S; }
		if (Clock > QuitAt) { if (PC) PC->ConsoleCommand(TEXT("quit")); QuitAt = 1.0e9f; return; }
		if (!K) return;
		// a picture: this machine's own camera turns to the animal first, and the picture is taken half a second later
		static FString ShotName; static float ShotAt = -1.f; static TWeakObjectPtr<ADeer> ShotOf;
		auto Shot = [&](const TCHAR* Name, ADeer* Of) { ShotName = Name; ShotAt = Clock + 0.5f; ShotOf = Of; };
		if (ShotAt > 0.f)
		{
			if (ShotOf.IsValid()) PC->SetControlRotation(((ShotOf->GetActorLocation() + FVector(0.f, 0.f, 60.f)) - (K->GetActorLocation() + FVector(0.f, 0.f, 150.f))).Rotation());
			if (Clock >= ShotAt)
			{
				ShotAt = -1.f;
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("deer_%s_%s.png"), *ShotName, *K->GetName()), false, false);
				UE_LOG(LogTemp, Log, TEXT("JEEBDEERCLIENT picture deer_%s"), *ShotName);
			}
		}
		static const TCHAR* const Names[] = { TEXT("graze"), TEXT("idle"), TEXT("look"), TEXT("walk"), TEXT("alert"), TEXT("flee"), TEXT("dead"), TEXT("chase"), TEXT("strike") };
		const FVector Me = K->GetActorLocation();
		int32 N = 0, Fleeing = 0;
		ADeer* Fleer = nullptr;
		FString Near;
		TMap<FString, int32> ByKind;
		for (TActorIterator<ADeer> It(C->GetWorld()); It; ++It)
		{
			ADeer* D = *It;
			++N;
			ByKind.FindOrAdd(DefOf(D->Kind()).Key.ToString())++;
			const uint8 State = uint8(D->StateNow()) | (D->IsHidden() ? 64 : 0);
			uint8& Was = Seen.FindOrAdd(D, 255);
			if (State != Was) { UE_LOG(LogTemp, Log, TEXT("JEEBDEERCLIENT %s is %s%s at %s, hp %d/%d"), *D->GetName(), Names[State & 15], (State & 64) ? TEXT(", hidden") : TEXT(""), *D->GetActorLocation().ToCompactString(), D->Hp->Cur, D->Hp->Max); Was = State; }
			const float Dist = FVector::Dist2D(D->GetActorLocation(), Me);
			if (Dist < 6000.f) Near += FString::Printf(TEXT(" [%s %.0f m speed %d hp %d]"), Names[State & 15], Dist / 100.f, int32(D->RepMove.Speed), D->Hp->Cur);
			if (D->StateNow() == EDeerState::Flee && Dist > 1200.f && Dist < 3000.f) { ++Fleeing; Fleer = D; }
			if (ShotAt > 0.f) continue;
			if (!bDownShot && D->StateNow() == EDeerState::Dead && Dist < 900.f && D->DeadFor > 2.5f && !D->IsHidden()) { bDownShot = true; Shot(TEXT("down"), D); }
			else if (!bHerdShot && Dist < 3000.f && D->StateNow() == EDeerState::Alert) { bHerdShot = true; Shot(TEXT("alert"), D); }
		}
		if (!bFleeShot && Fleeing >= 2 && ShotAt < 0.f) { bFleeShot = true; Shot(TEXT("flee"), Fleer); }
		if (Clock < NextLog) return;
		NextLog = Clock + 2.f;
		{ ByKind.KeySort([](const FString& A, const FString& B) { return A < B; }); FString S; for (const TPair<FString, int32>& P : ByKind) S += FString::Printf(TEXT(" %s %d"), *P.Key, P.Value); UE_LOG(LogTemp, Log, TEXT("JEEBDEERCLIENT t=%.0f %s has been sent:%s"), Clock, *K->GetName(), S.IsEmpty() ? TEXT(" none") : *S); }
		UE_LOG(LogTemp, Log, TEXT("JEEBDEERCLIENT t=%.0f %s at %.0f %.0f: %d animals sent here;%s"), Clock, *K->GetName(), Me.X, Me.Y, N, *Near);
	}
};
#endif

void ADeerHerds::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bServer = HasAuthority() && GetNetMode() != NM_Client;
	if (bServer && bWantBuild)
	{
		BuildClock += DeltaSeconds;
		if (BuildClock < 1.5f) return;
		bWantBuild = false;
		if (CVarDeer.GetValueOnGameThread() == 0) { UE_LOG(LogTemp, Log, TEXT("JEEBDEER jeeb.Deer 0: no herds")); }
#if !UE_BUILD_SHIPPING
		else if (FCString::Strifind(FCommandLine::Get(), TEXT("DeerLab=")) != nullptr) BuildLab();
#endif
		else Build();
	}
	if (bServer)
	{
		SleepClock += DeltaSeconds;
		if (SleepClock >= 0.5f) { SleepClock = 0.f; TickSleep(); }
	}
#if !UE_BUILD_SHIPPING
	if (GetNetMode() == NM_Standalone)
	{
		const int32 Go = CVarGoDeer.GetValueOnGameThread();
		if (Go >= 1)
		{
			CVarGoDeer->Set(0, ECVF_SetByConsole);
			APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (a test command: this machine's own player)
			if (APawn* Me = Pc ? Pc->GetPawn() : nullptr)
				if (Herds.IsValidIndex(Go - 1))
				{
					const FVector2D H = Herds[Go - 1].Home;
					const FVector2D From = H + (FVector2D(Me->GetActorLocation()) - H).GetSafeNormal() * 3000.f;
					const FRotator R(0.f, FMath::RadiansToDegrees(FMath::Atan2(H.Y - From.Y, H.X - From.X)), 0.f);
					Me->SetActorLocation(FVector(From.X, From.Y, JeebFoes::Ground(From.X, From.Y) + 120.f), false, nullptr, ETeleportType::TeleportPhysics);
					Me->SetActorRotation(R);
					Pc->SetControlRotation(FRotator(-6.f, R.Yaw, 0.f));
					UE_LOG(LogTemp, Log, TEXT("JEEBDEER test: put 30 m from herd %s at %.0f %.0f"), *Herds[Go - 1].Key.ToString(), H.X, H.Y);
				}
		}
	}
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("JeebDeerTest"));
	if (!bTest) return;
	static const bool bWolves = FParse::Param(FCommandLine::Get(), TEXT("DeerTestWolves"));
	if (GetNetMode() == NM_DedicatedServer) { if (bWolves) FDeerTestDriver::Wolves(this, DeltaSeconds); else FDeerTestDriver::Server(this, DeltaSeconds); }
	else if (GetNetMode() == NM_Client) FDeerTestDriver::Client(this, DeltaSeconds);
#endif
}
