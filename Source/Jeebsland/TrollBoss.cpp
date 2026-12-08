#include "TrollBoss.h"
#include "Caves.h"
#include "DeepCaves.h"
#include "JeebTuning.h"
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "Deeds.h"
#include "HealthComponent.h"
#include "NpcBody.h"
#include "FoeData.h"
#include "Loot.h"
#include "JeebProps.h"
#include "Inventory.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Camera/PlayerCameraManager.h"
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
	constexpr float RoarFrom = 1.2f, RoarTo = 3.7f, WakeT = 3.0f, EnrageT = 2.0f, EnragePushAt = 0.9f;
	constexpr float DeadLie = 12.f, WaveGap = 0.55f;
	constexpr float DeathStretch = 1.4f;   // (playtest 2026-12-05) the death clip's fall over this many times its own length, eased at the end
	constexpr float ClubLetGo = 0.55f;     // (playtest 2026-12-05) s into the death when his hand opens and the club falls free
	constexpr float FlashT = 0.09f;        // (playtest 2026-12-05) the hit flash: under 0.1 s, and capped so he never goes white
	// (playtest 2026-12-05: the club sat on the floor 0.6 s, then popped) after the blow the clip runs on through the hold quickly and the
	// club lifts back up as the clip hands back to his stance over a longer, eased blend
	float SlamRecover(float St)
	{
		constexpr float Impact = 1.82f, Hold = 2.45f;
		if (St < SlamHitDelay) return FMath::Lerp(SlamTop, Impact, St / SlamHitDelay);
		if (St < 0.5f) return FMath::Lerp(Impact, Hold, (St - SlamHitDelay) / (0.5f - SlamHitDelay));
		const float U = FMath::Clamp((St - 0.5f) / (SlamHitT - 0.5f), 0.f, 1.f);
		return FMath::Lerp(Hold, SlamEnd, 1.f - FMath::Square(1.f - U));
	}
	float SlamRecoverW(float St)
	{
		const float U = FMath::Clamp((St - 0.75f) / (SlamHitT - 0.1f - 0.75f), 0.f, 1.f);
		return 1.f - U * U * (3.f - 2.f * U);
	}
	constexpr float RockDrop = 0.55f;   // s from his blow on the floor until the stones land (they fall from the roof)
	constexpr float RoofUp = 950.f;     // cm over the chamber floor the stones fall from
	constexpr float RunClipSpeed = 631.6f, WalkClipSpeed = 41.5f;   // cm/s the planted foot covers at the rig's own size (people_export.py)
	constexpr float ArenaEdge = 520.f;   // cm past the boss's own circle that still count as the chamber's floor (players)
	const TCHAR* StateName(EBossState S)
	{
		static const TCHAR* N[] = { TEXT("Sleep"), TEXT("Wake"), TEXT("Chase"), TEXT("SlamWind"), TEXT("SlamHit"), TEXT("SweepWind"), TEXT("SweepHit"), TEXT("ChargeWind"), TEXT("Charging"), TEXT("Stunned"), TEXT("Enrage"), TEXT("Return"), TEXT("Dead"), TEXT("RockWind"), TEXT("RockHit") };
		return N[FMath::Min(int32(S), 14)];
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
	// (playtest 2026-12-05) his body blocks players: a capsule that only pawns bump into (no camera, arrows or traces), sized in BeginPlay
	Block = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Block"));
	Block->SetupAttachment(Root);
	Block->InitCapsuleSize(110.f, 210.f);
	Block->SetCollisionObjectType(ECC_WorldDynamic);
	Block->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Block->SetCollisionResponseToAllChannels(ECR_Ignore);
	Block->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Block->SetGenerateOverlapEvents(false);
	Block->SetCanEverAffectNavigation(false);
	Block->CanCharacterStepUpOn = ECB_No;
	Block->SetHiddenInGame(true);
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
	DOREPLIFETIME(ATrollBoss, Phase);
	DOREPLIFETIME(ATrollBoss, RepRocks);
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
	if (Block) { Block->SetCapsuleSize(45.f * S, 105.f * S);   /* (2026-12-06: 55 held a troll 163 cm off, only 39 cm inside his 124 cm hurt boxes; 45 lets the club reach) */ Block->SetRelativeLocation(FVector(0.f, 0.f, 105.f * S)); }   // (his belly's width; a knight stands just outside his reach of 260)
	Hp->HitHeight = 130.f * S; Hp->HitRadius = 60.f * S; Hp->BarHeight = 170.f * S;   // (BarHeight: where his damage numbers pop, at his chest: there is no small bar over him)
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
			AKnightCharacter* K = HitterOf(From);
			if (K && InArena(K->GetActorLocation())) return true;
			// (2026-12-05b) say so, rather than nothing at all: an arrow from the passage, or a swing through the doorway
			if (K && K->GetSkills() && JeebCaves::InBossCave(K->GetActorLocation()))
			{
				const double Now = GetWorld()->GetTimeSeconds();
				double& Last = ToldOut.FindOrAdd(K);
				if (Now - Last > 6.0) { Last = Now; K->GetSkills()->Say(4.f, FColor::Orange, FString::Printf(TEXT("%s is out of reach: step into his chamber to hurt him."), *BossName())); }
			}
			return false;
		};
		Hp->OnDamaged = [this](AActor* From)
		{
			const int32 Took = FMath::Max(0, LastHp - Hp->Cur);
			LastHp = Hp->Cur;
			if (Took > 0) { HitFlash = FlashT; Flinch = 1.f; }   // (a listen server's or single player's own look; players' machines: OnHitSeen)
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
	Hp->OnHitSeen = [this]() { HitFlash = FlashT; Flinch = 1.f; };   // (players' machines: the server says he was hit: a flash and a flinch)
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
				ClubRel = Club->GetRelativeTransform();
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
	FillLight->SetIntensity(190.f);   // (380 until 2026-12-06, owner: cave lights 50% less)
	FillLight->SetAttenuationRadius(1000.f);
	FillLight->SetLightColor(FLinearColor(1.f, 0.88f, 0.74f));
	FillLight->SetCastShadows(false);
	FillLight->SetLightingChannels(false, true, false);   // (the cave's own channel: people, the cave's rock)
	FillLight->RegisterComponent();
	BuildFx();
	// (2026-12-06) the chamber's flat floor for the dropped club alone (only physics bodies touch it; the cave's own floor may have no collision here)
	DropFloor = NewObject<UBoxComponent>(this);
	DropFloor->SetUsingAbsoluteLocation(true); DropFloor->SetUsingAbsoluteRotation(true); DropFloor->SetUsingAbsoluteScale(true);
	DropFloor->SetBoxExtent(FVector(ArenaR + 900.f, ArenaR + 900.f, 20.f));
	DropFloor->SetCollisionObjectType(ECC_WorldStatic);
	DropFloor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	DropFloor->SetCollisionResponseToAllChannels(ECR_Ignore);
	DropFloor->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	DropFloor->SetGenerateOverlapEvents(false);
	DropFloor->SetCanEverAffectNavigation(false);
	DropFloor->SetHiddenInGame(true);
	DropFloor->RegisterComponent();
	DropFloor->SetWorldLocation(FVector(ArenaC, FloorZ - 20.f));
}

void ATrollBoss::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	const EBossState St = StateNow();
	if (St == EBossState::Dead) return;
	const float S = BossScale();
	const FVector L = GetActorLocation();
	const float Low = (St == EBossState::Stunned) ? 0.7f : 1.f;   // (on one knee: everything lower)
	JeebHit::FCapsule C; C.A = L + FVector(0, 0, 60.f * S); C.B = L + FVector(0, 0, 165.f * S * Low); C.R = 62.f * S; C.Zone = JeebHit::Z_Torso; Out.Add(C);
	// (2026-12-06, measured) his legs: a blow at a troll's or a knight's waist height (about 1 m) passed under the torso's round bottom by 3-50 cm and never counted
	JeebHit::FCapsule Lg; Lg.A = L + FVector(0, 0, -40.f); Lg.B = L + FVector(0, 0, 60.f * S); Lg.R = 62.f * S; Lg.Zone = JeebHit::Z_Leg; Out.Add(Lg);
	JeebHit::FCapsule H; H.A = H.B = L + GetActorForwardVector() * (12.f * S) + FVector(0, 0, 215.f * S * Low); H.R = 30.f * S; H.Zone = JeebHit::Z_Head; Out.Add(H);
}

// ------------------------------------------------------------------ the server's mind

