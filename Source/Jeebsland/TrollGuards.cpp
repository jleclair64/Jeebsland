#include "TrollGuards.h"
#include "PitFight.h"
#include "JeebTuning.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "HealthComponent.h"
#include "NpcBody.h"
#include "FoeData.h"
#include "Goblins.h"
#include "JeebTuning.h"
#include "SteeleCreek.h"
#include "JeebProps.h"
#include "Inventory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogJeebGuard, Log, All);
#if !UE_BUILD_SHIPPING
void JeebGuardTestTick(UWorld* W, float Dt, bool bServer);
#endif

static TAutoConsoleVariable<int32> CVarGuards(TEXT("jeeb.Guards"), 1, TEXT("Steele Creek's troll guards (TrollGuards.h): 1 on, 0 left out. Server, read when the world is built."), ECVF_Default);

// (2026-12-08 polish: the chase legs' clip speed made live (was the constant RunClipSpeed below) and measured in a real goblin chase at 560 cm/s
// (-PeopleLog, JEEBNPCSLIP Guard_run): 280 slid 86%, 536 47%, 850 67%, so 536 from the clip's toe is right; the rest of the slide is the clip's own)
static TAutoConsoleVariable<float> CVarGuardRunClip(TEXT("jeeb.Guard.RunClipSpeed"), 536.1f, TEXT("Troll guards' chase: the cm/s their run clip covers at rate 1 (looks only; the legs play at speed / this)."), ECVF_Default);
namespace
{
	// (the guards' numbers; cm, s)
	constexpr float WalkSpeed = 130.f, ChaseSpeed = 560.f;          // (walk 130, 2026-12-06: the walk clip at its 3x cap covers 126 cm/s, so the feet stay planted; players run 500, sprint 730: a sprinting knight gets away)
	constexpr float GateSight = 2600.f, PatrolSight = 2200.f, GoblinSight = 1600.f, WarnRange = 1800.f;
	constexpr float Reach = 230.f, WindupT = 0.6f, CoolMin = 1.4f, CoolMax = 2.2f;
	constexpr int32 HitMin = 8, HitMax = 12, Health = 300;
	constexpr float LeashCm = 6000.f, RespawnSecs = 40.f, WarnEvery = 12.f, GrudgeSecs = 20.f;
	constexpr float BodyScale = 1.f;
	// (2026-12-06) the chase run and how fast its planted toe travels (cm/s, people_export.py's PEOPLE line)
	constexpr float RunClipSpeed = 536.1f;   // (Run_02, in place: hips moved 1.4 cm)
	UAnimSequence* RunClip()
	{
		static UAnimSequence* Got = nullptr; static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			Got = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/TrollWarrior/A_TrollWarrior_Run.A_TrollWarrior_Run"));
			if (Got) Got->AddToRoot();
		}
		return Got;
	}

	FString Who(const AActor* A)
	{
		if (const AKnightCharacter* K = Cast<AKnightCharacter>(A)) if (const APlayerState* PS = K->GetPlayerState()) return PS->GetPlayerName();
		return A ? A->GetName() : FString(TEXT("?"));
	}
	bool Alive(const AKnightCharacter* K) { return K && K->GetController() && K->GetHealth() > 0.f && K->GetSkills(); }
	bool IsKnightClass(const AKnightCharacter* K) { return K && !K->IsTroll() && !K->IsWizard(); }   // (the server's own class flags)
	AKnightCharacter* HitterOf(AActor* From)
	{
		if (!From) return nullptr;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From)) return K;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From->GetInstigator())) return K;
		return Cast<AKnightCharacter>(From->GetOwner());
	}
	TMap<TWeakObjectPtr<AKnightCharacter>, double> GGrudge;   // (server) who struck a guard lately, and when
}

namespace JeebTrollGuards
{
	bool InTown(const FVector2D& P, float MarginM)
	{
		const float E = JeebSteele::EastM(P.Y), N = JeebSteele::NorthM(P.X);
		return FMath::Square((E - JeebSteele::RingE) / (JeebSteele::RingRE + MarginM)) + FMath::Square((N - JeebSteele::RingN) / (JeebSteele::RingRN + MarginM)) < 1.f;
	}
	bool ShopRefuses(const AKnightCharacter* K)
	{
		return K && JeebSteele::Enabled() && IsKnightClass(K) && InTown(FVector2D(K->GetActorLocation()), 25.f);
	}
}

// ------------------------------------------------------------------ the guard

ATrollGuard::ATrollGuard()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(20.f);
	SetNetCullDistanceSquared(FMath::Square(16000.f));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = Health;
	Hp->BarHeight = 260.f; Hp->HitHeight = 120.f; Hp->HitRadius = 60.f;
}

void ATrollGuard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATrollGuard, RepMove);
	DOREPLIFETIME(ATrollGuard, RepState);
}

