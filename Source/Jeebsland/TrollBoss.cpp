#include "TrollBoss.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "JeebTuning.h"
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "HealthComponent.h"
#include "NpcBody.h"
#include "FoeData.h"
#include "Loot.h"
#include "JeebProps.h"
#include "Inventory.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogJeebBoss, Log, All);
#if !UE_BUILD_SHIPPING
void JeebBossTestTick(ATrollBoss* B, float Dt);
#endif

static TAutoConsoleVariable<int32> CVarBoss(TEXT("jeeb.Boss"), 1, TEXT("The cave troll boss of Trollmaw Cave (TrollBoss.h): 1 on, 0 left out. Server, read when the world is built."), ECVF_Default);

namespace
{
	// (the clips' own times, seconds, measured in Blender: Tools/trollboss_probe.py)
	constexpr float SlamTop = 1.60f, SlamEnd = 3.0f, SlamHitT = 1.3f, SlamHitDelay = 0.2f;        // the club is high until 1.6; it meets the floor at 1.82
	constexpr float SweepFrom = 0.55f, SweepTop = 1.5f, SweepEnd = 2.35f, SweepHitT = 0.8f, SweepHitDelay = 0.25f;
	constexpr float RoarFrom = 1.2f, RoarTo = 3.7f, WakeT = 2.2f, EnrageT = 2.0f, EnragePushAt = 0.9f;
	constexpr float DeadLie = 12.f, WaveGap = 0.55f;
	constexpr float RunClipSpeed = 631.6f, WalkClipSpeed = 41.5f;   // cm/s the planted foot covers at the rig's own size (people_export.py)
	constexpr float ArenaEdge = 520.f;   // cm past the boss's own circle that still count as the chamber's floor (players)
	const TCHAR* StateName(EBossState S)
	{
		static const TCHAR* N[] = { TEXT("Sleep"), TEXT("Wake"), TEXT("Chase"), TEXT("SlamWind"), TEXT("SlamHit"), TEXT("SweepWind"), TEXT("SweepHit"), TEXT("ChargeWind"), TEXT("Charging"), TEXT("Stunned"), TEXT("Enrage"), TEXT("Return"), TEXT("Dead") };
		return N[FMath::Min(int32(S), 12)];
	}
	FString Who(const AKnightCharacter* K)
	{
		if (K) if (const APlayerState* PS = K->GetPlayerState()) return PS->GetPlayerName();
		return K ? K->GetName() : FString(TEXT("?"));
	}
	bool Alive(const AKnightCharacter* K) { return K && K->GetController() && K->GetHealth() > 0.f && K->GetSkills(); }
	AKnightCharacter* HitterOf(AActor* From)
	{
		if (!From) return nullptr;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From)) return K;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From->GetInstigator())) return K;
		return Cast<AKnightCharacter>(From->GetOwner());
	}
	const JeebFoes::FFoeDef* Def() { const int32 i = JeebFoes::FindFoe(FName(TEXT("TrollBoss"))); return JeebFoes::Foes().IsValidIndex(i) ? &JeebFoes::Foes()[i] : nullptr; }
	float BossScale() { return FMath::Clamp(JeebTune::V().BossScale, 1.f, 3.f); }
	FVector GClubPalm(36.f, 8.f, 10.f);   // cm at the rig's own size: the palm past the wrist along the forearm, how far the grip sits back along the haft, and how far into the palm's side
	bool GTestSoft = false;   // (-TrollBossTest: his blows land at a fifth, so the two test players live through the whole script)

	// A flat shape on the floor, both faces: a ring or disc sector between radii R0..R1 (unit cm) over Deg degrees about +X, or a 1 x 1 lane
	UProceduralMeshComponent* Flat(AActor* Owner, float R0, float R1, float Deg, bool bLane, const FLinearColor& Col, UMaterialInterface* Base)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(Owner);
		PM->SetupAttachment(Owner->GetRootComponent());
		PM->SetUsingAbsoluteLocation(true); PM->SetUsingAbsoluteRotation(true); PM->SetUsingAbsoluteScale(true);
		PM->RegisterComponent();
		TArray<FVector> V; TArray<int32> T; TArray<FVector> N;
		if (bLane) { V = { FVector(0, -0.5f, 0), FVector(1, -0.5f, 0), FVector(1, 0.5f, 0), FVector(0, 0.5f, 0) }; T = { 0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2 }; }
		else
		{
			const int32 Seg = FMath::Max(8, FMath::RoundToInt(Deg / 7.5f));
			for (int32 i = 0; i <= Seg; ++i)
			{
				const float A = FMath::DegreesToRadians(-0.5f * Deg + Deg * i / Seg);
				V.Add(FVector(FMath::Cos(A) * R0, FMath::Sin(A) * R0, 0.f)); V.Add(FVector(FMath::Cos(A) * R1, FMath::Sin(A) * R1, 0.f));
			}
			for (int32 i = 0; i < Seg; ++i) { const int32 a = 2 * i; T.Append({ a, a + 1, a + 3, a, a + 3, a + 2, a, a + 3, a + 1, a, a + 2, a + 3 }); }
		}
		N.Init(FVector::UpVector, V.Num());
		PM->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		PM->SetLightingChannels(true, true, false);
		if (Base) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Base, Owner)) { D->SetVectorParameterValue(TEXT("Color"), Col); PM->SetMaterial(0, D); }
		PM->SetVisibility(false);
		return PM;
	}
}

// ------------------------------------------------------------------ set-up

ATrollBoss::ATrollBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;   // (one actor; the HUD's bar, a late joiner and someone at the cave's mouth all need him: no distance cut)
	SetReplicateMovement(false);
	SetNetUpdateFrequency(20.f);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = 1200;
	Tags.Add(FName(TEXT("JeebBossBar")));   // (no small bar over his head: KnightHUD.cpp; the wide one is KnightHUDBoss.cpp)
}

void ATrollBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATrollBoss, RepMove);
	DOREPLIFETIME(ATrollBoss, RepState);
	DOREPLIFETIME(ATrollBoss, RepStateAt);
	DOREPLIFETIME(ATrollBoss, RepWind);
	DOREPLIFETIME(ATrollBoss, RepAim);
	DOREPLIFETIME(ATrollBoss, RepWave);
	DOREPLIFETIME(ATrollBoss, RepWaveAt);
	DOREPLIFETIME(ATrollBoss, RepWaves);
	DOREPLIFETIME(ATrollBoss, bPhase2);
}

ATrollBoss* ATrollBoss::Get(const UWorld* World)
{
	static TWeakObjectPtr<ATrollBoss> Last;
	if (Last.IsValid() && Last->GetWorld() == World) return Last.Get();
	Last = nullptr;
	if (World) for (TActorIterator<ATrollBoss> It(World); It; ++It) { Last = *It; break; }
	return Last.Get();
}