void ATrollBoss::SetState(EBossState S, const TCHAR* Why)
{
	if (RepState != uint8(S)) UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS %s -> %s (%s) health %d/%d%s"), StateName(StateNow()), StateName(S), Why, Hp->Cur, Hp->Max, Phase >= 3 ? TEXT(" enraged") : Phase == 2 ? TEXT(" angered") : TEXT(""));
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

void ATrollBoss::Strike(AKnightCharacter* K, float Damage, float Push, bool bDrop, const FVector2D& From, float Stun, bool bKnock)
{
	if (!Alive(K)) return;
	const int32 Raw = FMath::Max(1, FMath::RoundToInt(Damage * Rand.FRandRange(0.88f, 1.12f) * (GTestSoft ? 0.2f : 1.f)));
	const float Was = K->GetHealth();
	// (the blow comes from From: for the shockwave that is the slam's spot, not his feet; he stands there for the moment the push is worked out)
	// (playtest 2026-12-05: a man standing right on From would get no direction at all: nudge From back along the line from his body)
	FVector2D Src = From;
	if (FVector2D::Distance(Src, FVector2D(K->GetActorLocation())) < 40.f)
	{
		const FVector2D Away = (FVector2D(K->GetActorLocation()) - FVector2D(GetActorLocation())).GetSafeNormal();
		Src = FVector2D(K->GetActorLocation()) - (Away.IsNearlyZero() ? FVector2D(FRotator(0.f, Yaw, 0.f).Vector()) : Away) * 100.f;
	}
	const FVector Keep = GetActorLocation();
	SetActorLocation(FVector(Src.X, Src.Y, FloorZ));
	const bool bGuardUp = K->IsBlockingNow() && !K->IsGuardBroken();
	K->Hurt(Raw, this);
	if (bKnock)
	{
		// (2026-12-06, owner) the slam and sweep knock him down; a shield that took the whole blow (no health lost, guard whole) staggers instead
		const bool bShielded = bGuardUp && K->GetHealth() >= Was && !K->IsGuardBroken();
		const bool bDown = K->BigKnock(this, K->GetActorLocation() - FVector(Src.X, Src.Y, FloorZ), bShielded, Stun, Push);
		SetActorLocation(Keep);
		UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS %s strikes %s for %d raw (health %.0f -> %.0f), %s"), StateName(StateNow()), *Who(K), Raw, Was, K->GetHealth(), bDown ? TEXT("knocked down") : bShielded ? TEXT("blocked: staggered") : TEXT("staggered (down already or just up)"));
		return;
	}
	JeebHit::FReact R; R.Stun = bDrop ? 0.f : Stun; R.Push = Push; R.bDrop = bDrop;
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
		if (FVector::Dist2D(K->GetActorLocation(), FVector(At, 0.f)) < T.BossSlamRadius)
		{
			// (playtest 2026-12-05: the club's own blow pushes away from HIM, a big flinch: from the circle's middle a man standing on it had no way out)
			Strike(K, T.BossSlamDamage, 520.f, false, FVector2D(GetActorLocation()), 0.55f, true); Struck.Add(K); ++N;
		}
	RepWave = FVector(At, FloorZ); RepWaveAt = ServerNow(); RepWaves = Phase >= 2 ? 2 : 1;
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
		Strike(K, T.BossSweepDamage, 900.f, false, Me, 0.55f, true); ++N;
	}
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS sweep: %d struck"), N);
}

// (2026-12-05b) the rockfall lands: anyone under a stone (BossRockRadius of its spot) is struck, once, however many stones reach them
void ATrollBoss::RocksLand()
{
	const JeebTune::FValues& T = JeebTune::V();
	TArray<AKnightCharacter*> F; Fighters(F);
	int32 N = 0;
	for (AKnightCharacter* K : F)
		for (const FVector_NetQuantize& R : RepRocks)
			if (FVector::Dist2D(K->GetActorLocation(), R) < T.BossRockRadius) { Strike(K, T.BossRockDamage, 300.f, false, FVector2D(R)); ++N; break; }
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS rockfall lands: %d stones, %d struck"), RepRocks.Num(), N);
}

// (2026-12-05b) a new phase: he stops, roars and shoves everyone near away (the Enrage state), then fights on harder
void ATrollBoss::ToPhase(int32 P)
{
	Phase = uint8(FMath::Clamp(P, 1, 3));
	Speed = 0.f; bCombo = false;
	RockCool = 2.f;   // (the new blow comes soon after the roar)
	SetState(EBossState::Enrage, Phase >= 3 ? TEXT("enraged") : TEXT("angered"));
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
	Cool = 1.f; ChargeCool = 4.f; EmptyT = 0.f; RockCool = 3.f; bCombo = false;
	SetState(EBossState::Wake, *FString::Printf(TEXT("%d in his chamber"), Players));
}

