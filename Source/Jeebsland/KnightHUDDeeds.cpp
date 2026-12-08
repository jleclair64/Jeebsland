// Round 2 of progression on the screen (2026-12-08, Docs/Progression.md; the data and the server's side are Deeds.h):
//  - "Name (level N)" over other players and over foes and beasts, the level green, yellow or red against your own combat level;
//  - the journal's DEEDS tab (each region's Easy, Medium and Hard tasks, the reward, the claim with a skill picked for the candle);
//  - the journal's KEEPSAKES tab (every foe's, beast's and quest's items, found ones lit with how many);
//  - the "<REGION> DEEDS: EASY" title when a tier is done, and a small "New keepsake" note.
// Everything here reads state the server already sends; the only request is the claim (UDeedsComponent::AskClaim -> ServerClaim).
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "SkillGuide.h"
#include "QuestComponent.h"
#include "QuestData.h"
#include "Deeds.h"
#include "FoeData.h"
#include "FoeKnight.h"
#include "Goblins.h"
#include "TrollGuards.h"
#include "Deer.h"
#include "HealthComponent.h"
#include "Inventory.h"
#include "JeebTuning.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Components/CapsuleComponent.h"
#include "UnrealClient.h"

using namespace JeebDeeds;

namespace
{
	const FLinearColor DGold(1.f, 0.85f, 0.38f);
	const FLinearColor DIvory(0.96f, 0.93f, 0.86f);
	const FLinearColor DGrey(0.62f, 0.63f, 0.68f);
	const FLinearColor DHead(0.7f, 0.74f, 0.82f);
	const FLinearColor DGreen(0.55f, 0.85f, 0.55f);
	const FLinearColor PlayerNameCol(0.78f, 0.9f, 1.f);
	const FLinearColor FoeNameCol(1.f, 0.66f, 0.52f);

	// What a foe or beast is for its tag: the name players see, its key in CombatLevels.csv, and whether it should show now
	bool FoeTagOf(const AActor* A, FString& OutName, FName& OutKey, bool& bOutHidden)
	{
		bOutHidden = false;
		if (const AFoeKnight* F = Cast<AFoeKnight>(A))
		{
			if (F->bStill) return false;
			if (F->IsBandit() && JeebFoes::Foes().IsValidIndex(F->FoeKind())) { OutKey = JeebFoes::Foes()[F->FoeKind()].Key; OutName = F->FoeName(); }
			else OutKey = TEXT("PenKnight");
		}
		else if (const AGoblin* G = Cast<AGoblin>(A))
		{
			OutKey = TEXT("Goblin");
			const EGoblinState S = G->StateNow();
			bOutHidden = S == EGoblinState::Lurk || S == EGoblinState::Hide || S == EGoblinState::Dead;   // (a lurking goblin's tag would give him away)
		}
		else if (const ATrollGuard* T = Cast<ATrollGuard>(A)) { OutKey = TEXT("TrollGuard"); bOutHidden = T->IsDown(); }
		else if (const ADeer* D = Cast<ADeer>(A))
		{
			if (!JeebFoes::Animals().IsValidIndex(D->Kind())) return false;
			OutKey = JeebFoes::Animals()[D->Kind()].Key; OutName = JeebFoes::Animals()[D->Kind()].Name;
			bOutHidden = D->IsDown();
		}
		else return false;
		if (OutName.IsEmpty()) if (const FFoeLevel* L = FoeLevel(OutKey)) OutName = L->Name;
		return !OutName.IsEmpty();
	}
}

