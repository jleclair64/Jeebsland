#include "KnightHUD.h"
#include "KnightGameState.h"
#include "SkillComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "KnightCharacter.h"
#include "KnightMovement.h"
#include "Pig.h"
#include "FoeKnight.h"
#include "Loot.h"
#include "Npc.h"
#include "Goblins.h"
#include "Diggers.h"
#include "HealthComponent.h"
#include "Combat.h"
#include "Lore.h"
#include "Horse.h"
#include "MiningRock.h"
#include "Terrain.h"
#include "OakHill.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Inventory.h"
#include "CanvasItem.h"
#include "Store.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Guards.h"
#include "TextureResource.h"
#include "RenderUtils.h"
#include "Messages.h"
#include "Stealth.h"

using namespace JeebItems;

// ===================================================================================================
// The screen
// ===================================================================================================
void AKnightHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine) return;

	UFont* Font = GEngine->GetMediumFont();
	// Make the sharp copies of the font once (runtime fonts only: their size can simply be raised)
	if (!HDFonts[0] && Font)
	{
		HDFonts[0] = Font;
		if (Font->FontCacheType == EFontCacheType::Runtime)
		{
			for (int32 k = 2; k <= 4; ++k)
			{
				UFont* F = DuplicateObject<UFont>(Font, this);
				F->LegacyFontSize = Font->LegacyFontSize * k;
				HDFonts[k - 1] = F;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("HUD font: %s, runtime %d, size %d"), *Font->GetName(), Font->FontCacheType == EFontCacheType::Runtime ? 1 : 0, Font->LegacyFontSize);
	}

	APlayerController* PC = GetOwningPlayerController();
	bUIHaveMouse = PC && PC->GetMousePosition(UIMouseX, UIMouseY);
	// (last frame's titles cover this frame's marks: KnightHUD.h UnderTitle)
	TitleCoverA = NextTitleA; TitleCoverBottom = NextTitleBottom;
	NextTitleA = 0.f; NextTitleBottom = 0.f;
	TagRects.Reset();
	const bool bDownNow = PC && PC->IsInputKeyDown(EKeys::LeftMouseButton);
	bUIClick = bDownNow && !bUIWasDown;
	bUIRelease = bUIWasDown && !bDownNow;
	bUIWasDown = bDownNow;
	const bool bRightNow = PC && PC->IsInputKeyDown(EKeys::RightMouseButton);
	bUIRightClick = bRightNow && !bRightWasDown;
	bRightWasDown = bRightNow;
	TipLines.Reset();
	DrawFps();

	// (agent worldload, 2026-12-11) online, while this machine is still building the world: only the loading screen
	if (GetNetMode() == NM_Client && AKnightGameState::WorldLoading(this)) { HideTyping(); DrawWorldLoading(false); return; }

	// No knight: the starting screen, or (online) waiting for the server to let us in
	APawn* Pawn = GetOwningPawn();
	if (!Pawn) { DrawNoKnight(); return; }
	AKnightCharacter* Knight = Cast<AKnightCharacter>(Pawn);
	if (bLevelTyping && !(Knight && Knight->IsPanelCursor() && !Knight->IsUIOpen())) bLevelTyping = false;   // (the test kit's level box: only while the Tab windows are up)
	if (bLookTyping && !(Knight && Knight->IsSettingsOpen() && SettingsTab == 5)) bLookTyping = false;   // (the look tab's preset name box)
	if (MktField && !(Knight && (Knight->IsTradeOpen() || (Knight->IsBankOpen() && BankTab == 1)))) MktField = 0;   // (the Market's and the trade's boxes: only while their window is up)
	if (!bChatOpen && !bLevelTyping && !bLookTyping && !MktField) HideTyping();
	else if ((bLevelTyping || bLookTyping || MktField) && !bChatOpen) EnsureTyping();   // (while typing a level, the keys go to the box, not to the knight)
	USkillComponent* Skills = Pawn->FindComponentByClass<USkillComponent>();
	if (!Skills || !Knight) return;
	InvCellCount = 0; bHotCells = false; RectCount = 0; WornCellCount = 0; LootCellCount = 0; bPotionCell = false; bDefCell = false;
	TickMapSampling();   // (the world map's pictures, a little each frame until done: KnightHUDMap.cpp)
	TipLines.Reset();
	QuestShotSequence(Knight);   // (-JeebShot -ShotQuestHUD: the quest tracker, marker and journal pictures, KnightHUDQuests.cpp)
	ShotUISequence(Knight);   // (test pictures of every screen with -ShotUI; does nothing otherwise or in Shipping)
	DeedsShotSequence(Knight);   // (-JeebShot -ShotDeeds: the deeds and keepsakes pages and the name tags; KnightHUDDeeds.cpp)
	ProgressShotSequence(Knight);   // (-JeebShot -ShotProgress: XP drops, the level-up card and banner, the skills guide, quest points; KnightHUDProgress.cpp)

	// A dropped thing close by says what it is (the same description you see in the inventory), floating above it
	if (PC && !Knight->IsUIOpen())
	{
		ALootDrop* Best = nullptr;
		float BestD = 300.f;
		for (TActorIterator<ALootDrop> It(GetWorld()); It; ++It)
		{
			if (!It->IsItemLook()) continue;
			const float D = FVector::Dist2D(It->GetActorLocation(), Pawn->GetActorLocation());
			if (D < BestD) { BestD = D; Best = *It; }
		}
		FVector2D SP;
		if (Best && PC->ProjectWorldLocationToScreen(Best->TopOfLook() + FVector(0.f, 0.f, 10.f), SP))
		{
			TArray<FString> Lines;
			if (const int32 Id = Best->ShownId())
			{
				ItemTip(Id);
				Lines = TipLines;
				TipLines.Reset();
				if (Lines.Num() > 0 && Best->ShownCount() > 1) Lines[0] += FString::Printf(TEXT("  x%d"), Best->ShownCount());
			}
			else if (Best->GetIngots() > 0) Lines = { TEXT("Ingots"), FString::Printf(TEXT("%d ingots"), Best->GetIngots()) };
			DrawLinesAt(Lines, SP.X, SP.Y, FMath::Clamp((300.f - BestD) / 80.f, 0.f, 1.f) * UnderTitle(SP.Y), Best->ShownId());   // fades in over the last metre
		}
	}

	// Stealth marks (2026-11-26, Stealth.h): a yellow "!" over an animal or bandit that is suspicious, a red one as it notices someone
	if (PC && !Knight->IsUIOpen())
	{
		const double NowS = FPlatformTime::Seconds();
		for (const TWeakObjectPtr<UStealthSense>& SnW : UStealthSense::All())
		{
			const UStealthSense* Sn = SnW.Get();
			const AActor* Who = Sn ? Sn->GetOwner() : nullptr;
			if (!Who || Sn->Mark() == 0 || Who->IsHidden() || Who->GetWorld() != GetWorld()) continue;
			const UHealthComponent* H = Who->FindComponentByClass<UHealthComponent>();
			if (H && H->Cur <= 0) continue;
			const FVector Top = Who->GetActorLocation() + FVector(0.f, 0.f, (H ? H->BarHeight : 150.f) + 45.f);
			const float D = FVector::Dist(Top, Pawn->GetActorLocation());
			const float A = FMath::Clamp((6000.f - D) / 1000.f, 0.f, 1.f);   // full within 50 m, gone past 60 m
			if (A <= 0.f) continue;
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Top, SP)) continue;
			const bool bAlert = Sn->Mark() == 2;
			const float Sc = bAlert ? 3.2f : 2.6f + 0.25f * float(FMath::Sin(NowS * 8.0));   // (the yellow one throbs a little)
			float TW = 0.f, TH = 0.f;
			HDTextSize(TEXT("!"), TW, TH, Font, Sc);
			const FLinearColor C = bAlert ? FLinearColor(1.f, 0.22f, 0.12f, A) : FLinearColor(1.f, 0.85f, 0.2f, A);
			HDText(TEXT("!"), FLinearColor(0.f, 0.f, 0.f, 0.75f * A), SP.X - TW * 0.5f + 2.f, SP.Y - TH + 2.f, Font, Sc);
			HDText(TEXT("!"), C, SP.X - TW * 0.5f, SP.Y - TH, Font, Sc);
		}
	}

	// The alarm (2026-11-26, Guards.h): a townsperson who heard a thief shouts in a speech bubble under a red "!", those near them a yellow
	// "!"; the town guards' own lines, a red "!" over one who is chasing, their name when you are close; and to the thief, a warning
	if (PC && !Knight->IsUIOpen())
	{
		auto Mark = [&](const FVector& Top, bool bRed, float A, const FString& Line, float LineA)
		{
			const float D = FVector::Dist(Top, Pawn->GetActorLocation());
			A *= FMath::Clamp((5000.f - D) / 1000.f, 0.f, 1.f);   // (full within 40 m, gone past 50 m)
			if (A <= 0.f) return;
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Top, SP)) return;
			const float Sc = bRed ? 3.2f : 2.6f;
			float TW = 0.f, TH = 0.f;
			HDTextSize(TEXT("!"), TW, TH, Font, Sc);
			const FLinearColor C = bRed ? FLinearColor(1.f, 0.22f, 0.12f, A) : FLinearColor(1.f, 0.85f, 0.2f, A);
			HDText(TEXT("!"), FLinearColor(0.f, 0.f, 0.f, 0.75f * A), SP.X - TW * 0.5f + 2.f, SP.Y - TH + 2.f, Font, Sc);
			HDText(TEXT("!"), C, SP.X - TW * 0.5f, SP.Y - TH, Font, Sc);
			const float La = LineA * FMath::Clamp((3500.f - D) / 1000.f, 0.f, 1.f);   // (the words within 25 m)
			if (Line.IsEmpty() || La <= 0.f) return;
			float LW = 0.f, LH = 0.f;
			HDTextSize(Line, LW, LH, Font, 1.7f);
			const float Pad = 8.f, BX = SP.X - LW * 0.5f - Pad, BY = SP.Y - TH - LH - 2.f * Pad - 6.f;
			DrawRect(FLinearColor(0.98f, 0.96f, 0.9f, 0.92f * La), BX, BY, LW + 2.f * Pad, LH + 2.f * Pad);
			DrawRect(FLinearColor(0.98f, 0.96f, 0.9f, 0.92f * La), SP.X - 5.f, BY + LH + 2.f * Pad, 10.f, 5.f);   // (the bubble's tail)
			HDText(Line, FLinearColor(0.12f, 0.08f, 0.05f, La), BX + Pad, BY + Pad, Font, 1.7f);
		};
		for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
		{
			FString Line; bool bShout = false; float BubA = 0.f, MarkA = 0.f;
			if (!It->AlarmShown(Line, bShout, BubA, MarkA)) continue;
			Mark(FVector(It->GetActorLocation().X, It->GetActorLocation().Y, It->HeadTopZ() + 40.f), bShout, MarkA, Line, BubA);
		}
		// (2026-12-09) townsfolk talking among themselves (Chatter.csv, NpcLife.h) and wild goblins muttering: a smaller speech bubble over the
		// speaker, the words within 18 m (fading out to 22 m), nothing over someone already shown alarmed
		auto Chatter = [&](const FVector& Top, const FString& Line, float A)
		{
			const float D = FVector::Dist(Top, Pawn->GetActorLocation());
			A *= FMath::Clamp((2200.f - D) / 400.f, 0.f, 1.f);
			if (A <= 0.01f || Line.IsEmpty()) return;
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Top, SP)) return;
			float LW = 0.f, LH = 0.f;
			HDTextSize(Line, LW, LH, Font, 1.45f);
			const float Pad = 7.f, BX = SP.X - LW * 0.5f - Pad, BY = SP.Y - LH - 2.f * Pad - 6.f;
			DrawRect(FLinearColor(0.98f, 0.96f, 0.9f, 0.88f * A), BX, BY, LW + 2.f * Pad, LH + 2.f * Pad);
			DrawRect(FLinearColor(0.98f, 0.96f, 0.9f, 0.88f * A), SP.X - 4.f, BY + LH + 2.f * Pad, 8.f, 5.f);   // (the bubble's tail)
			HDText(Line, FLinearColor(0.12f, 0.08f, 0.05f, A), BX + Pad, BY + Pad, Font, 1.45f);
		};
		for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
		{
			FString Line, L2; float A = 0.f; bool bS = false; float Ba = 0.f, Ma = 0.f;
			if (!It->ChatShown(Line, A) || It->AlarmShown(L2, bS, Ba, Ma)) continue;
			Chatter(FVector(It->GetActorLocation().X, It->GetActorLocation().Y, It->HeadTopZ() + 45.f), Line, A);
		}
		for (TActorIterator<AGoblin> It(GetWorld()); It; ++It)
		{
			FString Line; float A = 0.f;
			if (It->MutterShown(Line, A)) Chatter(It->GetActorLocation() + FVector(0.f, 0.f, 120.f), Line, A);
		}
		for (TActorIterator<ADigger> It(GetWorld()); It; ++It)   // (2026-12-11: the Grabber diggers dig muttering and shout when they spot you, Diggers.h)
		{
			FString Line; float A = 0.f;
			if (It->SayShown(Line, A)) Chatter(It->GetActorLocation() + FVector(0.f, 0.f, 125.f), Line, A);
		}
		for (TActorIterator<ATownGuard> It(GetWorld()); It; ++It)
		{
			float SayA = 0.f;
			const FString Line = It->SayingNow(SayA);
			const bool bChase = It->Mode() == ATownGuard::EMode::Chase;
			const FVector Top(It->GetActorLocation().X, It->GetActorLocation().Y, It->HeadZ() + 40.f);
			if (bChase || !Line.IsEmpty()) Mark(Top, true, bChase ? 1.f : 0.f, Line, SayA);
			const float D = FVector::Dist2D(Top, Pawn->GetActorLocation());
			const float A = FMath::Clamp((800.f - D) / 150.f, 0.f, 1.f);   // (the name within 6.5 m)
			FVector2D SP;
			if (A > 0.f && !bChase && Line.IsEmpty() && PC->ProjectWorldLocationToScreen(Top - FVector(0.f, 0.f, 25.f), SP))
			{
				const FString Nm = TEXT("Town Guard");
				float TW = 0.f, TH = 0.f;
				HDTextSize(Nm, TW, TH, Font, 2.f);
				HDText(Nm, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), SP.X - TW * 0.5f + 2.f, SP.Y - TH + 2.f, Font, 2.f);
				HDText(Nm, FLinearColor(0.55f, 0.75f, 1.f, 0.95f * A), SP.X - TW * 0.5f, SP.Y - TH, Font, 2.f);
			}
		}
		if (JeebGuards::IsChased(Knight))
		{
			const FString W = TEXT("A guard is after you! Leave town or hide.");
			float TW = 0.f, TH = 0.f;
			HDTextSize(W, TW, TH, Font, 2.2f);
			const float A = 0.75f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.f);
			HDText(W, FLinearColor(0.f, 0.f, 0.f, 0.8f), Canvas->ClipX * 0.5f - TW * 0.5f + 2.f, Canvas->ClipY * 0.2f + 2.f, Font, 2.2f);
			HDText(W, FLinearColor(1.f, 0.3f, 0.2f, A), Canvas->ClipX * 0.5f - TW * 0.5f, Canvas->ClipY * 0.2f, Font, 2.2f);
		}
	}

	// Name tags over villagers, only when you are within a few steps (fading in over the last metre)
	if (PC && !Knight->IsUIOpen())
	{
		TArray<TPair<FString, FVector2D>> TagsDrawn;   // (two people of one name standing together drew their tag twice, a doubled label: draw it once)
		for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
		{
			// (just over the head of the body shown: 15 cm over its top, ANpc::HeadTopZ; it floated 30-45 cm up, review 2026-11-18)
			const FVector Head(It->GetActorLocation().X, It->GetActorLocation().Y, It->HeadTopZ() + 15.f);
			const float D = FVector::Dist2D(Head, Pawn->GetActorLocation());
			float A = FMath::Clamp((350.f - D) / 100.f, 0.f, 1.f);   // full at 2.5 m, gone past 3.5 m
			if (A <= 0.f) continue;
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Head, SP)) continue;
			A *= UnderTitle(SP.Y);
			if (A <= 0.01f) continue;
			const FString Nm = It->GetNpcName();
			float TW = 0.f, TH = 0.f;
			HDTextSize(Nm, TW, TH, Font, 2.f);
			bool bTwin = false;
			for (const TPair<FString, FVector2D>& T : TagsDrawn) if (T.Key == Nm && FVector2D::Distance(T.Value, SP) < TH * 1.5f) { bTwin = true; break; }
			if (bTwin) continue;
			TagsDrawn.Add(TPair<FString, FVector2D>(Nm, SP));
			TagRects.Add(FBox2D(FVector2D(SP.X - TW * 0.5f, SP.Y - TH), FVector2D(SP.X + TW * 0.5f, SP.Y)));
			HDText(Nm, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), SP.X - TW * 0.5f + 2.f, SP.Y - TH + 2.f, Font, 2.f);
			HDText(Nm, FLinearColor(1.f, 0.85f, 0.45f, 0.95f * A), SP.X - TW * 0.5f, SP.Y - TH, Font, 2.f);
		}
	}

	// Name of the town you appear in, fading in and out when the game starts
	// (Oak Hill, where new players and the fallen appear; nothing elsewhere: the other towns show their own as you walk in)
	{
		const float T = GetWorld()->GetTimeSeconds();
		const float Alpha = FMath::Clamp(FMath::Min(T / 1.2f, (7.f - T) / 1.5f), 0.f, 1.f);
		if (Alpha > 0.f)
		{
			const bool bAtOak = Pawn && JeebOakHill::Enabled() && JeebOakHill::InBox(Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y);
			if (bAtOak) TitleBanner(TEXT("OAK HILL"), Canvas->ClipY * 0.14f, FMath::Clamp(Canvas->ClipY * 0.049f, 30.f, 62.f), Alpha);
		}
	}

	// (test pictures: the game's and a town's title, as the start screen shows them. Blackrock's own walk-in title went with the town, 2026-11-22)
	{
		static const bool bShotBanner = FParse::Param(FCommandLine::Get(), TEXT("ShotBanner"));
		if (bShotBanner)
		{
			TitleBanner(TEXT("JEEBSLAND"), Canvas->ClipY * 0.08f, Canvas->ClipY * 0.085f, 1.f);
			TitleBanner(TEXT("OAK HILL"), Canvas->ClipY * 0.24f, FMath::Clamp(Canvas->ClipY * 0.049f, 30.f, 62.f), 1.f);
		}
	}
	// The other towns' names, the same way (2026-11-21, owner: "add the name so it shows up when you walk into the town area"): Oak Hill,
	// Steele Creek and the sites of the towns still to be built (JeebOpen::Sites: a placeholder house each)
	{
		const FVector2D At(Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y);
		int32 Now = -1; FString Name;
		auto Within = [&](int32 Idx, const FVector2D& Mid, float Radius, const TCHAR* Nm)
		{
			if (Now >= 0 || FVector2D::Distance(At, Mid) > Radius + (AreaIn == Idx ? 1000.f : 0.f)) return;   // (10 m of slack on the way out, so the edge can't flicker)
			Now = Idx; Name = FString(Nm).ToUpper();
		};
		if (JeebOakHill::Enabled()) Within(0, FVector2D(JeebOakHill::PosX, JeebOakHill::PosY), 7500.f, TEXT("Oak Hill"));
		if (JeebSteele::Enabled()) Within(1, FVector2D(JeebSteele::PosX, JeebSteele::PosY), 7000.f, TEXT("Steele Creek"));
		const TArray<JeebOpen::FSite>& Sites = JeebOpen::Sites();
		for (int32 s = 0; s < Sites.Num(); ++s) Within(2 + s, Sites[s].Pos, Sites[s].Radius, Sites[s].Name);
		const float T = GetWorld()->GetTimeSeconds();
		if (Now != AreaIn)
		{
			if (Now >= 0 && T > 8.f) { AreaBannerT = T; AreaName = Name; }
			AreaIn = Now;
		}
		static const bool bShotArea = FParse::Param(FCommandLine::Get(), TEXT("ShotBanner"));
		const float Age = T - AreaBannerT;
		if (AreaBannerT > 0.f && Age < 4.5f && !bShotArea)
		{
			const float A = FMath::Clamp(FMath::Min(Age / 0.8f, (4.5f - Age) / 1.2f), 0.f, 1.f);
			TitleBanner(AreaName, Canvas->ClipY * 0.15f, FMath::Clamp(Canvas->ClipY * 0.049f, 30.f, 62.f), A);
		}
	}


	DrawPvp(Pawn->GetActorLocation(), GetWorld()->GetTimeSeconds());   // (PvP zones: the red title on entering and the icon while inside: KnightHUDPvp.cpp)
	DrawBoss(Knight);   // (the cave troll's wide health bar in Trollmaw Cave: KnightHUDBoss.cpp)
	DrawPit(Knight);   // (Steele Creek's pit: the wager picker, the match and the queue position: KnightHUDPit.cpp)
	DrawStones();   // (the stone circles' noon event: KnightHUDStones.cpp)
	// (2026-11-27: the trade window and the Market tab fill the middle of the screen: no minimap or hotbar over their CONFIRM and rows)
	bool bBigWindow = Knight->IsTradeOpen() || (Knight->IsBankOpen() && BankTab == 1);