void ATrollBoss::Calm(const TCHAR* Why)
{
	Target = nullptr; Waves.Reset(); Credit.Reset();
	RepWaveAt = -100.0;   // (no ring left running on players' screens)
	Phase = 1; RepRocks.Reset(); bCombo = false;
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
		TArray<FInvSlot> Items; int32 GotIngots = 0;
		if (D) { JeebFoes::RollLoot(*D, Rand, Items, GotIngots); if (D->XP > 0) Sk->AddXP(ESkillType::Attack, D->XP); }
		if (D) UDeedsComponent::NoteLoot(K, D->Key, Items);   // (2026-12-08: the keepsakes, Deeds.h)
		Sk->AddIngots(GotIngots);
		FString Got = GotIngots > 0 ? FString::Printf(TEXT("%d ingots"), GotIngots) : FString();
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
	Yaw = HomeYaw; Speed = 0.f; Phase = 1; RepRocks.Reset(); bCombo = false;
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
	const float Fast = Phase >= 3 ? 0.8f : 1.f;
	const float Rest = Phase >= 3 ? 0.7f : Phase == 2 ? 0.85f : 1.f;   // (the pause between blows)
	RockCool -= Dt;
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
				else if (TestLoop == 4) { Phase = Phase >= 3 ? 1 : 3; SetState(EBossState::Enrage, TEXT("test")); }
				else if (TestLoop == 5) { Hp->Cur = 0; Beaten(nullptr); }
				else if (TestLoop == 6) SetState(EBossState::Wake, TEXT("test"));
				else if (TestLoop == 9) { RepRocks.Reset(); for (int32 k = 0; k < 4; ++k) { const float A = 2.f * PI * k / 4.f + 0.4f; RepRocks.Add(FVector(Me + Fwd * 500.f + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 380.f, FloorZ)); } RepWind = T.BossRockWindup; SetState(EBossState::RockWind, TEXT("test")); }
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
		// (2026-12-05b) three phases by health, each begun with a roar: angered (the rockfall, two shockwaves), then enraged
		if (S == EBossState::Chase)
		{
			const float P2 = FMath::Clamp(T.BossPhase2At, 0.05f, 0.95f), P3 = FMath::Clamp(T.BossPhase3At, 0.02f, P2);
			if (Phase < 2 && Hp->Cur <= Hp->Max * P2) { ToPhase(2); return; }
			if (Phase < 3 && Hp->Cur <= Hp->Max * P3) { ToPhase(3); return; }
		}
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
			// (angered and enraged) he hammers the floor and the roof comes down: a shadow grows under each stone before it falls
			if (Phase >= 2 && RockCool <= 0.f && Rand.FRand() < 0.4f)
			{
				RepRocks.Reset();
				for (AKnightCharacter* O : F)
				{
					if (RepRocks.Num() >= 4) break;
					const FVector2D Off(Rand.FRandRange(-70.f, 70.f), Rand.FRandRange(-70.f, 70.f));
					RepRocks.Add(FVector(FVector2D(O->GetActorLocation()) + Off, FloorZ));
				}
				const int32 Want = FMath::Min(6, RepRocks.Num() + (Phase >= 3 ? 3 : 2));
				for (int32 Tries = 0; RepRocks.Num() < Want && Tries < 40; ++Tries)
				{
					const float Ang = Rand.FRandRange(0.f, 2.f * PI), Rr = FMath::Sqrt(Rand.FRand()) * (ArenaR + 250.f);
					const FVector2D Q = ArenaC + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rr;
					if (FVector2D::Distance(Q, Me) < 450.f) continue;
					bool bFar = true; for (const FVector_NetQuantize& O : RepRocks) bFar &= FVector2D::Distance(Q, FVector2D(O)) > 480.f;
					if (bFar) RepRocks.Add(FVector(Q, FloorZ));
				}
				Speed = 0.f; RepWind = T.BossRockWindup * Fast;
				SetState(EBossState::RockWind, *FString::Printf(TEXT("rockfall, %d stones"), RepRocks.Num())); break;
			}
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
		if (D > 330.f) Step(TP, T.BossWalkSpeed * (Phase >= 3 ? T.BossPhase2Speed : 1.f), Dt);
		else { Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 900.f); Face(TP, 200.f, Dt); }
		break;
	}
	case EBossState::SlamWind:
		Speed = 0.f;
		// (playtest 2026-12-05: the slam landed beside its man) the spot follows him for the first two thirds of the wind-up, and he turns
		// to face it quickly; the last third the spot is fixed, so the tell still gives a fair moment to step out of the circle
		if (AKnightCharacter* K = Target.Get(); Alive(K) && St < RepWind * 0.65f)
		{
			const FVector2D TP(K->GetActorLocation()), Dir = (TP - Me).GetSafeNormal();
			if (!Dir.IsNearlyZero()) RepAim = FVector(Me + Dir * FMath::Clamp(FVector2D::Distance(Me, TP), 260.f, 470.f), FloorZ);
		}
		Face(FVector2D(RepAim), 300.f, Dt);
		if (St >= RepWind) SetState(EBossState::SlamHit, TEXT("the club comes down"));
		break;
	case EBossState::SlamHit:
		if (!bHitDone && St >= SlamHitDelay) { bHitDone = true; SlamLands(); }
		if (St >= SlamHitT)
		{
			// (enraged) often a second slam straight after the first, at wherever his man is now: a shorter tell, still a tell
			AKnightCharacter* K = Target.Get();
			if (Phase >= 3 && !bCombo && TestLoop == 0 && Alive(K) && FVector2D::Distance(Me, FVector2D(K->GetActorLocation())) < 560.f && Rand.FRand() < 0.55f)
			{
				bCombo = true;
				const FVector2D TP(K->GetActorLocation()), Dir = (TP - Me).GetSafeNormal();
				RepAim = FVector(Me + Dir * FMath::Clamp(FVector2D::Distance(Me, TP), 260.f, 470.f), FloorZ);
				RepWind = FMath::Max(0.55f, T.BossSlamWindup * 0.6f);
				SetState(EBossState::SlamWind, TEXT("and again"));
				break;
			}
			bCombo = false;
			Cool = Rand.FRandRange(T.BossCoolMin, T.BossCoolMax) * Rest; SetState(EBossState::Chase, TEXT("recovered"));
		}
		break;
	case EBossState::SweepWind:
		Speed = 0.f;
		if (AKnightCharacter* K = Target.Get()) if (St < RepWind * 0.6f) Face(FVector2D(K->GetActorLocation()), 110.f, Dt);   // (he commits early: run round behind him)
		if (St >= RepWind) SetState(EBossState::SweepHit, TEXT("the sweep"));
		break;
	case EBossState::SweepHit:
		if (!bHitDone && St >= SweepHitDelay) { bHitDone = true; SweepLands(); }
		if (St >= SweepHitT) { Cool = Rand.FRandRange(T.BossCoolMin, T.BossCoolMax) * Rest; SetState(EBossState::Chase, TEXT("recovered")); }
		break;
	case EBossState::RockWind:
		Speed = 0.f; Face(ArenaC, 90.f, Dt);
		if (St >= RepWind) SetState(EBossState::RockHit, TEXT("he hammers the floor"));
		break;
	case EBossState::RockHit:
		if (!bHitDone && St >= SlamHitDelay + RockDrop) { bHitDone = true; RocksLand(); }
		if (St >= FMath::Max(SlamHitT, SlamHitDelay + RockDrop + 0.3f))
		{
			RockCool = T.BossRockEvery * (Phase >= 3 ? 0.7f : 1.f);
			Cool = Rand.FRandRange(T.BossCoolMin, T.BossCoolMax) * Rest; SetState(EBossState::Chase, TEXT("recovered"));
		}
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
			Speed = 0.f; ChargeCool = T.BossChargeEvery * (Phase >= 3 ? 0.7f : 1.f);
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
	// (playtest 2026-12-05) his body blocks players while he stands; lying dead (and gone) it doesn't. On the server only: a client draws him a
	// little behind the server, and its own blocking disagreed with the server's (corrections next to him in boss_net.sh); the server's
	// movement check alone keeps players out of him, and a client that walks in is set back outside by the usual correction
	if (Block)
	{
		const ECollisionEnabled::Type Want = !HasAuthority() || StateNow() == EBossState::Dead ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics;
		if (Block->GetCollisionEnabled() != Want) Block->SetCollisionEnabled(Want);
	}
	TickLook(Dt);
	TickClubDrop(Dt, StateNow(), StateTime());
	TickRoarCam(Dt, StateNow(), StateTime());
}

void ATrollBoss::TickLook(float Dt)
{
	if (!Body) return;
	const JeebTune::FValues& T = JeebTune::V();
	const EBossState S = StateNow();
	const float St = StateTime();
	const float Sc = BossScale();
	Body->SetVisibility(!(S == EBossState::Dead && St > DeadLie), true);
	if (FillLight)   // (2026-12-06 polish: his own fill light fades as he lies dead, instead of lighting the empty floor once he is gone)
	{
		const float Want = S == EBossState::Dead ? 190.f * (1.f - FMath::SmoothStep(2.f, DeadLie, St)) : 190.f;
		if (!FMath::IsNearlyEqual(FillLight->Intensity, Want, 0.5f)) FillLight->SetIntensity(Want);
		if (FillLight->IsVisible() != (Want > 0.5f)) FillLight->SetVisibility(Want > 0.5f);
	}
	if (!Body->GetRelativeScale3D().Equals(FVector(Sc), 0.001f)) Body->SetRelativeScale3D(FVector(Sc));
	// the clip over his gaits
	UAnimSequence* Act = nullptr; float At = 0.f, W = 1.f;
	const float Wind = FMath::Max(RepWind, 0.1f);
	switch (S)
	{
	case EBossState::Wake:       Act = Clips[5]; At = FMath::Lerp(RoarFrom, RoarTo, FMath::Clamp(St / WakeT, 0.f, 1.f)); W = St > WakeT - 0.2f ? 0.f : 1.f; break;
	case EBossState::Enrage:     Act = Clips[5]; At = FMath::Lerp(RoarFrom, RoarTo, FMath::Clamp(St / EnrageT, 0.f, 1.f)); W = St > EnrageT - 0.2f ? 0.f : 1.f; break;
	case EBossState::SlamWind:   Act = Clips[3]; At = SlamTop * FMath::Clamp(St / Wind, 0.f, 1.f); break;
	case EBossState::SlamHit:    Act = Clips[3]; At = SlamRecover(St); W = SlamRecoverW(St); break;
	case EBossState::SweepWind:  Act = Clips[4]; At = FMath::Lerp(SweepFrom, SweepTop, FMath::Clamp(St / Wind, 0.f, 1.f)); break;
	case EBossState::SweepHit:   Act = Clips[4]; At = FMath::Lerp(SweepTop, SweepEnd, FMath::Clamp(St / SweepHitT, 0.f, 1.f)); W = St > SweepHitT - 0.2f ? 0.f : 1.f; break;
	case EBossState::ChargeWind: Act = Clips[5]; At = 1.1f * FMath::Clamp(St / Wind, 0.f, 1.f); break;
	case EBossState::Stunned:    Act = Clips[3]; At = 2.1f + 0.12f * FMath::Sin(St * 3.f); W = St > Wind - 0.25f ? 0.f : 1.f; break;   // (down on one hand, heaving)
	case EBossState::RockWind:   Act = Clips[3]; At = SlamTop * FMath::Clamp(St / Wind, 0.f, 1.f); break;   // (2026-12-05b: the club up, then down on the floor)
	case EBossState::RockHit:    Act = Clips[3]; At = SlamRecover(St); W = SlamRecoverW(St); break;
	case EBossState::Dead:
	{
		// (playtest 2026-12-05: the body snapped flat) the fall plays a little slower and eases into the floor at its end, no hard stop
		const float Len = Clips[6] ? Clips[6]->GetPlayLength() - 0.03f : 2.f;
		const float U = FMath::Clamp(St / (Len * DeathStretch), 0.f, 1.f);
		Act = Clips[6]; At = Len * FMath::Sin(U * 0.5f * PI); break;
	}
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
		// angered: a little flushed; enraged: a flushed, angry skin with a faint pulse. Hit: a quick warm flash (2026-12-05b: arrows and blows show)
		const float Flush = Phase >= 3 && S != EBossState::Dead ? 1.f : Phase == 2 && S != EBossState::Dead ? 0.35f : 0.f;
		// (playtest 2026-12-05: he flashed solid white) a short, capped warm lift: at most a quarter brighter and a faint glow, under 0.1 s
		const float Fl = FMath::Clamp(HitFlash / FlashT, 0.f, 1.f);
		BodyMat->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FMath::Lerp(FLinearColor::White, FLinearColor(1.25f, 0.72f, 0.62f), Flush), FLinearColor(1.25f, 1.15f, 1.05f), 0.8f * Fl));
		BodyMat->SetVectorParameterValue(TEXT("Glow"), FLinearColor(0.035f, 0.004f, 0.f) * Flush * (1.f + 0.4f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.f)) + FLinearColor(0.02f, 0.014f, 0.01f) * Fl);
	}
	HitFlash = FMath::Max(0.f, HitFlash - Dt);
	// the flinch: a short jolt back from the blow and a settle (looks only; his place is the server's)
	if (Flinch > 0.f)
	{
		Flinch = FMath::Max(0.f, Flinch - Dt * 4.f);
		const float J = FMath::Sin(PI * (1.f - Flinch)) * Flinch;
		Body->SetRelativeLocation(FVector(-18.f * Sc * J, 0.f, -4.f * Sc * J));
	}
	else if (!Body->GetRelativeLocation().IsNearlyZero()) Body->SetRelativeLocation(FVector::ZeroVector);
	TickFx(Dt);
}

