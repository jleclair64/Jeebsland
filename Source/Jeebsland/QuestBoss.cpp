#include "QuestBoss.h"
#include "DeepCaves.h"
#include "SteeleDeep.h"
#include "Caves.h"
#include "JeebTuning.h"
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "Deeds.h"
#include "QuestData.h"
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
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogJeebQBoss, Log, All);
#if !UE_BUILD_SHIPPING
void JeebQBossTestTick(AQuestBoss* B, float Dt);
#endif

static TAutoConsoleVariable<int32> CVarQBoss(TEXT("jeeb.QBoss"), 1, TEXT("The quest bosses of The Deeps (QuestBoss.h): 1 on, 0 left out. Server, read when the world is built."), ECVF_Default);
static TAutoConsoleVariable<float> CVarQKingGait(TEXT("jeeb.QBoss.KingGait"), 1.f, TEXT("Grubnik's walk: x the walk clip's rate for his speed (feet planted on the floor; measured with -PeopleLog JEEBNPCSLIP GoblinKing)"));
static TAutoConsoleVariable<float> CVarQTell(TEXT("jeeb.QBoss.TellBright"), 1.1f, TEXT("The quest bosses' floor tells: brightness (M_BossFx Bright; unlit)."));

namespace
{
	constexpr float WakeT = 2.5f, PhaseT = 2.2f, DeadLie = 7.f, StunT = 2.5f, FlashT = 0.09f;
	inline float Ease(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }
	const TCHAR* StateName(EQBState S)
	{
		static const TCHAR* N[] = { TEXT("Sleep"), TEXT("Wake"), TEXT("Chase"), TEXT("Wind"), TEXT("Act"), TEXT("Phase"), TEXT("Vent"), TEXT("Stunned"), TEXT("Return"), TEXT("Dead") };
		return N[FMath::Min(int32(S), 9)];
	}
	const TCHAR* MoveName(EQBMove M)
	{
		static const TCHAR* N[] = { TEXT("-"), TEXT("Lances"), TEXT("Wail"), TEXT("Toll"), TEXT("Blink"), TEXT("Beam"), TEXT("Erupt"), TEXT("Pulse"), TEXT("Bombs"), TEXT("Smoke"), TEXT("Spin"), TEXT("Drink") };
		return N[FMath::Min(int32(M), 11)];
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
	JeebDeep::ERoom RoomOfKind(EQBKind K) { return K == EQBKind::Warden ? JeebDeep::ERoom::Shrine : K == EQBKind::Construct ? JeebDeep::ERoom::Crystal : JeebDeep::ERoom::Lair; }
	const TCHAR* FoeOfKind(EQBKind K) { return K == EQBKind::Gnawer ? TEXT("Rockgnawer") : K == EQBKind::Warden ? TEXT("HollowWarden") : K == EQBKind::Construct ? TEXT("ShardheartConstruct") : TEXT("GoblinKing"); }
	const TCHAR* QuestOfKind(EQBKind K) { return K == EQBKind::Gnawer ? TEXT("Rockgnawer") : K == EQBKind::Warden ? TEXT("HollowWarden") : K == EQBKind::Construct ? TEXT("Shardheart") : TEXT("GoblinGrab"); }
	bool Rocky(EQBKind K) { return K == EQBKind::Construct || K == EQBKind::Gnawer; }   // (Grindmaw fights as the Construct does)
	// a boss's room: The Deeps' (Shrine, Crystal, Lair) or, for Grindmaw, the Delve's den under Steele Creek (SteeleDeep.h); and its boss spot
	struct FBossRoom { bool bOk = false, bSpot = false; FVector C = FVector::ZeroVector; float Rx = 0.f, Ry = 0.f, Yaw = 0.f, Ht = 0.f; FString Name; FVector2D Spot = FVector2D::ZeroVector; };
	FBossRoom RoomFor(EQBKind K)
	{
		FBossRoom Out;
		if (K == EQBKind::Gnawer)
		{
			Out.Name = JeebDelve::RoomName(JeebDelve::ERoom::Den);
			if (const JeebDelve::FRoom* R = JeebDelve::FindRoom(JeebDelve::ERoom::Den)) { Out.bOk = true; Out.C = R->C; Out.Rx = R->Rx; Out.Ry = R->Ry; Out.Yaw = R->Yaw; Out.Ht = R->Ht; }
			FVector S; if (JeebDelve::SpotAt(Out.Name, TEXT("boss"), S)) { Out.bSpot = true; Out.Spot = FVector2D(S); }
			return Out;
		}
		Out.Name = JeebDeep::RoomName(RoomOfKind(K));
		const JeebDeep::FRoom* Rm = JeebDeep::Rooms().FindByPredicate([&](const JeebDeep::FRoom& R) { return R.Kind == RoomOfKind(K); });
		if (!Rm) return Out;
		Out.bOk = true; Out.C = Rm->C; Out.Rx = Rm->Rx; Out.Ry = Rm->Ry; Out.Yaw = Rm->Yaw; Out.Ht = Rm->Ht;
		for (const JeebDeep::FSpot& S : JeebDeep::Spots())
			if (S.Room.Equals(Out.Name, ESearchCase::IgnoreCase) && S.Kind.Equals(TEXT("boss"), ESearchCase::IgnoreCase)) { Out.bSpot = true; Out.Spot = FVector2D(S.At); break; }
		return Out;
	}
	const JeebFoes::FFoeDef* DefOf(EQBKind K) { const int32 i = JeebFoes::FindFoe(FName(FoeOfKind(K))); return JeebFoes::Foes().IsValidIndex(i) ? &JeebFoes::Foes()[i] : nullptr; }
	bool GTestSoft = false;   // (-QuestBossTest: his blows land at a fifth, so the test players live through the whole script)
	// the distance from P to the segment A..B (2D)
	float SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D D = B - A;
		const float L2 = D.SizeSquared();
		const float T = L2 > 1.f ? FMath::Clamp(FVector2D::DotProduct(P - A, D) / L2, 0.f, 1.f) : 0.f;
		return FVector2D::Distance(P, A + D * T);
	}
	FVector2D Dir(float YawDeg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(YawDeg)), FMath::Sin(FMath::DegreesToRadians(YawDeg))); }
	float YawOf(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	// the beam's lines: one, or a fan of three in his second phase
	void BeamDirs(float BaseYaw, int32 Phase, TArray<float>& Out) { Out.Reset(); Out.Add(BaseYaw); if (Phase >= 2) { Out.Add(BaseYaw - 22.f); Out.Add(BaseYaw + 22.f); } }
	// the component-space rest transform of a bone (the bind pose)
	FTransform RefPose(const USkeletalMesh* Mesh, int32 Bone)
	{
		FTransform X = FTransform::Identity;
		if (!Mesh) return X;
		const FReferenceSkeleton& RS = Mesh->GetRefSkeleton();
		for (int32 b = Bone; b != INDEX_NONE; b = RS.GetParentIndex(b)) X = X * RS.GetRefBonePose()[b];
		return X;
	}
	FName FindBone(const USkeletalMesh* Mesh, std::initializer_list<const TCHAR*> Names)
	{
		if (!Mesh) return NAME_None;
		for (const TCHAR* N : Names) if (Mesh->GetRefSkeleton().FindBoneIndex(N) != INDEX_NONE) return FName(N);
		return NAME_None;
	}
}

// ------------------------------------------------------------------ set-up

AQuestBoss::AQuestBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;   // (three actors; the HUD's bar and a late joiner need them wherever they stand)
	SetReplicateMovement(false);
	SetNetUpdateFrequency(20.f);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Block = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Block"));   // (the golem's and the king's bodies block players, on the server: as ATrollBoss)
	Block->SetupAttachment(Root);
	Block->InitCapsuleSize(60.f, 120.f);
	Block->SetCollisionObjectType(ECC_WorldDynamic);
	Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Block->SetCollisionResponseToAllChannels(ECR_Ignore);
	Block->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Block->SetGenerateOverlapEvents(false);
	Block->SetCanEverAffectNavigation(false);
	Block->CanCharacterStepUpOn = ECB_No;
	Block->SetHiddenInGame(true);
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = 1000;
	Tags.Add(FName(TEXT("JeebBossBar")));   // (no small bar over his head: the wide one is KnightHUDBoss.cpp)
}

void AQuestBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AQuestBoss, RepKind);
	DOREPLIFETIME(AQuestBoss, RepPlace);
	DOREPLIFETIME(AQuestBoss, RepState);
	DOREPLIFETIME(AQuestBoss, RepMove);
	DOREPLIFETIME(AQuestBoss, RepStateAt);
	DOREPLIFETIME(AQuestBoss, RepWind);
	DOREPLIFETIME(AQuestBoss, RepAim);
	DOREPLIFETIME(AQuestBoss, RepSpots);
	DOREPLIFETIME(AQuestBoss, Phase);
	DOREPLIFETIME(AQuestBoss, RepNum);
}

const TCHAR* AQuestBoss::KindName(EQBKind K) { return K == EQBKind::Gnawer ? TEXT("Gnawer") : K == EQBKind::Warden ? TEXT("Warden") : K == EQBKind::Construct ? TEXT("Construct") : TEXT("Goblin"); }

void AQuestBoss::SpawnAll(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || CVarQBoss.GetValueOnGameThread() == 0) return;
	if (!JeebDeep::Ready() || JeebDeep::Rooms().Num() == 0) { UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS none (no Deeps)")); return; }
	for (int32 k = 0; k < int32(EQBKind::Num); ++k)
	{
		const EQBKind K = EQBKind(k);
		if (Find(World, K)) continue;
		if (!DefOf(K)) { UE_LOG(LogJeebQBoss, Warning, TEXT("JEEBQBOSS no %s row in Foes.csv: no %s"), FoeOfKind(K), KindName(K)); continue; }
		const FBossRoom Rm = RoomFor(K);
		if (!Rm.bOk) { UE_LOG(LogJeebQBoss, Warning, TEXT("JEEBQBOSS no %s room: no %s"), *Rm.Name, KindName(K)); continue; }
		const FTransform Xf(FRotator::ZeroRotator, Rm.C);
		AQuestBoss* B = World->SpawnActorDeferred<AQuestBoss>(AQuestBoss::StaticClass(), Xf);
		if (!B) continue;
		B->RepKind = uint8(k);
		B->FinishSpawning(Xf);
		UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS spawned %s (%s) in the %s at %.0f %.0f %.0f, home %.0f %.0f, floor %.0f, health %d"), *B->BossName(), KindName(K), *Rm.Name,
			Rm.C.X, Rm.C.Y, Rm.C.Z, B->Home.X, B->Home.Y, B->FloorZ, B->Hp->Max);
	}
}

AQuestBoss* AQuestBoss::Find(const UWorld* World, EQBKind Kind)
{
	if (World) for (TActorIterator<AQuestBoss> It(World); It; ++It) if (It->KindNow() == Kind) return *It;
	return nullptr;
}

AQuestBoss* AQuestBoss::RoomOf(const UWorld* World, const FVector& P)
{
	if (World) for (TActorIterator<AQuestBoss> It(World); It; ++It) if (It->bRoom && It->InArena(P)) return *It;
	return nullptr;
}

bool AQuestBoss::SetupArena()
{
	if (bRoom) return true;
	const EQBKind K = KindNow();
	const FBossRoom Rm = RoomFor(K);
	if (!Rm.bOk) return false;
	ArenaC = FVector2D(Rm.C); FloorZ = Rm.C.Z;
	RoomRx = Rm.Rx; RoomRy = Rm.Ry; RoomYaw = Rm.Yaw; RoomHt = Rm.Ht;
	ArenaR = FMath::Max(400.f, FMath::Min(Rm.Rx, Rm.Ry) - 220.f);
	// home: the room's boss spot (CaveSpots.csv, or the Delve's own) if it has one, else its middle; facing the middle (or along the room)
	Home = Rm.bSpot ? Rm.Spot : ArenaC;
	HomeYaw = FVector2D::Distance(Home, ArenaC) > 100.f ? YawOf(ArenaC - Home) : FMath::RadiansToDegrees(RoomYaw) + 180.f;
	bRoom = true;
	BuildFloor();
	return true;
}

// The room's floor on a 1 m grid from the Deeps' own rock field (the same numbers on every machine; players' machines have no collision there):
// down each column, the height where air turns to rock, found by halving
void AQuestBoss::BuildFloor()
{
	const double T0 = FPlatformTime::Seconds();
	const float R = FMath::Max(RoomRx, RoomRy) + 300.f;
	GridN = FMath::CeilToInt(2.f * R / GridStep) + 1;
	GridO = ArenaC - FVector2D(R, R);
	FloorGrid.SetNumUninitialized(GridN * GridN);
	int32 Walls = 0;
	for (int32 j = 0; j < GridN; ++j)
		for (int32 i = 0; i < GridN; ++i)
		{
			const float X = GridO.X + i * GridStep, Y = GridO.Y + j * GridStep;
			float Lo = FloorZ - 300.f, Hi = FloorZ + 350.f, Out = FloorZ;
			if (JeebDeep::Field(FVector(X, Y, Hi)) >= 0.f) { Out = FloorZ; ++Walls; }   // (rock all the way up: a wall or a pillar)
			else if (JeebDeep::Field(FVector(X, Y, Lo)) < 0.f) Out = Lo;
			else
			{
				for (int32 it = 0; it < 9; ++it) { const float M = 0.5f * (Lo + Hi); if (JeebDeep::Field(FVector(X, Y, M)) < 0.f) Hi = M; else Lo = M; }
				Out = 0.5f * (Lo + Hi);
			}
			FloorGrid[j * GridN + i] = Out;
		}
	UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s floor: %d x %d cells in %.0f ms (%d in rock); under him %.0f (room floor %.0f)"), KindName(KindNow()), GridN, GridN, (FPlatformTime::Seconds() - T0) * 1000.0, Walls, FloorAt(Home.X, Home.Y), FloorZ);
}

float AQuestBoss::FloorAt(float X, float Y) const
{
	if (GridN < 2) return FloorZ;
	const float Gx = (X - GridO.X) / GridStep, Gy = (Y - GridO.Y) / GridStep;
	if (Gx < 0.f || Gy < 0.f || Gx > GridN - 1.001f || Gy > GridN - 1.001f) return FloorZ;
	const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
	const float U = Gx - I, V = Gy - J;
	const float A = FloorGrid[J * GridN + I], B = FloorGrid[J * GridN + I + 1], C = FloorGrid[(J + 1) * GridN + I], D = FloorGrid[(J + 1) * GridN + I + 1];
	return FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(C, D, U), V);
}

bool AQuestBoss::InArena(const FVector& P) const
{
	if (!bRoom) return false;
	const FVector2D Q = FVector2D(P) - ArenaC;
	const float Cy = FMath::Cos(RoomYaw), Sy = FMath::Sin(RoomYaw);
	const float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy;
	return FMath::Square(X / (RoomRx + 60.f)) + FMath::Square(Y / (RoomRy + 60.f)) < 1.f && P.Z > FloorZ - 300.f && P.Z < FloorZ + RoomHt + 100.f;
}

FVector2D AQuestBoss::InRoom(const FVector2D& P, float Margin) const
{
	const FVector2D Q = P - ArenaC;
	const float Cy = FMath::Cos(RoomYaw), Sy = FMath::Sin(RoomYaw);
	float X = Q.X * Cy + Q.Y * Sy, Y = -Q.X * Sy + Q.Y * Cy;
	const float Ax = FMath::Max(100.f, RoomRx - Margin), Ay = FMath::Max(100.f, RoomRy - Margin);
	const float N = FMath::Sqrt(FMath::Square(X / Ax) + FMath::Square(Y / Ay));
	if (N > 1.f) { X /= N; Y /= N; }
	return ArenaC + FVector2D(X * Cy - Y * Sy, X * Sy + Y * Cy);
}

