#include "Diggers.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "HealthComponent.h"
#include "Deeds.h"
#include "NpcBody.h"
#include "NpcLife.h"
#include "FoeData.h"
#include "Loot.h"
#include "Inventory.h"
#include "JeebProps.h"
#include "SteeleDeep.h"
#include "DeepCaves.h"
#include "JeebTuning.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Algo/Reverse.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogJeebDigger, Log, All);

static TAutoConsoleVariable<int32> CVarDiggers(TEXT("jeeb.Diggers"), 1, TEXT("The Grabber diggers in the Delve's Goblin Warren (Diggers.h): 1 on, 0 left out. Server, read when the world is built."), ECVF_Default);

namespace
{
	const JeebTune::FValues& T() { return JeebTune::V(); }
	constexpr float Grav = 980.f, RockMaxLife = 3.f, GridStep = 100.f, DigPeriod = 2.3f, WindDown = 0.45f;
	const JeebFoes::FFoeDef* Def()
	{
		static int32 I = INDEX_NONE;
		if (I == INDEX_NONE) I = JeebFoes::FindFoe(FName(TEXT("GoblinDigger")));
		return JeebFoes::Foes().IsValidIndex(I) ? &JeebFoes::Foes()[I] : nullptr;
	}
	float Sight() { const JeebFoes::FFoeDef* D = Def(); return D ? D->Sight : 1200.f; }
	float RunSpeed() { const JeebFoes::FFoeDef* D = Def(); return D ? D->Speed : 440.f; }
	float Windup() { const JeebFoes::FFoeDef* D = Def(); return D ? FMath::Max(0.2f, D->Windup) : 0.6f; }
	FString Who(const AKnightCharacter* K)
	{
		const APlayerState* PS = K ? K->GetPlayerState() : nullptr;
		return PS ? PS->GetPlayerName() : (K ? K->GetName() : FString(TEXT("?")));
	}
	AKnightCharacter* HitterOf(AActor* From)
	{
		if (!From) return nullptr;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From)) return K;
		if (AKnightCharacter* K = Cast<AKnightCharacter>(From->GetInstigator())) return K;
		return Cast<AKnightCharacter>(From->GetOwner());
	}
	bool Alive(const AKnightCharacter* K) { return K && K->GetController() && K->GetHealth() > 0.f && K->GetSkills(); }
	// Nackle leads; the rest of the gang (World Bible 4.4, Grabber names: squeaky, -ik, -le, -ort)
	const TCHAR* const Names[] = { TEXT("Nackle"), TEXT("Skrabb"), TEXT("Pebbik"), TEXT("Chizzle"), TEXT("Nibbort"), TEXT("Kribble"), TEXT("Sporkle"), TEXT("Grizik"), TEXT("Dunkle"), TEXT("Mottle") };
	FVector2D Dir2(float YawDeg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(YawDeg)), FMath::Sin(FMath::DegreesToRadians(YawDeg))); }
	float YawOf(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	FVector RockAt(const FDigThrow& R, float t) { return FVector(R.From) + FVector(R.Vel) * t + FVector(0.f, 0.f, -0.5f * Grav * t * t); }
	UStaticMesh* RockMesh()
	{
		static UStaticMesh* M = nullptr;
		if (!M) { M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TrollKit/SM_TrollRock.SM_TrollRock"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (M) M->AddToRoot(); }
		return M;
	}
	UAnimSequence* GaitClip(const TCHAR* Key)
	{
		static TMap<FString, UAnimSequence*> Got;
		if (UAnimSequence** F = Got.Find(Key)) return *F;
		UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Goblin/A_Goblin_%s.A_Goblin_%s"), Key, Key));
		if (A) A->AddToRoot();
		Got.Add(Key, A);
		return A;
	}
#if !UE_BUILD_SHIPPING
	void DiggerTestTick(UWorld* W, float Dt, ADiggerBand* Band);
	bool LabOn() { return FCString::Strifind(FCommandLine::Get(), TEXT("DiggerLab")) != nullptr; }
#endif
}

// ------------------------------------------------------------------ the band

ADiggerBand::ADiggerBand()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
}

void ADiggerBand::BeginPlay() { Super::BeginPlay(); }

float ADiggerBand::FloorAt(float X, float Y) const
{
	if (GridN < 2) return FloorZ;
	const float Gx = (X - GridO.X) / GridStep, Gy = (Y - GridO.Y) / GridStep;
	if (Gx < 0.f || Gy < 0.f || Gx > GridN - 1.001f || Gy > GridN - 1.001f) return FloorZ;
	const int32 I = FMath::FloorToInt(Gx), J = FMath::FloorToInt(Gy);
	const float U = Gx - I, V = Gy - J;
	// (only the walkable corners: a wall cell's number is the room's floor, which would pull the ground up or down beside it)
	float Sum = 0.f, Wt = 0.f;
	const int32 Ci[4] = { J * GridN + I, J * GridN + I + 1, (J + 1) * GridN + I, (J + 1) * GridN + I + 1 };
	const float Cw[4] = { (1.f - U) * (1.f - V), U * (1.f - V), (1.f - U) * V, U * V };
	for (int32 k = 0; k < 4; ++k) if (Walk[Ci[k]]) { Sum += Floor[Ci[k]] * Cw[k]; Wt += Cw[k]; }
	if (Wt > 1e-3f) return Sum / Wt;
	return FMath::Lerp(FMath::Lerp(Floor[Ci[0]], Floor[Ci[1]], U), FMath::Lerp(Floor[Ci[2]], Floor[Ci[3]], U), V);
}

bool ADiggerBand::Walkable(float X, float Y) const
{
	if (GridN < 2) return false;
	const int32 I = FMath::RoundToInt((X - GridO.X) / GridStep), J = FMath::RoundToInt((Y - GridO.Y) / GridStep);
	if (I < 0 || J < 0 || I >= GridN || J >= GridN) return false;
	return Walk[J * GridN + I] != 0;
}

// The warren's floor on a 1 m grid from the Delve's own rock field: down each column from a goblin's middle, where air turns to rock
void ADiggerBand::BuildGrid()
{
	const double T0 = FPlatformTime::Seconds();
	const float R = Rmax + 1300.f;
	GridN = FMath::CeilToInt(2.f * R / GridStep) + 1;
	GridO = C - FVector2D(R, R);
	Floor.SetNumUninitialized(GridN * GridN);
	Walk.SetNumZeroed(GridN * GridN);
	int32 NWalk = 0;
	for (int32 j = 0; j < GridN; ++j)
		for (int32 i = 0; i < GridN; ++i)
		{
			const float X = GridO.X + i * GridStep, Y = GridO.Y + j * GridStep;
			float Hi = FloorZ + 110.f, Lo = FloorZ - 380.f, Out = FloorZ;
			bool bOk = false;
			// (a passage a little higher than the room: look up to 2 m for air)
			for (int32 u = 0; u < 3 && JeebDeep::Field(FVector(X, Y, Hi)) >= 0.f; ++u) { Hi += 60.f; Lo += 60.f; }
			if (JeebDeep::Field(FVector(X, Y, Hi)) < 0.f && JeebDeep::Field(FVector(X, Y, Lo)) >= 0.f)
			{
				for (int32 it = 0; it < 10; ++it) { const float M = 0.5f * (Lo + Hi); if (JeebDeep::Field(FVector(X, Y, M)) < 0.f) Hi = M; else Lo = M; }
				Out = 0.5f * (Lo + Hi);
				bOk = JeebDeep::Field(FVector(X, Y, Out + 150.f)) < 0.f && JeebDeep::Field(FVector(X, Y, Out + 70.f)) < 0.f;
			}
			Floor[j * GridN + i] = Out;
			Walk[j * GridN + i] = bOk ? 1 : 0;
			NWalk += bOk ? 1 : 0;
		}
	// a cell with a wall beside it is no place to stand (the body is 35 cm round)
	TArray<uint8> W2 = Walk;
	for (int32 j = 1; j + 1 < GridN; ++j)
		for (int32 i = 1; i + 1 < GridN; ++i)
		{
			const int32 c = j * GridN + i;
			if (!Walk[c]) continue;
			for (int32 dj = -1; dj <= 1; ++dj) for (int32 di = -1; di <= 1; ++di)
			{
				const int32 o = (j + dj) * GridN + i + di;
				if (!Walk[o] || FMath::Abs(Floor[o] - Floor[c]) > 75.f) W2[c] = 0;
			}
		}
	Walk = MoveTemp(W2);
	UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER grid: %d x %d cells, %d open, in %.0f ms"), GridN, GridN, NWalk, (FPlatformTime::Seconds() - T0) * 1000.0);
}