void ATrollGuard::BeginPlay()
{
	Super::BeginPlay();
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	if (HasAuthority())
	{
		Rand.Initialize(7300 + Idx * 31);
		Hp->Max = Hp->Cur = Health;
		Hp->OnDamaged = [this](AActor* From)
		{
			AKnightCharacter* K = HitterOf(From);
			if (K) GGrudge.Add(K, GetWorld()->GetTimeSeconds());
			if (!Hp->IsAlive()) { Beaten(From); return; }
			if (K && Alive(K) && StateNow() != EGuardState::Windup && StateNow() != EGuardState::Strike) { Target = K; SetState(EGuardState::Chase, TEXT("struck")); }
		};
		Yaw = PostYaw;
		WalkClock = FirstWalk;
		if (bPatrol) { float Bd = 1e12f; for (int32 i = 0; i < Beat.Num(); ++i) if (FVector2D::DistSquared(Beat[i], PostAt) < Bd) { Bd = FVector2D::DistSquared(Beat[i], PostAt); BeatAt = i; } }
		SetState(bPatrol ? EGuardState::Patrol : EGuardState::Post, TEXT("spawned"));
		SendMove();
	}
	BodyYaw = Yaw;
	BuildBody();
}

void ATrollGuard::BuildBody()
{
	if (!JeebPeople::Enabled()) return;
	const JeebPeople::FModel* M = JeebPeople::Model(TEXT("TrollWarrior"));
	if (!M || !M->Mesh) { UE_LOG(LogJeebGuard, Warning, TEXT("JEEBGUARD no TrollWarrior body (People.csv)")); return; }
	USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetRelativeRotation(FRotator(0.f, M->Yaw, 0.f));
	S->SetSkeletalMesh(M->Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetGenerateOverlapEvents(false);
	S->SetCanEverAffectNavigation(false);
	S->bEnableUpdateRateOptimizations = true;
	S->LDMaxDrawDistance = 12000.f; S->CachedMaxDrawDistance = 12000.f;
	S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
	S->RegisterComponent();
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) { A->SetClips(M->Clips[0], M->Clips[1], M->Clips[2], Idx * 0.41f); A->SetGaits(nullptr, RunClip()); }
	// (2026-11-29) his club: the banded troll club, built around its grip (head along -Z), on the right hand with a fixed turn so that the
	// hand's pose (NpcBlowLayer) lays it on the line the animator wants; at ease carried head up at his side, a little out and ahead
	if (UStaticMesh* CM = JeebProps::MeshFor(JeebItems::K_Club))
	{
		const FReferenceSkeleton& RS = M->Mesh->GetRefSkeleton();
		const int32 HB = RS.FindBoneIndex(TEXT("RightHand"));
		if (HB != INDEX_NONE)
		{
			FQuat HandRef = FQuat::Identity;
			for (int32 b = HB; b != INDEX_NONE; b = RS.GetParentIndex(b)) HandRef = RS.GetRefBonePose()[b].GetRotation() * HandRef;
			if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) A->SetClub(FVector(-0.25f, 0.18f, 0.95f), HandRef);
			Club = JeebProps::MakeStatic(this, S, CM);
			if (Club)
			{
				Club->AttachToComponent(S, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("RightHand"));
				Club->SetRelativeRotation(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), HandRef.Inverse().RotateVector(FVector::UpVector)));
				Club->SetCastShadow(true);
			}
		}
	}
	Body = S;
}

void ATrollGuard::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	if (IsDown()) return;
	const FVector L = GetActorLocation();
	JeebHit::FCapsule C; C.A = L + FVector(0, 0, 40.f); C.B = L + FVector(0, 0, 170.f); C.R = 45.f; C.Zone = JeebHit::Z_Torso; Out.Add(C);
	JeebHit::FCapsule H; H.A = H.B = L + FVector(0, 0, 205.f); H.R = 26.f; H.Zone = JeebHit::Z_Head; Out.Add(H);
}

void ATrollGuard::SetState(EGuardState S, const TCHAR* Why)
{
	if (RepState != uint8(S)) UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d %s %d -> %d (%s)"), Idx, bPatrol ? TEXT("patrol") : *FString::Printf(TEXT("gate%d"), Gate), RepState, uint8(S), Why);
	RepState = uint8(S);
	StateT = 0.f;
	LastWhy = Why;
}

void ATrollGuard::SendMove()
{
	RepMove.Loc = GetActorLocation();
	RepMove.Yaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 360.f * 65535.f));
	RepMove.Speed = uint16(FMath::Clamp(Speed, 0.f, 65000.f));
}

void ATrollGuard::OnRep_Move() { MoveAt = GetWorld()->GetTimeSeconds(); }