FString AQuestBoss::BossName() const { const JeebFoes::FFoeDef* D = DefOf(KindNow()); return D ? D->Name : FString(KindName(KindNow())); }
FName AQuestBoss::FoeKey() const { return FName(FoeOfKind(KindNow())); }
FString AQuestBoss::QuestTitle() const { const JeebQuests::FQuestDef* Q = JeebQuests::FindQuest(FName(QuestOfKind(KindNow()))); return Q ? Q->Title : FString(); }
float AQuestBoss::PhaseShare() const { return FMath::Clamp(JeebTune::V().QBossPhase2At, 0.05f, 0.95f); }
double AQuestBoss::ServerNow() const { const AGameStateBase* GS = GetWorld()->GetGameState(); return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds(); }
float AQuestBoss::StateTime() const { return FMath::Max(0.f, float(ServerNow() - RepStateAt)); }
float AQuestBoss::Scale() const { return KindNow() == EQBKind::Warden ? 1.3f : KindNow() == EQBKind::Goblin ? FMath::Clamp(JeebTune::V().KingScale, 1.f, 3.f) : 1.f; }
float AQuestBoss::Hover() const { return KindNow() == EQBKind::Warden ? 45.f : 0.f; }
float AQuestBoss::BaseHealth() const { const JeebTune::FValues& T = JeebTune::V(); return KindNow() == EQBKind::Warden ? T.WardenHealth : Rocky(KindNow()) ? (KindNow() == EQBKind::Gnawer ? T.ConstructHealth * 0.955f : T.ConstructHealth) : T.KingHealth; }
float AQuestBoss::ExtraHealth() const { const JeebTune::FValues& T = JeebTune::V(); return KindNow() == EQBKind::Warden ? T.WardenHealthPerExtraPlayer : Rocky(KindNow()) ? T.ConstructHealthPerExtraPlayer : T.KingHealthPerExtraPlayer; }

FString AQuestBoss::Callout() const
{
	const EQBState S = StateNow();
	const EQBKind K = KindNow();
	if (S == EQBState::Phase) return K == EQBKind::Warden ? TEXT("The Warden fades... watch your back!") : K == EQBKind::Gnawer ? TEXT("Grindmaw grinds faster: the floor splits!") : K == EQBKind::Construct ? TEXT("The Construct spins faster: three beams now!") : TEXT("Grubnik is furious: more bombs!");
	if (S == EQBState::Vent) return TEXT("His heart glows red: strike now!");
	if (S == EQBState::Stunned) return TEXT("He chokes on his potion: strike now!");
	if (S == EQBState::Wind && MoveNow() == EQBMove::Drink) return TEXT("He's drinking: hit him to make him choke!");
	return FString();
}

float AQuestBoss::WindFor(EQBMove M) const
{
	const JeebTune::FValues& T = JeebTune::V();
	switch (M)
	{
	case EQBMove::Lances: return T.WardenLanceWindup;
	case EQBMove::Wail: return T.WardenWailWindup;
	case EQBMove::Toll: return T.WardenTollWindup;
	case EQBMove::Blink: return T.WardenBlinkWindup;
	case EQBMove::Beam: return T.BeamWindup;
	case EQBMove::Erupt: return T.EruptWindup;
	case EQBMove::Pulse: return T.PulseWindup;
	case EQBMove::Bombs: return T.BombWindup;
	case EQBMove::Smoke: return T.SmokeWindup;
	case EQBMove::Spin: return T.SpinWindup;
	case EQBMove::Drink: return T.GulpSeconds;
	default: return 1.f;
	}
}

float AQuestBoss::ActFor(EQBMove M) const
{
	switch (M)
	{
	case EQBMove::Lances: return 0.8f;
	case EQBMove::Wail: return 0.7f;
	case EQBMove::Toll: return 0.9f;
	case EQBMove::Blink: return 0.05f;
	case EQBMove::Beam: return 0.6f;
	case EQBMove::Erupt: return 0.9f;
	case EQBMove::Pulse: return 0.8f;
	case EQBMove::Bombs: return 0.6f;
	case EQBMove::Smoke: return 0.7f;
	case EQBMove::Spin: return 0.75f;
	default: return 0.1f;
	}
}

FString AQuestBoss::KeyOf(const AKnightCharacter* K)
{
	if (!K) return FString();
	if (const AKnightPlayerController* PC = Cast<AKnightPlayerController>(K->GetController())) if (!PC->AccountKey.IsEmpty()) return PC->AccountKey;
	if (const APlayerState* PS = K->GetPlayerState()) return FString(TEXT("name:")) + PS->GetPlayerName();
	return K->GetName();
}

void AQuestBoss::BeginPlay()
{
	Super::BeginPlay();
	SetupArena();
	const float S = Scale();
	const EQBKind K = KindNow();
	if (K == EQBKind::Warden) { Hp->HitHeight = 110.f * S; Hp->HitRadius = 50.f * S; Hp->BarHeight = 150.f * S; }
	else if (Rocky(K)) { Hp->HitHeight = 220.f; Hp->HitRadius = 100.f; Hp->BarHeight = 260.f; Block->SetCapsuleSize(80.f, 170.f); Block->SetRelativeLocation(FVector(0.f, 0.f, 170.f)); }
	else { Hp->HitHeight = 60.f * S; Hp->HitRadius = 35.f * S; Hp->BarHeight = 80.f * S; Block->SetCapsuleSize(28.f * S, 55.f * S); Block->SetRelativeLocation(FVector(0.f, 0.f, 55.f * S)); }
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	Hp->ZoneTake = [this](uint8) { return StateNow() == EQBState::Vent ? FMath::Max(1.f, JeebTune::V().VentTake) : StateNow() == EQBState::Stunned ? 1.5f : 1.f; };
	if (HasAuthority())
	{
#if !UE_BUILD_SHIPPING
		GTestSoft = FParse::Param(FCommandLine::Get(), TEXT("QuestBossSoft")) || FCString::Strifind(FCommandLine::Get(), TEXT("QuestBossTest=")) != nullptr;
#endif
		Rand.Initialize(int32(FPlatformTime::Cycles64() & 0x7fffffff) ^ (int32(K) * 7919));
		Hp->Max = Hp->Cur = LastHp = FMath::Max(1, FMath::RoundToInt(BaseHealth()));
		// (only someone standing in his room can hurt him, and not while he is gone into mist or smoke)
		Hp->CanBeHurt = [this](AActor* From)
		{
			const EQBState St = StateNow();
			if (St == EQBState::Dead || St == EQBState::Return) return false;
			if (St == EQBState::Wind && (MoveNow() == EQBMove::Blink || MoveNow() == EQBMove::Smoke) && StateTime() > 0.25f) return false;
			AKnightCharacter* Kn = HitterOf(From);
			if (Kn && InArena(Kn->GetActorLocation())) return true;
			if (Kn && Kn->GetSkills())
			{
				const double Now = GetWorld()->GetTimeSeconds();
				double& Last = ToldOut.FindOrAdd(Kn);
				if (Now - Last > 6.0) { Last = Now; Kn->GetSkills()->Say(4.f, FColor::Orange, FString::Printf(TEXT("%s is out of reach: step into his room to hurt him."), *BossName())); }
			}
			return false;
		};
		Hp->OnDamaged = [this](AActor* From)
		{
			const int32 Took = FMath::Max(0, LastHp - Hp->Cur);
			LastHp = Hp->Cur;
			if (Took > 0) HitFlash = FlashT;
			if (AKnightCharacter* Kn = HitterOf(From))
			{
				FCredit& C = Credit.FindOrAdd(KeyOf(Kn));
				C.Damage += Took; C.Last = Kn; C.At = GetWorld()->GetTimeSeconds();
			}
			if (!Hp->IsAlive()) { Beaten(From); return; }
			if (StateNow() == EQBState::Sleep) { TArray<AKnightCharacter*> F; Fighters(F); StartFight(FMath::Max(1, F.Num())); }
		};
		Yaw = HomeYaw;
		PlaceAtXY(Home);
		RepState = uint8(EQBState::Sleep); RepStateAt = ServerNow();
		SendPlace();
	}
	Hp->OnHitSeen = [this]() { HitFlash = FlashT; };
}

void AQuestBoss::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	if (StateNow() == EQBState::Dead) return;
	const FVector L = GetActorLocation();
	const float S = Scale();
	JeebHit::FCapsule T, H, Lg;
	switch (KindNow())
	{
	case EQBKind::Warden:
		T.A = L + FVector(0, 0, 30.f * S); T.B = L + FVector(0, 0, 140.f * S); T.R = 42.f * S; T.Zone = JeebHit::Z_Torso; Out.Add(T);
		H.A = H.B = L + FVector(0, 0, 168.f * S); H.R = 22.f * S; H.Zone = JeebHit::Z_Head; Out.Add(H);
		break;
	case EQBKind::Construct:
	case EQBKind::Gnawer:
	{
		const float Low = StateNow() == EQBState::Vent ? -60.f : 0.f;
		T.A = L + FVector(0, 0, 90.f + Low); T.B = L + FVector(0, 0, 290.f + Low); T.R = 95.f; T.Zone = JeebHit::Z_Torso; Out.Add(T);
		H.A = H.B = L + FVector(0, 0, 345.f + Low); H.R = 45.f; H.Zone = JeebHit::Z_Head; Out.Add(H);
		Lg.A = L + FVector(0, 0, -20.f); Lg.B = L + FVector(0, 0, 90.f); Lg.R = 70.f; Lg.Zone = JeebHit::Z_Leg; Out.Add(Lg);
		break;
	}
	default:
		T.A = L + FVector(0, 0, 32.f * S); T.B = L + FVector(0, 0, 72.f * S); T.R = 30.f * S; T.Zone = JeebHit::Z_Torso; Out.Add(T);
		H.A = H.B = L + FVector(0, 0, 92.f * S); H.R = 19.f * S; H.Zone = JeebHit::Z_Head; Out.Add(H);
		Lg.A = L + FVector(0, 0, -30.f); Lg.B = L + FVector(0, 0, 32.f * S); Lg.R = 26.f * S; Lg.Zone = JeebHit::Z_Leg; Out.Add(Lg);
		break;
	}
}

// ------------------------------------------------------------------ the server's mind

void AQuestBoss::SetState(EQBState S, EQBMove M, const TCHAR* Why)
{
	if (RepState != uint8(S) || RepMove != uint8(M))
		UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s %s/%s -> %s/%s (%s) health %d/%d phase %d"), KindName(KindNow()), StateName(StateNow()), MoveName(MoveNow()), StateName(S), MoveName(M), Why, Hp->Cur, Hp->Max, int32(Phase));
	RepState = uint8(S);
	RepMove = uint8(M);
	RepStateAt = ServerNow();
	bHitDone = false;
}

void AQuestBoss::Wind(EQBMove M, const TCHAR* Why, float Len)
{
	RepWind = Len > 0.f ? Len : FMath::Max(0.2f, WindFor(M));
	Speed = 0.f;
	SetState(EQBState::Wind, M, Why);
}

void AQuestBoss::SendPlace()
{
	RepPlace.Loc = GetActorLocation();
	RepPlace.Yaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 360.f * 65535.f));
	RepPlace.Speed = uint16(FMath::Clamp(Speed, 0.f, 65000.f));
}
void AQuestBoss::OnRep_Place() { PlaceAt = GetWorld()->GetTimeSeconds(); }

void AQuestBoss::PlaceAtXY(const FVector2D& At) { SetActorLocation(FVector(At.X, At.Y, FloorAt(At.X, At.Y) + Hover())); }

void AQuestBoss::Fighters(TArray<AKnightCharacter*>& Out) const
{
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		if (Alive(*It) && InArena(It->GetActorLocation())) Out.Add(*It);
}

AKnightCharacter* AQuestBoss::PickTarget(const TArray<AKnightCharacter*>& In) const
{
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

void AQuestBoss::Face(const FVector2D& To, float Rate, float Dt)
{
	const FVector2D D = To - FVector2D(GetActorLocation());
	if (D.SizeSquared() > 100.f) Yaw = FMath::FixedTurn(Yaw, YawOf(D), Rate * Dt);
}

bool AQuestBoss::Step(const FVector2D& To, float Want, float Stop, float Dt)
{
	const FVector2D At(GetActorLocation());
	const FVector2D Dv = To - At;
	const float Len = Dv.Size();
	if (Len < Stop) { Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 1400.f); if (Speed > 1.f) PlaceAtXY(InRoom(At + Dv / FMath::Max(Len, 1.f) * Speed * Dt * 0.3f, 220.f)); return true; }
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, 900.f);
	PlaceAtXY(InRoom(At + Dv / Len * FMath::Min(Len - Stop * 0.9f, Speed * Dt), 220.f));
	Face(To, 260.f, Dt);
	return false;
}

FVector2D AQuestBoss::Behind(const AKnightCharacter* K, float Back) const
{
	const FVector2D Kp(K->GetActorLocation());
	FVector2D F(K->GetActorForwardVector());
	if (F.IsNearlyZero()) F = (Kp - FVector2D(GetActorLocation())).GetSafeNormal();
	return InRoom(Kp - F.GetSafeNormal() * Back, 200.f);
}

void AQuestBoss::MakeSpots(const TArray<AKnightCharacter*>& F, int32 Extra, float Apart)
{
	RepSpots.Reset();
	for (const AKnightCharacter* K : F) { if (RepSpots.Num() >= 6) break; const FVector2D P = InRoom(FVector2D(K->GetActorLocation()), 120.f); RepSpots.Add(FVector(P, FloorAt(P.X, P.Y))); }
	for (int32 e = 0, Tries = 0; e < Extra && Tries < 60; ++Tries)
	{
		const float A = Rand.FRandRange(0.f, 2.f * PI), R = FMath::Sqrt(Rand.FRand());
		const float Cy = FMath::Cos(RoomYaw), Sy = FMath::Sin(RoomYaw);
		const float X = FMath::Cos(A) * R * (RoomRx - 300.f), Y = FMath::Sin(A) * R * (RoomRy - 300.f);
		const FVector2D P = ArenaC + FVector2D(X * Cy - Y * Sy, X * Sy + Y * Cy);
		bool bOk = true;
		for (const FVector_NetQuantize& S : RepSpots) bOk &= FVector2D::Distance(FVector2D(S), P) > Apart;
		if (!bOk) continue;
		RepSpots.Add(FVector(P, FloorAt(P.X, P.Y))); ++e;
	}
}

void AQuestBoss::Strike(AKnightCharacter* K, float Damage, float Push, const FVector2D& From, float Stun, bool bDown)
{
	if (!Alive(K)) return;
	const int32 Raw = FMath::Max(1, FMath::RoundToInt(Damage * Rand.FRandRange(0.88f, 1.12f) * (GTestSoft ? 0.2f : 1.f)));
	const float Was = K->GetHealth();
	FVector2D Src = From;
	if (FVector2D::Distance(Src, FVector2D(K->GetActorLocation())) < 40.f)
	{
		const FVector2D Away = (FVector2D(K->GetActorLocation()) - FVector2D(GetActorLocation())).GetSafeNormal();
		Src = FVector2D(K->GetActorLocation()) - (Away.IsNearlyZero() ? Fwd2() : Away) * 100.f;
	}
	// (the blow comes from From: he stands there for the moment the push is worked out, as ATrollBoss does)
	const FVector Keep = GetActorLocation();
	SetActorLocation(FVector(Src.X, Src.Y, K->GetActorLocation().Z - 90.f));
	const bool bGuardUp = K->IsBlockingNow() && !K->IsGuardBroken();
	K->Hurt(Raw, this);
	if (bDown)
	{
		const bool bShielded = bGuardUp && K->GetHealth() >= Was && !K->IsGuardBroken();
		const bool bDowned = K->BigKnock(this, K->GetActorLocation() - FVector(Src.X, Src.Y, K->GetActorLocation().Z), bShielded, Stun, Push);
		SetActorLocation(Keep);
		UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s %s strikes %s for %d raw (health %.0f -> %.0f), %s"), KindName(KindNow()), MoveName(MoveNow()), *Who(K), Raw, Was, K->GetHealth(), bDowned ? TEXT("knocked down") : TEXT("staggered"));
		return;
	}
	JeebHit::FReact R; R.Stun = Stun; R.Push = Push;
	K->TakeReact(this, R);
	SetActorLocation(Keep);
	UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s %s strikes %s for %d raw (health %.0f -> %.0f)"), KindName(KindNow()), MoveName(MoveNow()), *Who(K), Raw, Was, K->GetHealth());
}

