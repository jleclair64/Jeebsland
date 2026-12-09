#include "PitFight.h"
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "SkillComponent.h"
#include "FastTravel.h"
#include "SteeleCreek.h"
#include "Terrain.h"
#include "TrollGuards.h"
#include "PvpZones.h"
#include "PvpWins.h"
#include "JeebTuning.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

static TWeakObjectPtr<ASteelePit> GPit;

ASteelePit::ASteelePit()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	DoorHinge[0] = DoorHinge[1] = nullptr;
	DoorSolid[0] = DoorSolid[1] = nullptr;
}

void ASteelePit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASteelePit, Phase);
	DOREPLIFETIME(ASteelePit, FighterA);
	DOREPLIFETIME(ASteelePit, FighterB);
	DOREPLIFETIME(ASteelePit, Queue);
	DOREPLIFETIME(ASteelePit, PhaseEnds);
	DOREPLIFETIME(ASteelePit, WagerA);
	DOREPLIFETIME(ASteelePit, WagerB);
	DOREPLIFETIME(ASteelePit, bLockA);
	DOREPLIFETIME(ASteelePit, bLockB);
	DOREPLIFETIME(ASteelePit, Stake);
	DOREPLIFETIME(ASteelePit, Champ);
	DOREPLIFETIME(ASteelePit, ChampWins);
	DOREPLIFETIME(ASteelePit, Result);
}

ASteelePit* ASteelePit::Get(const UWorld* World)
{
	ASteelePit* P = GPit.Get();
	if (P && World && P->GetWorld() == World) return P;
	if (!World) return nullptr;
	// (a client builds a menu world first; the pointer then names the wrong world: look again in this one)
	for (TActorIterator<ASteelePit> It(const_cast<UWorld*>(World)); It; ++It) { GPit = *It; return *It; }
	return nullptr;
}

static bool FindPad(FVector2D& OutC, float& OutZ)
{
	if (!JeebSteele::Enabled()) return false;
	const JeebSteele::FPlot* P = JeebSteele::FindPlot(TEXT("FightPit"));
	if (!P) return false;
	OutC = P->Centre; OutZ = P->Level - (FParse::Param(FCommandLine::Get(), TEXT("NoPitDig")) ? 0.f : JeebSteele::PitDepth);   // (2026-12-08: the ring's floor is dug in, WorldTerrain.cpp PitDig)
	return true;
}

void ASteelePit::Spawn(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return;
	FVector2D Cn; float Zn;
	if (!FindPad(Cn, Zn)) return;
	World->SpawnActor<ASteelePit>(FVector(Cn.X, Cn.Y, Zn), FRotator::ZeroRotator);
}

float ASteelePit::Now() const
{
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GS ? float(GS->GetServerWorldTimeSeconds()) : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
}

float ASteelePit::SecondsLeft() const { return FMath::Max(0.f, PhaseEnds - Now()); }

bool ASteelePit::IsFighter(const AActor* A) const { return A && (A == FighterA || A == FighterB); }
int32 ASteelePit::SlotOf(const AActor* A) const { return !A ? -1 : A == FighterA ? 0 : A == FighterB ? 1 : -1; }

int32 ASteelePit::QueuePos(const AActor* A) const
{
	for (int32 i = 0; i < Queue.Num(); ++i) if (Queue[i] == A) return i + 1;
	return 0;
}

FVector ASteelePit::JoinSpot() const { return FVector(C.X - R - 260.f, C.Y, Z); }
FVector ASteelePit::GateSpot(int32 Slot) const { const float S = Slot == 0 ? -1.f : 1.f; return FVector(C.X, C.Y + S * (R + GateD * 0.5f), Z); }
FVector ASteelePit::OutSpot(int32 Which) const { const float S = Which == 0 ? -1.f : 1.f; return FVector(C.X - R - 420.f, C.Y + S * 700.f, Z); }   // (south of the ring, well clear of the join post)
bool ASteelePit::InRing(const FVector& P, float Pad) const { return FMath::Abs(P.X - C.X) < R + Pad && FMath::Abs(P.Y - C.Y) < R + Pad; }
bool ASteelePit::InGate(const FVector& P, int32 Slot, float Pad) const
{
	const FVector G = GateSpot(Slot);
	return FMath::Abs(P.X - G.X) < GateW * 0.5f + Pad && FMath::Abs(P.Y - G.Y) < GateD * 0.5f + Pad;
}
bool ASteelePit::NearJoin(const AActor* A, float Slack) const
{
	return A && FVector::Dist2D(A->GetActorLocation(), JoinSpot()) < JeebTune::V().JoinReach + Slack && FMath::Abs(A->GetActorLocation().Z - Z) < 400.f;
}

FString ASteelePit::NameOf(const AKnightCharacter* K) const
{
	if (!K) return TEXT("nobody");
	if (const APlayerState* PS = K->GetPlayerState()) if (!PS->GetPlayerName().IsEmpty()) return PS->GetPlayerName();
	return K->GetName();
}

// ------------------------------------------------------------------ the ring (every machine; meshes on players only)
void ASteelePit::BeginPlay()
{
	Super::BeginPlay();
	GPit = this;
	if (!FindPad(C, Z)) { C = FVector2D(GetActorLocation()); Z = GetActorLocation().Z; }
	SetActorLocation(FVector(C.X, C.Y, Z));
	BuildRing();
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT ring at %.0f %.0f %.0f (%s)"), C.X, C.Y, Z, HasAuthority() ? TEXT("server") : TEXT("client"));
}

