#include "KnightCharacter.h"
#include "PitFight.h"
#include "KnightMovement.h"
#include "Misc/CommandLine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Parse.h"
#include "Messages.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "EnhancedInputComponent.h"
#include "SkillComponent.h"
#include "ResourceNode.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Terrain.h"
#include "WarFortLadders.h"
#include "OpenWorld.h"
#include "Components/CapsuleComponent.h"
#include "GrassField.h"
#include "Canopy.h"
#include "Pig.h"
#include "Inventory.h"
#include "Npc.h"
#include "Horse.h"
#include "Cottage.h"
#include "Loot.h"
#include "Pond.h"
#include "HealthComponent.h"
#include "Projectile.h"
#include "Combat.h"
#include "WeaponDesign.h"
#include "ProceduralMeshComponent.h"
#include "Misc/ConfigCacheIni.h"

void AKnightCharacter::StartSprint()
{
	bSprinting = true;
	bCrouched = false; // sprinting stands you up
}

void AKnightCharacter::StopSprint()
{
	bSprinting = false;
}

void AKnightCharacter::StartCrouch()
{
	if (UKnightMovement* KM = KnightMove()) { KM->bWantsLetGo = true; if (KM->InClimbMove() || KM->InWater()) return; }   // Ctrl on a rock face lets go (and never grabs while held); in the water it dives
	if (bSitting || bRolling || bSliding || bClimbing || bMounted || bOnBroom) return;   // (on the broom Ctrl only sinks)
	bCrouched = true;
}

void AKnightCharacter::StopCrouch()
{
	if (UKnightMovement* KM = KnightMove()) KM->bWantsLetGo = false;
	bCrouched = false;
}

// The ladders that never change while the game runs (the forts', the castle's, Oak Hill's)
static const TArray<JeebTerrain::FLadder>& KnownLadders()
{
	static TArray<JeebTerrain::FLadder> All;
	if (All.Num() == 0)
	{
		All.Append(JeebTerrain::Ladders());
		All.Append(JeebTerrain::FortLadders());   // rope ladders up to the redwood forts
		All.Append(JeebTerrain::CastleLadders());   // and up the castle wall
		All.Append(JeebWarFort::Ladders());   // and up to the walks inside Oak Hill's forts (2026-11-20)
	}
	return All;
}

// (2026-11-29) where he hangs on the ladder with his feet at FeetZ: 55 cm out from it, following its lean
FVector2D AKnightCharacter::ClimbHold(float FeetZ) const
{
	const float Up = ClimbDeckTop > ClimbGround + 1.f ? FMath::Clamp((FeetZ - ClimbGround) / (ClimbDeckTop - ClimbGround), 0.f, 1.f) : 0.f;
	return ClimbPos + ClimbOut * (55.f - ClimbLean * Up);
}

// (2026-11-29, the server's check: the player's machine moves him on a ladder and the server takes its word, but only while he really is
// on one) the ladder whose line passes within Slack cm of Loc, if any, with its top and bottom filled in
bool AKnightCharacter::LadderNear(const FVector& Loc, float Slack, JeebTerrain::FLadder& Out)
{
	const float FeetZ = Loc.Z - 90.f;
	const FVector2D P2(Loc.X, Loc.Y);
	const FVector2D VC = JeebTerrain::VillageCenter();
	for (int32 Pass = 0; Pass < 3; ++Pass)
	for (const JeebTerrain::FLadder& L : Pass == 0 ? KnownLadders() : Pass == 1 ? JeebTerrain::ExtraLadders() : JeebOpen::SilverLadders())
	{
		if (FVector2D::DistSquared(P2, L.Pos) > FMath::Square(L.Lean + 400.f + Slack)) continue;
		const float Top = (L.Top > 0.f || L.bAbsolute) ? L.Top : JeebTerrain::HeightAt(VC.X, VC.Y) + JeebTerrain::DeckHeight();
		const float Bottom = (L.Bottom > 0.f || L.bAbsolute) ? L.Bottom : JeebTerrain::HeightAt(L.Pos.X, L.Pos.Y);
		if (FeetZ < Bottom - 150.f - Slack || FeetZ > Top + 250.f + Slack) continue;
		const float Up = Top > Bottom + 1.f ? FMath::Clamp((FeetZ - Bottom) / (Top - Bottom), 0.f, 1.f) : 0.f;
		// (from 1.7 m out at its foot to 1.7 m in past its top: where he gets on and off)
		const FVector2D Rel = P2 - (L.Pos - L.Out * (L.Lean * Up));
		if (FMath::Abs(float(FVector2D::DotProduct(Rel, FVector2D(-L.Out.Y, L.Out.X)))) > 90.f + Slack) continue;
		const float Along = float(FVector2D::DotProduct(Rel, L.Out));
		if (Along > 170.f + Slack || Along < -(L.Lean > 0.f ? 340.f : 170.f) - Slack) continue;
		Out = L; Out.Top = Top; Out.Bottom = Bottom;
		return true;
	}
	return false;
}

