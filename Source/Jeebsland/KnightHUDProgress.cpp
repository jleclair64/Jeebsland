// Progression on the screen (2026-12-07, Docs/Progression.md): XP drops rising beside the knight, the level-up card (what just opened up,
// the next goal), the floating "LEVEL 12" over another player who levelled, the "Needs Mining 20" hint over a rock or tree above your level,
// the skills screen (K) with every skill, the total level and quest points, and each skill's guide (every unlock by level). Everything here
// only reads state the server already sends (XP, levels, quests); the only things a click changes are which guide is open and the
// "Show XP drops" setting. The data behind the guide is JeebGuide (SkillGuide.h).
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "SkillGuide.h"
#include "SkillTips.h"
#include "QuestComponent.h"
#include "QuestData.h"
#include "Deeds.h"
#include "ResourceNode.h"
#include "Inventory.h"
#include "JeebTuning.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Components/CapsuleComponent.h"
#include "Misc/ConfigCacheIni.h"
#include "UnrealClient.h"

namespace
{
	const FLinearColor PGold(1.f, 0.85f, 0.38f);
	const FLinearColor PIvory(0.96f, 0.93f, 0.86f);
	const FLinearColor PGrey(0.62f, 0.63f, 0.68f);
	const FLinearColor PHead(0.7f, 0.74f, 0.82f);
	FString Num(int64 N) { return FText::AsNumber(N).ToString(); }
	FString NameOf(ESkillType T) { return USkillComponent::SkillName(T); }
#if !UE_BUILD_SHIPPING
	bool bShotSelfBanner = false;   // (test pictures: the banner over your own knight)
#endif
}

bool AKnightHUD::XPDropsOn()
{
	if (!bXPDropsLoaded)
	{
		bXPDropsLoaded = true;
		if (GConfig) GConfig->GetBool(TEXT("Jeebsland"), TEXT("XPDrops"), bXPDrops, GGameUserSettingsIni);
	}
	return bXPDrops;
}

// ---------------------------------------------------------------------------------------------------
// XP drops: the skill's icon and "+N" in its colour, rising from just right of the knight's middle and fading. A newer drop starts at the
// bottom; older ones are kept at least a row apart above it.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawXPDrops(AKnightCharacter* Knight)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!Sk) return;
	const double Now = FPlatformTime::Seconds();
	const float Life = FMath::Max(0.5f, JeebTune::V().XPDropSeconds);
	Sk->XPDrops.RemoveAll([&](const USkillComponent::FXPDrop& D) { return Now - D.Born > Life; });
	if (!XPDropsOn() || Sk->XPDrops.Num() == 0) return;
	UFont* Font = GEngine->GetMediumFont();
	const float Base = Canvas->ClipY * 0.5f, X0 = Canvas->ClipX * 0.5f + Canvas->ClipY * 0.16f;
	const float Rise = Canvas->ClipY * 0.15f, RowGap = 32.f, IS = 26.f;
	float Limit = 1.0e9f;
	for (int32 i = Sk->XPDrops.Num() - 1; i >= 0; --i)
	{
		const USkillComponent::FXPDrop& D = Sk->XPDrops[i];
		const float Age = float(Now - D.Born);
		const float Y = FMath::Min(Base - Rise * (Age / Life), Limit);
		Limit = Y - RowGap;
		const float A = FMath::Clamp(Age / 0.12f, 0.f, 1.f) * FMath::Clamp((Life - Age) / 0.45f, 0.f, 1.f);
		if (A <= 0.01f) continue;
		const ESkillType T = static_cast<ESkillType>(D.Skill);
		const FLinearColor C = JeebGuide::SkillColor(T);
		const FString S = FString::Printf(TEXT("+%s"), *Num(D.Amount));
		float TW = 0.f, TH = 0.f;
		HDTextSize(S, TW, TH, Font, 1.25f);
		// the icon pops in and shrinks away (icons have no fade), the number fades; a soft dark pill keeps it readable on snow or sky
		const float Pop = FMath::Clamp(Age / 0.15f, 0.f, 1.f) * FMath::Clamp((Life - Age) / 0.3f, 0.f, 1.f);
		const float RowH = FMath::Max(IS, TH);
		FillRR(X0 - 6.f, Y - 3.f, IS + TW + 22.f, RowH + 6.f, 8.f, [&](float) { return FLinearColor(0.f, 0.f, 0.f, 0.32f * A); });
		const float Is = IS * FMath::Lerp(0.5f, 1.f, Pop);
		if (Pop > 0.05f) DrawSkillIcon(D.Skill, X0 + (IS - Is) * 0.5f, Y + (RowH - Is) * 0.5f, Is);
		HDText(S, FLinearColor(0.f, 0.f, 0.f, 0.75f * A), X0 + IS + 9.f, Y + (RowH - TH) * 0.5f + 1.5f, Font, 1.25f);
		HDText(S, FLinearColor(C.R, C.G, C.B, A), X0 + IS + 8.f, Y + (RowH - TH) * 0.5f, Font, 1.25f);
	}
}