// (playtest 2026-12-05: at his death the club popped upright in his hand; 2026-12-06: real physics instead of a scripted fall) his hand
// opens a moment into the fall: the held club hides and a loose copy takes its place with the hand's speed, a capsule body under physics
// that falls, tumbles and lies on the chamber's floor. Looks only, on each players' machine on its own (never replicated).
void ATrollBoss::ClearDrop()
{
	if (DropMesh) { DropMesh->DestroyComponent(); DropMesh = nullptr; }
	if (DropBody) { DropBody->DestroyComponent(); DropBody = nullptr; }
	if (Club) Club->SetHiddenInGame(false);
	bClubDropped = false; bClubLogged = false;
}

void ATrollBoss::TickClubDrop(float Dt, EBossState S, float St)
{
	if (!Club || !Body || Dt <= 0.f) return;
	if (S != EBossState::Dead)
	{
		if (bClubDropped) ClearDrop();
		ClubLast = Club->GetComponentLocation();
		return;
	}
	if (St > DeadLie) { if (bClubDropped && DropMesh) { ClearDrop(); bClubDropped = true; Club->SetHiddenInGame(true); } return; }   // (he is gone: so is the club)
	if (!bClubDropped)
	{
		if (St < ClubLetGo) { ClubLast = Club->GetComponentLocation(); return; }
		bClubDropped = true; bClubLogged = false; ClubT = 0.f; ClubStill = 0.f;
		const UStaticMesh* M = Club->GetStaticMesh();
		if (!M) return;
		const FTransform X = Club->GetComponentTransform();
		const FVector Vel = ((X.GetLocation() - ClubLast) / Dt).GetClampedToMaxSize(300.f);
		// the body: a capsule along the mesh's longest side, as thick as the head
		const FBoxSphereBounds B = M->GetBounds();
		const FVector E = B.BoxExtent * X.GetScale3D().GetAbsMax();
		const int32 L = E.X >= E.Y && E.X >= E.Z ? 0 : E.Y >= E.Z ? 1 : 2;
		const FVector LongLocal = L == 0 ? FVector(1.f, 0.f, 0.f) : L == 1 ? FVector(0.f, 1.f, 0.f) : FVector(0.f, 0.f, 1.f);
		const float R = FMath::Max(8.f, 0.8f * FMath::Max(E[(L + 1) % 3], E[(L + 2) % 3]));
		const float HH = FMath::Max(E[L], R + 1.f);
		DropBody = NewObject<UCapsuleComponent>(this);
		DropBody->SetUsingAbsoluteLocation(true); DropBody->SetUsingAbsoluteRotation(true); DropBody->SetUsingAbsoluteScale(true);
		DropBody->SetCapsuleSize(R, HH);
		DropBody->SetCollisionObjectType(ECC_PhysicsBody);
		DropBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		DropBody->SetCollisionResponseToAllChannels(ECR_Ignore);
		DropBody->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		DropBody->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		DropBody->SetGenerateOverlapEvents(false);
		DropBody->SetCanEverAffectNavigation(false);
		DropBody->SetHiddenInGame(true);
		DropBody->RegisterComponent();
		const FQuat Q = X.GetRotation() * FQuat::FindBetweenNormals(FVector(0.f, 0.f, 1.f), LongLocal);
		DropBody->SetWorldLocationAndRotation(X.TransformPosition(B.Origin), Q);
		DropBody->SetSimulatePhysics(true);
		DropBody->SetMassOverrideInKg(NAME_None, 40.f, true);
		DropBody->SetLinearDamping(0.4f); DropBody->SetAngularDamping(4.f);   // (a capsule rolls on a flat floor: well damped)
		DropBody->SetPhysicsLinearVelocity(Vel);
		DropMesh = NewObject<UStaticMeshComponent>(this);
		DropMesh->SetStaticMesh(const_cast<UStaticMesh*>(M));
		DropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DropMesh->SetCastShadow(true);
		DropMesh->SetLightingChannels(true, true, false);
		for (int32 i = 0; i < Club->GetNumMaterials(); ++i) DropMesh->SetMaterial(i, Club->GetMaterial(i));
		DropMesh->SetupAttachment(DropBody);
		DropMesh->RegisterComponent();
		DropMesh->SetWorldTransform(X);
		Club->SetHiddenInGame(true);
		return;
	}
	// (the measure: once it lies still, how level it lies and how far from him; JEEBBOSS club settled)
	if (DropBody && !bClubLogged)
	{
		ClubT += Dt;
		if (ClubT > 2.5f && DropBody->IsSimulatingPhysics() && DropBody->GetPhysicsLinearVelocity().Size() < 30.f) DropBody->SetSimulatePhysics(false);   // (down and only rolling slowly: it stops there)
		ClubStill = !DropBody->IsSimulatingPhysics() || DropBody->GetPhysicsLinearVelocity().Size() < 5.f && DropBody->GetPhysicsAngularVelocityInDegrees().Size() < 5.f ? ClubStill + Dt : 0.f;
		if (ClubStill > 0.5f || ClubT > 8.f)
		{
			bClubLogged = true;
			const FVector Ax = DropBody->GetUpVector();
			const float Deg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FMath::Abs(Ax.Z), 0.f, 1.f)));
			const FVector P = DropBody->GetComponentLocation();
			UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS club settled%s after %.1f s: %.1f deg from level, %.0f cm from him, %.0f cm over his floor"), ClubStill > 0.5f ? TEXT("") : TEXT(" (still moving)"), ClubT, Deg, FVector::Dist2D(P, GetActorLocation()), P.Z - FloorZ);
		}
	}
}

// (playtest 2026-12-05: the enrage roar played out of frame) for the first moment of the roar the local player's camera turns toward his
// head, eased, so the roar reads; after that the player has the camera again. Looks only (a local camera; nothing the server decides).
void ATrollBoss::TickRoarCam(float Dt, EBossState S, float St)
{
	if (S != EBossState::Enrage || St > 1.0f || IsRunningDedicatedServer()) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();   // (the local player's own view only)
	if (!PC || !PC->IsLocalController()) return;
	const APawn* P = PC->GetPawn();
	if (!P || !InArena(P->GetActorLocation())) return;
	const FVector Eye = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : P->GetActorLocation();
	const FVector Head = GetActorLocation() + FVector(0.f, 0.f, 190.f * BossScale());
	FRotator Want = (Head - Eye).Rotation();
	Want.Pitch = FMath::Clamp(Want.Pitch, -20.f, 22.f);
	const FRotator Cur = PC->GetControlRotation();
	const FRotator D = (Want - Cur).GetNormalized();
	if (FMath::Abs(D.Yaw) < 3.f && FMath::Abs(D.Pitch) < 3.f) return;
	const float K = 1.f - FMath::Exp(-3.5f * Dt);
	PC->SetControlRotation(FRotator(Cur.Pitch + D.Pitch * K, Cur.Yaw + D.Yaw * K, Cur.Roll));
}


