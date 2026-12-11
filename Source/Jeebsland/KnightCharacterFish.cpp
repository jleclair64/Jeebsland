// The fishing cast and frog bait (2026-12-09, owner: "The fishing rod is swung like a sword. Can you fix this so it instead does a casting
// motion? ... hold down longer to cast further, and aim where they are casting, similar to how the bow works ... frogs to be used as bait
// ... caught with E ... a frog to last 3-5 fish"). Docs/FishingPlan.md has the rules.
//
// Who decides what: the player's machine only says "I pressed", "I let it down" and "I let go, toward here, with this much charge". The
// server keeps its own clock from the press, never grants more charge than it has seen, works out where the float lands from ITS copy of
// the knight, checks the water there, picks the fishing spot, hooks the frog and runs the bites (Pond.cpp). What everyone draws (the
// wind-up, the whip, the float and the line) comes from two replicated values, RepFish and RepFishFloat, and each machine's own clock.
#include "KnightCharacter.h"
#include "KnightDesign.h"
#include "Pond.h"
#include "Frogs.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "JeebWater.h"
#include "JeebTuning.h"
#include "Inventory.h"
#include "SkillComponent.h"
#include "Messages.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
bool JeebFishCastNetTest();   // (FishCastTest.cpp)
FString JeebFishCastDo();
#endif

namespace
{
	constexpr float WhipDelay = 0.12f;   // seconds from letting go to the float leaving the pole (the throw's release frame, KnightAnimatorFish.cpp)
	constexpr float MissSits = 0.5f, MissBack = 0.4f;
	constexpr int32 LineParts = 6;

	// Water a float can sit on at (X, Y): the same answer on every machine (JeebWater and the terrain are shared constants)
	bool SeaAt(float X, float Y, float& OutZ)
	{
		float S;
		if (!JeebWater::SurfaceAt(X, Y, S)) return false;
		if (S < JeebTerrain::HeightAt(X, Y) + 8.f) return false;   // (land stands above it)
		OutZ = S;
		return true;
	}
	// (2026-12-10) ...or a pond that is only a disc on a floor (MoveLab's): within 3 m of a pond fishing spot counts as its water
	bool WaterAt(const UWorld* W, float X, float Y, float& OutZ)
	{
		if (SeaAt(X, Y, OutZ)) return true;
		for (TActorIterator<AFishingSpot> It(W); It; ++It) if (!It->IsRiverSpot() && FVector::DistSquared2D(It->GetActorLocation(), FVector(X, Y, 0.f)) < 300.f * 300.f) { OutZ = It->GetActorLocation().Z; return true; }
		return false;
	}
	float CastDist(float Charge, int32 Tier)
	{
		const JeebTune::FValues& V = JeebTune::V();
		return FMath::Lerp(V.FishCastMin, V.FishCastMax + V.FishCastPerTier * float(FMath::Max(Tier, 0)), FMath::Clamp(Charge, 0.f, 1.f));
	}
	float FlightTime(float Dist) { return 0.35f + Dist / 2400.f; }
	// How near water a frog's place is (cm; under 0 on the water): the server's check that a frog could live there
	float FrogEdge(float X, float Y)
	{
		return FMath::Min(JeebWorld::WaterEdge(X, Y), float(FVector2D::Distance(FVector2D(X, Y), JeebTerrain::PondCenter())) - JeebTerrain::PondWaterR);
	}
	// (server) frogs caught lately, by where they live, and when each is back
	TArray<TPair<FVector, double>>& CaughtFrogs() { static TArray<TPair<FVector, double>> A; return A; }
}

bool AKnightCharacter::RodInHand() const { return SelectedKind() == JeebItems::K_Rod; }

float AKnightCharacter::FishChargeFrac() const
{
	return FMath::Clamp(FishWindT / FMath::Max(JeebTune::V().FishChargeTime, 0.05f), 0.f, 1.f);
}

FVector AKnightCharacter::RodTipWorld() const
{
	if (!WristR) return GetActorLocation() + GetActorForwardVector() * 150.f + GetActorRightVector() * 25.f + FVector(0.f, 0.f, 75.f);
	return WristR->GetComponentTransform().TransformPosition(KnightDesign::GripPos(false) + KnightDesign::BladeDir(1) * 128.f - KnightDesign::PivotPos(KnightDesign::P_WristR));
}