// ---------------------------------------------------------------------------------------------------
// The level-up card: "LEVEL UP", "<SKILL>  LEVEL 12", and a card of what just opened up (the data files' unlocks between the old and new
// level) or, for a skill that grows steadily, what got better; then the next goal. One at a time, oldest first; it waits while a screen is
// open, QUEST COMPLETE is up or a town's name is showing.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawLevelCard(AKnightCharacter* Knight)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!Sk || !GetWorld()) return;
	const double Now = FPlatformTime::Seconds();
	const float Life = FMath::Max(2.f, JeebTune::V().LevelCardSeconds);
	if (bCardOn && Now - CardStart > Life) bCardOn = false;
	const UQuestComponent* Qc = Knight->GetQuests();
	const bool bQuestTitle = Qc && !Qc->DoneTitle.IsEmpty() && Now - Qc->DoneTime < 4.6;
	const float WT = GetWorld()->GetTimeSeconds();
	const bool bAreaTitle = AreaBannerT > 0.f && WT - AreaBannerT < 4.6f;
	if (!bCardOn && Sk->LevelNotes.Num() > 0 && !Knight->IsUIOpen() && !bQuestTitle && !bAreaTitle)
	{
		const USkillComponent::FLevelNote N = Sk->LevelNotes[0];
		Sk->LevelNotes.RemoveAt(0);
		CardSkill = N.Skill; CardFrom = N.From; CardTo = N.To; CardStart = Now; bCardOn = true;
		FString Lines;
		for (const JeebGuide::FUnlock& U : JeebGuide::UnlocksBetween(static_cast<ESkillType>(CardSkill), CardFrom, CardTo)) Lines += U.Text + TEXT("; ");
		UE_LOG(LogTemp, Log, TEXT("JEEBLVLCARDSHOW %s %d -> %d: new [%s]"), *NameOf(static_cast<ESkillType>(CardSkill)), CardFrom, CardTo, *Lines);
	}
	if (!bCardOn || Knight->IsUIOpen()) return;

	UFont* Font = GEngine->GetMediumFont();
	const ESkillType T = static_cast<ESkillType>(CardSkill);
	const float Age = float(Now - CardStart);
	const float A = FMath::Clamp(FMath::Min(Age / 0.35f, (Life - Age) / 0.8f), 0.f, 1.f);
	const float H = FMath::Clamp(Canvas->ClipY * 0.042f, 26.f, 54.f);
	const float TopY = Canvas->ClipY * 0.1f;
	TitleTint = FLinearColor(1.f, 0.86f, 0.42f);
	TitleBanner(TEXT("LEVEL UP"), TopY, H, A);
	TitleTint.Reset();
	const FString Sub = CardTo - CardFrom > 1 ? FString::Printf(TEXT("%s   %d  TO  %d"), *NameOf(T), CardFrom, CardTo) : FString::Printf(TEXT("%s   LEVEL  %d"), *NameOf(T), CardTo);
	TitleTextAt(Sub, -1.f, TopY + H * 1.5f, H * 0.55f, A * 0.95f);

	// The card's lines
	struct FLine { FString Text; FLinearColor Col; bool bBullet; };
	TArray<FLine> Lines;
	FString Head;
	const TArray<JeebGuide::FUnlock> New = JeebGuide::UnlocksBetween(T, CardFrom, CardTo);
	if (New.Num() > 0)
	{
		Head = TEXT("NOW OPEN TO YOU");
		for (int32 i = 0; i < FMath::Min(New.Num(), 4); ++i) Lines.Add({ New[i].Text, PIvory, true });
		if (New.Num() > 4) Lines.Add({ FString::Printf(TEXT("and %d more: press K to see them all"), New.Num() - 4), PGrey, false });
	}
	else
	{
		const TArray<JeebGuide::FAbility> Now2 = JeebGuide::Abilities(T, CardTo), Was = JeebGuide::Abilities(T, CardFrom);
		for (int32 i = 0; i < Now2.Num(); ++i)
			if (!Was.IsValidIndex(i) || Was[i].Value != Now2[i].Value)
				Lines.Add({ FString::Printf(TEXT("%s: %s  (was %s)"), *Now2[i].Label, *Now2[i].Value, Was.IsValidIndex(i) ? *Was[i].Value : TEXT("-")), PIvory, true });
		if (Lines.Num() > 0) Head = TEXT("BETTER NOW");
		else Lines.Add({ TEXT("Every level makes you a little better at it."), PGrey, false });
	}
	FString Foot;
	JeebGuide::FUnlock Nx;
	if (CardTo >= USkillComponent::MaxLevel) Foot = TEXT("The top level: there is nothing more to learn here.");
	else if (JeebGuide::NextUnlock(T, CardTo, Nx)) Foot = FString::Printf(TEXT("Next: %s at level %d"), *Nx.Text, Nx.Level);

	const float Sc = 1.05f, LineH = 26.f, IconS = 52.f, Pad = 16.f;
	float MaxW = 0.f, TW = 0.f, TH = 0.f;
	for (const FLine& L : Lines) { HDTextSize(L.Text, TW, TH, Font, Sc); MaxW = FMath::Max(MaxW, TW + (L.bBullet ? 20.f : 0.f)); }
	if (!Foot.IsEmpty()) { HDTextSize(Foot, TW, TH, Font, 0.95f); MaxW = FMath::Max(MaxW, TW); }
	const float W = FMath::Clamp(MaxW + IconS + Pad * 3.f, 420.f, Canvas->ClipX - 80.f);
	const float CardH = Pad * 2.f + (Head.IsEmpty() ? 0.f : 22.f) + Lines.Num() * LineH + (Foot.IsEmpty() ? 0.f : 30.f);
	const float X = (Canvas->ClipX - W) * 0.5f, Y = TopY + H * 1.5f + H * 0.55f + 18.f - (1.f - A) * 10.f;
	Panel(X, Y, W, CardH, A, Age < 1.5f);
	NoteTitle(Y + CardH, A);   // (the world's marks under it fade, as under the other titles)
	if (A > 0.3f) DrawSkillIcon(CardSkill, X + Pad, Y + Pad, IconS);
	const FLinearColor SC = JeebGuide::SkillColor(T);
	float LY = Y + Pad;
	const float LX = X + Pad * 2.f + IconS;
	if (!Head.IsEmpty()) { HDText(Head, FLinearColor(SC.R, SC.G, SC.B, A), LX, LY, Font, 0.8f); LY += 22.f; }
	for (const FLine& L : Lines)
	{
		float BX = LX;
		if (L.bBullet)
		{
			const FVector2D C(LX + 6.f, LY + LineH * 0.42f);
			Poly({ C + FVector2D(0.f, -5.f), C + FVector2D(5.f, 0.f), C + FVector2D(0.f, 5.f), C + FVector2D(-5.f, 0.f) }, FLinearColor(PGold.R, PGold.G, PGold.B, A));
			BX += 20.f;
		}
		HDText(L.Text, FLinearColor(L.Col.R, L.Col.G, L.Col.B, A), BX, LY, Font, Sc);
		LY += LineH;
	}
	if (!Foot.IsEmpty()) HDText(Foot, FLinearColor(PGrey.R, PGrey.G, PGrey.B, A), LX, LY + 6.f, Font, 0.95f);
}

