// The wizard's flying broom (2026-11-22, owner: "a flying broom for the wizard ... as fast as the horse ... flies up to 80 m above the ground,
// drains magic while flying ... T calls the broom ... when magic runs out it slows to a halt, then drifts straight down").
//
// ONLINE: the server owns the ride. T on the player's machine asks (ServerToggleBroom); the server checks he is a wizard with a broom in his pack
// and magic to spare, then sets bOnBroom (replicated to everyone) and puts his movement into flight; the owner's machine and everyone else's
// follow from OnRep_Broom. The flight itself is UKnightMovement::PhysFlying below, run inside each saved move on both the owner's machine and
// the server, so they agree: WASD steers on the level, Space (bWantsRise) climbs, Ctrl (bWantsLetGo) sinks, never above BroomCeiling metres over
// the ground. The server drains the magic bar (Brooms.csv Drain); see below.
// (2026-12-02, owner: at 0 the broom vanishes and he falls with normal fall damage; idle he hovers with a small bob; no horses or brooms indoors or in caves.)
// Also here: the bar's size by Magic level (MagicCap), the per-item spell costs and the flying cost (SpellCostMul), and the orb guard's drain.
#include "KnightCharacter.h"
#include "KnightMovement.h"
#include "Broom.h"
#include "HouseInterior.h"
#include "Camera/CameraActor.h"
#include "Inventory.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "QuestPeople.h"
#include "Npc.h"
#include "Messages.h"
#include "Terrain.h"
#include "Caves.h"
#include "OakHill.h"
#include "SteeleCreek.h"
#include "SilverPoint.h"
#include "RoadHouses.h"
#include "Horse.h"
#include "DeepCaves.h"
#include "UnrealClient.h"
#include "JeebTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"

static TAutoConsoleVariable<float> CVarBroomFwd(TEXT("jeeb.Broom.Forward"), 6.f, TEXT("The broom under the wizard: cm forward of his hips (looks only)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBroomPitch(TEXT("jeeb.Broom.Pitch"), 6.f, TEXT("The broom under the wizard: degrees its tip is raised (looks only)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarBroomScale(TEXT("jeeb.Broom.Scale"), 1.f, TEXT("The broom under the wizard: its size (looks only; the model is 175 cm long)."), ECVF_Default);

// ---------------------------------------------------------------- the magic bar, costs and the orb's drain
float AKnightCharacter::MagicCap() const
{
	const auto& T = JeebTune::V();
	const int32 Level = Skills ? Skills->GetLevel(ESkillType::Magic) : 1;
	return FMath::Max(1.f, T.MagicMax + T.MagicPerLevel * (USkillComponent::PowerLevel(Level) - 1.f));
}

float AKnightCharacter::SpellCostMul(int32 Kind, int32 Tier) const
{
	const TCHAR* Item = Kind == JeebItems::K_Wand ? TEXT("Wand") : Kind == JeebItems::K_Staff ? TEXT("Staff") : nullptr;
	float Mul = Item ? JeebBroom::CastMul(Item, Tier) : 1.f;
	if (bOnBroom) Mul *= FMath::Max(0.f, JeebTune::V().BroomSpellCostMul);
	return Mul;
}

float AKnightCharacter::WizardGuardDrain() const
{
	const int32 Off = Skills ? Skills->Worn[JeebItems::K_Book] : 0;
	const int32 Style = Off ? JeebItems::StyleOf(Off) : JeebItems::WO_Book;
	const TCHAR* Item = Style == JeebItems::WO_Ball ? TEXT("Ball") : Style == JeebItems::WO_Pipe ? TEXT("Pipe") : TEXT("Book");
	return JeebBroom::GuardDrain(Item, Off ? JeebItems::TierOf(Off) : JeebItems::T_Tin);
}

// ---------------------------------------------------------------- the stall
bool AKnightCharacter::NearBroomStall() const
{
	return FVector::Dist2D(GetActorLocation(), JeebBroom::StallSpot()) < JeebBroom::StallReach && FMath::Abs(GetActorLocation().Z - JeebBroom::StallSpot().Z) < 400.f;
}

void AKnightCharacter::OpenBroomShop()
{
	OpenShop();
	bBroomShop = bShopOpen;
}

// ---------------------------------------------------------------- calling and leaving the broom
int32 AKnightCharacter::BestBroomRow() const
{
	if (!Skills) return -1;
	int32 Best = -1;
	for (int32 b = 0; b < JeebBroom::NumBrooms(); ++b)
		if (Skills->CountItem(JeebItems::BroomId(b)) > 0 && (Best < 0 || JeebBroom::Row(b).SpeedMul >= JeebBroom::Row(Best).SpeedMul)) Best = b;
	return Best;
}

void AKnightCharacter::ToggleBroom()
{
	if (!bIsWizard || IsUIOpen()) return;
	if (!bOnBroom && BestBroomRow() < 0)
	{
		JeebMsg::Post(3.5f, FColor::Yellow, TEXT("You have no broom. Hazel Fernwick in Oak Hill makes them, and Silver Point's stall sells them."));
		return;
	}
	ServerToggleBroom();
}

void AKnightCharacter::ServerToggleBroom_Implementation()
{
	if (!bIsWizard || !Skills) return;
	const auto& T = JeebTune::V();
	const float Above = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y);
	if (bOnBroom)
	{
		if (Above <= T.BroomStepOff * 100.f || GetCharacterMovement()->IsMovingOnGround()) EndBroomSrv(TEXT("stepped off"));
		else Skills->Say(2.5f, FColor::Yellow, FString::Printf(TEXT("Fly lower to step off (within %.0f m of the ground)."), T.BroomStepOff));
		return;
	}
	const int32 Row = BestBroomRow();
	if (Row < 0) { Skills->Say(3.f, FColor::Yellow, TEXT("You have no broom.")); return; }
	UKnightMovement* KM = KnightMove();
	if (bMounted || bSitting || bClimbing || InClimbMove() || bKnockedDown || Health <= 0.f || (KM && KM->InWater())) { Skills->Say(2.5f, FColor::Yellow, TEXT("You can't call your broom now.")); return; }
	if (Magic < T.BroomMinMagic) { Skills->Say(2.5f, FColor::Yellow, TEXT("Not enough magic to fly. Let it fill a little.")); return; }
	const TCHAR* Inside = nullptr;
	if (IsIndoorsOrCave(Inside)) { Skills->Say(2.5f, FColor::Yellow, FString::Printf(TEXT("No brooms %s."), Inside)); return; }   // (2026-12-02, owner)
	StartBroomSrv(Row);
}

void AKnightCharacter::StartBroomSrv(int32 Row)
{
	bOnBroom = true;
	bBroomEmpty = false;
	BroomRow = uint8(FMath::Clamp(Row, 0, 255));
	MagicUsedAt = GetWorld()->GetTimeSeconds();
	ApplyBroomMovement();
	UpdateBroomModel();
	GetCharacterMovement()->Velocity.Z = 650.f;   // (a hop up as he takes off: the broom sinks on its own now, so Space must follow)
	ForceNetUpdate();
	if (Skills) Skills->Say(3.f, FColor(190, 140, 255), FString::Printf(TEXT("%s. Space climbs, Ctrl sinks, T near the ground steps off."), *JeebItems::ItemName(JeebItems::BroomId(Row))));
	UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s takes off on %s at %s, magic %.0f of %.0f"), *GetName(), *JeebItems::ItemName(JeebItems::BroomId(Row)), *GetActorLocation().ToCompactString(), Magic, MagicCap());
}

bool AKnightCharacter::BroomSprinting() const
{
	if (!bOnBroom || bBroomEmpty) return false;
	if (IsLocallyControlled()) { const UKnightMovement* KM = KnightMove(); return KM && KM->bWantsFast; }   // (his own machine goes by his key at once, as the flight itself does)
	return bBroomSprint;
}

void AKnightCharacter::EndBroomSrv(const TCHAR* Why)
{
	if (!bOnBroom) return;
	bOnBroom = false;
	bBroomSprint = false;
	bBroomEmpty = false;
	ApplyBroomMovement();
	UpdateBroomModel();
	ForceNetUpdate();
	UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s off the broom (%s) at %s, magic %.0f"), *GetName(), Why, *GetActorLocation().ToCompactString(), Magic);
}

void AKnightCharacter::OnRep_Broom()
{
	ApplyBroomMovement();
	UpdateBroomModel();
	UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSEE %s (mine %d): on %d, empty %d, broom %d at %s"), *GetName(), IsLocallyControlled() ? 1 : 0, bOnBroom ? 1 : 0, bBroomEmpty ? 1 : 0, int32(BroomRow), *GetActorLocation().ToCompactString());
}

// Puts this machine's movement into flight or out of it (the server, the owner, and everyone else for a smooth look)
void AKnightCharacter::ApplyBroomMovement()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move) return;
	if (bOnBroom)
	{
		Move->MaxFlySpeed = JeebTune::V().BroomSpeed * JeebBroom::Row(BroomRow).SpeedMul;
		Move->BrakingDecelerationFlying = JeebTune::V().BroomAccel;
		if (!bBroomApplied)
		{
			bBroomApplied = true;
			bCrouched = false; bSprinting = false; bAttacking = false;
			if (Move->MovementMode != MOVE_Flying && (HasAuthority() || IsLocallyControlled())) Move->SetMovementMode(MOVE_Flying);
		}
	}
	else if (bBroomApplied)
	{
		bBroomApplied = false;
		if (Move->MovementMode == MOVE_Flying && (HasAuthority() || IsLocallyControlled())) Move->SetMovementMode(MOVE_Falling);
	}
}