// (the player's own machine) where the float would land if he let go now: the camera's heading, as far as the charge throws it
bool AKnightCharacter::FishAimPoint(FVector& Out, int32& OutWhat) const
{
	OutWhat = 0;
	if (!Skills) return false;
	const float Yaw = (GetController() && !ShotSideOn()) ? GetController()->GetControlRotation().Yaw : GetActorRotation().Yaw;
	const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
	const int32 Id = Skills->Hotbar[0];
	const float Dist = CastDist(FishChargeFrac(), JeebItems::IsGear(Id) ? JeebItems::VariantOf(Id) : 0);
	const FVector Me = GetActorLocation();
	Out = FVector(Me.X + Dir.X * Dist, Me.Y + Dir.Y * Dist, 0.f);
	float Z;
	if (!WaterAt(GetWorld(), Out.X, Out.Y, Z)) { Out.Z = JeebTerrain::HeightAt(Out.X, Out.Y); return true; }
	Out.Z = Z;
	OutWhat = 1;
	const float Near = JeebTune::V().FishNear;
	for (TActorIterator<AFishingSpot> It(GetWorld()); It; ++It)
		if (FVector::DistSquared2D(It->GetActorLocation(), Out) < Near * Near) { OutWhat = 2; break; }
	return true;
}

void AKnightCharacter::SetFish(uint8 Phase)
{
	const uint8 Old = Fish;
	if (Phase >= 2 && Old < 2) { FishChargeAtCast = Old == 1 ? FishChargeFrac() : 1.f; FishCastT = 0.f; FishTipAtCast = FVector::ZeroVector; }
	if (Phase == 1 && Old != 1) FishWindT = 0.f;
	Fish = Phase;
	if (HasAuthority()) RepFish = Phase;
}

void AKnightCharacter::OnRep_Fish()
{
	if (HasAuthority()) return;
	if (IsLocallyControlled())
	{
		if (Fish == 4 && RepFish >= 2) { Fish = RepFish; return; }   // (the server's word on the cast we already threw: its clock keeps running)
		if (Fish == 1 && RepFish == 1) return;
		if (Fish == 1 && RepFish == 0 && FishWindT < 0.5f) return;   // (an older cast's end, arriving just after a new press)
		if (Fish == 4 && RepFish == 1) return;                        // (our own wind-up, confirmed after we let go)
	}
#if !UE_BUILD_SHIPPING
	if (!IsLocallyControlled() && !JeebFishCastDo().IsEmpty()) UE_LOG(LogTemp, Log, TEXT("JEEBCASTSEEN %s sees %s: cast phase %d, the float at %.0f %.0f %.0f"), *JeebFishCastDo(), *GetName(), RepFish, RepFishFloat.X, RepFishFloat.Y, RepFishFloat.Z);
#endif
	SetFish(RepFish);
}

void AKnightCharacter::ClientFishSync_Implementation(uint8 Phase)
{
	if (!HasAuthority()) SetFish(Phase);
}

// ---- the player's own machine: the left button ----
void AKnightCharacter::FishPress()
{
	if (Fish != 0 || !RodInHand() || !Skills) return;
	if (bAttacking || bKnockedDown || StunLeft > 0.f || bRolling || bSliding || bClimbing || InClimbMove() || bSitting || bMounted || bOnBroom || bDrinking || GetCharacterMovement()->IsFalling()) return;
	if (HasAuthority()) { DoFishWind(); return; }
	SetFish(1);
	Inv(EInvOp::FishWind);
}

void AKnightCharacter::FishCancel()
{
	if (Fish != 1) return;
	FishAutoCharge = -1.f;
	SetFish(0);
	if (!HasAuthority()) Inv(EInvOp::FishCancel);
}

void AKnightCharacter::FishRelease()
{
	if (Fish != 1) return;
	FishAutoCharge = -1.f;
	FVector At; int32 What = 0;
	if (!FishAimPoint(At, What)) { FishCancel(); return; }
	const float C = FishChargeFrac();
	if (HasAuthority()) { DoFishCast(At, C); return; }
	FishFloatLocal = At;
	SetFish(4);
	Inv(EInvOp::FishCast, FMath::RoundToInt(C * 1000.f), 0, 0, nullptr, At);
}