void ASteelePit::BuildRing()
{
	USceneComponent* Root = GetRootComponent();
	// walls: invisible pawn-only boxes, 4 m tall, so nobody walks or jumps in or out, and every eye outside sees in over the ropes
	auto Wall = [&](const FVector& Mid, const FVector& Ext, USceneComponent* Parent = nullptr) -> UBoxComponent*
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(Parent ? Parent : Root);
		B->SetRelativeLocation(Mid);
		B->SetBoxExtent(Ext);
		B->SetHiddenInGame(true);
		B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		B->SetCollisionObjectType(ECC_WorldStatic);
		B->SetCollisionResponseToAllChannels(ECR_Ignore);
		B->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		B->SetCanEverAffectNavigation(false);
		B->RegisterComponent();
		return B;
	};
	const float H = 200.f, T = 12.f, Seg = (R - GateW * 0.5f) * 0.5f, SegMid = (R + GateW * 0.5f) * 0.5f;
	Wall(FVector(R + T, 0.f, H), FVector(T, R + T, H));
	Wall(FVector(-R - T, 0.f, H), FVector(T, R + T, H));
	for (int32 s = 0; s < 2; ++s)
	{
		const float Sy = s == 0 ? -1.f : 1.f;
		Wall(FVector(SegMid, Sy * (R + T), H), FVector(Seg, T, H));
		Wall(FVector(-SegMid, Sy * (R + T), H), FVector(Seg, T, H));
		// the gate box's sides and back
		Wall(FVector(GateW * 0.5f + T, Sy * (R + GateD * 0.5f), H), FVector(T, GateD * 0.5f + T, H));
		Wall(FVector(-GateW * 0.5f - T, Sy * (R + GateD * 0.5f), H), FVector(T, GateD * 0.5f + T, H));
		Wall(FVector(0.f, Sy * (R + GateD + T), H), FVector(GateW * 0.5f + 2.f * T, T, H));
		// the door: a hinge at the north door post; the panel swings into the ring when the match starts
		USceneComponent* Hinge = NewObject<USceneComponent>(this);
		Hinge->SetupAttachment(Root);
		Hinge->SetRelativeLocation(FVector(GateW * 0.5f, Sy * R, 0.f));
		Hinge->RegisterComponent();
		DoorHinge[s] = Hinge;
		DoorSolid[s] = Wall(FVector(-GateW * 0.5f, 0.f, H), FVector(GateW * 0.5f, T, H), Hinge);
	}

	if (IsNetMode(NM_DedicatedServer)) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
	if (!Cube || !Cyl || !Ball || !ColorMat) { UE_LOG(LogTemp, Warning, TEXT("JEEBPIT missing basic shapes or M_Color")); return; }
	const FLinearColor Earth(0.30f, 0.22f, 0.14f), Wood(0.16f, 0.09f, 0.045f), Plank(0.24f, 0.14f, 0.07f), Rope(0.52f, 0.40f, 0.24f), Bone(0.82f, 0.77f, 0.63f), Socket(0.03f, 0.025f, 0.02f), Red(0.45f, 0.06f, 0.04f);
	TMap<FString, UInstancedStaticMeshComponent*> Sets;
	auto Add = [&](UStaticMesh* M, const FLinearColor& Col, const FTransform& Xf, bool bShadow = true)
	{
		const FString Key = FString::Printf(TEXT("%s|%s|%d"), *M->GetName(), *Col.ToString(), bShadow ? 1 : 0);
		UInstancedStaticMeshComponent*& I = Sets.FindOrAdd(Key);
		if (!I)
		{
			I = NewObject<UInstancedStaticMeshComponent>(this);
			I->SetStaticMesh(M);
			I->SetupAttachment(Root);
			I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			I->SetCastShadow(bShadow);
			if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorMat, this)) { D->SetVectorParameterValue(TEXT("Color"), Col); I->SetMaterial(0, D); }
			I->RegisterComponent();
		}
		I->AddInstance(Xf, false);
	};
	auto Box = [&](const FLinearColor& Col, const FVector& Mid, const FVector& Size, float Yaw = 0.f) { Add(Cube, Col, FTransform(FRotator(0.f, Yaw, 0.f), Mid, Size / 100.f)); };
	auto Rod = [&](UStaticMesh* M, const FLinearColor& Col, const FVector& A, const FVector& B, float Dia, bool bShadow = true)
	{
		const FVector D = B - A;
		Add(M, Col, FTransform(FRotationMatrix::MakeFromZ(D.GetSafeNormal()).Rotator(), (A + B) * 0.5f, FVector(Dia / 100.f, Dia / 100.f, D.Size() / 100.f)), bShadow);
	};
	auto Knob = [&](const FVector& At, float Dia) { Add(Ball, Bone, FTransform(FRotator::ZeroRotator, At, FVector(Dia / 100.f))); };
	auto BoneAt = [&](const FVector& A, const FVector& B, float Dia)   // a long bone: a shaft with two knobs at each end
	{
		Rod(Cyl, Bone, A, B, Dia);
		const FVector Side = FVector::CrossProduct((B - A).GetSafeNormal(), FVector::UpVector).GetSafeNormal() * Dia * 0.45f;
		for (const FVector& E : { A, B }) { Knob(E + Side, Dia * 1.7f); Knob(E - Side, Dia * 1.7f); }
	};

	// (2026-12-08) the ring is dug in: local z 0 is the sunk floor; anything outside the walls stands on the bank (the ground there, in the ring's own z)
	auto Gz = [&](float Lx, float Ly) { return float(JeebTerrain::HeightAt(C.X + Lx, C.Y + Ly)) - Z; };
	// the floor: packed earth, flat on the pad, a hair proud of the ground; the gate floors too
	Box(Earth, FVector(0.f, 0.f, 2.f), FVector(2.f * R + 60.f, 2.f * R + 60.f, 6.f));
	for (int32 s = 0; s < 2; ++s) Box(Earth, FVector(0.f, (s == 0 ? -1.f : 1.f) * (R + GateD * 0.5f + 15.f), 2.f), FVector(GateW + 40.f, GateD + 30.f, 6.f));

	// posts round the ring (corners, the middle of the north and south sides, and the two door posts each side) and three ropes between them
	const float PostH = 165.f;
	TArray<FVector2D> Ring = { {R, -R}, {R, 0.f}, {R, R}, {GateW * 0.5f, R}, {-GateW * 0.5f, R}, {-R, R}, {-R, 0.f}, {-R, -R}, {-GateW * 0.5f, -R}, {GateW * 0.5f, -R} };
	for (const FVector2D& P : Ring) Rod(Cyl, Wood, FVector(P.X, P.Y, -20.f), FVector(P.X, P.Y, PostH), 20.f);
	for (int32 i = 0; i < Ring.Num(); ++i)
	{
		const FVector2D A = Ring[i], B = Ring[(i + 1) % Ring.Num()];
		if (FMath::Abs(A.Y) == R && FMath::Abs(B.Y) == R && FMath::Abs(A.X) == GateW * 0.5f && FMath::Abs(B.X) == GateW * 0.5f) continue;   // (the door's gap)
		for (const float Hh : { 55.f, 100.f, 145.f }) Rod(Cyl, Rope, FVector(A.X, A.Y, Hh), FVector(B.X, B.Y, Hh), 5.f, false);
	}
	// bones outside: a skull on each corner post, crossed bones leaning on every post's outer foot, and a few loose bones along the sides
	FRandomStream Rs(52911);
	for (const FVector2D& P : Ring)
	{
		const FVector2D Out = (FMath::Abs(P.X) == R && FMath::Abs(P.Y) == R) ? P.GetSafeNormal() : (FMath::Abs(P.X) == R ? FVector2D(FMath::Sign(P.X), 0.f) : FVector2D(0.f, FMath::Sign(P.Y)));
		const FVector Base(P.X + Out.X * 30.f, P.Y + Out.Y * 30.f, FMath::Max(0.f, Gz(P.X + Out.X * 30.f, P.Y + Out.Y * 30.f)));
		const FVector Along(-Out.Y, Out.X, 0.f);
		BoneAt(Base + Along * 28.f + FVector(Out.X, Out.Y, 0.f) * 12.f + FVector(0, 0, 4.f), Base - Along * 22.f + FVector(0, 0, 62.f), 5.f);
		BoneAt(Base - Along * 28.f + FVector(Out.X, Out.Y, 0.f) * 12.f + FVector(0, 0, 4.f), Base + Along * 22.f + FVector(0, 0, 62.f), 5.f);
		if (FMath::Abs(P.X) == R && FMath::Abs(P.Y) == R)
		{
			const FVector Top(P.X, P.Y, PostH + 14.f);
			const FVector Face(Out.X, Out.Y, 0.f);
			Add(Ball, Bone, FTransform(FRotator::ZeroRotator, Top, FVector(0.30f, 0.27f, 0.30f)));             // the skull
			Add(Ball, Bone, FTransform(FRotator::ZeroRotator, Top + Face * 9.f - FVector(0, 0, 12.f), FVector(0.18f, 0.18f, 0.12f)));   // the jaw
			const FVector Side = FVector(-Out.Y, Out.X, 0.f);
			for (const float Sd : { -1.f, 1.f }) Add(Ball, Socket, FTransform(FRotator::ZeroRotator, Top + Face * 12.5f + Side * Sd * 6.5f + FVector(0, 0, 1.f), FVector(0.07f)), false);
			// two tusk-like horns
			for (const float Sd : { -1.f, 1.f }) Rod(Cyl, Bone, Top + Side * Sd * 10.f, Top + Side * Sd * 24.f + FVector(0, 0, 18.f) - Face * 4.f, 4.f);
		}
	}
	for (int32 side = 0; side < 2; ++side)   // the north and south sides (the gates hold east and west)
		for (int32 k = 0; k < 5; ++k)
		{
			const float Sx = side == 0 ? 1.f : -1.f;
			const float Y = Rs.FRandRange(-R + 60.f, R - 60.f), Off = Rs.FRandRange(55.f, 120.f), Yaw = Rs.FRandRange(0.f, 360.f), L = Rs.FRandRange(32.f, 52.f);
			const FVector Mid(Sx * (R + Off), Y, 3.f + Gz(Sx * (R + Off), Y));
			const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
			BoneAt(Mid - Dir * L * 0.5f, Mid + Dir * L * 0.5f, Rs.FRandRange(4.f, 6.f));
		}
	// the gate boxes: plank walls 1.1 m tall on posts (a penalty box), a bone pair crossed over the back, a red banner board
	for (int32 s = 0; s < 2; ++s)
	{
		const float Sy = s == 0 ? -1.f : 1.f;
		const float Yi = Sy * R, Yo = Sy * (R + GateD);
		for (const float X : { GateW * 0.5f + 8.f, -GateW * 0.5f - 8.f })
		{
			Box(Plank, FVector(X, (Yi + Yo) * 0.5f, 55.f), FVector(8.f, GateD, 110.f));
			Rod(Cyl, Wood, FVector(X, Yo + Sy * 8.f, -20.f), FVector(X, Yo + Sy * 8.f, 140.f), 18.f);
		}
		Box(Plank, FVector(0.f, Yo + Sy * 8.f, 55.f), FVector(GateW + 16.f, 8.f, 110.f));
		Box(Red, FVector(0.f, Yo + Sy * 14.f, 128.f), FVector(110.f, 4.f, 34.f));
		BoneAt(FVector(-60.f, Yo + Sy * 20.f, 85.f), FVector(60.f, Yo + Sy * 20.f, 150.f), 6.f);
		BoneAt(FVector(60.f, Yo + Sy * 20.f, 85.f), FVector(-60.f, Yo + Sy * 20.f, 150.f), 6.f);
		// the door panel on its hinge (local: it reaches -X from the hinge at the north door post)
		UStaticMeshComponent* Door = NewObject<UStaticMeshComponent>(this);
		Door->SetStaticMesh(Cube);
		Door->SetupAttachment(DoorHinge[s]);
		Door->SetRelativeLocation(FVector(-GateW * 0.5f, 0.f, 58.f));
		Door->SetRelativeScale3D(FVector((GateW - 10.f) / 100.f, 0.07f, 1.05f));
		Door->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(ColorMat, this)) { D->SetVectorParameterValue(TEXT("Color"), Plank); Door->SetMaterial(0, D); }
		Door->RegisterComponent();
	}
	// the join post on the south side: a tall post with a red board and a skull
	const FVector J(-R - 260.f, 0.f, Gz(-R - 260.f, 0.f));
	Rod(Cyl, Wood, J + FVector(0, 0, -20.f), J + FVector(0, 0, 230.f), 22.f);
	Box(Red, J + FVector(-14.f, 0.f, 180.f), FVector(6.f, 110.f, 60.f));
	Add(Ball, Bone, FTransform(FRotator::ZeroRotator, J + FVector(0, 0, 246.f), FVector(0.30f, 0.27f, 0.30f)));
	for (const float Sd : { -1.f, 1.f }) Add(Ball, Socket, FTransform(FRotator::ZeroRotator, J + FVector(-12.5f, Sd * 6.5f, 247.f), FVector(0.07f)), false);
	int32 N = 0; for (const auto& It : Sets) N += It.Value->GetInstanceCount();
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT built: %d pieces in %d sets"), N, Sets.Num());
}