void AKnightCharacter::TryStartClimb()
{
	if (bIsTroll) return;   // (owner 2026-11-21: trolls don't climb; ServerClimb and TryGrab refuse too)
	if (InClimbMove()) return;   // (not from a rock face or a mantle)
	if (bSitting || bRolling || bSliding || bMounted || IsUIOpen()) return;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Acc = Move->GetCurrentAcceleration();
	if (Acc.SizeSquared2D() < 1.f) return;
	const FVector2D WishDir = FVector2D(Acc.X, Acc.Y).GetSafeNormal();
	const FVector Loc = GetActorLocation();
	const FVector2D P2(Loc.X, Loc.Y);
	const float FeetZ = Loc.Z - 90.f;
	const FVector2D VC = JeebTerrain::VillageCenter();
	const float VillageDeckTop = JeebTerrain::HeightAt(VC.X, VC.Y) + JeebTerrain::DeckHeight();

	for (int32 Pass = 0; Pass < 3; ++Pass)   // (the world's ladders, kept for good; then this map's own, MoveLab's, and the mountain cliff's, read fresh so they never outlive their world)
	for (const JeebTerrain::FLadder& L : Pass == 0 ? KnownLadders() : Pass == 1 ? JeebTerrain::ExtraLadders() : JeebOpen::SilverLadders())
	{
		const float DeckTop = (L.Top > 0.f || L.bAbsolute) ? L.Top : VillageDeckTop;
		const FVector2D Rel = P2 - L.Pos;
		const FVector2D Side(-L.Out.Y, L.Out.X);
		if (FMath::Abs(FVector2D::DotProduct(Rel, Side)) > 70.f) continue;
		const float Along = FVector2D::DotProduct(Rel, L.Out);
				const float Ground = (L.Bottom > 0.f || L.bAbsolute) ? L.Bottom : JeebTerrain::HeightAt(L.Pos.X, L.Pos.Y);
		const bool bLeans = L.Lean != 0.f;   // (the cliff's ladders stand one over another: each is taken only from its own ledge)
		const bool bAtBottom = !Move->IsFalling() && FeetZ < Ground + 60.f && (!bLeans || FeetZ > Ground - 250.f) && Along > 0.f && Along < 150.f;
		// (a leaning ladder's top stands Lean back from its foot; on the cliff the ground's real lip can lie up to 2 m in from the ladder's
		// top, so there he takes it from up to 3.3 m in, before he would step off the edge)
		const bool bOnDeck = !Move->IsFalling() && FeetZ > DeckTop - 40.f && (!bLeans || FeetZ < DeckTop + 250.f) && Along + L.Lean < (bLeans ? 40.f : 0.f) && Along + L.Lean > (bLeans ? -330.f : -150.f);
		int32 Dir = 0;
		if (bAtBottom && FVector2D::DotProduct(WishDir, -L.Out) > 0.6f) Dir = 1;
		else if (bOnDeck && FVector2D::DotProduct(WishDir, L.Out) > 0.6f) Dir = -1;
		if (Dir == 0) continue;

		bClimbing = true;
		bClimbIgnoreUp = (Dir < 0);
		bCrouched = false;
		bBlocking = false;
		bAttacking = false;
		ClimbPos = L.Pos;
		ClimbOut = L.Out;
				ClimbGround = Ground;
		ClimbT = 0.f;
		ClimbDeckTop = DeckTop;
		ClimbLean = L.Lean;
		Move->StopMovementImmediately();
		Move->DisableMovement();
		if (!HasAuthority()) ServerClimb(true);
		const FVector2D Hold = ClimbHold(FeetZ);
		SetActorLocationAndRotation(FVector(Hold.X, Hold.Y, Loc.Z), FRotator(0.f, FVector(-L.Out.X, -L.Out.Y, 0.f).Rotation().Yaw, 0.f));
		return;
	}
}

// (2026-11-29) The online ladder test, test builds only: -NetLadder=N on the server and every client (N: one of the mountain cliff's
// ladders, 0 the top one). The server stands each player at that ladder's foot 4 s after he arrives and logs when he gets on and off
// it (JEEBLADDER server). A client started with -NetLadderClimb=S walks into the ladder S seconds after it first sees another player,
// climbs it and logs where it ends up and how many corrections it took (JEEBLADDER client: PASS standing on the ledge above). Every
// client logs what it sees of the other players' climbs (JEEBLADDERSEE). Tools/ladder_net.sh runs it with a knight and a wizard.
void AKnightCharacter::TickLadderTest(float Dt)
{
#if !UE_BUILD_SHIPPING
	static int32 N = -1;
	static const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("NetLadder="), N);
	if (!bOn || GetNetMode() == NM_Standalone) return;
	const TArray<JeebTerrain::FLadder>& Ls = JeebOpen::SilverLadders();
	if (!Ls.IsValidIndex(N)) return;
	const JeebTerrain::FLadder& L = Ls[N];
	const FVector Loc = GetActorLocation();
	const float Feet = Loc.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const TCHAR* Who = bIsWizard ? TEXT("wizard") : TEXT("knight");
	if (HasAuthority())
	{
		if (!Controller || !Controller->IsA<APlayerController>() || IsLocallyControlled()) return;
		LadderTestT += Dt;
		if (LadderTestT >= 4.f && LadderTestT - Dt < 4.f)
		{
			static int32 Placed = 0;
			const FVector2D F = L.Pos + L.Out * 120.f + FVector2D(-L.Out.Y, L.Out.X) * (Placed++ * 170.f);
			SetActorLocation(FVector(F.X, F.Y, JeebTerrain::DrawnHeight(F.X, F.Y) + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			UE_LOG(LogTemp, Log, TEXT("JEEBLADDER server: a %s stood at the foot of cliff ladder %d (%.0f %.0f, bottom %.1f m, top %.1f m)"), Who, N, F.X, F.Y, L.Bottom / 100.f, L.Top / 100.f);
		}
		if (bClimbing != bLadderTestWas)
		{
			bLadderTestWas = bClimbing; LadderTestSee = 0.f;
			UE_LOG(LogTemp, Log, TEXT("JEEBLADDER server: the %s %s the ladder, feet %.1f m over its foot (the top is %.1f m over it)"), Who, bClimbing ? TEXT("got on") : TEXT("is off"), (Feet - L.Bottom) / 100.f, (L.Top - L.Bottom) / 100.f);
			if (!bClimbing) LadderTestStage = 1;
		}
		if (LadderTestStage == 1 && (LadderTestSee += Dt) > 2.f)
		{
			LadderTestStage = 2;
			const bool bOk = GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(Feet - L.Top) < 60.f;
			UE_LOG(LogTemp, Log, TEXT("JEEBLADDER server: %s, the %s's feet %.0f cm from the ledge above, %s"), bOk ? TEXT("PASS standing on the ledge above") : TEXT("FAIL"), Who, Feet - L.Top, GetCharacterMovement()->IsMovingOnGround() ? TEXT("on the ground") : TEXT("not on the ground"));
		}
	}
	else if (IsLocallyControlled())
	{
		static float After = -1.f;
		static const bool bClimber = FParse::Value(FCommandLine::Get(), TEXT("NetLadderClimb="), After);
		if (!bClimber) return;
		int32 Others = 0;
		for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It) if (*It != this) ++Others;
		if (Others > 0 || LadderTestT > 0.f) LadderTestT += Dt;
		const UKnightMovement* KM = KnightMove();
		if (LadderTestStage == 0 && LadderTestT > After)
		{
			if (bClimbing) { LadderTestStage = 1; LadderTestFixes = KM ? KM->NetFixes : 0; UE_LOG(LogTemp, Log, TEXT("JEEBLADDER client: the %s got on the ladder, feet %.1f m over its foot"), Who, (Feet - L.Bottom) / 100.f); }
			else
			{
				const FVector2D To = L.Pos + L.Out * 90.f - FVector2D(Loc.X, Loc.Y);
				const FVector2D Dir = To.Size() > 45.f ? To.GetSafeNormal() : -L.Out;
				AddMovementInput(FVector(Dir.X, Dir.Y, 0.f), 1.f);
				if (LadderTestT > After + 12.f) { LadderTestStage = 9; UE_LOG(LogTemp, Log, TEXT("JEEBLADDER client: FAIL the %s never got on (at %s)"), Who, *Loc.ToCompactString()); }
			}
		}
		else if (LadderTestStage == 1 && !bClimbing) { LadderTestStage = 2; LadderTestSee = 0.f; }
		else if (LadderTestStage == 2 && (LadderTestSee += Dt) > 2.f)
		{
			LadderTestStage = 3;
			const bool bOk = GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(Feet - L.Top) < 60.f;
			UE_LOG(LogTemp, Log, TEXT("JEEBLADDER client: %s, the %s's feet %.0f cm from the ledge above, %d corrections during the climb"), bOk ? TEXT("PASS standing on the ledge above") : TEXT("FAIL"), Who, Feet - L.Top, KM ? KM->NetFixes - LadderTestFixes : -1);
		}
	}
	else if (bClimbing != bLadderTestWas || (bClimbing && (LadderTestSee += Dt) > 2.f))
	{
		bLadderTestWas = bClimbing; LadderTestSee = 0.f;
		UE_LOG(LogTemp, Log, TEXT("JEEBLADDERSEE another player's %s %s, feet %.1f m over the ladder's foot, %.0f cm from its line"), Who, bClimbing ? TEXT("is climbing") : TEXT("is off the ladder"), (Feet - L.Bottom) / 100.f,
			float(FVector2D::Distance(FVector2D(Loc.X, Loc.Y), L.Pos + L.Out * (55.f - L.Lean * FMath::Clamp((Feet - L.Bottom) / FMath::Max(L.Top - L.Bottom, 1.f), 0.f, 1.f)))));
	}
#endif
}

