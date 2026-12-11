// A test of the quest system online (test builds only, never Shipping): run a world server and one client, both with -JeebQuestTest.
//  - The client (a fresh test account) walks through Marta's offer on its own, clicking to the end, so "I'll help" goes to the server
//    through the real request (ServerQuest), and takes pictures (Saved/Shots/quest_*.png): the offer, the tracker, the quest log.
//  - The server waits for that quest to arrive, then plays the rest itself on the knight: items put in the pack, the knight moved beside
//    each person in turn, the same requests the player's machine would send (DoQuest), the pen knight's yield hook (OnFoeBeaten) and a
//    ruin reached (the visit check). It logs every step (JEEBQUESTTEST) and saves the character at the end.
//  - A second client run with the same account checks the save: the server logs what it restored and the client what reached it.
#include "QuestComponent.h"
#include "QuestPeople.h"
#include "SkillComponent.h"
#include "Inventory.h"
#include "Npc.h"
#include "ForestRuins.h"
#include "KnightCharacter.h"
#include "KnightHUD.h"
#include "KnightGameMode.h"
#include "KnightPlayerController.h"
#include "Terrain.h"
#include "OakHill.h"
#include "QuestBoss.h"
#include "DeepCaves.h"
#include "Goblins.h"
#include "Diggers.h"
#include "HealthComponent.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#if !UE_BUILD_SHIPPING

using namespace JeebQuests;

struct FQuestTestDriver
{
	static void Log(const FString& S) { UE_LOG(LogTemp, Log, TEXT("JEEBQUESTTEST %s"), *S); }

	static FString State(const UQuestComponent* C)
	{
		FString S;
		for (const FQuestProgress& P : C->Quests) S += FString::Printf(TEXT(" %s(step %d, count %d%s)"), *P.Key.ToString(), P.Step, P.Count, P.bDone ? TEXT(", done") : TEXT(""));
		const USkillComponent* Sk = C->Skills();
		if (Sk) S += FString::Printf(TEXT(" | ingots %d, woodcutting %d xp, mining %d xp, fishing %d xp, attack %d xp, climbing %d xp, potions %d healing %d swiftness"), Sk->GetIngots(),
			Sk->GetXPTotal(ESkillType::Woodcutting), Sk->GetXPTotal(ESkillType::Mining), Sk->GetXPTotal(ESkillType::Fishing), Sk->GetXPTotal(ESkillType::Attack), Sk->GetXPTotal(ESkillType::Climbing),
			Sk->CountItem(JeebItems::PotionId(1)), Sk->CountItem(JeebItems::PotionId(0)));
		return S;
	}

	static void MoveBeside(UQuestComponent* C, FName Person)
	{
		AActor* Me = C->GetOwner();
		const ANpc* N = AQuestPeople::Find(C->GetWorld(), Person);
		if (!Me || !N) { Log(FString::Printf(TEXT("FAIL: no %s to stand beside"), *Person.ToString())); return; }
		const FVector2D At = FVector2D(N->GetActorLocation()) + (FVector2D(JeebOakHill::PosX, JeebOakHill::PosY) - FVector2D(N->GetActorLocation())).GetSafeNormal() * 150.f;
		Me->TeleportTo(FVector(At.X, At.Y, N->GetActorLocation().Z + 20.f), Me->GetActorRotation(), false, true);
	}