bool ATrollGuard::Wanted(const AActor* A, float Sight) const
{
	const FVector2D Me(GetActorLocation());
	if (const AKnightCharacter* K = Cast<AKnightCharacter>(A))
	{
		if (JeebTune::V().GuardsFightPlayers < 0.5f) return false;   // (vaulted 2026-11-30, owner: guards never fight players; [Guards] GuardsFightPlayers)
		if (!Alive(K)) return false;
		const FVector2D KP(K->GetActorLocation());
		const float D = FVector2D::Distance(Me, KP);
		const double* G = GGrudge.Find(const_cast<AKnightCharacter*>(K));
		if (G && GetWorld()->GetTimeSeconds() - *G < GrudgeSecs && D < Sight * 1.5f) return true;   // (whoever struck a guard, any class)
		if (!IsKnightClass(K)) return false;
		if (const ASteelePit* Pit = ASteelePit::Get(GetWorld())) if (Pit->IsFighter(K) || (JeebTune::V().KnightsMayJoin > 0.5f && FVector::Dist2D(K->GetActorLocation(), Pit->Centre()) < 1500.f)) return false;   // (knights may fight: the guards leave fighters and anyone at the pit alone, [PitFight] KnightsMayJoin)
		if (K->IsInvisible() && D > 400.f) return false;
		return D < Sight && JeebTrollGuards::InTown(KP, 2.f);   // (a knight inside the palisade: the sneak)
	}
	if (const AGoblin* Gb = Cast<AGoblin>(A))
		return !Gb->IsDown() && FVector2D::Distance(Me, FVector2D(Gb->GetActorLocation())) < GoblinSight;
	return false;
}

AActor* ATrollGuard::Spot()
{
	const float Sight = bPatrol ? PatrolSight : GateSight;
	AActor* Best = nullptr; float BD = TNumericLimits<float>::Max();
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		if (Wanted(*It, Sight)) { const float D = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()); if (D < BD) { BD = D; Best = *It; } }
	if (!Best)
		for (TActorIterator<AGoblin> It(GetWorld()); It; ++It)
			if (Wanted(*It, Sight)) { const float D = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()); if (D < BD) { BD = D; Best = *It; } }
	return Best;
}

bool ATrollGuard::Step(const FVector2D& To, float Want, float Dt)
{
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, 1500.f);
	const FVector2D At(GetActorLocation());
	const FVector2D Dv = To - At;
	const float Len = Dv.Size();
	if (Len < 40.f) { Speed = FMath::Min(Speed, 60.f); return true; }
	const float StepLen = FMath::Min(Len, Speed * Dt);
	const FVector2D Dir = Dv / Len;
	FCollisionObjectQueryParams Obj; Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(GuardStep), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(40.f);
	const float Z = JeebFoes::Ground(At.X, At.Y) + 90.f;
	const float Side = (Idx & 1) ? 1.f : -1.f;
	static const float Turns[] = { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f };
	FVector2D Go = FVector2D::ZeroVector;
	for (float A : Turns)
	{
		const FVector2D D = Dir.GetRotated(A * Side);
		const FVector2D N = At + D * FMath::Max(StepLen, 60.f);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByObjectType(Hit, FVector(At, Z), FVector(N, Z), FQuat::Identity, Obj, Shape, Q) && !Hit.bStartPenetrating) continue;
		Go = D; break;
	}
	if (Go.IsZero())
	{
		BlockedT += Dt;
		if (BlockedT < 1.5f) { Speed = 0.f; return false; }
		Go = Dir;   // (wedged: steps through rather than stand stuck forever)
	}
	else BlockedT = FMath::Max(0.f, BlockedT - Dt);
	const FVector2D N = At + Go * StepLen;
	SetActorLocation(FVector(N.X, N.Y, JeebFoes::Ground(N.X, N.Y)));
	Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(Go.Y, Go.X)), 400.f * Dt);
	return false;
}