// A move lands (the first moment of its Act): who is struck, and where he goes (the blink, the smoke)
void AQuestBoss::Land(EQBMove M, const TArray<AKnightCharacter*>& F)
{
	const JeebTune::FValues& T = JeebTune::V();
	const FVector2D Me(GetActorLocation());
	int32 N = 0;
	switch (M)
	{
	case EQBMove::Lances:
		for (AKnightCharacter* K : F) for (const FVector_NetQuantize& S : RepSpots)
			if (FVector::Dist2D(K->GetActorLocation(), S) < T.WardenLanceRadius + 25.f) { Strike(K, T.WardenLanceDamage, 260.f, FVector2D(S), 0.3f, false); ++N; break; }
		break;
	case EQBMove::Wail:
	{
		const FVector2D Fw = Dir(Yaw);
		for (AKnightCharacter* K : F)
		{
			const FVector2D D = FVector2D(K->GetActorLocation()) - Me;
			if (D.Size() > T.WardenWailReach + 30.f) continue;
			if (D.Size() > 80.f && FVector2D::DotProduct(Fw, D.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(T.WardenWailAngle + 6.f))) continue;
			Strike(K, T.WardenWailDamage, 800.f, Me, 0.45f, false); ++N;
		}
		break;
	}
	case EQBMove::Toll:
		for (AKnightCharacter* K : F) if (FVector::Dist2D(K->GetActorLocation(), GetActorLocation()) > T.WardenTollInner) { Strike(K, T.WardenTollDamage, 350.f, Me, 0.35f, false); ++N; }
		break;
	case EQBMove::Blink:
		PlaceAtXY(FVector2D(RepAim));
		if (Target.IsValid()) Yaw = YawOf(FVector2D(Target->GetActorLocation()) - FVector2D(RepAim));
		break;
	case EQBMove::Beam:
	{
		TArray<float> Dirs; BeamDirs(Yaw, Phase, Dirs);
		const float L = ArenaR * 2.4f;
		for (AKnightCharacter* K : F)
			for (const float Y : Dirs)
				if (SegDist(FVector2D(K->GetActorLocation()), Me, Me + Dir(Y) * L) < T.BeamWidth + 35.f) { Strike(K, T.BeamDamage, 450.f, Me, 0.35f, false); ++N; break; }
		break;
	}
	case EQBMove::Erupt:
		for (AKnightCharacter* K : F) for (const FVector_NetQuantize& S : RepSpots)
			if (FVector::Dist2D(K->GetActorLocation(), S) < T.EruptRadius + 25.f) { Strike(K, T.EruptDamage, 420.f, FVector2D(S), 0.6f, true); ++N; break; }
		break;
	case EQBMove::Pulse:
		for (AKnightCharacter* K : F) if (FVector::Dist2D(K->GetActorLocation(), GetActorLocation()) < T.PulseRadius) { Strike(K, T.PulseDamage, 950.f, Me, 0.5f, false); ++N; }
		break;
	case EQBMove::Bombs:
		for (AKnightCharacter* K : F) for (const FVector_NetQuantize& S : RepSpots)
			if (FVector::Dist2D(K->GetActorLocation(), S) < T.BombRadius + 25.f) { Strike(K, T.BombDamage, 520.f, FVector2D(S), 0.4f, false); ++N; break; }
		break;
	case EQBMove::Smoke:
	{
		// he pops out at the mark and stabs the way he faced: toward where his man stood as the smoke went up
		PlaceAtXY(FVector2D(RepAim));
		const FVector2D Was = RepSpots.Num() > 0 ? FVector2D(RepSpots[0]) : Me;
		const FVector2D At(GetActorLocation());
		if (FVector2D::Distance(Was, At) > 10.f) Yaw = YawOf(Was - At);
		const FVector2D Fw = Dir(Yaw);
		for (AKnightCharacter* K : F)
		{
			const FVector2D D = FVector2D(K->GetActorLocation()) - At;
			if (D.Size() > 330.f || (D.Size() > 60.f && FVector2D::DotProduct(Fw, D.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(70.f)))) continue;
			Strike(K, T.StabDamage, 600.f, At, 0.6f, true); ++N;
		}
		break;
	}
	case EQBMove::Spin:
		for (AKnightCharacter* K : F) if (FVector::Dist2D(K->GetActorLocation(), GetActorLocation()) < T.SpinRadius) { Strike(K, T.SpinDamage, 650.f, Me, 0.4f, false); ++N; }
		break;
	default: break;
	}
	UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s %s lands: %d struck (%d fighters, %d spots)"), KindName(KindNow()), MoveName(M), N, F.Num(), RepSpots.Num());
}

bool AQuestBoss::PickMove(const TArray<AKnightCharacter*>& F, AKnightCharacter* K)
{
	const JeebTune::FValues& T = JeebTune::V();
	const float Dist = FVector::Dist2D(K->GetActorLocation(), GetActorLocation());
	const bool b2 = Phase >= 2;
	auto Use = [&](EQBMove M, float Again) { Cd[int32(M)] = Again; };
	switch (KindNow())
	{
	case EQBKind::Warden:
	{
		int32 Far = 0; for (const AKnightCharacter* O : F) Far += FVector::Dist2D(O->GetActorLocation(), GetActorLocation()) > T.WardenTollInner + 100.f ? 1 : 0;
		if (b2 && Cd[int32(EQBMove::Blink)] <= 0.f && Rand.FRand() < 0.55f) { Use(EQBMove::Blink, 9.f); RepAim = FVector(Behind(K, 280.f), 0.f); RepAim.Z = FloorAt(RepAim.X, RepAim.Y); Wind(EQBMove::Blink, TEXT("fades into mist")); return true; }
		if (Cd[int32(EQBMove::Toll)] <= 0.f && Far >= FMath::Max(1, F.Num() / 2) && Rand.FRand() < 0.6f) { Use(EQBMove::Toll, 12.f); Wind(EQBMove::Toll, TEXT("the lantern flares")); return true; }
		if (Cd[int32(EQBMove::Lances)] <= 0.f) { Use(EQBMove::Lances, b2 ? 5.5f : 7.f); MakeSpots(F, b2 ? 5 : 2, 2.2f * T.WardenLanceRadius); Wind(EQBMove::Lances, TEXT("grave lances")); return true; }
		if (Dist < T.WardenWailReach * 0.85f && Cd[int32(EQBMove::Wail)] <= 0.f) { Use(EQBMove::Wail, 3.5f); RepAim = K->GetActorLocation(); Wind(EQBMove::Wail, TEXT("draws breath")); return true; }
		return false;
	}
	case EQBKind::Construct:
	case EQBKind::Gnawer:
	{
		int32 Near = 0; for (const AKnightCharacter* O : F) Near += FVector::Dist2D(O->GetActorLocation(), GetActorLocation()) < T.PulseRadius * 0.9f ? 1 : 0;
		const bool bGn = KindNow() == EQBKind::Gnawer;   // (Grindmaw: a grinding lash round it, the floor splitting under you, gravel spat at you)
		if (Cd[int32(EQBMove::Pulse)] <= 0.f && Near > 0) { Use(EQBMove::Pulse, 13.f); Wind(EQBMove::Pulse, bGn ? TEXT("its slabs grind together") : TEXT("pulls his shards in")); return true; }
		if (Cd[int32(EQBMove::Erupt)] <= 0.f) { Use(EQBMove::Erupt, bGn ? 7.f : 8.f); MakeSpots(F, b2 ? 4 : 2, 2.2f * T.EruptRadius); Wind(EQBMove::Erupt, bGn ? TEXT("cracks run under the floor") : TEXT("the floor glows")); return true; }
		if (Cd[int32(EQBMove::Beam)] <= 0.f) { Use(EQBMove::Beam, b2 ? 6.f : 5.f); RepAim = K->GetActorLocation(); Wind(EQBMove::Beam, bGn ? TEXT("its maw glows") : TEXT("the prism turns")); return true; }
		return false;
	}
	default:
	{
		if (!bDrank && Hp->Cur < Hp->Max * 0.4f) { bDrank = true; RepNum = Hp->Cur; Wind(EQBMove::Drink, TEXT("the greedy gulp")); return true; }
		if (Cd[int32(EQBMove::Spin)] <= 0.f && Dist < T.SpinRadius * 0.85f) { Use(EQBMove::Spin, 6.f); Wind(EQBMove::Spin, TEXT("tantrum")); return true; }
		if (Cd[int32(EQBMove::Smoke)] <= 0.f && Rand.FRand() < 0.6f) { Use(EQBMove::Smoke, 10.f); RepSpots.Reset(); RepSpots.Add(K->GetActorLocation()); RepAim = FVector(Behind(K, 230.f), 0.f); RepAim.Z = FloorAt(RepAim.X, RepAim.Y); Wind(EQBMove::Smoke, TEXT("smoke bomb")); return true; }
		if (Cd[int32(EQBMove::Bombs)] <= 0.f)
		{
			Use(EQBMove::Bombs, 6.f);
			const int32 Want = b2 ? 5 : 3;
			TArray<AKnightCharacter*> Some = F;
			Some.Remove(K); Some.Insert(K, 0);   // (his man first)
			if (Some.Num() > Want) Some.SetNum(Want);
			MakeSpots(Some, Want - Some.Num(), 2.f * T.BombRadius);
			Wind(EQBMove::Bombs, TEXT("lights the fuses"));
			return true;
		}
		return false;
	}
	}
}

void AQuestBoss::StartFight(int32 Players)
{
	const int32 Lost = FMath::Max(0, FMath::RoundToInt(BaseHealth()) - Hp->Cur);
	Hp->Max = FMath::Max(1, FMath::RoundToInt(BaseHealth() + ExtraHealth() * FMath::Max(0, Players - 1)));
	Hp->Cur = FMath::Max(1, Hp->Max - Lost);
	LastHp = Hp->Cur;
	Cool = 1.2f; EmptyT = 0.f; bDrank = false;
	for (float& C : Cd) C = 0.f;
	Cd[int32(EQBMove::Pulse)] = 5.f; Cd[int32(EQBMove::Toll)] = 4.f; Cd[int32(EQBMove::Smoke)] = 4.f;   // (his big move not first)
	SetState(EQBState::Wake, EQBMove::None, *FString::Printf(TEXT("%d in his room"), Players));
}

void AQuestBoss::Calm(const TCHAR* Why)
{
	Target = nullptr; Credit.Reset(); RepSpots.Reset();
	Phase = 1; bDrank = false;
	Hp->Max = FMath::Max(1, FMath::RoundToInt(BaseHealth())); Hp->Reset(); LastHp = Hp->Cur;
	SetState(EQBState::Return, EQBMove::None, Why);
}

void AQuestBoss::Beaten(AActor* From)
{
	const JeebTune::FValues& T = JeebTune::V();
	const JeebFoes::FFoeDef* D = DefOf(KindNow());
	Speed = 0.f; Target = nullptr; RepSpots.Reset();
	SetState(EQBState::Dead, EQBMove::None, TEXT("beaten"));
	SendPlace();
	// credit: as ATrollBoss (every account with a fair share of the damage this fight, in the world now, within BossCreditRange of him)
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
			UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS no credit for %s: damage %d (needs %d), %.0f m away"), *Who(K), C->Damage, Need, Dist / 100.f);
			continue;
		}
		++Paid;
		USkillComponent* Sk = K->GetSkills();
		UQuestComponent::OnFoeBeaten(K, FoeOfKind(KindNow()));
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
		if (Left.Num() > 0)
			if (ALootDrop* Drop = GetWorld()->SpawnActor<ALootDrop>(K->GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator)) { Drop->Setup(ELootLook::Beast, Left, 0); Sk->Say(4.f, FColor::Orange, TEXT("Your pack is full: the rest of your share lies at your feet.")); }
		Sk->Say(7.f, FColor(255, 215, 90), FString::Printf(TEXT("%s is beaten!  Your share: %s."), *BossName(), Got.IsEmpty() ? TEXT("nothing this time") : *Got));
		UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS credit %s (%s): damage %d of %d, %d XP, loot %s"), *Who(K), *KeyOf(K), C->Damage, Hp->Max, D ? D->XP : 0, *Got);
	}
	UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s beaten by %s: %d of %d who hurt him get credit; back in %.0f s"), KindName(KindNow()), *Who(HitterOf(From)), Paid, Credit.Num(), T.QBossRespawnSeconds);
	Credit.Reset();
}

void AQuestBoss::Rise()
{
	Yaw = HomeYaw; Speed = 0.f; Phase = 1; bDrank = false; RepSpots.Reset();
	PlaceAtXY(Home);
	Hp->Max = FMath::Max(1, FMath::RoundToInt(BaseHealth())); Hp->Reset(); LastHp = Hp->Cur;
	Credit.Reset();
	SetState(EQBState::Sleep, EQBMove::None, TEXT("back again"));
}