// ---------------------------------------------------------------------------------------------------
// Over another player who just levelled: "LEVEL 12" in gold and the skill under it in its colour, rising a little and fading
// (the server's MulticastLevelUp noted it on this machine: AKnightCharacter::LevelSeen*)
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawLevelBanners(AKnightCharacter* Knight, APlayerController* PC)
{
	if (!PC || Knight->IsUIOpen()) return;
	const double Now = FPlatformTime::Seconds();
	const auto& TW = JeebTune::V();
	const float Life = FMath::Max(1.f, TW.LevelBannerSeconds);
	UFont* Font = GEngine->GetMediumFont();
	bool bSelf = false;
#if !UE_BUILD_SHIPPING
	bSelf = bShotSelfBanner;
#endif
	for (TActorIterator<AKnightCharacter> It(GetWorld()); It; ++It)
	{
		AKnightCharacter* C = *It;
		if ((C == Knight && !bSelf) || C->IsHidden() || C->IsInvisible()) continue;
		const float Age = float(Now - C->LevelSeenTime);
		if (Age < 0.f || Age > Life) continue;
		const float D = FVector::Dist(C->GetActorLocation(), Knight->GetActorLocation());
		if (D > TW.LevelBannerRange) continue;
		const float HalfH = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const FVector Top = C->GetActorLocation() + FVector(0.f, 0.f, HalfH + 55.f + 30.f * FMath::Min(Age, 1.5f));
		FVector2D SP;
		if (!PC->ProjectWorldLocationToScreen(Top, SP) || SP.X < -150.f || SP.X > Canvas->ClipX + 150.f || SP.Y < -100.f || SP.Y > Canvas->ClipY + 100.f) continue;   // (off screen: nothing, and no log)
		const float Near = FMath::Clamp((TW.LevelBannerRange - D) / (TW.LevelBannerRange * 0.4f), 0.f, 1.f);
		const float A = FMath::Clamp(Age / 0.25f, 0.f, 1.f) * FMath::Clamp((Life - Age) / 0.8f, 0.f, 1.f) * Near * UnderTitle(SP.Y);
		if (A <= 0.01f) continue;
		const float Sc = FMath::Lerp(1.9f, 1.1f, FMath::Clamp(D / TW.LevelBannerRange, 0.f, 1.f)) * (1.f + 0.25f * FMath::Clamp(1.f - Age / 0.2f, 0.f, 1.f));
		const ESkillType T = static_cast<ESkillType>(C->LevelSeenSkill);
		const FString L1 = FString::Printf(TEXT("LEVEL %d"), C->LevelSeenLevel), L2 = NameOf(T);
		float W1 = 0.f, H1 = 0.f, W2 = 0.f, H2 = 0.f;
		HDTextSize(L1, W1, H1, Font, Sc);
		HDTextSize(L2, W2, H2, Font, Sc * 0.6f);
		const float Y1 = SP.Y - H1 - H2;
		HDText(L1, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), SP.X - W1 * 0.5f + 2.f, Y1 + 2.f, Font, Sc);
		HDText(L1, FLinearColor(1.f, 0.86f, 0.35f, A), SP.X - W1 * 0.5f, Y1, Font, Sc);
		const FLinearColor SC = JeebGuide::SkillColor(T);
		HDText(L2, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), SP.X - W2 * 0.5f + 1.5f, Y1 + H1 + 1.5f, Font, Sc * 0.6f);
		HDText(L2, FLinearColor(SC.R, SC.G, SC.B, A), SP.X - W2 * 0.5f, Y1 + H1, Font, Sc * 0.6f);
		double& Logged = BannerLogged.FindOrAdd(C, -1.0);
		if (Logged != C->LevelSeenTime)
		{
			Logged = C->LevelSeenTime;
			UE_LOG(LogTemp, Log, TEXT("JEEBLVLBANNER over %s: %s %s, %.0f m away, at screen %.0f,%.0f"), C->GetPlayerState() ? *C->GetPlayerState()->GetPlayerName() : TEXT("?"), *L1, *L2, D / 100.f, SP.X, SP.Y);
		}
	}
}