// ------------------------------------------------------------------ the server's side
void ASteelePit::Say(AKnightCharacter* K, const FString& Text, const FColor& Col)
{
	if (K && K->GetSkills()) K->GetSkills()->Say(4.f, Col, Text);
}

void ASteelePit::Heal(AKnightCharacter* K)
{
	if (!K) return;
	K->Health = float(K->MaxHealth);
	K->LastHurtTime = -100.f;
}

void ASteelePit::Place(AKnightCharacter* K, const FVector& At, float Yaw)
{
	if (!K) return;
	if (K->IsMounted()) K->ServerSideDismount();
	if (K->IsOnBroom()) K->EndBroomSrv(TEXT("pit"));
	const FVector Dest(At.X, At.Y, Z + 130.f);
	K->TravelPlaced(Dest, Yaw);
	if (!K->IsLocallyControlled() && K->GetController() && K->GetTravel()) K->GetTravel()->ClientTravelArrived(Dest, Yaw);
}

void ASteelePit::Ask(AKnightCharacter* K, EPitOp Op, int32 Value)
{
	if (!HasAuthority() || !K || !K->GetSkills()) return;
	const int32 Slot = SlotOf(K);
	switch (Op)
	{
	case EPitOp::Join:
	case EPitOp::Leave:
	{
		if (const int32 Q = QueuePos(K)) { Queue.RemoveAt(Q - 1); Say(K, TEXT("You left the pit's queue.")); UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s left the queue"), *NameOf(K)); return; }
		if (Slot >= 0)
		{
			if (PhaseNow() == EPitPhase::Wager || PhaseNow() == EPitPhase::Fight) { Say(K, TEXT("No leaving in the middle of a match.")); return; }
			SetFighter(Slot, nullptr);
			if (Champ == Slot + 1) { Champ = 0; ChampWins = 0; }
			Place(K, OutSpot(Slot), 0.f);
			Say(K, TEXT("You step out of the pit."));
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s left the ring"), *NameOf(K));
			return;
		}
		if (Op == EPitOp::Leave) return;
		if (K->GetHealth() <= 0.f) return;
		if (!NearJoin(K, 150.f)) return;   // (a little slack for lag)
		if (!K->IsTroll() && !K->IsWizard() && JeebTune::V().KnightsMayJoin < 0.5f) { Say(K, TEXT("Skarra won't let a knight fight in the trolls' pit."), FColor(255, 120, 90)); return; }
		Queue.Add(K);
		UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s joined the queue (%d waiting)"), *NameOf(K), Queue.Num());
		Say(K, Queue.Num() == 1 && !(FighterA && FighterB) && PhaseNow() == EPitPhase::Idle ? TEXT("You're up next in the pit.") : FString::Printf(TEXT("You're in the pit's queue: number %d."), Queue.Num()));
		return;
	}
	case EPitOp::Wager:
	case EPitOp::Lock:
	{
		if (Slot < 0 || PhaseNow() != EPitPhase::Wager || LockedOf(Slot)) return;
		const int32 W = FMath::Clamp(Value, 0, K->GetSkills()->GetIngots());
		if (Slot == 0) WagerA = W; else WagerB = W;
		if (Op == EPitOp::Lock)
		{
			if (Slot == 0) bLockA = true; else bLockB = true;
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s locked a wager of %d"), *NameOf(K), W);
			Say(K, FString::Printf(TEXT("Wager locked: %d ingots."), W));
		}
		return;
	}
	}
}

int32 ASteelePit::HurtRule(const AActor* From, const AActor* To) const
{
	const bool bF = IsFighter(From), bT = IsFighter(To);
	if (!bF && !bT) return -1;
	return (bF && bT && From != To && PhaseNow() == EPitPhase::Fight) ? 1 : 0;
}

bool ASteelePit::Knockout(AKnightCharacter* K)
{
	const int32 Slot = SlotOf(K);
	if (!HasAuthority() || Slot < 0) return false;
	if (PhaseNow() != EPitPhase::Fight) { Heal(K); return true; }   // (no dying in the pit between matches either)
	EndMatch(1 - Slot, TEXT("knockout"));
	return true;
}

void ASteelePit::StartWager()
{
	Phase = uint8(EPitPhase::Wager);
	WagerA = WagerB = 0; bLockA = bLockB = false; Stake = 0;
	PhaseEnds = Now() + JeebTune::V().WagerSeconds;
	for (int32 s = 0; s < 2; ++s)
	{
		AKnightCharacter* K = Fighter(s);
		Place(K, GateSpot(s), s == 0 ? 90.f : -90.f);
		Heal(K);
		K->PitPick = 0;
		Say(K, FString::Printf(TEXT("Your gate: %d seconds to choose your wager against %s (wheel to change, E to lock)."), FMath::RoundToInt(JeebTune::V().WagerSeconds), *NameOf(Fighter(1 - s))));
	}
	Result = FString::Printf(TEXT("%s vs %s"), *NameOf(FighterA), *NameOf(FighterB));
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT wager: %s (west) vs %s (east), %.0f s"), *NameOf(FighterA), *NameOf(FighterB), JeebTune::V().WagerSeconds);
}

void ASteelePit::StartFight()
{
	const int32 HaveA = FighterA->GetSkills()->GetIngots(), HaveB = FighterB->GetSkills()->GetIngots();
	Stake = FMath::Max(0, FMath::Min(FMath::Min(WagerA, HaveA), FMath::Min(WagerB, HaveB)));
	if (Stake > 0) { FighterA->GetSkills()->SpendIngots(Stake); FighterB->GetSkills()->SpendIngots(Stake); }
	bLockA = bLockB = true;
	Phase = uint8(EPitPhase::Fight);
	PhaseEnds = Now() + JeebTune::V().FightMaxSeconds;
	for (int32 s = 0; s < 2; ++s) { Heal(Fighter(s)); Say(Fighter(s), Stake > 0 ? FString::Printf(TEXT("FIGHT! You play for %d ingots."), Stake) : FString(TEXT("FIGHT! Nothing wagered: for honour."))); }
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT fight: wagers %d and %d, stake %d each (held %d)"), WagerA, WagerB, Stake, Stake * 2);
}

void ASteelePit::EndMatch(int32 W, const TCHAR* How)
{
	AKnightCharacter* Win = Fighter(W);
	AKnightCharacter* Lose = Fighter(1 - W);
	if (!IsValid(Lose)) Lose = nullptr;
	if (!IsValid(Win)) Win = nullptr;
	if (Win)
	{
		if (Stake > 0) Win->GetSkills()->AddIngots(Stake * 2);
		Heal(Win);
		ChampWins = (Champ == W + 1) ? ChampWins + 1 : 1;
		Champ = uint8(W + 1);
		if (AKnightPlayerController* PC = Cast<AKnightPlayerController>(Win->GetController())) JeebLeaders_RecordPvpWin(PC);
		else UE_LOG(LogTemp, Log, TEXT("JEEBPVP win %s (no player controller)"), *NameOf(Win));
		Say(Win, FString::Printf(TEXT("You win%s! You hold the pit (%d in a row)."), Stake > 0 ? *FString::Printf(TEXT(" %d ingots"), Stake * 2) : TEXT(""), ChampWins), FColor(120, 255, 120));
	}
	if (Lose)
	{
		Heal(Lose);
		Place(Lose, OutSpot(1 - W), 0.f);
		Say(Lose, FString::Printf(TEXT("Knocked out by %s. Your stake is lost, nothing else."), *NameOf(Win)), FColor(255, 140, 110));
	}
	Result = FString::Printf(TEXT("%s beat %s (%s)"), *NameOf(Win), Lose ? *NameOf(Lose) : TEXT("a deserter"), How);
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT result: %s; paid %d"), *Result, Win ? Stake * 2 : 0);
	SetFighter(1 - W, nullptr);
	if (!Win) { SetFighter(W, nullptr); Champ = 0; ChampWins = 0; }
	Phase = uint8(EPitPhase::Over);
	PhaseEnds = Now() + JeebTune::V().OverSeconds;
}

void ASteelePit::Forfeit(int32 Slot, const TCHAR* Why)
{
	UE_LOG(LogTemp, Log, TEXT("JEEBPIT forfeit by slot %d (%s) in phase %d"), Slot, Why, Phase);
	if (PhaseNow() == EPitPhase::Fight) { EndMatch(1 - Slot, Why); return; }
	SetFighter(Slot, nullptr);
	if (Champ == Slot + 1) { Champ = 0; ChampWins = 0; }
	if (PhaseNow() == EPitPhase::Wager)
	{
		Phase = uint8(EPitPhase::Idle);
		WagerA = WagerB = 0; bLockA = bLockB = false;
		if (AKnightCharacter* O = Fighter(1 - Slot)) Say(O, TEXT("Your challenger ran off. Nothing was wagered."));
		Result = TEXT("the challenger ran off");
	}
}

void ASteelePit::ServerThink()
{
	const float T = Now();
	const EPitPhase Ph = PhaseNow();
	// gone (logged out, swapped class): a forfeit
	for (int32 s = 0; s < 2; ++s)
	{
		AKnightCharacter* K = Fighter(s);
		const bool bGone = !IsValid(K) || K->IsActorBeingDestroyed();
		if ((Ph == EPitPhase::Wager || Ph == EPitPhase::Fight) && bGone) { Forfeit(s, TEXT("left the game")); return; }
		if (K && bGone) Forfeit(s, TEXT("left the game"));
	}
	// the queue: only the living, still in Steele Creek
	for (int32 i = Queue.Num() - 1; i >= 0; --i)
	{
		AKnightCharacter* K = Queue[i];
		if (!IsValid(K) || K->IsActorBeingDestroyed()) { Queue.RemoveAt(i); continue; }
		if (!JeebTrollGuards::InTown(FVector2D(K->GetActorLocation()), JeebTune::V().QueueTownMargin))
		{
			Queue.RemoveAt(i);
			Say(K, TEXT("You left Steele Creek: you're out of the pit's queue."));
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s left town: dropped from the queue"), *NameOf(K));
		}
	}
	// fighters stay where they belong; nobody else stands inside
	for (int32 s = 0; s < 2; ++s)
		if (AKnightCharacter* K = Fighter(s))
		{
			const FVector P = K->GetActorLocation();
			if (PhaseNow() == EPitPhase::Wager) { if (!InGate(P, s, 60.f)) Place(K, GateSpot(s), s == 0 ? 90.f : -90.f); }
			else if (!InArena(P, 60.f) || FMath::Abs(P.Z - Z) > 600.f) Place(K, FVector(C.X, C.Y + (s == 0 ? -250.f : 250.f), Z), s == 0 ? 90.f : -90.f);
		}
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* K = *It;
		if (IsFighter(K) || K->GetHealth() <= 0.f) continue;
		if (InArena(K->GetActorLocation(), -10.f) && FMath::Abs(K->GetActorLocation().Z - Z) < 600.f) { Place(K, OutSpot(K->GetActorLocation().Y < C.Y ? 0 : 1), 0.f); Say(K, TEXT("Only the fighters stand in the pit.")); }
	}
	switch (PhaseNow())
	{
	case EPitPhase::Over:
		if (T >= PhaseEnds) Phase = uint8(EPitPhase::Idle);
		break;
	case EPitPhase::Idle:
	{
		auto Pop = [&]() -> AKnightCharacter* { return Queue.Num() ? Queue[0] : nullptr; };
		if (!FighterA && !FighterB && Pop())
		{
			AKnightCharacter* K = Pop(); Queue.RemoveAt(0);
			FighterA = K;
			Place(K, FVector(C.X, C.Y - 250.f, Z), 90.f);
			Say(K, TEXT("You're in the pit. Waiting for a challenger (E leaves)."));
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s enters the empty ring"), *NameOf(K));
		}
		if ((FighterA != nullptr) != (FighterB != nullptr) && Pop())
		{
			AKnightCharacter* K = Pop(); Queue.RemoveAt(0);
			SetFighter(FighterA ? 1 : 0, K);
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT %s enters the %s gate"), *NameOf(K), FighterA == K ? TEXT("west") : TEXT("east"));
			StartWager();
		}
		break;
	}
	case EPitPhase::Wager:
		if ((bLockA && bLockB) || T >= PhaseEnds) StartFight();
		break;
	case EPitPhase::Fight:
		if (T >= PhaseEnds)
		{
			// a draw: both stakes go back; the champion (or the west fighter) keeps the ring, the challenger steps out
			for (int32 s = 0; s < 2; ++s) if (Stake > 0) Fighter(s)->GetSkills()->AddIngots(Stake);
			const int32 Keep = Champ > 0 ? Champ - 1 : 0;
			AKnightCharacter* Out = Fighter(1 - Keep);
			Heal(Fighter(Keep)); Heal(Out);
			Place(Out, OutSpot(1 - Keep), 0.f);
			SetFighter(1 - Keep, nullptr);
			Result = TEXT("a draw: stakes returned");
			UE_LOG(LogTemp, Log, TEXT("JEEBPIT draw after %.0f s"), JeebTune::V().FightMaxSeconds);
			Phase = uint8(EPitPhase::Over);
			PhaseEnds = T + JeebTune::V().OverSeconds;
		}
		break;
	}
}