void AKnightCharacter::UpdateClimb(float Dt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	static const bool bTestUp = FParse::Param(FCommandLine::Get(), TEXT("SuitClimbUp"));   // (test pictures: keeps climbing)
	static const bool bNetTestUp = FCString::Strifind(FCommandLine::Get(), TEXT("NetLadderClimb=")) != nullptr || FCString::Strifind(FCommandLine::Get(), TEXT("CliffLadderTest=")) != nullptr;   // (the ladder tests: online TickLadderTest, single player -CliffLadderTest)
	const bool bUp = (bShotFace && bTestUp) || bNetTestUp || (PC && (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up)));
	const bool bDown = PC && (PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down));
	if (!bUp) bClimbIgnoreUp = false;
	const float Dir = (bUp && !bClimbIgnoreUp) ? 1.f : (bDown ? -1.f : 0.f);

			ClimbT += Dt;
	{
		// Nothing else may turn gravity back on while you are on the rope
		UCharacterMovementComponent* Cm = GetCharacterMovement();
		if (Cm->MovementMode != MOVE_None) Cm->DisableMovement();
		Cm->Velocity = FVector::ZeroVector;
	}
	FVector Loc = GetActorLocation();
	const FVector2D Hold = ClimbHold(Loc.Z - 90.f);
	Loc.X = FMath::FInterpTo(Loc.X, Hold.X, Dt, 15.f);
	Loc.Y = FMath::FInterpTo(Loc.Y, Hold.Y, Dt, 15.f);
	Loc.Z += Dir * 420.f * Dt;   // (was 280: half as fast again)
	SetActorLocation(Loc, false);
	ClimbPhase += Dir * Dt * 10.5f;

	const float FeetZ = Loc.Z - 90.f;
	if (Dir > 0.f && FeetZ >= ClimbDeckTop - 5.f) ExitClimb(true, false);
	else if (Dir < 0.f && FeetZ <= ClimbGround + 4.f) ExitClimb(false, true);
}

void AKnightCharacter::ExitClimb(bool bAtTop, bool bAtBottom)
{
	if (!bClimbing) return;
	bClimbing = false;
	if (!HasAuthority() && IsLocallyControlled()) ServerClimb(false);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bAtTop)
	{
		const FVector2D P = ClimbPos - ClimbOut * ((ClimbLean > 0.f ? 215.f : 85.f) + ClimbLean);   // (the cliff's ladders: 2 m in from the lip's line, where the drawn ground is sure to be; at 70 cm he fell back down the top one)
		SetActorLocation(FVector(P.X, P.Y, ClimbDeckTop + 95.f), false);
	}
	else if (bAtBottom)
	{
				const bool bFromDeck = FMath::Abs(ClimbGround - JeebTerrain::HeightAt(ClimbPos.X, ClimbPos.Y)) > 40.f;   // a ladder between two terraces
		const FVector2D P = ClimbPos + ClimbOut * (bFromDeck ? 60.f : 115.f);
		SetActorLocation(FVector(P.X, P.Y, (bFromDeck ? ClimbGround : FMath::Max(JeebTerrain::HeightAt(P.X, P.Y), ClimbGround)) + 95.f), false);
	}
	Move->SetMovementMode(MOVE_Falling);
	if (!bAtTop && !bAtBottom)
	{
		Move->Velocity = FVector(ClimbOut.X * 250.f, ClimbOut.Y * 250.f, 120.f); // let go: hop off the ladder
	}
}

void AKnightCharacter::StartSlide()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	if (bSliding || bRolling || bSitting || bClimbing || InClimbMove() || bMounted || SlideCooldown > 0.f || Move->IsFalling()) return;
	if (!bSprinting || Speed < 480.f || Stamina < 10.f) return; // slides start from a sprint
	BeginSlide(GetVelocity().GetSafeNormal2D(), FMath::Max(Speed, bIsTroll ? JeebTune::V().TrollSlideFloor : 750.f) * 1.15f);
	if (IsLocallyControlled() && !HasAuthority()) ServerSlide(SlideDir, SlideSpeed);   // online: the server slides us too
}

void AKnightCharacter::BeginSlide(const FVector& Dir, float Speed)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	SlideDir = Dir.GetSafeNormal2D();
	SlideSpeed = FMath::Clamp(Speed, 0.f, 1300.f);
	SlideT = 0.f;
	SlideDustTimer = 0.f;
	Stamina -= 10.f;
	StaminaDelay = 1.0f;
	bCrouched = false;
	bBlocking = false;
	bSavedOrient = Move->bOrientRotationToMovement;
	Move->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.f, SlideDir.Rotation().Yaw, 0.f));
	bSliding = true;
}