// ------------------------------------------------------------------ the tells, as the cave itself would show them (2026-12-05b)
// The owner: "the red lines on the ground look kind of weird and unnatural. I like the moves and mechanics of getting hit, just not the
// animations of the red hit areas." Same spots, sizes and timings as the old marks; only the looks changed: a soft dark shadow grows where
// a blow will land, the floor cracks under the slam, dust lifts and stones trickle from the roof before the rockfall, the shockwave is a
// low rolling ring of dust. Every machine draws them from the replicated state alone; nothing here decides anything.
namespace
{
	TAutoConsoleVariable<float> CVarFxDust(TEXT("jeeb.Boss.Dust"), 0.16f, TEXT("The cave troll's dust: brightness (M_BossFx Bright; unlit, so keep it low in the dark chamber)."));
	TAutoConsoleVariable<float> CVarFxDustOp(TEXT("jeeb.Boss.DustOpacity"), 0.55f, TEXT("The cave troll's dust: opacity."));
	TAutoConsoleVariable<float> CVarFxShade(TEXT("jeeb.Boss.Shade"), 0.7f, TEXT("The cave troll's tells: how dark the growing shadow gets where a blow will land (0..1)."));
	constexpr int32 NumPuffs = 80, NumStones = 48;
	inline float Ease(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

	// A flat soft shape on the floor, its opacity in the vertices (unit size): 0 a round shadow, 1 the sweep's fan (200 degrees about +X),
	// 2 a lane along +X (0..1) and -0.5..0.5 across, 3 a thin ring (the shockwave's dust)
	UProceduralMeshComponent* SoftShape(AActor* Owner, int32 Kind, const FLinearColor& Rgb, UMaterialInterface* Mat)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(Owner);
		PM->SetupAttachment(Owner->GetRootComponent());
		PM->SetUsingAbsoluteLocation(true); PM->SetUsingAbsoluteRotation(true); PM->SetUsingAbsoluteScale(true);
		PM->RegisterComponent();
		TArray<FVector> V, N; TArray<int32> T; TArray<FLinearColor> C;
		TArray<float> Us, UA, Vs, VA;   // the two directions' samples and their opacities
		bool bPolar = true;
		switch (Kind)
		{
		case 0: Us = { 0.f, 0.3f, 0.55f, 0.75f, 0.88f, 1.f }; UA = { 1.f, 1.f, 0.85f, 0.55f, 0.22f, 0.f }; for (int32 j = 0; j <= 40; ++j) { Vs.Add(-PI + 2.f * PI * j / 40.f); VA.Add(1.f); } break;
		case 1: Us = { 0.12f, 0.3f, 0.6f, 0.85f, 1.f }; UA = { 0.f, 0.75f, 1.f, 0.65f, 0.f }; for (int32 j = 0; j <= 28; ++j) { const float A = FMath::DegreesToRadians(-100.f + 200.f * j / 28.f); Vs.Add(A); VA.Add(1.f - Ease((FMath::Abs(FMath::RadiansToDegrees(A)) - 65.f) / 35.f)); } break;
		case 2: bPolar = false; for (int32 i = 0; i <= 12; ++i) { Us.Add(i / 12.f); UA.Add(i == 0 ? 0.3f : (i == 12 ? 0.f : 1.f)); } Vs = { -0.5f, -0.36f, -0.18f, 0.f, 0.18f, 0.36f, 0.5f }; VA = { 0.f, 0.55f, 1.f, 1.f, 1.f, 0.55f, 0.f }; break;
		default: Us = { 0.8f, 0.92f, 1.f, 1.07f }; UA = { 0.f, 1.f, 0.75f, 0.f }; for (int32 j = 0; j <= 48; ++j) { Vs.Add(-PI + 2.f * PI * j / 48.f); VA.Add(1.f); } break;
		}
		for (int32 i = 0; i < Us.Num(); ++i)
			for (int32 j = 0; j < Vs.Num(); ++j)
			{
				V.Add(bPolar ? FVector(FMath::Cos(Vs[j]) * Us[i], FMath::Sin(Vs[j]) * Us[i], 0.f) : FVector(Us[i], Vs[j], 0.f));
				N.Add(FVector::UpVector);
				FLinearColor Cl = Rgb; Cl.A = UA[i] * VA[j]; C.Add(Cl);
			}
		const int32 NV = Vs.Num();
		for (int32 i = 0; i + 1 < Us.Num(); ++i)
			for (int32 j = 0; j + 1 < NV; ++j)
			{
				const int32 A = i * NV + j, B = A + 1, Cc = A + NV, D = Cc + 1;
				T.Append({ A, B, Cc, B, D, Cc });
			}
		PM->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		PM->SetLightingChannels(true, true, false);
		if (Mat) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Mat, Owner)) { D->SetScalarParameterValue(TEXT("Opacity"), 0.f); D->SetScalarParameterValue(TEXT("Bright"), 1.f); PM->SetMaterial(0, D); }
		PM->SetVisibility(false);
		return PM;
	}
	void SetOpacity(UProceduralMeshComponent* M, float A)
	{
		if (!M) return;
		const bool bOn = A > 0.005f;
		if (M->IsVisible() != bOn) M->SetVisibility(bOn);
		if (bOn) if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0))) D->SetScalarParameterValue(TEXT("Opacity"), A);
	}
}

void ATrollBoss::BuildFx()
{
	UMaterialInterface* Fx = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_BossFx.M_BossFx"));
	if (!Fx) UE_LOG(LogJeebBoss, Warning, TEXT("JEEBBOSS /Game/M_BossFx is missing (Tools/build_boss_fx.py): no tells drawn"));
	const FLinearColor Dark(0.012f, 0.009f, 0.007f), DustRgb(0.16f, 0.14f, 0.115f);
	for (int32 i = 0; i < 7; ++i) Shade[i] = SoftShape(this, 0, Dark, Fx);
	FanShade = SoftShape(this, 1, Dark, Fx);
	LaneShade = SoftShape(this, 2, Dark, Fx);
	for (int32 i = 0; i < 2; ++i) Wave[i] = SoftShape(this, 3, DustRgb, Fx);
	Cracks = NewObject<UProceduralMeshComponent>(this);
	Cracks->SetupAttachment(Root);
	Cracks->SetUsingAbsoluteLocation(true); Cracks->SetUsingAbsoluteRotation(true); Cracks->SetUsingAbsoluteScale(true);
	Cracks->RegisterComponent();
	Cracks->SetWorldTransform(FTransform::Identity);
	Cracks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cracks->SetCastShadow(false);
	if (Fx) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Fx, this)) { D->SetScalarParameterValue(TEXT("Opacity"), 1.f); Cracks->SetMaterial(0, D); }
	Cracks->SetVisibility(false);
	// dust: soft balls of M_BossFx (Soft 1: no hard rim, fading where they meet the rock), each its own fade in its first custom float
	Puffs = NewObject<UInstancedStaticMeshComponent>(this);
	Puffs->SetupAttachment(Root);
	Puffs->SetUsingAbsoluteLocation(true); Puffs->SetUsingAbsoluteRotation(true); Puffs->SetUsingAbsoluteScale(true);
	Puffs->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetCastShadow(false);
	Puffs->NumCustomDataFloats = 1;
	Puffs->SetHasPerInstancePrevTransforms(true);
	Puffs->RegisterComponent();
	Puffs->SetWorldTransform(FTransform::Identity);
	if (Fx) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Fx, this))
	{
		D->SetScalarParameterValue(TEXT("Soft"), 1.f);
		D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.55f, 0.45f));
		Puffs->SetMaterial(0, D);
	}
	PuffList.SetNum(NumPuffs); PuffPrev.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), NumPuffs);
	for (int32 i = 0; i < NumPuffs; ++i) { Puffs->AddInstance(PuffPrev[i], true); Puffs->SetCustomDataValue(i, 0, 0.f, false); }
	// stones from the roof (the troll kit's rock: small ones trickle, big ones in the rockfall), lit by the torches
	Stones = NewObject<UInstancedStaticMeshComponent>(this);
	Stones->SetupAttachment(Root);
	Stones->SetUsingAbsoluteLocation(true); Stones->SetUsingAbsoluteRotation(true); Stones->SetUsingAbsoluteScale(true);
	if (UStaticMesh* Rk = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TrollKit/SM_TrollRock.SM_TrollRock"))) { Stones->SetStaticMesh(Rk); StoneR = FMath::Max(5.f, Rk->GetBounds().SphereRadius); }
	else UE_LOG(LogJeebBoss, Warning, TEXT("JEEBBOSS /Game/TrollKit/SM_TrollRock is missing: no falling stones"));
	Stones->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stones->SetCastShadow(false);
	Stones->SetLightingChannels(true, true, false);
	Stones->RegisterComponent();
	Stones->SetWorldTransform(FTransform::Identity);
	StoneList.SetNum(NumStones); StonePrev.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), NumStones);
	for (int32 i = 0; i < NumStones; ++i) Stones->AddInstance(StonePrev[i], true);
	Stones->SetHasPerInstancePrevTransforms(true);   // (motion vectors for falling stones: no smears under TSR)
	// the gold that spills out of him when he falls (looks only; each player's share goes straight to the pack, decided by the server)
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	for (int32 i = 0; i < 12 && Cube; ++i)
	{
		UStaticMeshComponent* G = NewObject<UStaticMeshComponent>(this);
		G->SetupAttachment(Root);
		G->SetUsingAbsoluteLocation(true); G->SetUsingAbsoluteRotation(true); G->SetUsingAbsoluteScale(true);
		G->SetStaticMesh(Cube);
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->SetCastShadow(false);
		G->SetLightingChannels(true, true, false);
		G->RegisterComponent();
		if (ColorMat) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorMat, this)) { D->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.95f, 0.66f, 0.16f)); G->SetMaterial(0, D); }
		G->SetVisibility(false);
		Ingots.Add(G);
	}
	UE_LOG(LogJeebBoss, Log, TEXT("JEEBBOSS tells built: shadows, cracks, %d dust, %d stones (rock radius %.0f cm), %d ingots%s"), NumPuffs, NumStones, StoneR, Ingots.Num(), Fx ? TEXT("") : TEXT(" (NO M_BossFx)"));
}