void ATrollBoss::Spawn(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || CVarBoss.GetValueOnGameThread() == 0) return;
	const JeebCaves::FCave* C = JeebCaves::Boss();
	if (!C) { UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS none (no boss cave)")); return; }
	if (!Def()) { UE_LOG(LogJeebBoss, Warning, TEXT("JEEBBOSS no TrollBoss row in Foes.csv: no boss")); return; }
	const FVector2D HomeAt = FVector2D(C->Arena) + C->ArenaD * (C->ArenaR - 350.f);
	const float Y = FMath::RadiansToDegrees(FMath::Atan2(-C->ArenaD.Y, -C->ArenaD.X));   // (facing the way in)
	const FTransform Xf(FRotator(0.f, Y, 0.f), FVector(HomeAt, C->Arena.Z));
	// (the cave lies in the foot of Silver Point's mountain, where The Deeps run: how near does their rock come to this cave's?)
	{
		float Near = 1.0e9f;
		auto Try = [&](const FVector& Q, float Pad) { for (const JeebCaves::FStation& S : C->St) Near = FMath::Min(Near, float(FVector::Dist(Q, FVector(S.P, S.Floor + 0.5f * S.Height))) - Pad - FMath::Max(S.HalfW, 0.5f * S.Height)); };
		for (const JeebDeep::FRoom& Rm : JeebDeep::Rooms()) Try(Rm.C, FMath::Max(Rm.Rx, Rm.Ry));
		for (const JeebDeep::FTunnel& Tn : JeebDeep::Tunnels()) for (const FVector& Q : Tn.P) Try(Q, Tn.W);
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS cave: %.0f m of rock between it and the nearest room or passage of The Deeps%s"), Near / 100.f, Near < 1500.f ? TEXT("  ** TOO NEAR **") : TEXT(""));
	}
	if (ATrollBoss* B = World->SpawnActor<ATrollBoss>(ATrollBoss::StaticClass(), Xf))
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS spawned %s at %.0f %.0f %.0f in %s (chamber middle %.0f %.0f, his circle %.0f cm); health %d"), *B->BossName(), HomeAt.X, HomeAt.Y, C->Arena.Z, *C->Name, C->Arena.X, C->Arena.Y, C->ArenaR, B->Hp->Max);
}

bool ATrollBoss::InArena(const FVector& P)
{
	const JeebCaves::FCave* C = JeebCaves::Boss();
	return C && FVector::DistSquared2D(P, C->Arena) < FMath::Square(C->ArenaR + ArenaEdge) && P.Z > C->Arena.Z - 300.f && P.Z < C->Arena.Z + 1300.f && JeebCaves::InBossCave(P);
}

FString ATrollBoss::BossName() const { const JeebFoes::FFoeDef* D = Def(); return D ? D->Name : FString(TEXT("Cave Troll")); }
double ATrollBoss::ServerNow() const { const AGameStateBase* GS = GetWorld()->GetGameState(); return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds(); }
float ATrollBoss::StateTime() const { return FMath::Max(0.f, float(ServerNow() - RepStateAt)); }

FString ATrollBoss::KeyOf(const AKnightCharacter* K)
{
	if (!K) return FString();
	if (const AKnightPlayerController* PC = Cast<AKnightPlayerController>(K->GetController())) if (!PC->AccountKey.IsEmpty()) return PC->AccountKey;
	if (const APlayerState* PS = K->GetPlayerState()) return FString(TEXT("name:")) + PS->GetPlayerName();
	return K->GetName();
}

void ATrollBoss::BeginPlay()
{
	Super::BeginPlay();
	if (const JeebCaves::FCave* C = JeebCaves::Boss())
	{
		ArenaC = FVector2D(C->Arena); ArenaR = C->ArenaR; FloorZ = C->Arena.Z;
		Home = ArenaC + C->ArenaD * (C->ArenaR - 350.f);
		HomeYaw = FMath::RadiansToDegrees(FMath::Atan2(-C->ArenaD.Y, -C->ArenaD.X));
	}
	const float S = BossScale();
	Hp->HitHeight = 130.f * S; Hp->HitRadius = 60.f * S; Hp->BarHeight = 270.f * S;
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	if (HasAuthority())
	{
#if !UE_BUILD_SHIPPING
		GTestSoft = FParse::Param(FCommandLine::Get(), TEXT("TrollBossTest"));
#endif
		Rand.Initialize(int32(FPlatformTime::Cycles64() & 0x7fffffff));   // (loot and blows: not the same run of numbers after every restart)
		Hp->Max = Hp->Cur = LastHp = FMath::Max(1, FMath::RoundToInt(JeebTune::V().BossHealth));
		// (only someone standing in the chamber can hurt him: no arrows from the passage at a boss who cannot leave his room)
		Hp->CanBeHurt = [this](AActor* From)
		{
			const EBossState St = StateNow();
			if (St == EBossState::Dead || St == EBossState::Return) return false;
			const AKnightCharacter* K = HitterOf(From);
			return K && InArena(K->GetActorLocation());
		};
		Hp->OnDamaged = [this](AActor* From)
		{
			const int32 Took = FMath::Max(0, LastHp - Hp->Cur);
			LastHp = Hp->Cur;
			if (AKnightCharacter* K = HitterOf(From))
			{
				FCredit& C = Credit.FindOrAdd(KeyOf(K));
				C.Damage += Took; C.Last = K; C.At = GetWorld()->GetTimeSeconds();
			}
			if (!Hp->IsAlive()) { Beaten(From); return; }
			if (StateNow() == EBossState::Sleep) { TArray<AKnightCharacter*> F; Fighters(F); StartFight(FMath::Max(1, F.Num())); }
		};
		Yaw = HomeYaw;
		RepState = uint8(EBossState::Sleep); RepStateAt = ServerNow();
		SendMove();
	}
	BuildBody();
}

void ATrollBoss::BuildBody()
{
	if (IsRunningDedicatedServer()) return;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/TrollBoss/SK_TrollBoss.SK_TrollBoss"));
	static const TCHAR* Keys[7] = { TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Slam"), TEXT("Sweep"), TEXT("Roar"), TEXT("Death") };
	for (int32 i = 0; i < 7; ++i) Clips[i] = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/TrollBoss/A_TrollBoss_%s.A_TrollBoss_%s"), Keys[i], Keys[i]));
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS body: mesh %s, clips %d %d %d %d %d %d %d"), Mesh ? TEXT("ok") : TEXT("MISSING (Tools/ImportTrollBoss.ps1)"), Clips[0] != nullptr, Clips[1] != nullptr, Clips[2] != nullptr, Clips[3] != nullptr, Clips[4] != nullptr, Clips[5] != nullptr, Clips[6] != nullptr);
	if (!Mesh || !Clips[0]) return;
	USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	S->SetRelativeScale3D(FVector(BossScale()));
	S->SetSkeletalMesh(Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetGenerateOverlapEvents(false);
	S->SetCanEverAffectNavigation(false);
	S->SetLightingChannels(true, true, false);   // (the cave's torch lights are on channel 1)
	S->BoundsScale = 2.f;                         // (the clips reach far outside the bind pose: never culled at the screen's edge)
	S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
	S->RegisterComponent();
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) { A->SetClips(Clips[0], Clips[1], Clips[0], 0.f); A->SetGaits(nullptr, Clips[2]); }
	BodyMat = S->CreateDynamicMaterialInstance(0);
	// his club: the troll club, head along -Z about its grip, in the right fist. In the bind pose (arms down and out, thumbs ahead) a
	// gripped club points ahead and a little up: that line, in the hand's own space, is where its head goes.
	if (UStaticMesh* CM = JeebProps::MeshFor(JeebItems::K_BoneClub))
	{
		const FReferenceSkeleton& RS = Mesh->GetRefSkeleton();
		const int32 HB = RS.FindBoneIndex(TEXT("RightHand"));
		if (HB != INDEX_NONE)
		{
			FTransform HandX = FTransform::Identity;
			for (int32 b = HB; b != INDEX_NONE; b = RS.GetParentIndex(b)) HandX = HandX * RS.GetRefBonePose()[b];
			FTransform ForeX = FTransform::Identity;
			for (int32 b = RS.GetParentIndex(HB); b != INDEX_NONE; b = RS.GetParentIndex(b)) ForeX = ForeX * RS.GetRefBonePose()[b];
			const FQuat HandRef = HandX.GetRotation();
			const FVector Arm = (HandX.GetLocation() - ForeX.GetLocation()).GetSafeNormal();   // (down the forearm, the model's own space)
			const FVector Ahead = (FVector(0.f, 1.f, 0.f) - Arm * Arm.Y).GetSafeNormal();        // (ahead, square to the forearm: the line a fist holds a haft along)
			UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS club: hand at %s, forearm runs %s, haft along %s"), *HandX.GetLocation().ToCompactString(), *Arm.ToCompactString(), *Ahead.ToCompactString());
			Club = JeebProps::MakeStatic(this, S, CM);
			if (Club)
			{
				Club->AttachToComponent(S, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("RightHand"));
				const FVector HeadDir = HandRef.Inverse().RotateVector(Ahead);
				Club->SetRelativeRotation(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), HeadDir.GetSafeNormal()));
				Club->SetRelativeLocation(HandRef.Inverse().RotateVector(Arm * GClubPalm.X + Ahead * GClubPalm.Y + FVector::CrossProduct(Arm, Ahead) * GClubPalm.Z));   // (the grip in the palm, past the wrist)
				Club->SetRelativeScale3D(FVector(1.7f));
				Club->SetCastShadow(true);
				Club->SetLightingChannels(true, true, false);
			}
		}
	}
	Body = S;
	FillLight = NewObject<UPointLightComponent>(this);
	FillLight->SetupAttachment(Root);
	FillLight->SetRelativeLocation(FVector(260.f, 0.f, 230.f * BossScale()));   // (ahead of his chest and over his head's height)
	FillLight->SetIntensityUnits(ELightUnits::Lumens);
	FillLight->SetIntensity(380.f);
	FillLight->SetAttenuationRadius(1000.f);
	FillLight->SetLightColor(FLinearColor(1.f, 0.88f, 0.74f));
	FillLight->SetCastShadows(false);
	FillLight->SetLightingChannels(false, true, false);   // (the cave's own channel: people, the cave's rock)
	FillLight->RegisterComponent();
	UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	const FLinearColor Red(0.55f, 0.03f, 0.02f), Rim(0.9f, 0.1f, 0.05f), Dust(0.62f, 0.55f, 0.44f);
	MarkDisc = Flat(this, 0.f, 1.f, 360.f, false, Red, ColorMat);
	MarkRing = Flat(this, 0.93f, 1.f, 360.f, false, Rim, ColorMat);
	MarkFan = Flat(this, 0.25f, 1.f, 200.f, false, Red, ColorMat);
	MarkLane = Flat(this, 0.f, 1.f, 0.f, true, Red, ColorMat);
	for (int32 i = 0; i < 2; ++i) Wave[i] = Flat(this, 0.9f, 1.f, 360.f, false, Dust, ColorMat);
}