void AKnightCharacter::StartRoll()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bRolling || bSliding || bSitting || bClimbing || InClimbMove() || bMounted || RollCooldown > 0.f || Move->IsFalling() || Stamina < 20.f) return;
	if (Smash == ESmash::Charging || MoveLocked()) return;   // (nor rolled out of, nor out of a kick; knocked down, A or D rolls: GetUp)
	static const bool bShotMode = FParse::Param(FCommandLine::Get(), TEXT("JeebShot"));
	if (bShotMode && !bTestWheelRoll) return;   // (test pictures: a stray key as the window opens would roll him)
	if (bIsTroll)   // (the troll hops instead: same keys, same cooldown, KnightCharacterTroll.cpp)
	{
		FVector HopDir = PendingRollDir.IsNearlyZero() ? Move->GetCurrentAcceleration().GetSafeNormal2D() : PendingRollDir;
		PendingRollDir = FVector::ZeroVector;
		StartHop(HopDir.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : HopDir);
		return;
	}
	if (bIsWizard)   // (the wizard teleports a few feet instead: same keys, same cooldown, KnightCharacterWizard.cpp)
	{
		FVector BlinkDir = PendingRollDir.IsNearlyZero() ? Move->GetCurrentAcceleration().GetSafeNormal2D() : PendingRollDir;
		PendingRollDir = FVector::ZeroVector;
		StartBlink(BlinkDir.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : BlinkDir);
		return;
	}

	// Roll the way the wheel-down call named (RollWheel), else the way you are steering, or straight ahead if you are standing still
	FVector Dir = PendingRollDir.IsNearlyZero() ? Move->GetCurrentAcceleration().GetSafeNormal2D() : PendingRollDir;
	PendingRollDir = FVector::ZeroVector;
	if (Dir.IsNearlyZero()) Dir = GetActorForwardVector().GetSafeNormal2D();
	RollDir = Dir;
	RollT = 0.f;
	Stamina -= 20.f;
	StaminaDelay = 1.0f;
	bCrouched = false;
	bBlocking = false;
	bSavedOrient = Move->bOrientRotationToMovement;
	Move->bOrientRotationToMovement = false;
	SetActorRotation(FRotator(0.f, RollDir.Rotation().Yaw, 0.f));
	bRolling = true;
	Kick(GetActorLocation() + FVector(0, 0, -94.f), 1.2f);
	if (IsLocallyControlled() && !HasAuthority()) ServerRoll(RollDir);   // online: the server rolls us too
}

void AKnightCharacter::Jump()
{
	if (UKnightMovement* KM = KnightMove()) { KM->bWantsRise = true; if (KM->InWater()) return; }   // (in the water Space held swims up: KnightMovementSwim.cpp)
	if (bKnockedDown) { GetUp(0); return; }   // (Space gets straight up)
	if (Smash == ESmash::Charging || MoveLocked()) return;   // (a smash attack or a kick can't be jumped out of)
	if (Smash == ESmash::Deciding) SetSmash(ESmash::None);   // (jumping before it charges: just hit 1)
		if (bClimbing)
	{
		if (ClimbT > 0.6f) ExitClimb(false, false);   // letting go takes a deliberate press, not a stray one
		return;
	}
	if (bSitting)
	{
		StandUp();
		return;
	}
	if (bSliding)
	{
		bSliding = false;
		GetCharacterMovement()->bOrientRotationToMovement = bSavedOrient;
	}
	// The troll: Space down on the ground starts a charge; letting go jumps (StopJumping, ReleaseLeap: KnightCharacterTroll.cpp)
	// (owner 2026-11-21: no charging while the charged jump cools down; Space is then the plain jump at once. The server's own
	// LeapCooldown still refuses any early leap, ServerLeap.)
	if (bIsTroll && IsLocallyControlled() && GetCharacterMovement()->IsMovingOnGround() && LeapChargeFrom < 0.0 && LeapFill() >= JeebTune::V().TrollLeapMinFill)   // (2026-11-22: any time the bar holds enough; the leap goes as far as the bar is full)
	{
		LeapChargeFrom = GetWorld()->GetTimeSeconds();
		if (!HasAuthority()) ServerLeapCharge(true); else ServerChargeFrom = LeapChargeFrom;
		return;
	}
	Super::Jump();
}

// The jump is Unreal's own (returned to the engine defaults 2026-11-15, owner's request). Only the gates are ours: a new Space press on the
// ground is first offered to the climb (the climb jump), the water (Space swims up), the blocked states and the mantle; otherwise the engine jumps.
void AKnightCharacter::CheckJumpInput(float DeltaTime)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (M && !M->IsFalling() && bPressedJump && JumpKeyHoldTime <= 0.f)   // a new press
	{
		if (UKnightMovement* KM = KnightMove(); KM && KM->InClimbMove())   // on a rock face Space is the climb jump (KnightMovement.cpp)
		{
			if (KM->IsCustom(JeebClimb::Climb)) KM->QueueClimbJump();
			return;
		}
		if (UKnightMovement* KM = KnightMove(); KM && KM->InWater()) { bPressedJump = false; return; }   // (no jumping out of the water: Space swims up)
		if (bKnockedDown || bClimbing || bSitting || bRolling || MoveLocked() || Smash == ESmash::Charging || !CanJump())
		{
			bPressedJump = false;
			return;
		}
		if (UKnightMovement* KM = KnightMove(); KM && KM->IsMovingOnGround() && KM->MantleNearby()) { KM->AskJump(); return; }   // by a fence: the mantle, or the jump, decided in the move
	}
	Super::CheckJumpInput(DeltaTime);
}

void AKnightCharacter::StopJumping()
{
	if (UKnightMovement* KM = KnightMove()) KM->bWantsRise = false;
	if (bIsTroll && LeapChargeFrom >= 0.0) { ReleaseLeap(); return; }   // (the troll: the jump comes as Space is let go; the engine clears its press after the move)
	Super::StopJumping();
}

void AKnightCharacter::AddControllerYawInput(float Val)
{
	Super::AddControllerYawInput(Val * LookSensitivity);
}

void AKnightCharacter::AddControllerPitchInput(float Val)
{
	Super::AddControllerPitchInput(Val * LookSensitivity);
}

// Strafe mode (wheel click or X): on or off. Movement keeps going where you press; the knight just stops turning to face it
// and keeps facing where the camera looks (Tick), sidestepping and backing up like the shield stance but at full speed.
void AKnightCharacter::ToggleStrafe()
{
	if (IsUIOpen()) return;
	bStrafeMode = !bStrafeMode;
	if (Skills) Skills->Say(1.5f, FColor(200, 220, 255), bStrafeMode ? TEXT("Strafe mode on") : TEXT("Strafe mode off"));
}