#if !UE_BUILD_SHIPPING
	bBigWindow = bBigWindow || ShotUIBigWindow();
#endif
	if (!bBigWindow) DrawMinimap(Pawn);
	DrawChat(Knight, PC);   // (before the side panel: its drop box also uses Enter)
	if (!bBigWindow) DrawWeaponBar(Knight);
	DrawReticle(Knight);
	DrawFishAim(Knight);   // (the fishing cast: KnightHUDFish.cpp)
	if (!bBigWindow) DrawBaitChip(Knight);
	DrawCastReticle(Knight);   // (the wand and staff: KnightHUDReticle.cpp)
	if (!Knight->IsUIOpen() && !bBigWindow && !bEmoteWheel && (Knight->GetPanelAlways() || Knight->IsPanelCursor())) DrawSidePanel(Knight);   // (not under the emote wheel)
	if (!Knight->IsUIOpen()) DrawSkillPopup(Skills);
	if (!Knight->IsUIOpen() && !bBigWindow) { DrawXPDrops(Knight); DrawNodeHint(Knight, PC); }   // (KnightHUDProgress.cpp)
	if (!bBigWindow) DrawNameTags(Knight, PC);   // ("Name (level N)" over players, foes and beasts: KnightHUDDeeds.cpp)
	DrawLevelBanners(Knight, PC);   // (over another player who just levelled)
	DrawEmoteWheel(Knight, PC);   // (B: KnightHUDEmotes.cpp; on top)

	// Game messages, newest at the bottom, fading out
	{
		TArray<JeebMsg::FMsg>& Msgs = JeebMsg::All();
		const double NowS = FPlatformTime::Seconds();
		Msgs.RemoveAll([&](const JeebMsg::FMsg& M) { return NowS - M.Born > M.Life; });
		float Y = Canvas->ClipY - 190.f;
		for (int32 i = Msgs.Num() - 1; i >= 0 && i >= Msgs.Num() - 4; --i)
		{
			const JeebMsg::FMsg& M = Msgs[i];
			const float Age = float(NowS - M.Born);
			const float A = FMath::Clamp(FMath::Min(Age / 0.15f, (M.Life - Age) / 0.6f), 0.f, 1.f);
			float TW = 0.f, TH = 0.f;
			HDTextSize(M.Text, TW, TH, Font, 1.15f);
			const float X = (Canvas->ClipX - TW) * 0.5f;
			Panel(X - 10.f, Y - 3.f, TW + 20.f, TH + 6.f, 0.8f * A);
			HDText(M.Text, FLinearColor(M.Color.R, M.Color.G, M.Color.B, A), X, Y, Font, 1.15f);
			Y -= TH + 10.f;
		}
	}

	// The stamina bar is hidden (stamina still works, it just is not drawn)

	// Health bars: thin, long, soft in colour and low on the screen. Yours is the lowest; the horse's sits above it while you ride.
	const float BarW = 480.f, BarH = 6.f;
	const float BarX = (Canvas->ClipX - BarW) * 0.5f;
	{
		const float BY = Canvas->ClipY - 28.f;
		const float F = FMath::Clamp(Knight->GetHealth() / (float)FMath::Max(1, Knight->GetMaxHealth()), 0.f, 1.f);
		const FLinearColor HpCol = (F < 0.18f) ? FLinearColor(0.72f, 0.14f, 0.12f) : (F < 0.4f ? FLinearColor(0.82f, 0.68f, 0.18f) : FLinearColor(0.28f, 0.62f, 0.30f));
		Gauge(BarX, BY, BarW, BarH, F, HpCol, F < 0.18f);   // throbs when nearly dead
		// Running stamina (2026-11-23, knight and wizard; the size is the Agility skill): a gold bar just over his health, shown while it
		// is not full (and 0.6 s after), red and throbbing once run dry until it has refilled enough to sprint again.
		if (Knight->ShowsRunBar())
		{
			static double RunBarSeen = -10.0;
			const double NowR = GetWorld()->GetTimeSeconds();
			const float SF = FMath::Clamp(Knight->GetStaminaFraction(), 0.f, 1.f);
			if (SF < 0.999f) RunBarSeen = NowR;
			if (NowR - RunBarSeen < 0.6)
				Gauge(BarX, BY - BarH - 5.f, BarW, BarH - 1.f, SF, Knight->IsExhausted() ? FLinearColor(0.85f, 0.28f, 0.2f) : FLinearColor(0.95f, 0.75f, 0.2f), Knight->IsExhausted() || SF < 0.2f);
		}
		// (2026-11-22, owner: the wizard's magic, "start at full, then go down with every spell ... then charge back up"): a blue bar just
		// under his health, the server's number (Tuning.ini [Wizard] Magic*). Empty it throbs; spells still go, weaker (AttackLands).
		if (Knight->IsWizard())
		{
			const float M = Knight->GetMagicFraction();
			Gauge(BarX, BY + BarH + 4.f, BarW, BarH - 1.f, M, FLinearColor(0.56f, 0.24f, 0.92f), M < 0.05f);   // (purple since 2026-11-22, owner)
		}
	}

	// Enemy health bars (15 s after a hit, or under half health) and floating damage numbers
	if (PC)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		for (UHealthComponent* H : UHealthComponent::All())
		{
			if (!H || !H->ShowBar(Now) || !H->GetOwner() || H->GetOwner()->IsHidden() || H->GetOwner()->ActorHasTag(TEXT("JeebBossBar"))) continue;   // (a boss has its own wide bar: KnightHUDBoss.cpp)
			const FVector Pt = H->GetOwner()->GetActorLocation() + FVector(0.f, 0.f, H->BarHeight);
			if (FVector::Dist(Pt, Pawn->GetActorLocation()) > 2800.f) continue;
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Pt, SP)) continue;
			const float BW = 76.f, BH = 8.f;
			const float F = FMath::Clamp((float)H->Cur / (float)FMath::Max(1, H->Max), 0.f, 1.f);
			// green, then yellow, then red as it runs down, the same steps as your own bar (owner 2026-11-12)
			const FLinearColor HpCol = (F < 0.18f) ? FLinearColor(0.72f, 0.14f, 0.12f) : (F < 0.4f ? FLinearColor(0.82f, 0.68f, 0.18f) : FLinearColor(0.28f, 0.62f, 0.30f));
			const bool bShield = H->HasShield();
			const float SH = 5.f, SGap = 2.f;   // his shield's health: a thinner steel bar just below
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f), SP.X - BW * 0.5f - 2.f, SP.Y - 2.f, BW + 4.f, BH + 4.f + (bShield ? SH + SGap : 0.f));
			DrawRect(HpCol * 0.25f, SP.X - BW * 0.5f, SP.Y, BW, BH);
			DrawRect(HpCol, SP.X - BW * 0.5f, SP.Y, BW * F, BH);
			if (bShield)
			{
				const float SY = SP.Y + BH + SGap;
				DrawRect(FLinearColor(0.08f, 0.1f, 0.13f, 1.f), SP.X - BW * 0.5f, SY, BW, SH);
				DrawRect(FLinearColor(0.55f, 0.65f, 0.78f), SP.X - BW * 0.5f, SY, BW * H->ShieldFraction(), SH);
			}
			// (a foe's name and level over his bar: DrawNameTags, KnightHUDDeeds.cpp)
		}
		TArray<JeebCombat::FNumber>& Nums = JeebCombat::Numbers();
		for (int32 i = Nums.Num() - 1; i >= 0; --i)
		{
			const float Age = Now - Nums[i].Born;
			if (Age < 0.f || Age > 1.2f) { Nums.RemoveAt(i); continue; }
			FVector2D SP;
			if (!PC->ProjectWorldLocationToScreen(Nums[i].Loc + FVector(0.f, 0.f, 70.f * Age), SP)) continue;
			FLinearColor Col(1.f, 0.07f, 0.05f);   // a strong red
			float Sc = 2.9f;   // 1.8x the old size
			if (Nums[i].Type == JeebCombat::N_Blocked) Col = FLinearColor(0.3f, 0.55f, 1.f);
			else if (Nums[i].Type == JeebCombat::N_Crit) { Col = FLinearColor(1.f, 0.82f, 0.1f); Sc = 4.1f; }
			else if (Nums[i].Type == JeebCombat::N_Headshot)   // a headshot: gold, popping in half as big again and settling over 0.18 s
			{
				Col = FLinearColor(1.f, 0.78f, 0.12f);
				Sc = 4.6f * (1.f + 0.5f * FMath::Clamp(1.f - Age / 0.18f, 0.f, 1.f));
			}
			Col.A = FMath::Clamp((1.2f - Age) / 0.4f, 0.f, 1.f);
			const FString Txt = FString::FromInt(Nums[i].Amount);
			float TW = 0.f, TH = 0.f;
			HDTextSize(Txt, TW, TH, Font, Sc);
			HDText(Txt, FLinearColor(0.f, 0.f, 0.f, Col.A), SP.X - TW * 0.5f + 2.f, SP.Y + 2.f, Font, Sc);
			HDText(Txt, Col, SP.X - TW * 0.5f, SP.Y, Font, Sc);
		}
	}

	// Shield guard: a steel bar like the health bar, just above the weapon slots. It appears when the shield comes up and goes
	// once it is lowered, but stays while the guard is below full, until it has recovered.
	// A broken guard throbs until it is full again.
	if (Knight->GetGuardFraction() > 0.f || Knight->IsGuardBroken())
	{
		const float F = Knight->GetGuardFraction();
		if (F < 0.999f || Knight->IsBlocking())
		{
			const float BY = Canvas->ClipY - 46.f - 46.f - 26.f;
			const float GW = BarW, GX = BarX;
			Gauge(GX, BY, GW, BarH, F, FLinearColor(0.64f, 0.68f, 0.75f), Knight->IsGuardBroken());   // steel
		}
	}

	// Climbing stamina (2026-11-12): a lime-green bar low on the screen, under the knight (never across him: the camera keeps him in the middle) and above the weapon bar, while he climbs, and while it fills again after (gone 0.6 s after
	// it is full). Red and throbbing once emptied: no grabbing again until it is full; it throbs in the last fifth too.
	if (const UKnightMovement* KM = Knight->KnightMove())
	{
		static double ClimbBarSeen = -10.0;
		const double NowC = GetWorld()->GetTimeSeconds();
		const float F = KM->ClimbStamina;
		if (KM->OnWall() || KM->IsCustom(JeebClimb::ClimbUp) || F < 0.999f) ClimbBarSeen = NowC;
		if (NowC - ClimbBarSeen < 0.6)
		{
			const float CW = 300.f, CH = 12.f;   // (thicker and yellower than the health bar, so the two never read as the same)
			Gauge((Canvas->ClipX - CW) * 0.5f, Canvas->ClipY * 0.8f, CW, CH, F, KM->bClimbExhausted ? FLinearColor(0.85f, 0.28f, 0.2f) : FLinearColor(0.64f, 0.92f, 0.2f), KM->bClimbExhausted || F < 0.2f);
		}
		// Swimming (2026-11-13): a sea-blue bar in the same spot (just under the climbing bar if both show) while he swims and while it fills again,
		// red and throbbing in the last fifth; and with his head under water a thin pale breath bar over it, throbbing in its last third
		static double SwimBarSeen = -10.0;
		const float FS = KM->SwimStamina;
		if (KM->InWater() || FS < 0.999f || KM->Breath < 0.999f) SwimBarSeen = NowC;
		if (NowC - SwimBarSeen < 0.6)
		{
			const float CW = 300.f, CH = 12.f;
			const float SX = (Canvas->ClipX - CW) * 0.5f;
			const float SY = Canvas->ClipY * 0.8f + (NowC - ClimbBarSeen < 0.6 ? 20.f : 0.f);
			const bool bLow = FS < 0.2f;
			Gauge(SX, SY, CW, CH, FS, bLow ? FLinearColor(0.85f, 0.28f, 0.2f) : FLinearColor(0.2f, 0.62f, 0.95f), bLow);
			if (KM->Breath < 0.999f)
				Gauge(SX + 40.f, SY - 12.f, CW - 80.f, 6.f, KM->Breath, FLinearColor(0.82f, 0.94f, 1.f), KM->Breath < 0.34f);
		}
	}

	// The troll's charged jump: one bar (owner 2026-11-21, "change the cooldown bar to be the charge bar"). Through the 8 s cooldown the
	// charge bar itself refills, a dim gold (Space is a plain jump then); ready, it hides; held, it fills bright gold with the charge (full: it throbs).
	if (Knight->IsTroll())
	{
		const float CW = 220.f, CH = 8.f;
		const float LX = (Canvas->ClipX - CW) * 0.5f, LY = Canvas->ClipY * 0.8f + 40.f;
		if (Knight->IsLeapCharging()) Gauge(LX, LY, CW, CH, FMath::Max(0.03f, Knight->LeapChargeShare()), FLinearColor(1.f, 0.78f, 0.2f), Knight->LeapChargeShare() >= 1.f);
		else if (Knight->LeapCooldownShare() > 0.f) Gauge(LX, LY, CW, CH, 1.f - Knight->LeapCooldownShare(), FLinearColor(0.55f, 0.43f, 0.11f), false);
		// (2026-11-22) the rush bar, just under it: shows while it is below full; red while he is run dry and easing down
		if (Knight->RushBarShare() < 0.999f) Gauge(LX, LY + 12.f, CW, 6.f, Knight->RushBarShare(), Knight->IsRushTired() ? FLinearColor(0.85f, 0.28f, 0.2f) : FLinearColor(0.64f, 0.92f, 0.2f), Knight->IsRushTired());
	}

	// While riding: the horse's health bar, and its gallop bar above it (2026-11-22)
	if (Knight->IsMounted())
	{
		const float BY = Canvas->ClipY - 46.f - 46.f - 40.f;   // above the shield bar
		const AHorse* RH = Knight->GetRideHorse();
		const float F = (RH && RH->Hp && RH->Hp->Max > 0) ? FMath::Clamp(float(RH->Hp->Cur) / float(RH->Hp->Max), 0.f, 1.f) : 1.f;
		const float G = FMath::Clamp(Knight->GetHorseEnergy() / 100.f, 0.f, 1.f);
		Gauge(BarX, BY - BarH - 6.f, BarW, BarH * 0.7f, G, Knight->IsHorseTired() ? FLinearColor(0.55f, 0.43f, 0.11f) : FLinearColor(0.95f, 0.78f, 0.25f), false);
		const FLinearColor HpCol = (F < 0.18f) ? FLinearColor(0.72f, 0.14f, 0.12f) : (F < 0.4f ? FLinearColor(0.82f, 0.68f, 0.18f) : FLinearColor(0.28f, 0.62f, 0.30f));
		Gauge(BarX, BY, BarW, BarH, F, HpCol, F < 0.18f);
	}

	// The E prompt: an outlined square with an E in it, floating just in front of and above whatever you can use. It fades in
	// as you get close and out as you leave. Things that are not an E action (a lock you cannot pick, a fishing spot) and
	// drops (what is lying there) get a small caption under it instead.
	{
		FString Prompt;
		FVector Anchor;
		bool bE = false;
		const bool bHave = PC && !Knight->IsUIOpen() && Knight->GetInteractPrompt(Prompt) && Knight->GetInteractAnchor(Anchor, bE);
		const float Dt = GetWorld()->GetDeltaSeconds();
		PromptAlpha = FMath::FInterpTo(PromptAlpha, bHave ? 1.f : 0.f, Dt, 12.f);
		if (bHave) { PromptAnchor = Anchor; PromptText = Prompt; bPromptE = bE; }
		FVector2D SP;
		if (PromptAlpha > 0.02f && PC && PC->ProjectWorldLocationToScreen(PromptAnchor, SP))
		{
			const float T = GetWorld()->GetTimeSeconds();
			const float A = PromptAlpha * UnderTitle(SP.Y);   // (under a big title it fades away)
			const float S = 36.f;
			const float Bob = 4.f * FMath::Sin(T * 2.2f) + (1.f - PromptAlpha) * 8.f;   // bobs gently, settles in as it appears
			float X = SP.X - S * 0.5f, Y = SP.Y - S * 0.5f - Bob;
			// (2026-11-18 review: over a person it covered a letter of their name) where it would touch a name tag, it sits just to
			// the right of the name instead, level with it
			for (const FBox2D& R : TagRects)
				if (X < R.Max.X + 6.f && X + S > R.Min.X - 6.f && Y < R.Max.Y + 6.f && Y + S > R.Min.Y - 6.f)
				{
					X = R.Max.X + 12.f;
					Y = R.GetCenter().Y - S * 0.5f - Bob * 0.5f;
					break;
				}
			SP.X = X + S * 0.5f;   // (its caption, if any, follows it)
			if (bPromptE)
			{
				FillRR(X, Y, S, S, 9.f, [&](float) { return FLinearColor(0.f, 0.02f, 0.05f, 0.22f * A); });
				Outline(X, Y, S, S, 9.f, FLinearColor(1.f, 1.f, 1.f, 0.9f * A));
				float TW = 0.f, TH = 0.f;
				HDTextSize(TEXT("E"), TW, TH, Font, 1.5f);
				HDText(TEXT("E"), FLinearColor(1.f, 1.f, 1.f, A), X + (S - TW) * 0.5f, Y + (S - TH) * 0.5f, Font, 1.5f);
			}
			if (!bPromptE || !PromptText.StartsWith(TEXT("Press E")))
			{
				float TW = 0.f, TH = 0.f;
				HDTextSize(PromptText, TW, TH, Font, 1.0f);
				const float CY = bPromptE ? Y + S + 6.f : Y;
				Tile(SP.X - TW * 0.5f - 10.f, CY - 2.f, TW + 20.f, TH + 6.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.5f * A, false);
				HDText(PromptText, FLinearColor(1.f, 1.f, 1.f, A), SP.X - TW * 0.5f, CY + 1.f, Font, 1.0f);
			}
		}
	}

	// (2026-11-26) picking a house container's lock: a bar under the middle of the screen while the server's pick runs (HouseLoot.h)
	{
		const float T = GetWorld()->GetTimeSeconds();
		if (T < Knight->LockPickEnd && Knight->LockPickEnd > Knight->LockPickStart)
		{
			const float F = FMath::Clamp((T - Knight->LockPickStart) / (Knight->LockPickEnd - Knight->LockPickStart), 0.f, 1.f);
			const float W = 260.f, H = 14.f, X = (Canvas->ClipX - W) * 0.5f, Y = Canvas->ClipY * 0.62f;
			const FString Label = TEXT("Picking the lock...");
			float TW = 0.f, TH = 0.f;
			HDTextSize(Label, TW, TH, Font, 1.0f);
			Tile(X - 12.f, Y - TH - 12.f, W + 24.f, TH + H + 22.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f, false);
			HDText(Label, FLinearColor::White, (Canvas->ClipX - TW) * 0.5f, Y - TH - 6.f, Font, 1.0f);
			Gauge(X, Y, W, H, F, FLinearColor(0.95f, 0.78f, 0.3f));
		}
	}

	DrawQuestHUD(Knight, PC);   // (quest marks, the tracker and the J key: KnightHUDQuests.cpp)
	DrawTravelHUD(Knight, PC);  // (fast travel: the count and the DISCOVERED title, KnightHUDTravel.cpp)
	DrawQuestTitle(Knight);     // (over the marks and prompts above)
	DrawDeedTitle(Knight);      // (a finished tier of deeds and a new keepsake: KnightHUDDeeds.cpp)
	DrawLevelCard(Knight);      // (the level-up card: waits for QUEST COMPLETE and a town's title to finish; KnightHUDProgress.cpp)

	// Screens (only one at a time)
	if (Knight->IsSettingsOpen() && !bSettingsWasOpen) SettingsTab = 0;   // it always opens on the map
	bSettingsWasOpen = Knight->IsSettingsOpen();
	if (Knight->IsSettingsOpen()) DrawSettingsScreen(Knight);
	else if (Knight->IsInventoryOpen()) DrawInventoryScreen(Knight);
	else if (Knight->IsSkillsOpen()) DrawSkillsScreen(Knight);
	else if (Knight->IsTradeOpen()) DrawTradeScreen(Knight);   // (2026-11-26: KnightHUDTrade.cpp)
	else if (Knight->IsBankOpen()) DrawBankScreen(Knight);
	else if (Knight->IsShopOpen()) DrawShopScreen(Knight);
	else if (Knight->IsSmithOpen()) DrawSmithScreen(Knight);
	else if (Knight->IsDialogueOpen()) DrawDialogue(Knight);

	TradeRightClick(Knight, PC);   // (right-click another player with the cursor out: ask to trade)
	DrawSwapPopup(Knight);   // (before ProcessDrag: a click on it is not also a click on what is underneath)
	if (!bDropOpen) ProcessDrag(Knight);
	DrawDropBox(Knight);
	DrawDragGhost();
	DrawTip();
	DrawTravelFade(Knight);   // (last: the black over everything round a fast travel)
}

// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawSkills(const USkillComponent* Skills)
{
	UFont* Font = GEngine->GetMediumFont();
	const float Scale = 1.15f;
	const float W = 300.f, H = 236.f;
	const float X = 24.f;
	const float Y = Canvas->ClipY - H - 24.f;

	Panel(X, Y, W, H);
	WindowTitle(TEXT("SKILLS"), X + 16.f, Y + 8.f, 1.3f);

	auto SkillRow = [&](float RowY, const TCHAR* Name, ESkillType Skill, const FLinearColor& BarColor)
	{
		int32 Level, Into, Needed;
		Skills->GetProgress(Skill, Level, Into, Needed);
		HDText(FString::Printf(TEXT("%s   Lv %d"), Name, Level), FLinearColor::White, X + 16.f, RowY, Font, Scale);
		const float BarX = X + 16.f, BarY = RowY + 26.f, BarW = W - 32.f;
		const float Fill = Needed > 0 ? FMath::Clamp(float(Into) / float(Needed), 0.f, 1.f) : 0.f;
		Gauge(BarX, BarY, BarW, 9.f, Fill, BarColor);
		HDText(FString::Printf(TEXT("%d / %d XP"), Into, Needed), FLinearColor(0.8f, 0.8f, 0.8f), BarX + BarW - 100.f, RowY + 2.f, Font, 0.9f);
	};
	SkillRow(Y + 40.f,  TEXT("Mining"),      ESkillType::Mining,      FLinearColor(0.9f, 0.55f, 0.15f));
	SkillRow(Y + 92.f,  TEXT("Woodcutting"), ESkillType::Woodcutting, FLinearColor(0.3f, 0.75f, 0.25f));
	SkillRow(Y + 144.f, TEXT("Smithing"),    ESkillType::Smithing,    FLinearColor(0.8f, 0.3f, 0.15f));
	SkillRow(Y + 196.f - 0.f, TEXT("Fishing"), ESkillType::Fishing,   FLinearColor(0.25f, 0.6f, 0.9f));
}