bool ADiggerBand::PlayerNear(const FVector& P, float Range) const
{
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
		if (Alive(*It) && FVector::DistSquared(It->GetActorLocation(), P) < Range * Range && JeebDelve::Underground(It->GetActorLocation())) return true;
	return false;
}

FVector2D ADiggerBand::CrawlAway(const FVector2D& From, const FVector2D& Threat, const ADigger* Self) const
{
	FVector2D Best = From; float Bs = -1.0e9f;
	for (const FVector& Cw : Crawls)
	{
		const FVector2D P(Cw);
		// far from the threat; not across it (the way there passes no nearer than 3 m); not where another runner already went
		const FVector2D AB = P - From;
		const float L2 = AB.SizeSquared();
		const float t = L2 > 1.f ? FMath::Clamp(FVector2D::DotProduct(Threat - From, AB) / L2, 0.f, 1.f) : 0.f;
		const float Pass = FVector2D::Distance(From + AB * t, Threat);
		float S = FVector2D::Distance(P, Threat) - 0.35f * FMath::Sqrt(L2) - (Pass < 300.f ? 4000.f : 0.f);
		for (const TWeakObjectPtr<ADigger>& W : Diggers)
			if (const ADigger* O = W.Get()) if (O != Self && (O->StateNow() == EDigState::Flee || O->StateNow() == EDigState::Hide) && FVector2D::Distance(O->Goal, P) < 110.f) S -= 1500.f;
		if (S > Bs) { Bs = S; Best = P; }
	}
	return Best;
}

void ADiggerBand::Build()
{
	const JeebDelve::FRoom* Rm = JeebDelve::FindRoom(JeebDelve::ERoom::Warren);
	if (!Rm) { UE_LOG(LogJeebDigger, Warning, TEXT("JEEBDIGGER no Goblin Warren in the Delve: no diggers")); bBuilt = true; return; }
	C = FVector2D(Rm->C);
	Rmax = FMath::Max(Rm->Rx, Rm->Ry);
	FloorZ = JeebDelve::FloorAt(Rm->C + FVector(0.f, 0.f, 150.f));
	BuildGrid();
	// hiding spots: along each passage out of the warren, every 1.2 m from where it leaves the room to 12 m past the room's far edge
	const float Rmin = FMath::Min(Rm->Rx, Rm->Ry);
	for (const JeebDelve::FTunnel& Tn : JeebDelve::Tunnels())
	{
		if (Tn.P.Num() < 2 || (Tn.A != Rm->Node && Tn.B != Rm->Node)) continue;
		TArray<FVector> P = Tn.P;
		if (FVector::Dist2D(P.Last(), Rm->C) < FVector::Dist2D(P[0], Rm->C)) Algo::Reverse(P);
		for (float Want = Rmin + 150.f; Want < Rmax + 1200.f; Want += 120.f)
			for (int32 i = 0; i + 1 < P.Num(); ++i)
			{
				const float Da = FVector::Dist2D(P[i], Rm->C), Db = FVector::Dist2D(P[i + 1], Rm->C);
				if (Da > Want || Db < Want) continue;
				const FVector Q = FMath::Lerp(P[i], P[i + 1], (Want - Da) / FMath::Max(1.f, Db - Da));
				// (inside the room's own ellipse it is no hiding place; off the line, the nearest open cell within 1 m)
				const FVector2D Lq = (FVector2D(Q) - C).GetRotated(-FMath::RadiansToDegrees(Rm->Yaw));
				if (FMath::Square(Lq.X / Rm->Rx) + FMath::Square(Lq.Y / Rm->Ry) < 1.f) break;
				FVector2D Got(Q); bool bOk = Walkable(Q.X, Q.Y);
				for (int32 r = 1; r <= 2 && !bOk; ++r) for (int32 a = 0; a < 8 && !bOk; ++a) { const FVector2D T2 = FVector2D(Q) + Dir2(a * 45.f) * (50.f * r); if (Walkable(T2.X, T2.Y)) { Got = T2; bOk = true; } }
				if (bOk) Crawls.Add(FVector(Got.X, Got.Y, FloorAt(Got.X, Got.Y)));
				break;
			}
	}
	// dig spots: round the wall, evenly, each 75 cm short of the rock and facing it (none in a passage's mouth)
	const int32 N = FMath::Clamp(FMath::RoundToInt(T().DiggerCount), 0, int32(UE_ARRAY_COUNT(Names)));
	TArray<FVector> Spots; TArray<float> Yaws;
	for (int32 k = 0; k < N * 3 && Spots.Num() < N; ++k)
	{
		const float A = FMath::RadiansToDegrees(Rm->Yaw) + (k % N) * 360.f / N + (k / N) * 13.f + 7.f;
		const FVector2D D = Dir2(A);
		float r = 150.f; bool bWall = false;
		for (; r < Rmax * 1.25f; r += 40.f) if (!Walkable(C.X + D.X * r, C.Y + D.Y * r)) { bWall = true; break; }
		if (!bWall || r < 400.f) continue;
		const FVector2D P = C + D * (r - 75.f);
		bool bFar = true;
		for (const FVector& O : Spots) bFar &= FVector2D::Distance(FVector2D(O), P) > 260.f;
		for (const JeebDelve::FSeam& Sm : JeebDelve::Seams()) bFar &= FVector2D::Distance(FVector2D(Sm.At), P) > 300.f;   // (the players' seams)
		if (!bFar || !Walkable(P.X, P.Y)) continue;
		Spots.Add(FVector(P.X, P.Y, FloorAt(P.X, P.Y)));
		Yaws.Add(A);
	}
	UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER band: warren at %.0f %.0f floor %.0f, %d dig spots, %d hiding spots in the passages"), C.X, C.Y, FloorZ, Spots.Num(), Crawls.Num());
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; SP.bDeferConstruction = true;
		ADigger* D = GetWorld()->SpawnActor<ADigger>(ADigger::StaticClass(), Spots[i], FRotator(0.f, Yaws[i], 0.f), SP);
		if (!D) continue;
		D->Idx = i; D->Band = this; D->Home = Spots[i]; D->HomeYaw = Yaws[i];
		D->bRunner = (i & 1) != 0;
		D->Rand.Initialize(7100 + i * 37);
		D->FinishSpawning(FTransform(FRotator(0.f, Yaws[i], 0.f), Spots[i]));
		Diggers.Add(D);
		UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER %d %s at %.0f %.0f %.0f (%s)"), i, Names[i], Spots[i].X, Spots[i].Y, Spots[i].Z, D->bRunner ? TEXT("runs") : TEXT("throws"));
	}
	bBuilt = true;
}