void ATrollBoss::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	const EBossState St = StateNow();
	if (St == EBossState::Dead) return;
	const float S = BossScale();
	const FVector L = GetActorLocation();
	const float Low = (St == EBossState::Stunned) ? 0.7f : 1.f;   // (on one knee: everything lower)
	JeebHit::FCapsule C; C.A = L + FVector(0, 0, 60.f * S); C.B = L + FVector(0, 0, 165.f * S * Low); C.R = 62.f * S; C.Zone = JeebHit::Z_Torso; Out.Add(C);
	JeebHit::FCapsule H; H.A = H.B = L + GetActorForwardVector() * (12.f * S) + FVector(0, 0, 215.f * S * Low); H.R = 30.f * S; H.Zone = JeebHit::Z_Head; Out.Add(H);
}

// ------------------------------------------------------------------ the server's mind

void ATrollBoss::SetState(EBossState S, const TCHAR* Why)
{
	if (RepState != uint8(S)) UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS %s -> %s (%s) health %d/%d%s"), StateName(StateNow()), StateName(S), Why, Hp->Cur, Hp->Max, bPhase2 ? TEXT(" enraged") : TEXT(""));
	RepState = uint8(S);
	RepStateAt = ServerNow();
	bHitDone = false;
	HitSet.Reset();
}

void ATrollBoss::SendMove()
{
	RepMove.Loc = GetActorLocation();
	RepMove.Yaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 360.f * 65535.f));
	RepMove.Speed = uint16(FMath::Clamp(Speed, 0.f, 65000.f));
}
void ATrollBoss::OnRep_Move() { MoveAt = GetWorld()->GetTimeSeconds(); }

void ATrollBoss::Fighters(TArray<AKnightCharacter*>& Out) const
{
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		if (Alive(*It) && InArena(It->GetActorLocation())) Out.Add(*It);
}

AKnightCharacter* ATrollBoss::PickTarget(const TArray<AKnightCharacter*>& In) const
{
	// whoever hurt him most lately (8 s), else the nearest
	const double Now = GetWorld()->GetTimeSeconds();
	AKnightCharacter* Best = nullptr; float BestScore = -1.f;
	for (AKnightCharacter* K : In)
	{
		const FCredit* C = Credit.Find(KeyOf(K));
		const float Threat = (C && Now - C->At < 8.0) ? 1000.f + float(C->Damage) : 0.f;
		const float Score = Threat + 500.f / (1.f + FVector::Dist2D(K->GetActorLocation(), GetActorLocation()) / 100.f);
		if (Score > BestScore) { BestScore = Score; Best = K; }
	}
	return Best;
}

void ATrollBoss::Face(const FVector2D& To, float Rate, float Dt)
{
	const FVector2D D = To - FVector2D(GetActorLocation());
	if (D.SizeSquared() > 100.f) Yaw = FMath::FixedTurn(Yaw, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), Rate * Dt);
}

bool ATrollBoss::Step(const FVector2D& To, float Want, float Dt)
{
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, 900.f);
	const FVector2D At(GetActorLocation());
	FVector2D Dv = To - At;
	const float Len = Dv.Size();
	if (Len < 30.f) { Speed = FMath::Min(Speed, 40.f); return true; }
	FVector2D N = At + Dv / Len * FMath::Min(Len, Speed * Dt);
	// (his room is a clear round floor: no steering; he just never steps outside his circle)
	const FVector2D Off = N - ArenaC;
	if (Off.Size() > ArenaR) N = ArenaC + Off.GetSafeNormal() * ArenaR;
	SetActorLocation(FVector(N.X, N.Y, FloorZ));
	Face(To, 220.f, Dt);
	return false;
}

void ATrollBoss::Strike(AKnightCharacter* K, float Damage, float Push, bool bDrop, const FVector2D& From)
{
	if (!Alive(K)) return;
	const int32 Raw = FMath::Max(1, FMath::RoundToInt(Damage * Rand.FRandRange(0.88f, 1.12f) * (GTestSoft ? 0.2f : 1.f)));
	const float Was = K->GetHealth();
	// (the blow comes from From: for the shockwave that is the slam's spot, not his feet; he stands there for the moment the push is worked out)
	const FVector Keep = GetActorLocation();
	SetActorLocation(FVector(From.X, From.Y, FloorZ));
	K->Hurt(Raw, this);
	JeebHit::FReact R; R.Stun = bDrop ? 0.f : 0.35f; R.Push = Push; R.bDrop = bDrop;
	K->TakeReact(this, R);
	SetActorLocation(Keep);
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS %s strikes %s for %d raw (health %.0f -> %.0f)%s"), StateName(StateNow()), *Who(K), Raw, Was, K->GetHealth(), bDrop ? TEXT(", knocked down") : TEXT(""));
}