void AKnightCharacter::DoMove(float Right, float Forward)
{
	const double Now = GetWorld()->GetTimeSeconds();
	// DI: the direction held, relative to the camera, noted even when he can't move (a launch is bent by it)
	if (GetController() && !bMounted)
	{
		const FRotator CamYaw(0.f, GetController()->GetControlRotation().Yaw, 0.f);
		NoteDI(FRotationMatrix(CamYaw).GetUnitAxis(EAxis::X) * Forward + FRotationMatrix(CamYaw).GetUnitAxis(EAxis::Y) * Right);
	}
	// On a rock face W and S climb up and down it and A and D go sideways, whatever the camera; scripted moves (climb-up, mantle) take no keys
	if (UKnightMovement* KM = KnightMove(); KM && KM->InClimbMove())
	{
		if (KM->OnWall())
		{
			AddMovementInput(UKnightMovement::WallUp(KM->WallNormal), Forward);
			AddMovementInput(UKnightMovement::WallRight(KM->WallNormal), Right);
		}
		return;
	}
	// Knocked down: once he has landed, A or D rolls away that way, W or S gets straight up
	if (bKnockedDown)
	{
		if (Right > 0.5f) GetUp(2); else if (Right < -0.5f) GetUp(1); else if (FMath::Abs(Forward) > 0.5f) GetUp(0);
		return;
	}
	if (MoveLocked()) return;   // a smash attack's swipe and end lag, a kick: rooted to the spot
	if (!bMounted)
	{
		// Shield up: a combat stance. Move relative to the camera (which is where you face), so A and D sidestep and S backs up.
		if (bBlockHeld && !bRolling && !bSliding && !bClimbing && !bSitting && GetController())
		{
			const FRotator Yaw(0.f, GetController()->GetControlRotation().Yaw, 0.f);
			AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Forward);
			AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Right);
			StanceFwd = Forward;
			StanceRight = Right;
			return;
		}
		Super::DoMove(Right, Forward);
		return;
	}
	// Like a car in a game: the horse goes forward and turns on a tight circle (a turning radius of about 1.75 m). The faster
	// it goes, the quicker it turns, and standing still it can still swing round. S backs it up slowly (it never sprints backwards).
	const float Dt = GetWorld()->GetDeltaSeconds();
	const float Speed = GetVelocity().Size2D();
	const float TurnRate = FMath::Clamp(FMath::RadiansToDegrees(Speed / 175.f), 70.f, 230.f);   // degrees per second
	if (Forward > 0.1f && GetController())
	{
		// Moving forward, the horse follows the camera like the knight does on foot: turn the mouse and it swings round that way
		// (A and D bend the direction further left or right of where the camera points), at its tight turning rate.
		const FRotator Cam(0.f, GetController()->GetControlRotation().Yaw, 0.f);
		const FVector Want = FRotationMatrix(Cam).GetUnitAxis(EAxis::X) * Forward + FRotationMatrix(Cam).GetUnitAxis(EAxis::Y) * Right;
		const float Cur = GetActorRotation().Yaw;
		const float Delta = FMath::FindDeltaAngleDegrees(Cur, Want.Rotation().Yaw);
		SetActorRotation(FRotator(0.f, Cur + FMath::Clamp(Delta, -TurnRate * Dt, TurnRate * Dt), 0.f));
	}
	else if (!FMath::IsNearlyZero(Right))
		SetActorRotation(FRotator(0.f, GetActorRotation().Yaw + Right * TurnRate * Dt, 0.f));
	if (Forward < -0.1f)
	{
		LastBackTime = Now;
		AddMovementInput(-GetActorForwardVector(), 1.f);
	}
	else AddMovementInput(GetActorForwardVector(), FMath::Max(Forward, 0.f));
}

// The wheel down is the roll (owner, 2026-11-15; the double-tap on W/A/S/D and V/Alt are gone). The way W, A, S, D are held decides the
// direction, relative to the camera (two keys: the diagonal); with none held he rolls straight ahead. The rest is StartRoll, which
// the server repeats (ServerRoll). The low sweep that used to be on the wheel down is shelved (2026-11-15, owner): StartSweep and its data stay.
void AKnightCharacter::ScrollUp()
{
	if (JeebPit::LocalWagering(this)) return;   // (the pit's wager picker has the wheel, KnightHUDPit.cpp)
	StartKick();
}

void AKnightCharacter::ScrollDown()
{
	if (JeebPit::LocalWagering(this)) return;
	if (bMounted || IsUIOpen() || bPanelCursor) return;
	float Fwd = 0.f, Right = 0.f;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->IsInputKeyDown(EKeys::W)) Fwd += 1.f;
		if (PC->IsInputKeyDown(EKeys::S)) Fwd -= 1.f;
		if (PC->IsInputKeyDown(EKeys::D)) Right += 1.f;
		if (PC->IsInputKeyDown(EKeys::A)) Right -= 1.f;
	}
	RollWheel(Fwd, Right);
}

void AKnightCharacter::RollWheel(float Fwd, float Right)
{
	PendingRollDir = FVector::ZeroVector;
	if ((!FMath::IsNearlyZero(Fwd) || !FMath::IsNearlyZero(Right)) && GetController())
	{
		const FRotator Yaw(0.f, GetController()->GetControlRotation().Yaw, 0.f);
		PendingRollDir = (FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * Fwd + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * Right).GetSafeNormal2D();
	}
	StartRoll();   // (no direction: it rolls the way he steers, else straight ahead)
	PendingRollDir = FVector::ZeroVector;
}

// ---------------- Tick steps (see AKnightCharacter::Tick) ----------------
// Rolls and slides carry the knight along by themselves. Returns true while one is going; OutSpecialSpeed is its speed.
bool AKnightCharacter::TickRollSlide(float Dt, bool bFalling, float& OutSpecialSpeed)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	SlideCooldown = FMath::Max(0.f, SlideCooldown - Dt);
	RollCooldown = FMath::Max(0.f, RollCooldown - Dt);
	float SpecialSpeed = 0.f;

	if (bRolling)
	{
		RollT += Dt;
		const float K = FMath::Clamp(RollT / RollDur, 0.f, 1.f);
		SpecialSpeed = FMath::Lerp(900.f, 380.f, K * K);
		Move->Velocity.X = RollDir.X * SpecialSpeed;
		Move->Velocity.Y = RollDir.Y * SpecialSpeed;
		if (RollT >= RollDur || bFalling)
		{
			bRolling = false;
			RollCooldown = 1.0f;   // one second before the next roll (every kind of roll)
			Move->bOrientRotationToMovement = bSavedOrient;
		}
	}
	if (bSliding)
	{
		SlideT += Dt;
		// Downhill keeps the slide going; flat ground slows it
		float Downhill = 0.f;
		if (Move->CurrentFloor.IsWalkableFloor())
		{
			Downhill = FMath::Max(0.f, FVector::DotProduct(Move->CurrentFloor.HitResult.ImpactNormal, SlideDir));
		}
		SlideSpeed = FMath::Clamp(SlideSpeed + (-650.f + 2600.f * Downhill) * Dt, 0.f, 1100.f);
		SpecialSpeed = SlideSpeed + 50.f;
		Move->Velocity.X = SlideDir.X * SlideSpeed;
		Move->Velocity.Y = SlideDir.Y * SlideSpeed;
		if (SlideSpeed < 190.f || SlideT > 3.f || AirAlpha > 0.8f)
		{
			bSliding = false;
			SlideCooldown = 0.9f;
			Move->bOrientRotationToMovement = bSavedOrient;
			SlideGlide = SlideT > 3.f || AirAlpha > 0.8f ? 0.f : SlideSpeed;
		}
	}
	// (he rises while the last of the slide runs out, not from a dead stop; pushing a key takes over)
	else if (SlideGlide > 0.f)
	{
		SlideGlide = Move->IsMovingOnGround() && Move->GetCurrentAcceleration().IsNearlyZero() && !bRolling && !bAttacking && !bKnockedDown && StunLeft <= 0.f ? FMath::Max(0.f, SlideGlide - 650.f * Dt) : 0.f;
		if (SlideGlide > 0.f) { Move->Velocity.X = SlideDir.X * SlideGlide; Move->Velocity.Y = SlideDir.Y * SlideGlide; }
	}
	OutSpecialSpeed = SpecialSpeed;
	return bRolling || bSliding;
}