void ADiggerBand::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bBuilt)
	{
		BuildClock += Dt;
		if (BuildClock < 2.f || !JeebDelve::Ready()) return;
		Build();
		return;
	}
	// awake while any player is underground within DiggerWake of the warren
	WakeT -= Dt;
	if (WakeT <= 0.f)
	{
		WakeT = 0.5f;
		bool bNow = PlayerNear(FVector(C, FloorZ), T().DiggerWake);
#if !UE_BUILD_SHIPPING
		bNow |= LabOn();
#endif
		if (bNow != bAwake)
		{
			bAwake = bNow;
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER band %s"), bAwake ? TEXT("wakes (a player within reach)") : TEXT("sleeps (no player within reach)"));
			for (const TWeakObjectPtr<ADigger>& W : Diggers) if (ADigger* D = W.Get()) { D->bAwake = bAwake; if (!bAwake) D->Sleep(); }
		}
	}
#if !UE_BUILD_SHIPPING
	DiggerTestTick(GetWorld(), Dt, this);
#endif
}

// ------------------------------------------------------------------ the digger

ADigger::ADigger()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(20.f);
	SetNetCullDistanceSquared(FMath::Square(9000.f));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Hp = CreateDefaultSubobject<UHealthComponent>(TEXT("Hp"));
	Hp->Max = Hp->Cur = 40;
	Hp->BarHeight = 140.f; Hp->HitHeight = 60.f; Hp->HitRadius = 45.f;
}

void ADigger::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADigger, RepMove);
	DOREPLIFETIME(ADigger, RepState);
	DOREPLIFETIME(ADigger, RepIdx);
	DOREPLIFETIME(ADigger, RepShoutAt);
	DOREPLIFETIME(ADigger, RepWindAt);
	DOREPLIFETIME(ADigger, RepThrow);
}

double ADigger::Now() const
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : double(GetWorld()->GetTimeSeconds());
}

FString ADigger::DiggerName() const
{
	const int32 Id = HasAuthority() ? Idx : int32(RepIdx);
	return Names[Id % UE_ARRAY_COUNT(Names)];
}

bool ADigger::SayShown(FString& OutLine, float& OutAlpha) const
{
	if (GetNetMode() == NM_DedicatedServer || IsDown()) return false;
	const double Tm = Now();
	const int32 Id = HasAuthority() ? Idx : int32(RepIdx);
	const float Since = float(Tm - double(RepShoutAt));
	if (Since >= 0.f && Since < 2.6f)
	{
		OutLine = JeebLife::KindLine(TEXT("diggershout"), uint32(FMath::FloorToInt(RepShoutAt)) * 7u + uint32(Id) * 13u);
		OutAlpha = FMath::Clamp(FMath::Min(Since, 2.6f - Since) / 0.2f, 0.f, 1.f);
	}
	else
	{
		if (StateNow() != EDigState::Dig) return false;
		const int64 Slot = int64(FMath::FloorToDouble(Tm / 8.0));
		if (((Slot + Id) % 4) != 0) return false;
		const float In = float(Tm - double(Slot) * 8.0);
		if (In > 4.f) return false;
		OutLine = JeebLife::KindLine(TEXT("digger"), uint32(Slot * 7 + Id * 13));
		OutAlpha = FMath::Clamp(FMath::Min(In, 4.f - In) / 0.3f, 0.f, 1.f);
	}
	OutLine.ReplaceInline(TEXT("{me}"), *DiggerName());
	return !OutLine.IsEmpty();
}

void ADigger::BeginPlay()
{
	Super::BeginPlay();
	Hp->GatherHurt = [this](TArray<JeebHit::FCapsule>& Out) { GatherHurt(Out); };
	if (HasAuthority())
	{
		RepIdx = uint8(Idx);
		const JeebFoes::FFoeDef* D = Def();
		Hp->Max = Hp->Cur = D ? FMath::Max(1, D->Hp) : 40;
		Hp->OnDamaged = [this](AActor* From) { if (!Hp->IsAlive()) Die(From); else Hurt(From); };
		Yaw = HomeYaw;
		SetState(EDigState::Dig, TEXT("spawned"));
		SendMove();
	}
	BodyYaw = Yaw;
	BuildBody();
}

void ADigger::BuildBody()
{
	if (!JeebPeople::Enabled()) return;
	const JeebPeople::FModel* M = JeebPeople::Model(TEXT("Goblin"));
	if (!M || !M->Mesh) { UE_LOG(LogJeebDigger, Warning, TEXT("JEEBDIGGER no Goblin body (People.csv)")); return; }
	USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetRelativeRotation(FRotator(0.f, M->Yaw, 0.f));
	S->SetSkeletalMesh(M->Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetGenerateOverlapEvents(false);
	S->SetCanEverAffectNavigation(false);
	S->bEnableUpdateRateOptimizations = true;
	S->LDMaxDrawDistance = 7000.f; S->CachedMaxDrawDistance = 7000.f;
	S->SetLightingChannels(false, true, false);   // (as the Delve's miners: lit by the cave's lights)
	S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
	S->RegisterComponent();
	if (UMaterialInstanceDynamic* D = S->CreateDynamicMaterialInstance(0))
	{
		D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.2f, 0.16f, 0.08f));   // (a dusty brown rag: Grabbers, not the Counting-House)
		D->SetScalarParameterValue(TEXT("GarmentLum"), M->GarmentLum);
	}
	UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance());
	if (A) { A->SetClips(M->Clips[0], M->Clips[1], M->Clips[2], Idx * 0.37f); A->SetGaits(GaitClip(TEXT("Crouch")), GaitClip(TEXT("Sprint"))); }
	// the pickaxe as the troll miners' (SteeleDeepFolk.cpp), a goblin's size; a rock for the throw in the same hand
	const FReferenceSkeleton& RS = M->Mesh->GetRefSkeleton();
	const int32 HB = RS.FindBoneIndex(TEXT("RightHand"));
	if (HB != INDEX_NONE)
	{
		FQuat HandRef = FQuat::Identity;
		for (int32 b = HB; b != INDEX_NONE; b = RS.GetParentIndex(b)) HandRef = RS.GetRefBonePose()[b].GetRotation() * HandRef;
		if (A) A->SetClub(FVector(-0.25f, 0.18f, 0.95f), HandRef);
		if (UStaticMesh* PM = JeebProps::MeshFor(JeebItems::K_Pickaxe))
			if ((Pick = JeebProps::MakeStatic(this, S, PM)) != nullptr)
			{
				Pick->AttachToComponent(S, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("RightHand"));
				Pick->SetRelativeRotation(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), HandRef.Inverse().RotateVector(FVector::UpVector)));
				Pick->SetRelativeScale3D(FVector(0.8f));
				Pick->SetLightingChannels(false, true, false);
			}
		if (UStaticMesh* RM = RockMesh())
			if ((HandRock = JeebProps::MakeStatic(this, S, RM)) != nullptr)
			{
				HandRock->AttachToComponent(S, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("RightHand"));
				HandRock->SetRelativeScale3D(FVector(0.7f));
				HandRock->SetLightingChannels(false, true, false);
				HandRock->SetVisibility(false);
			}
	}
	if (UStaticMesh* RM = RockMesh())
	{
		FlyRock = NewObject<UStaticMeshComponent>(this);
		FlyRock->SetStaticMesh(RM);
		FlyRock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FlyRock->SetMobility(EComponentMobility::Movable);
		FlyRock->SetUsingAbsoluteLocation(true); FlyRock->SetUsingAbsoluteRotation(true);
		FlyRock->SetupAttachment(Root);
		FlyRock->SetWorldScale3D(FVector(0.8f));
		FlyRock->SetLightingChannels(false, true, false);
		FlyRock->SetVisibility(false);
		FlyRock->RegisterComponent();
	}
	Body = S;
}