void AQuestBoss::TickMind(float Dt)
{
	const JeebTune::FValues& T = JeebTune::V();
	const float St = StateTime();
	const EQBState S = StateNow();
	const EQBMove M = MoveNow();
	Cool -= Dt;
	for (float& C : Cd) C -= Dt;
	if (S == EQBState::Dead)
	{
		float Respawn = T.QBossRespawnSeconds;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("QBossRespawn="), Respawn);
#endif
		if (St > FMath::Max(Respawn, DeadLie + 2.f)) Rise();
		return;
	}
	TArray<AKnightCharacter*> F; Fighters(F);
	const float Rest = T.QBossRest * (Phase >= 2 ? 0.75f : 1.f);
	const float Walk = KindNow() == EQBKind::Warden ? T.WardenSpeed : Rocky(KindNow()) ? T.ConstructSpeed : T.KingSpeed;

	if (TestLoop > 0)
	{
		// (pictures: one move over and over aimed at a spot ahead, whoever is or is not in the room; 50 walks to and fro, 51 dies, 52 wakes, 53 the phase)
		if (S == EQBState::Sleep || S == EQBState::Chase || S == EQBState::Return)
		{
			const FVector2D Me(GetActorLocation());
			if (TestLoop == 50) { const FVector2D Side = Dir(HomeYaw + 90.f); Step(ArenaC + (FMath::Fmod(float(ServerNow()), 12.f) < 6.f ? 1.f : -1.f) * Side * (ArenaR * 0.6f), Walk, 30.f, Dt); return; }
			Speed = 0.f;
			if (TestLoop == 99) return;   // (stand still at home)
			if (St < 1.8f) return;
			const FVector2D Ahead = InRoom(Me + Fwd2() * 450.f, 250.f);
			if (TestLoop == 51) { Hp->Cur = 0; Beaten(nullptr); return; }
			if (TestLoop == 52) { SetState(EQBState::Wake, EQBMove::None, TEXT("test")); return; }
			if (TestLoop == 53) { Phase = Phase >= 2 ? 1 : 2; SetState(EQBState::Phase, EQBMove::None, TEXT("test")); return; }
			const EQBMove Tm = EQBMove(FMath::Clamp(TestLoop, 1, int32(EQBMove::Num) - 1));
			RepAim = FVector(Ahead, FloorAt(Ahead.X, Ahead.Y));
			RepSpots.Reset();
			if (Tm == EQBMove::Lances || Tm == EQBMove::Erupt || Tm == EQBMove::Bombs)
				for (int32 k = 0; k < 4; ++k) { const FVector2D P = InRoom(Ahead + Dir(Yaw + 90.f * k + 30.f) * 320.f, 250.f); RepSpots.Add(FVector(P, FloorAt(P.X, P.Y))); }
			if (Tm == EQBMove::Smoke) { RepSpots.Add(FVector(Me, FloorZ)); RepAim = FVector(Ahead, FloorAt(Ahead.X, Ahead.Y)); }
			if (Tm == EQBMove::Drink) RepNum = Hp->Cur;
			Wind(Tm, TEXT("test"));
			return;
		}
	}
	else
	{
		if (S != EQBState::Sleep && S != EQBState::Return)
		{
			EmptyT = F.Num() == 0 ? EmptyT + Dt : 0.f;
			if (EmptyT > T.QBossResetSeconds) { Calm(TEXT("nobody left in his room")); return; }
		}
		if (S == EQBState::Chase && Phase < 2 && Hp->Cur <= Hp->Max * PhaseShare()) { Phase = 2; Speed = 0.f; SetState(EQBState::Phase, EQBMove::None, TEXT("second phase")); return; }
	}

	switch (S)
	{
	case EQBState::Sleep:
		Speed = 0.f; Yaw = FMath::FixedTurn(Yaw, HomeYaw, 90.f * Dt);
		if (F.Num() > 0 && TestLoop == 0) StartFight(F.Num());
		break;
	case EQBState::Wake:
		Speed = 0.f;
		if (F.Num() > 0) Face(FVector2D(F[0]->GetActorLocation()), 120.f, Dt);
		if (St >= WakeT) { Cool = 0.8f; SetState(EQBState::Chase, EQBMove::None, TEXT("awake")); }
		break;
	case EQBState::Phase:
		Speed = 0.f;
		if (St >= PhaseT) { Cool = 0.5f; SetState(EQBState::Chase, EQBMove::None, TEXT("fights on")); }
		break;
	case EQBState::Return:
		if (Step(Home, Walk, 40.f, Dt) && Speed < 5.f) { Yaw = HomeYaw; SetState(EQBState::Sleep, EQBMove::None, TEXT("home")); }
		break;
	case EQBState::Chase:
	{
		AKnightCharacter* K = PickTarget(F);
		Target = K;
		if (!K) { Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 1400.f); break; }
		const float Keep = KindNow() == EQBKind::Warden ? 420.f : Rocky(KindNow()) ? 520.f : 200.f;
		Step(FVector2D(K->GetActorLocation()), Walk, Keep, Dt);
		if (Speed < 30.f) Face(FVector2D(K->GetActorLocation()), 240.f, Dt);
		if (Cool <= 0.f && PickMove(F, K)) Target = K;
		else if (Cool <= 0.f) Cool = 0.3f;
		break;
	}
	case EQBState::Wind:
	{
		Speed = 0.f;
		const float U = St / FMath::Max(RepWind, 0.1f);
		if (M == EQBMove::Beam && U < 0.7f && Target.IsValid() && Alive(Target.Get())) RepAim = Target->GetActorLocation();
		if (M == EQBMove::Beam || M == EQBMove::Wail) Face(FVector2D(RepAim), M == EQBMove::Beam ? 300.f : 420.f, Dt);
		if (M == EQBMove::Bombs && Target.IsValid()) Face(FVector2D(Target->GetActorLocation()), 300.f, Dt);
		if (St < RepWind) break;
		if (M == EQBMove::Drink)
		{
			const int32 Dealt = RepNum - Hp->Cur;
			if (Dealt >= FMath::CeilToInt(Hp->Max * T.GulpChoke)) { RepWind = StunT; SetState(EQBState::Stunned, EQBMove::Drink, *FString::Printf(TEXT("chokes: %d damage while drinking"), Dealt)); }
			else
			{
				Hp->Cur = FMath::Min(Hp->Max, Hp->Cur + FMath::RoundToInt(Hp->Max * T.GulpHeal)); LastHp = Hp->Cur;
				Cool = 0.6f; SetState(EQBState::Chase, EQBMove::None, *FString::Printf(TEXT("drank it down: %d damage only, heals to %d"), Dealt, Hp->Cur));
			}
			break;
		}
		SetState(EQBState::Act, M, TEXT("lands"));
		Land(M, F);
		break;
	}
	case EQBState::Act:
		Speed = 0.f;
		if (St < ActFor(M)) break;
		if (M == EQBMove::Blink) { RepAim = Target.IsValid() ? Target->GetActorLocation() : FVector(InRoom(FVector2D(GetActorLocation()) + Fwd2() * 400.f, 250.f), FloorZ); Wind(EQBMove::Wail, TEXT("out of the mist"), 0.6f); break; }
		if (M == EQBMove::Pulse) { RepWind = FMath::Max(0.5f, T.VentSeconds); SetState(EQBState::Vent, M, TEXT("vents")); break; }
		if (M == EQBMove::Beam && Phase >= 2) { RepWind = FMath::Max(0.5f, T.VentSeconds * 0.55f); SetState(EQBState::Vent, M, TEXT("vents after the beams")); break; }
		Cool = Rest * Rand.FRandRange(0.8f, 1.2f);
		SetState(EQBState::Chase, EQBMove::None, TEXT("recovers"));
		break;
	case EQBState::Vent:
	case EQBState::Stunned:
		Speed = 0.f;
		if (St >= RepWind) { Cool = 0.6f; SetState(EQBState::Chase, EQBMove::None, TEXT("recovers")); }
		break;
	default: break;
	}
}

// ------------------------------------------------------------------ every machine

void AQuestBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (!bRoom && !SetupArena()) return;
#if !UE_BUILD_SHIPPING
	JeebQBossTestTick(this, Dt);
#endif
	if (HasAuthority())
	{
		TickMind(Dt);
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
		SendPlace();
	}
	else
	{
		const float Since = FMath::Min(float(GetWorld()->GetTimeSeconds() - PlaceAt), 0.25f);
		const float RYaw = RepPlace.Yaw / 65535.f * 360.f;
		const FVector2D Want = FVector2D(RepPlace.Loc) + Dir(RYaw) * (RepPlace.Speed * Since);
		FVector2D Cur(GetActorLocation());
		Cur = FVector2D::Distance(Cur, Want) > 600.f ? Want : FMath::Vector2DInterpTo(Cur, Want, Dt, 12.f);
		Speed = RepPlace.Speed;
		Yaw = FMath::FixedTurn(GetActorRotation().Yaw, RYaw, 600.f * Dt);
		SetActorLocationAndRotation(FVector(Cur.X, Cur.Y, FloorAt(Cur.X, Cur.Y) + Hover()), FRotator(0.f, Yaw, 0.f));
	}
	if (Block)
	{
		const bool bSolid = HasAuthority() && KindNow() != EQBKind::Warden && StateNow() != EQBState::Dead && !(StateNow() == EQBState::Wind && MoveNow() == EQBMove::Smoke);
		const ECollisionEnabled::Type Want = bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision;
		if (Block->GetCollisionEnabled() != Want) Block->SetCollisionEnabled(Want);
	}
	TickLooks(Dt);
}

// ------------------------------------------------------------------ looks

namespace
{
	// (a weak cache: a raw static pointer outlived the garbage collector on a client that built one boss long after another, and crashed)
	UMaterialInterface* GhostMat()
	{
		static TWeakObjectPtr<UMaterialInterface> M; static bool bWarned = false;
		if (!M.IsValid()) M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_QuestGhost.M_QuestGhost"));
		if (!M.IsValid() && !bWarned) { bWarned = true; UE_LOG(LogJeebQBoss, Warning, TEXT("JEEBQBOSS /Game/M_QuestGhost is missing (Tools/build_quest_fx.py)")); }
		return M.Get();
	}
	UStaticMesh* Shape(const TCHAR* Name)
	{
		static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
		TWeakObjectPtr<UStaticMesh>& C = Cache.FindOrAdd(Name);
		if (!C.IsValid()) C = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
		return C.Get();
	}
	UStaticMesh* Mesh(const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path); }
	void Ghost(UMaterialInstanceDynamic* D, const FLinearColor& C, float Bright, float Opacity, float Skirt)
	{
		if (!D) return;
		D->SetVectorParameterValue(TEXT("Color"), C);
		D->SetScalarParameterValue(TEXT("Bright"), Bright);
		D->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		D->SetScalarParameterValue(TEXT("Skirt"), Skirt);
	}
	// one crystal: a six-sided prism along +Z from 0 to Len with a pointed tip, flat faces (a cut gem), wound as Caves.cpp's
	void CrystalMesh(UProceduralMeshComponent* PM, float Rad, float Len, uint32 Seed)
	{
		TArray<FVector> V, N; TArray<int32> T; TArray<FLinearColor> Col;
		FRandomStream R(Seed);
		const float Tip = Len * R.FRandRange(0.28f, 0.4f), Tw = R.FRandRange(0.f, PI);
		const FVector Foot(0.f, 0.f, -0.12f * Len), Top(0.f, 0.f, Len), Point(0.f, 0.f, Len + Tip), Mid(0.f, 0.f, 0.5f * Len);
		auto Face = [&](FVector A, FVector B, FVector C, float Bright)
		{
			FVector Nn = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			if (FVector::DotProduct(Nn, (A + B + C) / 3.f - Mid) > 0.f) { Swap(B, C); }   // (the cross product points in: Unreal's front face)
			Nn = -FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			const int32 I = V.Num();
			V.Append({ A, B, C }); N.Append({ Nn, Nn, Nn });
			// (2026-12-09, agent banker: on M_DeepGem, green is the facet's brightness and blue a pale core toward the point)
			for (const FVector* P : { &A, &B, &C }) Col.Add(FLinearColor(Bright, FMath::Lerp(0.7f, 1.f, Bright), 0.8f * FMath::Clamp((P->Z - 0.6f * Len) / (0.5f * Len), 0.f, 1.f), 1.f));
			T.Append({ I, I + 1, I + 2 });
		};
		for (int32 k = 0; k < 6; ++k)
		{
			const float A0 = Tw + 2.f * PI * k / 6.f, A1 = Tw + 2.f * PI * (k + 1) / 6.f;
			const float B = R.FRandRange(0.65f, 1.f);
			const FVector O0(FMath::Cos(A0) * Rad, FMath::Sin(A0) * Rad, 0.f), O1(FMath::Cos(A1) * Rad, FMath::Sin(A1) * Rad, 0.f);
			Face(Foot + O0 * 0.7f, Top + O0, Top + O1, B); Face(Foot + O0 * 0.7f, Top + O1, Foot + O1 * 0.7f, B);
			Face(Top + O0, Point, Top + O1, FMath::Min(1.f, B + 0.15f));
			Face(Foot + O0 * 0.7f, Foot + O1 * 0.7f, Foot - FVector(0.f, 0.f, 0.1f * Len), B * 0.8f);
		}
		PM->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
	}
}

USkeletalMeshComponent* AQuestBoss::MakeBody(const TCHAR* Model, float Sc)
{
	if (!JeebPeople::Enabled()) return nullptr;
	const JeebPeople::FModel* M = JeebPeople::Model(Model);
	if (!M || !M->Mesh) { UE_LOG(LogJeebQBoss, Warning, TEXT("JEEBQBOSS no %s body (People.csv)"), Model); return nullptr; }
	USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetRelativeRotation(FRotator(0.f, M->Yaw, 0.f));
	BodyYaw = M->Yaw;
	S->SetRelativeScale3D(FVector(Sc));
	S->SetSkeletalMesh(M->Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetGenerateOverlapEvents(false);
	S->SetCanEverAffectNavigation(false);
	S->SetLightingChannels(true, true, false);   // (the caves' torches are on channel 1)
	S->BoundsScale = 2.f;
	S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
	S->RegisterComponent();
	Clips = { M->Clips[0], M->Clips[1], M->Clips[2] };
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) A->SetClips(M->Clips[0], M->Clips[1], M->Clips[2], 0.f);
	return S;
}

UStaticMeshComponent* AQuestBoss::AttachTo(UStaticMesh* M, const TCHAR* Bone, const FTransform& Rel)
{
	if (!M || !Body) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(M);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetLightingChannels(true, true, false);
	C->SetupAttachment(Body, Bone ? FName(Bone) : NAME_None);
	C->SetRelativeTransform(Rel);
	C->RegisterComponent();
	return C;
}

void AQuestBoss::BuildLooks()
{
	if (IsRunningDedicatedServer()) return;
	BuildPools();
	switch (KindNow())
	{
	case EQBKind::Warden: BuildWarden(); break;
	case EQBKind::Construct: case EQBKind::Gnawer: BuildConstruct(); break;
	default: BuildGoblin(); break;
	}
	UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS %s looks: body %s, held %s, %d shards, ghost %s, tells %s"), KindName(KindNow()), Body ? TEXT("ok") : TEXT("none"), Held ? TEXT("ok") : TEXT("none"), Shards.Num(), GhostMat() ? TEXT("ok") : TEXT("MISSING"), TellMat ? TEXT("ok") : TEXT("MISSING"));
}

void AQuestBoss::BuildPools()
{
	TellMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_BossFx.M_BossFx"));
	Puffs = NewObject<UInstancedStaticMeshComponent>(this);
	Puffs->SetupAttachment(Root);
	Puffs->SetUsingAbsoluteLocation(true); Puffs->SetUsingAbsoluteRotation(true); Puffs->SetUsingAbsoluteScale(true);
	Puffs->SetStaticMesh(Shape(TEXT("Sphere")));
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetCastShadow(false);
	Puffs->NumCustomDataFloats = 1;
	Puffs->SetHasPerInstancePrevTransforms(true);   // (motion vectors for moving puffs: no smears under TSR)
	Puffs->RegisterComponent();
	Puffs->SetWorldTransform(FTransform::Identity);
	if (TellMat) if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(TellMat, this))
	{
		D->SetScalarParameterValue(TEXT("Soft"), 1.f);
		D->SetScalarParameterValue(TEXT("Bright"), KindNow() == EQBKind::Goblin ? 0.12f : 0.6f);
		D->SetScalarParameterValue(TEXT("Opacity"), KindNow() == EQBKind::Goblin ? 0.8f : 0.45f);
		D->SetVectorParameterValue(TEXT("Color"), KindNow() == EQBKind::Warden ? FLinearColor(0.6f, 0.85f, 1.f) : KindNow() == EQBKind::Gnawer ? FLinearColor(0.75f, 0.6f, 0.45f) : KindNow() == EQBKind::Construct ? FLinearColor(0.85f, 0.6f, 1.f) : FLinearColor(0.42f, 0.4f, 0.44f));
		Puffs->SetMaterial(0, D);
	}
	constexpr int32 NumPuffs = 70;
	PuffList.SetNum(NumPuffs); PuffPrev.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), NumPuffs);
	for (int32 i = 0; i < NumPuffs; ++i) { Puffs->AddInstance(PuffPrev[i], true); Puffs->SetCustomDataValue(i, 0, 0.f, false); }
}