#if !UE_BUILD_SHIPPING
void AKnightCharacter::FishAutoCast(const FVector& At)
{
	if (Fish != 0 || !Skills) return;
	const int32 Id = Skills->Hotbar[0];
	const int32 Tier = JeebItems::IsGear(Id) ? JeebItems::VariantOf(Id) : 0;
	const float D = FVector::Dist2D(At, GetActorLocation());
	FishAutoCharge = FMath::Clamp((D - CastDist(0.f, Tier)) / FMath::Max(CastDist(1.f, Tier) - CastDist(0.f, Tier), 1.f), 0.f, 1.f);
	FishAutoAt = At;
	if (AController* C = GetController()) C->SetControlRotation(FRotator(0.f, (At - GetActorLocation()).Rotation().Yaw, 0.f));
	FishPress();
	if (Fish != 1) FishAutoCharge = -1.f;
	UE_LOG(LogTemp, Log, TEXT("JEEBCAST auto: %.0f cm away, charge %.2f, phase %d"), D, FishAutoCharge, Fish);
}
#endif

// ---- the server ----
void AKnightCharacter::DoFishWind()
{
	if (!HasAuthority()) return;
	if (Fish != 0 || !RodInHand() || ActiveNode.IsValid() || bAttacking || bKnockedDown || StunLeft > 0.f || bRolling || bSliding || bClimbing || InClimbMove() || bSitting || bMounted || bOnBroom || Health <= 0.f)
	{
		if (!IsLocallyControlled()) ClientFishSync(RepFish);
		return;
	}
	FishWindAt = GetWorld()->GetTimeSeconds();
	SetFish(1);
}

void AKnightCharacter::DoFishCast(const FVector& Toward, float Charge)
{
	if (!HasAuthority() || !Skills) return;
	if (Fish != 1 || !RodInHand()) { if (!IsLocallyControlled()) ClientFishSync(RepFish); return; }
	const JeebTune::FValues& V = JeebTune::V();
	// never more charge than the server has seen him hold (a little over, for the trip here)
	const float Seen = float(GetWorld()->GetTimeSeconds() - FishWindAt) / FMath::Max(V.FishChargeTime, 0.05f) + 0.15f;
	const float C = FMath::Clamp(FMath::Min(Charge, Seen), 0.f, 1.f);
	const int32 Id = Skills->Hotbar[0];
	const float Dist = CastDist(C, JeebItems::IsGear(Id) ? JeebItems::VariantOf(Id) : 0);
	// only the heading comes from the player; the distance is the charge's, measured from where the server has him
	const FVector Me = GetActorLocation();
	FVector Dir = FVector(Toward.X - Me.X, Toward.Y - Me.Y, 0.f).GetSafeNormal();
	if (Dir.IsNearlyZero()) Dir = GetActorForwardVector().GetSafeNormal2D();
	FVector Land(Me.X + Dir.X * Dist, Me.Y + Dir.Y * Dist, 0.f);
	float Z = 0.f;
	const bool bWater = WaterAt(GetWorld(), Land.X, Land.Y, Z);
	Land.Z = bWater ? Z : JeebTerrain::HeightAt(Land.X, Land.Y);
	RepFishFloat = Land;
	FishFloatShown = Land;
	SetActorRotation(FRotator(0.f, Dir.Rotation().Yaw, 0.f));
	auto Miss = [&](const TCHAR* Why)
	{
		Skills->Say(2.5f, FColor::Orange, Why);
		SetFish(3);
		UE_LOG(LogTemp, Log, TEXT("JEEBCAST miss: charge %.2f (asked %.2f, seen %.2f), %.0f cm, at %.0f %.0f: %s"), C, Charge, Seen, Dist, Land.X, Land.Y, Why);
	};
	if (!bWater) { Miss(TEXT("Your float lands on dry ground. Aim at the water.")); return; }
	AFishingSpot* Best = nullptr; float BestD = V.FishNear; bool bTaken = false;
	for (TActorIterator<AFishingSpot> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), Land);
		if (D >= V.FishNear) continue;
		if (It->IsBeingGathered()) { bTaken = true; continue; }
		if (D < BestD) { BestD = D; Best = *It; }
	}
	if (!Best) { Miss(bTaken ? TEXT("Someone is already fishing these ripples.") : TEXT("Nothing is biting there. Cast near the ripples.")); return; }
	// a frog on the hook: the next one from the pack when the last is used up
	if (BaitLeft == 0 && Skills->RemoveItems(JeebItems::MaterialId(EItemType::Frog), 1))
	{
		BaitLeft = uint8(FMath::RandRange(FMath::RoundToInt(V.FrogFishMin), FMath::Max(FMath::RoundToInt(V.FrogFishMin), FMath::RoundToInt(V.FrogFishMax))));
		Skills->Say(3.f, FColor(150, 220, 110), TEXT("You hook a frog. The fish will like that."));
		UE_LOG(LogTemp, Log, TEXT("JEEBBAIT hooked a frog: good for %d fish, %d frogs left in the pack"), BaitLeft, Skills->CountItem(JeebItems::MaterialId(EItemType::Frog)));
	}
	SetFish(2);
	Best->CastAt(this, Land, 1.f - V.FishAimBonus * (1.f - BestD / FMath::Max(V.FishNear, 1.f)));
	if (ActiveNode.Get() != Best) { SetFish(3); return; }   // (refused: the level, the pack ... it said why)
	UE_LOG(LogTemp, Log, TEXT("JEEBCAST charge %.2f (asked %.2f, seen %.2f), %.0f cm, float at %.0f %.0f, %.0f cm from the ripples, bait %d"), C, Charge, Seen, Dist, Land.X, Land.Y, BestD, BaitLeft);
}