void ADigger::GatherHurt(TArray<JeebHit::FCapsule>& Out) const
{
	if (IsDown()) return;
	const FVector L = GetActorLocation();
	const float Cr = FMath::Lerp(1.f, 0.75f, Crouch);
	JeebHit::FCapsule Cp; Cp.A = L + FVector(0, 0, 25.f); Cp.B = L + FVector(0, 0, 85.f * Cr); Cp.R = 28.f; Cp.Zone = JeebHit::Z_Torso; Out.Add(Cp);
	JeebHit::FCapsule H; H.A = H.B = L + FVector(0, 0, 112.f * Cr); H.R = 18.f; H.Zone = JeebHit::Z_Head; Out.Add(H);
}

void ADigger::SetState(EDigState S, const TCHAR* Why)
{
	if (RepState != uint8(S)) UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER %d %d -> %d (%s)"), Idx, RepState, uint8(S), Why);
	RepState = uint8(S);
	StateT = 0.f;
	LastWhy = Why;
	if (S != EDigState::Throw) bWinding = false;
}

void ADigger::SendMove()
{
	RepMove.Loc = GetActorLocation();
	RepMove.Yaw = uint16(FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 360.f * 65535.f));
	RepMove.Speed = uint16(FMath::Clamp(Speed, 0.f, 65000.f));
}

void ADigger::OnRep_Move() { MoveAt = GetWorld()->GetTimeSeconds(); }

void ADigger::Sleep()
{
	if (!HasAuthority()) return;
	bRockLive = false;
	Target = nullptr;
	if (IsDown()) return;
	Speed = 0.f; Yaw = HomeYaw;
	SetActorLocation(Home);
	Hp->Reset();
	SetState(EDigState::Dig, TEXT("asleep"));
	SendMove();
}

void ADigger::Alarm(AKnightCharacter* K, float Delay)
{
	if (!HasAuthority() || IsDown() || StateNow() != EDigState::Dig) return;
	Target = K;
	ThreatAt = FVector2D(K->GetActorLocation());
	AlarmDelay = Delay;
	SetState(EDigState::Alert, TEXT("a player"));
	StateT = -Delay;
}

AKnightCharacter* ADigger::Nearest(float Range) const
{
	AKnightCharacter* Best = nullptr; float BD = Range * Range;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* K = *It;
		if (!Alive(K) || !JeebDelve::Underground(K->GetActorLocation())) continue;
		if (K->IsInvisible() && FVector::Dist(K->GetActorLocation(), GetActorLocation()) > 400.f) continue;
		const float D = FVector::DistSquared(K->GetActorLocation(), GetActorLocation());
		if (D < BD) { BD = D; Best = K; }
	}
	return Best;
}

bool ADigger::Step(const FVector2D& To, float Want, float Dt)
{
	ADiggerBand* B = Band.Get();
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, Want > Speed ? 3000.f : 5000.f);
	const FVector2D At(GetActorLocation());
	const FVector2D Dv = To - At;
	const float Len = Dv.Size();
	if (Len < 40.f) { Speed = FMath::Min(Speed, 100.f); return true; }
	const float StepLen = FMath::Min(Len, Speed * Dt);
	const FVector2D Dir = Dv / Len;
	FCollisionObjectQueryParams Obj; Obj.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DiggerStep), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(25.f);
	const float Side = (Idx & 1) ? 1.f : -1.f;
	static const float Turns[] = { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 125.f, -125.f };
	FVector2D Go = FVector2D::ZeroVector;
	for (float A : Turns)
	{
		const FVector2D D = Dir.GetRotated(A * Side);
		const FVector2D N = At + D * FMath::Max(StepLen, 45.f);
		if (B && !B->Walkable(N.X, N.Y) && B->Walkable(At.X, At.Y)) continue;   // (rock: the warren's walls and pillars)
		const float Z0 = (B ? B->FloorAt(At.X, At.Y) : GetActorLocation().Z) + 60.f, Z1 = (B ? B->FloorAt(N.X, N.Y) : Z0) + 60.f;
		FHitResult Hit;   // (the carts, crates and sacks)
		if (GetWorld()->SweepSingleByObjectType(Hit, FVector(At, Z0), FVector(N, Z1), FQuat::Identity, Obj, Shape, Q) && !Hit.bStartPenetrating) continue;
		Go = D; break;
	}
	if (Go.IsZero())
	{
		BlockedT += Dt;
		if (BlockedT < 0.8f) { Speed = 0.f; return false; }
		Go = Dir;   // (walled in a while: steps through)
	}
	else BlockedT = 0.f;
	const FVector2D N = At + Go * StepLen;
	SetActorLocation(FVector(N.X, N.Y, B ? B->FloorAt(N.X, N.Y) : GetActorLocation().Z));
	Yaw = FMath::FixedTurn(Yaw, YawOf(Go), 900.f * Dt);
	MaxSpeedSeen = FMath::Max(MaxSpeedSeen, StepLen / FMath::Max(Dt, 1e-4f));
	return false;
}

void ADigger::Face(const FVector2D& P, float Dt)
{
	const FVector2D D = P - FVector2D(GetActorLocation());
	if (!D.IsNearlyZero()) Yaw = FMath::FixedTurn(Yaw, YawOf(D), 600.f * Dt);
}

void ADigger::Hurt(AActor* From)
{
	AKnightCharacter* K = HitterOf(From);
	if (K) { Target = K; ThreatAt = FVector2D(K->GetActorLocation()); }
	else if (From) ThreatAt = FVector2D(From->GetActorLocation());
	if (bTestHold) return;
	if (!bRunner && Hp->Cur * 2 < Hp->Max) bRunner = true;   // (a thrower hurt below half runs too)
	const EDigState S = StateNow();
	if (bRunner)
	{
		if (S == EDigState::Dig) RepShoutAt = float(Now());
		if (ADiggerBand* B = Band.Get()) Goal = B->CrawlAway(FVector2D(GetActorLocation()), ThreatAt, this);
		SetState(EDigState::Flee, TEXT("hit"));
	}
	else if (K && (S == EDigState::Dig || S == EDigState::Return || S == EDigState::Hide))
	{
		SetState(EDigState::Dig, TEXT("hit"));
		Alarm(K, 0.f);
	}
}