void ATrollBoss::Puff(const FVector& At, const FVector& Vel, float Life, float S0, float S1)
{
	if (PuffList.Num() == 0) return;
	FPuff& P = PuffList[NextPuff]; NextPuff = (NextPuff + 1) % PuffList.Num();
	P.P = At; P.V = Vel; P.Born = FxClock; P.Life = FMath::Max(0.1f, Life); P.S0 = S0; P.S1 = S1;
}

void ATrollBoss::Stone(const FVector& From, const FVector& Vel, float FloorAt, float Size, float Lie)
{
	if (StoneList.Num() == 0) return;
	FStone& S = StoneList[NextStone]; NextStone = (NextStone + 1) % StoneList.Num();
	S.P0 = From; S.V = Vel; S.Born = FxClock; S.Size = Size; S.Lie = Lie; S.FloorAt = FloorAt + 0.35f * Size;
	S.R0 = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f)); S.Spin = FMath::FRandRange(-400.f, 400.f);
	// (when it reaches the floor: Z(t) = Z0 + Vz t - 490 t^2)
	const float A = 490.f, B = -Vel.Z, C = S.FloorAt - From.Z;   // A t^2 + B t + C = 0
	const float Disc = B * B - 4.f * A * C;
	S.Land = Disc > 0.f ? (-B + FMath::Sqrt(Disc)) / (2.f * A) : 0.f;
}

void ATrollBoss::DustBurst(const FVector& At, int32 N, float Spd, float Size)
{
	for (int32 i = 0; i < N; ++i)
	{
		const float Ang = 2.f * PI * (i + FMath::FRand()) / N;
		const FVector Out(FMath::Cos(Ang), FMath::Sin(Ang), 0.f);
		Puff(At + Out * FMath::FRandRange(10.f, 60.f) + FVector(0.f, 0.f, 25.f), Out * Spd * FMath::FRandRange(0.6f, 1.1f) + FVector(0.f, 0.f, FMath::FRandRange(40.f, 140.f)), FMath::FRandRange(1.1f, 1.8f), Size * 0.5f, Size * FMath::FRandRange(1.4f, 2.2f));
	}
}

void ATrollBoss::RoofTrickle(const FVector& Mid, float Spread, int32 N, float Size)
{
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D O = FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * Spread;
		const FVector Top(Mid.X + O.X, Mid.Y + O.Y, FloorZ + RoofUp - FMath::FRandRange(0.f, 120.f));
		Stone(Top, FVector(0.f, 0.f, FMath::FRandRange(-150.f, 0.f)), FloorZ, Size * FMath::FRandRange(0.6f, 1.3f), FMath::FRandRange(2.f, 4.f));
		Puff(Top - FVector(0.f, 0.f, 40.f), FVector(0.f, 0.f, -FMath::FRandRange(120.f, 260.f)), FMath::FRandRange(2.f, 3.f), 25.f, 90.f);
	}
}

// The floor splitting: jagged cracks out from the slam's spot, as far out as Grow (0..1) of the blow's reach; the same shape on every
// machine for one slam (seeded from its spot and time)
void ATrollBoss::BuildCracks(float Grow)
{
	if (!Cracks) return;
	if (FMath::Abs(Grow - CrackBuilt) < 0.02f) return;
	CrackBuilt = Grow;
	const float R = JeebTune::V().BossSlamRadius * 1.15f;
	FRandomStream Rs(int32(CrackSeed & 0x7fffffff));
	TArray<FVector> V, N; TArray<int32> T; TArray<FLinearColor> C;
	const FLinearColor Dk(0.01f, 0.008f, 0.006f, 1.f), Edge(0.01f, 0.008f, 0.006f, 0.f);
	const float Z = FloorZ + 2.5f;
	auto Strip = [&](const TArray<FVector2D>& Pts, float W0)
	{
		if (Pts.Num() < 2) return;
		for (int32 i = 0; i < Pts.Num(); ++i)
		{
			const FVector2D D = (Pts[FMath::Min(i + 1, Pts.Num() - 1)] - Pts[FMath::Max(i - 1, 0)]).GetSafeNormal();
			const FVector2D L(-D.Y, D.X);
			const float W = W0 * FMath::Lerp(1.f, 0.15f, float(i) / (Pts.Num() - 1));
			const int32 B = V.Num();
			V.Add(FVector(Pts[i] - L * W, Z)); V.Add(FVector(Pts[i], Z)); V.Add(FVector(Pts[i] + L * W, Z));
			N.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector }); C.Append({ Edge, Dk, Edge });
			if (i > 0) { const int32 P = B - 3; T.Append({ P, B, P + 1, P + 1, B, B + 1, P + 1, B + 1, P + 2, P + 2, B + 1, B + 2 }); }
		}
	};
	const int32 Nc = 9;
	const FVector2D O(CrackAt);
	for (int32 c = 0; c < Nc; ++c)
	{
		const float Ang = 2.f * PI * (c + Rs.FRandRange(-0.3f, 0.3f)) / Nc;
		const float L = R * Rs.FRandRange(0.65f, 1.25f) * Grow;
		TArray<FVector2D> Pts; Pts.Add(O + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * 25.f);
		float A = Ang;
		for (int32 s = 1; s <= 7; ++s)
		{
			A += Rs.FRandRange(-0.45f, 0.45f);
			Pts.Add(Pts.Last() + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (L / 7.f));
			if (s == 3 && Rs.FRand() < 0.6f)   // (a branch)
			{
				TArray<FVector2D> Br; Br.Add(Pts.Last());
				float Ab = A + (Rs.FRand() < 0.5f ? 0.7f : -0.7f);
				for (int32 b = 1; b <= 3; ++b) { Ab += Rs.FRandRange(-0.3f, 0.3f); Br.Add(Br.Last() + FVector2D(FMath::Cos(Ab), FMath::Sin(Ab)) * (L / 9.f)); }
				Strip(Br, 4.f);
			}
		}
		Strip(Pts, Rs.FRandRange(6.f, 10.f));
	}
	Cracks->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
}