void AQuestBoss::BuildWarden()
{
	Body = MakeBody(TEXT("Wizard"), Scale());
	if (Body)
	{
		if (UMaterialInterface* G = GhostMat())
			for (int32 i = 0; i < Body->GetNumMaterials(); ++i) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(G, this); Ghost(D, FLinearColor(0.5f, 0.82f, 1.f), 1.4f, 0.55f, 85.f); Body->SetMaterial(i, D); BodyMats.Add(D); }
		Body->SetCastShadow(false);   // (a spirit casts none)
		const FName Hand = FindBone(Body->GetSkeletalMeshAsset(), { TEXT("LeftHand"), TEXT("hand_l"), TEXT("mixamorig:LeftHand") });
		Held = AttachTo(Mesh(TEXT("/Game/TownDecor/SM_LanternOil.SM_LanternOil")), Hand.IsNone() ? nullptr : *Hand.ToString(), FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -8.f), FVector(0.8f)));
		if (Held && !Hand.IsNone())
		{
			// (the lantern hangs straight down from the fist in the bind pose: its own up along the component's up)
			const FTransform HandRef = RefPose(Body->GetSkeletalMeshAsset(), Body->GetSkeletalMeshAsset()->GetRefSkeleton().FindBoneIndex(Hand));
			Held->SetRelativeRotation(FQuat::FindBetweenNormals(FVector::UpVector, HandRef.GetRotation().Inverse().RotateVector(FVector::UpVector)));
			Held->SetRelativeLocation(HandRef.GetRotation().Inverse().RotateVector(FVector(0.f, 0.f, -30.f)));
		}
	}
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(60.f, -50.f, 110.f * Scale()));
	Glow->SetIntensityUnits(ELightUnits::Lumens);
	Glow->SetIntensity(240.f);
	Glow->SetAttenuationRadius(1300.f);
	Glow->SetLightColor(FLinearColor(0.6f, 0.85f, 1.f));
	Glow->SetCastShadows(false);
	Glow->SetLightingChannels(false, true, false);
	Glow->RegisterComponent();
}

void AQuestBoss::BuildConstruct()
{
	// (2026-12-09, agent banker: the shards read pale pink and white; now the Deeps' gem material, a deeper tint, glowing edges)
	UMaterialInterface* Crys = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Caves/M_DeepGem.M_DeepGem"));
	if (!Crys) Crys = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_CaveCrystal.M_CaveCrystal"));
	const bool bGn = KindNow() == EQBKind::Gnawer;   // (2026-12-11: Grindmaw the Rockgnawer: the same frame of slabs in dark ironstone and slate round a furnace-red maw)
	if (bGn) Crys = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	auto Gem = [](const FLinearColor& C) { const FLinearColor T = JeebCaves::CrystalTint(C); return FLinearColor(FMath::Pow(T.R, 1.6f), FMath::Pow(T.G, 1.6f), FMath::Pow(T.B, 1.6f), 1.f); };
	const FLinearColor Pink = bGn ? FLinearColor(0.11f, 0.095f, 0.085f) : FLinearColor(0.78f, 0.42f, 1.f), Blue = bGn ? FLinearColor(0.2f, 0.13f, 0.09f) : FLinearColor(0.45f, 0.75f, 1.f);
	FRandomStream R(4242);
	auto Add = [&](int32 Group, const FVector& At, const FVector& Up, float Rad, float Len, const FLinearColor& C)
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(Root);
		PM->RegisterComponent();
		CrystalMesh(PM, bGn ? Rad * 1.45f : Rad, bGn ? Len * 0.85f : Len, R.GetUnsignedInt());
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(true);
		PM->SetLightingChannels(true, true, false);
		if (Crys) { UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Crys, this); D->SetVectorParameterValue(TEXT("Tint"), bGn ? C : Gem(C)); D->SetVectorParameterValue(TEXT("Color"), bGn ? C : Gem(C)); D->SetScalarParameterValue(TEXT("Glow"), 1.f); PM->SetMaterial(0, D); ShardMats.Add(D); }
		FShardRest S; S.Rest = At; S.Rot = FRotationMatrix::MakeFromZ(Up.GetSafeNormal()).Rotator(); S.Phase0 = R.FRandRange(0.f, 2.f * PI); S.Group = Group;
		S.Fall = FVector(R.FRandRange(-160.f, 160.f), R.FRandRange(-160.f, 160.f), 0.f);
		PM->SetRelativeLocationAndRotation(At, S.Rot);
		Shards.Add(PM); ShardRest.Add(S);
	};
	// the body: a ring of shards round the heart (0), the shoulders and arms (1 left, 2 right), a crown (3), two legs (4)
	for (int32 k = 0; k < 8; ++k)
	{
		const float A = 2.f * PI * k / 8.f;
		const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
		Add(0, FVector(0.f, 0.f, 215.f) + Out * 70.f + FVector(0.f, 0.f, R.FRandRange(-25.f, 25.f)), Out + FVector(0.f, 0.f, R.FRandRange(0.3f, 0.9f)), R.FRandRange(18.f, 26.f), R.FRandRange(80.f, 120.f), k % 2 ? Pink : Blue);
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const float Sd = s == 0 ? -1.f : 1.f;
		Add(1 + s, FVector(0.f, Sd * 115.f, 285.f), FVector(0.f, Sd * 0.8f, 1.f), 30.f, 110.f, Pink);                          // shoulder
		Add(1 + s, FVector(10.f, Sd * 150.f, 235.f), FVector(0.25f, Sd * 0.35f, -1.f), 22.f, 90.f, Blue);                     // upper arm
		Add(1 + s, FVector(35.f, Sd * 165.f, 150.f), FVector(0.4f, Sd * 0.15f, -1.f), 20.f, 80.f, Pink);                       // forearm
		Add(1 + s, FVector(55.f, Sd * 170.f, 85.f), FVector(0.3f, Sd * 0.2f, -1.f), 26.f, 55.f, Blue);                         // fist
		Add(4, FVector(0.f, Sd * 55.f, 140.f), FVector(0.f, Sd * 0.12f, -1.f), 34.f, 120.f, Blue);                             // leg
	}
	for (int32 k = 0; k < 4; ++k) { const float A = 2.f * PI * k / 4.f + 0.4f; Add(3, FVector(FMath::Cos(A) * 22.f, FMath::Sin(A) * 22.f, 320.f), FVector(FMath::Cos(A) * 0.4f, FMath::Sin(A) * 0.4f, 1.f), 14.f, 60.f + 15.f * (k % 2), k % 2 ? Pink : Blue); }
	Heart = NewObject<UStaticMeshComponent>(this);
	Heart->SetupAttachment(Root);
	Heart->SetStaticMesh(Shape(TEXT("Sphere")));
	Heart->SetRelativeLocation(FVector(0.f, 0.f, 230.f));
	Heart->SetRelativeScale3D(FVector(0.55f));
	Heart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Heart->SetCastShadow(false);
	Heart->RegisterComponent();
	if (UMaterialInterface* G = GhostMat()) { HeartMat = UMaterialInstanceDynamic::Create(G, this); Ghost(HeartMat, bGn ? FLinearColor(1.f, 0.32f, 0.06f) : FLinearColor(1.f, 0.5f, 0.95f), 4.f, 0.95f, 0.f); Heart->SetMaterial(0, HeartMat); }
	Glow = NewObject<UPointLightComponent>(this);
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 240.f));
	Glow->SetIntensityUnits(ELightUnits::Lumens);
	Glow->SetIntensity(320.f);
	Glow->SetAttenuationRadius(1600.f);
	Glow->SetLightColor(bGn ? FLinearColor(1.f, 0.45f, 0.15f) : FLinearColor(0.85f, 0.6f, 1.f));
	Glow->SetCastShadows(false);
	Glow->SetLightingChannels(false, true, false);
	Glow->RegisterComponent();
}

void AQuestBoss::BuildGoblin()
{
	const float Sc = Scale();
	Body = MakeBody(TEXT("Goblin"), Sc);
	if (!Body) return;
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance()))
		A->SetGaits(LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Goblin/A_Goblin_Crouch.A_Goblin_Crouch")), LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Goblin/A_Goblin_Sprint.A_Goblin_Sprint")));
	if (UMaterialInstanceDynamic* D = Body->CreateDynamicMaterialInstance(0))
	{
		const JeebPeople::FModel* M = JeebPeople::Model(TEXT("Goblin"));
		D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.42f, 0.28f, 0.05f));   // (a gilded rag: the king)
		D->SetScalarParameterValue(TEXT("GarmentLum"), M ? M->GarmentLum : 0.05f);
		BodyMats.Add(D);
	}
	USkeletalMesh* SM = Body->GetSkeletalMeshAsset();
	const FName HandR = FindBone(SM, { TEXT("RightHand"), TEXT("hand_r"), TEXT("mixamorig:RightHand") });
	const FName HandL = FindBone(SM, { TEXT("LeftHand"), TEXT("hand_l"), TEXT("mixamorig:LeftHand") });
	const FName Head = FindBone(SM, { TEXT("Head"), TEXT("head"), TEXT("mixamorig:Head") });
	auto Up = [&](FName Bone) { const FTransform X = RefPose(SM, SM->GetRefSkeleton().FindBoneIndex(Bone)); return X.GetRotation().Inverse(); };
	// the club: its head along -Z about its grip (prop_clean.py), up and a little ahead from his fist (as TrollGuards.cpp)
	if (!HandR.IsNone())
	{
		const FQuat Inv = Up(HandR);
		Held = AttachTo(JeebProps::MeshFor(JeebItems::K_GoblinClub), *HandR.ToString(), FTransform(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), Inv.RotateVector(FVector(0.f, 0.3f, 1.f).GetSafeNormal())), FVector::ZeroVector, FVector(0.6f)));
		if (Held) Held->SetCastShadow(true);
	}
	// the crown: Oak Hill's small pot, upside down on his head
	if (!Head.IsNone())
		if (UStaticMesh* Pot = Mesh(TEXT("/Game/TownDecor/SM_PotSmall.SM_PotSmall")))
		{
			const FQuat Inv = Up(Head);
			const FBox B = Pot->GetBoundingBox();
			const float W = FMath::Max(1.f, FMath::Max(B.GetSize().X, B.GetSize().Y));
			const float PS = 15.f / W;   // (about 15 cm across at the goblin's own size: a little pot helmet on top, his face clear)
			Held2 = AttachTo(Pot, *Head.ToString(), FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Inv.RotateVector(-FVector::UpVector)), Inv.RotateVector(FVector(0.f, 0.f, 19.f + B.Max.Z * PS)), FVector(PS)));
		}
	if (!HandL.IsNone())
	{
		Potion = AttachTo(Mesh(TEXT("/Game/Props/SM_PotionRed.SM_PotionRed")), *HandL.ToString(), FTransform(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), Up(HandL).RotateVector(FVector::UpVector)), FVector::ZeroVector, FVector(1.4f)));
		if (Potion) Potion->SetVisibility(false);
	}
	// his throne room's torches: the Lair is dark, so he lit it (three standing torches round his spot)
	UStaticMesh* TorchM = Mesh(TEXT("/Game/TownDecor/SM_TorchBlazing.SM_TorchBlazing"));
	UStaticMesh* FlameM = Mesh(TEXT("/Game/TownDecor/SM_TorchBlazingFlame.SM_TorchBlazingFlame"));
	for (int32 k = 0; k < 3; ++k)
	{
		const FVector2D P = InRoom(Home + Dir(HomeYaw + 180.f + (k - 1) * 70.f) * 520.f, 200.f);
		const FVector At(P, FloorAt(P.X, P.Y) - 4.f);
		for (UStaticMesh* M : { TorchM, FlameM })
		{
			if (!M) continue;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(M);
			C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
			C->SetupAttachment(Root);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetLightingChannels(true, true, false);
			C->RegisterComponent();
			C->SetWorldTransform(FTransform(FRotator(0.f, 40.f * k, 0.f), At, FVector(2.3f)));
			RoomBits.Add(C);
		}
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(Root);
		L->SetUsingAbsoluteLocation(true);
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetIntensity(230.f);
		L->SetAttenuationRadius(1500.f);
		L->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
		L->SetCastShadows(false);
		L->SetLightingChannels(false, true, false);
		L->RegisterComponent();
		L->SetWorldLocation(At + FVector(0.f, 0.f, 175.f));
		RoomLights.Add(L);
	}
}

FLinearColor AQuestBoss::Tint(int32 Which) const
{
	switch (KindNow())
	{
	case EQBKind::Warden: return Which == 0 ? FLinearColor(0.42f, 0.82f, 1.f) : FLinearColor(0.75f, 0.92f, 1.f);
	case EQBKind::Gnawer: return Which == 0 ? FLinearColor(1.f, 0.42f, 0.12f) : FLinearColor(0.85f, 0.7f, 0.5f);
	case EQBKind::Construct: return Which == 0 ? FLinearColor(1.f, 0.38f, 0.92f) : FLinearColor(0.45f, 0.78f, 1.f);
	default: return Which == 0 ? FLinearColor(1.f, 0.58f, 0.12f) : FLinearColor(0.95f, 0.16f, 0.1f);
	}
}

void AQuestBoss::Puff(const FVector& At, const FVector& Vel, float Life, float S0, float S1)
{
	if (PuffList.Num() == 0) return;
	FPuff& P = PuffList[NextPuff]; NextPuff = (NextPuff + 1) % PuffList.Num();
	P.P = At; P.V = Vel; P.Born = FxClock; P.Life = FMath::Max(0.1f, Life); P.S0 = S0; P.S1 = S1;
}

void AQuestBoss::Burst(const FVector& At, int32 N, float Spd, float Size)
{
	for (int32 i = 0; i < N; ++i)
	{
		const float A = 2.f * PI * (i + FMath::FRand()) / N;
		const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
		Puff(At + Out * FMath::FRandRange(10.f, 50.f) + FVector(0.f, 0.f, 25.f), Out * Spd * FMath::FRandRange(0.6f, 1.1f) + FVector(0.f, 0.f, FMath::FRandRange(30.f, 120.f)), FMath::FRandRange(0.9f, 1.6f), Size * 0.5f, Size * FMath::FRandRange(1.3f, 2.f));
	}
}

