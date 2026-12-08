// Quests on the screen (2026-11-18): the marks over quest givers' heads, the tracker under the frame rate, the "QUEST COMPLETE" title,
// the J key, the QUESTS tab of the Escape screen and the marker on the world map. Everything here only reads the character's quest
// state (UQuestComponent), which the server sends to its owner; the only thing a click changes is which quest this screen tracks.
#include "KnightHUD.h"
#include "KnightCharacter.h"
#include "QuestComponent.h"
#include "QuestData.h"
#include "Npc.h"
#include "Inventory.h"
#include "EngineUtils.h"
#include "QuestPeople.h"
#include "FoeData.h"
#include "Terrain.h"
#include "SkillComponent.h"
#include "SkillGuide.h"
#include "UnrealClient.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

using namespace JeebQuests;

namespace
{
	const FLinearColor QGold(1.f, 0.84f, 0.32f);
	const FLinearColor QIvory(0.96f, 0.93f, 0.86f);
	const FLinearColor QGrey(0.62f, 0.63f, 0.68f);
}

void AKnightHUD::DrawQuestHUD(AKnightCharacter* Knight, APlayerController* PC)
{
	UQuestComponent* Qc = Knight ? Knight->GetQuests() : nullptr;
	if (!Qc || !PC) return;
	UFont* Font = GEngine->GetMediumFont();

	// J opens the quest log (the Escape screen on its QUESTS tab) and closes it again
	if (!bChatOpen && !bLookTyping && PC->WasInputKeyJustPressed(EKeys::J))
	{
		if (Knight->IsSettingsOpen() && SettingsTab == 6) Knight->ToggleSettings();
		else if (Knight->IsSettingsOpen()) SettingsTab = 6;
		else if (!Knight->IsUIOpen() || Knight->IsDialogueOpen()) { Knight->ToggleSettings(); if (Knight->IsSettingsOpen()) OpenQuestLog(); }
	}

	// A step just finished (the server's replicated word): remember it for the tracker's tick. Quests already seen at load don't tick.
	for (const FQuestProgress& QP : Qc->Quests)
	{
		const int32 Now = QP.bDone ? 1000 : int32(QP.Step);
		if (const int32* Seen = QuestSeenStep.Find(QP.Key))
			if (Now > *Seen)
				if (const FQuestDef* QD = FindQuest(QP.Key))
					if (QD->Steps.IsValidIndex(*Seen)) { QuestTickKey = QP.Key; QuestTickText = QD->Steps[*Seen].Log; QuestTickAt = FPlatformTime::Seconds(); }
		QuestSeenStep.Add(QP.Key, Now);
	}

	QuestTrackerBox = FBox2D(ForceInit);
	if (Knight->IsUIOpen()) return;

	// A mark over each quest giver within 30 m: "!" a quest to offer, "?" gold something to hand in, "?" grey one of theirs under way
	const FVector Me = Knight->GetActorLocation();
	const float Bob = FMath::Sin(float(FPlatformTime::Seconds()) * 2.4f) * 4.f;
	for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
	{
		if (!It->IsQuestGiver()) continue;
		const UQuestComponent::EMark M = Qc->MarkFor(It->GetPersonKey());
		if (M == UQuestComponent::EMark::None) continue;
		const float D = FVector::Dist2D(It->GetActorLocation(), Me);
		float A = FMath::Clamp((3000.f - D) / 600.f, 0.f, 1.f);
		if (A <= 0.f) continue;
		FVector2D SP;
		// (45 cm over the top of the body shown, ANpc::HeadTopZ: it floated about a metre up, review 2026-11-18)
		const FVector At = It->GetActorLocation();
		if (!PC->ProjectWorldLocationToScreen(FVector(At.X, At.Y, It->HeadTopZ() + 45.f), SP)) continue;
		A *= UnderTitle(SP.Y);   // (fades under "QUEST COMPLETE" and the other titles)
		if (A <= 0.01f) continue;
		const float S = FMath::Clamp(900.f / FMath::Max(D, 300.f), 0.75f, 2.2f);   // (smaller far away, never tiny)
		const bool bDim = M == UQuestComponent::EMark::Busy;
		const FString G = M == UQuestComponent::EMark::Offer ? TEXT("!") : TEXT("?");
		const FLinearColor C = bDim ? FLinearColor(0.75f, 0.76f, 0.8f, 0.8f * A) : FLinearColor(QGold.R, QGold.G, QGold.B, A);
		float TW = 0.f, TH = 0.f;
		HDTextSize(G, TW, TH, Font, 1.6f * S);
		const float Y = SP.Y - TH + Bob * S * 0.5f;
		DrawCircle(SP.X, Y + TH * 0.5f, TH * 0.62f, FLinearColor(0.04f, 0.05f, 0.08f, 0.45f * A));
		HDText(G, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), SP.X - TW * 0.5f + 2.f, Y + 2.f, Font, 1.6f * S);
		HDText(G, C, SP.X - TW * 0.5f, Y, Font, 1.6f * S);
	}

	// ---- The tracker (2026-12-05 overhaul): top right under the frame rate. The pinned quest (TRACK in the journal; the newest by
	// default) with its current step, a box that ticks when the server says a step is done, the count and a bar; under it the other
	// quests under way, one line each. Only reads the replicated state; 360 px wide so the boss bar's 396 px margin still clears it.
	const FName Key = Qc->GetTracked();
	const FQuestProgress* P = Qc->Find(Key);
	const FQuestDef* Q = P ? FindQuest(Key) : nullptr;
	if (!Q) return;
	const double NowS = FPlatformTime::Seconds();
	const float W = 360.f, X = Canvas->ClipX - W - 20.f, Y = 52.f, TextW = W - 28.f - 30.f;
	int32 Have = 0, Need = 1;
	Qc->StepProgress(*P, Have, Need);
	const FString Step = Q->Steps.IsValidIndex(P->Step) ? Q->Steps[P->Step].Log : Qc->StepLine(*P);
	auto LinesOf = [&](const FString& S, float Sc, float MaxW) { float LW = 0.f, LH = 0.f; HDTextSize(S, LW, LH, Font, Sc); return FMath::Max(1.f, FMath::CeilToFloat(LW / MaxW)) * (LH + 2.f); };
	const float TickAge = float(NowS - QuestTickAt);
	const bool bTick = QuestTickKey == Key && TickAge >= 0.f && TickAge < 3.5f && !QuestTickText.IsEmpty();
	TArray<const FQuestProgress*> Others;
	for (const FQuestProgress& O : Qc->Quests) if (!O.bDone && O.Key != Key && FindQuest(O.Key)) Others.Add(&O);
	const int32 ShowOthers = FMath::Min(Others.Num(), 3);
	float H = 40.f;                                                // (title)
	if (bTick) H += LinesOf(QuestTickText, 0.9f, TextW) + 6.f;
	H += LinesOf(Step, 1.0f, TextW) + 6.f;
	if (Need > 1) H += 14.f;                                       // (the count's bar)
	if (ShowOthers > 0) H += 10.f + ShowOthers * 22.f;
	H += 26.f;                                                     // (the hint)
	Tile(X, Y, W, H, FLinearColor(0.05f, 0.07f, 0.12f), 0.42f, true);
	QuestTrackerBox = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	// the pin: a small gold diamond before the title
	{
		const FVector2D C(X + 18.f, Y + 21.f);
		Poly({ C + FVector2D(0.f, -6.f), C + FVector2D(6.f, 0.f), C + FVector2D(0.f, 6.f), C + FVector2D(-6.f, 0.f) }, QGold);
	}
	WindowTitle(Q->Title, X + 30.f, Y + 8.f, 1.1f);
	float TY = Y + 40.f;
	if (bTick)
	{
		const float A = FMath::Clamp((3.5f - TickAge) / 0.8f, 0.f, 1.f) * FMath::Clamp(TickAge / 0.15f, 0.f, 1.f);
		const float Pop = 1.f + 0.35f * FMath::Clamp(1.f - TickAge / 0.3f, 0.f, 1.f);
		QuestTickMark(X + 14.f, TY + 2.f, 16.f * Pop, true, FLinearColor(0.45f, 0.9f, 0.45f, A));
		TY += Wrapped(QuestTickText, X + 44.f, TY, TextW, 0.9f, FLinearColor(0.55f, 0.8f, 0.55f, A)) + 6.f;
	}
	QuestTickMark(X + 14.f, TY + 2.f, 16.f, false, QGold);
	TY += Wrapped(Step, X + 44.f, TY, TextW, 1.0f, QIvory) + 4.f;
	if (Need > 1)
	{
		const FString Cnt = FString::Printf(TEXT("%d / %d"), FMath::Min(Have, Need), Need);
		float CW = 0.f, CH = 0.f;
		HDTextSize(Cnt, CW, CH, Font, 0.85f);
		const float BW = TextW - CW - 12.f, F = FMath::Clamp(float(Have) / Need, 0.f, 1.f);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), X + 44.f, TY + 5.f, BW, 6.f);
		DrawRect(Have >= Need ? FLinearColor(0.45f, 0.9f, 0.45f) : QGold, X + 44.f, TY + 5.f, BW * F, 6.f);
		HDText(Cnt, Have >= Need ? FLinearColor(0.55f, 0.95f, 0.55f) : QGold, X + 44.f + BW + 10.f, TY - 2.f, Font, 0.85f);
		TY += 14.f;
	}
	if (ShowOthers > 0)
	{
		TY += 4.f;
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.12f), X + 14.f, TY, W - 28.f, 1.f);
		TY += 6.f;
		for (int32 i = 0; i < ShowOthers; ++i)
		{
			const FQuestDef* OQ = FindQuest(Others[i]->Key);
			int32 OH = 0, ON = 1;
			Qc->StepProgress(*Others[i], OH, ON);
			FString T = OQ->Title;
			HDText(T, FLinearColor(0.78f, 0.8f, 0.86f, 0.9f), X + 30.f, TY, Font, 0.85f);
			if (ON > 1) { const FString C = FString::Printf(TEXT("%d/%d"), FMath::Min(OH, ON), ON); float CW = 0.f, CH = 0.f; HDTextSize(C, CW, CH, Font, 0.85f); HDText(C, FLinearColor(0.78f, 0.8f, 0.86f, 0.9f), X + W - 16.f - CW, TY, Font, 0.85f); }
			TY += 22.f;
		}
	}
	HDText(Others.Num() > 0 ? TEXT("J  journal  (TRACK picks the pinned quest)") : TEXT("J  journal"), FLinearColor(0.7f, 0.72f, 0.78f, 0.85f), X + 14.f, Y + H - 24.f, Font, 0.8f);

	DrawQuestMarker(Knight, PC);
}