// ---------------------------------------------------------------- every frame
void AKnightCharacter::TickBroom(float Dt)
{
	const auto& T = JeebTune::V();
	UCharacterMovementComponent* Move = GetCharacterMovement();
#if !UE_BUILD_SHIPPING
	static const bool bNetTest = FParse::Param(FCommandLine::Get(), TEXT("BroomNetTest"));
	static const bool bNetDo = FParse::Param(FCommandLine::Get(), TEXT("BroomNetDo"));
#else
	static const bool bNetTest = false, bNetDo = false;
#endif
	if (HasAuthority())
	{
		// (2026-12-02, owner: "I don't want players to be allowed to use horses or brooms inside buildings or in caves. Troll sprint is okay." Checked four times a second)
		const TCHAR* Inside = nullptr;
		RideIndoorT -= Dt;
		const bool bInsideNow = (bOnBroom || bMounted) && RideIndoorT <= 0.f && IsIndoorsOrCave(Inside);
		if (RideIndoorT <= 0.f) RideIndoorT = 0.25f;
		if (bInsideNow && bMounted)
		{
			if (Skills) Skills->Say(3.f, FColor::Yellow, FString::Printf(TEXT("No horses %s. You get down."), Inside));
			ServerSideDismount();
			UE_LOG(LogTemp, Log, TEXT("JEEBINDOORS %s put off his horse %s at %s"), *GetName(), Inside, *GetActorLocation().ToCompactString());
		}
		if (bInsideNow && bOnBroom) UE_LOG(LogTemp, Log, TEXT("JEEBINDOORS %s put off his broom %s at %s"), *GetName(), Inside, *GetActorLocation().ToCompactString());
		if (bOnBroom)
		{
			if (Move && Move->MovementMode != MOVE_Flying) EndBroomSrv(Move->IsMovingOnGround() ? TEXT("landed") : TEXT("left the air"));
			else if (bInsideNow) { if (Skills) Skills->Say(3.f, FColor::Yellow, FString::Printf(TEXT("No brooms %s. You step off."), Inside)); EndBroomSrv(TEXT("indoors")); }   // (2026-12-02, owner)
			else if (Health <= 0.f || bKnockedDown || !bIsWizard) EndBroomSrv(TEXT("knocked off"));
			else
			{
				// (owner 2026-11-23: twice the drain, but only while Space holds it up; gliding down is free and the bar may refill)
				const UKnightMovement* DKM = KnightMove();
				const bool bSprintSrv = DKM && DKM->bWantsFast && !bBroomEmpty;   // (the sprint key, from his saved moves)
				if (bBroomSprint != bSprintSrv) { bBroomSprint = bSprintSrv; ForceNetUpdate(); if (bSprintSrv && bCastCharging) CancelCastCharge(); }
				if (bSprintSrv)   // (owner 2026-11-24: sprinting drains more, with or without Space)
				{
					Magic = FMath::Max(0.f, Magic - JeebBroom::Row(BroomRow).Drain * FMath::Max(0.f, T.BroomSprintDrainMul) * Dt);
					MagicUsedAt = GetWorld()->GetTimeSeconds();
				}
				else if (DKM && DKM->bWantsRise)
				{
					Magic = FMath::Max(0.f, Magic - JeebBroom::Row(BroomRow).Drain * FMath::Max(0.f, T.BroomDrainMul) * Dt);
					MagicUsedAt = GetWorld()->GetTimeSeconds();
				}
				// (2026-12-02, owner: "if the wizard runs out of magic the broom disappears and he falls and takes damage (and potentially to his death)":
				// no more slowing and drifting down. The ride ends, his movement goes to Falling and TickFall's ordinary fall damage applies on landing)
				if (Magic <= 0.f)
				{
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s out of magic at %s (%.0f m above the ground): the broom vanishes"), *GetName(), *GetActorLocation().ToCompactString(),
						(GetActorLocation().Z - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y)) / 100.f);
					if (Skills) Skills->Say(3.f, FColor(190, 140, 255), TEXT("Your magic is spent. The broom vanishes beneath you!"));
					EndBroomSrv(TEXT("out of magic"));
				}
			}
		}
		// The orb guard drains magic while held (MagicCosts.csv); with none left it drops (GuardActive keeps it down until BroomMinMagic is back)
		if (bIsWizard && bBlocking)
		{
			Magic = FMath::Max(0.f, Magic - WizardGuardDrain() * Dt);
			MagicUsedAt = GetWorld()->GetTimeSeconds();
			if (Magic <= 0.f) bBlocking = false;
		}
	}
	else if (bIsWizard && bBlocking && Magic <= 0.f && IsLocallyControlled()) bBlocking = false;
	if (bOnBroom) ApplyBroomMovement();   // (live tuning: the speed)
	UpdateBroomModel();