void ASteelePit::Tick(float Dt)
{
	Super::Tick(Dt);
	// the doors (every machine): shut while the fighters choose, open otherwise
	const float Want = PhaseNow() == EPitPhase::Wager ? 0.f : 1.f;
	if (DoorOpen != Want)
	{
		DoorOpen = FMath::FInterpConstantTo(DoorOpen, Want, Dt, 1.2f);
		for (int32 s = 0; s < 2; ++s)
			if (DoorHinge[s])
			{
				DoorHinge[s]->SetRelativeRotation(FRotator(0.f, (s == 0 ? 1.f : -1.f) * 100.f * DoorOpen, 0.f));   // (swings into the ring)
				if (DoorSolid[s]) DoorSolid[s]->SetCollisionEnabled(DoorOpen < 0.5f ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			}
	}
	if (HasAuthority())
	{
		Think -= Dt;
		if (Think <= 0.f) { Think = 0.2f; ServerThink(); }
	}
#if !UE_BUILD_SHIPPING
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("PitTest"));
	if (bTest) { if (HasAuthority()) TickTest(Dt); else TickClientTest(Dt); }
#endif
}

// ------------------------------------------------------------------ the player's machine
namespace JeebPit
{
	bool LocalWagering(const AKnightCharacter* K)
	{
		const ASteelePit* P = K ? ASteelePit::Get(K->GetWorld()) : nullptr;
		const int32 S = P ? P->SlotOf(K) : -1;
		return S >= 0 && P->PhaseNow() == EPitPhase::Wager && !P->LockedOf(S);
	}
	bool LocalUseE(AKnightCharacter* K)
	{
		ASteelePit* P = K ? ASteelePit::Get(K->GetWorld()) : nullptr;
		if (!P) return false;
		const int32 S = P->SlotOf(K);
		if (S >= 0)
		{
			if (P->PhaseNow() == EPitPhase::Wager) { if (!P->LockedOf(S)) K->ServerPit(uint8(EPitOp::Lock), K->PitPick); return true; }
			if (P->PhaseNow() == EPitPhase::Idle || P->PhaseNow() == EPitPhase::Over) { K->ServerPit(uint8(EPitOp::Leave), 0); return true; }
			return false;
		}
		if (P->NearJoin(K)) { K->ServerPit(uint8(EPitOp::Join), 0); return true; }
		return false;
	}
	bool Prompt(const AKnightCharacter* K, FString& Out)
	{
		const ASteelePit* P = K ? ASteelePit::Get(K->GetWorld()) : nullptr;
		if (!P || P->SlotOf(K) >= 0 || !P->NearJoin(K)) return false;
		Out = P->QueuePos(K) ? TEXT("Press E to leave the pit's queue") : TEXT("Press E to join the pit's queue");
		return true;
	}
}