void ATrollGuard::Strike()
{
	AActor* T = Target.Get();
	if (!T) return;
	const FVector2D Me(GetActorLocation()), TP(T->GetActorLocation());
	const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	const float D = FVector2D::Distance(Me, TP);
	if (D > Reach + 40.f || FVector2D::DotProduct(Fwd, (TP - Me).GetSafeNormal()) < 0.4f) { UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d swings at %s and misses (%.0f cm)"), Idx, *Who(T), D); return; }
	if (AKnightCharacter* K = Cast<AKnightCharacter>(T))
	{
		const int32 Raw = Rand.RandRange(HitMin, HitMax);
		UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d strikes %s for %d raw"), Idx, *Who(K), Raw);
		K->Hurt(Raw, this);
		JeebHit::FReact R; R.Stun = 0.4f; R.Push = 320.f;
		K->TakeReact(this, R);
	}
	else if (AGoblin* G = Cast<AGoblin>(T))
	{
		UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d swats goblin %d"), Idx, G->Idx);
		if (G->Hp) G->Hp->ApplyDamage(1000, this, false);
		Target = nullptr;
	}
}

void ATrollGuard::Beaten(AActor* From)
{
	UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d beaten by %s"), Idx, *Who(HitterOf(From)));
	Target = nullptr; Speed = 0.f;
	SetState(EGuardState::Down, TEXT("beaten"));
	SendMove();
}

void ATrollGuard::Rise()
{
	SetActorLocation(FVector(PostAt.X, PostAt.Y, JeebFoes::Ground(PostAt.X, PostAt.Y)));
	Yaw = PostYaw; Hp->Reset(); bOut = false; BeatAt = 0; BeatDir = 1;
	SetState(bPatrol ? EGuardState::Patrol : EGuardState::Post, TEXT("back on duty"));
}

void ATrollGuard::TickMind(float Dt)
{
	StateT += Dt;
	Cool -= Dt;
	const FVector2D Me(GetActorLocation());
	if (StateNow() == EGuardState::Down) { if (StateT > RespawnSecs) Rise(); return; }

	// look round a few times a second: knights inside, goblins near; and warn knights at the gate
	SenseT -= Dt;
	if (SenseT <= 0.f)
	{
		SenseT = 0.25f;
		const EGuardState S = StateNow();
		if (S == EGuardState::Post || S == EGuardState::Patrol || S == EGuardState::Return)
			if (AActor* A = Spot()) { Target = A; SetState(EGuardState::Chase, Cast<AGoblin>(A) ? TEXT("a goblin") : TEXT("a knight inside")); }
		if (!bPatrol && Gate >= 0)
			for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
			{
				AKnightCharacter* K = *It;
				if (!Alive(K) || !IsKnightClass(K) || JeebTrollGuards::InTown(FVector2D(K->GetActorLocation()))) continue;
				if (FVector2D::Distance(Me, FVector2D(K->GetActorLocation())) > WarnRange) continue;
				const double Now = GetWorld()->GetTimeSeconds();
				double& Last = Warned.FindOrAdd(K, -100.0);
				if (Now - Last < WarnEvery) continue;
				Last = Now;
				// (one guard of the pair speaks: the first, or the second while the first is busy)
				K->GetSkills()->Say(5.f, FColor(255, 120, 70), TEXT("Troll guard: \"No knights in Steele Creek! Turn back, tin-can, or we crush you.\""));
				UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD %d warns %s at gate %d"), Idx, *Who(K), Gate);
			}
	}

	switch (StateNow())
	{
	case EGuardState::Post:   // standing outside his gate, facing out; now and then the pair walks the fence
	{
		Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 1500.f);
		if (FVector2D::Distance(Me, PostAt) > 80.f) { Step(PostAt, WalkSpeed, Dt); break; }
		Yaw = FMath::FixedTurn(Yaw, PostYaw, 120.f * Dt);
		WalkClock -= Dt;
		if (WalkClock <= 0.f && Beat.Num() > 1) { bOut = true; BeatAt = 0; BeatDir = 1; SetState(EGuardState::Patrol, TEXT("walks the fence")); }
		break;
	}
	case EGuardState::Patrol:
	{
		if (Beat.Num() < 2) { SetState(EGuardState::Return, TEXT("no beat")); break; }
		if (Step(Beat[BeatAt], WalkSpeed, Dt) || StateT > 90.f)
		{
			StateT = 0.f;
			BeatAt += BeatDir;
			if (BeatAt >= Beat.Num() || BeatAt < 0)
			{
				if (!bPatrol) { WalkClock = Rand.FRandRange(150.f, 260.f); SetState(EGuardState::Return, TEXT("walk done")); break; }
				BeatDir = -BeatDir; BeatAt = FMath::Clamp(BeatAt + 2 * BeatDir, 0, Beat.Num() - 1);   // (a patrol turns at the lane's end)
			}
		}
		break;
	}
	case EGuardState::Return:
		if (bPatrol) { if (Step(Beat.Num() ? Beat[FMath::Clamp(BeatAt, 0, Beat.Num() - 1)] : PostAt, WalkSpeed, Dt)) SetState(EGuardState::Patrol, TEXT("back on the beat")); }
		else if (Step(PostAt, WalkSpeed, Dt)) { bOut = false; SetState(EGuardState::Post, TEXT("at the gate")); }
		break;
	case EGuardState::Chase:
	{
		AActor* T = Target.Get();
		const float Sight = bPatrol ? PatrolSight : GateSight;
		const bool bHome = FVector2D::Distance(Me, bPatrol && Beat.Num() ? Beat[FMath::Clamp(BeatAt, 0, Beat.Num() - 1)] : PostAt) > LeashCm;
		if (!T || !Wanted(T, Sight * 1.6f) || bHome || StateT > 60.f) { Target = nullptr; SetState(EGuardState::Return, !T ? TEXT("lost him") : bHome ? TEXT("too far from his post") : TEXT("gave up")); break; }
		const FVector2D TP(T->GetActorLocation());
		const float D = FVector2D::Distance(Me, TP);
		if (D < Reach - 20.f && Cool <= 0.f) { Speed = 0.f; SetState(EGuardState::Windup, TEXT("swing")); break; }
		if (D > Reach - 60.f) Step(TP, ChaseSpeed, Dt);
		else { Speed = 0.f; Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(TP.Y - Me.Y, TP.X - Me.X)), 360.f * Dt); }
		break;
	}
	case EGuardState::Windup:   // the club raised: the tell
	{
		if (AActor* T = Target.Get()) { const FVector2D TP(T->GetActorLocation()); Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(TP.Y - Me.Y, TP.X - Me.X)), 200.f * Dt); }
		if (StateT >= WindupT) { Strike(); SetState(EGuardState::Strike, TEXT("blow")); }
		break;
	}
	case EGuardState::Strike:   // the follow-through: a moment open
		if (StateT >= 0.5f) { Cool = Rand.FRandRange(CoolMin, CoolMax); SetState(Target.IsValid() ? EGuardState::Chase : EGuardState::Return, TEXT("recover")); }
		break;
	default: break;
	}
}