	static void Server(UQuestComponent* C, float Dt)
	{
		USkillComponent* Sk = C->Skills();
		if (!Sk) return;
		C->TestClock += Dt;
		static TMap<TWeakObjectPtr<UQuestComponent>, float> NextAt;   // (per character; test only)
		float& Next = NextAt.FindOrAdd(C);
		if (C->TestClock < Next) return;
		auto Wait = [&](float S) { Next = C->TestClock + S; };
		static float AcceptWait = 40.f, StepGap = 1.f;   // (-QuestTestWait=: how long the accept may take, e.g. while the client builds the world; -QuestTestGap=: seconds between steps, so a client can watch each one: Tools/qhud_net.sh)
		static bool bArgs = false; if (!bArgs) { bArgs = true; FParse::Value(FCommandLine::Get(), TEXT("QuestTestWait="), AcceptWait); FParse::Value(FCommandLine::Get(), TEXT("QuestTestGap="), StepGap); }
		auto Step = [&](const TCHAR* What) { Log(FString::Printf(TEXT("[%d] %s ->%s"), C->TestStage, What, *State(C))); ++C->TestStage; Wait(StepGap); };
		const FName Kindling(TEXT("Kindling"));
		switch (C->TestStage)
		{
		case 0:
			if (C->TestClock < 3.f) return;
			if (C->Quests.Num() > 0) { Log(FString::Printf(TEXT("server reload: this character came back with%s"), *State(C))); C->TestStage = 1000; return; }
			Log(FString::Printf(TEXT("server start: a new character at %s; waiting for the client's accept"), *C->GetOwner()->GetActorLocation().ToString()));
			C->TestStage = 1; return;
		case 1:
			if (!C->Find(Kindling) && C->TestClock < AcceptWait) return;
			if (!C->Find(Kindling)) { Log(TEXT("FAIL: the client's accept never arrived; taking it here")); MoveBeside(C, TEXT("Marta")); C->DoQuest(UQuestComponent::EOp::Accept, Kindling); }
			else Log(TEXT("PASS: the client's request (ServerQuest Accept Kindling) arrived and was accepted"));
			Step(TEXT("Kindling accepted")); return;
		case 2: MoveBeside(C, TEXT("Marta")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Marta")); Step(TEXT("talked to Marta with no logs (should still be step 0)")); return;
		case 3: Sk->AddItem(EItemType::Logs, 5); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Marta")); Step(TEXT("5 logs handed to Marta (Kindling should be done, logs gone)")); Log(FString::Printf(TEXT("logs left in the pack: %d"), Sk->GetItemCount(EItemType::Logs))); return;
		case 4: MoveBeside(C, TEXT("Pell")); C->DoQuest(UQuestComponent::EOp::Accept, TEXT("Iron")); Step(TEXT("asked Pell for Iron (should be refused: needs Hearth and Mining 10)")); return;
		case 5: MoveBeside(C, TEXT("Marta")); C->DoQuest(UQuestComponent::EOp::Accept, TEXT("Hearth")); Step(TEXT("Hearth accepted")); return;
		case 6: C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Pell")); Step(TEXT("talked to Pell from Marta's side (should be refused: too far)")); return;
		case 7: MoveBeside(C, TEXT("Pell")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Pell")); Step(TEXT("talked to Pell (Hearth step 1)")); return;
		case 8: Sk->AddItem(EItemType::TinOre, 6); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Pell")); Step(TEXT("6 tin ore to Pell (Hearth step 2)")); return;
		case 9: MoveBeside(C, TEXT("Marta")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Marta")); Step(TEXT("back to Marta (Hearth done)")); return;
		case 10: MoveBeside(C, TEXT("Nan")); C->DoQuest(UQuestComponent::EOp::Accept, TEXT("Supper")); Step(TEXT("Supper accepted")); return;
		case 11: Sk->AddItem(EItemType::Perch, 4); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Nan")); Step(TEXT("4 perch to Nan")); return;
		case 12: MoveBeside(C, TEXT("Corin")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Corin")); Step(TEXT("pie to Corin")); return;
		case 13: MoveBeside(C, TEXT("Nan")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Nan")); Step(TEXT("back to Nan (Supper done, 2 healing potions)")); return;
		case 14: MoveBeside(C, TEXT("Corin")); C->DoQuest(UQuestComponent::EOp::Accept, TEXT("Sparring")); Step(TEXT("Sparring accepted")); return;
		case 15: UQuestComponent::OnFoeBeaten(C->GetOwner(), TEXT("PenKnight")); Step(TEXT("the pen knight yields once (1/2)")); return;
		case 16: UQuestComponent::OnFoeBeaten(C->GetOwner(), TEXT("PenKnight")); Step(TEXT("the pen knight yields twice (step 2)")); return;
		case 17: C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Corin")); Step(TEXT("told Corin (Sparring done)")); return;
		case 18: MoveBeside(C, TEXT("Wil")); C->DoQuest(UQuestComponent::EOp::Accept, TEXT("Ruins")); Step(TEXT("Ruins accepted")); return;
		case 19:
		{
			FVector2D Ruin = FVector2D::ZeroVector;
			for (TActorIterator<AForestRuins> It(C->GetWorld()); It; ++It) if (It->Spots().Num() > 0) Ruin = FVector2D(It->Spots()[0].X, It->Spots()[0].Y);
			if (Ruin.IsZero()) { Log(TEXT("FAIL: no forest ruins on the server")); C->TestStage = 21; return; }
			const FVector2D At = Ruin + FVector2D(800.f, 0.f);
			C->GetOwner()->TeleportTo(FVector(At.X, At.Y, JeebTerrain::HeightAt(At.X, At.Y) + 120.f), C->GetOwner()->GetActorRotation(), false, true);
			Log(FString::Printf(TEXT("moved to 8 m from the ruin at %.0f %.0f"), Ruin.X, Ruin.Y));
			++C->TestStage; Wait(2.f); return;
		}
		case 20: Step(TEXT("after 2 s by the ruin (Ruins should be on step 1)")); return;
		case 21: MoveBeside(C, TEXT("Wil")); C->DoQuest(UQuestComponent::EOp::Talk, TEXT("Wil")); Step(TEXT("told Wil (Ruins done)")); return;
		case 22:
		{
			APawn* Pawn = Cast<APawn>(C->GetOwner());
			AKnightPlayerController* PC = Pawn ? Cast<AKnightPlayerController>(Pawn->GetController()) : nullptr;
			if (AKnightGameMode* GM = C->GetWorld()->GetAuthGameMode<AKnightGameMode>()) GM->SaveCharacter(PC);
			int32 Done = 0;
			for (const FQuestProgress& P : C->Quests) Done += P.bDone ? 1 : 0;
			Log(FString::Printf(TEXT("%s: %d of 5 quests done; saved ->%s"), Done == 5 ? TEXT("PASS") : TEXT("FAIL"), Done, *State(C)));
			C->TestStage = 1000; return;
		}
		default: return;
		}
	}

	static void Shot(const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("quest_%s.png"), Name), true, false);
		Log(FString::Printf(TEXT("picture quest_%s"), Name));
	}

	static void Client(UQuestComponent* C, float Dt)
	{
		AKnightCharacter* K = Cast<AKnightCharacter>(C->GetOwner());
		APlayerController* PC = K ? Cast<APlayerController>(K->GetController()) : nullptr;
		if (!K || !PC) return;
		AKnightHUD* Hud = Cast<AKnightHUD>(PC->GetHUD());
		C->TestClock += Dt;
		static float Next = 0.f;
		if (C->TestClock < Next) return;
		auto Wait = [&](float S) { Next = C->TestClock + S; };
		const FName Kindling(TEXT("Kindling"));
		switch (C->TestStage)
		{
		case 0:
			if (C->TestClock < 10.f) return;
			if (C->Find(Kindling)) { Log(FString::Printf(TEXT("client reload: the quests that reached this machine:%s"), *State(C))); C->TestStage = 50; Wait(1.f); return; }
			if (ANpc* Marta = AQuestPeople::Find(C->GetWorld(), TEXT("Marta")))
			{
				Log(FString::Printf(TEXT("client: Marta stands %.0f cm away; her mark: %d"), FVector::Dist2D(Marta->GetActorLocation(), K->GetActorLocation()), int32(C->MarkFor(TEXT("Marta")))));
				K->StartDialogue(Marta);
			}
			else { Log(TEXT("FAIL: no Marta on the client")); C->TestStage = 60; return; }
			C->TestStage = 1; Wait(1.5f); return;
		case 1: Shot(TEXT("talk")); C->TestStage = 2; Wait(0.5f); return;
		case 2:
		{
			FString Name, Line; bool bLast = false;
			if (!K->GetDialogue(Name, Line, bLast)) { Log(TEXT("client: the offer is over; I'll help was sent")); C->TestStage = 3; Wait(1.f); return; }
			Log(FString::Printf(TEXT("client: %s says \"%s\""), *Name, *Line));
			if (bLast && C->TestStage == 2) { Shot(TEXT("offer")); C->TestStage = 102; Wait(1.f); return; }
			K->AdvanceDialogue(); Wait(0.4f); return;
		}
		case 102: K->AdvanceDialogue(); C->TestStage = 2; Wait(0.4f); return;
		case 3:
			if (!C->Find(Kindling) && C->TestClock < 40.f) return;
			Log(FString::Printf(TEXT("client: after accepting:%s; tracker: %s"), *State(C), C->Find(Kindling) ? *C->StepLine(*C->Find(Kindling)) : TEXT("-")));
			C->TestStage = 4; Wait(1.5f); return;
		case 4: Shot(TEXT("hud")); C->TestStage = 5; Wait(1.f); return;
		case 5: K->ToggleSettings(); if (Hud) Hud->OpenQuestLog(); C->TestStage = 6; Wait(1.5f); return;
		case 6: Shot(TEXT("log")); C->TestStage = 7; Wait(1.f); return;
		case 7: if (K->IsSettingsOpen()) K->ToggleSettings(); C->TestStage = 8; return;
		case 8:
		{
			int32 Done = 0;
			for (const FQuestProgress& P : C->Quests) Done += P.bDone ? 1 : 0;
			if (Done < 5 && C->TestClock < 150.f) return;
			Log(FString::Printf(TEXT("client: %d quests done:%s"), Done, *State(C)));
			K->ToggleSettings(); if (Hud) Hud->OpenQuestLog();
			C->TestStage = 9; Wait(1.5f); return;
		}
		case 9: Shot(TEXT("log_done")); C->TestStage = 60; Wait(2.f); return;
		case 50: Log(FString::Printf(TEXT("client reload done:%s"), *State(C))); C->TestStage = 60; Wait(2.f); return;
		case 60: Log(TEXT("client: quitting")); PC->ConsoleCommand(TEXT("quit")); C->TestStage = 61; return;
		default: return;
		}
	}
};

// (2026-12-07) -JeebQuestRun=HollowWarden+Shardheart+GoblinGrab: plays each named quest start to end on its own (the server's side,
// standalone or a world server), with the real requests and checks: accepted beside the giver (skills raised to the quest's needs), each
// talk beside the person (in The Deeps on their cave floor), bring steps' items put in the pack, find steps reached by standing on the spot
// (the visit check), goblin kills by real blows on a goblin if one is near (else the kill hook), the boss fought in his room (blows in
// chunks; add -QuestBossSoft so his hits stay small), then the giver. Logs JEEBQUESTRUN PASS/FAIL lines; pictures with -QuestRunShots.
struct FQuestRunDriver
{
	static void Log(const FString& S) { UE_LOG(LogTemp, Log, TEXT("JEEBQUESTRUN %s"), *S); }
	TArray<FName> List;
	int32 Qi = 0, Stage = 0, LastStep = -1, Tries = 0, Pass = 0, Fail = 0;
	float Clock = 0.f, Next = 0.f, StepAt = 0.f, Hp0 = 0.f;
	bool bShots = false;

	static void Face(AKnightCharacter* K, const FVector& At)
	{
		const FVector D = At - K->GetActorLocation();
		const FRotator R(-10.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.f);
		K->SetActorRotation(FRotator(0.f, R.Yaw, 0.f));
		if (APlayerController* PC = Cast<APlayerController>(K->GetController())) { PC->SetControlRotation(R); PC->ClientSetRotation(R); }
	}
	static bool Beside(AKnightCharacter* K, FName Person)
	{
		const ANpc* N = AQuestPeople::Find(K->GetWorld(), Person);
		if (!N) { Log(FString::Printf(TEXT("FAIL: no %s in the world"), *Person.ToString())); return false; }
		const FVector F = N->GetActorForwardVector().GetSafeNormal2D();
		const FVector At = N->GetActorLocation() + F * 170.f + FVector(0.f, 0.f, 20.f);
		K->TeleportTo(At, K->GetActorRotation(), false, true);
		Face(K, N->GetActorLocation());
		return true;
	}
	void Shot(const FString& Name) const
	{
		if (!bShots) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("qrun_%s.png"), *Name), false, false);
		Log(FString::Printf(TEXT("picture qrun_%s"), *Name));
	}
	static FString State(const UQuestComponent* C, const FQuestDef& Q)
	{
		const FQuestProgress* P = C->Find(Q.Key);
		const USkillComponent* Sk = C->Skills();
		FString S = P ? FString::Printf(TEXT("%s step %d count %d%s"), *Q.Key.ToString(), P->Step, P->Count, P->bDone ? TEXT(" DONE") : TEXT("")) : FString::Printf(TEXT("%s not taken"), *Q.Key.ToString());
		if (Sk) for (const FInvSlot& I : Q.RewardItems) S += FString::Printf(TEXT(", reward item %d held %d"), I.Id, Sk->CountItem(I.Id));
		return S;
	}
	void Tick(UQuestComponent* C, float Dt)
	{
		AKnightCharacter* K = Cast<AKnightCharacter>(C->GetOwner());
		USkillComponent* Sk = C->Skills();
		if (!K || !Sk) return;
		Clock += Dt;
		if (Clock < Next) return;
		auto Wait = [&](float S) { Next = Clock + S; };
		if (Clock < 15.f) return;   // (the world builds)
		if (!List.IsValidIndex(Qi))
		{
			if (Stage != 999) { Log(FString::Printf(TEXT("%s: %d quests passed, %d failed"), Fail == 0 && Pass == List.Num() ? TEXT("PASS") : TEXT("FAIL"), Pass, Fail)); Stage = 999; Wait(3.f); return; }
			if (Clock > Next - 0.01f && FParse::Param(FCommandLine::Get(), TEXT("QuestRunQuit"))) { if (APlayerController* PC = Cast<APlayerController>(K->GetController())) PC->ConsoleCommand(TEXT("quit")); Stage = 1000; }
			return;
		}
		const FQuestDef* Q = FindQuest(List[Qi]);
		if (!Q) { Log(FString::Printf(TEXT("FAIL: no quest %s"), *List[Qi].ToString())); ++Fail; ++Qi; return; }
		auto NextQuest = [&](bool bOk, const FString& Why)
		{
			Log(FString::Printf(TEXT("%s %s: %s (%s)"), bOk ? TEXT("PASS") : TEXT("FAIL"), *Q->Key.ToString(), *Why, *State(C, *Q)));
			(bOk ? Pass : Fail)++;
			++Qi; Stage = 0; LastStep = -1; Tries = 0; Wait(2.f);
		};
		const FQuestProgress* P = C->Find(Q->Key);
		if (Stage == 0)
		{
			// (a test character may come back with this quest from an earlier run: start it fresh)
			if (C->Quests.RemoveAll([&](const FQuestProgress& Pr) { return Pr.Key == Q->Key; }) > 0) Log(FString::Printf(TEXT("%s: dropped this character's earlier progress"), *Q->Key.ToString()));
			StepAt = Clock;
			// raise skills to the quest's needs (other quests it needs are played first by the list's order)
			for (const FNeed& N : Q->Needs)
				if (N.Quest.IsNone() && Sk->GetLevel(N.Skill) < N.Level) Sk->AddXP(N.Skill, USkillComponent::XPForLevel(N.Skill, N.Level) - Sk->GetXPTotal(N.Skill) + 1);
			if (!Beside(K, Q->Giver)) { NextQuest(false, TEXT("no giver")); return; }
			Hp0 = Sk->GetXPTotal(ESkillType::Attack);
			Stage = 1; Wait(2.f); return;
		}
		if (Stage == 1)
		{
			Shot(Q->Key.ToString() + TEXT("_giver"));
			C->DoQuest(UQuestComponent::EOp::Accept, Q->Key);
			P = C->Find(Q->Key);
			Log(FString::Printf(TEXT("%s accept beside %s -> %s"), *Q->Key.ToString(), *Q->Giver.ToString(), *State(C, *Q)));
			if (!P) { NextQuest(false, TEXT("the giver would not give it")); return; }
			Stage = 2; StepAt = Clock; Wait(1.f); return;
		}
		if (!P) { NextQuest(false, TEXT("lost the quest")); return; }
		if (P->bDone) { NextQuest(true, FString::Printf(TEXT("done in %.0f s"), Clock - StepAt)); return; }
		if (!Q->Steps.IsValidIndex(P->Step)) { NextQuest(false, TEXT("step out of range")); return; }
		if (int32(P->Step) != LastStep) { LastStep = P->Step; Tries = 0; Stage = 2; Log(FString::Printf(TEXT("%s now at step %d -> %s"), *Q->Key.ToString(), P->Step, *State(C, *Q))); }
		if (++Tries > 40) { NextQuest(false, FString::Printf(TEXT("stuck at step %d"), P->Step)); return; }
		const FStepDef& S = Q->Steps[P->Step];
		switch (S.Type)
		{
		case EStep::Talk:
			// (the last talk pays: a test character's pack is full of the test kit and the boss's loot, so make room as a player would)
			if (P->Step == Q->Steps.Num() - 1 && !C->RewardFits(*Q))
			{
				int32 Freed = 0;
				for (int32 i = Sk->Slots.Num() - 1; i >= 0 && !C->RewardFits(*Q) && Freed < 8; --i) if (Sk->Slots[i].Id != 0) { Sk->Slots[i] = FInvSlot(); ++Freed; }
				Log(FString::Printf(TEXT("the pack was full: emptied %d slots for the reward"), Freed));
			}
			if (Beside(K, S.At)) { if (Tries == 1) { Wait(4.f); return; }   // (the camera and the person settle first)
				if (Tries == 2) { Shot(FString::Printf(TEXT("%s_%d_%s"), *Q->Key.ToString(), P->Step, *S.At.ToString())); return; } C->DoQuest(UQuestComponent::EOp::Talk, S.At); }
			Wait(1.f); return;
		case EStep::Bring:
			if (Tries == 1)
			{
				int32 Freed = 0;   // (a test pack full of the test kit and loot: make room)
				const bool bLast = P->Step == Q->Steps.Num() - 1;   // (2026-12-11: a last bring step pays too: room for the reward as well, one slot spare for the items brought)
				for (int32 i = Sk->Slots.Num() - 1; i >= 0 && (!Sk->CanAdd(S.ItemId, S.Count) || (bLast && (!C->RewardFits(*Q) || Freed < 2))) && Freed < 10; --i) if (Sk->Slots[i].Id != 0) { Sk->Slots[i] = FInvSlot(); ++Freed; }
				const bool bIn = Sk->AddInvItem(S.ItemId, S.Count);
				Log(FString::Printf(TEXT("put %d of item %d in the pack: %s (%d slots emptied first)"), S.Count, S.ItemId, bIn ? TEXT("in") : TEXT("NO ROOM"), Freed));
			}
			if (Beside(K, S.At)) C->DoQuest(UQuestComponent::EOp::Talk, S.At);
			Wait(1.f); return;
		case EStep::Find:
		case EStep::Visit:
		{
			FVector At; bool bDeep = false;
			if (!PlaceOf(S, At, bDeep)) { NextQuest(false, FString::Printf(TEXT("step %d: no place"), P->Step)); return; }
			if (Tries == 1)
			{
				// (stand 1.5 m short of it, looking at it: the picture shows what lies there)
				// (first a few metres short of it, outside its radius, for the picture; then onto it)
				// (toward the room's middle, so the spot to look from is in the room and not in its rock)
				FVector Off = FVector(1.f, 0.4f, 0.f).GetSafeNormal() * (S.Radius + 150.f);
				FString Room, Kind; S.Deep.Split(TEXT(":"), &Room, &Kind);
				for (const JeebDeep::FRoom& R : JeebDeep::Rooms())
					if (bDeep && Room.Equals(JeebDeep::RoomName(R.Kind), ESearchCase::IgnoreCase)) { const FVector2D D = FVector2D(R.C) - FVector2D(At); Off = FVector(D.GetSafeNormal() * FMath::Min(S.Radius + 150.f, D.Size() * 0.8f), 0.f); }
				K->TeleportTo(At + Off + FVector(0.f, 0.f, 110.f), K->GetActorRotation(), false, true);
				Face(K, At);
				Log(FString::Printf(TEXT("%s step %d: looking at %.0f %.0f %.0f%s"), *Q->Key.ToString(), P->Step, At.X, At.Y, At.Z, bDeep ? TEXT(" (deep)") : TEXT("")));
				Wait(4.f); return;
			}
			if (Tries == 2) { Shot(FString::Printf(TEXT("%s_%d_find"), *Q->Key.ToString(), P->Step)); Wait(1.f); return; }
			if (Tries == 3) { K->TeleportTo(At + FVector(40.f, 0.f, 110.f), K->GetActorRotation(), false, true); Log(TEXT("standing on it")); }
			Wait(1.f); return;
		}
		case EStep::Kill:
		{
			// a quest boss?
			AQuestBoss* B = nullptr;
			for (TActorIterator<AQuestBoss> It(K->GetWorld()); It; ++It) if (It->FoeKey().ToString().Equals(S.Target, ESearchCase::IgnoreCase)) B = *It;
			if (B)
			{
				if (!B->Hp) { NextQuest(false, TEXT("boss has no health")); return; }
				const FVector2D Away = (B->ArenaC - FVector2D(B->GetActorLocation())).GetSafeNormal();
				const FVector2D Stand = B->InRoom(B->ArenaC + Away * (B->ArenaR * 0.3f), 200.f);
				if (Tries == 1)
				{
					K->TeleportTo(FVector(Stand, B->FloorAt(Stand.X, Stand.Y) + 110.f), K->GetActorRotation(), false, true);
					Face(K, B->GetActorLocation());
					Log(FString::Printf(TEXT("%s: in %s's room (state %d, %d/%d)"), *Q->Key.ToString(), *B->BossName(), int32(B->StateNow()), B->Hp->Cur, B->Hp->Max));
					Wait(5.f); return;
				}
				if (Tries == 2) { Shot(Q->Key.ToString() + TEXT("_boss_wake")); Wait(4.f); return; }
				if (Tries == 3) { Shot(Q->Key.ToString() + TEXT("_boss_fight")); }
				if (!B->InArena(K->GetActorLocation())) { K->TeleportTo(FVector(Stand, B->FloorAt(Stand.X, Stand.Y) + 110.f), K->GetActorRotation(), false, true); Face(K, B->GetActorLocation()); }
				const int32 Was = B->Hp->Cur;
				B->Hp->ApplyDamage(FMath::Max(1, B->Hp->Max / 7), K, false);
				Log(FString::Printf(TEXT("%s: blow %d/%d -> %d (state %d, phase %d, my health %.0f)"), *B->BossName(), Was, B->Hp->Max, B->Hp->Cur, int32(B->StateNow()), B->PhaseNow(), K->GetHealth()));
				Wait(2.5f); return;
			}
			if (S.Target.Equals(TEXT("Goblin"), ESearchCase::IgnoreCase))
			{
				// a real goblin, if any stand near Steele Creek on this machine; else the kill hook itself
				AGoblin* G = nullptr;
				for (TActorIterator<AGoblin> It(K->GetWorld()); It; ++It) if (It->Hp && It->Hp->IsAlive()) { G = *It; break; }
				if (G && Tries < 12)
				{
					K->TeleportTo(G->GetActorLocation() + FVector(150.f, 0.f, 100.f), K->GetActorRotation(), false, true);
					Face(K, G->GetActorLocation());
					G->Hp->ApplyDamage(G->Hp->Max * 3, K, false);
					Log(FString::Printf(TEXT("struck a goblin (%s alive %d) -> %s"), *G->GetName(), G->Hp->IsAlive() ? 1 : 0, *State(C, *Q)));
				}
				else { UQuestComponent::OnFoeBeaten(K, TEXT("Goblin")); Log(FString::Printf(TEXT("no goblin to strike: the kill hook -> %s"), *State(C, *Q))); }
				Wait(1.f); return;
			}
			if (S.Target.Equals(TEXT("GoblinDigger"), ESearchCase::IgnoreCase))
			{
				// (2026-12-11) Nackle's diggers: into the warren, let them wake and shout, then strike awake ones down
				ADiggerBand* Bd = nullptr;
				for (TActorIterator<ADiggerBand> It(K->GetWorld()); It; ++It) Bd = *It;
				if (Bd && Bd->bBuilt && Bd->Diggers.Num() > 0 && Tries < 20)
				{
					if (Tries == 1)
					{
						K->TeleportTo(FVector(Bd->C, Bd->FloorAt(Bd->C.X, Bd->C.Y) + 110.f), K->GetActorRotation(), false, true);
						Log(FString::Printf(TEXT("%s: in the warren (%d diggers)"), *Q->Key.ToString(), Bd->Diggers.Num()));
						Wait(4.f); return;
					}
					if (Tries == 2)
					{
						int32 Up = 0; for (const TWeakObjectPtr<ADigger>& W : Bd->Diggers) if (ADigger* D = W.Get()) Up += D->StateNow() != EDigState::Dig ? 1 : 0;
						Log(FString::Printf(TEXT("diggers awake %d, %d stirred"), Bd->bAwake ? 1 : 0, Up));
						Shot(Q->Key.ToString() + TEXT("_diggers"));
					}
					ADigger* G = nullptr;
					for (const TWeakObjectPtr<ADigger>& W : Bd->Diggers) if (ADigger* D = W.Get()) if (!D->IsDown()) { G = D; break; }
					if (G)
					{
						G->Hp->ApplyDamage(G->Hp->Max * 3, K, false);
						Log(FString::Printf(TEXT("struck digger %s (alive %d) -> %s"), *G->DiggerName(), G->Hp->IsAlive() ? 1 : 0, *State(C, *Q)));
						Wait(1.f); return;
					}
				}
				UQuestComponent::OnFoeBeaten(K, TEXT("GoblinDigger")); Log(FString::Printf(TEXT("no digger to strike: the kill hook -> %s"), *State(C, *Q)));
				Wait(1.f); return;
			}
			UQuestComponent::OnFoeBeaten(K, *S.Target);
			Wait(1.f); return;
		}
		default:
			NextQuest(false, FString::Printf(TEXT("step %d of a kind the run can't play"), P->Step)); return;
		}
	}
};

void UQuestComponent::TickTest(float Dt)
{
	static FString RunList;
	static const bool bRun = FParse::Value(FCommandLine::Get(), TEXT("JeebQuestRun="), RunList);
	if (bRun && GetOwner() && HasAuth() && Cast<APawn>(GetOwner()) && Cast<APlayerController>(Cast<APawn>(GetOwner())->GetController()))
	{
		static FQuestRunDriver Run;
		if (Run.List.Num() == 0) { TArray<FString> L; RunList.ParseIntoArray(L, TEXT("+")); for (const FString& N : L) Run.List.Add(FName(*N)); Run.bShots = FParse::Param(FCommandLine::Get(), TEXT("QuestRunShots")); }
		Run.Tick(this, Dt);
		return;
	}
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("JeebQuestTest"));
	if (!bTest || !GetOwner()) return;
	const ENetMode NM = GetOwner()->GetNetMode();
	const APawn* P = Cast<APawn>(GetOwner());
	if (NM == NM_DedicatedServer && HasAuth()) FQuestTestDriver::Server(this, Dt);
	else if (NM == NM_Client && P && P->IsLocallyControlled()) FQuestTestDriver::Client(this, Dt);
}

#endif