#if !UE_BUILD_SHIPPING
	// Online test (-BroomNetTest on the server, -BroomNetDo on wizard clients; Tools/broom_net.sh). The first wizard to arrive flies: the server
	// gives him a broom, his machine calls it, climbs to the ceiling, then flies on; the server then sets his magic low so it runs out, and he
	// drifts down and lands. The second wizard is put at Silver Point's stall with ingots, buys an Ashwood Broom through the stall, then the
	// server plays Hazel's quest for him (accept, logs, hides) and logs the reward.
	static TArray<TWeakObjectPtr<AKnightCharacter>> Order;
	if ((bNetTest && HasAuthority() && bIsWizard) || (bNetDo && IsLocallyControlled() && !HasAuthority()))
	{
		BroomTestT += Dt;
		int32 TestRole = 0;
		if (HasAuthority()) { Order.RemoveAll([](const TWeakObjectPtr<AKnightCharacter>& W) { return !W.IsValid(); }); TestRole = Order.AddUnique(this); }
		const float Above = (GetActorLocation().Z - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y)) / 100.f;
		const int32 Tick2 = int32(BroomTestT / 2.f);
		if (HasAuthority() && Skills)
		{
			if (TestRole == 0)
			{
				if (BroomTestStep == 0 && BroomTestT > 2.f) { BroomTestStep = 1; Skills->AddInvItem(JeebItems::BroomId(0), 1); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST flier %s given %s"), *GetName(), *JeebItems::ItemName(JeebItems::BroomId(0))); }
				if (BroomTestStep == 1 && bOnBroom && Above > T.BroomCeiling - 1.5f) { BroomTestStep = 2; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST PASS reached the ceiling: %.1f m above the ground"), Above); }
				// (once the other wizard has been in the world 22 s, so his machine has seen the flight: the magic set low so it runs out)
				if (BroomTestStep == 2) Magic = FMath::Max(Magic, 30.f);   // (kept flying while he waits)
				if (BroomTestStep == 2 && Order.ContainsByPredicate([this](const TWeakObjectPtr<AKnightCharacter>& W) { return W.Get() && W.Get() != this && W->BroomTestT > 22.f; })) { BroomTestStep = 4; Magic = FMath::Min(Magic, 6.f); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST flier magic set to %.0f so it runs out, %.1f m up, speed %.0f"), Magic, Above, Move ? Move->Velocity.Size2D() : 0.f); }
				if (BroomTestStep == 4 && !bOnBroom) { BroomTestStep = 5; BroomTestHealth = Health; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST PASS out of magic: broom gone at %s, %.1f m above the ground, falling %d (mode %d), health %.0f"), *GetActorLocation().ToCompactString(), Above, Move && Move->IsFalling() ? 1 : 0, Move ? int32(Move->MovementMode) : -1, Health); }
				if (BroomTestStep == 5 && Move && !Move->IsFalling()) { BroomTestStep = 6; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s fell and landed: health %.0f (was %.0f), dead %d"), Health < BroomTestHealth ? TEXT("PASS") : TEXT("FAIL"), Health, BroomTestHealth, Health <= 0.f ? 1 : 0); }
				if (bOnBroom && Tick2 != int32((BroomTestT - Dt) / 2.f))
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST flier t %.0f: %.1f m up, speed %.0f across %.0f up, magic %.1f, empty %d"), BroomTestT, Above, Move ? Move->Velocity.Size2D() : 0.f, Move ? Move->Velocity.Z : 0.f, Magic, bBroomEmpty ? 1 : 0);
			}
			else if (TestRole == 1)
			{
				if (BroomTestStep == 0 && BroomTestT > 4.f)
				{
					BroomTestStep = 1;
					Skills->AddIngots(1500);
					const FVector S = JeebBroom::StallSpot();
					const FVector2D To = FVector2D(S) + FVector2D(FMath::Cos(FMath::DegreesToRadians(JeebBroom::StallYaw())), FMath::Sin(FMath::DegreesToRadians(JeebBroom::StallYaw()))) * 200.f;
					TeleportTo(FVector(To.X, To.Y, JeebTerrain::HeightAt(To.X, To.Y) + 120.f), GetActorRotation(), false, true);
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST shopper %s at the stall with %d ingots"), *GetName(), Skills->GetIngots());
				}
				if (BroomTestStep == 1 && BroomTestT > 28.f)
				{
					BroomTestStep = 2;
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s shopper has %d Ashwood Broom, %d ingots"), Skills->CountItem(JeebItems::BroomId(2)) > 0 ? TEXT("PASS") : TEXT("FAIL"), Skills->CountItem(JeebItems::BroomId(2)), Skills->GetIngots());
					UQuestComponent* Q = FindComponentByClass<UQuestComponent>();
					const ANpc* Hazel = AQuestPeople::Find(GetWorld(), TEXT("Hazel"));
					if (Q && Hazel)
					{
						TeleportTo(Hazel->GetActorLocation() + Hazel->GetActorForwardVector() * 150.f + FVector(0.f, 0.f, 20.f), GetActorRotation(), false, true);
						UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST shopper beside Hazel"));
					}
					else UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST FAIL no quest component (%d) or no Hazel (%d)"), Q ? 1 : 0, Hazel ? 1 : 0);
				}
				UQuestComponent* QC = FindComponentByClass<UQuestComponent>();   // (one request a step: the server ignores asks closer than 0.2 s)
				if (QC && BroomTestStep == 2 && BroomTestT > 29.f) { BroomTestStep = 3; QC->ServerQuest(uint8(UQuestComponent::EOp::Accept), TEXT("Broom")); }
				if (QC && BroomTestStep == 3 && BroomTestT > 30.f) { BroomTestStep = 4; Skills->AddItem(EItemType::Logs, 4); QC->ServerQuest(uint8(UQuestComponent::EOp::Talk), TEXT("Hazel")); }
				if (BroomTestStep == 4 && BroomTestT > 31.f)
				{
					BroomTestStep = 5;
					if (UQuestComponent* Q = QC)
					{
						Skills->AddItem(EItemType::Hide, 2);
						Q->ServerQuest(uint8(UQuestComponent::EOp::Talk), TEXT("Hazel"));
						UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s quest reward: %d Hazel's Old Broom, logs left %d, hides left %d, Magic xp %d"), Skills->CountItem(JeebItems::BroomId(0)) > 0 ? TEXT("PASS") : TEXT("FAIL"),
							Skills->CountItem(JeebItems::BroomId(0)), Skills->GetItemCount(EItemType::Logs), Skills->GetItemCount(EItemType::Hide), Skills->GetXPTotal(ESkillType::Magic));
					}
				}
				// (2026-12-02) No brooms indoors or in caves: put inside a cave of The Deeps and asked to fly (refused); then up on the broom outside and moved
				// into the cave (put off); then into a Silver Point building (refused, or noted if that spot reads as outdoors)
				const TCHAR* InW = nullptr;
				if (BroomTestStep == 5 && BroomTestT > 34.f && JeebDeep::Mouths().Num() > 0)
				{
					BroomTestStep = 6; Magic = MagicCap(); Skills->AddInvItem(JeebItems::BroomId(0), 1);
					const JeebDeep::FMouth& M = JeebDeep::Mouths()[0];
					BroomTestSpot = M.At + FVector(M.D.X, M.D.Y, 0.f) * 1500.f + FVector(0.f, 0.f, 120.f);
					TeleportTo(BroomTestSpot, GetActorRotation(), false, true);
				}
				if (BroomTestStep == 6 && BroomTestT > 36.f)
				{
					BroomTestStep = 7;
					const bool bIn = IsIndoorsOrCave(InW);
					ServerToggleBroom_Implementation();
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s in the cave (inside %.2f, reads %d %s): T asked, on the broom %d"), !bOnBroom && bIn ? TEXT("PASS") : TEXT("FAIL"), JeebCaves::InsideAt(GetActorLocation()), bIn ? 1 : 0, InW ? InW : TEXT("-"), bOnBroom ? 1 : 0);
					const JeebDeep::FMouth& M = JeebDeep::Mouths()[0];
					TeleportTo(M.Outside + FVector(-M.D.X, -M.D.Y, 0.f) * 600.f + FVector(0.f, 0.f, 150.f), GetActorRotation(), false, true);
				}
				if (BroomTestStep == 7 && BroomTestT > 38.f) { BroomTestStep = 8; ServerToggleBroom_Implementation(); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST outside the cave: T asked, on the broom %d (inside %.2f)"), bOnBroom ? 1 : 0, JeebCaves::InsideAt(GetActorLocation())); }
				if (BroomTestStep == 8 && BroomTestT > 40.f) { BroomTestStep = 9; TeleportTo(BroomTestSpot, GetActorRotation(), false, true); }
				if (BroomTestStep == 9 && BroomTestT > 41.f) { BroomTestStep = 10; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s flown into the cave: on the broom %d"), !bOnBroom ? TEXT("PASS") : TEXT("FAIL"), bOnBroom ? 1 : 0); }
				if (BroomTestStep == 10 && BroomTestT > 42.f && JeebSilver::Plots().Num() > 0)
				{
					BroomTestStep = 11;
					const FVector2D C = JeebSilver::Plots()[0].Centre;
					BroomTestSpot = FVector(C.X, C.Y, JeebTerrain::HeightAt(C.X, C.Y) + 150.f);
					TeleportTo(BroomTestSpot, GetActorRotation(), false, true);
				}
				if (BroomTestStep == 11 && BroomTestT > 44.f)
				{
					BroomTestStep = 12;
					const bool bIn = IsIndoorsOrCave(InW);
					ServerToggleBroom_Implementation();
					UE_LOG(LogTemp, Log, TEXT("JEEBBROOMTEST %s in Silver Point's %s at %s: reads %d %s, on the broom %d"), bIn && !bOnBroom ? TEXT("PASS") : TEXT("NOTE"), JeebSilver::Plots()[0].Id, *GetActorLocation().ToCompactString(), bIn ? 1 : 0, InW ? InW : TEXT("-"), bOnBroom ? 1 : 0);
				}
			}
		}
		else if (!HasAuthority())
		{
			// The player's own machine: the flier presses T at 7 s and holds Space until the ceiling, then flies ahead; the shopper buys at 10 s
			UKnightMovement* KM = KnightMove();
			if (BroomTestStep == 0 && BroomTestT > 7.f && BestBroomRow() >= 0) { BroomTestStep = 1; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO pressing T (magic %.0f)"), Magic); ToggleBroom(); }
			if (BroomTestStep == 0 && Tick2 != int32((BroomTestT - Dt) / 2.f) && BroomTestT > 10.f && BroomTestT < 30.f)
				UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO stall check t %.0f: %.0f cm from the stall, %.0f up, near %d"), BroomTestT, FVector::Dist2D(GetActorLocation(), JeebBroom::StallSpot()), GetActorLocation().Z - JeebBroom::StallSpot().Z, NearBroomStall() ? 1 : 0);
			if (BroomTestStep == 0 && BroomTestT > 12.f && NearBroomStall()) { BroomTestStep = 10; OpenBroomShop(); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO at the stall, shop open %d, buying an Ashwood Broom"), IsBroomShopOpen() ? 1 : 0); Inv(EInvOp::BuyBroom, 2, JeebItems::BroomId(2)); }
			if (BroomTestStep == 10 && BroomTestT > 13.f) { BroomTestStep = 11; CloseShop(); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO my pack holds %d Ashwood Broom"), Skills ? Skills->CountItem(JeebItems::BroomId(2)) : -1); }
			if (BroomTestStep == 1 && bOnBroom && KM) { KM->bWantsRise = Above < T.BroomCeiling + 5.f && BroomTestT < 40.f; if (!KM->bWantsRise) BroomTestStep = 2; }
			if (BroomTestStep == 2 && bOnBroom) AddMovementInput(GetActorForwardVector().GetSafeNormal2D(), 1.f);
			if (BroomTestStep == 2 && bOnBroom && BroomTestT > 30.f && BroomTestT - Dt <= 30.f)   // (2026-12-02: a melee swing in flight, by the key's path and straight to the server: no swing, still on the broom)
			{
				StartAttack(EAtkStyle::Slash, 1, 0.f);
				ServerAttack(uint8(EAtkStyle::Slash), 1, 0.f);
				UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO melee asked in flight: swinging here %d, flying %d"), bAttacking ? 1 : 0, Move && Move->MovementMode == MOVE_Flying ? 1 : 0);
			}
			if (BroomTestStep == 2 && BroomTestT > 31.f && BroomTestT - Dt <= 31.f) UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO %s a second after the melee ask: on the broom %d, flying %d"), bOnBroom && Move && Move->MovementMode == MOVE_Flying ? TEXT("PASS") : TEXT("FAIL"), bOnBroom ? 1 : 0, Move && Move->MovementMode == MOVE_Flying ? 1 : 0);
			if (bOnBroom && Tick2 != int32((BroomTestT - Dt) / 2.f))
				UE_LOG(LogTemp, Log, TEXT("JEEBBROOMDO t %.0f: %.1f m up, speed %.0f, magic I see %.1f, empty %d"), BroomTestT, Above, Move ? Move->Velocity.Size2D() : 0.f, Magic, bBroomEmpty ? 1 : 0);
		}
	}
	// Single-player test of the broom stall (-StallTest, owner 2026-11-22: "no E button ... all I see is a stand"): stand in front of the stall, log the E prompt
	// and its anchor, press E (shop opens), buy an Oak Broom, take pictures of the prompt and the open shop (Saved/Screenshots).
	static const bool bStallTest = FParse::Param(FCommandLine::Get(), TEXT("StallTest"));
	if (bStallTest && GetNetMode() == NM_Standalone && IsLocallyControlled() && Skills)
	{
		static float StallT = 0.f; static int32 StallStep = 0;
		StallT += Dt;
		APlayerController* SPC = Cast<APlayerController>(GetController());
		if (StallStep == 0 && StallT > 2.f)
		{
			StallStep = 1; Skills->AddIngots(1000);
			const FVector S = JeebBroom::StallSpot();
			const float Yaw = JeebBroom::StallYaw();
			const FVector2D To = FVector2D(S) + FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))) * 300.f;
			TeleportTo(FVector(To.X, To.Y, JeebTerrain::HeightAt(To.X, To.Y) + 120.f), FRotator(0.f, Yaw + 180.f, 0.f), false, true);
			if (SPC) SPC->SetControlRotation(FRotator(-8.f, Yaw + 180.f, 0.f));
			UE_LOG(LogTemp, Log, TEXT("JEEBSTALL at the stall %s, ingots %d"), *S.ToCompactString(), Skills->GetIngots());
		}
		if (StallStep == 1 && StallT > 5.f)
		{
			StallStep = 2;
			FString P; FVector An; bool bE = false;
			const bool bP = GetInteractPrompt(P), bA = GetInteractAnchor(An, bE);
			UE_LOG(LogTemp, Log, TEXT("JEEBSTALL prompt %d '%s' anchor %d E %d near %d falling %d"), bP, *P, bA, bE, NearBroomStall(), GetCharacterMovement()->IsFalling());
			if (SPC) SPC->ConsoleCommand(TEXT("HighResShot 1280x720"));
		}
		if (StallStep == 2 && StallT > 7.f) { StallStep = 3; OnInteractKey(); UE_LOG(LogTemp, Log, TEXT("JEEBSTALL E pressed: shop open %d broom shop %d"), IsShopOpen(), IsBroomShopOpen()); }
		if (StallStep == 3 && StallT > 9.f) { StallStep = 4; if (SPC) SPC->ConsoleCommand(TEXT("HighResShot 1280x720")); }
		if (StallStep == 4 && StallT > 10.f) { StallStep = 5; Inv(EInvOp::BuyBroom, 1, JeebItems::BroomId(1)); Inv(EInvOp::SellAll, int32(EItemType::Logs)); UE_LOG(LogTemp, Log, TEXT("JEEBSTALL bought: Oak Broom %d, ingots %d (started 1000, price 400)"), Skills->CountItem(JeebItems::BroomId(1)), Skills->GetIngots()); }
		if (StallStep == 5 && StallT > 12.f) { StallStep = 6; if (SPC) SPC->ConsoleCommand(TEXT("HighResShot 1280x720")); }
		if (StallStep == 6 && StallT > 13.f && bIsWizard) { StallStep = 7; CloseShop(); BeginCastCharge(); ReleaseCastCharge(); UE_LOG(LogTemp, Log, TEXT("JEEBSTALL wizard casts a bolt (camera side %.0f)"), JeebTune::V().CastCamSide); }
		if (StallStep == 7 && StallT > 13.3f) { StallStep = 8; if (SPC) SPC->ConsoleCommand(TEXT("HighResShot 1280x720")); }
	}
	// Pictures and films, single player (-PlayAs=Wizard -BroomShot or -BroomShot=fly, with -JeebShot -ShotEyes=...): a broom and up at 1 s;
	// "fly" flies ahead at full speed after 2 s (a close-up eye follows him: the smear film)
	static FString ShotMode;
	static const bool bShot = FParse::Value(FCommandLine::Get(), TEXT("BroomShot="), ShotMode) || FParse::Param(FCommandLine::Get(), TEXT("BroomShot"));
	if (bShot && GetNetMode() == NM_Standalone && IsLocallyControlled() && bIsWizard && Skills)
	{
		BroomTestT += Dt;
		if (BroomTestStep == 0 && BroomTestT > 1.f) { BroomTestStep = 1; Skills->AddInvItem(JeebItems::BroomId(0), 1); Magic = 1000.f; ServerToggleBroom(); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSHOT on the broom %d"), bOnBroom ? 1 : 0); }
		if (bOnBroom) Magic = FMath::Max(Magic, 50.f);   // (never runs out in a film)
		if (bOnBroom && ShotMode.StartsWith(TEXT("pics")))   // (2026-11-24: hover at about 4 m, the camera swung to each side, HighResShot of the poses; "pics2" forces the sprint lean in the hover)
		{
			UKnightMovement* SKM = KnightMove();
			const float AboveM = (GetActorLocation().Z - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y)) / 100.f;
			if (SKM) SKM->bWantsRise = AboveM < 4.f;
			APlayerController* SPC = Cast<APlayerController>(GetController());
			const float Yaw = GetActorRotation().Yaw;
			static const float Sched[][2] = { {4.f, 90.f}, {6.f, -90.f}, {8.f, 90.f}, {10.f, -90.f}, {12.f, 0.f} };
			for (int32 s = 0; s < 5; ++s)
			{
				if (BroomTestT > Sched[s][0] && BroomTestT - Dt <= Sched[s][0] && SPC)
				{
					if (s >= 2) IConsoleManager::Get().FindConsoleVariable(TEXT("jeeb.Test.BroomLean"))->Set(1);
					SPC->SetControlRotation(FRotator(-8.f, Yaw + Sched[s][1], 0.f));
				}
				if (BroomTestT > Sched[s][0] + 1.f && BroomTestT - Dt <= Sched[s][0] + 1.f && SPC) { SPC->ConsoleCommand(TEXT("HighResShot 1280x720")); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSHOT picture %d at %.1f m"), s, AboveM); }
			}
		}
		if (bOnBroom && ShotMode.StartsWith(TEXT("fly")) && BroomTestT > 2.f) AddMovementInput(GetActorForwardVector().GetSafeNormal2D(), 1.f);
		// (2026-12-02) "tilt": side pictures hovering, climbing (Space) and diving (Ctrl), a left-side picture for the hand, then a 120-frame film
		// of the hover bob with the camera turning round him, then a climb and a dive (smear check): Saved/Shots/broomtilt_*.png
		if (bOnBroom && ShotMode.StartsWith(TEXT("tilt")))
		{
			UKnightMovement* SKM = KnightMove();
			APlayerController* SPC = Cast<APlayerController>(GetController());
			const float AboveM = (GetActorLocation().Z - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y)) / 100.f;
			static float Yaw0 = 1e9f; if (Yaw0 > 1e8f) Yaw0 = GetActorRotation().Yaw;
			const float t = BroomTestT;
			if (SKM)
			{
				SKM->bWantsRise = (t < 4.f && AboveM < 8.f) || (t > 5.f && t < 6.5f) || (t > 14.f && t < 15.2f);
				SKM->bWantsLetGo = (t > 7.f && t < 8.f) || (t > 15.8f && t < 16.6f);
			}
			auto Shot = [&](float At, const TCHAR* Name) { if (t > At && t - Dt <= At) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("broomtilt_%s.png"), Name), false, false); UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSHOT %s at %.1f m, pitch %.1f, body %.1f, vz %.0f"), Name, AboveM, BroomPitchNow, BroomPitchNow - BroomRestPitch, GetVelocity().Z); } };
			if (SPC && t < 9.f) SPC->SetControlRotation(FRotator(-6.f, Yaw0 + 90.f, 0.f));
			// (2026-12-05: close-ups of the left hand from a free camera ringed round him at angle YawA / YawB degrees from his front, +90 his right, -90 his left)
			static float YawA = -90.f, YawB = -20.f, CamD = 130.f; static bool bYawRead = false; static ACameraActor* HandCam = nullptr;
			if (!bYawRead) { bYawRead = true; FParse::Value(FCommandLine::Get(), TEXT("BroomYawA="), YawA); FParse::Value(FCommandLine::Get(), TEXT("BroomYawB="), YawB); FParse::Value(FCommandLine::Get(), TEXT("BroomCamD="), CamD); }
			if (SPC && t >= 9.f && t < 11.5f)
			{
				if (!HandCam) HandCam = GetWorld()->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator);
				const FRotator Fc(0.f, GetActorRotation().Yaw, 0.f);
				const FVector Tgt = GetActorLocation() + Fc.RotateVector(FVector(55.f, -14.f, 8.f));
				const FVector Dir = Fc.RotateVector(FVector(FMath::Cos(FMath::DegreesToRadians(t < 10.5f ? YawA : YawB)), FMath::Sin(FMath::DegreesToRadians(t < 10.5f ? YawA : YawB)), 0.3f)).GetSafeNormal();
				if (HandCam) { HandCam->SetActorLocation(Tgt + Dir * CamD); HandCam->SetActorRotation((Tgt - HandCam->GetActorLocation()).Rotation()); SPC->SetViewTarget(HandCam); }
			}
			else if (SPC && HandCam && t >= 11.5f) { SPC->SetViewTarget(this); HandCam->Destroy(); HandCam = nullptr; }
			if (SPC && t >= 11.f) SPC->SetControlRotation(FRotator(-6.f, Yaw0 + 90.f + (t - 11.f) * 25.f, 0.f));
			Shot(4.8f, TEXT("hover")); Shot(6.2f, TEXT("climb")); Shot(7.8f, TEXT("dive")); Shot(10.f, TEXT("left")); Shot(10.9f, TEXT("front"));
			static int32 FilmN = 0;
			if (t > 12.f && FilmN < 600 && (t < 13.f || (t > 14.3f && t < 16.6f)))
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("broomtilt_film_%03d.png"), FilmN++), false, false);
			if (t > 17.f && t - Dt <= 17.f) { UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSHOT done, %d film frames"), FilmN); FPlatformMisc::RequestExit(false); }
		}
	}
	// Anyone's machine with -BroomNetDo: what it sees of the other players' brooms, every 3 s
	if (bNetDo && !HasAuthority() && !IsLocallyControlled() && bOnBroom)
	{
		BroomTestT += Dt;
		if (int32(BroomTestT / 3.f) != int32((BroomTestT - Dt) / 3.f))
			UE_LOG(LogTemp, Log, TEXT("JEEBBROOMSEE other %s on a broom at %s (%.1f m up), empty %d, model %d"), *GetName(), *GetActorLocation().ToCompactString(),
				(GetActorLocation().Z - JeebTerrain::HeightAt(GetActorLocation().X, GetActorLocation().Y)) / 100.f, bBroomEmpty ? 1 : 0, BroomModel && BroomModel->IsVisible() ? 1 : 0);
	}
#endif
}

// The broom under him: placed at his hips each frame, along his facing (everyone's machine; none on a server)
void AKnightCharacter::UpdateBroomModel()
{
	if (IsNetMode(NM_DedicatedServer)) return;
	// (owner 2026-11-24: his left hand is on the broom, so the book, ball or pipe is not shown while he rides; it comes back on landing. Its effects still apply)
	// (owner 2026-11-24: he also puts it away while he works: chopping, mining, fishing, at the anvil: bSwinging, bFishing, bSmithOpen)
	const bool bPutAway = bOnBroom || bSwinging || bFishing || bSmithOpen;
	if (WizardBookHeld) WizardBookHeld->SetVisibility(!bPutAway);
	if (WizardPipeSmoke) WizardPipeSmoke->SetVisibility(!bPutAway);
	if (!bOnBroom)
	{
		if (BroomModel) BroomModel->SetVisibility(false);
		return;
	}
	if (!BroomModel)
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/SM_Broom.SM_Broom"));
		if (!M) return;
		BroomModel = NewObject<UStaticMeshComponent>(this, TEXT("BroomModel"));
		BroomModel->SetStaticMesh(M);
		BroomModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BroomModel->SetUsingAbsoluteLocation(true); BroomModel->SetUsingAbsoluteRotation(true);
		BroomModel->SetupAttachment(GetRootComponent());
		BroomModel->RegisterComponent();
	}
	BroomModel->SetVisibility(true);
	FVector Hip = GetActorLocation();
	if (USkeletalMeshComponent* Sk = GetMesh(); Sk && Sk->GetBoneIndex(TEXT("Hips")) != INDEX_NONE) Hip = Sk->GetBoneLocation(TEXT("Hips"));
	// (sprinting, the broom points the way it flies, eased)
	float Pitch = CVarBroomPitch.GetValueOnGameThread();
	BroomRestPitch = Pitch;
	const FVector V = GetVelocity();
	if (BroomSprinting() && V.Size() > 300.f) Pitch = V.Rotation().Pitch;
	// (2026-12-02, owner: "he's facing down if traveling down or facing up if traveling up": out of the sprint too, the broom and his body tilt with the climb or dive,
	// by the angle of his path, a slow drift counted against BroomTiltFlat so hovering and turning stay level)
	else Pitch += FMath::RadiansToDegrees(FMath::Atan2(float(V.Z), FMath::Max(float(V.Size2D()), JeebTune::V().BroomTiltFlat)));
	Pitch = FMath::Clamp(Pitch, -JeebTune::V().BroomTiltMax, JeebTune::V().BroomTiltMax);
	BroomPitchNow = FMath::FInterpTo(BroomPitchNow, Pitch, FMath::Max(GetWorld()->GetDeltaSeconds(), 0.001f), 8.f);
	const FRotator Face(BroomPitchNow, GetActorRotation().Yaw, 0.f);
	BroomModel->SetWorldLocationAndRotation(Hip + Face.Vector() * CVarBroomFwd.GetValueOnGameThread() + FVector(0.f, 0.f, JeebTune::V().BroomSeatUp + BroomBobCm), Face);   // (2026-12-05, owner: the wizard bobbed but the broom stayed still; GetMesh() is not the posed mesh, so Hip above was only his feet position: add the same bob)
	BroomModel->SetWorldScale3D(FVector(CVarBroomScale.GetValueOnGameThread()));
#if !UE_BUILD_SHIPPING
	{
		static const bool bBobLog = FParse::Param(FCommandLine::Get(), TEXT("BroomBobLog"));
		static float BobLogT = 0.f; BobLogT += GetWorld()->GetDeltaSeconds();
		if (bBobLog && BobLogT > 0.2f) { BobLogT = 0.f; UE_LOG(LogTemp, Log, TEXT("JEEBBROOMBOB actorZ %.1f hipBoneZ %.1f broomZ %.1f"), GetActorLocation().Z, Hip.Z, BroomModel->GetComponentLocation().Z); }
	}
#endif
}

