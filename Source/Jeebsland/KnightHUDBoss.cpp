// The cave troll's wide health bar across the top of the screen (2026-12-05, TrollBoss.h): shown to a player inside Trollmaw Cave while
// the boss is awake (and for a few seconds after he falls). Everything shown is the server's replicated word.
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "TrollBoss.h"
#include "Caves.h"
#include "HealthComponent.h"
#include "JeebTuning.h"
#include "Engine/Canvas.h"

void AKnightHUD::DrawBoss(AKnightCharacter* K)
{
	if (!K || !Canvas) return;
	const ATrollBoss* B = ATrollBoss::Get(GetWorld());
	if (!B || !B->Hp) return;
	const EBossState S = B->StateNow();
	const bool bFallen = S == EBossState::Dead && B->StateTime() < 6.f;
	if (!B->IsAwake() && !bFallen) return;
	if (!JeebCaves::InBossCave(K->GetActorLocation())) return;
	const float Sc = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
	const float W = FMath::Min(Canvas->ClipX * 0.5f, 900.f * Sc), H = 20.f * Sc;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = 84.f * Sc;
	const float Frac = bFallen ? 0.f : FMath::Clamp(float(B->Hp->Cur) / FMath::Max(1, B->Hp->Max), 0.f, 1.f);
	const bool bRage = B->IsEnraged() && !bFallen;
	// the name over the bar
	const FString Name = bFallen ? B->BossName() + TEXT(" is beaten") : (bRage ? B->BossName() + TEXT("   -   ENRAGED") : B->BossName());
	float TW, TH; HDTextSize(Name, TW, TH, nullptr, 1.25f * Sc);
	HDText(Name, bRage ? FLinearColor(1.f, 0.45f, 0.3f, 1.f) : FLinearColor(0.96f, 0.92f, 0.82f, 1.f), (Canvas->ClipX - TW) * 0.5f, Y - TH - 4.f * Sc, nullptr, 1.25f * Sc);
	// frame, back, fill
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.75f), X - 3.f * Sc, Y - 3.f * Sc, W + 6.f * Sc, H + 6.f * Sc);
	DrawRect(FLinearColor(0.16f, 0.05f, 0.04f, 0.9f), X, Y, W, H);
	const float Pulse = bRage ? 0.85f + 0.15f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.f) : 1.f;
	DrawRect(bRage ? FLinearColor(0.95f * Pulse, 0.28f, 0.08f, 1.f) : FLinearColor(0.72f, 0.1f, 0.08f, 1.f), X, Y, W * Frac, H);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X, Y, W * Frac, H * 0.35f);
	// the notch where he turns angry
	const float At = FMath::Clamp(JeebTune::V().BossPhase2At, 0.05f, 0.95f);
	DrawRect(FLinearColor(0.96f, 0.86f, 0.55f, 0.9f), X + W * At - 1.f * Sc, Y - 2.f * Sc, 2.f * Sc, H + 4.f * Sc);
}