void ADigger::Release(AKnightCharacter* K)
{
	const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector From = GetActorLocation() + FVector(0.f, 0.f, 125.f) + Fwd * 25.f;
	const FVector Aim = K->GetActorLocation() + FVector(0.f, 0.f, 25.f);
	const float Sp = FMath::Max(400.f, T().DiggerRockSpeed);
	const float Tf = FMath::Clamp(FVector::Dist(From, Aim) / Sp, 0.15f, 2.f);
	const FVector Lead = K->GetVelocity() * (Tf * 0.5f);   // (half the lead: a rock you can step out of)
	const FVector Vel = (Aim + FVector(Lead.X, Lead.Y, 0.f) - From) / Tf + FVector(0.f, 0.f, 0.5f * Grav * Tf);
	RepThrow.From = From; RepThrow.Vel = Vel; RepThrow.At = float(Now()); RepThrow.Life = RockMaxLife;
	bRockLive = true; RockTPrev = 0.f;
	++Thrown;
	UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER %d throws at %s (%.0f m)"), Idx, *Who(K), FVector::Dist(From, Aim) / 100.f);
}

// (server) the rock in flight: the first player it passes through is hit; rock (the Delve's field) or 3 s end it
void ADigger::TickRock()
{
	if (!bRockLive) return;
	const float t = FMath::Min(float(Now() - double(RepThrow.At)), RockMaxLife);
	const FVector P0 = RockAt(RepThrow, RockTPrev), P1 = RockAt(RepThrow, t);
	RockTPrev = t;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* K = *It;
		if (!Alive(K)) continue;
		const FVector L = K->GetActorLocation();
		FVector A, B;
		FMath::SegmentDistToSegmentSafe(P0, P1, L - FVector(0.f, 0.f, 80.f), L + FVector(0.f, 0.f, 70.f), A, B);
		if (FVector::DistSquared(A, B) > FMath::Square(50.f)) continue;
		const JeebFoes::FFoeDef* D = Def();
		const int32 Dmg = D ? Rand.RandRange(D->HitMin, D->HitMax) : 5;
		K->Hurt(Dmg, this);
		++RockHits;
		UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER %d rock hits %s for %d (health now %.0f)"), Idx, *Who(K), Dmg, K->GetHealth());
		RepThrow.Life = t; bRockLive = false;
		return;
	}
	if (t >= RockMaxLife || (t > 0.1f && JeebDeep::Field(P1) >= 0.f)) { RepThrow.Life = t; bRockLive = false; }
}

void ADigger::Die(AActor* From)
{
	AKnightCharacter* K = HitterOf(From);
	const JeebFoes::FFoeDef* D = Def();
	TArray<FInvSlot> Items; int32 Ingots = 0;
	FString What = TEXT("nothing");
	if (D)
	{
		JeebFoes::RollLoot(*D, Rand, Items, Ingots);
		if (K) UDeedsComponent::NoteLoot(K, D->Key, Items);
		// the loot where it fell: a purse of ingots, each item beside it (on the warren's floor)
		const FVector At = GetActorLocation();
		ADiggerBand* B = Band.Get();
		What = FString::Printf(TEXT("%d ingots"), Ingots);
		if (Ingots > 0) if (ALootDrop* Dr = GetWorld()->SpawnActor<ALootDrop>(At, FRotator::ZeroRotator)) Dr->Setup(ELootLook::Item, TArray<FInvSlot>(), Ingots);
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			const float A = 2.f * PI * (i + 0.5f) / FMath::Max(1, Items.Num());
			FVector2D P = FVector2D(At) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 70.f;
			if (B && !B->Walkable(P.X, P.Y)) P = FVector2D(At);
			if (ALootDrop* Dr = GetWorld()->SpawnActor<ALootDrop>(FVector(P.X, P.Y, B ? B->FloorAt(P.X, P.Y) : At.Z), FRotator::ZeroRotator)) Dr->Setup(ELootLook::Item, TArray<FInvSlot>{ Items[i] }, 0);
			What += FString::Printf(TEXT(", %d %s"), Items[i].Count, *JeebItems::ItemName(Items[i].Id));
		}
		if (USkillComponent* Sk = K ? K->GetSkills() : nullptr)
		{
			if (D->XP > 0) Sk->AddXP(ESkillType::Attack, D->XP);
			Sk->Say(4.f, FColor(255, 210, 120), D->XP > 0 ? FString::Printf(TEXT("You beat %s the digger! (+%d Attack XP)"), *DiggerName(), D->XP) : FString::Printf(TEXT("You beat %s the digger!"), *DiggerName()));
		}
	}
	UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER %d %s beaten by %s: drops %s"), Idx, *DiggerName(), K ? *Who(K) : TEXT("nobody"), *What);
	AActor* By = K ? (AActor*)K : From;
	UQuestComponent::OnFoeBeaten(By, TEXT("GoblinDigger"));
	if (D && !D->Group.IsNone() && D->Group != D->Key) UQuestComponent::OnFoeBeaten(By, *D->Group.ToString());
	Speed = 0.f; Target = nullptr; bRockLive = false;
	SetState(EDigState::Dead, TEXT("beaten"));
	SendMove();
}

void ADigger::Rise()
{
	SetActorLocation(Home);
	Yaw = HomeYaw; Speed = 0.f;
	Hp->Reset();
	bRunner = (Idx & 1) != 0;
	SetState(EDigState::Dig, TEXT("back at its wall"));
	SendMove();
}