// ---------------------------------------------------------------- indoors and caves (2026-12-02, owner: no horses or brooms inside buildings or in caves)
// The server's test (the same on every machine: everything here is built from fixed seeds). In a cave: JeebCaves::InsideAt (the hill caves and The Deeps)
// past BroomCaveIn, a few metres in from the mouth. In a building: over a building's footprint (the same towns' lists the snow uses to stay off roofs:
// Oak Hill, Steele Creek, Silver Point, the roadside houses, the old village huts and cottage) AND under a roof: a line straight up from his head meets
// something within BroomRoofReach metres, so flying over the rooftops is fine. Where says where, for the HUD line ("indoors" / "in caves").
bool AKnightCharacter::IsIndoorsOrCave(const TCHAR*& Where) const
{
	const auto& T = JeebTune::V();
	const FVector P = GetActorLocation();
	if (JeebCaves::InsideAt(P) > T.BroomCaveIn) { Where = TEXT("in caves"); return true; }
	if (AHouseInterior::InPortalRoom(GetWorld(), P)) { Where = TEXT("indoors"); return true; }   // (2026-12-06: a step-through room, high over its shell)
	const float X = P.X, Y = P.Y;
	bool bFoot = false;
	if (JeebOakHill::Enabled() && JeebOakHill::InBox(X, Y) && JeebOakHill::OnBuilding(X, Y)) bFoot = true;
	else if (JeebSteele::InBox(X, Y) && JeebSteele::OnBuilding(X, Y)) bFoot = true;
	else if (JeebSilver::OnBuilding(X, Y) || JeebRoad::OnBuilding(X, Y)) bFoot = true;
	else if (FMath::Abs(X) < 9000.f && FMath::Abs(Y) < 9000.f)
	{
		const FVector2D P2(X, Y);
		for (const FVector2D& S : JeebTerrain::HutSites()) if (FVector2D::DistSquared(P2, S) < 480.f * 480.f) bFoot = true;
		for (const JeebTerrain::FHutDef& H : JeebTerrain::VillageHuts()) if (FVector2D::DistSquared(P2, H.Pos) < 480.f * 480.f) bFoot = true;
	}
	if (!bFoot) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(JeebRoof), false, this);
	if (RideHorse) Q.AddIgnoredActor(RideHorse);
	const FVector From = P + FVector(0.f, 0.f, 60.f);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, From, From + FVector(0.f, 0.f, T.BroomRoofReach * 100.f), ECC_Visibility, Q)) return false;
	if (Cast<APawn>(Hit.GetActor())) return false;
	Where = TEXT("indoors");
	return true;
}