// ---------------------------------------------------------------------------------------------------
// Bottom-left pop-up: the skill you last trained, its level and progress. Stays 30 s after the last XP, then fades.
void AKnightHUD::DrawSkillPopup(const USkillComponent* Skills)
{
	const double Now = FPlatformTime::Seconds();
	const float Since = float(Now - Skills->LastSkillTime);
	if (Since > 30.f) return;
	const float A = FMath::Clamp(FMath::Min(Since / 0.25f, (30.f - Since) / 1.5f), 0.f, 1.f);
	UFont* Font = GEngine->GetMediumFont();
	const float W = 330.f, H = 92.f;
	const float X = 24.f - (1.f - A) * 40.f, Y = Canvas->ClipY - H - 24.f;

	const float SinceLevel = float(Now - Skills->LevelUpTime);
	const bool bLevelGlow = SinceLevel < 4.f;
	const float Pulse = bLevelGlow ? 0.5f + 0.5f * FMath::Sin(SinceLevel * 9.f) : 0.f;
	Panel(X, Y, W, H, A, bLevelGlow);

	const ESkillType T = Skills->LastSkill;
	DrawSkillIcon(static_cast<int32>(T), X + 10.f, Y + 10.f, 72.f);
	int32 Lv, Into, Need;
	Skills->GetProgress(T, Lv, Into, Need);
	HDText(USkillComponent::SkillName(T), FLinearColor(1.f, 0.9f, 0.6f, A), X + 92.f, Y + 10.f, Font, 1.2f);
	{
		const FString LvS = FString::Printf(TEXT("Lv %d"), Lv);
		float TW = 0.f, TH = 0.f;
		HDTextSize(LvS, TW, TH, Font, 1.35f);
		HDText(LvS, bLevelGlow ? FLinearColor(1.f, 0.85f, 0.3f, A) : FLinearColor(1.f, 1.f, 1.f, A), X + W - TW - 12.f, Y + 8.f, Font, 1.35f);
	}
	const float BX = X + 92.f, BY = Y + 46.f, BW = W - 104.f, BH = 12.f;
	const float F = Need > 0 ? FMath::Clamp(float(Into) / float(Need), 0.f, 1.f) : 0.f;
	Gauge(BX, BY, BW, BH, F, FLinearColor(0.35f, 0.8f, 0.3f));
	HDText(FString::Printf(TEXT("%d / %d XP"), Into, Need), FLinearColor(0.8f, 0.8f, 0.8f, A), BX, BY + 16.f, Font, 0.9f);
	if (Since < 2.5f && Skills->LastXPGain > 0)
	{
		const float GA = A * FMath::Clamp((2.5f - Since) / 0.8f, 0.f, 1.f);
		const FString Gain = FString::Printf(TEXT("+%d"), Skills->LastXPGain);
		float TW = 0.f, TH = 0.f;
		HDTextSize(Gain, TW, TH, Font, 1.0f);
		HDText(Gain, FLinearColor(0.6f, 1.f, 0.5f, GA), BX + BW - TW, BY + 16.f - Since * 4.f, Font, 1.0f);
	}
	if (bLevelGlow) HDText(TEXT("LEVEL UP!"), FLinearColor(1.f, 0.85f, 0.3f, A * (0.6f + 0.4f * Pulse)), X + 92.f, Y - 26.f, Font, 1.2f);
}