void ADigger::TickMind(float Dt)
{
	StateT += Dt;
	ADiggerBand* B = Band.Get();
	const FVector2D Me(GetActorLocation());
	const JeebFoes::FFoeDef* D = Def();
	if (StateNow() == EDigState::Dead)
	{
		// back after Respawn, when nobody stands within 15 m of its wall
		if (StateT > (D ? D->Respawn : 180.f) && !(B && B->PlayerNear(Home, 1500.f))) Rise();
		return;
	}
	if (bTestHold) { Speed = 0.f; return; }
	AKnightCharacter* K = Target.Get();
	switch (StateNow())
	{
	case EDigState::Dig:   // at the wall, swinging (the swing is looks only, on the server's clock)
	{
		Speed = 0.f;
		Yaw = FMath::FixedTurn(Yaw, HomeYaw, 300.f * Dt);
		if (FMath::Fmod(StateT, 0.25f) > Dt) break;
		if (AKnightCharacter* P = Nearest(Sight()))
		{
			Alarm(P, 0.f);
			// the gang near it hears the shout (a little after, each)
			if (B) for (const TWeakObjectPtr<ADigger>& W : B->Diggers)
				if (ADigger* O = W.Get()) if (O != this && FVector::Dist(O->GetActorLocation(), GetActorLocation()) < T().DiggerAlarmSpread) O->Alarm(P, 0.25f + 0.15f * float(O->Idx % 5));
		}
		break;
	}
	case EDigState::Alert:   // a shout, facing the player, then off
		Speed = 0.f;
		if (StateT < 0.f) break;
		if (StateT - Dt < 0.f || RepShoutAt < float(Now()) - 3.f) RepShoutAt = float(Now());
		if (K) Face(FVector2D(K->GetActorLocation()), Dt);
		if (StateT < 0.7f) break;
		if (bRunner) { ThreatAt = K ? FVector2D(K->GetActorLocation()) : Me; Goal = B ? B->CrawlAway(Me, ThreatAt, this) : Me; SetState(EDigState::Flee, TEXT("into the crawls")); }
		else { CoolT = Rand.FRandRange(0.2f, 1.f); SetState(EDigState::Throw, TEXT("rocks")); }
		break;
	case EDigState::Flee:   // to the hiding spot in a passage
		if (Step(Goal, RunSpeed(), Dt) || StateT > 9.f) SetState(EDigState::Hide, TEXT("in the crawl"));
		break;
	case EDigState::Hide:   // crouched in the passage; back to dig when nobody is near
	{
		Speed = 0.f;
		AKnightCharacter* N = Nearest(450.f);
		if (N) { ThreatAt = FVector2D(N->GetActorLocation()); Goal = B ? B->CrawlAway(Me, ThreatAt, this) : Me; if (FVector2D::Distance(Goal, Me) > 200.f) { SetState(EDigState::Flee, TEXT("found in the crawl")); break; } }
		if (StateT > T().DiggerHideSeconds && !Nearest(Sight())) SetState(EDigState::Return, TEXT("all clear"));
		break;
	}
	case EDigState::Return:
		if (Step(FVector2D(Home), RunSpeed() * 0.6f, Dt)) { SetState(EDigState::Dig, TEXT("back digging")); break; }
		if (FMath::Fmod(StateT, 0.25f) <= Dt) if (AKnightCharacter* P = Nearest(Sight() * 0.8f)) Alarm(P, 0.f);
		break;
	case EDigState::Throw:
	{
		if (!Alive(K) || !JeebDelve::Underground(K->GetActorLocation()) || FVector::Dist(K->GetActorLocation(), GetActorLocation()) > Sight() * 1.6f)
		{
			K = Nearest(Sight() * 1.6f);
			Target = K;
		}
		if (!K) { LostT += Dt; Speed = 0.f; if (LostT > 4.f) { LostT = 0.f; SetState(EDigState::Return, TEXT("nobody to hit")); } break; }
		LostT = 0.f;
		const FVector2D KP(K->GetActorLocation());
		const float Dk = FVector2D::Distance(Me, KP);
		// (leashed to the warren: never further than Leash from the middle)
		const bool bLeash = B && FVector2D::Distance(Me, B->C) > (D ? D->Leash : 3000.f);
		if (bWinding)
		{
			Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 3000.f);
			Face(KP, Dt);
			if (float(Now() - double(RepWindAt)) >= Windup()) { bWinding = false; Release(K); CoolT = D ? Rand.FRandRange(D->CoolMin, D->CoolMax) : 2.5f; }
			break;
		}
		if (Dk < T().DiggerMinRange && !bLeash)   // too close: scamper back
		{
			FVector2D Away = (Me - KP).GetSafeNormal(); if (Away.IsNearlyZero()) Away = Dir2(Yaw);
			Step(Me + Away * 500.f, RunSpeed(), Dt);
			break;
		}
		if (Dk > Sight() * 1.25f && !bLeash) { Step(KP + (Me - KP).GetSafeNormal() * 900.f, RunSpeed() * 0.7f, Dt); break; }
		Speed = FMath::FInterpConstantTo(Speed, 0.f, Dt, 3000.f);
		Face(KP, Dt);
		CoolT -= Dt;
		if (CoolT <= 0.f) { bWinding = true; RepWindAt = float(Now()); }
		break;
	}
	default: break;
	}
}

void ADigger::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (HasAuthority())
	{
#if !UE_BUILD_SHIPPING
		if (LabRole == 0)   // (lab) runs laps between A and B
		{
			if (Step(LabB, RunSpeed(), Dt)) Swap(LabA, LabB);
			static double LabLog = 0.0; if (Now() > LabLog + 1.0) { LabLog = Now(); UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER lab runner at %.0f %.0f %.0f speed %.0f blocked %.1f"), GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, Speed, BlockedT); }
			RepState = uint8(EDigState::Flee);
		}
		else if (LabRole == 1)   // (lab) throws toward LabB every CoolMin s
		{
			RepState = uint8(EDigState::Throw);
			Face(LabB, Dt);
			if (!bWinding && float(Now() - double(RepWindAt)) > Windup() + 1.6f) { bWinding = true; RepWindAt = float(Now()); }
			if (bWinding && float(Now() - double(RepWindAt)) >= Windup())
			{
				bWinding = false;
				const FVector From = GetActorLocation() + FVector(0.f, 0.f, 125.f);
				const FVector Aim(LabB.X, LabB.Y, Band.IsValid() ? Band->FloorAt(LabB.X, LabB.Y) + 100.f : From.Z);
				const float Tf = FMath::Max(0.2f, FVector::Dist(From, Aim) / T().DiggerRockSpeed);
				RepThrow.From = From; RepThrow.Vel = (Aim - From) / Tf + FVector(0.f, 0.f, 0.5f * Grav * Tf); RepThrow.At = float(Now()); RepThrow.Life = Tf;
			}
		}
		else
#endif
		if (bAwake || IsDown()) TickMind(Dt);
		TickRock();
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
		SendMove();
	}
	else
	{
		// glide toward where the server said, plus its speed since then (its floor height as sent)
		const float Since = FMath::Min(float(GetWorld()->GetTimeSeconds() - MoveAt), 0.25f);
		const float RYaw = RepMove.Yaw / 65535.f * 360.f;
		const FVector2D Want = FVector2D(RepMove.Loc) + FVector2D(FRotator(0.f, RYaw, 0.f).Vector()) * (RepMove.Speed * Since);
		FVector Cur = GetActorLocation();
		FVector2D C2(Cur);
		C2 = FVector2D::Distance(C2, Want) > 600.f ? Want : FMath::Vector2DInterpTo(C2, Want, Dt, 14.f);
		const float Z = FMath::Abs(Cur.Z - RepMove.Loc.Z) > 300.f ? float(RepMove.Loc.Z) : FMath::FInterpTo(float(Cur.Z), float(RepMove.Loc.Z), Dt, 12.f);
		Speed = RepMove.Speed;
		Yaw = FMath::FixedTurn(GetActorRotation().Yaw, RYaw, 900.f * Dt);
		SetActorLocationAndRotation(FVector(C2.X, C2.Y, Z), FRotator(0.f, Yaw, 0.f));
#if !UE_BUILD_SHIPPING
		{ TActorIterator<ADigger> It(GetWorld()); if (It && *It == this) DiggerTestTick(GetWorld(), DeltaSeconds, nullptr); }
#endif
	}
	TickLook(Dt);
}