float AKnightCharacter::AgilitySprintSecs(int32 L)
{
	const JeebTune::FValues& T = JeebTune::V();
	return FMath::Lerp(T.AgilitySprintAt1, T.AgilitySprintAt99, USkillComponent::PowerBlend(L));
}
float AKnightCharacter::AgilityRefillSecs(int32 L)
{
	const JeebTune::FValues& T = JeebTune::V();
	return FMath::Lerp(T.AgilityRefillAt1, T.AgilityRefillAt99, USkillComponent::PowerBlend(L));
}

// Sprint stamina. Returns whether the knight is trying to sprint (and may).
bool AKnightCharacter::TickStamina(float Dt, float Speed, bool bFalling, bool bSpecial)
{
	const bool bWantSprint = !bMounted && !bOnBroom && bSprinting && !bCrouched && !bBlocking && !bExhausted;
	const bool bDrain = bWantSprint && Speed > 330.f && !bFalling && !bSpecial;
	if (!bIsTroll)
	{
		// Knight and wizard (2026-11-23): the bar's size and refill speed come from the Agility skill (Tuning.ini [Agility]). The unit is
		// 16 per second of sprinting, so a roll (20) or a slide (10) still costs what it did. The server decides; the owner predicts it.
		const JeebTune::FValues& T = JeebTune::V();
		const int32 Lvl = Skills ? Skills->GetLevel(ESkillType::Agility) : 1;
		MaxStamina = AgilitySprintSecs(Lvl) * 16.f;
		if (Stamina > MaxStamina) Stamina = MaxStamina;   // (also trims the old 10000 start)
		if (bDrain)
		{
			Stamina = FMath::Max(0.f, Stamina - 16.f * Dt / GetStaminaMult());
			StaminaDelay = T.AgilityRegenDelay;
			if (Stamina <= 0.f) bExhausted = true;
			if (HasAuthority() && Skills)   // Agility XP while sprinting (server only, in lumps so the pop-up shows now and then)
			{
				AgilityXPAcc += T.AgilityXPPerSec * Dt;
				if (AgilityXPAcc >= 5.f) { const int32 N = FMath::FloorToInt(AgilityXPAcc); AgilityXPAcc -= N; Skills->AddXP(ESkillType::Agility, N); }
			}
		}
		else
		{
			StaminaDelay = FMath::Max(0.f, StaminaDelay - Dt);
			if (StaminaDelay <= 0.f) Stamina = FMath::Min(MaxStamina, Stamina + MaxStamina / FMath::Max(0.5f, AgilityRefillSecs(Lvl)) * Dt * GetStaminaMult());
		}
		if (HasAuthority()) StaminaRep = FMath::RoundToFloat(Stamina);
		else if (GetLocalRole() == ROLE_AutonomousProxy && FMath::Abs(StaminaRep - Stamina) > 0.15f * MaxStamina) Stamina = StaminaRep;   // the server word wins
		if (bExhausted && Stamina >= T.SprintRestartShare * MaxStamina) bExhausted = false;
		return bWantSprint;
	}
	if (bDrain)
	{
		Stamina = FMath::Max(0.f, Stamina - 16.f * Dt / GetStaminaMult());   // better boots: it lasts longer...
		StaminaDelay = 1.0f;
		if (Stamina <= 0.f) bExhausted = true;
	}
	else
	{
		StaminaDelay = FMath::Max(0.f, StaminaDelay - Dt);
		if (StaminaDelay <= 0.f) Stamina = FMath::Min(MaxStamina, Stamina + 16.f * Dt * GetStaminaMult());   // ...and comes back faster
	}
	if (bExhausted && Stamina >= JeebTune::V().SprintRestartShare * MaxStamina) bExhausted = false;   // (owner 2026-11-22: sprint again from a part-filled bar; online review: a fifth, not a sliver, so it never flickers on and off)
	return bWantSprint;
}

// Knight gravity (owner, 2026-11-15: "same height, falls faster"): KnightGravity in Tuning.ini is how many times real gravity
// pulls him; the jump push grows with its square root, so a jump still peaks at about 90 cm (Unreal's default 420 cm/s at 1x)
// and only goes up and comes down quicker. jeeb.Knight.Gravity (LOOK tab) overrides the file while trying values.
static TAutoConsoleVariable<float> CVarKnightGravity(TEXT("jeeb.Knight.Gravity"), -1.f, TEXT("Times real gravity on the knight (jump height stays the same); -1 uses KnightGravity in Tuning.ini."), ECVF_Default);