// ---------------------------------------------------------------------------------------------------
// A rock or tree you face, within a few metres, that is above your level: "Silver Ore: needs Mining 20" over it (orange) and "you have 12"
// (before you click and get the refusal). Nothing over a node you can work.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawNodeHint(AKnightCharacter* Knight, APlayerController* PC)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!PC || !Sk) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - HintScanAt > 0.2)
	{
		HintScanAt = Now;
		HintNode.Reset();
		FVector CamLoc; FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector Look = FRotator(0.f, CamRot.Yaw, 0.f).Vector();
		const FVector Me = Knight->GetActorLocation();
		float Best = JeebTune::V().NodeHintRange;
		AResourceNode* Near = nullptr;
		for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetActorLocation() - Me;
			const float D = To.Size2D();
			if (D >= Best || FMath::Abs(To.Z) > 600.f || It->IsHidden()) continue;
			if (FVector::DotProduct(Look, To.GetSafeNormal2D()) < 0.6f) continue;
			Best = D; Near = *It;
		}
		if (Near && Sk->GetLevel(Near->GatherSkill()) < Near->LevelNeeded()) HintNode = Near;   // (only the nearest one: the one a click would work on)
	}
	AResourceNode* N = Cast<AResourceNode>(HintNode.Get());
	if (!N || PromptAlpha > 0.3f) return;
	FVector Origin, Extent;
	N->GetActorBounds(true, Origin, Extent);
	const FVector At(N->GetActorLocation().X, N->GetActorLocation().Y, FMath::Min(Origin.Z + Extent.Z + 30.f, N->GetActorLocation().Z + 220.f));
	FVector2D SP;
	if (!PC->ProjectWorldLocationToScreen(At, SP) || SP.X < -150.f || SP.X > Canvas->ClipX + 150.f || SP.Y < -100.f || SP.Y > Canvas->ClipY + 100.f) return;
	const int32 Need = N->LevelNeeded(), Have = Sk->GetLevel(N->GatherSkill());
	const FString L1 = FString::Printf(TEXT("%s: needs %s %d"), JeebItems::MaterialName(N->GatherItem()), *NameOf(N->GatherSkill()), Need);
	const FString L2 = FString::Printf(TEXT("you have %d"), Have);
	UFont* Font = GEngine->GetMediumFont();
	float W1 = 0.f, H1 = 0.f, W2 = 0.f, H2 = 0.f;
	HDTextSize(L1, W1, H1, Font, 1.0f);
	HDTextSize(L2, W2, H2, Font, 0.85f);
	const float A = UnderTitle(SP.Y);
	const float BW = FMath::Max(W1, W2) + 24.f, BH = H1 + H2 + 10.f;
	Tile(SP.X - BW * 0.5f, SP.Y - BH, BW, BH, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f * A, false);
	HDText(L1, FLinearColor(1.f, 0.62f, 0.3f, A), SP.X - W1 * 0.5f, SP.Y - BH + 4.f, Font, 1.0f);
	HDText(L2, FLinearColor(PGrey.R, PGrey.G, PGrey.B, A), SP.X - W2 * 0.5f, SP.Y - BH + 4.f + H1 + 2.f, Font, 0.85f);
	if (HintLogged.Get() != N) { HintLogged = N; UE_LOG(LogTemp, Log, TEXT("JEEBNODEHINT %s (%s %d, have %d)"), *L1, *NameOf(N->GatherSkill()), Need, Have); }
}