void ADigger::TickLook(float Dt)
{
	if (!Body) return;
	const EDigState S = StateNow();
	const bool bDead = S == EDigState::Dead;
	if (Body->IsVisible() == bDead) Body->SetVisibility(!bDead, true);
	if (FlyRock)
	{
		// the rock in flight, on this machine's clock against the server's (tumbling)
		const float t = float(Now() - double(RepThrow.At));
		const bool bFly = t >= 0.f && t < RepThrow.Life;
		FlyRock->SetVisibility(bFly);
		if (bFly)
		{
			Spin += Dt * 540.f;
			FlyRock->SetWorldLocationAndRotation(RockAt(RepThrow, t), FRotator(Spin, Spin * 0.6f, 0.f));
		}
	}
	if (bDead) return;
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (looks only: this machine's own camera)
	const bool bNear = !Pc || !Pc->PlayerCameraManager || FVector::DistSquared(Pc->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) < FMath::Square(6000.f);
	Body->SetComponentTickEnabled(bNear);
	if (!bNear) return;
	UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance());
	const bool bLow = S == EDigState::Hide;
	Crouch = FMath::FInterpTo(Crouch, bLow ? 1.f : 0.f, Dt, 8.f);
	Lean = FMath::FInterpTo(Lean, bLow ? 0.f : FMath::Clamp(Speed / 1100.f, 0.f, 1.f) * 4.f, Dt, 8.f);
	const JeebPeople::FModel* M = JeebPeople::Model(TEXT("Goblin"));
	Body->SetWorldRotation(FRotator(-Lean, Yaw, 0.f).Quaternion() * FRotator(0.f, M ? M->Yaw : -90.f, 0.f).Quaternion());
	if (!A) return;
	// the blow: digging on the server's clock (each digger its own beat), or the throw's wind-up and release
	const double Tm = Now();
	const int32 Id = HasAuthority() ? Idx : int32(RepIdx);
	float Blow = 0.f;
	const float SinceWind = float(Tm - double(RepWindAt));
	const float Wu = Windup();
	const bool bThrowing = SinceWind >= 0.f && SinceWind < Wu + WindDown;
	if (bThrowing) Blow = SinceWind < Wu ? SinceWind / Wu : 1.f + (SinceWind - Wu) / WindDown;
	else if (S == EDigState::Dig && Speed < 20.f)
	{
		const float Off = DigPeriod * (0.13f * Id);
		const float Cy = FMath::Fmod(float(FMath::Fmod(Tm + Off, double(DigPeriod))), DigPeriod);
		constexpr float Wind = 0.8f, Strike = 0.45f;
		Blow = Cy < Wind ? Cy / Wind : Cy < Wind + Strike ? 1.f + (Cy - Wind) / Strike : 0.f;
	}
	if (Pick) Pick->SetVisibility(!bThrowing);
	if (HandRock) HandRock->SetVisibility(bThrowing && SinceWind < Wu);
	if (Speed > 20.f) A->Move(Speed, bLow, bLow ? 3.f : 4.5f, 0.f, 330.f);
	else if (bLow) A->Drive(3, 0.f, 0.f);
	else if (S == EDigState::Alert && float(Tm - double(RepShoutAt)) < 1.2f) A->Drive(2, 1.4f, 0.f);
	else A->Drive(0, 1.f, 0.f);
	A->DriveBlow(Speed > 20.f ? 0.f : Blow);
}

// ------------------------------------------------------------------ the world build hook

namespace JeebDiggers
{
	void SpawnBand(UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || CVarDiggers.GetValueOnGameThread() == 0 || !JeebDelve::On()) return;
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("NoDiggers"))) return;   // (tests: Tools/digger_lab.sh cost)
#endif
		World->SpawnActor<ADiggerBand>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
}

// ------------------------------------------------------------------ tests: the online test (Tools/digger_net.sh) and the lab (Tools/digger_lab.sh)
#if !UE_BUILD_SHIPPING
struct FDiggerTest
{
	TWeakObjectPtr<AKnightCharacter> A, B;
	float Clock = 0.f, BAt = 0.f, StageAt = 0.f, LogAt = 0.f;
	int32 Stage = 0, AIng = 0, BIng = 0, AHp0 = 0, BHp0 = 0;
	TWeakObjectPtr<ADigger> KA, KB;
	bool bLab = false;

	static void Put(AKnightCharacter* K, const FVector& P, float FaceYaw)
	{
		K->SetActorLocation(P + FVector(0.f, 0.f, 110.f), false, nullptr, ETeleportType::TeleportPhysics);
		K->SetActorRotation(FRotator(0.f, FaceYaw, 0.f));
		if (APlayerController* PC = Cast<APlayerController>(K->GetController())) { PC->SetControlRotation(FRotator(0.f, FaceYaw, 0.f)); PC->ClientSetRotation(FRotator(0.f, FaceYaw, 0.f)); }
	}

	// each player's machine: every 3 s, the diggers it sees (state, health, throws seen), so the two players' lines can be compared
	void Client(UWorld* W, float Dt)
	{
		static const bool bA = FParse::Param(FCommandLine::Get(), TEXT("DiggerNetA"));
		static const bool bB = FParse::Param(FCommandLine::Get(), TEXT("DiggerNetB"));
		if (!(bA || bB)) return;
		Clock += Dt;
		if (Clock < LogAt + 3.f) return;
		LogAt = Clock;
		FString S; int32 N = 0, Down = 0;
		for (TActorIterator<ADigger> It(W); It; ++It)
		{
			++N; Down += It->IsDown() ? 1 : 0;
			S += FString::Printf(TEXT(" %d:%d/%d/%d"), int32(It->RepIdx), It->RepState, It->Hp ? It->Hp->Cur : -1, FMath::RoundToInt(It->RepThrow.At));
		}
		const APlayerController* PC = W->GetFirstPlayerController();
		const AKnightCharacter* Me = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
		UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERSEE %s t=%.0f: %d diggers, %d down, my health %.0f;%s"), bA ? TEXT("A") : TEXT("B"), Clock, N, Down, Me ? Me->GetHealth() : -1.f, *S);
	}

	void Lab(UWorld* W, ADiggerBand* Band)
	{
		if (bLab || Band->Diggers.Num() < 2) return;
		bLab = true;
		// -DiggerLab: digger 0 runs laps 10 m either way across the warren's middle, digger 1 throws over it from 6 m off
		const FVector2D C = Band->C;
		ADigger* R = Band->Diggers[0].Get(); ADigger* Th = Band->Diggers[1].Get();
		if (!R || !Th) return;
		float Best = -1.f; FVector2D Dir(1.f, 0.f);
		for (int32 a = 0; a < 36; ++a)   // (the longest clear line through the middle)
		{
			const FVector2D D = Dir2(a * 10.f); float L = 0.f;
			for (; L < 1200.f; L += 50.f) if (!Band->Walkable(C.X + D.X * L, C.Y + D.Y * L) || !Band->Walkable(C.X - D.X * L, C.Y - D.Y * L)) break;
			if (L > Best) { Best = L; Dir = D; }
		}
		const float Half = FMath::Min(Best - 100.f, 1000.f);
		R->LabRole = 0; R->LabA = C - Dir * Half; R->LabB = C + Dir * Half;
		R->SetActorLocation(FVector(R->LabA, Band->FloorAt(R->LabA.X, R->LabA.Y)));
		const FVector2D Side(-Dir.Y, Dir.X);
		FVector2D TP = C + Side * 600.f; if (!Band->Walkable(TP.X, TP.Y)) TP = C - Side * 600.f;
		Th->LabRole = 1; Th->LabB = C - Side * 400.f + Dir * 300.f;
		Th->SetActorLocation(FVector(TP, Band->FloorAt(TP.X, TP.Y)));
		UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGER lab: runner %.0f %.0f <-> %.0f %.0f (%.0f m), thrower at %.0f %.0f; eye over the middle %.0f_%.0f_A%.0f"), R->LabA.X, R->LabA.Y, R->LabB.X, R->LabB.Y, 2.f * Half / 100.f, TP.X, TP.Y, C.X, C.Y, Band->FloorZ + 300.f);
	}