void AKnightCharacter::ServerPit_Implementation(uint8 Op, int32 Value)
{
	if (Op > uint8(EPitOp::Lock)) return;
	if (ASteelePit* P = ASteelePit::Get(GetWorld())) P->Ask(this, EPitOp(Op), Value);
}

// ------------------------------------------------------------------ -PitTest (Tools/pit_net.sh): a server, a troll and a wizard
#if !UE_BUILD_SHIPPING
#include "KnightGameMode.h"
void ASteelePit::Check(bool bOk, const FString& What) { UE_LOG(LogTemp, Log, TEXT("JEEBPITTEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); }

void ASteelePit::TickTest(float Dt)
{
	TestT += Dt;
	if (TestStage == 0)
	{
		TArray<AKnightCharacter*> Real;
		for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (It->GetController() && It->GetSkills()) Real.Add(*It);
		if (Real.Num() >= 1 && !TestA.IsValid()) { TestA = Real[0]; TestFirstAt = TestT; }
		if (Real.Num() >= 2 && !bDummyB) TestB = Real[0] == TestA.Get() ? Real[1] : Real[0];
		else if (TestA.IsValid() && !TestB.IsValid() && TestT - TestFirstAt > 45.f)
		{
			// (the second player's machine is slow to log in on a busy PC: a server-side wizard stands in; the first player still drives the client side)
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			TestB = GetWorld()->SpawnActor<AKnightCharacter>(AWizardCharacter::StaticClass(), FVector(JoinSpot().X - 300.f, JoinSpot().Y + 900.f, Z + 130.f), FRotator::ZeroRotator, SP);
			bDummyB = TestB.IsValid();
			UE_LOG(LogTemp, Log, TEXT("JEEBPITTEST only one player logged in: a server-side wizard stands in as the second fighter"));
		}
	}
	AKnightCharacter* Tr = TestA.Get(); AKnightCharacter* Wz = TestB.Get();
	static float DbgAt = 0.f;
	if (TestT > DbgAt + 10.f) { DbgAt = TestT; FString L; for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) L += FString::Printf(TEXT(" [%s ctrl %d troll %d wiz %d]"), *It->GetName(), It->GetController() != nullptr, It->IsTroll(), It->IsWizard()); UE_LOG(LogTemp, Log, TEXT("JEEBPITTEST clock %.0f stage %d:%s"), TestT, TestStage, *L); }
	AKnightCharacter* D = TestDummy.Get();
	const float Since = TestT - StageAt;
	auto Next = [&](const TCHAR* What) { ++TestStage; StageAt = TestT; UE_LOG(LogTemp, Log, TEXT("JEEBPITTEST stage %d: %s"), TestStage, What); };
	auto Put = [&](AKnightCharacter* K, const FVector& At) { K->SetActorLocation(FVector(At.X, At.Y, Z + 130.f), false, nullptr, ETeleportType::TeleportPhysics); };
	if (TestStage > 0 && TestStage < 7 && (!Tr || (!Wz && TestStage < 4))) { Check(false, TEXT("a player went missing")); TestStage = 99; return; }
	switch (TestStage)
	{
	case 0:
		if (!Tr || !Wz) return;
		if (StageAt <= 0.f) { StageAt = TestT; return; }
		if (Since < 12.f) return;
		Put(Tr, JoinSpot() + FVector(0, -80.f, 0)); Put(Wz, JoinSpot() + FVector(-300.f, 900.f, 0));   // (the wizard steps up 4 s later, so the order is fixed)
		TestIngA = Tr->GetSkills()->GetIngots(); TestIngB = Wz->GetSkills()->GetIngots();
		Next(TEXT("troll and wizard at the join post (their machines press E)"));
		return;
	case 1:
		if (Since > 4.f && Since < 4.5f && !NearJoin(Wz)) Put(Wz, JoinSpot() + FVector(0, 80.f, 0));
		if (bDummyB && Since > 6.f && NearJoin(Wz) && !QueuePos(Wz) && SlotOf(Wz) < 0) Ask(Wz, EPitOp::Join, 0);
		if (FighterA && FighterB && PhaseNow() == EPitPhase::Wager)
		{
			Check(FighterA == Tr && FighterB == Wz, FString::Printf(TEXT("join: the first to join (%s) holds the west side, the second (%s) is called to the east gate"), *NameOf(FighterA), *NameOf(FighterB)));
			Check(InGate(Tr->GetActorLocation(), 0, 60.f) && InGate(Wz->GetActorLocation(), 1, 60.f), TEXT("both fighters stand in their gates for the wager"));
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			D = GetWorld()->SpawnActor<AKnightCharacter>(AWizardCharacter::StaticClass(), FVector(JoinSpot().X, JoinSpot().Y + 150.f, Z + 130.f), FRotator::ZeroRotator, SP);
			TestDummy = D;
			if (D) Ask(D, EPitOp::Join, 0);
			Check(D && QueuePos(D) == 1 && QueueLen() == 1, TEXT("queue: a third player joining while the pit is taken waits as number 1"));
			Next(TEXT("wager running"));
		}
		else if (Since > 40.f) { Check(false, FString::Printf(TEXT("join: fighters %s / %s phase %d"), *NameOf(FighterA), *NameOf(FighterB), Phase)); TestStage = 99; }
		return;
	case 2:
		if (bDummyB && PhaseNow() == EPitPhase::Wager && !LockedOf(1)) Ask(Wz, EPitOp::Lock, 35);
		if (PhaseNow() == EPitPhase::Fight)
		{
			Check(Stake > 0 && Stake == FMath::Min(WagerA, WagerB) && WagerA != WagerB, FString::Printf(TEXT("wager: west %d, east %d, stake %d (the lower)"), WagerA, WagerB, Stake));
			Check(Tr->GetSkills()->GetIngots() == TestIngA - Stake && Wz->GetSkills()->GetIngots() == TestIngB - Stake, FString::Printf(TEXT("stake taken from both: troll %d -> %d, wizard %d -> %d"), TestIngA, Tr->GetSkills()->GetIngots(), TestIngB, Wz->GetSkills()->GetIngots()));
			Check(Since < 10.f, FString::Printf(TEXT("both locked early: the fight started %.1f s into the stage"), Since));
			Check(JeebPvp::MayHurt(Tr, Wz) && !JeebPvp::MayHurt(D, Tr) && !JeebPvp::MayHurt(Tr, D), TEXT("fighters may hurt each other; a spectator can't hurt in or be hurt"));
			const float H0 = Tr->GetHealth();
			if (D) Tr->Hurt(30, D);
			Check(Tr->GetHealth() == H0, TEXT("a spectator's blow on a fighter does nothing"));
			Next(TEXT("the troll beats the wizard"));
		}
		else if (Since > 40.f) { Check(false, TEXT("fight never started")); TestStage = 99; }
		return;
	case 3:
		if (Since < 1.f) return;
		for (int32 i = 0; i < 30 && SlotOf(Wz) >= 0; ++i) Wz->Hurt(25, Tr);
		Next(TEXT("knockout given"));
		return;
	case 4:
		if (Since < 1.5f) return;
		Check(SlotOf(Wz) < 0 && Wz->GetHealth() > 0.f && FVector::Dist2D(Wz->GetActorLocation(), Centre()) < 2500.f && !InArena(Wz->GetActorLocation()), FString::Printf(TEXT("knockout, not death: the wizard is out of the ring beside it (%.0f m away), health %.0f"), FVector::Dist2D(Wz->GetActorLocation(), Centre()) / 100.f, Wz->GetHealth()));
		Check(Tr->GetSkills()->GetIngots() == TestIngA + Stake && Wz->GetSkills()->GetIngots() == TestIngB - Stake, FString::Printf(TEXT("payout: winner %d (+stake net), loser %d (-stake)"), Tr->GetSkills()->GetIngots(), Wz->GetSkills()->GetIngots()));
		Check(SlotOf(Tr) == 0 && Champ == 1 && ChampWins == 1, TEXT("the winner stays as champion"));
		TestIngA = Tr->GetSkills()->GetIngots();
		Next(TEXT("waiting for the next fighter"));
		return;
	case 5:
		if (PhaseNow() == EPitPhase::Wager && D && FighterB == D)
		{
			Check(FighterA == Tr && InGate(D->GetActorLocation(), 1, 60.f), TEXT("next fighter: the queue's first enters the opposite (east) gate against the champion"));
			Ask(D, EPitOp::Wager, 40);   // (chosen, never locked: the 30 s run out)
			Put(Wz, JoinSpot());
			if (bDummyB) Ask(Wz, EPitOp::Join, 0);
			TestWagerT0 = TestT;
			Next(TEXT("dummy wagers 40 without locking; wizard back at the join post"));
		}
		else if (Since > 20.f) { Check(false, TEXT("the next fighter never came in")); TestStage = 99; }
		return;
	case 6:
		if (Since < 4.f) return;
		Check(QueuePos(Wz) == 1, FString::Printf(TEXT("the wizard rejoined the queue while a wager runs (position %d)"), QueuePos(Wz)));
		Put(Wz, FVector(C.X, C.Y + 15000.f, Z));
		Next(TEXT("wizard walks out of Steele Creek"));
		return;
	case 7:
		if (Since < 2.f) return;
		Check(QueuePos(Wz) == 0, TEXT("leaving Steele Creek drops you from the queue"));
		Next(TEXT("waiting for the wager to time out"));
		return;
	case 8:
		if (PhaseNow() == EPitPhase::Fight)
		{
			const float Took = TestT - TestWagerT0;
			Check(Stake == 40, FString::Printf(TEXT("timed out wager: champion %d locked, challenger %d unlocked at the bell, stake %d"), WagerA, WagerB, Stake));
			Check(Took >= JeebTune::V().WagerSeconds - 2.5f && Took <= JeebTune::V().WagerSeconds + 2.f, FString::Printf(TEXT("an unlocked wager waits the full %.0f s (%.1f s)"), JeebTune::V().WagerSeconds, Took));
			if (D) D->Destroy();
			Next(TEXT("the challenger logs out mid-fight"));
		}
		else if (Since > 45.f) { Check(false, TEXT("timed-out wager never started the fight")); TestStage = 99; }
		return;
	case 9:
		if (Since < 1.5f) return;
		Check(SlotOf(Tr) == 0 && Champ == 1 && ChampWins == 2 && Tr->GetSkills()->GetIngots() == TestIngA + 40, FString::Printf(TEXT("disconnect forfeits: the champion wins the pot (ingots %d, %d wins in a row)"), Tr->GetSkills()->GetIngots(), ChampWins));
		Next(TEXT("done"));
		return;
	default: return;
	}
}

void ASteelePit::TickClientTest(float Dt)
{
	TestT += Dt;
	AKnightCharacter* K = nullptr;
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (It->IsLocallyControlled()) { K = *It; break; }
	if (!K) return;
	if (!NearJoin(K)) bClientAsked = false;
	else if (!bClientAsked && !QueuePos(K) && SlotOf(K) < 0) { bClientAsked = true; FString Pr; JeebPit::Prompt(K, Pr); UE_LOG(LogTemp, Log, TEXT("JEEBPITSEE prompt '%s', pressing E"), *Pr); JeebPit::LocalUseE(K); }
	const int32 S = SlotOf(K);
	if (S >= 0 && PhaseNow() == EPitPhase::Wager && !LockedOf(S))
	{
		if (ClientSent < 0) { K->PitPick = K->IsWizard() ? 30 : 50; K->ServerPit(uint8(EPitOp::Wager), K->PitPick); ClientSent = 0; StageAt = TestT; }
		else if (TestT - StageAt > 2.f && ClientSent == 0) { ClientSent = 1; UE_LOG(LogTemp, Log, TEXT("JEEBPITSEE wagering %d, locking (wheel blocked: %d)"), K->PitPick, JeebPit::LocalWagering(K)); JeebPit::LocalUseE(K); }
	}
	if (PhaseNow() != EPitPhase::Wager) ClientSent = -1;
	static float LogAt = 0.f;
	if (TestT > LogAt + 3.f)
	{
		LogAt = TestT;
		UE_LOG(LogTemp, Log, TEXT("JEEBPITSEE phase %d left %.0f slot %d queue %d/%d stake %d wagers %d/%d locks %d/%d champ %d wins %d ingots %d health %.0f result '%s' doors %.2f"),
			Phase, SecondsLeft(), S, QueuePos(K), QueueLen(), Stake, WagerA, WagerB, bLockA, bLockB, Champ, ChampWins, K->GetSkills() ? K->GetSkills()->GetIngots() : -1, K->GetHealth(), *Result, DoorOpen);
	}
}
#else
void ASteelePit::TickTest(float) {}
void ASteelePit::TickClientTest(float) {}
#endif