// ---------------------------------------------------------------------------------------------------
// Name tags: "Name (level N)", the name in one colour and the level in another, with a dark edge; bottom-centred on (X, Y)
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawNameTags(AKnightCharacter* Knight, APlayerController* PC)
{
	if (!PC || !Knight || Knight->IsUIOpen()) return;
	const UDeedsComponent* Mine = Knight->GetDeeds();
	const int32 MyLevel = Mine ? Mine->CombatLevelNow() : 1;
	const JeebTune::FValues& T = JeebTune::V();
	UFont* Font = GEngine->GetMediumFont();
	const float Now = GetWorld()->GetTimeSeconds();
	const double NowP = FPlatformTime::Seconds();
	auto OnScreen = [&](const FVector2D& SP) { return SP.X > -200.f && SP.X < Canvas->ClipX + 200.f && SP.Y > -60.f && SP.Y < Canvas->ClipY + 60.f; };
	auto Tag = [&](AActor* Who, const FString& Name, int32 Level, const FLinearColor& NameCol, const FLinearColor& LvCol, const FVector2D& SP, float Sc, float A)
	{
		const FString L1 = Name + TEXT(" "), L2 = FString::Printf(TEXT("(level %d)"), Level);
		float W1 = 0.f, H1 = 0.f, W2 = 0.f, H2 = 0.f;
		HDTextSize(L1, W1, H1, Font, Sc);
		HDTextSize(L2, W2, H2, Font, Sc);
		const float X0 = SP.X - (W1 + W2) * 0.5f, Y0 = SP.Y - FMath::Max(H1, H2);
		const FLinearColor Edge(0.f, 0.f, 0.f, 0.75f * A);
		HDText(L1, Edge, X0 + 1.f, Y0 + 1.f, Font, Sc);
		HDText(L2, Edge, X0 + W1 + 1.f, Y0 + 1.f, Font, Sc);
		HDText(L1, FLinearColor(NameCol.R, NameCol.G, NameCol.B, A), X0, Y0, Font, Sc);
		HDText(L2, FLinearColor(LvCol.R, LvCol.G, LvCol.B, A), X0 + W1, Y0, Font, Sc);
		const FString Logged = Name + L2;
		FString& Was = TagLogged.FindOrAdd(Who);
		if (Was != Logged)
		{
			Was = Logged;
			UE_LOG(LogTemp, Log, TEXT("JEEBTAG over %s: \"%s %s\" (yours %d, level colour %.2f %.2f %.2f) at screen %.0f,%.0f"), *Who->GetName(), *Name, *L2, MyLevel, LvCol.R, LvCol.G, LvCol.B, SP.X, SP.Y);
		}
	};

	// Other players (and, for test pictures, yourself)
	bool bSelf = false;
#if !UE_BUILD_SHIPPING
	bSelf = bShotSelfTag;
	static const bool bTagShot = FParse::Param(FCommandLine::Get(), TEXT("DeedsTagShot"));
	static bool bTagShotTaken = false;
#endif
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* C = *It;
		if ((C == Knight && !bSelf) || C->IsHidden() || C->IsInvisible()) continue;
		const UDeedsComponent* Dd = C->GetDeeds();
		if (!Dd) continue;
		const float D = FVector::Dist(C->GetActorLocation(), Knight->GetActorLocation());
		if (D > T.PlayerTagRange) continue;
		if (NowP - C->LevelSeenTime < T.LevelBannerSeconds) continue;   // (the LEVEL banner is over him: one thing at a time)
		if (ChatBubbles.ContainsByPredicate([&](const FChatBubble& B) { return B.Who.Get() == C; })) continue;   // (and while he speaks)
		const float HalfH = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		FVector2D SP;
		if (!PC->ProjectWorldLocationToScreen(C->GetActorLocation() + FVector(0.f, 0.f, HalfH + 28.f), SP) || !OnScreen(SP)) continue;
		const APlayerState* PS = C->GetPlayerState();
		const FString Name = PS && !PS->GetPlayerName().IsEmpty() && C->GetNetMode() != NM_Standalone ? PS->GetPlayerName() : FString(TEXT("Knight"));
		const float A = FMath::Clamp((T.PlayerTagRange - D) / (T.PlayerTagRange * 0.2f), 0.f, 1.f) * UnderTitle(SP.Y);
		if (A <= 0.01f) continue;
		Tag(C, Name, Dd->CombatLevelNow(), PlayerNameCol, FLinearColor(1.f, 0.92f, 0.7f), SP, FMath::Lerp(1.0f, 0.78f, FMath::Clamp(D / T.PlayerTagRange, 0.f, 1.f)), A);
#if !UE_BUILD_SHIPPING
		if (bTagShot && !bTagShotTaken && C != Knight && Now > 5.f && Dd->CombatLevelNow() > 1)   // (once his raised level has arrived)
		{
			bTagShotTaken = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / TEXT("deeds_tag_net.png"), true, false);
			UE_LOG(LogTemp, Log, TEXT("JEEBTAG picture Saved/Shots/deeds_tag_net.png"));
		}
#endif
	}

	// Foes and beasts: near ones (CombatLevels.csv Tag near) within FoeTagRange; any whose health bar shows, as far as the bar
	for (UHealthComponent* H : UHealthComponent::All())
	{
		AActor* O = H ? H->GetOwner() : nullptr;
		if (!O || O->IsHidden() || O->GetWorld() != GetWorld() || O->ActorHasTag(TEXT("JeebBossBar")) || H->Cur <= 0) continue;
		FString Name; FName Key; bool bHid = false;
		if (!FoeTagOf(O, Name, Key, bHid)) continue;
		const FFoeLevel* L = FoeLevel(Key);
		if (!L) continue;
		const bool bBar = H->ShowBar(Now);
		const FVector Pt = O->GetActorLocation() + FVector(0.f, 0.f, H->BarHeight);
		const float D = FVector::Dist(Pt, Knight->GetActorLocation());
		if (bBar ? D > 2800.f : (bHid || !L->bNear || D > T.FoeTagRange)) continue;
		FVector2D SP;
		if (!PC->ProjectWorldLocationToScreen(Pt, SP) || !OnScreen(SP)) continue;
		const float A = (bBar ? 1.f : FMath::Clamp((T.FoeTagRange - D) / (T.FoeTagRange * 0.2f), 0.f, 1.f)) * UnderTitle(SP.Y);
		if (A <= 0.01f) continue;
		Tag(O, Name, L->Level, FoeNameCol, LevelColour(L->Level, MyLevel), FVector2D(SP.X, SP.Y - 4.f), 0.95f, A);   // (just over where its health bar is drawn, KnightHUD.cpp)
	}
}