// ---------------------------------------------------------------------------------------------------
// The skills screen (K, or the SKILLS tab of the pack window): every skill on a 4 x 4 board (undiscovered ones dim), the total level,
// total XP and quest points, the next goals across your skills, and the chosen skill's guide on the right.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawSkillsScreen(AKnightCharacter* Knight)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!Sk) return;
	UFont* Font = GEngine->GetMediumFont();
	const float PW = 1060.f, PH = 650.f;   // the same window as the inventory, on its other tab
	const float PX = (Canvas->ClipX - PW) * 0.5f, PY = (Canvas->ClipY - PH) * 0.5f;
	Panel(PX, PY, PW, PH);
	if (DrawPackTabs(Knight, PX, PY, true)) return;
	if (CloseBtn(PX, PY, PW)) { Knight->ToggleSkills(); return; }
	const TArray<ESkillType>& Order = JeebGuide::Order();
	if (GuideSkill < 0 || GuideSkill >= JeebNumSkills || !Sk->IsKnown(static_cast<ESkillType>(GuideSkill)))
		for (ESkillType T : Order) if (Sk->IsKnown(T)) { GuideSkill = static_cast<int32>(T); break; }

	// The totals, top right (left of the close button)
	{
		const FString Tot = FString::Printf(TEXT("Total level  %d / %d"), JeebGuide::TotalLevel(Sk), JeebGuide::MaxTotalLevel());
		float TW = 0.f, TH = 0.f;
		HDTextSize(Tot, TW, TH, Font, 1.25f);
		HDText(Tot, PGold, PX + PW - 70.f - TW, PY + 12.f, Font, 1.25f);
		// (2026-12-08) the combat level, left of the total: from Attack, Defence, Archery and Magic (Deeds.h CombatLevelOf), what others see over your head
		{
			const UDeedsComponent* Dd = Knight->GetDeeds();
			const FString Cb = FString::Printf(TEXT("Combat level  %d"), Dd ? Dd->CombatLevelNow() : JeebDeeds::CombatLevelOf(Sk));
			float CW = 0.f, CH = 0.f;
			HDTextSize(Cb, CW, CH, Font, 1.25f);
			const float CX = PX + PW - 70.f - TW - 48.f - CW;
			HDText(Cb, FLinearColor(1.f, 0.72f, 0.5f), CX, PY + 12.f, Font, 1.25f);
			if (Over(CX, PY + 10.f, CW, CH + 4.f))
				SetTip({ TEXT("Combat level"), TEXT("From your Defence, your best of Attack, Archery and Magic, and a little of the other two."),
					TEXT("Other players see it over your head; a foe's level shows green, yellow or red against it.") });
		}
		const UQuestComponent* Qc = Knight->GetQuests();
		const FString Sub = FString::Printf(TEXT("Total XP  %s      Quest points  %d / %d"), *Num(JeebGuide::TotalXP(Sk)), JeebGuide::QuestPoints(Qc), JeebGuide::QuestPointsMax());
		HDTextSize(Sub, TW, TH, Font, 0.9f);
		HDText(Sub, PGrey, PX + PW - 70.f - TW, PY + 42.f, Font, 0.9f);
	}

	// The board
	const float GX = PX + 24.f, GY = PY + 72.f, TW_ = 132.f, TH_ = 96.f, G = 8.f;
	for (int32 i = 0; i < Order.Num(); ++i)
	{
		const ESkillType T = Order[i];
		const float X = GX + (i % 4) * (TW_ + G), Y = GY + (i / 4) * (TH_ + G);
		const bool bKnown = Sk->IsKnown(T);
		const bool bSel = bKnown && GuideSkill == static_cast<int32>(T);
		const bool bOver = Over(X, Y, TW_, TH_);
		Tile(X, Y, TW_, TH_, bSel ? FLinearColor(1.f, 0.78f, 0.35f) : (bOver && bKnown ? FLinearColor(0.85f, 0.93f, 1.f) : FLinearColor(0.6f, 0.72f, 0.88f)), bSel ? 0.5f : (bOver && bKnown ? 0.36f : 0.2f));
		if (!bKnown)
		{
			float QW = 0.f, QH = 0.f;
			HDTextSize(TEXT("?"), QW, QH, Font, 2.4f);
			HDText(TEXT("?"), FLinearColor(0.5f, 0.52f, 0.58f), X + (TW_ - QW) * 0.5f, Y + 10.f, Font, 2.4f);
			HDText(TEXT("Undiscovered"), FLinearColor(0.48f, 0.5f, 0.55f), X + 8.f, Y + TH_ - 30.f, Font, 0.85f);
			if (bOver) SetTip({ TEXT("Undiscovered"), TEXT("Some skills only show themselves the first time you do them.") });
			continue;
		}
		int32 Lv, Into, Need;
		Sk->GetProgress(T, Lv, Into, Need);
		DrawSkillIcon(static_cast<int32>(T), X + 8.f, Y + 8.f, 40.f);
		const FString LvS = FString::FromInt(Lv);
		float LW = 0.f, LH = 0.f;
		HDTextSize(LvS, LW, LH, Font, 1.9f);
		HDText(LvS, FLinearColor(0.f, 0.f, 0.f, 0.6f), X + TW_ - 10.f - LW + 1.f, Y + 6.f + 1.f, Font, 1.9f);
		HDText(LvS, Lv >= USkillComponent::MaxLevel ? FLinearColor(1.f, 0.95f, 0.6f) : PGold, X + TW_ - 10.f - LW, Y + 6.f, Font, 1.9f);
		HDText(NameOf(T), PIvory, X + 8.f, Y + 54.f, Font, 0.9f);
		const float F = Need > 0 ? FMath::Clamp(float(Into) / float(Need), 0.f, 1.f) : 1.f;
		Gauge(X + 8.f, Y + TH_ - 16.f, TW_ - 16.f, 7.f, F, JeebGuide::SkillColor(T));
		if (bOver)
		{
			TArray<FString> Tip = SkillTipLines(T, Lv, Into, Need);
			Tip.Add(TEXT("Click: its guide (right)"));
			SetTip(Tip);
			if (bUIClick) { GuideSkill = static_cast<int32>(T); bUIClick = false; }
		}
	}

	// Next goals: the nearest unlock in each known skill, the three closest by XP still to earn
	{
		const float BY = GY + 4.f * TH_ + 3.f * G + 12.f, BW = 4.f * TW_ + 3.f * G, BH = PY + PH - 20.f - BY;
		Tile(GX, BY, BW, BH, FLinearColor(0.1f, 0.14f, 0.22f), 0.45f, false);
		HDText(TEXT("NEXT GOALS"), PHead, GX + 12.f, BY + 8.f, Font, 0.8f);
		struct FGoal { ESkillType T; int32 Lv; JeebGuide::FUnlock U; int32 XPLeft; };
		TArray<FGoal> Goals;
		for (ESkillType T : Order)
		{
			if (!Sk->IsKnown(T)) continue;
			const int32 Lv = Sk->GetLevel(T);
			JeebGuide::FUnlock U;
			if (!JeebGuide::NextUnlock(T, Lv, U)) continue;
			Goals.Add({ T, Lv, U, FMath::Max(0, USkillComponent::XPForLevel(T, U.Level) - Sk->GetXPTotal(T)) });
		}
		Goals.Sort([](const FGoal& A, const FGoal& B) { return A.XPLeft < B.XPLeft; });
		float RY = BY + 32.f;
		for (int32 i = 0; i < FMath::Min(Goals.Num(), 3); ++i)
		{
			const FGoal& Gl = Goals[i];
			DrawSkillIcon(static_cast<int32>(Gl.T), GX + 12.f, RY - 2.f, 24.f);
			HDText(FString::Printf(TEXT("%s %d to %d:  %s"), *NameOf(Gl.T), Gl.Lv, Gl.U.Level, *Gl.U.Text), PIvory, GX + 44.f, RY, Font, 0.9f);
			const FString Left = FString::Printf(TEXT("%s XP"), *Num(Gl.XPLeft));
			float W = 0.f, Hh = 0.f;
			HDTextSize(Left, W, Hh, Font, 0.85f);
			HDText(Left, PGrey, GX + BW - 12.f - W, RY + 1.f, Font, 0.85f);
			RY += 28.f;
		}
		if (Goals.Num() == 0) HDText(TEXT("Every unlock is yours. Well done."), PGrey, GX + 12.f, RY, Font, 0.9f);
	}

	if (GuideSkill >= 0) DrawSkillGuide(Knight, GuideSkill, PX + 600.f, PY + 72.f, PW - 600.f - 24.f, PH - 72.f - 20.f);
}