void ATrollGuard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
#if !UE_BUILD_SHIPPING
	{ TActorIterator<ATrollGuard> It(GetWorld()); if (It && *It == this) JeebGuardTestTick(GetWorld(), Dt, HasAuthority()); }
#endif
	if (HasAuthority())
	{
		TickMind(Dt);
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
		SendMove();
	}
	else
	{
		const float Since = FMath::Min(float(GetWorld()->GetTimeSeconds() - MoveAt), 0.25f);
		const float RYaw = RepMove.Yaw / 65535.f * 360.f;
		const FVector2D Want = FVector2D(RepMove.Loc) + FVector2D(FRotator(0.f, RYaw, 0.f).Vector()) * (RepMove.Speed * Since);
		FVector2D Cur(GetActorLocation());
		Cur = FVector2D::Distance(Cur, Want) > 600.f ? Want : FMath::Vector2DInterpTo(Cur, Want, Dt, 12.f);
		Speed = RepMove.Speed;
		Yaw = FMath::FixedTurn(GetActorRotation().Yaw, RYaw, 600.f * Dt);
		SetActorLocationAndRotation(FVector(Cur.X, Cur.Y, JeebFoes::Ground(Cur.X, Cur.Y)), FRotator(0.f, Yaw, 0.f));
	}
	TickLook(Dt);
}

void ATrollGuard::TickLook(float Dt)
{
	const EGuardState S = StateNow();
	if (!Body) return;
	Body->SetVisibility(S != EGuardState::Down, true);
	if (RepState != LookState) { LookState = RepState; LookT = 0.f; } else LookT += Dt;
	// (2026-11-29, owner: the lean-and-lunge looked wrong: the whole stiff body tipped back and thrown forward from the feet.) The blow is now
	// in his bones (NpcBlowLayer, NpcBody.cpp): the club raised over his shoulder through the wind-up, brought down with the chest behind it.
	// Only the run's small lean is left on the whole body. Every machine times it from when it saw the state change.
	const float WantLean = (S == EGuardState::Windup || S == EGuardState::Strike) ? 0.f : FMath::Clamp(Speed / 600.f, 0.f, 1.f) * 10.f;
	Lean = FMath::FInterpTo(Lean, WantLean, Dt, 8.f);
	float Blow = S == EGuardState::Windup ? FMath::Clamp(LookT / WindupT, 0.f, 1.f) : S == EGuardState::Strike ? 1.f + FMath::Clamp(LookT / 0.5f, 0.f, 1.f) : 0.f;
#if !UE_BUILD_SHIPPING
	// (test pictures, 2026-11-29: jeeb.Test.GuardBlow 1 stands guard 0 three metres ahead of this machine's own player, turned as he is, and
	// loops the blow every 2.6 s, so -ShotEyes can film it beside the player; looks only, nothing the server decides)
	{
		static TAutoConsoleVariable<int32> CVarGuardBlowTest(TEXT("jeeb.Test.GuardBlow"), 0, TEXT("Test pictures: guard 0 stands 3 m ahead of your player and loops its club blow (1), off (0)."), ECVF_Default);
		static float LoopT = 0.f;
		if (Idx == 0 && CVarGuardBlowTest.GetValueOnGameThread() > 0)
			if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())   // (test pictures only: the local player)
				if (const APawn* Me = PC->GetPawn())
				{
					const FVector At = Me->GetActorLocation() + Me->GetActorForwardVector() * 300.f;
					Yaw = Me->GetActorRotation().Yaw; Speed = 0.f;
					SetActorLocationAndRotation(FVector(At.X, At.Y, JeebFoes::Ground(At.X, At.Y)), FRotator(0.f, Yaw, 0.f));
					LoopT += Dt;
					const float C = FMath::Fmod(LoopT, 2.6f);
					Blow = C < WindupT ? C / WindupT : C < WindupT + 0.5f ? 1.f + (C - WindupT) / 0.5f : 0.f;
					static int32 Said = 0;
					if (Said++ % 240 == 0) UE_LOG(LogJeebGuard, Display, TEXT("JEEBGUARD blow test at %.0f %.0f body %d vis %d"), At.X, At.Y, Body ? 1 : 0, Body && Body->IsVisible() ? 1 : 0);
				}
	}