void ATrollBoss::SlamLands()
{
	const JeebTune::FValues& T = JeebTune::V();
	const FVector2D At(RepAim);
	TArray<AKnightCharacter*> F; Fighters(F);
	int32 N = 0;
	TSet<TWeakObjectPtr<AKnightCharacter>> Struck;
	for (AKnightCharacter* K : F)
		if (FVector::Dist2D(K->GetActorLocation(), FVector(At, 0.f)) < T.BossSlamRadius) { Strike(K, T.BossSlamDamage, 420.f, false, At); Struck.Add(K); ++N; }
	RepWave = FVector(At, FloorZ); RepWaveAt = ServerNow(); RepWaves = bPhase2 ? 2 : 1;
	for (int32 i = 0; i < RepWaves; ++i) { FWave W; W.At = At; W.From = ServerNow() + i * WaveGap; if (i == 0) W.Done = Struck; Waves.Add(W); }   // (the first ring passes those the club itself struck)
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS slam lands at %.0f %.0f: %d struck, %d shockwave%s"), At.X, At.Y, N, int32(RepWaves), RepWaves > 1 ? TEXT("s") : TEXT(""));
}

void ATrollBoss::SweepLands()
{
	const JeebTune::FValues& T = JeebTune::V();
	const FVector2D Me(GetActorLocation());
	const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	TArray<AKnightCharacter*> F; Fighters(F);
	int32 N = 0;
	for (AKnightCharacter* K : F)
	{
		const FVector2D D = FVector2D(K->GetActorLocation()) - Me;
		if (D.Size() > T.BossSweepReach || FVector2D::DotProduct(Fwd, D.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(100.f))) continue;
		Strike(K, T.BossSweepDamage, 900.f, false, Me); ++N;
	}
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS sweep: %d struck"), N);
}

// The shockwave rings run out along the floor; each player is judged once per ring, when it passes: on the ground it hurts and pushes
void ATrollBoss::TickWaves()
{
	const JeebTune::FValues& T = JeebTune::V();
	const double Now = ServerNow();
	for (int32 w = Waves.Num() - 1; w >= 0; --w)
	{
		FWave& W = Waves[w];
		const float R = float(Now - W.From) * T.BossWaveSpeed;
		if (R <= 0.f) continue;
		TArray<AKnightCharacter*> F; Fighters(F);
		for (AKnightCharacter* K : F)
		{
			if (W.Done.Contains(K)) continue;
			const float D = FVector2D::Distance(FVector2D(K->GetActorLocation()), W.At);
			if (D > R || D > T.BossWaveReach) continue;
			W.Done.Add(K);
			const UCharacterMovementComponent* Mv = K->GetCharacterMovement();
			const bool bAir = Mv && Mv->IsFalling() && K->GetActorLocation().Z - FloorZ > 100.f;   // (feet clear of the floor: a jump clears the ring)
			if (bAir) { UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS shockwave: %s jumped it"), *Who(K)); continue; }
			Strike(K, T.BossWaveDamage, 520.f, false, W.At);
		}
		W.Last = R;
		if (R > T.BossWaveReach + 100.f) Waves.RemoveAt(w);
	}
}

void ATrollBoss::StartFight(int32 Players)
{
	const JeebTune::FValues& T = JeebTune::V();
	// (health is sized once, here, for those in the room now; someone who walks in later changes nothing)
	const int32 Base = FMath::Max(1, FMath::RoundToInt(T.BossHealth));
	const int32 Lost = FMath::Max(0, Base - Hp->Cur);   // (struck awake: the blow that woke him stands)
	Hp->Max = FMath::Max(1, FMath::RoundToInt(T.BossHealth + T.BossHealthPerExtraPlayer * FMath::Max(0, Players - 1)));
	Hp->Cur = FMath::Max(1, Hp->Max - Lost);
	LastHp = Hp->Cur;
	Cool = 1.f; ChargeCool = 4.f; EmptyT = 0.f;
	SetState(EBossState::Wake, *FString::Printf(TEXT("%d in his chamber"), Players));
}

void ATrollBoss::Calm(const TCHAR* Why)
{
	Target = nullptr; Waves.Reset(); Credit.Reset();
	RepWaveAt = -100.0;   // (no ring left running on players' screens)
	bPhase2 = false;
	Hp->Max = FMath::Max(1, FMath::RoundToInt(JeebTune::V().BossHealth)); Hp->Reset(); LastHp = Hp->Cur;
	SetState(EBossState::Return, Why);
}

void ATrollBoss::Beaten(AActor* From)
{
	const JeebTune::FValues& T = JeebTune::V();
	const JeebFoes::FFoeDef* D = Def();
	Speed = 0.f; Target = nullptr; Waves.Reset();
	RepWaveAt = -100.0;
	SetState(EBossState::Dead, TEXT("beaten"));
	SendMove();
	// Credit: every account that did at least BossCreditMinShare of his health this fight, whose character is in the world now (alive, or
	// fallen and back on their feet: a player who died helping still earned it; one who has left the world has not) within BossCreditRange of him. One call each.
	const int32 Need = FMath::Max(1, FMath::CeilToInt(Hp->Max * T.BossCreditMinShare));
	int32 Paid = 0;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* K = *It;
		if (!K->GetController() || !K->GetSkills()) continue;
		const FCredit* C = Credit.Find(KeyOf(K));
		if (!C) continue;
		const float Dist = FVector::Dist(K->GetActorLocation(), GetActorLocation());
		if (C->Damage < Need || Dist > T.BossCreditRange)
		{
			UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS no credit for %s: damage %d (needs %d), %.0f m away"), *Who(K), C->Damage, Need, Dist / 100.f);
			continue;
		}
		++Paid;
		USkillComponent* Sk = K->GetSkills();
		UQuestComponent::OnFoeBeaten(K, TEXT("TrollBoss"));
		TArray<FInvSlot> Items; int32 Ingots = 0;
		if (D) { JeebFoes::RollLoot(*D, Rand, Items, Ingots); if (D->XP > 0) Sk->AddXP(ESkillType::Attack, D->XP); }
		Sk->AddIngots(Ingots);
		FString Got = Ingots > 0 ? FString::Printf(TEXT("%d ingots"), Ingots) : FString();
		TArray<FInvSlot> Left;
		for (const FInvSlot& I : Items)
		{
			if (I.Id == 0 || I.Count <= 0) continue;
			if (!Got.IsEmpty()) Got += TEXT(", ");
			Got += I.Count > 1 ? FString::Printf(TEXT("%d %s"), I.Count, *JeebItems::ItemName(I.Id)) : JeebItems::ItemName(I.Id);
			if (!Sk->AddInvItem(I.Id, I.Count)) Left.Add(I);
		}
		if (Left.Num() > 0)   // (a full pack: the rest lies at his own feet, an ordinary drop)
			if (ALootDrop* Drop = GetWorld()->SpawnActor<ALootDrop>(K->GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator)) { Drop->Setup(ELootLook::Beast, Left, 0); Sk->Say(4.f, FColor::Orange, TEXT("Your pack is full: the rest of your share lies at your feet.")); }
		Sk->Say(7.f, FColor(255, 215, 90), FString::Printf(TEXT("%s is beaten!  Your share: %s."), *BossName(), Got.IsEmpty() ? TEXT("nothing this time") : *Got));
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS credit %s (%s): damage %d of %d, %d XP, loot %s"), *Who(K), *KeyOf(K), C->Damage, Hp->Max, D ? D->XP : 0, *Got);
	}
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS beaten by %s: %d of %d who hurt him get credit; back in %.0f s"), *Who(HitterOf(From)), Paid, Credit.Num(), T.BossRespawnSeconds);
	Credit.Reset();
}

void ATrollBoss::Rise()
{
	SetActorLocation(FVector(Home, FloorZ));
	Yaw = HomeYaw; Speed = 0.f; bPhase2 = false;
	Hp->Max = FMath::Max(1, FMath::RoundToInt(JeebTune::V().BossHealth)); Hp->Reset(); LastHp = Hp->Cur;
	Credit.Reset(); Waves.Reset();
	SetState(EBossState::Sleep, TEXT("stands again"));
}