void AKnightCharacter::FishBaitUsed()
{
	if (!HasAuthority() || BaitLeft == 0) return;
	--BaitLeft;
	UE_LOG(LogTemp, Log, TEXT("JEEBBAIT a fish on the frog: %d left on it"), BaitLeft);
	if (BaitLeft == 0 && Skills) Skills->Say(3.f, FColor::Orange, Skills->CountItem(JeebItems::MaterialId(EItemType::Frog)) > 0 ? TEXT("Your frog is used up. The next cast hooks another.") : TEXT("Your frog is used up. Catch more by the water (E)."));
}

void AKnightCharacter::FishBiteShown() { FishBiteLocalAt = GetWorld()->GetTimeSeconds(); }

// ---- frogs ----
bool AKnightCharacter::FrogInReach(FVector& OutHome, FVector& OutPos) const
{
	const AFrogs* F = AFrogs::Get(GetWorld());
	return F && F->CatchTarget(GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), JeebTune::V().FrogReach, OutHome, OutPos);
}

// (server) The frogs are drawn only on players' machines, so the server cannot see the frog. It checks what it can: he is near where that
// frog lives, frogs can live there (by the water), that frog was not caught lately, he is not catching faster than a hand can, the pack has room.
void AKnightCharacter::DoCatchFrog(const FVector& Home)
{
	if (!HasAuthority() || !Skills || Health <= 0.f || bKnockedDown || bMounted || bOnBroom || InClimbMove()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastFrogCatch < 0.6) return;
	const JeebTune::FValues& V = JeebTune::V();
	if (FVector::Dist2D(Home, GetActorLocation()) > V.FrogReach + 650.f || FMath::Abs(Home.Z - GetActorLocation().Z) > 400.f)   // (it may have hopped a few times from home before he got it)
	{
		UE_LOG(LogTemp, Log, TEXT("JEEBFROG refused: the frog of %.0f %.0f is %.0f cm from %s"), Home.X, Home.Y, FVector::Dist2D(Home, GetActorLocation()), *GetName());
#if !UE_BUILD_SHIPPING
		if (JeebFishCastNetTest() && FrogEdge(Home.X, Home.Y) < 500.f)   // (the online test only: refused, then stood beside that frog so the next ask is a fair one)
		{
			++FishNetRefused;
			TeleportTo(FVector(Home.X + 150.f, Home.Y, FMath::Max(JeebTerrain::HeightAt(Home.X + 150.f, Home.Y), float(Home.Z)) + 120.f), GetActorRotation(), false, true);
		}
#endif
		return;
	}
	if (FrogEdge(Home.X, Home.Y) > 500.f) return;
	TArray<TPair<FVector, double>>& Gone = CaughtFrogs();
	for (int32 i = Gone.Num() - 1; i >= 0; --i) if (Gone[i].Value < Now || Gone[i].Value > Now + 3600.0) Gone.RemoveAtSwap(i);
	for (const TPair<FVector, double>& G : Gone) if (FVector::DistSquared2D(G.Key, Home) < 15.f * 15.f) { Skills->Say(2.f, FColor::Orange, TEXT("That frog slips away.")); return; }
	const int32 FrogId = JeebItems::MaterialId(EItemType::Frog);
	if (!Skills->AddInvItem(FrogId, 1)) { Skills->Say(3.f, FColor::Red, TEXT("Your inventory is full!")); return; }
	LastFrogCatch = Now;
	Gone.Add(TPair<FVector, double>(Home, Now + V.FrogBackAfter));
	Skills->Say(2.f, FColor(150, 220, 110), FString::Printf(TEXT("You catch a frog. (%d)"), Skills->CountItem(FrogId)));
	UE_LOG(LogTemp, Log, TEXT("JEEBFROG caught at %.0f %.0f by %s: %d in the pack"), Home.X, Home.Y, *GetName(), Skills->CountItem(FrogId));
	MulticastFrogCaught(Home, V.FrogBackAfter);
}

