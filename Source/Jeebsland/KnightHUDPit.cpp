// Steele Creek's pit on the screen (2026-11-29, PitFight.h): the queue position, the wager picker in the gate (the wheel picks, E locks),
// the match line while fighting and the result. Everything shown is the server's replicated word; the picker only asks (ServerPit).
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "PitFight.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"

void AKnightHUD::DrawPit(AKnightCharacter* K)
{
	if (!K || !Canvas) return;
	const ASteelePit* P = ASteelePit::Get(GetWorld());
	if (!P) return;
	const int32 Slot = P->SlotOf(K), QPos = P->QueuePos(K);
	const float Dist = FVector::Dist2D(K->GetActorLocation(), P->Centre());
	if (Slot < 0 && QPos == 0 && Dist > 4000.f) return;
	const float Sc = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
	const FLinearColor Ivory(0.96f, 0.92f, 0.82f, 1.f), Gold(1.f, 0.8f, 0.35f, 1.f), Dim(0.75f, 0.72f, 0.65f, 1.f);
	auto Panel = [&](float W, float H, float Y) { const float X = (Canvas->ClipX - W) * 0.5f; DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), X, Y, W, H); DrawRect(FLinearColor(0.55f, 0.35f, 0.15f, 0.9f), X, Y, W, 2.f * Sc); return X; };
	auto Line = [&](const FString& T, float Y, const FLinearColor& Col, float S = 1.f) { float W, H; HDTextSize(T, W, H, nullptr, S * Sc); HDText(T, Col, (Canvas->ClipX - W) * 0.5f, Y, nullptr, S * Sc); return H; };
	const float Top = Canvas->ClipY * 0.22f;
	const EPitPhase Ph = P->PhaseNow();
	const int32 Left = FMath::CeilToInt(P->SecondsLeft());
	if (Slot >= 0 && Ph == EPitPhase::Wager)
	{
		// the picker: the wheel changes the amount (Shift x10), E locks it in
		const bool bLocked = P->LockedOf(Slot);
		const int32 Have = K->GetSkills() ? K->GetSkills()->GetIngots() : 0;
		if (!bLocked)
		{
			if (APlayerController* PC = Cast<APlayerController>(K->GetController()))
			{
				const int32 Step = PC->IsInputKeyDown(EKeys::LeftShift) ? 100 : 10;
				const int32 Was = K->PitPick;
				if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) K->PitPick += Step;
				if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) K->PitPick -= Step;
				K->PitPick = FMath::Clamp(K->PitPick, 0, Have);
				if (K->PitPick != Was) K->ServerPit(uint8(EPitOp::Wager), K->PitPick);
			}
		}
		const float X = Panel(520.f * Sc, 150.f * Sc, Top);
		float Y = Top + 10.f * Sc;
		Y += Line(FString::Printf(TEXT("YOUR GATE   %d s"), Left), Y, Gold, 1.2f);
		Y += Line(FString::Printf(TEXT("Wager: %d ingots   (you carry %d)"), bLocked ? P->WagerOf(Slot) : K->PitPick, Have), Y + 4.f * Sc, Ivory, 1.1f) + 4.f * Sc;
		Y += Line(bLocked ? FString(TEXT("Locked in. The lower wager is the stake.")) : FString(TEXT("Wheel: +/- 10 (Shift: 100)    E: lock in")), Y + 4.f * Sc, Dim) + 4.f * Sc;
		Line(FString::Printf(TEXT("%s is %s"), *P->LastResult().Replace(TEXT(" vs "), TEXT(" / ")), P->LockedOf(1 - Slot) ? TEXT("- your opponent has locked in") : TEXT("- your opponent is choosing")), Y + 4.f * Sc, Dim, 0.9f);
		(void)X;
		return;
	}
	if (Slot >= 0 && Ph == EPitPhase::Fight)
	{
		Panel(420.f * Sc, 44.f * Sc, 60.f * Sc);
		Line(P->GetStake() > 0 ? FString::Printf(TEXT("FIGHT!  Pot %d ingots   %d:%02d"), P->GetStake() * 2, Left / 60, Left % 60) : FString::Printf(TEXT("FIGHT!  For honour   %d:%02d"), Left / 60, Left % 60), 66.f * Sc, Gold, 1.1f);
		return;
	}
	if (Ph == EPitPhase::Over && (Slot >= 0 || Dist < 3000.f) && !P->LastResult().IsEmpty())
	{
		Panel(560.f * Sc, 44.f * Sc, 60.f * Sc);
		Line(P->LastResult(), 66.f * Sc, Gold, 1.05f);
		return;
	}
	if (Slot >= 0)   // holding the ring between matches
	{
		Panel(520.f * Sc, 44.f * Sc, 60.f * Sc);
		Line(P->ChampionSlot() == Slot ? FString::Printf(TEXT("Champion (%d in a row). Waiting for a challenger. E: leave"), P->ChampionWins()) : FString(TEXT("Waiting for a challenger. E: leave the pit")), 68.f * Sc, Ivory);
		return;
	}
	if (QPos > 0)
	{
		Panel(380.f * Sc, 40.f * Sc, 60.f * Sc);
		Line(FString::Printf(TEXT("Pit queue: %d of %d"), QPos, P->QueueLen()), 66.f * Sc, Ivory, 1.05f);
		return;
	}
	if (Ph == EPitPhase::Fight && Dist < 3000.f)
	{
		Panel(420.f * Sc, 40.f * Sc, 60.f * Sc);
		Line(FString::Printf(TEXT("Pit fight: pot %d ingots"), P->GetStake() * 2), 66.f * Sc, Dim);
	}
}