void ATrollBoss::TickMind(float Dt)
{
	const JeebTune::FValues& T = JeebTune::V();
	const float St = StateTime();
	const EBossState S = StateNow();
	Cool -= Dt; ChargeCool -= Dt;
	const float Fast = bPhase2 ? 0.8f : 1.f;
	if (S == EBossState::Dead)
	{
		float Respawn = T.BossRespawnSeconds;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("BossRespawn="), Respawn);
#endif
		if (St > FMath::Max(Respawn, DeadLie + 2.f)) Rise();
		return;
	}
	TickWaves();
	TArray<AKnightCharacter*> F; Fighters(F);
	const FVector2D Me(GetActorLocation());

	if (TestLoop > 0)   // (pictures: one blow over and over at a spot ahead, whoever is or is not in the room)
	{
		if (S == EBossState::Sleep || S == EBossState::Chase || S == EBossState::Return)
		{
			const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
			if (TestLoop != 7) Speed = 0.f;
			if (TestLoop == 7) { const FVector2D SideV(-FMath::Sin(FMath::DegreesToRadians(HomeYaw)), FMath::Cos(FMath::DegreesToRadians(HomeYaw))); Step(ArenaC + (FMath::Fmod(float(ServerNow()), 16.f) < 8.f ? 1.f : -1.f) * SideV * 600.f, T.BossWalkSpeed, Dt); return; }
			if (St > 1.6f)
			{
				if (TestLoop == 1) { RepAim = FVector(Me + Fwd * 380.f, FloorZ); RepWind = T.BossSlamWindup; SetState(EBossState::SlamWind, TEXT("test")); }
				else if (TestLoop == 2) { RepWind = T.BossSweepWindup; SetState(EBossState::SweepWind, TEXT("test")); }
				else if (TestLoop == 3) { SetActorLocation(FVector(Home, FloorZ)); Yaw = HomeYaw; ChargeDir = FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))); RepAim = FVector(ArenaC - (Home - ArenaC), FloorZ); RepWind = T.BossChargeWindup; SetState(EBossState::ChargeWind, TEXT("test")); }
				else if (TestLoop == 4) { bPhase2 = !bPhase2; SetState(EBossState::Enrage, TEXT("test")); }
				else if (TestLoop == 5) { Hp->Cur = 0; Beaten(nullptr); }
				else if (TestLoop == 6) SetState(EBossState::Wake, TEXT("test"));
			}
			return;
		}
	}
	else
	{
		// nobody alive in the room for a while: he gives up, heals and walks home
		if (S != EBossState::Sleep && S != EBossState::Return)
		{
			EmptyT = F.Num() == 0 ? EmptyT + Dt : 0.f;
			if (EmptyT > T.BossResetSeconds && S != EBossState::Charging) { Calm(TEXT("nobody left in his chamber")); return; }
		}
		// half health, once: the roar
		if (!bPhase2 && S == EBossState::Chase && Hp->Cur <= Hp->Max * FMath::Clamp(T.BossPhase2At, 0.05f, 0.95f)) { bPhase2 = true; Speed = 0.f; SetState(EBossState::Enrage, TEXT("half health")); return; }
	}

	switch (S)
	{
	case EBossState::Sleep:
		Speed = 0.f; Yaw = FMath::FixedTurn(Yaw, HomeYaw, 90.f * Dt);
		if (F.Num() > 0) StartFight(F.Num());
		break;
	case EBossState::Wake:
		Speed = 0.f;
		if (AKnightCharacter* K = PickTarget(F)) Face(FVector2D(K->GetActorLocation()), 120.f, Dt);
		if (St >= WakeT) SetState(EBossState::Chase, TEXT("the fight is on"));
		break;
	case EBossState::Return:
		if (Step(Home, T.BossWalkSpeed, Dt)) { Speed = 0.f; SetState(EBossState::Sleep, TEXT("home")); }
		break;
	case EBossState::Chase:
	{
		AKnightCharacter* K = PickTarget(F);
		Target = K;
		if (!K) { Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 900.f); break; }
		const FVector2D TP(K->GetActorLocation());
		const float D = FVector2D::Distance(Me, TP);
		if (Cool <= 0.f)
		{
			int32 Near = 0; for (AKnightCharacter* O : F) if (FVector2D::Distance(Me, FVector2D(O->GetActorLocation())) < T.BossSweepReach * 0.85f) ++Near;
			if (D > T.BossChargeMin && ChargeCool <= 0.f)
			{
				Speed = 0.f; RepWind = T.BossChargeWindup * Fast; RepAim = FVector(TP, FloorZ);
				SetState(EBossState::ChargeWind, TEXT("charge")); break;
			}
			if (D < T.BossSweepReach * 0.85f && (Near >= 2 || Rand.FRand() < 0.4f))
			{
				Speed = 0.f; RepWind = T.BossSweepWindup * Fast;
				SetState(EBossState::SweepWind, TEXT("sweep")); break;
			}
			if (D < 470.f)
			{
				Speed = 0.f; RepWind = T.BossSlamWindup * Fast;
				// (the spot is where his man stands now, no nearer than his own feet allow: step out of the circle and it misses)
				const FVector2D Dir = (TP - Me).GetSafeNormal();
				RepAim = FVector(Me + Dir * FMath::Clamp(D, 260.f, 470.f), FloorZ);
				SetState(EBossState::SlamWind, TEXT("slam")); break;
			}
		}
		if (D > 330.f) Step(TP, T.BossWalkSpeed * (bPhase2 ? T.BossPhase2Speed : 1.f), Dt);
		else { Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 900.f); Face(TP, 200.f, Dt); }
		break;
	}
	case EBossState::SlamWind:
		Speed = 0.f; Face(FVector2D(RepAim), 140.f, Dt);
		if (St >= RepWind) SetState(EBossState::SlamHit, TEXT("the club comes down"));
		break;
	case EBossState::SlamHit:
		if (!bHitDone && St >= SlamHitDelay) { bHitDone = true; SlamLands(); }
		if (St >= SlamHitT) { Cool = Rand.FRandRange(T.BossCoolMin, T.BossCoolMax) * (bPhase2 ? 0.7f : 1.f); SetState(EBossState::Chase, TEXT("recovered")); }
		break;
	case EBossState::SweepWind:
		Speed = 0.f;
		if (AKnightCharacter* K = Target.Get()) if (St < RepWind * 0.6f) Face(FVector2D(K->GetActorLocation()), 110.f, Dt);   // (he commits early: run round behind him)
		if (St >= RepWind) SetState(EBossState::SweepHit, TEXT("the sweep"));
		break;
	case EBossState::SweepHit:
		if (!bHitDone && St >= SweepHitDelay) { bHitDone = true; SweepLands(); }
		if (St >= SweepHitT) { Cool = Rand.FRandRange(T.BossCoolMin, T.BossCoolMax) * (bPhase2 ? 0.7f : 1.f); SetState(EBossState::Chase, TEXT("recovered")); }
		break;
	case EBossState::ChargeWind:
	{
		Speed = 0.f;
		if (TestLoop == 0)
		{
			// he follows his man until three quarters through the wind-up, then the lane is fixed: sidestep late
			if (AKnightCharacter* K = Target.Get()) if (St < RepWind * 0.75f && Alive(K)) Face(FVector2D(K->GetActorLocation()), 240.f, Dt);
			ChargeDir = FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
			// (the lane's end: where that line leaves his circle)
			const FVector2D Rel = Me - ArenaC;
			const float B = FVector2D::DotProduct(Rel, ChargeDir), Cc = Rel.SizeSquared() - ArenaR * ArenaR;
			const float Len = -B + FMath::Sqrt(FMath::Max(0.f, B * B - Cc));
			RepAim = FVector(Me + ChargeDir * FMath::Max(Len, 100.f), FloorZ);
		}
		if (St >= RepWind) SetState(EBossState::Charging, TEXT("he runs"));
		break;
	}
	case EBossState::Charging:
	{
		Speed = T.BossChargeSpeed;
		FVector2D N = Me + ChargeDir * Speed * Dt;
		const bool bEnd = FVector2D::Distance(N, ArenaC) >= ArenaR - 5.f || FVector2D::DotProduct(FVector2D(RepAim) - N, ChargeDir) <= 0.f;
		if (FVector2D::Distance(N, ArenaC) > ArenaR) N = ArenaC + (N - ArenaC).GetSafeNormal() * ArenaR;
		SetActorLocation(FVector(N.X, N.Y, FloorZ));
		for (AKnightCharacter* K : F)
		{
			if (HitSet.Contains(K)) continue;
			if (FVector2D::Distance(FVector2D(K->GetActorLocation()), N) > 130.f * BossScale()) continue;
			HitSet.Add(K);
			Strike(K, T.BossChargeDamage, 700.f, true, N - ChargeDir * 100.f);
		}
		if (bEnd || St > 3.f)
		{
			Speed = 0.f; ChargeCool = T.BossChargeEvery * (bPhase2 ? 0.7f : 1.f);
			RepWind = T.BossChargeStun;
			SetState(EBossState::Stunned, TEXT("into the wall"));
		}
		break;
	}
	case EBossState::Stunned:
		Speed = 0.f;
		if (St >= RepWind) { Cool = 0.6f; SetState(EBossState::Chase, TEXT("shakes it off")); }
		break;
	case EBossState::Enrage:
		Speed = 0.f;
		if (!bHitDone && St >= EnragePushAt)
		{
			bHitDone = true;
			for (AKnightCharacter* K : F)
				if (FVector2D::Distance(FVector2D(K->GetActorLocation()), Me) < 900.f) { JeebHit::FReact R; R.Stun = 0.3f; R.Push = 750.f; K->TakeReact(this, R); }
		}
		if (St >= EnrageT) { Cool = 0.5f; SetState(EBossState::Chase, TEXT("enraged")); }
		break;
	default: break;
	}
}

