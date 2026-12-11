// Online test of the fishing cast and frog bait (2026-12-09, Docs/FishingPlan.md; Tools/fishcast_net.sh). Non-Shipping only.
// The server (-FishCastNetTest) gives every player a pole and an empty pack and stands them side by side on a river bank at the first fishing
// spot. Player A's machine (-FishCastDo=A) catches a real frog of its own AFrogs with E's request (the first ask is from too far: the server
// must refuse it, and, in this test only, then stands him beside that frog), casts for real at the ripples (wind-up, let go), and reels at
// the bite. Player B's machine (-FishCastDo=B) sends one forged cast (full charge claimed with no hold) and logs what it sees of A.
// Read JEEBCASTTEST (the server's PASS/FAIL), JEEBCAST / JEEBBAIT / JEEBFROG (the server's decisions), JEEBCASTDO (A and B: what their own
// machines hold: frogs in the pack, fish left on the hook) and JEEBCASTSEEN (each machine: another knight's cast as it arrives).
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "Inventory.h"
#include "Pond.h"
#include "Frogs.h"
#include "Terrain.h"
#include "WorldMap.h"
#include "JeebProps.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"

#if !UE_BUILD_SHIPPING
namespace
{
	AFishingSpot* TestSpot(UWorld* W) { for (TActorIterator<AFishingSpot> It(W); It; ++It) if (It->IsRiverSpot()) return *It; return nullptr; }
	// the bank beside the spot: 3.5 m out from the river's middle line past the spot, Side cm along the bank
	FVector2D BankBy(const AFishingSpot* Spot, float Side, float& OutYaw)
	{
		const FVector2D Sp(Spot->GetActorLocation());
		FVector2D Near = Sp; float Best = 1.0e12f;
		for (const JeebWorld::FRiver& R : JeebWorld::Rivers()) for (const FVector2D& P : R.Pts) { const float D = FVector2D::DistSquared(P, Sp); if (D < Best) { Best = D; Near = P; } }
		const FVector2D Out = (Sp - Near).GetSafeNormal();
		OutYaw = FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X));
		return Sp + Out * 350.f + FVector2D(-Out.Y, Out.X) * Side;
	}
	int32 FishCount(const USkillComponent* Sk) { int32 N = 0; for (const FInvSlot& S : Sk->Slots) if (JeebProps::IsFishItem(S.Id)) N += S.Count; return N; }
}

bool JeebFishCastNetTest() { static const bool b = FParse::Param(FCommandLine::Get(), TEXT("FishCastNetTest")); return b; }
FString JeebFishCastDo() { static const FString S = []() { FString V; FParse::Value(FCommandLine::Get(), TEXT("FishCastDo="), V); return V; }(); return S; }
#endif

