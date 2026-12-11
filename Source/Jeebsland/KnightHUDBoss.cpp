// The cave troll's wide health bar across the top of the screen (2026-12-05, TrollBoss.h): shown to a player inside Trollmaw Cave while
// the boss is awake (and for a few seconds after he falls). Everything shown is the server's replicated word.
// (2026-12-07) the same bar for the quest bosses of The Deeps (QuestBoss.h) while you stand in their room: name banner as he wakes with
// the quest's title, one notch where his second phase begins, and a call-out under the bar (phase turn, "strike now" while he is weak).
// (2026-12-05b, the owner: "make the boss fight more similar to a boss") his name comes up big across the screen as he wakes and roars,
// the bar has a notch at each phase and names the phase (ANGERED, ENRAGED) with a call-out as it begins, and his fall gets a banner.
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "TrollBoss.h"
#include "QuestBoss.h"
#include "Caves.h"
#include "HealthComponent.h"
#include "JeebTuning.h"
#include "Deeds.h"
#include "Engine/Canvas.h"

void AKnightHUD::DrawBoss(AKnightCharacter* K)
{
	if (!K || !Canvas) return;
	// (2026-12-07) the quest bosses' bar (QuestBoss.h), when the troll's doesn't apply: the boss whose room you stand in
	auto QuestBar = [&]()
	{
		const AQuestBoss* Q = AQuestBoss::RoomOf(GetWorld(), K->GetActorLocation());
		if (!Q || !Q->Hp) return;
		const EQBState S = Q->StateNow();
		const float St = Q->StateTime();
		const bool bFallen = S == EQBState::Dead && St < 8.f;
		if (!Q->IsAwake() && !bFallen) return;
		const float Sc = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
		float X, Y, W, H;
		BossBarBox(X, Y, W, H);
		const float Frac = bFallen ? 0.f : FMath::Clamp(float(Q->Hp->Cur) / FMath::Max(1, Q->Hp->Max), 0.f, 1.f);
		const bool bTwo = Q->PhaseNow() >= 2 && !bFallen, bWeak = Q->IsWeak();
		const float Now = GetWorld()->GetTimeSeconds();
		const float Cy = Canvas->ClipY * 0.3f;
		// each boss's own colour: the Warden's ghostly teal, the Construct's violet, Grubnik's gold
		const EQBKind Kd = Q->KindNow();
		const FLinearColor Fill = Kd == EQBKind::Warden ? FLinearColor(0.2f, 0.62f, 0.66f, 1.f) : Kd == EQBKind::Gnawer ? FLinearColor(0.72f, 0.32f, 0.12f, 1.f) : Kd == EQBKind::Construct ? FLinearColor(0.52f, 0.3f, 0.8f, 1.f) : FLinearColor(0.82f, 0.6f, 0.14f, 1.f);
		if (S == EQBState::Wake)
		{
			const float A = FMath::Clamp(St / 0.5f, 0.f, 1.f) * FMath::Clamp((2.6f - St) / 0.6f, 0.f, 1.f);
			const FString Big = Q->BossName().ToUpper();
			float TW, TH; HDTextSize(Big, TW, TH, nullptr, 3.f * Sc);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0.f, Cy - 14.f * Sc, Canvas->ClipX, TH + 62.f * Sc);
			HDText(Big, FLinearColor(0.97f, 0.86f, 0.62f, A), (Canvas->ClipX - TW) * 0.5f, Cy, nullptr, 3.f * Sc);
			const FString Sub = Q->QuestTitle();
			float SW, SH; HDTextSize(Sub, SW, SH, nullptr, 1.2f * Sc);
			HDText(Sub, FLinearColor(0.85f, 0.8f, 0.72f, A), (Canvas->ClipX - SW) * 0.5f, Cy + TH + 6.f * Sc, nullptr, 1.2f * Sc);
		}
		if (bFallen)
		{
			const float A = FMath::Clamp((St - 0.8f) / 0.6f, 0.f, 1.f) * FMath::Clamp((8.f - St) / 1.f, 0.f, 1.f);
			const FString Big = FString::Printf(TEXT("%s DEFEATED"), *Q->BossName().ToUpper());
			float TW, TH; HDTextSize(Big, TW, TH, nullptr, 2.6f * Sc);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0.f, Cy - 14.f * Sc, Canvas->ClipX, TH + 28.f * Sc);
			HDText(Big, FLinearColor(1.f, 0.82f, 0.35f, A), (Canvas->ClipX - TW) * 0.5f, Cy, nullptr, 2.6f * Sc);
		}
		if (S == EQBState::Wake && St < 1.2f) return;
		const FString Call = Q->Callout();
		if (!Call.IsEmpty() && !bFallen)
		{
			const float A = S == EQBState::Phase ? FMath::Clamp(St / 0.3f, 0.f, 1.f) : 0.75f + 0.25f * FMath::Sin(Now * 8.f);
			float TW, TH; HDTextSize(Call, TW, TH, nullptr, 1.6f * Sc);
			HDText(Call, bWeak ? FLinearColor(1.f, 0.9f, 0.4f, A) : FLinearColor(1.f, 0.6f, 0.3f, A), (Canvas->ClipX - TW) * 0.5f, Y + H + 16.f * Sc, nullptr, 1.6f * Sc);
		}
		const FString QN = JeebDeeds::WithLevel(Q->BossName(), NAME_None);   // (its combat level, CombatLevels.csv)
		const FString Name = bFallen ? Q->BossName() + TEXT(" is beaten") : bTwo ? QN + TEXT("   -   ENRAGED") : QN;
		float TW, TH; HDTextSize(Name, TW, TH, nullptr, 1.25f * Sc);
		HDText(Name, bTwo ? FLinearColor(1.f, 0.6f, 0.4f, 1.f) : FLinearColor(0.96f, 0.92f, 0.82f, 1.f), (Canvas->ClipX - TW) * 0.5f, Y - TH - 4.f * Sc, nullptr, 1.25f * Sc);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.75f), X - 3.f * Sc, Y - 3.f * Sc, W + 6.f * Sc, H + 6.f * Sc);
		DrawRect(FLinearColor(0.07f, 0.06f, 0.08f, 0.9f), X, Y, W, H);
		const float Glow = bWeak ? 0.8f + 0.35f * FMath::Sin(Now * 10.f) : 1.f;   // (the bar pulses bright while he is open to hits)
		DrawRect(FLinearColor(Fill.R * Glow, Fill.G * Glow, Fill.B * Glow, 1.f), X, Y, W * Frac, H);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X, Y, W * Frac, H * 0.35f);
		const float P2 = FMath::Clamp(Q->PhaseShare(), 0.05f, 0.95f);
		DrawRect(FLinearColor(0.96f, 0.86f, 0.55f, 0.9f), X + W * P2 - 1.f * Sc, Y - 2.f * Sc, 2.f * Sc, H + 4.f * Sc);
	};
	const ATrollBoss* B = ATrollBoss::Get(GetWorld());
	if (!B || !B->Hp) { QuestBar(); return; }
	const EBossState S = B->StateNow();
	const float St = B->StateTime();
	const bool bFallen = S == EBossState::Dead && St < 8.f;
	if (!B->IsAwake() && !bFallen) { QuestBar(); return; }
	if (!JeebCaves::InBossCave(K->GetActorLocation())) { QuestBar(); return; }
	const float Sc = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
	float X, Y, W, H;
	BossBarBox(X, Y, W, H);
	const float Frac = bFallen ? 0.f : FMath::Clamp(float(B->Hp->Cur) / FMath::Max(1, B->Hp->Max), 0.f, 1.f);
	const int32 Ph = B->PhaseNow();
	const bool bRage = Ph >= 3 && !bFallen, bAngry = Ph == 2 && !bFallen;
	const float Now = GetWorld()->GetTimeSeconds();
	// the intro: his name across the middle of the screen as he wakes and roars, the quest's title under it
	if (S == EBossState::Wake)
	{
		const float A = FMath::Clamp(St / 0.5f, 0.f, 1.f) * FMath::Clamp((3.0f - St) / 0.6f, 0.f, 1.f);
		const FString Big = B->BossName().ToUpper();
		float TW, TH; HDTextSize(Big, TW, TH, nullptr, 3.f * Sc);
		const float Cy = Canvas->ClipY * 0.3f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0.f, Cy - 14.f * Sc, Canvas->ClipX, TH + 62.f * Sc);
		HDText(Big, FLinearColor(0.97f, 0.86f, 0.62f, A), (Canvas->ClipX - TW) * 0.5f, Cy, nullptr, 3.f * Sc);
		const FString Sub = TEXT("The Thing in Trollmaw Cave");
		float SW, SH; HDTextSize(Sub, SW, SH, nullptr, 1.2f * Sc);
		HDText(Sub, FLinearColor(0.85f, 0.8f, 0.72f, A), (Canvas->ClipX - SW) * 0.5f, Cy + TH + 6.f * Sc, nullptr, 1.2f * Sc);
	}
	// a new phase: a call-out under the bar while he roars
	if (S == EBossState::Enrage)
	{
		const float A = FMath::Clamp(St / 0.3f, 0.f, 1.f) * FMath::Clamp((2.6f - St) / 0.6f, 0.f, 1.f);
		const FString Msg = Ph >= 3 ? FString::Printf(TEXT("%s is ENRAGED!"), *B->BossName()) : FString::Printf(TEXT("%s is angered: watch the roof!"), *B->BossName());
		float TW, TH; HDTextSize(Msg, TW, TH, nullptr, 1.6f * Sc);
		HDText(Msg, FLinearColor(1.f, Ph >= 3 ? 0.4f : 0.7f, 0.25f, A), (Canvas->ClipX - TW) * 0.5f, Y + H + 16.f * Sc, nullptr, 1.6f * Sc);
	}
	// his fall: a banner
	if (bFallen)
	{
		const float A = FMath::Clamp((St - 0.8f) / 0.6f, 0.f, 1.f) * FMath::Clamp((8.f - St) / 1.f, 0.f, 1.f);
		const FString Big = FString::Printf(TEXT("%s DEFEATED"), *B->BossName().ToUpper());
		float TW, TH; HDTextSize(Big, TW, TH, nullptr, 2.6f * Sc);
		const float Cy = Canvas->ClipY * 0.3f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0.f, Cy - 14.f * Sc, Canvas->ClipX, TH + 28.f * Sc);
		HDText(Big, FLinearColor(1.f, 0.82f, 0.35f, A), (Canvas->ClipX - TW) * 0.5f, Cy, nullptr, 2.6f * Sc);
	}
	if (S == EBossState::Wake && St < 1.2f) return;   // (the bar comes in after his name)
	// the name over the bar
	const FString BN = JeebDeeds::WithLevel(B->BossName(), NAME_None);   // (his combat level, CombatLevels.csv)
	const FString Name = bFallen ? B->BossName() + TEXT(" is beaten") : (bRage ? BN + TEXT("   -   ENRAGED") : bAngry ? BN + TEXT("   -   ANGERED") : BN);
	float TW, TH; HDTextSize(Name, TW, TH, nullptr, 1.25f * Sc);
	HDText(Name, bRage ? FLinearColor(1.f, 0.45f, 0.3f, 1.f) : bAngry ? FLinearColor(1.f, 0.7f, 0.45f, 1.f) : FLinearColor(0.96f, 0.92f, 0.82f, 1.f), (Canvas->ClipX - TW) * 0.5f, Y - TH - 4.f * Sc, nullptr, 1.25f * Sc);
	// frame, back, fill
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.75f), X - 3.f * Sc, Y - 3.f * Sc, W + 6.f * Sc, H + 6.f * Sc);
	DrawRect(FLinearColor(0.16f, 0.05f, 0.04f, 0.9f), X, Y, W, H);
	const float Pulse = bRage ? 0.85f + 0.15f * FMath::Sin(Now * 6.f) : 1.f;
	DrawRect(bRage ? FLinearColor(0.95f * Pulse, 0.28f, 0.08f, 1.f) : FLinearColor(0.72f, 0.1f, 0.08f, 1.f), X, Y, W * Frac, H);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X, Y, W * Frac, H * 0.35f);
	// the notches where he turns angry, then enraged
	const float P2 = FMath::Clamp(JeebTune::V().BossPhase2At, 0.05f, 0.95f), P3 = FMath::Clamp(JeebTune::V().BossPhase3At, 0.02f, P2);
	for (const float At : { P2, P3 }) DrawRect(FLinearColor(0.96f, 0.86f, 0.55f, 0.9f), X + W * At - 1.f * Sc, Y - 2.f * Sc, 2.f * Sc, H + 4.f * Sc);
}

// Where the boss bar sits (also used by the quest tracker's test pictures, KnightHUDQuests.cpp).
// (the quest tracker hangs 380 px in from the right edge, KnightHUDQuests.cpp: keep the centred bar 16 px clear of it; at 720p the old bar ran under it, playtest 2026-12-05)
void AKnightHUD::BossBarBox(float& OutX, float& OutY, float& OutW, float& OutH) const
{
	const float Sc = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
	OutW = FMath::Max(240.f, FMath::Min(FMath::Min(Canvas->ClipX * 0.5f, 900.f * Sc), Canvas->ClipX - 2.f * 396.f));
	OutH = 20.f * Sc;
	OutX = (Canvas->ClipX - OutW) * 0.5f;
	OutY = 84.f * Sc;
}