// ------------------------------------------------------------------ every machine

void ATrollBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
#if !UE_BUILD_SHIPPING
	JeebBossTestTick(this, Dt);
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
		Cur = FVector2D::Distance(Cur, Want) > 800.f ? Want : FMath::Vector2DInterpTo(Cur, Want, Dt, 12.f);
		Speed = RepMove.Speed;
		Yaw = FMath::FixedTurn(GetActorRotation().Yaw, RYaw, 500.f * Dt);
		SetActorLocationAndRotation(FVector(Cur.X, Cur.Y, FloorZ), FRotator(0.f, Yaw, 0.f));   // (the chamber's own flat floor: the hill is over him, no ground lookup)
	}
	TickLook(Dt);
}

void ATrollBoss::TickLook(float Dt)
{
	if (!Body) return;
	const JeebTune::FValues& T = JeebTune::V();
	const EBossState S = StateNow();
	const float St = StateTime();
	const float Sc = BossScale();
	Body->SetVisibility(!(S == EBossState::Dead && St > DeadLie), true);
	if (!Body->GetRelativeScale3D().Equals(FVector(Sc), 0.001f)) Body->SetRelativeScale3D(FVector(Sc));
	// the clip over his gaits
	UAnimSequence* Act = nullptr; float At = 0.f, W = 1.f;
	const float Wind = FMath::Max(RepWind, 0.1f);
	switch (S)
	{
	case EBossState::Wake:       Act = Clips[5]; At = FMath::Lerp(RoarFrom, RoarTo, FMath::Clamp(St / WakeT, 0.f, 1.f)); W = St > WakeT - 0.2f ? 0.f : 1.f; break;
	case EBossState::Enrage:     Act = Clips[5]; At = FMath::Lerp(RoarFrom, RoarTo, FMath::Clamp(St / EnrageT, 0.f, 1.f)); W = St > EnrageT - 0.2f ? 0.f : 1.f; break;
	case EBossState::SlamWind:   Act = Clips[3]; At = SlamTop * FMath::Clamp(St / Wind, 0.f, 1.f); break;
	case EBossState::SlamHit:    Act = Clips[3]; At = FMath::Lerp(SlamTop, SlamEnd, FMath::Clamp(St / SlamHitT, 0.f, 1.f)); W = St > SlamHitT - 0.2f ? 0.f : 1.f; break;
	case EBossState::SweepWind:  Act = Clips[4]; At = FMath::Lerp(SweepFrom, SweepTop, FMath::Clamp(St / Wind, 0.f, 1.f)); break;
	case EBossState::SweepHit:   Act = Clips[4]; At = FMath::Lerp(SweepTop, SweepEnd, FMath::Clamp(St / SweepHitT, 0.f, 1.f)); W = St > SweepHitT - 0.2f ? 0.f : 1.f; break;
	case EBossState::ChargeWind: Act = Clips[5]; At = 1.1f * FMath::Clamp(St / Wind, 0.f, 1.f); break;
	case EBossState::Stunned:    Act = Clips[3]; At = 2.1f + 0.12f * FMath::Sin(St * 3.f); W = St > Wind - 0.25f ? 0.f : 1.f; break;   // (down on one hand, heaving)
	case EBossState::Dead:       Act = Clips[6]; At = FMath::Min(St, Clips[6] ? Clips[6]->GetPlayLength() - 0.03f : 2.f); break;
	default: W = 0.f; break;
	}
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance()))
	{
		const bool bRun = S == EBossState::Charging;
		const float Rate = bRun ? Speed / (RunClipSpeed * Sc) : Speed / (WalkClipSpeed * Sc);
		A->Drive(bRun ? 4 : (Speed > 25.f ? 1 : 0), bRun ? FMath::Clamp(Rate, 0.5f, 1.6f) : FMath::Clamp(Rate, 0.5f, 3.6f), 0.f);
		A->DriveAct(W > 0.f ? Act : nullptr, At, W);
	}
	if (BodyMat)
	{
		// enraged: a flushed, angry skin with a faint pulse
		const float Flush = bPhase2 && S != EBossState::Dead ? 1.f : 0.f;
		BodyMat->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor::White, FLinearColor(1.25f, 0.72f, 0.62f), Flush));
		BodyMat->SetVectorParameterValue(TEXT("Glow"), FLinearColor(0.035f, 0.004f, 0.f) * Flush * (1.f + 0.4f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.f)));
	}

	// the floor marks (the tells) and the shockwave, from the replicated state alone
	const float Z = FloorZ + 5.f;
	auto Show = [](UProceduralMeshComponent* M, bool b) { if (M && M->IsVisible() != b) M->SetVisibility(b); };
	const bool bSlam = S == EBossState::SlamWind || (S == EBossState::SlamHit && St < SlamHitDelay);
	Show(MarkDisc, bSlam); Show(MarkRing, bSlam);
	if (bSlam && MarkDisc && MarkRing)
	{
		const float Fill = S == EBossState::SlamHit ? 1.f : FMath::Clamp(St / Wind, 0.f, 1.f);
		MarkRing->SetWorldLocation(FVector(RepAim.X, RepAim.Y, Z + 1.f)); MarkRing->SetWorldScale3D(FVector(T.BossSlamRadius, T.BossSlamRadius, 1.f));
		MarkDisc->SetWorldLocation(FVector(RepAim.X, RepAim.Y, Z)); MarkDisc->SetWorldScale3D(FVector(T.BossSlamRadius * FMath::Max(Fill, 0.05f), T.BossSlamRadius * FMath::Max(Fill, 0.05f), 1.f));
	}
	const bool bSweep = S == EBossState::SweepWind || (S == EBossState::SweepHit && St < SweepHitDelay);
	Show(MarkFan, bSweep);
	if (bSweep && MarkFan)
	{
		const float Grow = S == EBossState::SweepHit ? 1.f : FMath::Lerp(0.45f, 1.f, FMath::Clamp(St / Wind, 0.f, 1.f));
		MarkFan->SetWorldLocation(FVector(GetActorLocation().X, GetActorLocation().Y, Z));
		MarkFan->SetWorldRotation(FRotator(0.f, Yaw, 0.f));
		MarkFan->SetWorldScale3D(FVector(T.BossSweepReach * Grow, T.BossSweepReach * Grow, 1.f));
	}
	const bool bLane = S == EBossState::ChargeWind;
	Show(MarkLane, bLane);
	if (bLane && MarkLane)
	{
		const FVector2D Me(GetActorLocation()), D = FVector2D(RepAim) - Me;
		MarkLane->SetWorldLocation(FVector(Me.X, Me.Y, Z));
		MarkLane->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f));
		MarkLane->SetWorldScale3D(FVector(FMath::Max(D.Size(), 10.f) * FMath::Lerp(0.3f, 1.f, FMath::Clamp(St / Wind, 0.f, 1.f)), 260.f * Sc, 1.f));
	}
	const float Wt = float(ServerNow() - RepWaveAt);
	for (int32 i = 0; i < 2; ++i)
	{
		if (!Wave[i]) continue;
		const float R = (Wt - i * WaveGap) * T.BossWaveSpeed;
		const bool bOn = i < RepWaves && R > 20.f && R < T.BossWaveReach && S != EBossState::Dead;
		Show(Wave[i], bOn);
		if (bOn) { Wave[i]->SetWorldLocation(FVector(RepWave.X, RepWave.Y, Z + 2.f)); Wave[i]->SetWorldScale3D(FVector(R, R, 1.f)); }
	}
}