// A step's box: empty, or ticked (two strokes)
void AKnightHUD::QuestTickMark(float X, float Y, float S, bool bTicked, const FLinearColor& Col)
{
	const float T = FMath::Max(1.5f, S * 0.12f);
	const FLinearColor Edge(Col.R, Col.G, Col.B, Col.A * (bTicked ? 1.f : 0.85f));
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.35f * Col.A), X, Y, S, S);
	DrawRect(Edge, X, Y, S, T); DrawRect(Edge, X, Y + S - T, S, T); DrawRect(Edge, X, Y, T, S); DrawRect(Edge, X + S - T, Y, T, S);
	if (!bTicked) return;
	auto Stroke = [&](FVector2D A, FVector2D B, float Th)
	{
		const FVector2D D = (B - A).GetSafeNormal(), N = FVector2D(-D.Y, D.X) * Th * 0.5f;
		Poly({ A + N, B + N, B - N, A - N }, Col);
	};
	Stroke(FVector2D(X + S * 0.18f, Y + S * 0.52f), FVector2D(X + S * 0.42f, Y + S * 0.78f), S * 0.2f);
	Stroke(FVector2D(X + S * 0.38f, Y + S * 0.8f), FVector2D(X + S * 0.9f, Y + S * 0.08f), S * 0.2f);
}