void AKnightCharacter::TickFishCastTest(float Dt)
{
#if !UE_BUILD_SHIPPING
	if (!Skills) return;
	const int32 FrogId = JeebItems::MaterialId(EItemType::Frog);
	// ---- the server ----
	if (HasAuthority() && JeebFishCastNetTest() && GetNetMode() != NM_Standalone && !IsLocallyControlled())
	{
		static int32 Joined = 0, Passes = 0, Fails = 0;
		auto Check = [&](bool bOk, const FString& What) { UE_LOG(LogTemp, Log, TEXT("JEEBCASTTEST %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); (bOk ? Passes : Fails)++; };
		FishNetT += Dt;
		AFishingSpot* Spot = TestSpot(GetWorld());
		if (!Spot) return;
		auto StandAtBank = [&]()
		{
			float Yaw = 0.f;
			const FVector2D P = BankBy(Spot, FishNetWho * 260.f, Yaw);
			TeleportTo(FVector(P.X, P.Y, JeebTerrain::HeightAt(P.X, P.Y) + 120.f), FRotator(0.f, Yaw, 0.f), false, true);
			if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->SetControlRotation(FRotator(-5.f, Yaw, 0.f));
		};
		switch (FishNetStage)
		{
		case 0:
			if (FishNetT < 8.f) return;
			FishNetWho = Joined++;
			for (FInvSlot& S : Skills->Slots) S = FInvSlot();
			Skills->Hotbar[0] = JeebItems::GearId(JeebItems::K_Rod, 0); Skills->SetSelected(0);
			RefreshEquipment();
			BaitLeft = 0;
			StandAtBank();
			UE_LOG(LogTemp, Log, TEXT("JEEBCASTTEST start: player %d at the river spot %.0f %.0f with a pole and an empty pack"), FishNetWho, Spot->GetActorLocation().X, Spot->GetActorLocation().Y);
			FishNetStage = FishNetWho == 0 ? 1 : 99;
			FishNetT = 0.f;
			return;
		case 1:   // A catches a frog
			if (Skills->CountItem(FrogId) < 1) { if (FishNetT > 120.f) { Check(false, TEXT("a frog was caught in time")); FishNetStage = 98; } return; }
			Check(true, FString::Printf(TEXT("the server put a frog in the pack (%d)"), Skills->CountItem(FrogId)));
			Check(FishNetRefused > 0, FString::Printf(TEXT("a frog asked for from too far was refused first (%d refusals)"), FishNetRefused));
			StandAtBank();
			FishNetStage = 2; FishNetT = 0.f;
			return;
		case 2:   // A casts: the frog goes on the hook
			if (BaitLeft == 0) { if (FishNetT > 60.f) { Check(false, TEXT("a cast hooked the frog in time")); FishNetStage = 98; } return; }
			FishNetBait = BaitLeft;
			Check(BaitLeft >= 3 && BaitLeft <= 5 && Skills->CountItem(FrogId) == 0, FString::Printf(TEXT("the cast hooked the frog: good for %d fish (3 to 5), %d left in the pack"), BaitLeft, Skills->CountItem(FrogId)));
			Check(Fish == 2 && ActiveNode.Get() == Spot && FVector::Dist2D(RepFishFloat, Spot->GetActorLocation()) < 700.f, FString::Printf(TEXT("the line is out: phase %d, the float %.0f cm from the ripples"), Fish, FVector::Dist2D(RepFishFloat, Spot->GetActorLocation())));
			FishNetStage = 3; FishNetT = 0.f;
			return;
		case 3:   // A lands a fish: one use of the frog gone
			if (FishCount(Skills) < 1) { if (FishNetT > 150.f) { Check(false, TEXT("a fish was landed in time")); FishNetStage = 98; } return; }
			Check(BaitLeft == FishNetBait - 1, FString::Printf(TEXT("a fish landed: the frog has %d fish left (was %d)"), BaitLeft, FishNetBait));
			Check(Fish == 0 || Fish == 2, FString::Printf(TEXT("the cast is over or cast again (phase %d)"), Fish));
			FishNetStage = 98;
			return;
		case 98:
			UE_LOG(LogTemp, Log, TEXT("JEEBCASTTEST DONE: %d passed, %d failed"), Passes, Fails);
			FishNetStage = 100;
			return;
		default: return;
		}
	}
	// ---- a player's own machine ----
	const FString Who = JeebFishCastDo();
	if (Who.IsEmpty() || !IsLocallyControlled() || HasAuthority()) return;
	FishNetT += Dt;
	if (FishNetT < (Who == TEXT("A") ? 50.f : 16.f)) return;   // (A waits until B has joined and stands beside him)
	static float Next = 0.f; static bool bForged = false, bAskedFar = false; static int32 LastSig = -1;
	if (FishNetT < Next) return;
	Next = FishNetT + 2.f;
	const int32 Frogs = Skills->CountItem(FrogId);
	const int32 Sig = Frogs * 1000 + BaitLeft * 100 + Fish * 10 + FishCount(Skills);
	if (Sig != LastSig) { LastSig = Sig; UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO %s sees on his own machine: %d frogs in the pack (the chip's number), %d fish left on the hook (its pips), cast phase %d, %d fish in the pack"), *Who, Frogs, BaitLeft, Fish, FishCount(Skills)); }
	AFishingSpot* Spot = TestSpot(GetWorld());
	if (!Spot) return;
	if (Who == TEXT("B"))
	{
		if (!bForged && FishNetT > 24.f)
		{
			bForged = true;
			Inv(EInvOp::FishWind);
			Inv(EInvOp::FishCast, 1000, 0, 0, nullptr, Spot->GetActorLocation());   // (a cheat: full charge claimed with no hold; the server must throw it only as far as it saw him hold)
			UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO B sent a forged cast: full charge, no hold"));
		}
		return;
	}
	if (FishCount(Skills) >= 1) return;   // (done)
	if (Frogs == 0 && BaitLeft == 0)
	{
		FVector Home, Pos;
		const AFrogs* F = AFrogs::Get(GetWorld());
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (F && !bAskedFar)
		{
			// The first ask must be from too far, whatever frogs live by the bank (the animals batch put more frogs by the river, one 4.6 m from
			// the test spot, inside the server's 9 m allowance, so "the nearest frog" was no longer too far). Look for one at least 15 m off.
			bool bFar = false;
			for (int32 Ring = 0; Ring < 3 && !bFar; ++Ring)
				for (int32 k = 0; k < 12 && !bFar; ++k)
				{
					const float R = 2000.f + 1500.f * Ring, Ang = k * PI / 6.f;
					const float X = Feet.X + R * FMath::Cos(Ang), Y = Feet.Y + R * FMath::Sin(Ang);
					if (F->CatchTarget(FVector(X, Y, JeebTerrain::HeightAt(X, Y)), 1400.f, Home, Pos) && FVector::Dist2D(Home, GetActorLocation()) > 1500.f) bFar = true;
				}
			bAskedFar = true;
			if (bFar)
			{
				UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO A asks for a far frog of %.0f %.0f, %.0f cm away (the server must refuse)"), Home.X, Home.Y, FVector::Dist2D(Home, GetActorLocation()));
				Inv(EInvOp::CatchFrog, 0, 0, 0, nullptr, Home);
				return;
			}
			UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO A: no frog 15 to 50 m off for the too-far ask"));
		}
		if (F && F->CatchTarget(Feet, 7000.f, Home, Pos))
		{
			UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO A asks for the frog of %.0f %.0f, now %.0f cm away"), Home.X, Home.Y, FVector::Dist2D(Pos, GetActorLocation()));
			Inv(EInvOp::CatchFrog, 0, 0, 0, nullptr, Home);
		}
		else UE_LOG(LogTemp, Log, TEXT("JEEBCASTDO A: no frog within 70 m yet"));
	}
	else if (Fish == 0 && FVector::Dist2D(GetActorLocation(), Spot->GetActorLocation()) < 900.f) FishAutoCast(Spot->GetActorLocation());
#endif
}