// Tabs across the top of the pack window: INVENTORY and SKILLS. Returns true if a click switched tabs.
bool AKnightHUD::DrawPackTabs(AKnightCharacter* Knight, float PX, float PY, bool bSkills)
{
	if (Btn(PX + 24.f, PY + 12.f, 190.f, 40.f, TEXT("INVENTORY"), true, !bSkills, 1.35f) && bSkills) { Knight->ShowPackTab(false); return true; }
	if (Btn(PX + 222.f, PY + 12.f, 190.f, 40.f, TEXT("SKILLS"), true, bSkills, 1.35f) && !bSkills) { Knight->ShowPackTab(true); return true; }
	return false;
}

// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawWeaponBar(AKnightCharacter* Knight)
{
	USkillComponent* Skills = Knight->GetSkills();
	UFont* Font = GEngine->GetMediumFont();
	// (2026-11-03) left to right: the hand (sword or whatever weapon or tool is equipped), the shield, the bow, the arrows, then
	// the potion. R swaps the hand and the bow.
	const float SS = 46.f, Step = SS + 12.f;   // small slots, low on the screen
	const float BarGap = 18.f;   // (owner 2026-11-06: the same gap before the bow as before the potion; every other place reads BarCellX)
	// (owner 2026-11-22: a wizard has no arrow slot: staff, book, wand, then the potion)
	// (owner 2026-11-22, later: "make the F key switch spells, similar to how the knight switches arrows": the arrow slot's place shows his spell)
	const bool bSpellCell = Knight->IsWizard();
	const bool bNoArrows = false;
	const float TotalW = (bNoArrows ? 3.f : 4.f) * Step + 2.f * BarGap + SS + (bSpellCell ? 2.f * Step : 0.f);   // (his three spell cells)
	const float X0 = (Canvas->ClipX - TotalW) * 0.5f;
	auto SlotX = [&](int32 Pos) { const int32 P = (bNoArrows && Pos == 4) ? 3 : Pos; return X0 + P * Step + (P >= 2 ? BarGap : 0.f) + (Pos >= 4 ? BarGap + (bSpellCell ? 2.f * Step : 0.f) : 0.f); };   // 0 hand, 1 shield, 2 bow, 3 arrows, 4 potion
	const float Y0 = Canvas->ClipY - 46.f - SS;   // just above the health bar
	for (int32 p = 0; p < 5; ++p) BarCellX[p] = SlotX(p);
	if (bSpellCell) BarCellX[3] = -100000.f;   // (no arrow cell to click: the spell cell instead)
	BarCellY = Y0;

	for (int32 i = 0; i < NumHotbar; ++i)
	{
		const float X = SlotX(i == 0 ? 0 : 2);
		HotCellX[i] = X; HotCellY[i] = Y0; HotCellS = SS; bHotCells = true;
		// (the troll, 2026-11-22: no bow slot; the second slot is his throwing rocks, key 2, with how many he carries)
		const bool bTrollRocks = Knight->IsTroll() && i == 1;
		const bool bSel = Knight->IsTroll() ? (i == 1) == Knight->InRockMode() : (Skills->Selected == i);
		const int32 Id = bTrollRocks ? (Skills->CountItem(IdRocks) > 0 ? IdRocks : 0) : Skills->Hotbar[i];
		// The chosen slot stands out: it is lifted and bigger, tinted gold with a bright gold outline, while the others are dimmed
		const float Sx = bSel ? X - 4.f : X, Sy = bSel ? Y0 - 13.f : Y0, Ss = bSel ? SS + 8.f : SS;
		Panel(Sx - 3.f, Sy - 3.f, Ss + 6.f, Ss + 6.f, 1.f, bSel);
		if (bSel)
		{
			FillRR(Sx, Sy, Ss, Ss, 13.f, [&](float t) { return FLinearColor(1.f, 0.72f, 0.2f, FMath::Lerp(0.30f, 0.12f, t)); });
			Outline(Sx - 3.f, Sy - 3.f, Ss + 6.f, Ss + 6.f, 15.f, FLinearColor(1.f, 0.8f, 0.3f, 1.f));
			Outline(Sx - 1.f, Sy - 1.f, Ss + 2.f, Ss + 2.f, 13.f, FLinearColor(1.f, 0.92f, 0.6f, 0.7f));
		}
		HDText(FString::Printf(TEXT("%d"), i + 1), bSel ? FLinearColor(1.f, 0.9f, 0.5f) : FLinearColor(0.88f, 0.88f, 0.88f), Sx + 4.f, Sy + 1.f, Font, bSel ? 1.05f : 0.9f);   // (the key that takes it in hand)
		if (Id == 0) { if (!bSel) FillRR(X, Y0, SS, SS, 11.f, [&](float) { return FLinearColor(0.f, 0.f, 0.03f, 0.25f); }); continue; }
		// (every weapon icon leans the same way everywhere: see DrawIcon)
		DrawIconIn(Id, Sx - 4.f, Sy - 4.f, Ss + 8.f, Sx - 3.f, Sy - 3.f, Ss + 6.f, Ss + 6.f);   // the class frame on the slot's own (lifted) border
		if (!bSel) FillRR(X, Y0, SS, SS, 11.f, [&](float) { return FLinearColor(0.f, 0.f, 0.03f, 0.30f); });   // dim the ones not in hand
		if (bTrollRocks)
		{
			const FString Txt = FString::FromInt(Skills->CountItem(IdRocks));
			float TW = 0.f, TH = 0.f;
			HDTextSize(Txt, TW, TH, Font, 1.15f);
			Tile(Sx + Ss - TW - 9.f, Sy + Ss - TH - 5.f, TW + 8.f, TH + 3.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f, false);
			HDText(Txt, FLinearColor(1.f, 0.92f, 0.7f), Sx + Ss - TW - 5.f, Sy + Ss - TH - 3.f, Font, 1.15f);
			if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS)) ItemTip(IdRocks);
			continue;
		}
		int32 A, B;
		if (HotbarDamage(Skills, i, A, B))
		{
			const FString Txt = FString::FromInt(FMath::RoundToInt(0.5f * (A + B)));   // one number: the middle of the range
			float TW = 0.f, TH = 0.f;
			HDTextSize(Txt, TW, TH, Font, 1.15f);
			Tile(Sx + Ss - TW - 9.f, Sy + Ss - TH - 5.f, TW + 8.f, TH + 3.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f, false);
			HDText(Txt, bSel ? FLinearColor(1.f, 0.7f, 0.55f) : FLinearColor(0.85f, 0.5f, 0.42f), Sx + Ss - TW - 5.f, Sy + Ss - TH - 3.f, Font, 1.15f);
		}
		if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS)) ItemTip(Id);   // hover with the cursor out (Tab) to read about it
	}

	// The potion slot, at the right end: Q drinks it. While that kind of potion is cooling down the slot
	// darkens from the top and shows the seconds left.
	{
		const float X = SlotX(4);
		PotionCellX = X; PotionCellY = Y0; bPotionCell = true;
		Panel(X - 3.f, Y0 - 3.f, SS + 6.f, SS + 6.f);
		HDText(TEXT("Q"), FLinearColor(0.7f, 0.7f, 0.7f), X + 4.f, Y0 + 1.f, Font, 0.7f);
		const FInvSlot& P = Skills->PotionSlot;
		if (P.Id != 0 && IsPotion(P.Id))
		{
			if (!(DragKind == 6 && bDragging)) DrawIcon(P.Id, X + 3.f, Y0 + 3.f, SS - 6.f);
			HDText(FString::FromInt(P.Count), FLinearColor::White, X + SS - 14.f, Y0 + 1.f, Font, 0.8f);
			const int32 T = PotionType(P.Id);
			const float Left = Knight->GetPotionCooldownLeft(T);
			if (Left > 0.f)
			{
				const float F = FMath::Clamp(Left / PotionCooldown(T), 0.f, 1.f);
				FillRR(X, Y0, SS, SS * F, FMath::Min(10.f, SS * F * 0.5f), [&](float) { return FLinearColor(0.f, 0.f, 0.02f, 0.6f); });
				const FString Sec = FString::FromInt(FMath::CeilToInt(Left));
				float SW = 0.f, SH = 0.f;
				HDTextSize(Sec, SW, SH, Font, 1.2f);
				HDText(Sec, FLinearColor(0.f, 0.f, 0.f, 0.8f), X + (SS - SW) * 0.5f + 1.f, Y0 + (SS - SH) * 0.5f + 1.f, Font, 1.2f);
				HDText(Sec, FLinearColor(1.f, 1.f, 1.f), X + (SS - SW) * 0.5f, Y0 + (SS - SH) * 0.5f, Font, 1.2f);
			}
			if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS)) ItemTip(P.Id);
		}
		else if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS)) SetTip({ TEXT("Potion slot"), TEXT("Click to pick a potion from your pack, then press Q to drink it") });
	}

	// The shield slot with the defence total, right of the hand
	{
		// a slot like the weapon slots: your shield (or a plain one), leaning the same way, with your defence in blue
		const float X = SlotX(1);
		Panel(X - 3.f, Y0 - 3.f, SS + 6.f, SS + 6.f);
		const int32 Def = TotalDefense(Skills, Knight->ShieldActive());
		// this is the shield slot: drag a shield here to hold it, drag it off to put it away
		DefCellX = X; DefCellY = Y0; bDefCell = true;
		// (owner 2026-11-22: a wizard's spell book sits in this spot)
		const bool bWiz = Knight->IsWizard();
		const int32 ShieldId = Skills->Worn[bWiz ? K_Book : K_Shield];
		// (owner 2026-11-06: greyed out while the weapon in hand takes no shield, Kinds.csv TwoHanded. The slot still takes drags and clicks)
		const int32 HandId = Skills->Hotbar[Skills->Selected];
		const bool bNoShield = !bWiz && HandId != 0 && IsGear(HandId) && !AllowsShield(KindOf(HandId));
		if (ShieldId != 0)
		{
			if (!(DragKind == 7 && bDragging)) DrawIconIn(ShieldId, X - 1.f, Y0 - 1.f, SS + 2.f, X, Y0, SS, SS);
			if (bNoShield) FillRR(X, Y0, SS, SS, 11.f, [&](float) { return FLinearColor(0.10f, 0.10f, 0.12f, 0.62f); });   // (the icon shows through at about 40%, drained of colour)
		}
		else
		{
			float LW = 0.f, LH = 0.f;
			const TCHAR* Empty = bWiz ? TEXT("Book") : TEXT("Shield");
			HDTextSize(Empty, LW, LH, Font, 0.7f);
			HDText(Empty, FLinearColor(0.6f, 0.6f, 0.62f), X + (SS - LW) * 0.5f, Y0 + (SS - LH) * 0.5f, Font, 0.7f);
		}
		const FString Txt = FString::FromInt(Def);
		float TW = 0.f, TH = 0.f;
		HDTextSize(Txt, TW, TH, Font, 1.15f);
		Tile(X + SS - TW - 9.f, Y0 + SS - TH - 5.f, TW + 8.f, TH + 3.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f, false);
		HDText(Txt, bNoShield ? FLinearColor(0.5f, 0.5f, 0.52f, 0.4f) : FLinearColor(0.5f, 0.75f, 1.f), X + SS - TW - 5.f, Y0 + SS - TH - 3.f, Font, 1.15f);
		if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS))
		{
			if (ShieldId != 0) ItemTip(ShieldId);
			else if (bWiz) SetTip({ TEXT("Book slot"), TEXT("Click to pick a spell book from your pack") });
			else SetTip({ TEXT("Shield slot"), FString::Printf(TEXT("Click to pick a shield from your pack. Your armour stops %d%% of a blow on average, every bonus counted"), Def) });
		}
	}

	// The arrow slot, right of the bow: the arrows the bow shoots next and how many of them are left. F picks the next kind you
	// carry; a click with the cursor out lists them (DrawSwapPopup).
	if (bSpellCell) DrawSpellCell(Knight, SlotX(3), Y0, SS, Step);   // (KnightHUDSpells.cpp)
	if (!bSpellCell && !Knight->IsTroll())   // (nor the troll: he throws rocks, 2026-11-22)
	{
		const float X = SlotX(3);
		Panel(X - 3.f, Y0 - 3.f, SS + 6.f, SS + 6.f);
		HDText(TEXT("F"), FLinearColor(0.7f, 0.7f, 0.7f), X + 4.f, Y0 + 1.f, Font, 0.7f);
		const int32 Id = Knight->ArrowSlotId();
		if (Id != 0)
		{
			DrawIcon(Id, X + 3.f, Y0 + 3.f, SS - 6.f);
			const FString Txt = FString::FromInt(Skills->CountItem(Id));
			float TW = 0.f, TH = 0.f;
			HDTextSize(Txt, TW, TH, Font, 1.15f);
			Tile(X + SS - TW - 9.f, Y0 + SS - TH - 5.f, TW + 8.f, TH + 3.f, FLinearColor(0.05f, 0.07f, 0.12f), 0.55f, false);
			HDText(Txt, FLinearColor(1.f, 0.92f, 0.7f), X + SS - TW - 5.f, Y0 + SS - TH - 3.f, Font, 1.15f);
		}
		else
		{
			float LW = 0.f, LH = 0.f;
			HDTextSize(TEXT("Arrows"), LW, LH, Font, 0.7f);
			HDText(TEXT("Arrows"), FLinearColor(0.6f, 0.6f, 0.62f), X + (SS - LW) * 0.5f, Y0 + (SS - LH) * 0.5f, Font, 0.7f);
		}
		if (Knight->IsPanelCursor() && Over(X, Y0, SS, SS))
		{
			if (Id != 0) SetTip({ ItemName(Id), TEXT("The arrows your bow shoots next. Click to pick from what you carry, or F for the next kind") });
			else SetTip({ TEXT("Arrow slot"), TEXT("No arrows: buy them at the store or smith them, or pick up the ones you shot (E)") });
		}
	}
}