// A soft mark on the floor, drawn this frame (immediate: every frame's marks fill the pool from the start, the rest hide). Its points are
// set on the room's floor from the rock field. Rings of samples: the fill's edge gets two of its own, so it moves smoothly.
void AQuestBoss::Tell(int32 Shape, const FVector2D& At, float YawDeg, float R0, float R1, float Ang, float Fill, float Alpha, const FLinearColor& Col)
{
	if (!TellMat || Alpha <= 0.005f) return;
	if (!Tells.IsValidIndex(NumTells))
	{
		UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this);
		PM->SetupAttachment(Root);
		PM->SetUsingAbsoluteLocation(true); PM->SetUsingAbsoluteRotation(true); PM->SetUsingAbsoluteScale(true);
		PM->RegisterComponent();
		PM->SetWorldTransform(FTransform::Identity);
		PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PM->SetCastShadow(false);
		if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(TellMat, this)) { D->SetScalarParameterValue(TEXT("Opacity"), 1.f); D->SetVectorParameterValue(TEXT("Color"), FLinearColor::White); PM->SetMaterial(0, D); }
		Tells.Add(PM); TellShapes.AddDefaulted();
	}
	UProceduralMeshComponent* PM = Tells[NumTells];
	FTellShape& TS = TellShapes[NumTells];
	++NumTells;
	if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(PM->GetMaterial(0))) D->SetScalarParameterValue(TEXT("Bright"), CVarQTell.GetValueOnGameThread());
	Fill = FMath::Clamp(Fill, 0.f, 1.f);
	// the fill axis (U: 0 the middle, 1 the edge) and the other one (V: round, across the fan, or along the lane)
	TArray<float> Us = { 0.f, 0.12f, 0.25f, 0.38f, 0.5f, 0.62f, 0.72f, 0.8f, 0.87f, 0.93f, 0.97f, 1.f, 1.06f };
	Us.Add(FMath::Min(Fill, 0.995f)); Us.Add(FMath::Min(Fill + 0.025f, 0.998f));
	Us.Sort();
	TArray<float> Vs;
	const bool bRound = Shape == 0 || Shape == 1;
	if (bRound) { const int32 N = FMath::Clamp(FMath::RoundToInt(R1 / 25.f), 24, 64); for (int32 j = 0; j <= N; ++j) Vs.Add(-PI + 2.f * PI * j / N); }
	else if (Shape == 2) { const int32 N = FMath::Clamp(FMath::RoundToInt(Ang / 4.f), 8, 24); for (int32 j = 0; j <= N; ++j) Vs.Add(FMath::DegreesToRadians(-Ang * 1.05f + 2.1f * Ang * j / N)); }
	else { const int32 N = FMath::Clamp(FMath::RoundToInt(R1 / 80.f), 6, 40); for (int32 j = 0; j <= N; ++j) Vs.Add(R1 * j / N); }
	// the lane is two halves mirrored across its line: U runs out to each side
	TArray<float> Uall;
	if (Shape == 3) { for (int32 i = Us.Num() - 1; i >= 0; --i) Uall.Add(-Us[i]); for (int32 i = 1; i < Us.Num(); ++i) Uall.Add(Us[i]); }
	else Uall = Us;
	const int32 NU = Uall.Num(), NV = Vs.Num();
	TArray<FVector> V; TArray<FVector> N; TArray<FLinearColor> C;
	V.Reserve(NU * NV); N.Init(FVector::UpVector, NU * NV); C.Reserve(NU * NV);
	const FVector2D F = Dir(YawDeg), S(-F.Y, F.X);
	for (int32 i = 0; i < NU; ++i)
	{
		const float Uu = Uall[i], U = FMath::Abs(Uu);
		// the rim (the edge, bright) and the fill (growing), each soft
		float Rim = U <= 1.f ? Ease((U - 0.84f) / 0.16f) : 1.f - Ease((U - 1.f) / 0.06f);
		if (Shape == 1) Rim = FMath::Max(Rim, U <= 0.1f ? 1.f - Ease(U / 0.1f) : 0.f);   // (the ring's inner edge too)
		const float Fl = U <= Fill ? 0.38f + 0.3f * (Fill > 0.01f ? U / Fill : 0.f) : (U < Fill + 0.025f ? 0.f : 0.f);
		for (int32 j = 0; j < NV; ++j)
		{
			FVector2D P;
			float Side = 1.f;
			if (Shape == 0) P = At + FVector2D(FMath::Cos(Vs[j]), FMath::Sin(Vs[j])) * (U * R1);
			else if (Shape == 1) P = At + FVector2D(FMath::Cos(Vs[j]), FMath::Sin(Vs[j])) * FMath::Lerp(R0, R1, FMath::Min(U, 1.06f));
			else if (Shape == 2)
			{
				P = At + Dir(YawDeg + FMath::RadiansToDegrees(Vs[j])) * (U * R1);
				const float A = FMath::Abs(FMath::RadiansToDegrees(Vs[j])) / FMath::Max(Ang, 1.f);
				Side = A <= 1.f ? 1.f : 0.f;
				Rim = FMath::Max(Rim * Side, A <= 1.f ? Ease((A - 0.86f) / 0.14f) * (U <= 1.f ? 1.f : 0.f) : 0.f);
			}
			else
			{
				P = At + F * Vs[j] + S * (Uu * R0);
				const float L = Vs[j] / FMath::Max(R1, 1.f);
				Side = L < 0.03f ? 0.3f : (L > 0.97f ? 0.f : 1.f);
			}
			const float A = Alpha * FMath::Max(0.9f * Rim, Fl * Side) * Side;
			V.Add(FVector(P, FloorAt(P.X, P.Y) + 6.f));
			FLinearColor Cl = Col; Cl.A = FMath::Clamp(A, 0.f, 1.f); C.Add(Cl);
		}
	}
	if (TS.Shape != Shape || TS.NU != NU || TS.NV != NV)
	{
		TArray<int32> T;
		for (int32 i = 0; i + 1 < NU; ++i)
			for (int32 j = 0; j + 1 < NV; ++j)
			{
				const int32 A = i * NV + j, B = A + 1, Cc = A + NV, D = Cc + 1;
				T.Append({ A, B, Cc, B, D, Cc });
			}
		PM->CreateMeshSection_LinearColor(0, V, T, N, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
		TS.Shape = Shape; TS.NU = NU; TS.NV = NV;
	}
	else PM->UpdateMeshSection_LinearColor(0, V, N, TArray<FVector2D>(), C, TArray<FProcMeshTangent>());
	if (!PM->IsVisible()) PM->SetVisibility(true);
}

void AQuestBoss::ShowFx(UStaticMesh* M, const FTransform& Xf, const FLinearColor& Col, float Bright, float Opacity)
{
	if (!M || Opacity <= 0.005f) return;
	if (!Fx.IsValidIndex(NumFx))
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
		UMaterialInstanceDynamic* D = GhostMat() ? UMaterialInstanceDynamic::Create(GhostMat(), this) : nullptr;
		if (D) C->SetMaterial(0, D);
		Fx.Add(C); FxMats.Add(D);
	}
	UStaticMeshComponent* C = Fx[NumFx];
	UMaterialInstanceDynamic* D = FxMats[NumFx];
	++NumFx;
	if (C->GetStaticMesh() != M) { C->SetStaticMesh(M); if (D) C->SetMaterial(0, D); }
	C->SetWorldTransform(Xf);
	Ghost(D, Col, Bright, Opacity, 0.f);
	if (!C->IsVisible()) C->SetVisibility(true);
}

void AQuestBoss::OnStateSeen(EQBState S, EQBMove M)
{
	const FVector Me = GetActorLocation();
	const FVector Feet(Me.X, Me.Y, FloorAt(Me.X, Me.Y));
	const JeebTune::FValues& T = JeebTune::V();
	if (S == EQBState::Act)
	{
		switch (M)
		{
		case EQBMove::Lances: case EQBMove::Erupt: for (const FVector_NetQuantize& P : RepSpots) Burst(P, 6, 240.f, 55.f); break;
		case EQBMove::Bombs: for (const FVector_NetQuantize& P : RepSpots) Burst(P, 9, 420.f, 80.f); break;
		case EQBMove::Wail: for (int32 i = 0; i < 12; ++i) { const FVector2D D = Dir(Yaw + FMath::FRandRange(-T.WardenWailAngle, T.WardenWailAngle)); Puff(Me + FVector(D * 80.f, 120.f), FVector(D * FMath::FRandRange(700.f, 1100.f), 0.f), 1.0f, 40.f, 140.f); } break;
		case EQBMove::Toll: for (int32 i = 0; i < 20; ++i) { const FVector2D D = Dir(FMath::FRandRange(0.f, 360.f)); const FVector2D P = FVector2D(Feet) + D * FMath::FRandRange(T.WardenTollInner + 100.f, ArenaR); Puff(FVector(P, FloorAt(P.X, P.Y) + 20.f), FVector(D * 120.f, 160.f), 1.3f, 40.f, 120.f); } break;
		case EQBMove::Pulse: case EQBMove::Spin: Burst(Feet, 16, M == EQBMove::Pulse ? 900.f : 520.f, 70.f); break;
		case EQBMove::Smoke: Burst(FVector(RepAim), 12, 300.f, 90.f); break;
		default: break;
		}
	}
	if (S == EQBState::Wind && (M == EQBMove::Smoke || M == EQBMove::Blink)) Burst(Feet, 14, 260.f, 95.f);
	if (S == EQBState::Dead) Burst(Feet, 18, 300.f, 90.f);
	if (S == EQBState::Wake || S == EQBState::Phase) Burst(Feet, 10, 200.f, 80.f);
}

void AQuestBoss::TickLooks(float Dt)
{
	if (IsRunningDedicatedServer()) return;
	if (!Puffs) BuildLooks();
	if (!Puffs) return;
	FxClock += Dt;
	const EQBState S = StateNow();
	const EQBMove M = MoveNow();
	const float St = StateTime();
	if (RepStateAt != FxAt || RepState != FxState || RepMove != FxMove) { FxAt = RepStateAt; FxState = RepState; FxMove = RepMove; OnStateSeen(S, M); }
	TickBody(Dt, S, M, St);
	NumTells = 0; NumFx = 0;
	TickTells(S, M, St);
	TickEffects(Dt, S, M, St);
	for (int32 i = NumTells; i < Tells.Num(); ++i) if (Tells[i]->IsVisible()) Tells[i]->SetVisibility(false);
	for (int32 i = NumFx; i < Fx.Num(); ++i) if (Fx[i]->IsVisible()) Fx[i]->SetVisibility(false);
	HitFlash = FMath::Max(0.f, HitFlash - Dt);
}

void AQuestBoss::TickBody(float Dt, EQBState S, EQBMove M, float St)
{
	const float U = FMath::Clamp(St / FMath::Max(RepWind, 0.1f), 0.f, 1.f);
	const float Sc = Scale();
	const float Fl = FMath::Clamp(HitFlash / FlashT, 0.f, 1.f);
	const float Now = GetWorld()->GetTimeSeconds();
	switch (KindNow())
	{
	case EQBKind::Warden:
	{
		// how much of him shows: dim asleep, gone in the blink and as he is laid to rest, a flicker as the phase turns
		float Want = S == EQBState::Sleep ? 0.3f : 1.f;
		if (S == EQBState::Wind && M == EQBMove::Blink) Want = St < 0.25f ? 1.f - St / 0.25f : 0.f;
		if (S == EQBState::Dead) Want = 1.f - FMath::Clamp(St / 3.5f, 0.f, 1.f);
		if (S == EQBState::Phase) Want = 0.55f + 0.45f * FMath::Abs(FMath::Sin(St * 9.f));
		if (S == EQBState::Wake) Want = 0.3f + 0.7f * FMath::Clamp(St / 1.5f, 0.f, 1.f);
		FadeShown = (S == EQBState::Wind && M == EQBMove::Blink) || S == EQBState::Dead ? Want : FMath::FInterpTo(FadeShown, Want, Dt, 8.f);
		for (UMaterialInstanceDynamic* D : BodyMats) if (D) { D->SetScalarParameterValue(TEXT("SkirtZ"), Body->GetComponentLocation().Z - Hover()); D->SetScalarParameterValue(TEXT("Opacity"), 0.55f * FadeShown); D->SetScalarParameterValue(TEXT("Bright"), 1.4f + 2.5f * Fl + (S == EQBState::Wind && M == EQBMove::Toll ? 1.2f * U : 0.f)); }
		if (Body) Body->SetVisibility(FadeShown > 0.02f, true);
		if (Glow) { Glow->SetIntensity(240.f * FadeShown * (S == EQBState::Wind && M == EQBMove::Toll ? 1.f + 2.f * U : 1.f) * (S == EQBState::Act && M == EQBMove::Toll ? FMath::Max(1.f, 3.f - St * 3.f) : 1.f)); }
		// he bobs; leans back and rises as he draws breath for the wail, then lunges
		Bob = 10.f * FMath::Sin(Now * 1.4f);
		float Pitch = FMath::Clamp(Speed / 300.f, 0.f, 1.f) * 8.f, Lift = Bob;
		if (S == EQBState::Wind && M == EQBMove::Wail) { Pitch = -12.f * Ease(U); Lift += 40.f * Ease(U); }
		if (S == EQBState::Act && M == EQBMove::Wail) { const float A = FMath::Clamp(1.f - St / 0.6f, 0.f, 1.f); Pitch = 14.f * A; Lift += 20.f * A; }
		if (S == EQBState::Wind && M == EQBMove::Lances) Lift += 30.f * Ease(U);
		if (Body)
		{
			Body->SetRelativeLocation(FVector(0.f, 0.f, Lift));
			Body->SetRelativeRotation(FRotator(-Pitch, BodyYaw, 0.f));
			if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance()))
			{
				A->Drive(0, 1.f, 0.f);
				const bool bTalk = (S == EQBState::Wind && (M == EQBMove::Wail || M == EQBMove::Lances || M == EQBMove::Toll)) || S == EQBState::Wake || S == EQBState::Phase;
				A->DriveAct(bTalk && Clips.IsValidIndex(2) ? Clips[2] : nullptr, Clips.IsValidIndex(2) && Clips[2] ? FMath::Fmod(St, Clips[2]->GetPlayLength()) : 0.f, bTalk ? 1.f : 0.f);
			}
		}
		break;
	}
	case EQBKind::Construct:
	case EQBKind::Gnawer:
	{
		// the shards: a slow orbit and breath round the heart; pulled in for the pulse and flung out; arms forward for the beam and up then
		// down for the eruption; sunk while he vents; scattered on the floor when he is shattered, gathering as he wakes
		const float Spin = Now * (Phase >= 2 ? 70.f : 35.f);
		const bool bDead = S == EQBState::Dead;
		const float Sink = S == EQBState::Vent ? -70.f * Ease(St / 0.4f) * (1.f - Ease((St - RepWind + 0.5f) / 0.5f)) : 0.f;
		float In = 1.f;
		if (S == EQBState::Wind && M == EQBMove::Pulse) In = 1.f - 0.45f * Ease(U);
		if (S == EQBState::Act && M == EQBMove::Pulse) In = 0.55f + 1.1f * FMath::Sin(PI * FMath::Clamp(St / 0.6f, 0.f, 1.f)) + 0.45f * Ease(St / 0.6f);
		const float Gather = S == EQBState::Sleep ? 0.f : S == EQBState::Wake ? Ease(St / 1.6f) : 1.f;
		for (int32 i = 0; i < Shards.Num(); ++i)
		{
			const FShardRest& R = ShardRest[i];
			FVector P = R.Rest; FRotator Ro = R.Rot;
			if (R.Group == 0) { const FVector Off = P - FVector(0.f, 0.f, 215.f); P = FVector(0.f, 0.f, 215.f) + FRotator(0.f, Spin, 0.f).RotateVector(Off) * In + FVector(0.f, 0.f, 8.f * FMath::Sin(Now * 2.f + R.Phase0)); Ro.Yaw += Spin; }
			else if (R.Group == 3) P += FVector(0.f, 0.f, 6.f * FMath::Sin(Now * 2.4f + R.Phase0));
			else if (R.Group == 1 || R.Group == 2)
			{
				const float Sd = R.Group == 1 ? -1.f : 1.f;
				FVector Arm = FVector::ZeroVector;
				if (S == EQBState::Wind && M == EQBMove::Beam) Arm = FVector(90.f * Ease(U), -Sd * 60.f * Ease(U), 60.f * Ease(U));
				if (S == EQBState::Wind && M == EQBMove::Erupt) Arm = FVector(0.f, 0.f, 150.f * Ease(U));
				if (S == EQBState::Act && M == EQBMove::Erupt) Arm = FVector(30.f, 0.f, 150.f - 260.f * Ease(St / 0.2f));
				P += Arm * (P.Z / 285.f);
				if (S != EQBState::Wind && S != EQBState::Act) P += FVector(0.f, 0.f, 5.f * FMath::Sin(Now * 1.7f + R.Phase0));
				P = FVector(P.X, P.Y * FMath::Lerp(1.f, In, 0.6f), P.Z);
			}
			if (R.Group != 4) P.Z += Sink;
			if (bDead || Gather < 1.f)
			{
				// (on the floor: scattered round where he stood, lying over)
				const float D = bDead ? Ease(St / 0.6f) : 1.f - Gather;
				const FVector Down(R.Fall.X, R.Fall.Y, 15.f);
				P = FMath::Lerp(P, Down, D);
				Ro = FMath::Lerp(Ro, FRotator(R.Rot.Pitch + 80.f, R.Rot.Yaw, R.Rot.Roll), D);
			}
			Shards[i]->SetRelativeLocationAndRotation(P, Ro);
		}
		for (UMaterialInstanceDynamic* D : ShardMats) if (D) D->SetScalarParameterValue(TEXT("Glow"), (bDead ? FMath::Max(0.1f, 0.8f - 0.3f * St) : 0.8f) * (1.f + 1.5f * Fl) * (S == EQBState::Sleep ? 0.4f : 1.f));
		if (Heart)
		{
			const bool bRed = S == EQBState::Vent;
			Heart->SetRelativeLocation(FVector(0.f, 0.f, 230.f + Sink));
			Heart->SetRelativeScale3D(FVector(0.55f * (1.f + 0.06f * FMath::Sin(Now * 4.f)) * (bDead ? FMath::Max(0.f, 1.f - St / 2.f) : 1.f)));
			Ghost(HeartMat, bRed ? FLinearColor(1.f, 0.12f, 0.06f) : (KindNow() == EQBKind::Gnawer ? FLinearColor(1.f, 0.32f, 0.06f) : FLinearColor(1.f, 0.5f, 0.95f)), (bRed ? 7.f + 3.f * FMath::Sin(Now * 10.f) : 4.f) * (S == EQBState::Sleep ? 0.3f : 1.f), 0.95f, 0.f);
		}
		if (Glow) { Glow->SetLightColor(S == EQBState::Vent ? FLinearColor(1.f, 0.3f, 0.2f) : (KindNow() == EQBKind::Gnawer ? FLinearColor(1.f, 0.45f, 0.15f) : FLinearColor(0.85f, 0.6f, 1.f))); Glow->SetIntensity(S == EQBState::Dead ? 320.f * FMath::Max(0.1f, 1.f - St / 3.f) : S == EQBState::Sleep ? 120.f : 320.f); }
		break;
	}
	default:
	{
		if (!Body) break;
		const bool bGone = (S == EQBState::Wind && M == EQBMove::Smoke && St > 0.2f);
		Body->SetVisibility(!bGone && !(S == EQBState::Dead && St > DeadLie), true);
		if (Potion) Potion->SetVisibility((S == EQBState::Wind && M == EQBMove::Drink) || (S == EQBState::Stunned && M == EQBMove::Drink && St < 0.6f));
		// the spin; a fall when beaten; leaning back to drink; a flinch at a hit
		if (S == EQBState::Act && M == EQBMove::Spin) SpinYaw += 1300.f * Dt; else SpinYaw = FMath::FInterpTo(FMath::Fmod(SpinYaw, 360.f), 0.f, Dt, 8.f);
		float Pitch = 0.f, Roll = 0.f;
		if (S == EQBState::Dead) Roll = 85.f * Ease(St / 0.7f);
		if (S == EQBState::Wind && M == EQBMove::Drink) Pitch = -22.f * Ease(St / 0.4f);
		if (S == EQBState::Stunned) Roll = 8.f * FMath::Sin(St * 7.f);
		if (Fl > 0.f) Pitch -= 6.f * Fl;
		Body->SetRelativeRotation(FRotator(Pitch, BodyYaw + SpinYaw, Roll));
		if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance()))
		{
			const JeebPeople::FModel* Md = JeebPeople::Model(TEXT("Goblin"));
			const float WalkClip = (Md ? Md->WalkSpeed : 225.f) * Sc;
			const bool bMove = Speed > 20.f;
			const bool bCrouch = S == EQBState::Wind && (M == EQBMove::Spin || M == EQBMove::Smoke);
			float Rate = 1.f;
			if (bCrouch) A->Drive(3, 0.f, 0.f);
			// (2026-12-08, JeebFeet) his walk and sprint timed by each clip's own measured planted-foot speed at his size; the stride warp and
			// the planted-foot lock (NpcBody.cpp) keep his feet still on the floor (was 49% slide at the hand-set rate)
			else if (JeebFeet::On(8)) Rate = A->Move(Speed, false, 4.5f, 0.f, 650.f);
			else if (!bMove) A->Drive(0, 1.f, 0.f);
			else if (Speed > 650.f) A->Drive(4, Rate = FMath::Clamp(Speed / (195.8f * Sc), 0.8f, 4.5f), 0.f);
			else A->Drive(1, Rate = FMath::Clamp(Speed / WalkClip * CVarQKingGait.GetValueOnGameThread(), 0.4f, 3.f), 0.f);
			const bool bTalk = (S == EQBState::Wind && M == EQBMove::Bombs) || S == EQBState::Wake || S == EQBState::Phase || S == EQBState::Stunned;
			A->DriveAct(bTalk && Clips.IsValidIndex(2) ? Clips[2] : nullptr, Clips.IsValidIndex(2) && Clips[2] ? FMath::Fmod(St * 1.3f, Clips[2]->GetPlayLength()) : 0.f, bTalk ? 1.f : 0.f);
#if !UE_BUILD_SHIPPING
			static const bool bSlip = FParse::Param(FCommandLine::Get(), TEXT("PeopleLog"));   // (foot slide, measured: JEEBNPCSLIP)
			if (bSlip && bMove && !bCrouch) JeebSlip::Sample(this, Body, Speed > 650.f ? TEXT("GoblinKing_sprint") : TEXT("GoblinKing_run"), Speed, Rate, Dt);
#endif
		}
		break;
	}
	}
}