// The chosen skill's guide: its level and progress, what it gives now (and at the top level), and every unlock by level (reached ticked,
// the next one gold, later ones grey; the wheel scrolls a long list). A skill with no unlocks (it grows steadily) shows what it gives at
// levels 1, 5, 10, 15, 20, 25 and 29 instead.
void AKnightHUD::DrawSkillGuide(AKnightCharacter* Knight, int32 Skill, float X, float Y, float W, float H)
{
	USkillComponent* Sk = Knight->GetSkills();
	if (!Sk || Skill < 0 || Skill >= JeebNumSkills) return;
	UFont* Font = GEngine->GetMediumFont();
	const ESkillType T = static_cast<ESkillType>(Skill);
	const FLinearColor SC = JeebGuide::SkillColor(T);
	Tile(X, Y, W, H, FLinearColor(0.1f, 0.14f, 0.22f), 0.45f, false);
	int32 Lv, Into, Need;
	Sk->GetProgress(T, Lv, Into, Need);
	DrawSkillIcon(Skill, X + 12.f, Y + 10.f, 44.f);
	WindowTitle(NameOf(T), X + 66.f, Y + 8.f, 1.3f);
	{
		const FString L = FString::Printf(TEXT("Level %d"), Lv);
		float LW = 0.f, LH = 0.f;
		HDTextSize(L, LW, LH, Font, 1.2f);
		HDText(L, PGold, X + W - 14.f - LW, Y + 10.f, Font, 1.2f);
	}
	const float F = Need > 0 ? FMath::Clamp(float(Into) / float(Need), 0.f, 1.f) : 1.f;
	Gauge(X + 66.f, Y + 42.f, W - 80.f, 9.f, F, SC);
	HDText(Lv >= USkillComponent::MaxLevel ? FString(TEXT("The top level")) : FString::Printf(TEXT("%s XP to level %d  (%s / %s)"), *Num(FMath::Max(0, Need - Into)), Lv + 1, *Num(Into), *Num(Need)),
		PGrey, X + 66.f, Y + 56.f, Font, 0.85f);
	float TY = Y + 86.f;
	const float Bottom = Y + H - 10.f;

	const TArray<JeebGuide::FUnlock> U = JeebGuide::Unlocks(T);
	const TArray<JeebGuide::FAbility> Ab = JeebGuide::Abilities(T, Lv);
	if (U.Num() == 0)
	{
		// What it gives at the milestones (the row you have passed most recently is gold)
		HDText(TEXT("WHAT IT GIVES"), PHead, X + 14.f, TY, Font, 0.8f);
		TY += 24.f;
		static const int32 Steps[7] = { 1, 5, 10, 15, 20, 25, 29 };
		const TArray<JeebGuide::FAbility> Cols = JeebGuide::Abilities(T, 1);
		const float C0 = X + 14.f, ColW = (W - 28.f - 70.f) / FMath::Max(1, Cols.Num());
		HDText(TEXT("Level"), PGrey, C0, TY, Font, 0.8f);
		for (int32 c = 0; c < Cols.Num(); ++c) HDText(Cols[c].Label, PGrey, C0 + 70.f + c * ColW, TY, Font, 0.8f);
		TY += 24.f;
		int32 Cur = 0;
		for (int32 s = 0; s < 7; ++s) if (Steps[s] <= Lv) Cur = s;
		for (int32 s = 0; s < 7 && TY < Bottom - 60.f; ++s)
		{
			const TArray<JeebGuide::FAbility> At = JeebGuide::Abilities(T, Steps[s]);
			const bool bCur = s == Cur;
			if (bCur) Tile(X + 8.f, TY - 3.f, W - 16.f, 26.f, FLinearColor(1.f, 0.78f, 0.35f), 0.3f, false);
			const FLinearColor C = bCur ? PGold : (Steps[s] < Lv ? FLinearColor(0.6f, 0.78f, 0.6f) : PIvory);
			HDText(FString::FromInt(Steps[s]), C, C0 + 8.f, TY, Font, 0.95f);
			for (int32 c = 0; c < At.Num(); ++c) HDText(At[c].Value, C, C0 + 70.f + c * ColW, TY, Font, 0.95f);
			TY += 28.f;
		}
		TY += 8.f;
		if (Ab.Num() > 0 && TY < Bottom - 40.f)
		{
			FString NowS;
			for (const JeebGuide::FAbility& A : Ab) NowS += (NowS.IsEmpty() ? TEXT("") : TEXT(",  ")) + A.Label + TEXT(" ") + A.Value;
			TY += Wrapped(FString::Printf(TEXT("You now: %s. Every level adds a little."), *NowS), X + 14.f, TY, W - 28.f, 0.9f, PIvory) + 6.f;
		}
		return;
	}

	// What it gives now, and at the top
	if (Ab.Num() > 0)
	{
		HDText(TEXT("AT YOUR LEVEL"), PHead, X + 14.f, TY, Font, 0.8f);
		TY += 22.f;
		const TArray<JeebGuide::FAbility> Top = JeebGuide::Abilities(T, USkillComponent::MaxLevel);
		for (int32 i = 0; i < Ab.Num(); ++i)
		{
			HDText(FString::Printf(TEXT("%s  %s"), *Ab[i].Label, *Ab[i].Value), PIvory, X + 14.f, TY, Font, 0.95f);
			if (Lv < USkillComponent::MaxLevel && Top.IsValidIndex(i))
			{
				const FString TS = FString::Printf(TEXT("at %d: %s"), USkillComponent::MaxLevel, *Top[i].Value);
				float W2 = 0.f, H2 = 0.f;
				HDTextSize(TS, W2, H2, Font, 0.85f);
				HDText(TS, PGrey, X + W - 14.f - W2, TY + 1.f, Font, 0.85f);
			}
			TY += 24.f;
		}
		TY += 8.f;
	}

	// Every unlock by level
	HDText(TEXT("UNLOCKS"), PHead, X + 14.f, TY, Font, 0.8f);
	TY += 24.f;
	const float RowH = 27.f;
	const int32 Visible = FMath::Max(1, FMath::FloorToInt((Bottom - TY) / RowH));
	int32 NextIdx = U.Num();
	for (int32 i = 0; i < U.Num(); ++i) if (U[i].Level > Lv) { NextIdx = i; break; }
	const int32 MaxScroll = FMath::Max(0, U.Num() - Visible);
	if (GuideScrollSkill != Skill) { GuideScrollSkill = Skill; GuideScroll = float(FMath::Clamp(NextIdx - 2, 0, MaxScroll)); }   // (opens with the next unlock in view)
	if (APlayerController* PC = GetOwningPlayerController(); PC && Over(X, Y, W, H))
	{
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) GuideScroll -= 2.f;
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) GuideScroll += 2.f;
	}
	GuideScroll = FMath::Clamp(GuideScroll, 0.f, float(MaxScroll));
	const int32 First = FMath::RoundToInt(GuideScroll);
	for (int32 i = First; i < U.Num() && i < First + Visible; ++i)
	{
		const JeebGuide::FUnlock& X1 = U[i];
		const bool bHave = X1.Level <= Lv, bNext = i == NextIdx;
		const FLinearColor C = bHave ? FLinearColor(0.6f, 0.8f, 0.6f) : bNext ? PGold : FLinearColor(0.55f, 0.57f, 0.62f);
		if (bNext) Tile(X + 8.f, TY - 3.f, W - 16.f, RowH - 1.f, FLinearColor(1.f, 0.78f, 0.35f), 0.3f, false);
		QuestTickMark(X + 14.f, TY + 2.f, 15.f, bHave, bHave ? FLinearColor(0.45f, 0.85f, 0.45f) : C);
		HDText(FString::FromInt(X1.Level), C, X + 40.f, TY, Font, 0.95f);
		FString Txt = X1.Text;
		if (bNext) Txt += FString::Printf(TEXT("   (%d to go)"), X1.Level - Lv);
		HDText(Txt, C, X + 74.f, TY, Font, 0.95f);
		TY += RowH;
	}
	if (MaxScroll > 0)
	{
		const FString More = FString::Printf(TEXT("%d - %d of %d   (wheel to scroll)"), First + 1, FMath::Min(U.Num(), First + Visible), U.Num());
		float MW = 0.f, MH = 0.f;
		HDTextSize(More, MW, MH, Font, 0.75f);
		HDText(More, PGrey, X + W - 14.f - MW, Y + H - MH - 4.f, Font, 0.75f);
	}
}

