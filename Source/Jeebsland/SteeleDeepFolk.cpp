#include "SteeleDeep.h"
#include "SteeleDeepInternal.h"
#include "NpcBody.h"
#include "JeebProps.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"

// The Delve's peaceful workers (SteeleDeep.h ADelveMiner). The troll miners are Steele Creek's troll warrior body (People.csv TrollWarrior)
// holding the shop pickaxe in the right hand, swung with the troll guards' overhead blow (NpcBody.h JeebPeople::GuardBlow) laid over the idle
// clip: a wind-up, the blow into the seam and a rest, about every 2.6 s. Goblins are Silver Point's goblin body, talking over their tallies.

namespace
{
	TAutoConsoleVariable<float> CVarMinerSwing(TEXT("jeeb.Delve.MinerSwing"), 2.6f, TEXT("The Delve (looks): seconds between a troll miner's pickaxe blows (each miner a little different)."));
	TAutoConsoleVariable<float> CVarMinerFar(TEXT("jeeb.Delve.MinerFar"), 6000.f, TEXT("The Delve (looks): the miners stop animating past this distance from the camera (cm)."));
}

ADelveMiner::ADelveMiner()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ADelveMiner::Setup(const JeebDelve::FMiner& InMiner, int32 InIdx)
{
	Miner = InMiner; Idx = InIdx;
	SetActorLocationAndRotation(Miner.At, FRotator(0.f, Miner.Yaw, 0.f));
	Period = CVarMinerSwing.GetValueOnGameThread() * (0.88f + 0.24f * JeebDelve::Detail::Hash01(Idx * 31 + 7));
	Offset = Period * JeebDelve::Detail::Hash01(Idx * 17 + 3);
	if (!JeebPeople::Enabled()) return;
	const TCHAR* ModelName = Miner.Kind == 1 ? TEXT("Goblin") : TEXT("TrollWarrior");
	const JeebPeople::FModel* M = JeebPeople::Model(ModelName);
	if (!M || !M->Mesh) { UE_LOG(LogTemp, Warning, TEXT("JEEBDELVE no %s body for miner %d"), ModelName, Idx); return; }
	USkeletalMeshComponent* S = NewObject<USkeletalMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetRelativeRotation(FRotator(0.f, M->Yaw, 0.f));
	S->SetSkeletalMesh(M->Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetGenerateOverlapEvents(false);
	S->SetCanEverAffectNavigation(false);
	S->bEnableUpdateRateOptimizations = true;
	S->LDMaxDrawDistance = 7000.f; S->CachedMaxDrawDistance = 7000.f;
	S->SetLightingChannels(false, true, false);
	S->SetAnimInstanceClass(UNpcAnimInstance::StaticClass());
	S->RegisterComponent();
	if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) A->SetClips(M->Clips[0], M->Clips[1], M->Clips[2], Idx * 0.37f);
	if (Miner.Kind == 0)
	{
		// (the pickaxe as the guard's club: built round its grip, head along -Z, on the right hand with the turn that lays it on the animator's line)
		const FReferenceSkeleton& RS = M->Mesh->GetRefSkeleton();
		const int32 HB = RS.FindBoneIndex(TEXT("RightHand"));
		if (HB != INDEX_NONE)
			if (UStaticMesh* PM = JeebProps::MeshFor(JeebItems::K_Pickaxe))
			{
				FQuat HandRef = FQuat::Identity;
				for (int32 b = HB; b != INDEX_NONE; b = RS.GetParentIndex(b)) HandRef = RS.GetRefBonePose()[b].GetRotation() * HandRef;
				if (UNpcAnimInstance* A = Cast<UNpcAnimInstance>(S->GetAnimInstance())) A->SetClub(FVector(-0.25f, 0.18f, 0.95f), HandRef);
				Pick = JeebProps::MakeStatic(this, S, PM);
				if (Pick)
				{
					Pick->AttachToComponent(S, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("RightHand"));
					Pick->SetRelativeRotation(FQuat::FindBetweenNormals(FVector(0.f, 0.f, -1.f), HandRef.Inverse().RotateVector(FVector::UpVector)));
					Pick->SetRelativeScale3D(FVector(1.35f));   // (a troll's pick: the knight's, a size up)
					Pick->SetLightingChannels(false, true, false);
				}
			}
	}
	S->SetRelativeScale3D(FVector(Miner.Kind == 1 ? 0.95f : 1.f));
	Body = S;
}

void ADelveMiner::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Body) return;
	const APlayerController* Pc = GetWorld()->GetFirstPlayerController();   // (looks only: this machine's own camera)
	const bool bNear = Pc && Pc->PlayerCameraManager && FVector::DistSquared(Pc->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) < FMath::Square(CVarMinerFar.GetValueOnGameThread());
	Body->SetComponentTickEnabled(bNear);
	if (!bNear) return;
	UNpcAnimInstance* A = Cast<UNpcAnimInstance>(Body->GetAnimInstance());
	if (!A) return;
	if (Miner.Kind == 1) { A->Drive(2, 1.f, 0.f); return; }   // (the goblins talk over their tallies)
	if (Miner.Kind == 2) { A->Drive(0, 1.f, 0.f); return; }
	const double Now = GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const float C = FMath::Fmod(float(FMath::Fmod(Now + Offset, double(Period))), Period);
	constexpr float Wind = 0.9f, Strike = 0.5f;
	const float Blow = C < Wind ? C / Wind : C < Wind + Strike ? 1.f + (C - Wind) / Strike : 0.f;
	A->Drive(0, 1.f, 0.f);
	A->DriveBlow(Blow);
}