#endif
	const JeebPeople::FModel* M = JeebPeople::Model(TEXT("TrollWarrior"));
	Body->SetRelativeScale3D(FVector(BodyScale));
	Body->SetWorldRotation(FRotator(-Lean, Yaw, 0.f).Quaternion() * FRotator(0.f, M ? M->Yaw : -90.f, 0.f).Quaternion());
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance()))
	{
		// (2026-12-06 polish) the clip's real stride (People.csv, measured with -PeopleLog JEEBNPCSLIP); the old "x 3" left the patrol walk sliding about 60%
		// The chase (560 cm/s) runs on its own clip (Run_02 on his rig, Tools/ImportTrollWarriorClips.ps1) from 230 cm/s, back to the walk under 190
		static IConsoleVariable* OldGait = IConsoleManager::Get().RegisterConsoleVariable(TEXT("jeeb.Guard.OldGait"), 0,
			TEXT("Test (looks only): 1 = the troll guards' legs as before 2026-12-06 (walk clip only, stride x 3), for before/after sheets."), ECVF_Default);
		static const bool bOldCmd = FParse::Param(FCommandLine::Get(), TEXT("GuardOldGait"));   // (or -GuardOldGait)
		const bool bOld = bOldCmd || OldGait->GetInt() != 0;
		bRunLegs = !bOld && RunClip() && Speed > (bRunLegs ? 190.f : 230.f);
		float Rate = bRunLegs ? Speed / (FMath::Max(CVarGuardRunClip.GetValueOnGameThread(), 50.f) * BodyScale) : Speed / FMath::Max(M ? M->WalkSpeed * BodyScale * (bOld ? 3.f : 1.f) : 42.f, 1.f);
		const int32 St = Speed > 20.f ? (bRunLegs ? 4 : 1) : 0;   // (the blow stands on his idle, not the talk clip)
		// (2026-12-08, JeebFeet) the walk and the run timed by each clip's own measured planted-foot speed (not jeeb.Guard.RunClipSpeed), the
		// run from 230 cm/s as before; the stride warp and the planted-foot lock (NpcBody.cpp) keep his feet still on the ground
		if (JeebFeet::On(8) && !bOld) { Rate = A->Move(Speed, false, 3.f, 0.f, 230.f); bRunLegs = A->Want == 4; }
		else A->Drive(St, FMath::Clamp(Rate, 0.4f, 3.f), 0.f);
		A->DriveBlow(Blow);
#if !UE_BUILD_SHIPPING
		static const bool bSlip = FParse::Param(FCommandLine::Get(), TEXT("PeopleLog"));   // (2026-12-06: measured foot slide, walk and chase)
		if (bSlip && Speed > 20.f && Blow <= 0.f) JeebSlip::Sample(this, Body, bRunLegs ? TEXT("Guard_run") : TEXT("Guard_walk"), Speed, FMath::Clamp(Rate, 0.4f, 3.f), Dt);
#endif
	}
}

// ------------------------------------------------------------------ the world build hook

namespace JeebTrollGuards
{
	void Spawn(UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || CVarGuards.GetValueOnGameThread() == 0 || !JeebSteele::Enabled()) return;
		int32 N = 0;
		auto Put = [&](const FVector2D& At, float Yaw, int32 Gate, bool bPatrol, const TArray<FVector2D>& Beat, float FirstWalk)
		{
			const FTransform Xf(FRotator(0.f, Yaw, 0.f), FVector(At, JeebFoes::Ground(At.X, At.Y)));
			ATrollGuard* G = World->SpawnActorDeferred<ATrollGuard>(ATrollGuard::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!G) return;
			G->Idx = N++; G->Gate = Gate; G->bPatrol = bPatrol; G->Beat = Beat; G->PostAt = At; G->PostYaw = Yaw; G->FirstWalk = FirstWalk;
			G->FinishSpawning(Xf);
		};
		// two outside each gate, facing out; the pair's walk: along the outside of the fence one way, and back
		const TArray<JeebSteele::FGateSpot>& Gs = JeebSteele::Gates();
		for (int32 g = 0; g < Gs.Num(); ++g)
		{
			const JeebSteele::FGateSpot& Gt = Gs[g];
			const float Dir = (g & 1) ? 1.f : -1.f;   // (neighbouring gates walk opposite ways)
			TArray<FVector2D> Walk;
			for (int32 k = 1; k <= 5; ++k) { const FVector2D EN = JeebSteele::RingAt(Gt.Angle + Dir * 0.07f * k, 1.f + 9.f / JeebSteele::RingRE); Walk.Add(JeebSteele::ToWorld(EN.X, EN.Y)); }
			for (int32 k = Walk.Num() - 2; k >= 0; --k) { const FVector2D Back = Walk[k]; Walk.Add(Back); }
			const float First = 45.f + 55.f * g;   // (staggered: never all at once)
			for (int32 s = -1; s <= 1; s += 2)
			{
				const FVector2D At = Gt.Centre + Gt.Out * 450.f + Gt.Along * (420.f * s);
				TArray<FVector2D> Mine; for (const FVector2D& P : Walk) Mine.Add(P + Gt.Along * (120.f * s));
				Mine.Add(At);
				Put(At, Gt.OutYaw, g, false, Mine, First);
			}
		}
		// four inside on the lanes, each back and forth along his own (metres from the centre, E N)
		static const TCHAR* Beats[] = {
			TEXT("-5 3; -15 11; -33 22; -51 33; -62 39"),            // the high street to the west gate
			TEXT("4 -4; 12 -12; 22 -27; 31 -38"),                    // the east lane
			TEXT("-8 4; -16 12; -19.5 22; -18 31; -13 36; -18.5 26; -21 33; -22.5 40"),   // round the pit's west side to the hall and the grog hall
			TEXT("6 6; 12 10; 22 22; 34 36; 48 50"),                 // the mine track
		};
		for (int32 b = 0; b < UE_ARRAY_COUNT(Beats); ++b)
		{
			TArray<FVector2D> Beat; TArray<FString> Parts; FString(Beats[b]).ParseIntoArray(Parts, TEXT(";"), true);
			for (const FString& Pa : Parts) { TArray<FString> V; Pa.TrimStartAndEnd().ParseIntoArray(V, TEXT(" "), true); if (V.Num() == 2) Beat.Add(JeebSteele::ToWorld(FCString::Atof(*V[0]), FCString::Atof(*V[1]))); }
			if (Beat.Num() < 2) continue;
			const int32 Start = (b * 2) % Beat.Num();   // (each starts somewhere else along his lane)
			const FVector2D D = Beat[FMath::Min(Start + 1, Beat.Num() - 1)] - Beat[Start];
			Put(Beat[Start], FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), -1, true, Beat, 0.f);
		}
		UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARD spawned %d troll guards (%d gates)"), N, Gs.Num());
	}
}