// ---- The objective marker: a gold diamond over the tracked step's place with its distance, or an arrow on the screen's edge
// pointing to it when it is off screen or behind. The place is UQuestComponent::Objective (QuestsSteps.csv Mark, the person, camp...).
void AKnightHUD::DrawQuestMarker(AKnightCharacter* Knight, APlayerController* PC)
{
	UQuestComponent* Qc = Knight->GetQuests();
	FVector2D At; FString What;
	if (!Qc || !Qc->Objective(At, What)) return;
	UFont* Font = GEngine->GetMediumFont();
	const FVector Me = Knight->GetActorLocation();
	FVector Wp(At.X, At.Y, JeebTerrain::HeightAt(At.X, At.Y) + 220.f);
	if (const FQuestProgress* P = Qc->Find(Qc->GetTracked()))   // (a person: over their real head, wherever they wandered)
		if (const FQuestDef* Q = FindQuest(P->Key))
			if (Q->Steps.IsValidIndex(P->Step))
				if (const ANpc* N = AQuestPeople::Find(GetWorld(), Q->Steps[P->Step].At))
					if (FVector2D::Distance(FVector2D(N->GetActorLocation()), At) < 50.f) Wp = FVector(At.X, At.Y, N->HeadTopZ() + 110.f);
	const float Dm = FVector::Dist2D(Me, Wp) / 100.f;
	const float A = FMath::Clamp((Dm - 4.f) / 6.f, 0.f, 1.f);   // (gone when you are there)
	if (A <= 0.01f) return;
	const FString Dist = Dm >= 1000.f ? FString::Printf(TEXT("%.1f km"), Dm / 1000.f) : FString::Printf(TEXT("%d m"), FMath::RoundToInt(Dm));
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector L = CamRot.UnrotateVector(Wp - CamLoc);
	const float M = 56.f;
	FVector2D SP;
	const bool bProj = L.X > 10.f && PC->ProjectWorldLocationToScreen(Wp, SP);
	const bool bIn = bProj && SP.X > M && SP.X < Canvas->ClipX - M && SP.Y > M && SP.Y < Canvas->ClipY - M && !QuestTrackerBox.ExpandBy(8.f).IsInside(SP);
	if (bIn)
	{
		const float Af = A * UnderTitle(SP.Y);
		const float Pulse = 1.f + 0.1f * FMath::Sin(float(FPlatformTime::Seconds()) * 3.f);
		auto Diamond = [&](float R, const FLinearColor& Col) { Poly({ SP + FVector2D(0.f, -R * 1.3f), SP + FVector2D(R, 0.f), SP + FVector2D(0.f, R * 1.3f), SP + FVector2D(-R, 0.f) }, Col); };
		Diamond(11.f * Pulse, FLinearColor(0.f, 0.f, 0.f, 0.75f * Af));
		Diamond(8.f * Pulse, FLinearColor(QGold.R, QGold.G, QGold.B, Af));
		Diamond(3.f, FLinearColor(0.45f, 0.25f, 0.05f, Af));
		float TW = 0.f, TH = 0.f;
		HDTextSize(Dist, TW, TH, Font, 0.9f);
		HDText(Dist, FLinearColor(0.f, 0.f, 0.f, 0.8f * Af), SP.X - TW * 0.5f + 1.5f, SP.Y + 18.f + 1.5f, Font, 0.9f);
		HDText(Dist, FLinearColor(1.f, 0.95f, 0.8f, Af), SP.X - TW * 0.5f, SP.Y + 18.f, Font, 0.9f);
		HDTextSize(What, TW, TH, Font, 0.8f);
		HDText(What, FLinearColor(0.f, 0.f, 0.f, 0.7f * Af), SP.X - TW * 0.5f + 1.5f, SP.Y - 22.f - TH + 1.5f, Font, 0.8f);
		HDText(What, FLinearColor(QGold.R, QGold.G, QGold.B, 0.9f * Af), SP.X - TW * 0.5f, SP.Y - 22.f - TH, Font, 0.8f);
		return;
	}
	// off screen: an arrow on the edge (screen right is the camera's +Y, screen up its +Z)
	FVector2D Dir(L.Y, -L.Z);
	if (L.X <= 10.f && FMath::Abs(L.Y) > 1.f) Dir = FVector2D(FMath::Sign(L.Y), 0.35f);   // (behind: to the side it is on, a little low)
	if (Dir.IsNearlyZero()) Dir = FVector2D(0.f, 1.f);
	Dir.Normalize();
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Hx = C.X - M, Hy = C.Y - M;
	const float T = FMath::Min(FMath::Abs(Dir.X) > 1e-3f ? Hx / FMath::Abs(Dir.X) : 1e9f, FMath::Abs(Dir.Y) > 1e-3f ? Hy / FMath::Abs(Dir.Y) : 1e9f);
	FVector2D Pp = C + Dir * T;
	const FBox2D Keep = QuestTrackerBox.ExpandBy(12.f);
	if (QuestTrackerBox.bIsValid && Keep.IsInside(Pp)) Pp.Y = Keep.Max.Y + 30.f;   // (never under the tracker)
	Pp.Y = FMath::Min(Pp.Y, Canvas->ClipY * 0.58f);   // (never over the hotbar, the side panel or the health bar at the bottom: 1080p picture 2026-12-06 had it on the panel)
	const FVector2D Nn(-Dir.Y, Dir.X);
	Poly({ Pp + Dir * 18.f, Pp - Dir * 8.f + Nn * 13.f, Pp - Dir * 8.f - Nn * 13.f }, FLinearColor(0.f, 0.f, 0.f, 0.75f * A));
	Poly({ Pp + Dir * 14.f, Pp - Dir * 5.f + Nn * 9.f, Pp - Dir * 5.f - Nn * 9.f }, FLinearColor(QGold.R, QGold.G, QGold.B, A));
	float TW = 0.f, TH = 0.f;
	HDTextSize(Dist, TW, TH, Font, 0.85f);
	const FVector2D Tp = Pp - Dir * 34.f - FVector2D(TW * 0.5f, TH * 0.5f);
	HDText(Dist, FLinearColor(0.f, 0.f, 0.f, 0.8f * A), Tp.X + 1.5f, Tp.Y + 1.5f, Font, 0.85f);
	HDText(Dist, FLinearColor(1.f, 0.95f, 0.8f, A), Tp.X, Tp.Y, Font, 0.85f);
}