// ---------------------------------------------------------------------------------------------------
// The bow's reticle (Breath of the Wild style): in the middle of the screen while drawing, a ring that closes in as the draw
// fills, with a dot where the arrow goes
void AKnightHUD::DrawReticle(AKnightCharacter* Knight)
{
	const bool bRock = Knight->InRockMode();   // (the troll's rock wind-up shows the same reticle, closing in as the charge fills)
	if (bRock ? (!Knight->IsAimingRock() || Knight->RockAimAmount() < 0.3f) : (!Knight->IsAimingBow() || Knight->BowAimAmount() < 0.3f)) return;
	const float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.5f;
	const float F = bRock ? (Knight->IsChargingRock() ? Knight->RockChargeFrac() : 0.f) : Knight->IsDrawingBow() ? Knight->BowDrawFrac() : 0.f;   // (between shots the ring is wide open)
	const float A = FMath::Clamp(((bRock ? Knight->RockAimAmount() : Knight->BowAimAmount()) - 0.3f) / 0.5f, 0.f, 1.f);
	const FLinearColor Col = F >= 1.f ? FLinearColor(1.f, 0.85f, 0.4f, 0.9f * A) : FLinearColor(1.f, 1.f, 1.f, 0.8f * A);
	const float R = FMath::Lerp(30.f, 11.f, F);
	for (int32 q = 0; q < 4; ++q)   // four short arcs of a ring (each drawn as small four-sided pieces: Poly fills convex shapes)
	{
		const float Mid = q * 90.f + 45.f;
		for (int32 s = 0; s < 6; ++s)
		{
			const float A0 = FMath::DegreesToRadians(Mid - 22.f + 44.f * s / 6.f), A1 = FMath::DegreesToRadians(Mid - 22.f + 44.f * (s + 1) / 6.f);
			Poly({ FVector2D(Cx + (R + 1.6f) * FMath::Cos(A0), Cy + (R + 1.6f) * FMath::Sin(A0)), FVector2D(Cx + (R + 1.6f) * FMath::Cos(A1), Cy + (R + 1.6f) * FMath::Sin(A1)),
			       FVector2D(Cx + (R - 1.6f) * FMath::Cos(A1), Cy + (R - 1.6f) * FMath::Sin(A1)), FVector2D(Cx + (R - 1.6f) * FMath::Cos(A0), Cy + (R - 1.6f) * FMath::Sin(A0)) }, Col);
		}
	}
	Disc(Cx, Cy, 3.f, 3.f, FLinearColor(0.f, 0.f, 0.f, 0.5f * A));
	Disc(Cx, Cy, 2.f, 2.f, Col);
}