	void Server(UWorld* W, ADiggerBand* Band, float Dt)
	{
		Clock += Dt;
		for (TActorIterator<AKnightCharacter> It(W); It; ++It)
		{
			if (!It->GetController() || !It->GetSkills()) continue;
			const bool bIsA = Who(*It).Contains(TEXT("diggerreva"));
			if (!A.IsValid() && bIsA) { A = *It; UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST player A is %s"), *Who(*It)); }
			else if (!B.IsValid() && !bIsA) { B = *It; BAt = Clock; UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST player B is %s"), *Who(*It)); }
		}
		AKnightCharacter* PA = A.Get(); AKnightCharacter* PB = B.Get();
		if (!PA || !PB || Band->Diggers.Num() == 0) return;
		const float Since = Clock - StageAt;
		auto Next = [&](const TCHAR* What) { ++Stage; StageAt = Clock; UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST stage %d: %s"), Stage, What); };
		auto Dg = [&](int32 i) { return Band->Diggers.IsValidIndex(i) ? Band->Diggers[i].Get() : nullptr; };
		auto Pile = [&](AKnightCharacter* K) { int32 n = 0; for (TActorIterator<ALootDrop> It(W); It; ++It) if (FVector::Dist(It->GetActorLocation(), K->GetActorLocation()) < 900.f) { It->TakeAll(K); ++n; } return n; };
		switch (Stage)
		{
		case 0:
		{
			if (Clock < BAt + 45.f) return;   // (the players' own world builds, the Delve's rock with them, take up to a minute)
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s asleep before: band awake %d"), Band->bAwake ? TEXT("FAIL") : TEXT("PASS"), Band->bAwake ? 1 : 0);
			// both players at the warren's edge, 18 m from the middle, apart
			const FVector2D C = Band->C;
			FVector2D Pa = C, Pb = C;
			for (int32 a = 0; a < 36; ++a) { const FVector2D P = C + Dir2(a * 10.f) * (Band->Rmax * 0.8f); if (Band->Walkable(P.X, P.Y)) { Pa = P; break; } }
			for (int32 a = 18; a < 54; ++a) { const FVector2D P = C + Dir2(a * 10.f) * (Band->Rmax * 0.8f); if (Band->Walkable(P.X, P.Y) && FVector2D::Distance(P, Pa) > 900.f) { Pb = P; break; } }
			Put(PA, FVector(Pa, Band->FloorAt(Pa.X, Pa.Y)), YawOf(C - Pa)); Put(PB, FVector(Pb, Band->FloorAt(Pb.X, Pb.Y)), YawOf(C - Pb));
			AHp0 = FMath::RoundToInt(PA->GetHealth()); BHp0 = FMath::RoundToInt(PB->GetHealth());
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST A at %.0f %.0f, B at %.0f %.0f (health %d, %d)"), Pa.X, Pa.Y, Pb.X, Pb.Y, AHp0, BHp0);
			Next(TEXT("players in the warren"));
			return;
		}
		case 1:
		{
			if (Since < 4.f) return;
			int32 Alerted = 0, Shouted = 0;
			for (const TWeakObjectPtr<ADigger>& Wd : Band->Diggers) if (ADigger* D = Wd.Get()) { Alerted += D->StateNow() != EDigState::Dig ? 1 : 0; Shouted += D->RepShoutAt > 0.f ? 1 : 0; }
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s wake: band awake %d, %d of %d diggers alerted, %d shouted"), (Band->bAwake && Alerted > 0 && Shouted > 0) ? TEXT("PASS") : TEXT("FAIL"), Band->bAwake ? 1 : 0, Alerted, Band->Diggers.Num(), Shouted);
			Next(TEXT("throws and runs"));
			return;
		}
		case 2:
		{
			if (Since < 10.f) return;
			int32 Th = 0, Hits = 0, Hid = 0;
			for (const TWeakObjectPtr<ADigger>& Wd : Band->Diggers) if (ADigger* D = Wd.Get()) { Th += D->Thrown; Hits += D->RockHits; Hid += (D->StateNow() == EDigState::Hide || D->StateNow() == EDigState::Flee) ? 1 : 0; }
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s throw: %d rocks thrown, %d hit (A health %d -> %.0f, B %d -> %.0f)"), Th > 0 ? TEXT("PASS") : TEXT("FAIL"), Th, Hits, AHp0, PA->GetHealth(), BHp0, PB->GetHealth());
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s run: %d diggers running or hiding in the crawls"), Hid > 0 ? TEXT("PASS") : TEXT("FAIL"), Hid);
			// A beats one, B another: three blows each (the knight's own damage path: hit boxes off, straight on the health)
			ADigger* Da = nullptr; ADigger* Db = nullptr;
			for (const TWeakObjectPtr<ADigger>& Wd : Band->Diggers) if (ADigger* D = Wd.Get()) if (!D->IsDown()) { if (!Da) Da = D; else if (!Db) { Db = D; break; } }
			KA = Da; KB = Db;
			AIng = PA->GetSkills()->GetIngots(); BIng = PB->GetSkills()->GetIngots();
			if (Da) { Da->bTestHold = true; Put(PA, Da->GetActorLocation() + FVector(120.f, 0.f, 0.f), 180.f); }
			if (Db) { Db->bTestHold = true; Put(PB, Db->GetActorLocation() + FVector(120.f, 0.f, 0.f), 180.f); }
			Next(TEXT("A and B each beat one"));
			return;
		}
		case 3: case 4: case 5:
			if (Since < 1.f) return;
			if (ADigger* D = KA.Get()) if (!D->IsDown()) D->Hp->ApplyDamage(FMath::Max(1, D->Hp->Max / 3 + 1), PA, false);
			if (ADigger* D = KB.Get()) if (!D->IsDown()) D->Hp->ApplyDamage(FMath::Max(1, D->Hp->Max / 3 + 1), PB, false);
			Next(TEXT("a blow each"));
			return;
		case 6:
		{
			if (Since < 1.5f) return;
			const bool bDa = KA.IsValid() && KA->IsDown(), bDb = KB.IsValid() && KB->IsDown();
			const int32 Na = Pile(PA), Nb = Pile(PB);
			const int32 Ga = PA->GetSkills()->GetIngots() - AIng, Gb = PB->GetSkills()->GetIngots() - BIng;
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s kills: A's digger down %d, B's down %d"), (bDa && bDb) ? TEXT("PASS") : TEXT("FAIL"), bDa ? 1 : 0, bDb ? 1 : 0);
			UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s loot: A took %d drops (+%d ingots), B took %d drops (+%d ingots)"), (Na > 0 && Nb > 0 && Ga > 0 && Gb > 0) ? TEXT("PASS") : TEXT("FAIL"), Na, Ga, Nb, Gb);
			Next(TEXT("players leave"));
			// both back up to the surface: the band must sleep
			for (AKnightCharacter* K : { PA, PB }) { const FVector P = K->GetActorLocation(); Put(K, FVector(P.X + 30000.f, P.Y, JeebFoes::Ground(P.X + 30000.f, P.Y)), 0.f); }
			return;
		}
		case 7:
			if (Since < 3.f) return;
			{
				int32 AtWall = 0;
				for (const TWeakObjectPtr<ADigger>& Wd : Band->Diggers) if (ADigger* D = Wd.Get()) AtWall += (D->IsDown() || D->StateNow() == EDigState::Dig) ? 1 : 0;
				UE_LOG(LogJeebDigger, Log, TEXT("JEEBDIGGERTEST %s sleep: band awake %d, %d of %d back at the wall or down"), (!Band->bAwake && AtWall == Band->Diggers.Num()) ? TEXT("PASS") : TEXT("FAIL"), Band->bAwake ? 1 : 0, AtWall, Band->Diggers.Num());
			}
			Next(TEXT("done"));
			return;
		default: return;
		}
	}
};
static FDiggerTest GDigTest;

namespace
{
	void DiggerTestTick(UWorld* W, float Dt, ADiggerBand* Band)
	{
		static const bool bServer = FParse::Param(FCommandLine::Get(), TEXT("DiggerNetTest"));
		if (Band) { if (bServer) GDigTest.Server(W, Band, Dt); if (LabOn()) GDigTest.Lab(W, Band); }
		else GDigTest.Client(W, Dt);
	}
}
#endif