// "QUEST COMPLETE", for a few seconds after the server says so. Drawn after the world's marks, name tags and the E prompt (which
// fade where it covers them, KnightHUD.h UnderTitle): their circles and letters sat on its subtitle (review 2026-11-18)
void AKnightHUD::DrawQuestTitle(AKnightCharacter* Knight)
{
	UQuestComponent* Qc = Knight ? Knight->GetQuests() : nullptr;
	if (!Qc) return;
	const float Age = float(FPlatformTime::Seconds() - Qc->DoneTime);
	if (Age >= 0.f && Age < 4.5f && !Qc->DoneTitle.IsEmpty())
	{
		const float A = FMath::Clamp(FMath::Min(Age / 0.5f, (4.5f - Age) / 1.2f), 0.f, 1.f);
		const float H = FMath::Clamp(Canvas->ClipY * 0.042f, 26.f, 54.f);
		TitleBanner(TEXT("QUEST COMPLETE"), Canvas->ClipY * 0.2f, H, A);
		TitleTextAt(Qc->DoneTitle, -1.f, Canvas->ClipY * 0.2f + H * 1.55f, H * 0.55f, A * 0.9f);
		// (2026-12-07) the quest points it was worth (QuestPoints.csv)
		for (const FQuestDef& Q : Quests())
			if (Q.Title == Qc->DoneTitle)
			{
				const int32 Pts = JeebGuide::QuestPointsOf(Q.Key);
				TitleTint = QGold;
				TitleTextAt(FString::Printf(TEXT("+%d QUEST POINT%s"), Pts, Pts == 1 ? TEXT("") : TEXT("S")), -1.f, Canvas->ClipY * 0.2f + H * 2.45f, H * 0.4f, A * 0.9f);
				TitleTint.Reset();
				break;
			}
	}
}