// (2026-12-09, owner: "fly near the mountain without ... hitting a ceiling") the ground the broom's ceiling counts from: the highest ground at
// his spot and on two rings round it (half and the whole of BroomCeilReach), so beside Silver Point's cliff he can climb past its top. Only
// the position decides it (the same on the server and his machine); kept per 10 m cell, as HeightAt is not free.
static float BroomCeilGround(const FVector& Loc, float ReachM)
{
	const float Below = JeebTerrain::HeightAt(Loc.X, Loc.Y);
	if (ReachM <= 0.f) return Below;
	static TMap<FIntVector, float> Cache;
	const FIntVector Key(FMath::FloorToInt(Loc.X / 1000.f), FMath::FloorToInt(Loc.Y / 1000.f), FMath::RoundToInt(ReachM));
	if (const float* Got = Cache.Find(Key)) return FMath::Max(Below, *Got);
	if (Cache.Num() > 50000) Cache.Reset();
	const float Cx = (Key.X + 0.5f) * 1000.f, Cy = (Key.Y + 0.5f) * 1000.f;
	float Top = JeebTerrain::HeightAt(Cx, Cy);
	for (int32 Ring = 1; Ring <= 2; ++Ring)
		for (int32 i = 0; i < 12; ++i)
		{
			const float A = (i + 0.5f * (Ring - 1)) * (2.f * PI / 12.f), R = ReachM * 100.f * Ring * 0.5f;
			Top = FMath::Max(Top, JeebTerrain::HeightAt(Cx + R * FMath::Cos(A), Cy + R * FMath::Sin(A)));
		}
	Cache.Add(Key, Top);
	return FMath::Max(Below, Top);
}