// ---------------------------------------------------------------------------------------------------
// The QUESTS tab's three pages: JOURNAL / DEEDS / KEEPSAKES, top right
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawJournalTabs(float PX, float PY, float PW)
{
	static const TCHAR* Names[3] = { TEXT("JOURNAL"), TEXT("DEEDS"), TEXT("KEEPSAKES") };
	const float W = 128.f, H = 30.f, G = 6.f;
	const float X0 = PX + PW - 30.f - 3.f * W - 2.f * G;
	for (int32 i = 0; i < 3; ++i)
		if (Btn(X0 + i * (W + G), PY + 50.f, W, H, Names[i], true, JournalPage == i, 0.85f)) JournalPage = i;
}

// ---------------------------------------------------------------------------------------------------
// DEEDS: the regions down the left, each with its three tiers; the chosen tier's tasks, reward and claim on the right
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawDeeds(AKnightCharacter* Knight, float PX, float PY, float PW, float PH)
{
	UDeedsComponent* Dd = Knight ? Knight->GetDeeds() : nullptr;
	USkillComponent* Sk = Knight ? Knight->GetSkills() : nullptr;
	if (!Dd || !Sk) return;
	UFont* Font = GEngine->GetMediumFont();
	const TArray<FRegion>& Rs = Regions();
	if (Rs.Num() == 0) { HDText(TEXT("No deeds could be read (Content/Data/Deeds.csv)."), DGrey, PX + 30.f, PY + 100.f, Font, 1.0f); return; }
	DeedRegion = FMath::Clamp(DeedRegion, 0, Rs.Num() - 1);
	DeedTier = FMath::Clamp(DeedTier, 0, NumTiers - 1);

	int32 AllDone = 0, Claimed = 0;
	for (const FTask& T : Tasks()) if (Dd->IsDone(T)) ++AllDone;
	for (int32 r = 0; r < Rs.Num(); ++r) for (int32 t = 0; t < NumTiers; ++t) if (Dd->IsClaimed(r, t)) ++Claimed;
	HDText(FString::Printf(TEXT("Deeds done:  %d / %d"), AllDone, Tasks().Num()), FLinearColor(0.8f, 0.78f, 0.7f), PX + 30.f, PY + 56.f, Font, 1.0f);
	HDText(FString::Printf(TEXT("Rewards claimed:  %d / %d"), Claimed, Rs.Num() * NumTiers), DGold, PX + 250.f, PY + 56.f, Font, 1.0f);

	// Regions and tiers
	const float LX = PX + 30.f, LW = 330.f, TW = (LW - 8.f) / 3.f;
	const double Pulse = 0.5 + 0.5 * FMath::Sin(FPlatformTime::Seconds() * 4.0);
	float Y = PY + 96.f;
	for (int32 r = 0; r < Rs.Num() && Y < PY + PH - 120.f; ++r)
	{
		HDText(Rs[r].Name.ToUpper(), DHead, LX + 2.f, Y, Font, 0.85f);
		Y += 24.f;
		for (int32 t = 0; t < NumTiers; ++t)
		{
			int32 Of = 0; const int32 N = Dd->TierDone(r, t, Of);
			const bool bClaimed = Dd->IsClaimed(r, t), bReady = Of > 0 && N >= Of && !bClaimed;
			const FString Label = bClaimed ? FString::Printf(TEXT("%s  done"), TierName(t)) : bReady ? FString::Printf(TEXT("%s  CLAIM"), TierName(t)) : FString::Printf(TEXT("%s  %d/%d"), TierName(t), N, Of);
			const float BX = LX + t * (TW + 4.f);
			if (Btn(BX, Y, TW, 34.f, Label, true, DeedRegion == r && DeedTier == t, 0.78f)) { DeedRegion = r; DeedTier = t; DeedSkill = -1; }
			if (bClaimed) QuestTickMark(BX + TW - 20.f, Y + 9.f, 14.f, true, FLinearColor(0.45f, 0.85f, 0.45f));
			if (bReady) Outline(BX - 1.f, Y - 1.f, TW + 2.f, 36.f, 8.f, FLinearColor(1.f, 0.8f, 0.3f, 0.35f + 0.5f * float(Pulse)));   // (a finished tier waiting: its button glows)
		}
		Y += 46.f;
	}
	Wrapped(TEXT("Finish every task of a tier, then claim its reward here: a scholar's candle (XP in a skill you choose) and more."), LX, Y + 6.f, LW, 0.85f, DGrey);

	// The chosen tier
	const float RX = PX + 390.f, RY = PY + 92.f, RW = PW - 390.f - 30.f, Bottom = PY + PH - 60.f;
	Tile(RX - 10.f, RY - 6.f, RW + 20.f, PH - 92.f - 60.f, FLinearColor(0.1f, 0.14f, 0.22f), 0.45f, false);
	int32 Of = 0; const int32 N = Dd->TierDone(DeedRegion, DeedTier, Of);
	WindowTitle(FString::Printf(TEXT("%s Deeds: %s"), *Rs[DeedRegion].Name, TierName(DeedTier)), RX, RY, 1.4f);
	HDText(FString::Printf(TEXT("%d of %d done"), N, Of), N >= Of && Of > 0 ? DGreen : FLinearColor(0.65f, 0.65f, 0.7f), RX, RY + 38.f, Font, 0.95f);
	float TY = RY + 68.f;
	HDText(TEXT("TASKS"), DHead, RX, TY, Font, 0.85f);
	TY += 24.f;
	for (const FTask& T : Tasks())
	{
		if (T.Region != DeedRegion || T.Tier != DeedTier) continue;
		const bool bDone = Dd->IsDone(T);
		const int32 Have = Dd->ShownCount(T);
		const FLinearColor C = bDone ? DGreen : DIvory;
		QuestTickMark(RX + 4.f, TY + 3.f, 16.f, bDone, bDone ? FLinearColor(0.45f, 0.85f, 0.45f) : FLinearColor(0.5f, 0.52f, 0.56f));
		FString Line = T.Text;
		if (!bDone && (T.Kind == EKind::Level || T.Kind == EKind::Combat)) Line += FString::Printf(TEXT("  (%d/%d)"), Have, T.Count);
		else if (!bDone && T.Count > 1) Line += FString::Printf(TEXT("  (%d/%d)"), Have, T.Count);
		TY += Wrapped(Line, RX + 30.f, TY, RW - 30.f, 0.95f, C) + 6.f;
	}
	TY += 8.f;
	HDText(TEXT("REWARD"), DHead, RX, TY, Font, 0.85f);
	TY += 24.f;
	TY += Wrapped(RewardText(DeedRegion, DeedTier), RX, TY, RW, 0.95f, FLinearColor(0.9f, 0.86f, 0.7f)) + 10.f;

	const bool bClaimed = Dd->IsClaimed(DeedRegion, DeedTier);
	const bool bReady = Of > 0 && N >= Of && !bClaimed;
	const FReward& Rw = Reward(DeedRegion, DeedTier);
	if (bClaimed) { Wrapped(TEXT("Reward claimed. Well done."), RX, TY, RW, 1.0f, DGreen); return; }
	if (!bReady) { Wrapped(TEXT("Finish every task above to claim it."), RX, TY, RW, 0.95f, DGrey); return; }

	// Ready: pick a skill for the candle (the ones you know that are still growing), then CLAIM
	if (Rw.CandleXP > 0)
	{
		HDText(TEXT("CHOOSE A SKILL FOR THE SCHOLAR'S CANDLE"), DGold, RX, TY, Font, 0.85f);
		TY += 26.f;
		const TArray<ESkillType>& Order = JeebGuide::Order();
		const float S = 38.f, G = 8.f;
		const int32 PerRow = FMath::Max(1, int32((RW + G) / (S + G)));
		for (int32 i = 0; i < Order.Num(); ++i)
		{
			const ESkillType K = Order[i];
			const float X = RX + (i % PerRow) * (S + G), YY = TY + (i / PerRow) * (S + G);
			const bool bOk = Sk->IsKnown(K) && Sk->GetLevel(K) < USkillComponent::MaxLevel;
			const bool bSel = DeedSkill == int32(K);
			const bool bOver = Over(X, YY, S, S);
			Tile(X, YY, S, S, bSel ? FLinearColor(1.f, 0.78f, 0.35f) : FLinearColor(0.6f, 0.72f, 0.88f), bSel ? 0.55f : (bOver && bOk ? 0.36f : 0.16f));
			if (bOk) DrawSkillIcon(int32(K), X + 4.f, YY + 4.f, S - 8.f);
			else { float QW = 0.f, QH = 0.f; HDTextSize(TEXT("-"), QW, QH, Font, 1.2f); HDText(TEXT("-"), DGrey, X + (S - QW) * 0.5f, YY + (S - QH) * 0.5f, Font, 1.2f); }
			if (bOver)
			{
				if (bOk) SetTip({ USkillComponent::SkillName(K), FString::Printf(TEXT("+%d XP (level %d now)"), CandleXPFor(Rw.CandleXP, K), Sk->GetLevel(K)), TEXT("Click to choose") });
				else SetTip({ Sk->IsKnown(K) ? USkillComponent::SkillName(K) : FString(TEXT("Undiscovered")), Sk->IsKnown(K) ? TEXT("Already at the top level") : TEXT("Not discovered yet") });
				if (bUIClick && bOk) { DeedSkill = int32(K); bUIClick = false; }
			}
		}
		TY += ((Order.Num() + PerRow - 1) / PerRow) * (S + G) + 6.f;
		if (DeedSkill >= 0 && DeedSkill < JeebNumSkills)
			HDText(FString::Printf(TEXT("%s: +%d XP"), *USkillComponent::SkillName(static_cast<ESkillType>(DeedSkill)), CandleXPFor(Rw.CandleXP, static_cast<ESkillType>(DeedSkill))), DIvory, RX, TY, Font, 0.95f);
	}
	const bool bCanClaim = Rw.CandleXP <= 0 || (DeedSkill >= 0 && DeedSkill < JeebNumSkills && Sk->IsKnown(static_cast<ESkillType>(DeedSkill)));
	if (Btn(RX + RW - 180.f, Bottom - 50.f, 180.f, 40.f, TEXT("CLAIM"), bCanClaim, false, 1.15f) && bCanClaim)
	{
		Dd->AskClaim(DeedRegion, DeedTier, static_cast<ESkillType>(FMath::Max(0, DeedSkill)));
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEDUI claim %s %s, candle for skill %d"), *Rs[DeedRegion].Name, TierName(DeedTier), DeedSkill);
	}
	if (!bCanClaim) HDText(TEXT("Pick a skill first."), DGrey, RX, Bottom - 40.f, Font, 0.9f);
}