void AKnightHUD::DrawQuestMapMark(AKnightCharacter* Knight, const FVector2D& C, float Size)
{
	const float Pulse = 1.f + 0.12f * FMath::Sin(float(FPlatformTime::Seconds()) * 3.f);
	auto Diamond = [&](float R, const FLinearColor& Col) { Poly({ C + FVector2D(0.f, -R), C + FVector2D(R, 0.f), C + FVector2D(0.f, R), C + FVector2D(-R, 0.f) }, Col); };
	Diamond(12.f * Size * Pulse, FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Diamond(9.f * Size * Pulse, QGold);
	Diamond(4.f * Size, FLinearColor(0.45f, 0.25f, 0.05f));
}

namespace
{
	// "124 m north-east" from Me to At (world cm; +X north, +Y east as QuestsSteps.csv's "N E" marks)
	FString WhereText(const FVector& Me, const FVector2D& At)
	{
		const FVector2D D = At - FVector2D(Me);
		const float M = D.Size() / 100.f;
		if (M < 8.f) return TEXT("right here");
		static const TCHAR* Names[8] = { TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west") };
		const float Deg = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
		const int32 I = ((FMath::RoundToInt(Deg / 45.f) % 8) + 8) % 8;
		return M >= 1000.f ? FString::Printf(TEXT("%.1f km %s"), M / 1000.f, Names[I]) : FString::Printf(TEXT("%d m %s"), FMath::RoundToInt(M), Names[I]);
	}
	// What the quest's foes may drop (Foes.csv loot), for the rewards
	FString FoeDrops(const FQuestDef& Q)
	{
		TArray<FString> Parts;
		const TArray<JeebFoes::FFoeDef>& Fs = JeebFoes::Foes();
		for (const FStepDef& S : Q.Steps)
		{
			if (S.Type != EStep::Kill) continue;
			for (int32 i = 0; i < Fs.Num(); ++i)
			{
				if (!JeebFoes::Matches(i, S.Target)) continue;
				TArray<FString> Items;
				for (const JeebFoes::FLootRoll& R : Fs[i].Loot)
					for (int32 Id : R.Ids) Items.AddUnique(Id == 0 ? FString(TEXT("ingots")) : JeebItems::ItemName(Id));
				if (Items.Num() > 0) Parts.Add(FString::Printf(TEXT("%s may drop %s"), *Fs[i].Name, *FString::Join(Items, TEXT(", "))));
				break;   // (one foe per step: a group's first)
			}
		}
		return FString::Join(Parts, TEXT(".  "));
	}
}

// ---- The quest journal (J, or Escape > QUESTS): tabs ACTIVE / AVAILABLE / COMPLETED down the left, the chosen quest on the right
// with its description, every step (done ticked, the current one gold with its count, later ones grey), where to go, and the rewards.
void AKnightHUD::DrawQuestLog(AKnightCharacter* Knight, float PX, float PY, float PW, float PH)
{
	UQuestComponent* Qc = Knight ? Knight->GetQuests() : nullptr;
	if (!Qc) return;
	UFont* Font = GEngine->GetMediumFont();
	const TArray<FQuestDef>& All = Quests();

	// The quests by tab: under way; offered (then the ones not open yet, dim); finished
	TArray<const FQuestDef*> Tabs[3];
	TArray<const FQuestDef*> Locked;
	for (const FQuestDef& Q : All)
	{
		switch (Qc->StateOf(Q))
		{
		case UQuestComponent::EState::Active: Tabs[0].Add(&Q); break;
		case UQuestComponent::EState::Available: Tabs[1].Add(&Q); break;
		case UQuestComponent::EState::Done: Tabs[2].Add(&Q); break;
		default: Locked.Add(&Q); break;
		}
	}
	Tabs[1].Append(Locked);
	QuestTab = FMath::Clamp(QuestTab, 0, 2);
	auto InTab = [&](FName K) { for (const FQuestDef* Q : Tabs[QuestTab]) if (Q->Key == K) return true; return false; };
	if (!InTab(QuestSel))
	{
		QuestSel = NAME_None;
		if (QuestTab == 0 && InTab(Qc->GetTracked())) QuestSel = Qc->GetTracked();
		else if (Tabs[QuestTab].Num() > 0) QuestSel = Tabs[QuestTab][0]->Key;
	}

	HDText(FString::Printf(TEXT("Quests finished:  %d / %d"), Tabs[2].Num(), All.Num()), FLinearColor(0.8f, 0.78f, 0.7f), PX + 30.f, PY + 56.f, Font, 1.0f);
	// (2026-12-07, Docs/Progression.md) quest points: Content/Data/QuestPoints.csv, display only
	HDText(FString::Printf(TEXT("Quest points:  %d / %d"), JeebGuide::QuestPoints(Qc), JeebGuide::QuestPointsMax()), QGold, PX + 250.f, PY + 56.f, Font, 1.0f);

	// Tabs
	static const TCHAR* TabNames[3] = { TEXT("ACTIVE"), TEXT("AVAILABLE"), TEXT("COMPLETED") };
	const float LX = PX + 30.f, LW = 330.f, RowH = 32.f;
	const float TabW = (LW - 8.f) / 3.f;
	for (int32 t = 0; t < 3; ++t)
		if (Btn(LX + t * (TabW + 4.f), PY + 88.f, TabW, 34.f, FString::Printf(TEXT("%s %d"), TabNames[t], Tabs[t].Num()), true, QuestTab == t, 0.8f)) { QuestTab = t; QuestSel = NAME_None; }

	// List
	float Y = PY + 132.f;
	bool bLockedHeader = false;
	for (const FQuestDef* Q : Tabs[QuestTab])
	{
		if (Y > PY + PH - 90.f) break;
		const UQuestComponent::EState St = Qc->StateOf(*Q);
		if (St == UQuestComponent::EState::Locked && !bLockedHeader) { bLockedHeader = true; Y += 4.f; HDText(TEXT("NOT OPEN YET"), FLinearColor(0.6f, 0.62f, 0.68f), LX + 4.f, Y, Font, 0.8f); Y += 22.f; }
		const bool bSel = QuestSel == Q->Key;
		const bool bOver = Over(LX, Y, LW, RowH - 4.f);
		Tile(LX, Y, LW, RowH - 4.f, bSel ? FLinearColor(1.f, 0.78f, 0.35f) : FLinearColor(0.6f, 0.72f, 0.88f), bSel ? 0.5f : (bOver ? 0.34f : 0.16f));
		const FLinearColor TC = St == UQuestComponent::EState::Active ? FLinearColor(1.f, 0.92f, 0.65f) : St == UQuestComponent::EState::Available ? QIvory
			: St == UQuestComponent::EState::Done ? FLinearColor(0.6f, 0.78f, 0.6f) : FLinearColor(0.48f, 0.48f, 0.5f);
		if (St == UQuestComponent::EState::Done) QuestTickMark(LX + 8.f, Y + 6.f, 16.f, true, FLinearColor(0.45f, 0.85f, 0.45f));
		HDText(Q->Title, TC, LX + (St == UQuestComponent::EState::Done ? 32.f : 10.f), Y + 5.f, Font, 1.0f);
		if (St == UQuestComponent::EState::Active)
		{
			if (Qc->GetTracked() == Q->Key) HDText(TEXT("tracked"), FLinearColor(1.f, 0.85f, 0.4f, 0.85f), LX + LW - 64.f, Y + 7.f, Font, 0.8f);
			else if (const FQuestProgress* P = Qc->Find(Q->Key)) { int32 Hv = 0, Nd = 1; Qc->StepProgress(*P, Hv, Nd); if (Nd > 1) HDText(FString::Printf(TEXT("%d/%d"), FMath::Min(Hv, Nd), Nd), FLinearColor(0.8f, 0.8f, 0.85f), LX + LW - 50.f, Y + 7.f, Font, 0.8f); }
		}
		if (bOver && bUIClick) QuestSel = Q->Key;
		Y += RowH;
	}
	if (Tabs[QuestTab].Num() == 0)
		HDText(QuestTab == 0 ? TEXT("No quests under way. Look for a  !") : QuestTab == 1 ? TEXT("Nothing new to take on.") : TEXT("None finished yet."), QGrey, LX + 4.f, Y + 4.f, Font, 1.0f);
	if (All.Num() == 0) HDText(TEXT("No quests could be read (Content/Data/Quests.csv)."), QGrey, LX, Y + 30.f, Font, 1.0f);

	// Reading pane
	const float RX = PX + 390.f, RY = PY + 92.f, RW = PW - 390.f - 30.f, Bottom = PY + PH - 60.f;
	Tile(RX - 10.f, RY - 6.f, RW + 20.f, PH - 92.f - 60.f, FLinearColor(0.1f, 0.14f, 0.22f), 0.45f, false);
	const FQuestDef* Q = FindQuest(QuestSel);
	if (!Q) { HDText(TEXT("Choose a quest to read about it."), FLinearColor(0.5f, 0.5f, 0.5f), RX, RY, Font, 1.1f); HDText(TEXT("Press J or Esc to close."), FLinearColor(0.8f, 0.8f, 0.8f), PX + 30.f, PY + PH - 40.f, Font, 1.0f); return; }
	const FQuestProgress* P = Qc->Find(Q->Key);
	const UQuestComponent::EState St = Qc->StateOf(*Q);
	const bool bActive = St == UQuestComponent::EState::Active;
	WindowTitle(Q->Title, RX, RY, 1.5f);
	const FPersonDef* Giver = FindPerson(Q->Giver);
	HDText(FString::Printf(TEXT("from %s"), Giver ? *Giver->Name : *Q->Giver.ToString()), FLinearColor(0.65f, 0.65f, 0.7f), RX, RY + 40.f, Font, 0.95f);
	{
		const int32 Pts = JeebGuide::QuestPointsOf(Q->Key);
		const FString PS = FString::Printf(TEXT("%d quest point%s"), Pts, Pts == 1 ? TEXT("") : TEXT("s"));
		float PW2 = 0.f, PH2 = 0.f;
		HDTextSize(PS, PW2, PH2, Font, 0.95f);
		HDText(PS, QGold, RX + RW - PW2, RY + 40.f, Font, 0.95f);
	}
	float TY = RY + 70.f;
	TY += Wrapped(Q->Summary, RX, TY, RW, 1.0f, QIvory) + 12.f;
	const FLinearColor Head(0.7f, 0.74f, 0.82f);

	if (St == UQuestComponent::EState::Locked)
	{
		HDText(TEXT("NOT OPEN TO YOU YET. IT NEEDS:"), Head, RX, TY, Font, 0.85f);
		TY += 24.f;
		for (const FNeed& N : Q->Needs) { TY += Wrapped(FString(TEXT("-  ")) + NeedText(N), RX + 10.f, TY, RW - 10.f, 1.0f, QGrey) + 4.f; }
		TY += 8.f;
	}

	// Steps
	HDText(TEXT("STEPS"), Head, RX, TY, Font, 0.85f);
	TY += 24.f;
	for (int32 s = 0; s < Q->Steps.Num() && TY < Bottom - 110.f; ++s)
	{
		const bool bDoneS = P && (P->bDone || s < P->Step);
		const bool bNow = P && !P->bDone && s == P->Step;
		const FLinearColor C = bDoneS ? FLinearColor(0.55f, 0.75f, 0.55f) : bNow ? QGold : FLinearColor(0.5f, 0.52f, 0.56f);
		QuestTickMark(RX + 4.f, TY + 3.f, 16.f, bDoneS, bDoneS ? FLinearColor(0.45f, 0.85f, 0.45f) : C);
		TY += Wrapped(bNow ? Qc->StepLine(*P) : Q->Steps[s].Log, RX + 30.f, TY, RW - 30.f, 0.95f, C) + 6.f;
	}
	if (P && P->bDone) TY += Wrapped(TEXT("Finished. Thank you."), RX + 30.f, TY, RW - 30.f, 0.95f, FLinearColor(0.6f, 0.82f, 0.6f)) + 6.f;
	TY += 8.f;

	// Where to go
	if (!(P && P->bDone))
	{
		FString Where;
		FVector2D At; FString What;
		if (bActive && Qc->ObjectiveFor(Q->Key, At, What)) Where = FString::Printf(TEXT("%s, %s of you."), *What, *WhereText(Knight->GetActorLocation(), At));
		else if (bActive) Where = TEXT("No set place: anywhere you can find what the step asks for.");
		else if (Giver) Where = FString::Printf(TEXT("Talk to %s, %s of you."), *Giver->Name, *WhereText(Knight->GetActorLocation(), AQuestPeople::Find(GetWorld(), Q->Giver) ? FVector2D(AQuestPeople::Find(GetWorld(), Q->Giver)->GetActorLocation()) : Giver->Pos));
		Where.ReplaceInline(TEXT("right here of you"), TEXT("right here"));
		if (!Where.IsEmpty())
		{
			HDText(TEXT("WHERE TO GO"), Head, RX, TY, Font, 0.85f);
			TY += 24.f;
			TY += Wrapped(Where, RX, TY, RW, 0.95f, QGold) + 10.f;
		}
	}

	// Rewards
	HDText(TEXT("REWARDS"), Head, RX, TY, Font, 0.85f);
	TY += 24.f;
	TY += Wrapped(RewardText(*Q), RX, TY, RW, 0.95f, FLinearColor(0.9f, 0.86f, 0.7f)) + 6.f;
	const FString Drops = FoeDrops(*Q);
	if (!Drops.IsEmpty() && TY < Bottom - 60.f) TY += Wrapped(Drops + TEXT("."), RX, TY, RW, 0.85f, FLinearColor(0.72f, 0.7f, 0.62f)) + 6.f;

	if (bActive)
	{
		const bool bTracked = Qc->GetTracked() == Q->Key;
		// (only this screen's choice: which started quest the tracker and the marker follow; nothing goes to the server)
		if (Btn(RX, PY + PH - 104.f, 160.f, 38.f, bTracked ? TEXT("TRACKED") : TEXT("TRACK"), !bTracked, bTracked, 1.1f)) Qc->Tracked = Q->Key;
	}
	HDText(TEXT("Press J or Esc to close."), FLinearColor(0.8f, 0.8f, 0.8f), PX + 30.f, PY + PH - 40.f, Font, 1.0f);
}

// ---------------------------------------------------------------------------------------------------
// Test pictures of the tracker, the tick, the marker beside the boss bar's place and the journal's three tabs (not in Shipping):
// -JeebShot -ShotQuestHUD, single player only (it writes the quest state straight in, as no server is there to refuse it).
// Saved/Shots/qhud_<stage>_<height>.png, log lines JEEBQHUD.
void AKnightHUD::QuestShotSequence(AKnightCharacter* Knight)
{
#if !UE_BUILD_SHIPPING
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("JeebShot")) && FParse::Param(FCommandLine::Get(), TEXT("ShotQuestHUD"));
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("QuestHudLog"));
	UQuestComponent* Qc = Knight ? Knight->GetQuests() : nullptr;
	if (bLog && Qc && GetWorld())   // (online check: what this player's screen would show, every 5 s)
	{
		static double Last = 0.0;
		static double LastTick = -100.0;
		if (QuestTickAt != LastTick) { LastTick = QuestTickAt; if (QuestTickAt > 0.0) UE_LOG(LogTemp, Log, TEXT("JEEBQHUD tick %s: \"%s\" (the tracker shows it ticked)"), *QuestTickKey.ToString(), *QuestTickText); }
		if (FPlatformTime::Seconds() - Last > 2.0)
		{
			Last = FPlatformTime::Seconds();
			const FQuestProgress* P = Qc->Find(Qc->GetTracked());
			int32 Hv = 0, Nd = 0; if (P) Qc->StepProgress(*P, Hv, Nd);
			FVector2D At; FString What; const bool bObj = Qc->Objective(At, What);
			UE_LOG(LogTemp, Log, TEXT("JEEBQHUD net=%d quests=%d tracked=%s step=%d have=%d/%d line=\"%s\" marker=%s %s %.0fm"), int32(Knight->GetNetMode()), Qc->Quests.Num(),
				*Qc->GetTracked().ToString(), P ? int32(P->Step) : -1, Hv, Nd, P ? *Qc->StepLine(*P) : TEXT(""), bObj ? TEXT("yes") : TEXT("no"), *What, bObj ? FVector2D::Distance(At, FVector2D(Knight->GetActorLocation())) / 100.f : 0.f);
		}
	}
	if (!bOn || !Qc || !GetWorld() || Knight->GetNetMode() != NM_Standalone) return;
	const float Now = GetWorld()->GetTimeSeconds();
	constexpr float First = 9.f, Each = 2.2f, Snap = 1.4f;
	static const TCHAR* Names[] = { TEXT("tracker"), TEXT("tick"), TEXT("pinned_boss"), TEXT("journal_active"), TEXT("journal_available"), TEXT("journal_completed") };
	if (Now < First) return;
	const int32 Want = FMath::FloorToInt((Now - First) / Each);
	static bool bTaken = false;
	if (Want != QuestShotStage)
	{
		if (Want >= int32(UE_ARRAY_COUNT(Names))) { if (APlayerController* PC = GetOwningPlayerController()) { UE_LOG(LogTemp, Log, TEXT("JEEBQHUD done")); PC->ConsoleCommand(TEXT("quit")); } return; }
		QuestShotStage = Want; bTaken = false;
		auto Prog = [](FName K, uint8 S, int32 C, bool bD) { FQuestProgress P; P.Key = K; P.Step = S; P.Count = C; P.bDone = bD; return P; };
		if (Want == 0)
		{
			Qc->Quests = { Prog(TEXT("Kindling"), 1, 0, true), Prog(TEXT("Hearth"), 1, 0, false), Prog(TEXT("Sparring"), 0, 1, false), Prog(TEXT("CaveTroll"), 0, 0, false) };
			Qc->Tracked = TEXT("Hearth");
			if (USkillComponent* Sk = Knight->GetSkills())   // (the test kit fills the pack: AddItem then fails and the step reads 0/6, as the first pictures did; take the last slot instead)
			{
				if (!Sk->AddItem(EItemType::TinOre, 3) && Sk->Slots.Num() > 0) Sk->Slots.Last() = FInvSlot(JeebItems::MaterialId(EItemType::TinOre), 3);
				UE_LOG(LogTemp, Log, TEXT("JEEBQHUD tin ore in the pack: %d"), Sk->CountItem(JeebItems::MaterialId(EItemType::TinOre)));
			}
		}
		else if (Want == 1) { for (FQuestProgress& P : Qc->Quests) if (P.Key == TEXT("Hearth")) P.Step = 2; }
		else if (Want == 2) Qc->Tracked = TEXT("CaveTroll");
		else
		{
			if (!Knight->IsSettingsOpen()) Knight->ToggleSettings();
			SettingsTab = 6; bSettingsWasOpen = true;
			QuestTab = Want - 3; QuestSel = Want == 3 ? FName(TEXT("Hearth")) : NAME_None;
		}
		UE_LOG(LogTemp, Log, TEXT("JEEBQHUD stage %s"), Names[Want]);
	}
	if (QuestShotStage == 2 && Canvas)   // (where the boss bar would be, from the same box the real bar uses: shows they don't overlap)
	{
		float X, Y, W, H; BossBarBox(X, Y, W, H);
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), X - 2.f, Y - 2.f, W + 4.f, H + 4.f);
		DrawRect(FLinearColor(0.75f, 0.12f, 0.1f), X, Y, W * 0.7f, H);
		HDText(TEXT("GRUMLOK (boss bar's place, test picture)"), FLinearColor::White, X, Y - 24.f, nullptr, 0.9f);
	}
	if (!bTaken && Now - First - QuestShotStage * Each > Snap && Canvas)
	{
		bTaken = true;
		const FString N = FString::Printf(TEXT("qhud_%s_%d.png"), Names[QuestShotStage], FMath::RoundToInt(Canvas->ClipY));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / N, true, false);
		UE_LOG(LogTemp, Log, TEXT("JEEBQHUD shot %s tracker=(%.0f,%.0f)-(%.0f,%.0f)"), *N, QuestTrackerBox.Min.X, QuestTrackerBox.Min.Y, QuestTrackerBox.Max.X, QuestTrackerBox.Max.Y);
	}
#endif
}