// ------------------------------------------------------------------ tests (single player consoles; the online script: Tools/boss_net.sh)
#if !UE_BUILD_SHIPPING
struct FBossTest
{
	TArray<TWeakObjectPtr<AKnightCharacter>> P;
	float Clock = 0.f, StageAt = 0.f, BothAt = -1.f, SeeAt = 0.f;
	int32 Stage = 0, Ingots0[2] = { 0, 0 };
	float Hp0[2] = { 0.f, 0.f };
	static void Put(AKnightCharacter* K, const FVector& At, float Yaw)
	{
		K->SetActorLocation(At + FVector(0.f, 0.f, 110.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (APlayerController* PC = Cast<APlayerController>(K->GetController())) { PC->SetControlRotation(FRotator(0.f, Yaw, 0.f)); PC->ClientSetRotation(FRotator(0.f, Yaw, 0.f)); }
	}
	static int32 QuestStep(const AKnightCharacter* K) { const UQuestComponent* Q = K->GetQuests(); const FQuestProgress* Pr = Q ? Q->Find(FName(TEXT("CaveTroll"))) : nullptr; return Pr ? (Pr->bDone ? 99 : int32(Pr->Step)) : -1; }
	void Server(ATrollBoss* B, float Dt)
	{
		UWorld* W = B->GetWorld();
		Clock += Dt;
		const JeebCaves::FCave* C = JeebCaves::Boss();
		if (!C) return;
		P.RemoveAll([](const TWeakObjectPtr<AKnightCharacter>& K) { return !K.IsValid(); });
		for (TActorIterator<AKnightCharacter> It(W); It; ++It) if (It->GetController() && It->GetSkills() && Cast<APlayerController>(It->GetController()) && !P.Contains(*It) && P.Num() < 2) { P.Add(*It); UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSSTEST player %d is %s (%s)"), P.Num(), *Who(*It), *ATrollBoss::KeyOf(*It)); }
		if (P.Num() < 2) return;
		if (BothAt < 0.f) BothAt = Clock;
		AKnightCharacter* A = P[0].Get(); AKnightCharacter* Bk = P[1].Get();
		const float Since = Clock - StageAt;
		auto Next = [&](const TCHAR* What) { ++Stage; StageAt = Clock; UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSSTEST stage %d: %s"), Stage, What); };
		auto Check = [&](bool bOk, const FString& What) { UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSSTEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); };
		const FVector Door = C->Arena - FVector(C->ArenaD, 0.f) * (C->ArenaR + 150.f);
		const FVector2D Side(-C->ArenaD.Y, C->ArenaD.X);
		const float In = FMath::RadiansToDegrees(FMath::Atan2(C->ArenaD.Y, C->ArenaD.X));
		const FVector2D O2 = C->Mouth - C->D * 900.f;
		const FVector Out(O2, JeebFoes::Ground(O2.X, O2.Y));
		auto Hit = [&](AKnightCharacter* K, float Share) { B->Hp->ApplyDamage(FMath::Max(1, FMath::RoundToInt(B->Hp->Max * Share)), K, false); };
		switch (Stage)
		{
		case 0:
			if (Clock < BothAt + 10.f) return;
			for (AKnightCharacter* K : { A, Bk }) if (UQuestComponent* Q = K->GetQuests()) { FQuestProgress Pr; Pr.Key = FName(TEXT("CaveTroll")); Q->Quests.Add(Pr); }
			Check(QuestStep(A) == 0 && QuestStep(Bk) == 0, TEXT("both hold the quest at its kill step"));
			Check(B->StateNow() == EBossState::Sleep && B->Hp->Cur == B->Hp->Max, FString::Printf(TEXT("he sleeps at full health before anyone comes (%d/%d)"), B->Hp->Cur, B->Hp->Max));
			// a blow from outside his room must not count
			{ const int32 Was = B->Hp->Cur; B->Hp->ApplyDamage(50, A, false); Check(B->Hp->Cur == Was && B->StateNow() == EBossState::Sleep, TEXT("a blow from outside the chamber does nothing")); }
			Put(A, Door + FVector(Side * 250.f, 0.f), In); Put(Bk, Door - FVector(Side * 250.f, 0.f), In);
			Hp0[0] = A->GetHealth(); Hp0[1] = Bk->GetHealth();
			Next(TEXT("both set inside the chamber's door"));
			return;
		case 1:
			if (Since < 4.f) return;
			Check(B->IsAwake(), FString::Printf(TEXT("he woke when they came in (state %s)"), StateName(B->StateNow())));
			Check(B->Hp->Max == FMath::RoundToInt(JeebTune::V().BossHealth + JeebTune::V().BossHealthPerExtraPlayer), FString::Printf(TEXT("health scaled for two players (%d)"), B->Hp->Max));
			Next(TEXT("the fight runs up to 40 s: his blows must land"));
			return;
		case 2:
			if (Since < 14.f) return;
			if (Since < 40.f && A->GetHealth() >= Hp0[0] && Bk->GetHealth() >= Hp0[1]) return;
			Check(A->GetHealth() < Hp0[0] || Bk->GetHealth() < Hp0[1], FString::Printf(TEXT("his blows hurt someone (%.0f -> %.0f, %.0f -> %.0f)"), Hp0[0], A->GetHealth(), Hp0[1], Bk->GetHealth()));
			Check(A->GetHealth() > 0.f && Bk->GetHealth() > 0.f, TEXT("both still stand (test blows are soft)"));
			Put(A, Door + FVector(Side * 250.f, 0.f), In); Put(Bk, Door - FVector(Side * 250.f, 0.f), In);
			Hit(A, 0.3f); Hit(Bk, 0.25f);
			Next(TEXT("both strike him to 45%"));
			return;
		case 3:
			if (Since < 7.f) return;
			Check(B->IsEnraged(), FString::Printf(TEXT("enraged under half health (%d/%d, state %s)"), B->Hp->Cur, B->Hp->Max, StateName(B->StateNow())));
			Ingots0[0] = A->GetSkills()->GetIngots(); Ingots0[1] = Bk->GetSkills()->GetIngots();
			Put(A, Door + FVector(Side * 250.f, 0.f), In); Put(Bk, Door - FVector(Side * 250.f, 0.f), In);
			Hit(A, 0.2f); Hit(Bk, 0.3f);
			Next(TEXT("both strike him down"));
			return;
		case 4:
			if (Since < 2.f) return;
			Check(B->StateNow() == EBossState::Dead, TEXT("he is beaten"));
			Check(QuestStep(A) == 1 && QuestStep(Bk) == 1, FString::Printf(TEXT("both quests moved on to the talk step (%d, %d)"), QuestStep(A), QuestStep(Bk)));
			Check(A->GetSkills()->GetIngots() > Ingots0[0] && Bk->GetSkills()->GetIngots() > Ingots0[1], FString::Printf(TEXT("both got their own loot (ingots %d -> %d, %d -> %d)"), Ingots0[0], A->GetSkills()->GetIngots(), Ingots0[1], Bk->GetSkills()->GetIngots()));
			{ const int32 Was = B->Hp->Cur; B->Hp->ApplyDamage(50, A, false); Check(B->Hp->Cur == Was, TEXT("a beaten boss takes no more blows")); }
			Put(A, Out, In); Put(Bk, Out + FVector(200.f, 0.f, 0.f), In);
			Next(TEXT("both outside; waiting for him to stand again (-BossRespawn)"));
			return;
		case 5:
			if (B->StateNow() == EBossState::Dead && Since < 70.f) return;
			Check(B->StateNow() == EBossState::Sleep && B->Hp->Cur == B->Hp->Max && !B->IsEnraged(), FString::Printf(TEXT("he stood again after %.0f s (state %s, %d/%d)"), Since, StateName(B->StateNow()), B->Hp->Cur, B->Hp->Max));
			Put(A, Door + FVector(Side * 250.f, 0.f), In); Put(Bk, Door - FVector(Side * 250.f, 0.f), In);
			Next(TEXT("both back in: he wakes on them again"));
			return;
		case 6:
			if (Since < 5.f) return;
			Put(A, Door + FVector(Side * 250.f, 0.f), In);
			Hit(A, 0.1f);
			Check(B->IsAwake() && B->Hp->Cur < B->Hp->Max, FString::Printf(TEXT("second fight on, hurt (%d/%d)"), B->Hp->Cur, B->Hp->Max));
			Put(A, Out, In); Put(Bk, Out + FVector(200.f, 0.f, 0.f), In);
			Next(TEXT("both outside the cave"));
			return;
		case 7:
			if (Since < JeebTune::V().BossResetSeconds + 14.f) return;
			Check((B->StateNow() == EBossState::Sleep || B->StateNow() == EBossState::Return) && B->Hp->Cur == B->Hp->Max, FString::Printf(TEXT("left alone he went home and healed (state %s, %d/%d)"), StateName(B->StateNow()), B->Hp->Cur, B->Hp->Max));
			Check(QuestStep(A) == 1, TEXT("the quest kept its place"));
			Next(TEXT("done"));
			return;
		default: return;
		}
	}
	void Client(ATrollBoss* B, float Dt)
	{
		Clock += Dt;
		if (Clock < SeeAt + 3.f) return;
		SeeAt = Clock;
		const APlayerController* PC = B->GetWorld()->GetFirstPlayerController();   // (this machine's own player: the test's log only)
		const AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSSSEE state %s for %.1f s, health %d/%d, enraged %d, at %.0f %.0f, wave %.1f s ago; me: in his chamber %d, health %.0f, quest step %d"), StateName(B->StateNow()), B->StateTime(), B->Hp->Cur, B->Hp->Max, B->IsEnraged() ? 1 : 0,
			B->GetActorLocation().X, B->GetActorLocation().Y, float(B->ServerNow() - B->RepWaveAt), Me && ATrollBoss::InArena(Me->GetActorLocation()) ? 1 : 0, Me ? Me->GetHealth() : -1.f, Me ? QuestStep(Me) : -2);
	}
};
static FBossTest GBossTest;

void JeebBossTestTick(ATrollBoss* B, float Dt)
{
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("TrollBossTest"));
	if (bOn) { if (B->HasAuthority() && B->GetNetMode() != NM_Standalone) GBossTest.Server(B, Dt); else if (!B->HasAuthority()) GBossTest.Client(B, Dt); }
	// single player consoles (the server's side of a solo game): go to his door, take the quest, make him repeat a blow for pictures
	static TAutoConsoleVariable<int32> CVarGo(TEXT("jeeb.Test.GoBoss"), 0, TEXT("Test builds, single player: 1 puts you inside the door of the cave troll's chamber (Trollmaw Cave), 2 in the chamber's middle, 3 outside the cave's mouth; then back to 0."));
	static TAutoConsoleVariable<int32> CVarDo(TEXT("jeeb.Test.BossDo"), 0, TEXT("Test builds, single player: the cave troll repeats one move whoever is there: 1 slam, 2 sweep, 3 charge, 4 enrage roar, 5 dies, 6 wake roar, 7 walks to and fro, 8 stands still at home; 0 his own mind."));
	static TAutoConsoleVariable<int32> CVarQuest(TEXT("jeeb.Test.BossQuest"), 0, TEXT("Test builds, single player: 1 gives you the cave troll quest at its kill step; then back to 0."));
	if (!B->HasAuthority()) return;
	if (B->TestLoop != CVarDo.GetValueOnGameThread() && B->StateNow() != EBossState::Dead)   // (a new move for the pictures starts from his own place)
	{
		B->SetActorLocation(FVector(B->Home, B->FloorZ)); B->Yaw = B->HomeYaw; B->Speed = 0.f; B->Waves.Reset(); B->RepWaveAt = -100.0;
		B->SetState(EBossState::Sleep, TEXT("test"));
	}
	B->TestLoop = CVarDo.GetValueOnGameThread();
	APlayerController* PC = B->GetWorld()->GetFirstPlayerController();   // (test consoles: single player's own pawn)
	AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
	const JeebCaves::FCave* C = JeebCaves::Boss();
	if (!Me || !C) return;
	if (const int32 Go = CVarGo.GetValueOnGameThread())
	{
		CVarGo->Set(0, ECVF_SetByConsole);
		const float In = FMath::RadiansToDegrees(FMath::Atan2(C->ArenaD.Y, C->ArenaD.X));
		const FVector2D O = C->Mouth - C->D * 800.f;
		if (Go == 3) FBossTest::Put(Me, FVector(O, JeebFoes::Ground(O.X, O.Y)), FMath::RadiansToDegrees(FMath::Atan2(C->D.Y, C->D.X)));
		else FBossTest::Put(Me, Go == 2 ? C->Arena : C->Arena - FVector(C->ArenaD, 0.f) * (C->ArenaR + 150.f), In);
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS test: put %s"), Go == 3 ? TEXT("outside the cave") : Go == 2 ? TEXT("in the chamber's middle") : TEXT("inside the chamber's door"));
	}
	if (CVarQuest.GetValueOnGameThread() != 0)
	{
		CVarQuest->Set(0, ECVF_SetByConsole);
		if (UQuestComponent* Q = Me->GetQuests()) if (!Q->Find(FName(TEXT("CaveTroll")))) { FQuestProgress Pr; Pr.Key = FName(TEXT("CaveTroll")); Q->Quests.Add(Pr); UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS test: quest given")); }
	}
}
#endif