// ---------------------------------------------------------------------------------------------------
// KEEPSAKES: the pages down the left (foes, bosses, beasts, quests), the chosen page's items on the right (found ones lit, with a count)
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawKeepsakes(AKnightCharacter* Knight, float PX, float PY, float PW, float PH)
{
	const UDeedsComponent* Dd = Knight ? Knight->GetDeeds() : nullptr;
	if (!Dd) return;
	UFont* Font = GEngine->GetMediumFont();
	const TArray<FKeepPage>& Pages = KeepPages();
	HDText(FString::Printf(TEXT("Keepsakes found:  %d / %d"), Dd->KeepFound(), KeepTotal()), DGold, PX + 30.f, PY + 56.f, Font, 1.0f);
	if (Pages.Num() == 0) return;
	KeepPageIdx = FMath::Clamp(KeepPageIdx, 0, Pages.Num() - 1);

	// The pages
	const float LX = PX + 30.f, LW = 330.f, RowH = 26.f;
	float Y = PY + 94.f;
	uint8 Group = 255;
	for (int32 i = 0; i < Pages.Num() && Y < PY + PH - 70.f; ++i)
	{
		const FKeepPage& P = Pages[i];
		if (P.Group != Group) { Group = P.Group; HDText(GroupName(Group), DHead, LX + 2.f, Y + 2.f, Font, 0.75f); Y += 20.f; }
		const int32 Found = Dd->KeepFoundOn(P);
		const bool bSel = KeepPageIdx == i, bOver = Over(LX, Y, LW, RowH - 3.f);
		Tile(LX, Y, LW, RowH - 3.f, bSel ? FLinearColor(1.f, 0.78f, 0.35f) : FLinearColor(0.6f, 0.72f, 0.88f), bSel ? 0.5f : (bOver ? 0.34f : 0.16f));
		const FLinearColor C = Found >= P.Items.Num() ? FLinearColor(0.6f, 0.85f, 0.6f) : Found > 0 ? DIvory : FLinearColor(0.6f, 0.6f, 0.64f);
		HDText(P.Title, C, LX + 10.f, Y + 3.f, Font, 0.85f);
		const FString Cnt = FString::Printf(TEXT("%d/%d"), Found, P.Items.Num());
		float CW = 0.f, CH = 0.f; HDTextSize(Cnt, CW, CH, Font, 0.8f);
		HDText(Cnt, C, LX + LW - 10.f - CW, Y + 4.f, Font, 0.8f);
		if (bOver && bUIClick) { KeepPageIdx = i; bUIClick = false; }
		Y += RowH;
	}

	// The chosen page
	const FKeepPage& P = Pages[KeepPageIdx];
	const float RX = PX + 390.f, RY = PY + 92.f, RW = PW - 390.f - 30.f;
	Tile(RX - 10.f, RY - 6.f, RW + 20.f, PH - 92.f - 60.f, FLinearColor(0.1f, 0.14f, 0.22f), 0.45f, false);
	WindowTitle(P.Title, RX, RY, 1.4f);
	HDText(FString::Printf(TEXT("%d of %d found"), Dd->KeepFoundOn(P), P.Items.Num()), FLinearColor(0.65f, 0.65f, 0.7f), RX, RY + 38.f, Font, 0.95f);
	const float S = 64.f, G = 10.f;
	const int32 Cols = FMath::Max(1, int32((RW + G) / (S + G)));
	const float GY = RY + 72.f;
	for (int32 i = 0; i < P.Items.Num(); ++i)
	{
		const int32 Id = P.Items[i];
		const float X = RX + (i % Cols) * (S + G), YY = GY + (i / Cols) * (S + G);
		const int32 Have = Dd->KeepCount(P.Source, Id);
		Tile(X, YY, S, S, Have > 0 ? FLinearColor(0.85f, 0.78f, 0.5f) : FLinearColor(0.5f, 0.55f, 0.65f), Have > 0 ? 0.3f : 0.14f);
		DrawIconIn(Id, X + 6.f, YY + 6.f, S - 12.f, X, YY, S, S);
		if (Have > 0)
		{
			const FString C = FString::Printf(TEXT("x%d"), Have);
			float CW = 0.f, CH = 0.f; HDTextSize(C, CW, CH, Font, 0.8f);
			HDText(C, FLinearColor(0.f, 0.f, 0.f, 0.7f), X + S - 5.f - CW + 1.f, YY + S - CH - 2.f + 1.f, Font, 0.8f);
			HDText(C, DGold, X + S - 5.f - CW, YY + S - CH - 2.f, Font, 0.8f);
		}
		else
		{
			// not found yet: the icon in shadow, so the page shows what is out there without giving it to you
			DrawRect(FLinearColor(0.03f, 0.04f, 0.07f, 0.72f), X + 2.f, YY + 2.f, S - 4.f, S - 4.f);
			float QW = 0.f, QH = 0.f; HDTextSize(TEXT("?"), QW, QH, Font, 1.4f);
			HDText(TEXT("?"), FLinearColor(0.6f, 0.62f, 0.7f, 0.9f), X + (S - QW) * 0.5f, YY + (S - QH) * 0.5f, Font, 1.4f);
		}
		if (Over(X, YY, S, S))
		{
			if (Have > 0) { ItemTip(Id); TipLines.Add(FString::Printf(TEXT("Obtained %d"), Have)); }
			else SetTip({ JeebItems::ItemName(Id), TEXT("Not found yet") });
		}
	}
	const float NY = GY + ((P.Items.Num() + Cols - 1) / Cols) * (S + G) + 10.f;
	const FString Note = P.Group == PG_Quests ? FString(TEXT("Rewards from finishing quests.")) : P.Group == PG_Beasts ? FString::Printf(TEXT("What a %s leaves when brought down."), *P.Title.ToLower())
		: FString::Printf(TEXT("What %s may drop."), *P.Title);
	Wrapped(Note + TEXT(" Each kind of item counts once; the number is how many you have had."), RX, NY, RW, 0.85f, DGrey);
}