void ATrollBoss::TickFx(float Dt)
{
	if (!Puffs) return;
	const JeebTune::FValues& T = JeebTune::V();
	FxClock += Dt;
	const EBossState S = StateNow();
	const float St = StateTime();
	const float Wind = FMath::Max(RepWind, 0.1f);
	const float ShadeOp = FMath::Clamp(CVarFxShade.GetValueOnGameThread(), 0.f, 1.f);
	const FVector Me = GetActorLocation();
	const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector();
	const float Sc = BossScale();
	// a new state: its one-off looks
	const bool bNew = RepStateAt != FxStateAt || RepState != FxState;
	if (bNew)
	{
		FxStateAt = RepStateAt; FxState = RepState;
		bPushDust = false; bRocksDown = false;
		if (S == EBossState::SlamWind) { CrackAt = RepAim; CrackSeed = GetTypeHash(FVector(RepAim)) ^ uint32(int64(RepStateAt * 100.0)); CrackBuilt = -1.f; CrackFade = 1.f; }
		if (S == EBossState::Stunned) { DustBurst(Me + Fwd * 220.f * Sc * 0.5f, 18, 420.f, 90.f); RoofTrickle(Me + Fwd * 250.f, 380.f, 7, 22.f); }
		if (S == EBossState::Wake || S == EBossState::Enrage) RoofTrickle(FVector(ArenaC, FloorZ), ArenaR * 0.8f, 10, 20.f);
		if (S == EBossState::Sleep || S == EBossState::Return) { bDeathDust = false; bIngotsOut = false; for (UStaticMeshComponent* G : Ingots) if (G) G->SetVisibility(false); }
		if (S == EBossState::SweepHit) for (int32 i = 0; i < 14; ++i)
		{
			const float A = FMath::DegreesToRadians(Yaw - 100.f + 200.f * i / 13.f);
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
			Puff(FVector(Me.X, Me.Y, FloorZ) + Out * T.BossSweepReach * FMath::FRandRange(0.55f, 0.85f) + FVector(0.f, 0.f, 30.f), Out * 380.f + FVector(0.f, 0.f, 60.f), 1.3f, 45.f, 140.f);
		}
	}
	// the slam: the shadow under the raised club grows and darkens; the floor starts to split; dust lifts at the cracks; grit falls from the roof
	{
		const bool bWind = S == EBossState::SlamWind;
		const bool bHit = S == EBossState::SlamHit;
		const float P = bWind ? Ease(St / Wind) : 1.f;
		const float Fade = bHit ? 1.f - Ease((St - SlamHitDelay) / 0.25f) : 1.f;
		if ((bWind || (bHit && Fade > 0.f)) && Shade[0])
		{
			const float R = T.BossSlamRadius * FMath::Lerp(0.5f, 1.08f, P);
			Shade[0]->SetWorldLocation(FVector(RepAim.X, RepAim.Y, FloorZ + 4.f)); Shade[0]->SetWorldScale3D(FVector(R, R, 1.f));
			SetOpacity(Shade[0], ShadeOp * FMath::Lerp(0.2f, 1.f, P) * Fade);
		}
		else SetOpacity(Shade[0], 0.f);
		if (bWind)
		{
			if (FVector::Dist2D(CrackAt, RepAim) > 15.f) { CrackAt = RepAim; CrackBuilt = -1.f; }   // (the spot follows his man early in the wind-up)
			BuildCracks(FMath::Lerp(0.08f, 0.5f, P));
			PuffDebt += Dt * 9.f;
			while (PuffDebt >= 1.f)
			{
				PuffDebt -= 1.f;
				const float A = FMath::FRandRange(0.f, 2.f * PI), Rr = FMath::FRandRange(0.2f, 0.9f) * T.BossSlamRadius * P;
				Puff(FVector(RepAim.X + FMath::Cos(A) * Rr, RepAim.Y + FMath::Sin(A) * Rr, FloorZ + 15.f), FVector(0.f, 0.f, FMath::FRandRange(15.f, 45.f)), 1.4f, 20.f, 75.f);
			}
			TrickleDebt += Dt * 3.f;
			while (TrickleDebt >= 1.f) { TrickleDebt -= 1.f; RoofTrickle(RepAim, T.BossSlamRadius * 0.6f, 1, 12.f); }
		}
		if (bHit && St >= SlamHitDelay && !bPushDust)
		{
			bPushDust = true;
			BuildCracks(1.f); CrackFade = 1.f;
			DustBurst(RepAim, 18, 420.f, 85.f);
			for (int32 i = 0; i < 5; ++i) Stone(RepAim + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 20.f), FVector(FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(250.f, 450.f)), FloorZ, 10.f, 2.5f);
		}
		// the cracks stay a while after the blow, then fade
		const bool bCracks = bWind || CrackFade > 0.f;
		if (!bWind && CrackFade > 0.f && !(bHit && St < SlamHitDelay)) CrackFade = FMath::Max(0.f, CrackFade - Dt / 3.f);
		if (Cracks)
		{
			if (Cracks->IsVisible() != (bCracks && CrackBuilt > 0.f)) Cracks->SetVisibility(bCracks && CrackBuilt > 0.f);
			if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Cracks->GetMaterial(0))) D->SetScalarParameterValue(TEXT("Opacity"), 0.9f * (bWind ? 1.f : Ease(CrackFade * 1.5f)));
		}
	}
	// the shockwave: a low ring of dust rolling out along the floor, kicking up puffs as it goes (same speed and reach as the blow's ring)
	{
		const float Wt = float(ServerNow() - RepWaveAt);
		for (int32 i = 0; i < 2; ++i)
		{
			const float R = (Wt - i * WaveGap) * T.BossWaveSpeed;
			const bool bOn = i < RepWaves && R > 20.f && R < T.BossWaveReach && S != EBossState::Dead;
			if (bOn && Wave[i])
			{
				Wave[i]->SetWorldLocation(FVector(RepWave.X, RepWave.Y, FloorZ + 6.f)); Wave[i]->SetWorldScale3D(FVector(R, R, 1.f));
				SetOpacity(Wave[i], 0.85f * (1.f - Ease((R - 0.6f * T.BossWaveReach) / (0.4f * T.BossWaveReach))));
				WaveDebt += Dt * 30.f * FMath::Clamp(R / 260.f, 1.f, 4.f);
				const int32 Np = FMath::FloorToInt(WaveDebt); WaveDebt -= Np;
				for (int32 k = 0; k < Np; ++k)
				{
					const float A = FMath::FRandRange(0.f, 2.f * PI);
					const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
					Puff(FVector(RepWave.X, RepWave.Y, FloorZ + 20.f) + Out * R, Out * T.BossWaveSpeed * 0.25f + FVector(0.f, 0.f, 70.f), 0.8f, 35.f, 95.f);
				}
			}
			else SetOpacity(Wave[i], 0.f);
		}
	}
	// the sweep: his reach in front darkens as he coils (a scuffed, shadowed arc), dust at his feet
	{
		const bool bOn = S == EBossState::SweepWind || (S == EBossState::SweepHit && St < SweepHitDelay + 0.15f);
		if (bOn && FanShade)
		{
			const float P = S == EBossState::SweepHit ? 1.f : Ease(St / Wind);
			const float R = T.BossSweepReach * FMath::Lerp(0.55f, 1.f, P);
			FanShade->SetWorldLocation(FVector(Me.X, Me.Y, FloorZ + 4.f)); FanShade->SetWorldRotation(FRotator(0.f, Yaw, 0.f)); FanShade->SetWorldScale3D(FVector(R, R, 1.f));
			SetOpacity(FanShade, ShadeOp * 0.8f * FMath::Lerp(0.25f, 1.f, P) * (S == EBossState::SweepHit ? 1.f - Ease((St - SweepHitDelay) / 0.15f) : 1.f));
			if (S == EBossState::SweepWind && FMath::FRand() < Dt * 6.f) Puff(FVector(Me.X, Me.Y, FloorZ + 20.f) + Fwd * FMath::FRandRange(60.f, 160.f) + FVector(FMath::FRandRange(-80.f, 80.f), FMath::FRandRange(-80.f, 80.f), 0.f), FVector(0.f, 0.f, 40.f), 1.1f, 30.f, 90.f);
		}
		else SetOpacity(FanShade, 0.f);
	}
	// the charge: a dark furrow along the lane as he scrapes the floor, dust kicked from his feet; while he runs a trail of dust
	{
		const bool bOn = S == EBossState::ChargeWind;
		if (bOn && LaneShade)
		{
			const FVector2D M2(Me), D = FVector2D(RepAim) - M2;
			const float P = Ease(St / Wind);
			LaneShade->SetWorldLocation(FVector(M2.X, M2.Y, FloorZ + 4.f));
			LaneShade->SetWorldRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f));
			LaneShade->SetWorldScale3D(FVector(FMath::Max(D.Size(), 10.f) * FMath::Lerp(0.35f, 1.f, P), 260.f * Sc, 1.f));
			SetOpacity(LaneShade, ShadeOp * 0.75f * FMath::Lerp(0.2f, 1.f, P));
			if (FMath::FRand() < Dt * 8.f) Puff(FVector(Me.X, Me.Y, FloorZ + 15.f) - Fwd * 80.f + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 0.f), -Fwd * 160.f + FVector(0.f, 0.f, 50.f), 1.0f, 30.f, 100.f);
		}
		else SetOpacity(LaneShade, 0.f);
		if (S == EBossState::Charging && FMath::FRand() < Dt * 22.f)
			Puff(FVector(Me.X, Me.Y, FloorZ + 25.f) + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 0.f), -Fwd * 120.f + FVector(0.f, 0.f, 60.f), 1.2f, 50.f, 150.f);
	}
	// the roars (waking, a new phase): grit and stones shaken loose across the chamber; the phase roar's shove sends a ring of dust out
	if (S == EBossState::Wake || S == EBossState::Enrage)
	{
		TrickleDebt += Dt * 7.f;
		while (TrickleDebt >= 1.f) { TrickleDebt -= 1.f; RoofTrickle(FVector(ArenaC, FloorZ), ArenaR * 0.9f, 1, 16.f); }
		if (S == EBossState::Enrage && St >= EnragePushAt && !bPushDust) { bPushDust = true; DustBurst(FVector(Me.X, Me.Y, FloorZ), 22, 650.f, 100.f); }
	}
	// the rockfall: a shadow grows under each stone that will fall, grit and dust trickle from the roof right over it; at his blow on the
	// floor the stones come down (landing as the server's damage does, RockDrop after)
	for (int32 i = 0; i < 6; ++i)
	{
		UProceduralMeshComponent* Sh = Shade[i + 1];
		const bool bHave = RepRocks.IsValidIndex(i);
		const bool bWind = S == EBossState::RockWind, bHit = S == EBossState::RockHit;
		if (bHave && (bWind || (bHit && St < SlamHitDelay + RockDrop + 0.1f)))
		{
			const FVector At = RepRocks[i];
			const float P = bWind ? Ease(St / Wind) : 1.f;
			const float R = T.BossRockRadius * FMath::Lerp(0.45f, 1.1f, P);
			Sh->SetWorldLocation(FVector(At.X, At.Y, FloorZ + 4.f)); Sh->SetWorldScale3D(FVector(R, R, 1.f));
			SetOpacity(Sh, ShadeOp * FMath::Lerp(0.25f, 1.f, P));
			if (bWind && FMath::FRand() < Dt * 4.f) RoofTrickle(At, 60.f, 1, 9.f);
			if (bWind && FMath::FRand() < Dt * 5.f) Puff(FVector(At.X + FMath::FRandRange(-50.f, 50.f), At.Y + FMath::FRandRange(-50.f, 50.f), FloorZ + RoofUp - 60.f), FVector(0.f, 0.f, -200.f), 2.5f, 30.f, 110.f);
		}
		else SetOpacity(Sh, 0.f);
	}
	if (S == EBossState::RockHit && St >= SlamHitDelay && !bRocksDown)
	{
		bRocksDown = true;
		// (from RoofUp to the floor in RockDrop seconds: they start fast, the roof giving way)
		const float H = RoofUp - 40.f, Vz = -(H - 490.f * RockDrop * RockDrop) / RockDrop;
		for (const FVector_NetQuantize& R : RepRocks)
		{
			Stone(FVector(R.X, R.Y, FloorZ + H), FVector(0.f, 0.f, Vz), FloorZ, T.BossRockRadius * 0.55f, 3.5f);
			for (int32 k = 0; k < 2; ++k) Stone(FVector(R.X + FMath::FRandRange(-80.f, 80.f), R.Y + FMath::FRandRange(-80.f, 80.f), FloorZ + H - FMath::FRandRange(0.f, 80.f)), FVector(0.f, 0.f, Vz), FloorZ, 24.f, 2.5f);
		}
		DustBurst(FVector(Me.X, Me.Y, FloorZ), 10, 300.f, 70.f);   // (his own blow on the floor)
	}
	if (S == EBossState::RockHit && St >= SlamHitDelay + RockDrop && bRocksDown && !bPushDust)
	{
		bPushDust = true;
		for (const FVector_NetQuantize& R : RepRocks) DustBurst(R, 9, 300.f, 80.f);
	}
	// his fall: gold spills out of him, then he hits the floor in a cloud of dust and the roof sheds grit
	if (S == EBossState::Dead)
	{
		if (!bIngotsOut && St >= 0.5f && St < DeadLie)
		{
			bIngotsOut = true;
			for (int32 i = 0; i < Ingots.Num(); ++i) if (UStaticMeshComponent* G = Ingots[i])
			{
				const float A = 2.f * PI * (i + FMath::FRand()) / Ingots.Num();
				const FVector2D Off = FVector2D(FMath::Cos(A), FMath::Sin(A)) * FMath::FRandRange(90.f, 260.f);
				G->SetWorldLocationAndRotation(FVector(Me.X + Off.X, Me.Y + Off.Y, FloorZ + 4.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
				G->SetWorldScale3D(FVector(0.2f, 0.09f, 0.07f));
				G->SetVisibility(true);
				Puff(FVector(Me.X + Off.X, Me.Y + Off.Y, FloorZ + 20.f), FVector(0.f, 0.f, 60.f), 0.8f, 15.f, 50.f);
			}
		}
		if (!bDeathDust && St >= 1.3f) { bDeathDust = true; DustBurst(FVector(Me.X, Me.Y, FloorZ), 26, 480.f, 120.f); RoofTrickle(FVector(Me.X, Me.Y, FloorZ), 500.f, 9, 18.f); }
		if (St > DeadLie) for (UStaticMeshComponent* G : Ingots) if (G && G->IsVisible()) G->SetVisibility(false);
	}

	// the dust and the stones move on
	{
		if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(Puffs->GetMaterial(0)))
		{
			D->SetScalarParameterValue(TEXT("Bright"), CVarFxDust.GetValueOnGameThread());
			D->SetScalarParameterValue(TEXT("Opacity"), CVarFxDustOp.GetValueOnGameThread());
		}
		TArray<FTransform> Now; Now.SetNum(PuffList.Num());
		bool bAny = false;
		for (int32 i = 0; i < PuffList.Num(); ++i)
		{
			const FPuff& P = PuffList[i];
			const float Age = FxClock - P.Born, U = Age / P.Life;
			if (U < 0.f || U >= 1.f) { Now[i] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector); Puffs->SetCustomDataValue(i, 0, 0.f, false); continue; }
			bAny = true;
			const FVector At = P.P + P.V * (Age * (1.f - 0.5f * U));   // (slowing as it spreads)
			const float Size = FMath::Lerp(P.S0, P.S1, 1.f - (1.f - U) * (1.f - U));
			Now[i] = FTransform(FQuat::Identity, At, FVector(Size / 100.f));
			Puffs->SetCustomDataValue(i, 0, Ease(U / 0.12f) * (1.f - Ease((U - 0.3f) / 0.7f)), false);
		}
		Puffs->BatchUpdateInstancesTransforms(0, Now, PuffPrev, true, false, true);
		PuffPrev = Now;
		Puffs->MarkRenderStateDirty();
		(void)bAny;
	}
	if (Stones && Stones->GetStaticMesh())
	{
		TArray<FTransform> Now; Now.SetNum(StoneList.Num());
		for (int32 i = 0; i < StoneList.Num(); ++i)
		{
			const FStone& S2 = StoneList[i];
			const float Age = FxClock - S2.Born;
			if (Age < 0.f || Age > S2.Land + S2.Lie + 0.6f) { Now[i] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector); continue; }
			const float Tf = FMath::Min(Age, S2.Land);
			FVector At = S2.P0 + S2.V * Tf + FVector(0.f, 0.f, -490.f * Tf * Tf);
			At.Z = FMath::Max(At.Z, S2.FloorAt);
			const FRotator Rot = S2.R0 + FRotator(S2.Spin * Tf, 0.6f * S2.Spin * Tf, 0.f);
			const float Sink = Ease((Age - S2.Land - S2.Lie) / 0.6f);   // (then it settles into the grit and is gone)
			Now[i] = FTransform(Rot, At - FVector(0.f, 0.f, Sink * S2.Size), FVector(S2.Size / StoneR * (1.f - 0.6f * Sink)));
		}
		Stones->BatchUpdateInstancesTransforms(0, Now, StonePrev, true, false, true);
		StonePrev = Now;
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
			Check(B->PhaseNow() >= 2, FString::Printf(TEXT("angered (phase 2) under %.0f%% health (%d/%d, state %s)"), 100.f * JeebTune::V().BossPhase2At, B->Hp->Cur, B->Hp->Max, StateName(B->StateNow())));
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
	static TAutoConsoleVariable<int32> CVarDo(TEXT("jeeb.Test.BossDo"), 0, TEXT("Test builds, single player: the cave troll repeats one move whoever is there: 1 slam, 2 sweep, 3 charge, 4 enrage roar, 5 dies, 6 wake roar, 7 walks to and fro, 8 stands still at home, 9 the rockfall; 0 his own mind."));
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