// ---------------------------------------------------------------------------------------------------
// Frame rate in the top right corner (Settings: "Show the frame rate"), smoothed so it is readable
void AKnightHUD::DrawFps()
{
	if (!bFpsLoaded)
	{
		bFpsLoaded = true;
		if (GConfig) GConfig->GetBool(TEXT("Jeebsland"), TEXT("ShowFps"), bShowFps, GGameUserSettingsIni);
	}
	if (!bShowFps) return;
	const float Dt = FApp::GetDeltaTime();
	if (Dt <= 0.f) return;
	FpsSmooth = FpsSmooth <= 0.f ? 1.f / Dt : FMath::Lerp(FpsSmooth, 1.f / Dt, FMath::Clamp(Dt * 4.f, 0.f, 1.f));
	UFont* Font = GEngine->GetMediumFont();
	const FString T = FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(FpsSmooth));
	float TW = 0.f, TH = 0.f;
	HDTextSize(T, TW, TH, Font, 1.2f);
	const float X = Canvas->ClipX - TW - 20.f, Y = 14.f;
	const FLinearColor C = FpsSmooth >= 100.f ? FLinearColor(0.5f, 1.f, 0.5f) : FpsSmooth >= 50.f ? FLinearColor(1.f, 0.9f, 0.4f) : FLinearColor(1.f, 0.45f, 0.35f);
	HDText(T, FLinearColor(0.f, 0.f, 0.f, 0.7f), X + 1.5f, Y + 1.5f, Font, 1.2f);
	HDText(T, C, X, Y, Font, 1.2f);
}

// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawMinimap(APawn* Pawn)
{
	UFont* Font = GEngine->GetMediumFont();
	const float MS = 210.f;                // map size on screen
	const float MX0 = 24.f, MY0 = 24.f;
	const float Range = 6500.f;            // how far the map reaches from the knight (world units)
	const float Half = MS * 0.5f;
	const float Cx = MX0 + Half, Cy = MY0 + Half;
	const float K = Half / Range;
	const FVector PL = Pawn->GetActorLocation();

	// Backdrop: the map itself is a half-see-through grey disc (50%), inside a thin gold ring with a dark edge, so the
	// world shows through it. Everything on top (ring, markers, letters) stays solid.
	DrawCircle(Cx, Cy, Half, FLinearColor(0.12f, 0.13f, 0.12f, 0.5f));
	DrawAnnulus(Cx, Cy, Half + 7.5f, FLinearColor(0.f, 0.f, 0.f, 0.7f));
	DrawAnnulus(Cx, Cy, Half + 5.5f, FLinearColor(0.62f, 0.44f, 0.18f, 1.f));
	DrawAnnulus(Cx, Cy, Half * 0.5f + 1.f, FLinearColor(1.f, 1.f, 1.f, 0.12f));   // a faint inner ring at half range

	// The map turns with the camera: whatever the camera faces is at the top
	float CamYaw = Pawn->GetActorRotation().Yaw;
	if (APlayerController* MPC = GetOwningPlayerController())
		if (MPC->PlayerCameraManager) CamYaw = MPC->PlayerCameraManager->GetCameraRotation().Yaw;
	const FVector2D CamF(FMath::Cos(FMath::DegreesToRadians(CamYaw)), FMath::Sin(FMath::DegreesToRadians(CamYaw)));
	const FVector2D CamR(-CamF.Y, CamF.X);
	auto Rot = [&](const FVector2D& D, float& OutRight, float& OutDown) { OutRight = FVector2D::DotProduct(D, CamR); OutDown = -FVector2D::DotProduct(D, CamF); };

	// World -> map. Returns false if off the map unless clamped to the edge.
	auto ToMap = [&](const FVector2D& W, float R, bool bClamp, float& OutX, float& OutY) -> bool
	{
		float dx, dy;
		Rot((W - FVector2D(PL.X, PL.Y)) * K, dx, dy);
		const float Lim = Half - R - 3.f;
		const float Dist = FMath::Sqrt(dx * dx + dy * dy);
		if (Dist > Lim)
		{
			if (!bClamp) return false;
			dx *= Lim / Dist;
			dy *= Lim / Dist;
		}
		OutX = Cx + dx;
		OutY = Cy + dy;
		return true;
	};
	const AKnightCharacter* MapKnight = Cast<AKnightCharacter>(Pawn);
	auto Marker = [&](const FVector2D& W, float R, const FLinearColor& Col, bool bClamp)
	{
		if (MapKnight && MapKnight->GetSkills() && !MapKnight->GetSkills()->IsExplored(W.X, W.Y)) return;   // hidden under the map fog
		float X, Y;
		if (!ToMap(W, R, bClamp, X, Y)) return;
		DrawCircle(X, Y, R + 1.5f, FLinearColor(0.f, 0.f, 0.f, 0.85f));
		DrawCircle(X, Y, R, Col);
	};

	// Water
	Marker(JeebTerrain::PondCenter(), 6.f, FLinearColor(0.2f, 0.55f, 0.95f), true);

	// Stores: shop, smithy, bank (the old market's three went 2026-11-22)
	// Steele Creek's store, smithy and bank (SteeleCreek.h, 2026-11-18)
	if (JeebSteele::Enabled())
	{
		const TCHAR* ShopPlots[3] = { TEXT("Store"), TEXT("Smithy"), TEXT("Bank") };
		const FLinearColor ShopCols[3] = { FLinearColor(1.f, 0.85f, 0.2f), FLinearColor(0.9f, 0.4f, 0.1f), FLinearColor(0.7f, 0.8f, 0.95f) };
		for (int32 i = 0; i < 3; ++i) if (const JeebSteele::FPlot* P = JeebSteele::FindPlot(ShopPlots[i])) Marker(P->Centre, 4.f, ShopCols[i], false);
		// (no town name here: it covered the arrow while you were in the town; names belong to the world map, review 2026-11-18)
	}

	// People
	for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
	{
		Marker(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y), 3.f, FLinearColor::White, false);
	}
	// Your horse (and the one you ride)
	for (TActorIterator<AHorse> It(GetWorld()); It; ++It) if (It->GetOwnerKnight() == MapKnight || It->GetRider() == MapKnight)
	{
		Marker(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y), 3.5f, FLinearColor(0.75f, 0.45f, 0.18f), true);
	}
	// The pen knight
	for (TActorIterator<AFoeKnight> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden()) Marker(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y), 3.5f, FLinearColor(0.95f, 0.15f, 0.1f), false);
	}
	// Enemies (any other character)
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Pawn || It->IsA<AKnightCharacter>()) continue;   // (other players never show)
		Marker(FVector2D(It->GetActorLocation().X, It->GetActorLocation().Y), 3.f, FLinearColor(0.95f, 0.15f, 0.1f), false);
	}

	// Radar potion: red dots for the enemies and players the server found near you (they ignore the map fog), with a ring that
	// sweeps outwards every couple of seconds while it lasts
	if (MapKnight && MapKnight->GetRadarLeft() > 0.f)
	{
		const float Sweep = FMath::Frac(GetWorld()->GetRealTimeSeconds() * 0.45f);
		DrawAnnulus(Cx, Cy, Half * Sweep, FLinearColor(1.f, 0.2f, 0.15f, 0.35f * (1.f - Sweep)));
		for (const FVector2D& D : MapKnight->GetRadarDots())
		{
			float X, Y;
			if (!ToMap(D, 3.5f, false, X, Y)) continue;
			DrawCircle(X, Y, 5.5f, FLinearColor(0.f, 0.f, 0.f, 0.85f));
			DrawCircle(X, Y, 4.f, FLinearColor(1.f, 0.12f, 0.08f));
		}
	}

	// Invisibility potion: the seconds left, under the minimap
	if (MapKnight && MapKnight->GetInvisLeft() > 0.f)
	{
const double InvT0 = FPlatformTime::Seconds();   // (test: how long the first draw of this text takes, JEEBINVISHUD)
		const FString L = FString::Printf(TEXT("Invisible  %d s"), FMath::CeilToInt(MapKnight->GetInvisLeft()));
		float TW = 0.f, TH = 0.f; HDTextSize(L, TW, TH, nullptr, 1.f);
		HDText(L, FLinearColor(0.f, 0.f, 0.f, 0.8f), Cx - TW * 0.5f + 1.5f, Cy + Half + 10.f + 1.5f, nullptr, 1.f);
		HDText(L, FLinearColor(0.75f, 0.88f, 1.f, 0.95f), Cx - TW * 0.5f, Cy + Half + 10.f, nullptr, 1.f);
{ static bool bLogged = false; const double Ms = (FPlatformTime::Seconds() - InvT0) * 1000.0; if (!bLogged) { bLogged = true; UE_LOG(LogTemp, Log, TEXT("JEEBINVISHUD first draw of the seconds-left text took %.1f ms"), Ms); } }
	}

	// You: a filled arrow pointing the way you face (relative to the camera)
	{
		const FVector F = Pawn->GetActorForwardVector();
		float FR, FD;
		Rot(FVector2D(F.X, F.Y), FR, FD);
		const FVector2D Fwd = FVector2D(FR, FD).GetSafeNormal();   // map direction
		const FVector2D Side(-Fwd.Y, Fwd.X);
		const FVector2D C(Cx, Cy);
		const FVector2D Tip = C + Fwd * 10.f, L = C - Fwd * 7.f + Side * 7.f, Rr = C - Fwd * 7.f - Side * 7.f, Notch = C - Fwd * 3.f;
		auto Tri = [&](const FVector2D& A, const FVector2D& B, const FVector2D& D, const FLinearColor& Col)
		{
			if (!CircleTex || !CircleTex->GetResource()) return;
			const FVector2D Mid(0.5f, 0.5f);   // the solid middle of the circle texture: plain white
			FCanvasTriangleItem T(A, B, D, Mid, Mid, Mid, CircleTex->GetResource());
			T.SetColor(Col);
			T.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(T);
		};
		const FVector2D O = FVector2D(1.2f, 1.2f);
		Tri(Tip + O, L + O, Notch + O, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		Tri(Tip + O, Notch + O, Rr + O, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		Tri(Tip, L, Notch, FLinearColor(1.f, 0.9f, 0.15f));
		Tri(Tip, Notch, Rr, FLinearColor(1.f, 0.78f, 0.1f));
	}

	// Compass letters sitting on the ring
	{
		auto Letter = [&](const TCHAR* T, float WX, float WY, const FLinearColor& Col)   // the world direction the letter marks
		{
			float Dx, Dy;
			Rot(FVector2D(WX, WY), Dx, Dy);
			float TW = 0.f, TH = 0.f;
			HDTextSize(T, TW, TH, Font, 1.7f);
			const float X = Cx + Dx * (Half + 6.f), Y = Cy + Dy * (Half + 6.f);
			DrawCircle(X, Y, 18.f, FLinearColor(0.10f, 0.11f, 0.10f, 0.5f));
			HDText(T, Col, X - TW * 0.5f, Y - TH * 0.5f, Font, 1.7f);
		};
		const FLinearColor CC(1.f, 1.f, 1.f, 0.85f);
		Letter(TEXT("N"), 1.f, 0.f, FLinearColor(1.f, 0.82f, 0.28f, 1.f));   // north is world +X, east +Y
		Letter(TEXT("S"), -1.f, 0.f, CC);
		Letter(TEXT("W"), 0.f, -1.f, CC);
		Letter(TEXT("E"), 0.f, 1.f, CC);
	}
}

// A smooth thin ring (an anti-aliased annulus texture; its thickness is 4% of its radius), so a ring can be drawn without
// a solid disc under it and whatever is inside it stays see-through
void AKnightHUD::DrawAnnulus(float X, float Y, float R, const FLinearColor& Col)
{
	if (!AnnulusTex)
	{
		const int32 N = 256;
		AnnulusTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
		if (!AnnulusTex) return;
		AnnulusTex->SRGB = false;
		AnnulusTex->Filter = TF_Bilinear;
		FColor* Px = static_cast<FColor*>(AnnulusTex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		const float C = N * 0.5f, Out = N * 0.5f - 1.f, In = Out * 0.96f;
		for (int32 y = 0; y < N; ++y)
			for (int32 x = 0; x < N; ++x)
			{
				const float D = FMath::Sqrt(FMath::Square(x + 0.5f - C) + FMath::Square(y + 0.5f - C));
				const float A = FMath::Clamp(Out - D + 0.5f, 0.f, 1.f) * FMath::Clamp(D - In + 0.5f, 0.f, 1.f);
				Px[y * N + x] = FColor(255, 255, 255, uint8(A * 255.f));
			}
		AnnulusTex->GetPlatformData()->Mips[0].BulkData.Unlock();
		AnnulusTex->UpdateResource();
	}
	DrawTexture(AnnulusTex, X - R, Y - R, 2.f * R, 2.f * R, 0.f, 0.f, 1.f, 1.f, Col, BLEND_Translucent);
}

// A smooth filled circle (an anti-aliased disc texture, so it moves smoothly between pixels)
void AKnightHUD::DrawCircle(float X, float Y, float R, const FLinearColor& Col)
{
	if (!CircleTex)
	{
		const int32 N = 128;
		CircleTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
		if (!CircleTex) return;
		CircleTex->SRGB = false;
		CircleTex->Filter = TF_Bilinear;
		FColor* Px = static_cast<FColor*>(CircleTex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		const float C = (N - 1) * 0.5f, Rad = N * 0.5f - 1.5f;
		for (int32 y = 0; y < N; ++y)
			for (int32 x = 0; x < N; ++x)
			{
				const float D = FMath::Sqrt(FMath::Square(x - C) + FMath::Square(y - C));
				const float A = FMath::Clamp(Rad - D + 0.5f, 0.f, 1.f);
				Px[y * N + x] = FColor(255, 255, 255, uint8(A * 255.f));
			}
		CircleTex->GetPlatformData()->Mips[0].BulkData.Unlock();
		CircleTex->UpdateResource();
	}
	DrawTexture(CircleTex, X - R, Y - R, 2.f * R, 2.f * R, 0.f, 0.f, 1.f, 1.f, Col, BLEND_Translucent);
}