void AKnightCharacter::MulticastFrogCaught_Implementation(FVector_NetQuantize Home, float Seconds)
{
	if (AFrogs* F = AFrogs::Get(GetWorld())) F->MarkCaught(Home, Seconds);
}

// ---- every frame, every machine ----
void AKnightCharacter::TickFish(float Dt)
{
	if (Fish == 1) FishWindT += Dt;
	else if (Fish >= 2) FishCastT += Dt;
	const bool bCannot = !RodInHand() || bKnockedDown || StunLeft > 0.f || bRolling || bSliding || bClimbing || InClimbMove() || bSitting || bMounted || bOnBroom || Health <= 0.f;
	if (HasAuthority())
	{
		if (Fish == 1 && (bCannot || GetWorld()->GetTimeSeconds() - FishWindAt > 30.0)) SetFish(0);
		else if (Fish == 3 && FishCastT > WhipDelay + FlightTime(FVector::Dist2D(RepFishFloat, GetActorLocation())) + MissSits + MissBack) SetFish(0);
		else if (Fish == 2 && !ActiveNode.IsValid()) SetFish(0);   // (the cast is over: caught, got away, walked off)
	}
	else if (IsLocallyControlled())
	{
		if (Fish == 1 && (bCannot || IsUIOpen())) FishCancel();
		else if (Fish == 4 && FishCastT > 1.5f) SetFish(RepFish);   // (no word from the server: whatever it has)
	}
#if !UE_BUILD_SHIPPING
	if (FishAutoCharge >= 0.f && Fish == 1 && IsLocallyControlled() && FishWindT >= FishAutoCharge * JeebTune::V().FishChargeTime)
	{
		if (AController* C = GetController()) C->SetControlRotation(FRotator(0.f, (FishAutoAt - GetActorLocation()).Rotation().Yaw, 0.f));
		FishRelease();
	}
#endif
	TickFishCastTest(Dt);   // (the online test: FishCastTest.cpp)
	if (!IsNetMode(NM_DedicatedServer)) FishDraw(Dt);
}