// How fast the knight may go this frame (on foot, on the horse, in the shield stance, strafing, in the air), and turning to
// face the camera. Returns whether the knight faces the camera (strafe mode or the shield stance).
bool AKnightCharacter::TickGroundSpeed(float Dt, float Speed, bool bFalling, bool bSpecial, float SpecialSpeed, bool bWantSprint)
{
	const float Walk_ = WalkNow(), Sprint_ = SprintNow();   // (the knight's, or the troll's: Tuning.ini [Troll])
	UCharacterMovementComponent* Move = GetCharacterMovement();
	{
		const float Over = CVarKnightGravity.GetValueOnGameThread();
		const float G = FMath::Clamp(Over > 0.f ? Over : JeebTune::V().KnightGravity, 0.25f, 5.f);
		Move->GravityScale = G;
		Move->JumpZVelocity = 420.f * FMath::Sqrt(G);
	}
	const float AirMul = 0.69f;
	// Riding: twice the walking speed, and twice the sprint. The horse sprints for about four seconds, then needs
	// its 100-point bar to refill completely before the next gallop.
	bool bHorseSprint = false;
#if !UE_BUILD_SHIPPING
	if (bMounted && bTestGallop) bHorseSprint = true;   // (-JeebHorseTest: a gallop without anyone holding Shift, HorseTest.cpp)
#endif
	if (bMounted)
	{
		const bool bAsk = bSprinting && Speed > 200.f && !bHorseTired && !bFalling && (GetWorld()->GetTimeSeconds() - LastBackTime > 0.15);
		if (bAsk && HorseEnergy > 0.f)
		{
			// the gallop bar drains over GallopSecs (Horse Riding level: Tuning.ini [Horse])
			HorseEnergy = FMath::Max(0.f, HorseEnergy - 100.f / FMath::Max(1.f, JeebHorse::GallopSecs(Skills ? Skills->GetLevel(ESkillType::Riding) : 1)) * Dt);
			bHorseSprint = true;
			if (HorseEnergy <= 0.f) bHorseTired = true;
		}
		else
		{
			HorseEnergy = FMath::Min(100.f, HorseEnergy + (bHorseTired ? 10.f : 16.f) * Dt);
			if (bHorseTired && HorseEnergy >= 4.f) bHorseTired = false;
		}
	}
	// The horse builds up to a gallop: it does not jump to full speed when you sprint. Twice as fast since 2026-11-16 (owner:
	// "make the horse twice as fast"; was 1.6 x the knight's walk and sprint, now 3.2 x). The build-up and the easing off are
	// doubled too, so the gallop still comes in over about 1.7 s. (Backing up stays at half the knight's walk: bBackStep below.)
	// (2026-11-22: x a little more per Horse Riding level, and less on a horse with no saddle)
	const float HorseMul = 3.2f * JeebHorse::SpeedMul(Skills ? Skills->GetLevel(ESkillType::Riding) : 1) * ((RideHorse && !RideHorse->IsSaddled()) ? JeebTune::V().BarebackMul : 1.f);
	float HorseTarget = HorseMul * (bHorseSprint ? Sprint_ : Walk_);
	if (!bMounted) HorseSpeedNow = 0.f;
	else
	{
		if (HorseSpeedNow < 1.f) HorseSpeedNow = HorseMul * Walk_;
		HorseSpeedNow = FMath::FInterpConstantTo(HorseSpeedNow, HorseTarget, Dt, HorseTarget > HorseSpeedNow ? 660.f : 1800.f);
	}
	// The horse backs up slowly with S (never sprinting). On foot, a raised shield is a combat stance: you face where the camera
	// points and sidestep or back up instead of turning round, at full walking (jog) speed in every direction; never sprinting.
	if (HasAuthority()) bFastHorse = bMounted && bHorseSprint;   // (galloping: arrows do ArrowMountedMul to him, IsFastMounted / Projectile.cpp)
	// Horse Riding XP: the server counts the distance ridden (capped per frame, so a teleport or a correction earns nothing)
	if (bMounted && HasAuthority() && Skills)
	{
		RideDist += FMath::Min(GetVelocity().Size2D(), 3000.f) * Dt;
		if (RideDist >= 10000.f) { RideDist -= 10000.f; Skills->AddXP(ESkillType::Riding, FMath::Max(1, FMath::RoundToInt(JeebTune::V().RidingXPPer100m))); }
	}
	const bool bBackStep = bMounted && (GetWorld()->GetTimeSeconds() - LastBackTime < 0.15);
	const bool bStance = bBlockHeld && !bMounted && !bRolling && !bSliding && !bClimbing && !InClimbMove() && !bSitting;
	const bool bFaceCam = (bStance || BroomSprinting() || ((bStrafeMode || Bow == EBow::Drawing || Bow == EBow::Recover || Rock != ERock::None || Fish == 1) && !ActiveNode.IsValid())) && !bMounted && !bRolling && !bSliding && !bClimbing && !InClimbMove() && !bSitting;   // strafe mode faces the camera too, at full speed (not while chopping or mining: he stays square on to it)
	if (bFaceCam && HasAuthority() && !IsLocallyControlled() && GetController())
	{
		// (the server doesn't get the player's keys: it reads the stance step from the way the knight is being pushed)
		const FVector Acc = Move->GetCurrentAcceleration().GetSafeNormal2D();
		const FRotator CamYaw(0.f, GetController()->GetControlRotation().Yaw, 0.f);
		StanceFwd = FVector::DotProduct(Acc, FRotationMatrix(CamYaw).GetUnitAxis(EAxis::X));
		StanceRight = FVector::DotProduct(Acc, FRotationMatrix(CamYaw).GetUnitAxis(EAxis::Y));
	}
	if (HasAuthority() && GetNetMode() != NM_Standalone) RepMoveFlags = (bCrouched ? 1 : 0) | (bBlocking ? 2 : 0) | (bRolling ? 4 : 0) | (bSliding ? 8 : 0) | (bClimbing ? 16 : 0) | (bSwinging ? 32 : 0) | (bSideways ? 64 : 0) | (bFishing ? 128 : 0);
	if (bFaceCam && !bBackOrient) { bBackOrient = true; bBackSavedOrient = Move->bOrientRotationToMovement; Move->bOrientRotationToMovement = false; }
	else if (!bFaceCam && bBackOrient && !bRolling && !bSliding) { bBackOrient = false; Move->bOrientRotationToMovement = bBackSavedOrient; }
	if (bFaceCam && GetController() && !TurnLocked() && !ShotSideOn())   // turn to the camera quickly but smoothly (about 0.15 s for a quarter turn; not in a smash attack's swipe and end lag)
	{
		const FRotator Goal(0.f, GetController()->GetControlRotation().Yaw, 0.f);
		FRotator Now = FMath::RInterpConstantTo(GetActorRotation(), Goal, Dt, 640.f);
		if (bAttacking)   // (in a swing the body settles onto the camera's heading over the last 20 degrees or so, instead of stopping dead in a frame)
		{
			const float Gap = FRotator::NormalizeAxis(Goal.Yaw - GetActorRotation().Yaw);
			const float Eased = Gap * (1.f - FMath::Exp(-30.f * Dt));
			Now.Yaw = GetActorRotation().Yaw + FMath::Clamp(Eased, -640.f * Dt, 640.f * Dt);
		}
		SetActorRotation(Now);
	}
	const float StanceFactor = 1.f;
	const float ShieldMove = (Skills && Skills->Worn[JeebItems::K_Shield]) ? FMath::Min(1.f, JeebItems::ShieldMoveMul(JeebItems::StyleOf(Skills->Worn[JeebItems::K_Shield]))) : 1.f;   // tower: slower; nothing beats a walk
	// Strafe mode works like Fortnite: you can only sprint while heading roughly forward (within about 45 degrees of where
	// you face). Sidestepping and backing up stay at normal speed even with sprint held, and backing up is a bit slower
	// (full speed ahead, 90% sideways, 75% straight back). Read from the knight's actual acceleration, so the server agrees.
	// The sprint fades in rather than switching: none at 60 degrees off straight ahead, all of it within about 20 degrees,
	// and the change itself eases over a fraction of a second.
	float StrafeMul = 1.f;
	float WantSprintFrac = 1.f;
	if (bFaceCam && !bStance)
	{
		const FVector Acc = Move->GetCurrentAcceleration().GetSafeNormal2D();
		if (!Acc.IsNearlyZero())
		{
			const float Fw = FVector::DotProduct(Acc, GetActorForwardVector().GetSafeNormal2D());
			WantSprintFrac = FMath::SmoothStep(0.5f, 0.94f, Fw);
			StrafeMul = Fw >= 0.f ? FMath::Lerp(0.9f, 1.f, Fw) : FMath::Lerp(0.9f, 0.75f, -Fw);
		}
	}
	UKnightMovement* KM = KnightMove();
	// (2026-11-18 night: the eased shares are advanced inside each move now, UKnightMovement::UpdateCharacterStateBeforeMovement, so the
	// client and the server agree move by move; this frame reads them. Without the knight's own movement component, as before.)
	if (KM) StrafeSprint = KM->MoveStrafeSprint;
	else StrafeSprint = FMath::FInterpTo(StrafeSprint, WantSprintFrac, Dt, 5.f);
	// Heavy armour slows him on foot (JeebItems::WeightSpeedMul; Worn reaches the owner's machine, so it predicts the same)
	const float Burden = (!bMounted && Skills) ? JeebItems::WeightSpeedMul(Skills) : 1.f;
	const float RunSpeed = bWantSprint ? FMath::Lerp(Walk_, Sprint_, StrafeSprint) : Walk_;
	const float BaseSpeed = bBackStep ? 0.5f * Walk_ : bMounted ? HorseSpeedNow
	                                 : (bStance ? Walk_ * StanceFactor * ShieldMove : ((bCrouched || bBlocking) ? CrouchSpeed : RunSpeed * StrafeMul)) * ((!bMounted && GetWorld()->GetTimeSeconds() < SpeedUntil) ? SpeedPotionMul : 1.f)   // swiftness potion
	                                 * ((!bMounted && Skills) ? JeebItems::CombinedMods(Skills).SpeedMul : 1.f)   // the Red Helm Brush
	                                 * Burden;                                                                    // heavy armour
	if (bFalling && !bSpecial && !bAirLaunch)   // (not a troll's hop or charged jump: KnightCharacterTroll.cpp)
	{
		AirSpeedMul = AirMul;
		const float AirCap = BaseSpeed * AirMul;
		FVector Horizontal(Move->Velocity.X, Move->Velocity.Y, 0.f);
		const float HSpeed = Horizontal.Size();
		if (HSpeed > AirCap)
		{
			const float NewSpeed = FMath::FInterpConstantTo(HSpeed, AirCap, Dt, 1500.f); // about 0.2 s to go from a sprint to the air speed
			Horizontal *= NewSpeed / HSpeed;
			Move->Velocity.X = Horizontal.X;
			Move->Velocity.Y = Horizontal.Y;
		}
	}
	else if (!bFalling)
	{
		AirSpeedMul = FMath::FInterpTo(AirSpeedMul, 1.f, Dt, 6.f); // speeding back up after landing, as before
	}
	if (KM) AirSpeedMul = KM->MoveAirMul;   // (advanced per move: see above)
	Move->MaxWalkSpeed = bSpecial ? SpecialSpeed : BaseSpeed * AirSpeedMul;
	// The sword's smash attack: charging walks at half the walking speed (never sprinting); the swipe and the end lag don't move
	if (!bSpecial && !bMounted && Smash == ESmash::Charging) Move->MaxWalkSpeed = 0.5f * Walk_ * Burden * AirSpeedMul;
	else if (!bSpecial && !bMounted && (Bow == EBow::Drawing || Bow == EBow::Recover || (Bow == EBow::Reload && !bWantSprint))) Move->MaxWalkSpeed = BowWalkShare() * Walk_ * Burden * AirSpeedMul;   // drawing a bow: half the walking speed
	else if (!bSpecial && !bMounted && bDrinking) Move->MaxWalkSpeed = JeebTune::V().DrinkWalk * Walk_ * Burden * AirSpeedMul;   // drinking: a slow walk
	else if (!bSpecial && !bMounted && (Smash == ESmash::EndLag || Fish == 1 || (Fish >= 2 && FishCastT < 0.7f))) Move->MaxWalkSpeed = 0.f;   // (2026-12-09: nor while he winds up and whips a fishing cast: his feet are planted)
	// No wind-up when starting to walk: on the ground and below walking speed the knight gets there at once; above it (walk
	// to sprint) the usual acceleration keeps the sprint's ramp. Worked out from the velocity, so the server agrees.
	// (2026-11-18 night: inside each move now, UKnightMovement::GetMaxAcceleration; the member below is only what this frame saw, for logs.)
	const float WalkCap = FMath::Min(Move->MaxWalkSpeed, BaseSpeed > Walk_ * Burden ? Walk_ * Burden * AirSpeedMul : Move->MaxWalkSpeed);
	Move->MaxAcceleration = (!bFalling && !bSpecial && !bMounted && Move->Velocity.Size2D() < WalkCap - 5.f) ? WalkAccel : SprintAccel;
	// What the moves need to work out his speed and start-up push themselves (KnightMovement.h, FSpeedRule). The plain run / sprint is the
	// only speed that changes from move to move (with the push's direction, Shift and the eased shares); every other case keeps the
	// MaxWalkSpeed set above, which follows states the server already decides.
	if (KM)
	{
		const bool bOverride = Fish == 1 || (Fish >= 2 && FishCastT < 0.7f) || Smash == ESmash::Charging || Smash == ESmash::EndLag || Bow == EBow::Drawing || Bow == EBow::Recover || (Bow == EBow::Reload && !bWantSprint) || bDrinking;
		UKnightMovement::FSpeedRule& R = KM->SpeedRule;
		R.bByMove = !bSpecial && !bMounted && !bBackStep && !bStance && !bCrouched && !bBlocking && !bOverride;
		R.bStrafe = bFaceCam && !bStance;
		R.bSprintOk = !bMounted && !bCrouched && !bBlocking && !bExhausted;   // (Shift itself comes with each move: FLAG_Custom_1)
		R.bAccelRule = !bSpecial && !bMounted;
		R.Walk = Walk_;
		R.Sprint = Sprint_;
		R.K = ((GetWorld()->GetTimeSeconds() < SpeedUntil) ? SpeedPotionMul : 1.f) * (Skills ? JeebItems::CombinedMods(Skills).SpeedMul : 1.f) * Burden;
		R.WalkCapBase = Walk_ * Burden;
		R.AirMul = AirMul;
	}
	return bFaceCam;
}