// ---------------------------------------------------------------------------------------------------
// "<REGION> DEEDS: EASY" when a tier's last task is done (after QUEST COMPLETE, never over it), and the new-keepsake note
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawDeedTitle(AKnightCharacter* Knight)
{
	UDeedsComponent* Dd = Knight ? Knight->GetDeeds() : nullptr;
	if (!Dd) return;
	const double Now = FPlatformTime::Seconds();
	const UQuestComponent* Qc = Knight->GetQuests();
	const bool bQuestTitle = Qc && !Qc->DoneTitle.IsEmpty() && Now - Qc->DoneTime < 4.6;
	float Age = float(Now - Dd->TitleTime);
	if (bQuestTitle && Age >= 0.f && Age < 4.5f) { Dd->TitleTime = Now; Age = 0.f; }   // (waits for QUEST COMPLETE to finish)
	if (!bQuestTitle && Age >= 0.f && Age < 5.f && !Dd->TitleText.IsEmpty())
	{
		const float A = FMath::Clamp(FMath::Min(Age / 0.5f, (5.f - Age) / 1.2f), 0.f, 1.f);
		const float H = FMath::Clamp(Canvas->ClipY * 0.042f, 26.f, 54.f);
		TitleTint = DGold;
		TitleBanner(Dd->TitleText, Canvas->ClipY * 0.2f, H, A);
		TitleTint.Reset();
		TitleTextAt(Dd->TitleSub, -1.f, Canvas->ClipY * 0.2f + H * 1.55f, H * 0.42f, A * 0.9f);
	}
	// New keepsake: a small card on the right, its icon, the item and where it came from
	const float TA = float(Now - Dd->ToastTime);
	if (Dd->ToastItem != 0 && TA >= 0.f && TA < 4.5f && !Knight->IsUIOpen())
	{
		UFont* Font = GEngine->GetMediumFont();
		const float A = FMath::Clamp(FMath::Min(TA / 0.3f, (4.5f - TA) / 0.8f), 0.f, 1.f);
		const float W = 330.f, H = 70.f, X = Canvas->ClipX - W - 24.f, Y = Canvas->ClipY * 0.56f;
		Tile(X, Y, W, H, FLinearColor(0.08f, 0.1f, 0.16f), 0.7f * A, true);
		if (A > 0.5f) DrawIconIn(Dd->ToastItem, X + 10.f, Y + 9.f, 52.f, X + 6.f, Y + 5.f, 60.f, 60.f);
		HDText(TEXT("NEW KEEPSAKE"), FLinearColor(DGold.R, DGold.G, DGold.B, A), X + 74.f, Y + 7.f, Font, 0.8f);
		HDText(JeebItems::ItemName(Dd->ToastItem), FLinearColor(DIvory.R, DIvory.G, DIvory.B, A), X + 74.f, Y + 26.f, Font, 1.0f);
		HDText(Dd->ToastText, FLinearColor(DGrey.R, DGrey.G, DGrey.B, A), X + 74.f, Y + 48.f, Font, 0.8f);
	}
}