// ---------------------------------------------------------------- the flight (inside each move: the owner's machine and the server agree)
void UKnightMovement::PhysFlying(float DeltaTime, int32 Iterations)
{
	AKnightCharacter* K = Knight();
	if (!K || !K->IsOnBroom() || DeltaTime < MIN_TICK_TIME) { Super::PhysFlying(DeltaTime, Iterations); return; }
	const JeebTune::FValues& T = JeebTune::V();
	const bool bEmpty = K->IsBroomEmpty();
	const FVector Loc = UpdatedComponent->GetComponentLocation();
	const float Half = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Above = Loc.Z - Half - JeebTerrain::HeightAt(Loc.X, Loc.Y);
	const float AboveCeil = Loc.Z - Half - BroomCeilGround(Loc, T.BroomCeilReach);   // (the ceiling counts from the highest ground near him)

	// SPRINT (owner 2026-11-24): the sprint key (bWantsFast, carried in the saved move) flies him faster, straight where the camera looks, pitch too
	const bool bSprintNow = !bEmpty && bWantsFast;
	float Vz = 0.f;
	if (bSprintNow)
	{
		FRotator Look = K->GetControlRotation();
		Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -80.f, 80.f);
		const FVector Dir = Look.Vector();
		const float Top = MaxFlySpeed * FMath::Max(1.f, T.BroomSprintMul);
		float Speed = Velocity.Size();
		FVector Cur = Speed > 600.f ? Velocity / Speed : Dir;   // (coming out of the hover he simply sets off the way he looks)
		Speed = FMath::Max(Speed, 600.f);
		Cur = FQuat::Slerp(FQuat::FindBetweenNormals(FVector::ForwardVector, Cur), FQuat::FindBetweenNormals(FVector::ForwardVector, Dir), 1.f - FMath::Exp(-FMath::Max(0.1f, T.BroomSprintTurn) * DeltaTime)).RotateVector(FVector::ForwardVector);
		Speed = FMath::FInterpConstantTo(Speed, Top, DeltaTime, T.BroomAccel);
		Velocity = Cur * Speed;
		if (AboveCeil > T.BroomCeiling * 100.f) Velocity.Z = FMath::Min(Velocity.Z, -120.f);
		else if (AboveCeil > T.BroomCeiling * 100.f - 150.f) Velocity.Z = FMath::Min(Velocity.Z, 0.f);
		Vz = Velocity.Z;
	}
	else
	{
	// Across: toward the push at the broom's speed; with no magic, slowing to a halt
	FVector H(Velocity.X, Velocity.Y, 0.f);
	const FVector Push(Acceleration.X, Acceleration.Y, 0.f);
	const FVector Want = bEmpty ? FVector::ZeroVector : Push.GetClampedToMaxSize(GetMaxAcceleration()) / FMath::Max(1.f, GetMaxAcceleration()) * MaxFlySpeed;
	H = FMath::VInterpConstantTo(H, Want, DeltaTime, bEmpty ? T.BroomStop : T.BroomAccel);
	// Up and down: Space climbs, Ctrl sinks; with no magic it hangs until it has stopped, then drifts straight down
	// (owner 2026-11-23: the broom always sinks slowly, as if Ctrl were held; Space holds it up and climbs)
	float VzWant = bEmpty ? (H.Size() < 60.f ? -T.BroomDrift : 0.f) : (bWantsRise ? T.BroomClimb : bWantsLetGo ? -T.BroomClimb : -T.BroomGlide);
	if (!bEmpty && AboveCeil > T.BroomCeiling * 100.f) VzWant = FMath::Min(VzWant, -120.f);                   // (over the ceiling: eased back under it)
	else if (!bEmpty && AboveCeil > T.BroomCeiling * 100.f - 150.f) VzWant = FMath::Min(VzWant, 0.f);         // (at the ceiling: no higher)
	Vz = FMath::FInterpConstantTo(Velocity.Z, VzWant, DeltaTime, 1400.f);
	Velocity = H + FVector(0.f, 0.f, Vz);
	}

	const FVector Delta = Velocity * DeltaTime;
	const FVector HitVel = Velocity;
	FHitResult Hit(1.f);
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.Time < 1.f)
	{
		const bool bGround = Hit.ImpactNormal.Z > 0.7f && Vz <= 0.f;
		// (a glide that touches the ground lands him, any time Space is not holding him up: no fall damage, TickFall sees walking, not falling. The server ends the ride)
		if (bGround && !bSprintNow && (bEmpty || !bWantsRise)) { SetMovementMode(MOVE_Walking); return; }
		// (owner 2026-11-23: flying into a tree or a house at speed hurts; the server decides, scaled by the speed into the surface, nothing at low speed)
		if (!bGround && K->HasAuthority() && !Cast<ACharacter>(Hit.GetActor()))
		{
			const double Now = K->GetWorld()->GetTimeSeconds();
			const float Into = -float(FVector::DotProduct(HitVel, Hit.ImpactNormal));
			if (Into > T.BroomCrashMin && Now - BroomCrashAt > 0.8)
			{
				const int32 Dmg = FMath::Clamp(FMath::RoundToInt((Into - T.BroomCrashMin) / 100.f * T.BroomCrashPerMS), 1, FMath::Max(1, FMath::RoundToInt(T.BroomCrashMax)));
				BroomCrashAt = Now;
				UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s crashed into %s at %.0f cm/s: %d damage"), *K->GetName(), *GetNameSafe(Hit.GetActor()), Into, Dmg);
				K->Hurt(Dmg, nullptr, true);
			}
		}
		SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
	}
	if (!HasValidData()) return;
	if (!bJustTeleported) Velocity = (UpdatedComponent->GetComponentLocation() - Loc) / DeltaTime;
	if (!bSprintNow && (bEmpty || !bWantsRise) && Above < 6.f)   // (within a hand of the ground: down)
	{
		FFindFloorResult F;
		FindFloor(UpdatedComponent->GetComponentLocation(), F, false);
		if (F.IsWalkableFloor() && F.FloorDist < 10.f) SetMovementMode(MOVE_Walking);
	}
}