// The float and the line, on every player's machine, for every knight in sight: hanging from the tip while he winds up, flying out in an arc
// after the whip, sitting on the water where the server said. Each piece is its own small mesh moved by its transform, so TSR has motion
// vectors for it (a mesh rebuilt each frame has none and smears).
void AKnightCharacter::FishDraw(float Dt)
{
	const bool bOwn = IsLocallyControlled();
	const bool bWant = Fish != 0 && RodInHand() && !IsHidden();
	if (!bWant)
	{
		if (FishFloatTop && FishFloatTop->IsVisible())
		{
			FishFloatTop->SetVisibility(false); FishFloatLow->SetVisibility(false);
			for (UStaticMeshComponent* L : FishLine) if (L) L->SetVisibility(false);
		}
		return;
	}
	if (!FishFloatTop)
	{
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/M_Color.M_Color"));
		auto Make = [&](UStaticMesh* Shape, const FLinearColor& Col)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Shape);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(GetRootComponent());
			C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true); C->SetUsingAbsoluteScale(true);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(false);
			C->bAffectDistanceFieldLighting = false;
			C->bAffectDynamicIndirectLighting = false;
			C->RegisterComponent();
			if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, Base)) M->SetVectorParameterValue(TEXT("Color"), Col);
			return C;
		};
		FishFloatTop = Make(Sphere, FLinearColor(0.85f, 0.08f, 0.06f));
		FishFloatLow = Make(Sphere, FLinearColor(0.92f, 0.90f, 0.84f));
		for (int32 i = 0; i < LineParts; ++i) FishLine.Add(Make(Cyl, FLinearColor(0.88f, 0.88f, 0.82f)));
	}
	const FVector Tip = RodTipWorld();
	const FVector Target = (bOwn && Fish == 4) ? FishFloatLocal : FVector(RepFishFloat);
	if (Fish >= 2) FishFloatShown = Target;
	const float Now = GetWorld()->GetTimeSeconds();
	FVector Float = Tip - FVector(0.f, 0.f, 42.f);   // hanging from the tip (the wind-up, and until the whip lets it go)
	float Sag = 0.f;
	bool bShow = true;
	if (Fish >= 2 && FishCastT >= WhipDelay)
	{
		if (FishTipAtCast.IsZero()) FishTipAtCast = Tip - FVector(0.f, 0.f, 20.f);
		const FVector On = Target + FVector(0.f, 0.f, 5.f);
		const float Dist = FVector::Dist2D(FishTipAtCast, On);
		const float Fly = FlightTime(Dist);
		const float T = FishCastT - WhipDelay;
		auto Arc = [&](const FVector& A, const FVector& B, float U) { FVector P = FMath::Lerp(A, B, U); P.Z += 4.f * U * (1.f - U) * (70.f + 0.10f * Dist); return P; };
		if (T < Fly) { Float = Arc(FishTipAtCast, On, T / Fly); Sag = 0.04f; }
		else
		{
			const float Since = T - Fly;
			if (Fish == 3 && Since > MissSits)
			{
				const float U = FMath::Clamp((Since - MissSits) / MissBack, 0.f, 1.f);   // reeled straight back
				Float = Arc(On, Tip - FVector(0.f, 0.f, 42.f), FMath::SmoothStep(0.f, 1.f, U));
				Sag = 0.03f;
				bShow = U < 1.f;
			}
			else
			{
				// on the water: a plop as it lands, then bobbing; a bite pulls it under, shaking (the player's own machine knows the bite)
				const float Plop = -9.f * FMath::Exp(-Since * 5.f) * FMath::Cos(Since * 13.f);
				const float SinceBite = float(Now - FishBiteLocalAt);
				const float Dip = (bOwn && SinceBite >= 0.f && SinceBite < 0.9f) ? -14.f * FMath::Sin(FMath::Min(SinceBite / 0.12f, 1.f) * HALF_PI) + 2.5f * FMath::Sin(SinceBite * 45.f) : 0.f;
				Float = On + FVector(0.f, 0.f, 2.5f * FMath::Sin(Now * 3.f + On.X * 0.01f) + Plop + Dip);
				Sag = Dip < -1.f ? 0.01f : FMath::Lerp(0.04f, 0.10f, FMath::Clamp(Since / 1.2f, 0.f, 1.f));   // the line settles slack, and snaps tight on a bite
			}
		}
	}
	if (FishFloatTop->IsVisible() != bShow)
	{
		FishFloatTop->SetVisibility(bShow); FishFloatLow->SetVisibility(bShow);
		for (UStaticMeshComponent* L : FishLine) L->SetVisibility(bShow);
	}
	if (!bShow) return;
	FishFloatTop->SetWorldLocation(Float + FVector(0.f, 0.f, 2.5f));
	FishFloatTop->SetWorldScale3D(FVector(0.085f, 0.085f, 0.085f));
	FishFloatLow->SetWorldLocation(Float - FVector(0.f, 0.f, 2.5f));
	FishFloatLow->SetWorldScale3D(FVector(0.10f, 0.10f, 0.10f));
	// the line: a few straight pieces along a sagging curve from the tip to the float
	const float Len = FVector::Dist(Tip, Float);
	auto Curve = [&](float S) { FVector P = FMath::Lerp(Tip, Float, S); P.Z -= 4.f * S * (1.f - S) * Sag * Len; return P; };
	for (int32 i = 0; i < LineParts; ++i)
	{
		const FVector A = Curve(float(i) / LineParts), B = Curve(float(i + 1) / LineParts);
		const FVector D = B - A;
		const float L = FMath::Max(float(D.Size()), 0.5f);
		FishLine[i]->SetWorldLocationAndRotation((A + B) * 0.5f, FRotationMatrix::MakeFromZ(D / L).Rotator());
		FishLine[i]->SetWorldScale3D(FVector(0.007f, 0.007f, L / 100.f));
	}
}