// ---------------------------------------------------------------------------------------------------
// Test pictures (not in Shipping): -JeebShot -ShotDeeds, single player. Saved/Shots/deeds_<stage>_<height>.png, log lines JEEBDEEDSHOT.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DeedsShotSequence(AKnightCharacter* Knight)
{
#if !UE_BUILD_SHIPPING
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("JeebShot")) && FParse::Param(FCommandLine::Get(), TEXT("ShotDeeds"));
	if (!bOn || !Knight || !GetWorld() || Knight->GetNetMode() != NM_Standalone) return;
	USkillComponent* Sk = Knight->GetSkills();
	UDeedsComponent* Dd = Knight->GetDeeds();
	UQuestComponent* Qc = Knight->GetQuests();
	if (!Sk || !Dd || !Qc) return;
	const float Now = GetWorld()->GetTimeSeconds();
	constexpr float First = 9.f, Each = 3.f, Snap = 1.6f;
	static const TCHAR* Names[] = { TEXT("skills"), TEXT("deeds_oak"), TEXT("deeds_claim"), TEXT("deeds_deeps"), TEXT("keep_redhal"), TEXT("keep_quests"), TEXT("tier_title"), TEXT("tags_pen"), TEXT("tags_bandit") };
	constexpr int32 NumStages = UE_ARRAY_COUNT(Names);
	if (Now < First) return;
	const int32 Want = FMath::FloorToInt((Now - First) / Each);
	auto CloseAll = [&]()
	{
		if (Knight->IsSettingsOpen()) Knight->ToggleSettings();
		if (Knight->IsSkillsOpen()) Knight->ToggleSkills();
		bShotSelfTag = false;
	};
	auto Levels = [&]()
	{
		static const int32 Lv[JeebNumSkills] = { 12, 16, 11, 7, 20, 15, 8, 5, 9, 6, 5, 1, 1, 10, 4, 3 };   // (in ESkillType order: Attack 20, Defence 15)
		TArray<int32> XP; TArray<uint8> Known;
		for (int32 i = 0; i < JeebNumSkills; ++i) { const ESkillType T = static_cast<ESkillType>(i); XP.Add(USkillComponent::XPForLevel(T, Lv[i])); Known.Add(T == ESkillType::Stamina || T == ESkillType::Riding ? 0 : 1); }
		Sk->RestoreSkills(XP, Known, Sk->GetIngots());
	};
	auto SetDone = [&](const TCHAR* Key, int32 Count)
	{
		const FTask* T = FindTask(Key);
		if (!T) return;
		FDeedProgress* P = Dd->Progress.FindByPredicate([&](const FDeedProgress& X) { return X.Key == T->Key; });
		if (!P) { FDeedProgress N; N.Key = T->Key; Dd->Progress.Add(N); P = &Dd->Progress.Last(); }
		P->Count = FMath::Min(Count, T->Count);
	};
	if (Want != DeedsShotStage)
	{
		if (Want >= NumStages) { UE_LOG(LogTemp, Log, TEXT("JEEBDEEDSHOT done")); if (APlayerController* PC = GetOwningPlayerController()) PC->ConsoleCommand(TEXT("quit")); DeedsShotStage = Want; return; }
		DeedsShotStage = Want; bDeedsShotTaken = false;
		const FString N = Names[Want];
		CloseAll();
		if (Want == 0)
		{
			Levels();
			Dd->Progress.Reset(); Dd->Keepsakes.Reset(); Dd->ClaimedMask = 0;
			SetDone(TEXT("OH_E_Marta"), 1); SetDone(TEXT("OH_E_Logs"), 7); SetDone(TEXT("OH_E_Tin"), 5); SetDone(TEXT("OH_E_Pen"), 1);
			SetDone(TEXT("OH_M_Smelt"), 2); SetDone(TEXT("DP_E_Enter"), 1); SetDone(TEXT("DP_E_Quill"), 1); SetDone(TEXT("SC_E_Reach"), 1);
			const int32 Sword = JeebQuests::ItemFromName(TEXT("Steel Sword")), Heal = JeebQuests::ItemFromName(TEXT("Healing Potion")), Fire = JeebQuests::ItemFromName(TEXT("Fire Arrows"));
			auto Keep = [&](const TCHAR* Src, int32 Id, int32 C) { FKeepsake K; K.Source = Src; K.Item = Id; K.Count = C; if (Id > 0 && FindPage(Src) && FindPage(Src)->Items.Contains(Id)) Dd->Keepsakes.Add(K); };
			Keep(TEXT("RedHal"), Sword, 1); Keep(TEXT("RedHal"), Heal, 3); Keep(TEXT("RedHal"), Fire, 2); Keep(TEXT("Cutpurse"), JeebQuests::ItemFromName(TEXT("Wooden Arrows")), 4);
			for (const FKeepPage& P : KeepPages()) if (P.Source == QuestPage && P.Items.Num() > 1) { Keep(*QuestPage.ToString(), P.Items[0], 1); Keep(*QuestPage.ToString(), P.Items[1], 2); }
		}
		if (N == TEXT("skills")) { GuideSkill = int32(ESkillType::Attack); GuideScrollSkill = -1; Knight->ToggleSkills(); }
		else if (N.StartsWith(TEXT("deeds")) || N.StartsWith(TEXT("keep")))
		{
			Knight->ToggleSettings(); SettingsTab = 6; bSettingsWasOpen = true;
			JournalPage = N.StartsWith(TEXT("deeds")) ? 1 : 2;
			if (N == TEXT("deeds_oak")) { DeedRegion = 0; DeedTier = 0; DeedSkill = -1; }
			else if (N == TEXT("deeds_claim"))
			{
				SetDone(TEXT("OH_E_Logs"), 10); SetDone(TEXT("OH_E_Perch"), 3); SetDone(TEXT("OH_E_Kindling"), 1);
				DeedRegion = 0; DeedTier = 0; DeedSkill = int32(ESkillType::Mining);
			}
			else if (N == TEXT("deeds_deeps")) { DeedRegion = FMath::Max(0, RegionIndex(TEXT("TheDeeps"))); DeedTier = 0; }
			else if (N == TEXT("keep_redhal")) { for (int32 i = 0; i < KeepPages().Num(); ++i) if (KeepPages()[i].Source == FName(TEXT("RedHal"))) KeepPageIdx = i; }
			else if (N == TEXT("keep_quests")) { for (int32 i = 0; i < KeepPages().Num(); ++i) if (KeepPages()[i].Source == QuestPage) KeepPageIdx = i; }
		}
		else if (N == TEXT("tier_title"))
		{
			Dd->ClientTierDone_Implementation(0, 0);
			Dd->ToastItem = JeebQuests::ItemFromName(TEXT("Steel Sword")); Dd->ToastText = TEXT("Red Hal"); Dd->ToastTime = FPlatformTime::Seconds();
		}
		else if (N.StartsWith(TEXT("tags")))
		{
			// the sparring knight (or the nearest bandit) 7 m ahead, and your own tag shown too
			bShotSelfTag = true;
			const bool bBandit = N == TEXT("tags_bandit");
			AFoeKnight* Best = nullptr; float BestD = 1.0e12f;
			for (TActorIterator<AFoeKnight> It(GetWorld()); It; ++It)
			{
				if (It->bStill || It->IsBandit() != bBandit || It->IsHidden()) continue;
				const float D = FVector::Dist2D(It->GetActorLocation(), Knight->GetActorLocation());
				if (D < BestD) { BestD = D; Best = *It; }
			}
			if (Best)
			{
				const FVector To = (Knight->GetActorLocation() - Best->GetActorLocation()).GetSafeNormal2D();
				const FVector At = Best->GetActorLocation() + To * 700.f + FVector(0.f, 0.f, 60.f);
				Knight->TeleportTo(At, (-To).Rotation(), false, true);
				if (APlayerController* PC = GetOwningPlayerController()) PC->SetControlRotation(FRotator(-8.f, (-To).Rotation().Yaw, 0.f));
				UE_LOG(LogTemp, Log, TEXT("JEEBDEEDSHOT %s: %s %.0f m off"), *N, *Best->GetName(), BestD / 100.f);
			}
			else UE_LOG(LogTemp, Log, TEXT("JEEBDEEDSHOT %s: none found"), *N);
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEDSHOT stage %s (combat level %d)"), *N, Dd->CombatLevelNow());
	}
	if (!bDeedsShotTaken && DeedsShotStage < NumStages && Now - First - DeedsShotStage * Each > Snap && Canvas)
	{
		bDeedsShotTaken = true;
		const FString F = FString::Printf(TEXT("deeds_%s_%d.png"), Names[DeedsShotStage], FMath::RoundToInt(Canvas->ClipY));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / F, true, false);
		UE_LOG(LogTemp, Log, TEXT("JEEBDEEDSHOT shot %s"), *F);
	}
#endif
}