void AQuestBoss::TickTells(EQBState S, EQBMove M, float St)
{
	const JeebTune::FValues& T = JeebTune::V();
	const bool bWind = S == EQBState::Wind, bAct = S == EQBState::Act;
	if (!bWind && !(bAct && St < 0.35f) && S != EQBState::Vent && S != EQBState::Stunned) return;
	const float Fill = bWind ? Ease(St / FMath::Max(RepWind, 0.1f)) : 1.f;
	const float Al = bWind ? FMath::Clamp(St / 0.15f, 0.f, 1.f) : FMath::Clamp(1.f - St / 0.35f, 0.f, 1.f);
	const FVector2D Me(GetActorLocation());
	const FLinearColor A = Tint(0), B = Tint(1);
	switch (M)
	{
	case EQBMove::Lances: for (const FVector_NetQuantize& P : RepSpots) Tell(0, FVector2D(P), 0.f, 0.f, T.WardenLanceRadius, 0.f, Fill, 0.95f * Al, A); break;
	case EQBMove::Wail: if (bWind || bAct) Tell(2, Me, Yaw, 0.f, T.WardenWailReach, T.WardenWailAngle, Fill, 0.85f * Al, B); break;
	case EQBMove::Toll: Tell(1, Me, 0.f, T.WardenTollInner, FMath::Max(RoomRx, RoomRy) + 250.f, 0.f, Fill, 0.8f * Al, A); break;
	case EQBMove::Blink: if (bWind) Tell(0, FVector2D(RepAim), 0.f, 0.f, 160.f, 0.f, Fill, 0.9f * Al, B); break;
	case EQBMove::Beam:
	{
		if (!bWind && !bAct) break;
		TArray<float> Dirs; BeamDirs(Yaw, Phase, Dirs);
		for (const float Y : Dirs) Tell(3, Me, Y, T.BeamWidth, ArenaR * 2.4f, 0.f, Fill, 0.95f * Al, A);
		break;
	}
	case EQBMove::Erupt: for (const FVector_NetQuantize& P : RepSpots) Tell(0, FVector2D(P), 0.f, 0.f, T.EruptRadius, 0.f, Fill, 0.95f * Al, B); break;
	case EQBMove::Pulse: if (bWind || bAct) Tell(0, Me, 0.f, 0.f, T.PulseRadius, 0.f, Fill, 0.75f * Al, A); break;
	case EQBMove::Bombs: for (const FVector_NetQuantize& P : RepSpots) Tell(0, FVector2D(P), 0.f, 0.f, T.BombRadius, 0.f, Fill, 0.95f * Al, A); break;
	case EQBMove::Smoke:
		if (bWind || bAct)
		{
			const FVector2D Was = RepSpots.Num() > 0 ? FVector2D(RepSpots[0]) : Me;
			Tell(2, FVector2D(RepAim), YawOf(Was - FVector2D(RepAim)), 0.f, 330.f, 70.f, Fill, 0.95f * Al, B);
		}
		break;
	case EQBMove::Spin: if (bWind || bAct) Tell(0, Me, 0.f, 0.f, T.SpinRadius, 0.f, Fill, 0.85f * Al, A); break;
	case EQBMove::Drink:
		if (bWind) { const float Need = FMath::Max(1.f, Hp->Max * T.GulpChoke); Tell(1, Me, 0.f, 120.f, 175.f, 0.f, FMath::Clamp((RepNum - Hp->Cur) / Need, 0.f, 1.f), 0.95f, FLinearColor(0.35f, 1.f, 0.4f)); }
		break;
	default: break;
	}
	// weak: a red ring at his feet (strike now)
	if (S == EQBState::Vent || S == EQBState::Stunned) Tell(1, Me, 0.f, 150.f, 200.f, 0.f, 1.f, 0.55f + 0.3f * FMath::Sin(St * 8.f), FLinearColor(1.f, 0.15f, 0.08f));
}

void AQuestBoss::TickEffects(float Dt, EQBState S, EQBMove M, float St)
{
	const JeebTune::FValues& T = JeebTune::V();
	const FVector Me = GetActorLocation();
	const float Wind = FMath::Max(RepWind, 0.1f);
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	UStaticMesh* Ball = Shape(TEXT("Sphere"));
	const FLinearColor A = Tint(0), B = Tint(1);
	// Grave Lances: spears of light hang high as the rings fill, then drop and stand in the floor, fading
	if (M == EQBMove::Lances && (S == EQBState::Wind || S == EQBState::Act))
		for (const FVector_NetQuantize& P : RepSpots)
		{
			const float Fz = FloorAt(P.X, P.Y);
			float Z, Op;
			if (S == EQBState::Wind) { const float U = FMath::Clamp((St - (Wind - 0.45f)) / 0.45f, 0.f, 1.f); if (U <= 0.f) continue; Z = Fz + 650.f; Op = U * 0.7f; }
			else { const float U = FMath::Clamp(St / 0.1f, 0.f, 1.f); Z = FMath::Lerp(Fz + 650.f, Fz + 60.f, U); Op = 1.f - Ease((St - 0.35f) / 0.4f); }
			ShowFx(Cyl, FTransform(FRotator::ZeroRotator, FVector(P.X, P.Y, Z + 110.f), FVector(0.14f, 0.14f, 2.4f)), A, 4.f, Op);
		}
	// the Prism Beam: the beams for their moment
	if (M == EQBMove::Beam && S == EQBState::Act)
	{
		TArray<float> Dirs; BeamDirs(Yaw, Phase, Dirs);
		const float L = ArenaR * 2.4f, Op = 1.f - Ease((St - 0.2f) / 0.4f);
		const float W = (T.BeamWidth / 50.f) * (0.6f + 0.4f * FMath::Sin(FMath::Min(St * 12.f, PI * 0.5f)));
		for (const float Y : Dirs)
		{
			const FVector D(Dir(Y), 0.f);
			const FVector Mid = FVector(Me.X, Me.Y, FloorAt(Me.X, Me.Y) + 110.f) + D * (L * 0.5f);
			ShowFx(Cyl, FTransform(FRotationMatrix::MakeFromZ(D).Rotator(), Mid, FVector(W * 0.5f, W * 0.5f, L / 100.f)), A, 6.f, 0.85f * Op);
		}
	}
	// Shard Eruption: crystal spikes burst up out of the patches and sink again
	if (M == EQBMove::Erupt && S == EQBState::Act)
	{
		const float Up = Ease(St / 0.12f) * (1.f - Ease((St - 0.55f) / 0.35f));
		for (int32 s = 0; s < RepSpots.Num(); ++s)
			for (int32 k = 0; k < 4; ++k)
			{
				const FVector2D O = Dir(90.f * k + 25.f * s) * (k == 0 ? 0.f : T.EruptRadius * 0.45f);
				const FVector2D P = FVector2D(RepSpots[s]) + O;
				const float H = (k == 0 ? 2.4f : 1.5f) * Up;
				if (H < 0.02f) continue;
				ShowFx(Cone, FTransform(FRotator(k == 0 ? 0.f : 12.f, 90.f * k, 0.f), FVector(P, FloorAt(P.X, P.Y) + 50.f * H), FVector(0.55f, 0.55f, H)), B, 2.5f, 0.92f);
			}
	}
	// Bomb Toss: the bombs arc from his hand over the last 0.8 s of the tell; a flash where each bursts
	if (M == EQBMove::Bombs && (S == EQBState::Wind || S == EQBState::Act))
	{
		const FVector Hand = Me + FVector(Fwd2() * 40.f, 120.f * Scale() * 0.6f);
		for (int32 i = 0; i < RepSpots.Num(); ++i)
		{
			const FVector To(RepSpots[i].X, RepSpots[i].Y, FloorAt(RepSpots[i].X, RepSpots[i].Y) + 20.f);
			if (S == EQBState::Wind)
			{
				const float Fly = 0.8f, Start = Wind - Fly + 0.06f * i;
				const float U = (St - Start) / (Wind - Start);
				if (U <= 0.f) continue;
				const FVector P = FMath::Lerp(Hand, To, U) + FVector(0.f, 0.f, 4.f * 360.f * U * (1.f - U));
				ShowFx(Ball, FTransform(FRotator(St * 400.f, 0.f, 0.f), P, FVector(0.3f)), FLinearColor(0.05f, 0.045f, 0.04f), 0.6f, 1.f);
				ShowFx(Ball, FTransform(FRotator::ZeroRotator, P + FVector(0.f, 0.f, 18.f), FVector(0.07f + 0.03f * FMath::Sin(St * 40.f))), FLinearColor(1.f, 0.7f, 0.2f), 9.f, 1.f);
			}
			else
			{
				const float U = FMath::Clamp(St / 0.35f, 0.f, 1.f);
				// (a quick low burst, warm and see-through: the first pictures showed solid yellow domes)
				const float Rr = FMath::Lerp(0.6f, T.BombRadius / 50.f, Ease(U));
				ShowFx(Ball, FTransform(FRotator::ZeroRotator, To, FVector(Rr, Rr, Rr * 0.45f)), FLinearColor(1.f, 0.42f, 0.1f), 2.6f, 0.45f * FMath::Square(1.f - U));
			}
		}
	}
	// the Shatter Pulse and the Toll: a ring of light rushing out
	if ((M == EQBMove::Pulse || M == EQBMove::Toll || M == EQBMove::Spin) && S == EQBState::Act)
	{
		const float R = M == EQBMove::Pulse ? T.PulseRadius : M == EQBMove::Spin ? T.SpinRadius : FMath::Max(RoomRx, RoomRy);
		const float U = FMath::Clamp(St / 0.35f, 0.f, 1.f);
		ShowFx(Ball, FTransform(FRotator::ZeroRotator, FVector(Me.X, Me.Y, FloorAt(Me.X, Me.Y) + 30.f), FVector(R / 50.f * Ease(U), R / 50.f * Ease(U), 0.6f)), M == EQBMove::Spin ? A : M == EQBMove::Toll ? B : A, 2.f, 0.35f * (1.f - U));
	}
	// the Warden's blink and the goblin's smoke: mist and smoke gather at the mark
	if (S == EQBState::Wind && (M == EQBMove::Blink || M == EQBMove::Smoke) && FMath::Fmod(FxClock, 0.08f) < Dt)
	{
		const FVector2D O = Dir(FMath::FRandRange(0.f, 360.f)) * FMath::FRandRange(40.f, 150.f);
		const FVector P(RepAim.X + O.X, RepAim.Y + O.Y, FloorAt(RepAim.X + O.X, RepAim.Y + O.Y) + 30.f);
		Puff(P, FVector(-O * 0.8f, 90.f), 0.9f, 40.f, 110.f);
	}
	// the Warden trails cold mist as he drifts
	if (KindNow() == EQBKind::Warden && Speed > 40.f && FadeShown > 0.3f && FMath::Fmod(FxClock, 0.12f) < Dt)
		Puff(Me + FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), -20.f), FVector(0.f, 0.f, 30.f), 1.2f, 30.f, 80.f);
	// the puffs
	if (Puffs)
	{
		TArray<FTransform> Now; Now.SetNum(PuffList.Num());
		for (int32 i = 0; i < PuffList.Num(); ++i)
		{
			const FPuff& P = PuffList[i];
			const float Age = FxClock - P.Born, U = Age / P.Life;
			if (U < 0.f || U >= 1.f) { Now[i] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector); Puffs->SetCustomDataValue(i, 0, 0.f, false); continue; }
			const FVector At = P.P + P.V * (Age * (1.f - 0.5f * U));
			const float Size = FMath::Lerp(P.S0, P.S1, 1.f - (1.f - U) * (1.f - U));
			Now[i] = FTransform(FQuat::Identity, At, FVector(Size / 100.f));
			Puffs->SetCustomDataValue(i, 0, Ease(U / 0.12f) * (1.f - Ease((U - 0.3f) / 0.7f)), false);
		}
		Puffs->BatchUpdateInstancesTransforms(0, Now, PuffPrev, true, false, true);
		PuffPrev = Now;
		Puffs->MarkRenderStateDirty();
	}
}