// ------------------------------------------------------------------ the online test (Tools/guard_net.sh)
#if !UE_BUILD_SHIPPING
#include "Store.h"
#include "Inventory.h"
#include "JeebEconomy.h"
#include "Messages.h"
#include "GameFramework/PlayerController.h"
struct FGuardTest
{
	TWeakObjectPtr<AKnightCharacter> K, Wz;
	float Clock = 0.f, StageAt = 0.f, BothAt = -1.f;
	int32 Stage = 0;
	bool bNoFight = true;
	float KHp0 = 0.f;
	static void Put(AKnightCharacter* P, const FVector2D& At, float Yaw)
	{
		P->SetActorLocation(FVector(At.X, At.Y, JeebFoes::Ground(At.X, At.Y) + 110.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (APlayerController* PC = Cast<APlayerController>(P->GetController())) { PC->SetControlRotation(FRotator(0.f, Yaw, 0.f)); PC->ClientSetRotation(FRotator(0.f, Yaw, 0.f)); }
	}
	int32 Chasing(UWorld* W, AActor* A) const { int32 N = 0; for (TActorIterator<ATrollGuard> It(W); It; ++It) if (It->TargetNow() == A) ++N; return N; }
	void Server(UWorld* W, float Dt)
	{
		Clock += Dt;
		static float DbgAt = 0.f;
		if (Clock > DbgAt + 10.f) { DbgAt = Clock; int32 N = 0; FString L; for (TActorIterator<AKnightCharacter> It(W); It; ++It) { ++N; L += FString::Printf(TEXT(" [%s ctrl %d skills %d wiz %d troll %d]"), *Who(*It), It->GetController() != nullptr, It->GetSkills() != nullptr, It->IsWizard(), It->IsTroll()); } UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST clock %.0f stage %d: %d characters%s"), Clock, Stage, N, *L); }
		for (TActorIterator<AKnightCharacter> It(W); It; ++It)
		{
			if (!It->GetController() || !It->GetSkills()) continue;
			if (It->IsWizard() && !Wz.IsValid()) { Wz = *It; UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST wizard is %s"), *Who(*It)); }
			else if (!It->IsWizard() && !It->IsTroll() && !K.IsValid()) { K = *It; UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST knight is %s"), *Who(*It)); }
		}
		AKnightCharacter* PK = K.Get(); AKnightCharacter* PW = Wz.Get();
		if (!PK || !PW) return;
		if (BothAt < 0.f) BothAt = Clock;
		const TArray<JeebSteele::FGateSpot>& Gs = JeebSteele::Gates();
		if (Gs.Num() < 2) return;
		const float Since = Clock - StageAt;
		auto Next = [&](const TCHAR* What) { ++Stage; StageAt = Clock; UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST stage %d: %s"), Stage, What); };
		switch (Stage)
		{
		case 0:
			if (Clock < BothAt + 12.f) return;
			Put(PK, Gs[0].Centre + Gs[0].Out * 1300.f, Gs[0].OutYaw + 180.f);
			Put(PW, Gs[1].Centre + Gs[1].Out * 1300.f, Gs[1].OutYaw + 180.f);
			Next(TEXT("knight outside gate 0, wizard outside gate 1"));
			return;
		case 1:
			if (Since < 6.f) return;
			UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s knight outside not attacked yet (%d chasing him)"), Chasing(W, PK) == 0 ? TEXT("PASS") : TEXT("FAIL"), Chasing(W, PK));
			KHp0 = PK->GetHealth();
			Put(PK, Gs[0].Centre - Gs[0].Out * 900.f, Gs[0].OutYaw + 180.f);
			Put(PW, Gs[1].Centre - Gs[1].Out * 900.f, Gs[1].OutYaw + 180.f);
			Next(TEXT("both slip inside past their gates"));
			return;
		case 2:
			if (Since < 14.f) return;
			bNoFight = JeebTune::V().GuardsFightPlayers < 0.5f;   // (vaulted 2026-11-30: guards don't fight players, so the knight inside must be left alone and unhurt)
			if (bNoFight) UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s knight inside left alone (guards don't fight players): %d guards after him, health %.0f -> %.0f"), Chasing(W, PK) == 0 && PK->GetHealth() >= KHp0 ? TEXT("PASS") : TEXT("FAIL"), Chasing(W, PK), KHp0, PK->GetHealth());
			if (!bNoFight) UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s knight inside hunted: %d guards after him, health %.0f -> %.0f"), Chasing(W, PK) > 0 || PK->GetHealth() < KHp0 ? TEXT("PASS") : TEXT("FAIL"), Chasing(W, PK), KHp0, PK->GetHealth());
			UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s wizard inside left alone: %d guards after him"), Chasing(W, PW) == 0 ? TEXT("PASS") : TEXT("FAIL"), Chasing(W, PW));
			// the shop: both at the trading post's door, each tries to buy the first thing Steele Creek sells
			if (const JeebSteele::FPlot* S = JeebSteele::FindPlot(TEXT("Store")))
			{
				float Yaw = 0.f; const FVector2D Door = JeebSteele::DoorSpot(*S, 300.f, &Yaw);
				Put(PW, Door, Yaw + 180.f); Put(PK, Door + FVector2D(150.f, 0.f), Yaw + 180.f);
			}
			Next(TEXT("both at the trading post"));
			return;
		case 3:
		{
			if (Since < 2.f) return;
			TArray<JeebStore::FWare>& Wares = JeebStore::Stock();
			int32 Ix = INDEX_NONE;
			const JeebShops::ETown Town = JeebShops::TownAt(PW->GetActorLocation().X, PW->GetActorLocation().Y);
			for (int32 i = 0; i < Wares.Num() && Ix == INDEX_NONE; ++i) if (Wares[i].Stock > 0 && JeebShops::Sells(Town, Wares[i].Id)) Ix = i;
			if (Ix == INDEX_NONE) { UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST FAIL no ware sold here")); Next(TEXT("no ware")); return; }
			PK->GetSkills()->AddIngots(500); PW->GetSkills()->AddIngots(500);
			const int32 K0 = PK->GetSkills()->GetIngots(), W0 = PW->GetSkills()->GetIngots();
			PK->Inv(EInvOp::Buy, Ix, Wares[Ix].Id); PW->Inv(EInvOp::Buy, Ix, Wares[Ix].Id);
			UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s knight refused at the shop (ingots %d -> %d)"), PK->GetSkills()->GetIngots() == K0 ? TEXT("PASS") : TEXT("FAIL"), K0, PK->GetSkills()->GetIngots());
			UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST %s wizard bought %s (ingots %d -> %d)"), PW->GetSkills()->GetIngots() < W0 ? TEXT("PASS") : TEXT("FAIL"), *JeebItems::ItemName(Wares[Ix].Id), W0, PW->GetSkills()->GetIngots());
			// a goblin set down 9 m from the first inside patrol
			ATrollGuard* P = nullptr; for (TActorIterator<ATrollGuard> It(W); It; ++It) if (It->bPatrol && !It->IsDown()) { P = *It; break; }
			AGoblin* G = nullptr; for (TActorIterator<AGoblin> It(W); It; ++It) if (!It->IsDown()) { G = *It; break; }
			if (P && G) { const FVector L = P->GetActorLocation() + FVector(900.f, 0.f, 0.f); G->SetActorLocation(FVector(L.X, L.Y, JeebFoes::Ground(L.X, L.Y))); UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST goblin %d set by guard %d"), G->Idx, P->Idx); }
			Next(TEXT("goblin by a patrol"));
			return;
		}
		case 4:
			if (Since < 8.f) return;
			for (TActorIterator<AGoblin> It(W); It; ++It) UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST goblin %d state %d (%s)"), It->Idx, int32(It->StateNow()), *It->LastWhy);
			for (TActorIterator<ATrollGuard> It(W); It; ++It)
				UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDTEST guard %d %s state %d at %.0f %.0f (%s)"), It->Idx, It->bPatrol ? TEXT("patrol") : TEXT("gate"), int32(It->StateNow()), It->GetActorLocation().X, It->GetActorLocation().Y, *It->LastWhy);
			Next(TEXT("done"));
			return;
		default: return;
		}
	}
	void Client(UWorld* W, float Dt)
	{
		Clock += Dt;
		static float LogAt = 0.f;
		if (Clock < LogAt + 5.f) return;
		LogAt = Clock;
		int32 N = 0, Moving = 0; for (TActorIterator<ATrollGuard> It(W); It; ++It) { ++N; if (It->StateNow() != EGuardState::Post) ++Moving; }
		FString Last; for (const JeebMsg::FMsg& M : JeebMsg::All()) if (M.Text.Contains(TEXT("knight"))) Last = M.Text;
		UE_LOG(LogJeebGuard, Log, TEXT("JEEBGUARDSEE %d guards replicated here, %d off their posts; last message: %s"), N, Moving, *Last);
	}
};
static FGuardTest GGuardTest;
void JeebGuardTestTick(UWorld* W, float Dt, bool bServer)
{
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("TrollGuardTest"));
	if (!bOn) return;
	if (bServer) GGuardTest.Server(W, Dt); else GGuardTest.Client(W, Dt);
}
#endif