// ---------------------------------------------------------------------------------------------------
// Test pictures (not in Shipping): -JeebShot -ShotProgress, single player. From 9 s, a stage every 2.6 s, a picture 1.2 s into each:
// Saved/Shots/prog_<stage>_<height>.png. A real level-up (Mining 9 to 10) with XP drops, a steady skill's card, the banner (over your own
// knight here), the skills screen and four guides, the journal and QUEST COMPLETE with quest points, the setting, the Tab panel's
// total, and the hint over a node above your level. Log lines JEEBPROG.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::ProgressShotSequence(AKnightCharacter* Knight)
{
#if !UE_BUILD_SHIPPING
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("JeebShot")) && FParse::Param(FCommandLine::Get(), TEXT("ShotProgress"));
	if (!bOn || !Knight || !GetWorld() || Knight->GetNetMode() != NM_Standalone) return;
	USkillComponent* Sk = Knight->GetSkills();
	UQuestComponent* Qc = Knight->GetQuests();
	if (!Sk || !Qc) return;
	const float Now = GetWorld()->GetTimeSeconds();
	constexpr float First = 9.f, Each = 2.6f, Snap = 1.2f;
	static const TCHAR* Names[] = { TEXT("levelup"), TEXT("card_steady"), TEXT("banner"), TEXT("skills_attack"), TEXT("guide_mining"), TEXT("guide_smithing"),
		TEXT("guide_climbing"), TEXT("journal"), TEXT("quest_complete"), TEXT("settings"), TEXT("panel"), TEXT("nodehint") };
	constexpr int32 NumStages = UE_ARRAY_COUNT(Names);
	if (Now < First) return;
	const int32 Want = FMath::FloorToInt((Now - First) / Each);
	auto CloseAll = [&]()
	{
		if (Knight->IsSettingsOpen()) Knight->ToggleSettings();
		if (Knight->IsSkillsOpen()) Knight->ToggleSkills();
		Knight->SetPanelCursor(false);
		bShotSelfBanner = false; bCardOn = false; Sk->LevelNotes.Reset();
	};
	// a spread of levels for the screens (no level-up events: RestoreSkills writes XP straight in)
	auto Spread = [&]()
	{
		static const int32 Lv[JeebNumSkills] = { 12, 16, 11, 7, 14, 12, 8, 5, 9, 6, 5, 1, 1, 10, 4, 3 };   // (in ESkillType order)
		TArray<int32> XP; TArray<uint8> Known;
		for (int32 i = 0; i < JeebNumSkills; ++i)
		{
			const ESkillType T = static_cast<ESkillType>(i);
			XP.Add(USkillComponent::XPForLevel(T, Lv[i]) + (USkillComponent::XPForLevel(T, Lv[i] + 1) - USkillComponent::XPForLevel(T, Lv[i])) * (3 + i % 5) / 9);
			Known.Add(T == ESkillType::Stamina || T == ESkillType::Riding ? 0 : 1);
		}
		Sk->RestoreSkills(XP, Known, Sk->GetIngots());
	};
	if (Want != ProgressShotStage)
	{
		if (Want >= NumStages) { UE_LOG(LogTemp, Log, TEXT("JEEBPROG done")); if (APlayerController* PC = GetOwningPlayerController()) PC->ConsoleCommand(TEXT("quit")); ProgressShotStage = Want; return; }
		ProgressShotStage = Want; bProgressShotTaken = false;
		const FString N = Names[Want];
		CloseAll();
		if (N == TEXT("levelup"))
		{
			Sk->SetAllLevels(9);
			Sk->XPDrops.Reset();
			Sk->AddXP(ESkillType::Woodcutting, 48);
			Sk->AddXP(ESkillType::Attack, 12);
			Sk->AddXP(ESkillType::Mining, USkillComponent::XPForLevel(ESkillType::Mining, 10) - Sk->GetXPTotal(ESkillType::Mining) + 35);   // (a real level-up: the card, the effect, the chime, a drop)
		}
		else if (N == TEXT("card_steady")) Sk->AddXP(ESkillType::Climbing, USkillComponent::XPForLevel(ESkillType::Climbing, 10) - Sk->GetXPTotal(ESkillType::Climbing) + 5);
		else if (N == TEXT("banner")) { bShotSelfBanner = true; Knight->PlayLevelUp(static_cast<uint8>(ESkillType::Woodcutting), 16); }
		else if (N.StartsWith(TEXT("skills")) || N.StartsWith(TEXT("guide")))
		{
			Spread();
			GuideSkill = static_cast<int32>(N == TEXT("guide_mining") ? ESkillType::Mining : N == TEXT("guide_smithing") ? ESkillType::Smithing : N == TEXT("guide_climbing") ? ESkillType::Climbing : ESkillType::Attack);
			GuideScrollSkill = -1;
			Knight->ToggleSkills();
		}
		else if (N == TEXT("journal") || N == TEXT("quest_complete"))
		{
			auto Prog = [](const TCHAR* K, uint8 S, bool bD) { FQuestProgress P; P.Key = K; P.Step = S; P.bDone = bD; return P; };
			Qc->Quests = { Prog(TEXT("Kindling"), 1, true), Prog(TEXT("Hearth"), 2, true), Prog(TEXT("Ruins"), 1, true), Prog(TEXT("Thieves"), 1, true), Prog(TEXT("Supper"), 0, false), Prog(TEXT("HollowWarden"), 2, false) };   // (Hollow Warden on its find step, 2026-12-08)
			if (N == TEXT("journal")) { Knight->ToggleSettings(); SettingsTab = 6; bSettingsWasOpen = true; QuestTab = 0; QuestSel = TEXT("HollowWarden"); }
			else { const JeebQuests::FQuestDef* Q = JeebQuests::FindQuest(TEXT("Thieves")); Qc->DoneTitle = Q ? Q->Title : FString(TEXT("Thieves")); Qc->DoneTime = FPlatformTime::Seconds() - 0.6; }
		}
		else if (N == TEXT("settings")) { Knight->ToggleSettings(); SettingsTab = 1; bSettingsWasOpen = true; }
		else if (N == TEXT("panel")) { Spread(); Knight->SetPanelCursor(true); }
		else if (N == TEXT("nodehint"))
		{
			// the nearest rock or tree above level 1 within 200 m: every skill back to 1, the knight 2.4 m off it, looking at it
			TArray<int32> Zero; Zero.SetNumZeroed(JeebNumSkills); TArray<uint8> Known; Known.Init(1, JeebNumSkills);
			Sk->RestoreSkills(Zero, Known, Sk->GetIngots());
			AResourceNode* Best = nullptr; float BestD = 20000.f;
			for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It)
			{
				if (It->LevelNeeded() <= 1 || It->IsHidden()) continue;
				const float D = FVector::Dist2D(It->GetActorLocation(), Knight->GetActorLocation());
				if (D < BestD) { BestD = D; Best = *It; }
			}
			if (Best)
			{
				const FVector To = (Knight->GetActorLocation() - Best->GetActorLocation()).GetSafeNormal2D();
				const FVector At = Best->GetActorLocation() + To * 240.f + FVector(0.f, 0.f, 120.f);
				Knight->TeleportTo(At, (-To).Rotation(), false, true);
				if (APlayerController* PC = GetOwningPlayerController()) PC->SetControlRotation(FRotator(-12.f, (-To).Rotation().Yaw, 0.f));
				UE_LOG(LogTemp, Log, TEXT("JEEBPROG nodehint: %s needs %d, %.0f m off"), *Best->GetName(), Best->LevelNeeded(), BestD / 100.f);
			}
			else UE_LOG(LogTemp, Log, TEXT("JEEBPROG nodehint: no node above level 1 within 200 m"));
			HintScanAt = 0.0;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBPROG stage %s"), *N);
	}
	if (!bProgressShotTaken && ProgressShotStage < NumStages && Now - First - ProgressShotStage * Each > (ProgressShotStage == NumStages - 1 ? 2.2f : ProgressShotStage == 0 ? 0.5f : Snap) && Canvas)
	{
		bProgressShotTaken = true;
		const FString F = FString::Printf(TEXT("prog_%s_%d.png"), Names[ProgressShotStage], FMath::RoundToInt(Canvas->ClipY));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / F, true, false);
		UE_LOG(LogTemp, Log, TEXT("JEEBPROG shot %s"), *F);
	}
#endif
}