// ------------------------------------------------------------------ tests (never in Shipping)
#if !UE_BUILD_SHIPPING
struct FQBossTest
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
	static int32 QuestStep(const AKnightCharacter* K, FName Q) { const UQuestComponent* C = K->GetQuests(); const FQuestProgress* Pr = C ? C->Find(Q) : nullptr; return Pr ? (Pr->bDone ? 99 : int32(Pr->Step)) : -1; }
	// a spot inside his room, Share of the way from the middle toward the room's far side from his home, Side cm to the side
	static FVector Spot(const AQuestBoss* B, float Share, float Side)
	{
		const FVector2D Away = (B->ArenaC - B->Home).GetSafeNormal().IsNearlyZero() ? Dir(B->HomeYaw) : (B->ArenaC - B->Home).GetSafeNormal();
		const FVector2D P = B->InRoom(B->ArenaC + Away * (B->ArenaR * Share) + FVector2D(-Away.Y, Away.X) * Side, 200.f);
		return FVector(P, B->FloorAt(P.X, P.Y));
	}
	void Server(AQuestBoss* B, float Dt)
	{
		UWorld* W = B->GetWorld();
		Clock += Dt;
		P.RemoveAll([](const TWeakObjectPtr<AKnightCharacter>& K) { return !K.IsValid(); });
		for (TActorIterator<AKnightCharacter> It(W); It; ++It) if (It->GetController() && It->GetSkills() && Cast<APlayerController>(It->GetController()) && !P.Contains(*It) && P.Num() < 2) { P.Add(*It); UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSSTEST player %d is %s (%s)"), P.Num(), *Who(*It), *AQuestBoss::KeyOf(*It)); }
		if (P.Num() < 2) return;
		if (BothAt < 0.f) BothAt = Clock;
		AKnightCharacter* A = P[0].Get(); AKnightCharacter* Bk = P[1].Get();
		const float Since = Clock - StageAt;
		const FName QKey(QuestOfKind(B->KindNow()));
		const int32 KillStep = [&]() { const JeebQuests::FQuestDef* Q = JeebQuests::FindQuest(QKey); if (Q) for (int32 i = 0; i < Q->Steps.Num(); ++i) if (Q->Steps[i].Type == JeebQuests::EStep::Kill && Q->Steps[i].Target.Equals(FoeOfKind(B->KindNow()), ESearchCase::IgnoreCase)) return i; return 0; }();
		auto Next = [&](const TCHAR* What) { ++Stage; StageAt = Clock; UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSSTEST stage %d: %s"), Stage, What); };
		auto Check = [&](bool bOk, const FString& What) { UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSSTEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); };
		auto Hit = [&](AKnightCharacter* K, float Share) { B->Hp->ApplyDamage(FMath::Max(1, FMath::RoundToInt(B->Hp->Max * Share)), K, false); };
		auto InBoth = [&]() { const FVector In = Spot(B, 0.45f, 0.f); const float Y = YawOf(FVector2D(B->GetActorLocation()) - FVector2D(In)); Put(A, Spot(B, 0.45f, 220.f), Y); Put(Bk, Spot(B, 0.45f, -220.f), Y); };
		const FVector Out = FVector(B->ArenaC, B->FloorZ) + FVector(0.f, 0.f, 6000.f);   // (far above, on the mountain: out of his room)
		switch (Stage)
		{
		case 0:
			if (Clock < BothAt + 10.f) return;
			for (AKnightCharacter* K : { A, Bk }) if (UQuestComponent* Q = K->GetQuests()) { FQuestProgress Pr; Pr.Key = QKey; Pr.Step = uint8(KillStep); Q->Quests.Add(Pr); }
			Check(QuestStep(A, QKey) == KillStep && QuestStep(Bk, QKey) == KillStep, FString::Printf(TEXT("both hold %s at its kill step %d"), *QKey.ToString(), KillStep));
			Check(B->StateNow() == EQBState::Sleep && B->Hp->Cur == B->Hp->Max, FString::Printf(TEXT("%s sleeps at full health (%d/%d)"), *B->BossName(), B->Hp->Cur, B->Hp->Max));
			{ const int32 Was = B->Hp->Cur; B->Hp->ApplyDamage(50, A, false); Check(B->Hp->Cur == Was && B->StateNow() == EQBState::Sleep, TEXT("a blow from outside his room does nothing")); }
			InBoth();
			Hp0[0] = A->GetHealth(); Hp0[1] = Bk->GetHealth();
			Next(TEXT("both set inside his room"));
			return;
		case 1:
			if (Since < 4.f) return;
			Check(B->IsAwake(), FString::Printf(TEXT("he woke when they came in (state %s)"), StateName(B->StateNow())));
			Check(B->Hp->Max == FMath::RoundToInt(B->BaseHealth() + B->ExtraHealth()), FString::Printf(TEXT("health scaled for two players (%d)"), B->Hp->Max));
			Next(TEXT("the fight runs up to 45 s: his moves must land"));
			return;
		case 2:
			if (Since < 15.f) return;
			if (Since < 45.f && A->GetHealth() >= Hp0[0] && Bk->GetHealth() >= Hp0[1]) { if (FMath::Fmod(Since, 8.f) < Dt) InBoth(); return; }
			Check(A->GetHealth() < Hp0[0] || Bk->GetHealth() < Hp0[1], FString::Printf(TEXT("his moves hurt someone (%.0f -> %.0f, %.0f -> %.0f)"), Hp0[0], A->GetHealth(), Hp0[1], Bk->GetHealth()));
			Check(A->GetHealth() > 0.f && Bk->GetHealth() > 0.f, TEXT("both still stand (test blows are soft)"));
			InBoth();
			Hit(A, 0.3f); Hit(Bk, 0.25f);
			Next(TEXT("both strike him to 45%"));
			return;
		case 3:
			if (Since < 6.f) return;
			Check(B->PhaseNow() >= 2, FString::Printf(TEXT("second phase under %.0f%% (%d/%d, state %s)"), 100.f * B->PhaseShare(), B->Hp->Cur, B->Hp->Max, StateName(B->StateNow())));
			Ingots0[0] = A->GetSkills()->GetIngots(); Ingots0[1] = Bk->GetSkills()->GetIngots();
			InBoth();
			Next(TEXT("the second phase runs 25 s"));
			return;
		case 4:
			if (Since < 25.f) return;
			InBoth();
			Hit(A, 0.3f); Hit(Bk, 0.4f);
			Next(TEXT("both strike him down"));
			return;
		case 5:
			if (Since < 2.f) return;
			Check(B->StateNow() == EQBState::Dead, FString::Printf(TEXT("he is beaten (state %s, %d/%d)"), StateName(B->StateNow()), B->Hp->Cur, B->Hp->Max));
			Check(QuestStep(A, QKey) == KillStep + 1 && QuestStep(Bk, QKey) == KillStep + 1, FString::Printf(TEXT("both quests moved on (%d, %d)"), QuestStep(A, QKey), QuestStep(Bk, QKey)));
			Check(A->GetSkills()->GetIngots() > Ingots0[0] && Bk->GetSkills()->GetIngots() > Ingots0[1], FString::Printf(TEXT("both got their own loot (ingots %d -> %d, %d -> %d)"), Ingots0[0], A->GetSkills()->GetIngots(), Ingots0[1], Bk->GetSkills()->GetIngots()));
			{ const int32 Was = B->Hp->Cur; B->Hp->ApplyDamage(50, A, false); Check(B->Hp->Cur == Was, TEXT("a beaten boss takes no more blows")); }
			Next(TEXT("waiting for him to stand again (-QBossRespawn)"));
			return;
		case 6:
			if (B->StateNow() == EQBState::Dead && Since < 60.f) return;
			Check(B->StateNow() == EQBState::Sleep && B->Hp->Cur == B->Hp->Max, FString::Printf(TEXT("he stood again after %.0f s (state %s, %d/%d)"), Since, StateName(B->StateNow()), B->Hp->Cur, B->Hp->Max));
			InBoth();
			Next(TEXT("both back: a second fight, then they leave"));
			return;
		case 7:
			if (Since < 5.f) return;
			Hit(A, 0.1f);
			Check(B->IsAwake() && B->Hp->Cur < B->Hp->Max, FString::Printf(TEXT("second fight on, hurt (%d/%d)"), B->Hp->Cur, B->Hp->Max));
			Put(A, Out, 0.f); Put(Bk, Out + FVector(300.f, 0.f, 0.f), 0.f);
			Next(TEXT("both gone from his room"));
			return;
		case 8:
			if (Since < JeebTune::V().QBossResetSeconds + 16.f) return;
			Check((B->StateNow() == EQBState::Sleep || B->StateNow() == EQBState::Return) && B->Hp->Cur == B->Hp->Max, FString::Printf(TEXT("left alone he went home and healed (state %s, %d/%d)"), StateName(B->StateNow()), B->Hp->Cur, B->Hp->Max));
			Next(TEXT("done"));
			return;
		default: return;
		}
	}
	void Client(AQuestBoss* B, float Dt)
	{
		Clock += Dt;
		if (Clock < SeeAt + 3.f) return;
		SeeAt = Clock;
		const APlayerController* PC = B->GetWorld()->GetFirstPlayerController();   // (this machine's own player: the test's log only)
		const AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
		UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSSSEE %s state %s/%s for %.1f s, health %d/%d, phase %d, at %.0f %.0f %.0f, spots %d, tells %d, fx %d; me: in his room %d, health %.0f"), AQuestBoss::KindName(B->KindNow()), StateName(B->StateNow()), MoveName(B->MoveNow()), B->StateTime(), B->Hp->Cur, B->Hp->Max, B->PhaseNow(),
			B->GetActorLocation().X, B->GetActorLocation().Y, B->GetActorLocation().Z, B->RepSpots.Num(), B->NumTells, B->NumFx, Me && B->InArena(Me->GetActorLocation()) ? 1 : 0, Me ? Me->GetHealth() : -1.f);
	}
};

void JeebQBossTestTick(AQuestBoss* B, float Dt)
{
	static FQBossTest Tests[int32(EQBKind::Num)];
	static FString Which;
	static const bool bNet = FParse::Value(FCommandLine::Get(), TEXT("QuestBossTest="), Which);
	if (bNet && Which.Equals(AQuestBoss::KindName(B->KindNow()), ESearchCase::IgnoreCase))
	{
		FQBossTest& Tt = Tests[FMath::Clamp(int32(B->KindNow()), 0, int32(EQBKind::Num) - 1)];
		if (B->HasAuthority() && B->GetNetMode() != NM_Standalone) Tt.Server(B, Dt); else if (!B->HasAuthority()) Tt.Client(B, Dt);
	}
	// single player consoles: go to a boss's room, make them repeat a move for pictures, take the quests at their kill steps
	static TAutoConsoleVariable<int32> CVarGo(TEXT("jeeb.Test.QBossGo"), 0, TEXT("Test builds, single player: 1 puts you in the Hollow Warden's room (the Shrine), 2 the Shardheart Construct's (the crystal grotto), 3 Grubnik's (the Lair); then back to 0."));
	static TAutoConsoleVariable<int32> CVarDo(TEXT("jeeb.Test.QBossDo"), 0, TEXT("Test builds, single player: the quest boss whose move it is repeats it, whoever is there: 1 lances, 2 wail, 3 toll, 4 blink, 5 beam, 6 eruption, 7 pulse, 8 bombs, 9 smoke, 10 spin, 11 gulp; all three: 50 walk to and fro, 51 die, 52 wake, 53 the phase; 99 stand still; 0 their own minds."));
	static TAutoConsoleVariable<int32> CVarQuest(TEXT("jeeb.Test.QBossQuest"), 0, TEXT("Test builds, single player: 1 gives you the three quests of The Deeps at their kill steps; then back to 0."));
	if (!B->HasAuthority()) return;
	const int32 Do = CVarDo.GetValueOnGameThread();
	const EQBKind Own = Do >= 1 && Do <= 3 ? EQBKind::Warden : Do >= 4 && Do <= 4 ? EQBKind::Warden : Do >= 5 && Do <= 7 ? EQBKind::Construct : Do >= 8 && Do <= 11 ? EQBKind::Goblin : B->KindNow();
	const int32 Want = Do == 0 ? 0 : (Do >= 50 ? Do : (Own == B->KindNow() ? Do : 99));
	if (B->TestLoop != Want && B->StateNow() != EQBState::Dead)
	{
		B->Yaw = B->HomeYaw; B->Speed = 0.f; B->PlaceAtXY(B->Home); B->RepSpots.Reset();
		B->SetState(EQBState::Sleep, EQBMove::None, TEXT("test"));
	}
	B->TestLoop = Want;
	if (B->KindNow() != EQBKind::Warden) return;   // (the rest once, from the first boss)
	APlayerController* PC = B->GetWorld()->GetFirstPlayerController();
	AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
	if (!Me) return;
	if (const int32 Go = CVarGo.GetValueOnGameThread())
	{
		CVarGo->Set(0, ECVF_SetByConsole);
		if (AQuestBoss* T = AQuestBoss::Find(B->GetWorld(), EQBKind(FMath::Clamp(Go - 1, 0, 2))))
		{
			const FVector At = FQBossTest::Spot(T, 0.55f, 0.f);
			FQBossTest::Put(Me, At, YawOf(T->Home - FVector2D(At)));
			UE_LOG(LogJeebQBoss, Log, TEXT("JEEBQBOSS test: put in the %s's room at %s"), AQuestBoss::KindName(T->KindNow()), *At.ToCompactString());
		}
	}
	if (CVarQuest.GetValueOnGameThread() != 0)
	{
		CVarQuest->Set(0, ECVF_SetByConsole);
		if (UQuestComponent* Q = Me->GetQuests())
			for (int32 k = 0; k < 3; ++k)
			{
				const FName Key(QuestOfKind(EQBKind(k)));
				const JeebQuests::FQuestDef* D = JeebQuests::FindQuest(Key);
				if (!D || Q->Find(Key)) continue;
				FQuestProgress Pr; Pr.Key = Key;
				for (int32 i = 0; i < D->Steps.Num(); ++i) if (D->Steps[i].Type == JeebQuests::EStep::Kill && D->Steps[i].Target.Equals(FoeOfKind(EQBKind(k)), ESearchCase::IgnoreCase)) Pr.Step = uint8(i);
				Q->Quests.Add(Pr);
			}
	}
}
#endif
