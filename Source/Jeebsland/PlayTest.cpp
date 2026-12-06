// Bot playtest (2026-12-05, Docs/PlayTest/): -PlayTest=TrollQuest plays the cave troll quest by itself, off-screen, single player,
// so its pictures and log can be read for anything that looks buggy or unnatural. Run it with Tools/playtest.sh (never a window).
//  - As a troll (-PlayAs=Troll, -JeebOffline): walks to Edda Marsh on Oak Hill plaza, talks the quest through, is put outside
//    Trollmaw Cave (jeeb.Test.GoBoss 3), walks the whole passage station by station (stuck -> put on, logged), searches the
//    passage's chests, fights Grumlok (club jabs, rock throws), then is put back by Edda to hand the quest in.
//  - Stills from the player's own chase camera, HUD on: Saved/Shots/pt_<nn>_<what>.png. Film strips of moves at a fixed 120 fps
//    step (only while filming): Saved/Shots/ptf_<what>_<nnn>.png.
//  - Log lines start JEEBPLAY: stages, quest state, every hit on the boss and on us, loot, stuck spots.
// Test builds only; called from AKnightGameState::Tick.
#if !UE_BUILD_SHIPPING
#include "CoreMinimal.h"
#include "KnightCharacter.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "HealthComponent.h"
#include "TrollBoss.h"
#include "Caves.h"
#include "HouseLoot.h"
#include "Npc.h"
#include "Inventory.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "UnrealClient.h"
#include "Loot.h"
#include "HitBoxes.h"
#include "JeebTuning.h"

namespace JeebPlayTest
{
	namespace
	{
		const TCHAR* BossStateName(uint8 S)
		{
			static const TCHAR* N[] = { TEXT("Sleep"), TEXT("Wake"), TEXT("Chase"), TEXT("SlamWind"), TEXT("SlamHit"), TEXT("SweepWind"), TEXT("SweepHit"), TEXT("ChargeWind"), TEXT("Charging"), TEXT("Stunned"), TEXT("Enrage"), TEXT("Return"), TEXT("Dead"), TEXT("RockWind"), TEXT("RockHit") };
			return S < UE_ARRAY_COUNT(N) ? N[S] : TEXT("?");
		}

		struct FRun
		{
			int32 Stage = 0;
			float Clock = 0.f, StageAt = 0.f;
			int32 StillN = 0;
			// film
			FString FilmName; int32 FilmLeft = 0, FilmIdx = 0;
			TSet<FString> Filmed;
			// walking
			FVector Goal = FVector::ZeroVector; float GoalBest = 1e9f, GoalBestAt = 0.f; int32 Stucks = 0;
			int32 Station = 0; float NextStillA = 0.f;
			TArray<int32> ChestStation; int32 Chest = -1; FVector ChestBack = FVector::ZeroVector;
			// fight
			float NextSwing = 0.f, NextRock = 0.f, LastLog = 0.f; int32 Swings = 0, Rocks = 0, SwingTag = 0;
			int32 BossHpWas = -1; float MyHpWas = -1.f; uint8 BossStateWas = 255; int32 PhaseWas = 1;
			int32 HitsTaken = 0, Deaths = 0;
			TMap<int32, int32> PackAtStart;
			float StateLogAt = 0.f;
			// (2026-12-05) the level-29 kit: every skill at the cap, troll armour and the spiked club of rank Tier (-PlayTier=, 0 Bronze, 1 Steel, 2 Silver), Potions healing potions
			int32 Tier = 1, Potions = 3, Drinks = 0; TArray<int32> Kit;
			// attempts: an attempt starts when he wakes; a death ends it (we wait RespawnWait s, as a walk back would, so he resets as he would for a real player)
			float WokeAt = -1.f, DeadAt = -1.f, BackAt = -1.f; int32 Attempts = 0; float KillTime = -1.f;
			TWeakObjectPtr<AActor> Sack;
			// -PlayTestDeaths=N: the respawn crash check, N deaths in the chamber mid-fight (die, respawn, put back in the same frame)
			int32 DeathLoop = 0; bool bHandinPut = false;
			// per swing (2026-12-06 hit rate): the nearest any of the club's live hit boxes came to his hurt capsules (cm of gap; <= 0 touches), how many frames the boxes were live, whether he lost health
			float SwGap = 1e9f, SwGapZ = 0.f, SwDist = 0.f; int32 SwLive = 0, SwHpAt = 0, SwN = 0; uint8 SwState = 0;
		};
		FRun R;

		void Still(const FString& What)
		{
			// (75 for the way there and the fight, the boss's tells once per kind and phase; up to 90 with the loot and hand-in)
			if (R.StillN >= (R.Stage >= 7 ? 90 : 75)) return;
			const FString P = FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("pt_%02d_%s.png"), R.StillN++, *What);
			FScreenshotRequest::RequestScreenshot(P, true, false);
			UE_LOG(LogTemp, Display, TEXT("JEEBPLAY still %s at %.1f s"), *FPaths::GetCleanFilename(P), R.Clock);
		}
		void Film(const FString& What, int32 Frames = 48)
		{
			if (R.FilmLeft > 0 || R.Filmed.Contains(What)) return;
			R.Filmed.Add(What); R.FilmName = What; R.FilmLeft = Frames; R.FilmIdx = 0;
			FApp::SetUseFixedTimeStep(true); FApp::SetFixedDeltaTime(1.0 / 120.0);
			UE_LOG(LogTemp, Display, TEXT("JEEBPLAY film %s (%d frames at 120 fps) at %.1f s"), *What, Frames, R.Clock);
		}
		void TickFilm()
		{
			if (R.FilmLeft <= 0) return;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("ptf_%s_%03d.png"), *R.FilmName, R.FilmIdx++), false, false);
			if (--R.FilmLeft == 0) FApp::SetUseFixedTimeStep(false);
		}
		void SetCVar(const TCHAR* Name, const FString& V) { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(*V, ECVF_SetByConsole); }
		void TrollDo(const FString& What) { SetCVar(TEXT("jeeb.Test.TrollDo"), FString::Printf(TEXT("%s!%d"), *What, ++R.SwingTag)); }
		void Next(int32 S, const TCHAR* What) { R.Stage = S; R.StageAt = R.Clock; UE_LOG(LogTemp, Display, TEXT("JEEBPLAY stage %d: %s at %.1f s"), S, What, R.Clock); }

		void Face(APlayerController* PC, AKnightCharacter* K, const FVector& At, float Pitch = -12.f)
		{
			const FVector D = At - K->GetActorLocation();
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			PC->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
			K->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		}
		void Put(AKnightCharacter* K, const FVector& At)
		{
			K->SetActorLocation(At + FVector(0, 0, 150.f), false, nullptr, ETeleportType::TeleportPhysics);
			K->GetCharacterMovement()->StopMovementImmediately();
		}
		// Walks at Goal; true when within Reach (2D). Stuck for StuckAfter s (no nearer by 50 cm): put there and logged.
		bool WalkTo(APlayerController* PC, AKnightCharacter* K, const FVector& Goal, float Reach, float StuckAfter, const TCHAR* Where)
		{
			if (!Goal.Equals(R.Goal, 1.f)) { R.Goal = Goal; R.GoalBest = 1e9f; R.GoalBestAt = R.Clock; }
			const float D = FVector::Dist2D(K->GetActorLocation(), Goal);
			if (D <= Reach) return true;
			if (D < R.GoalBest - 50.f) { R.GoalBest = D; R.GoalBestAt = R.Clock; }
			if (R.Clock - R.GoalBestAt > StuckAfter)
			{
				++R.Stucks;
				UE_LOG(LogTemp, Warning, TEXT("JEEBPLAY STUCK %s at %s, %.0f cm from %s; put there"), Where, *K->GetActorLocation().ToCompactString(), D, *Goal.ToCompactString());
				Still(FString::Printf(TEXT("stuck_%s"), Where));
				Put(K, Goal); R.GoalBestAt = R.Clock;
				return true;
			}
			const FVector Dir = (Goal - K->GetActorLocation()).GetSafeNormal2D();
			PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), FRotator(-12.f, Dir.Rotation().Yaw, 0.f), FApp::GetDeltaTime(), 4.f));
			K->AddMovementInput(Dir, 1.f);
			return false;
		}
		void Pack(AKnightCharacter* K, TMap<int32, int32>& Out)
		{
			Out.Reset();
			if (USkillComponent* S = K->GetSkills()) { for (const FInvSlot& Sl : S->Slots) if (Sl.Id) Out.FindOrAdd(Sl.Id) += Sl.Count; Out.Add(-1, S->GetIngots()); }
		}
		FString PackDiff(const TMap<int32, int32>& A, const TMap<int32, int32>& B)
		{
			FString S;
			for (const TPair<int32, int32>& P : B)
			{
				const int32 Was = A.Contains(P.Key) ? A[P.Key] : 0;
				if (P.Value != Was) S += FString::Printf(TEXT(" %s %+d;"), P.Key < 0 ? TEXT("ingots") : *JeebItems::ItemName(P.Key), P.Value - Was);
			}
			return S.IsEmpty() ? FString(TEXT(" nothing")) : S;
		}
		// The kit: given once (bGive), then worn from the pack (again after a death, once the sack is taken back)
		void WearKit(AKnightCharacter* K, bool bGive)
		{
			USkillComponent* S = K->GetSkills();
			if (!S) return;
			const int32 Heal = JeebItems::PotionId(1);   // (Potions.csv row 1: the Healing Potion)
			if (bGive)
			{
				FParse::Value(FCommandLine::Get(), TEXT("PlayTier="), R.Tier);
				FParse::Value(FCommandLine::Get(), TEXT("PlayPotions="), R.Potions);
				for (FInvSlot& Sl : S->Slots) { Sl.Id = 0; Sl.Count = 0; Sl.Size = 0; }   // (the practice pack fills every cell: room for the kit)
				S->SetAllLevels(USkillComponent::MaxLevel);
				R.Kit.Reset();
				for (int32 Kd = JeebItems::K_Helmet; Kd <= JeebItems::K_Boots; ++Kd) R.Kit.Add(JeebItems::ArmourId(Kd, JeebItems::AS_Troll, R.Tier));
				R.Kit.Add(JeebItems::GearId(JeebItems::K_BoneClub, R.Tier));
				for (int32 Id : R.Kit) S->AddInvItem(Id, 1);
				if (R.Potions > 0) S->AddInvItem(Heal, R.Potions);
			}
			FString Worn;
			for (int32 Id : R.Kit)
				for (int32 i = 0; i < S->Slots.Num(); ++i)
					if (S->Slots[i].Id == Id) { Worn += FString::Printf(TEXT(" %s%s;"), *JeebItems::ItemName(Id), S->EquipFromSlot(i) ? TEXT("") : TEXT(" (REFUSED)")); break; }
			if (S->PotionSlot.Id != Heal) for (int32 i = 0; i < S->Slots.Num(); ++i) if (S->Slots[i].Id == Heal) { S->SwapInvPotion(i); break; }
			K->RefreshEquipment();
			UE_LOG(LogTemp, Display, TEXT("JEEBPLAY kit worn (rank %d, every skill %d):%s potions %d"), R.Tier, USkillComponent::MaxLevel, Worn.IsEmpty() ? TEXT(" nothing of it in the pack") : *Worn, S->PotionSlot.Id == Heal ? S->PotionSlot.Count : 0);
		}
		ANpc* FindPerson(UWorld* W, FName Key) { for (TActorIterator<ANpc> It(W); It; ++It) if (It->GetPersonKey() == Key) return *It; return nullptr; }
		FString QuestLine(AKnightCharacter* K)
		{
			const FQuestProgress* P = K->GetQuests() ? K->GetQuests()->Find(FName(TEXT("CaveTroll"))) : nullptr;
			return P ? FString::Printf(TEXT("CaveTroll step %d count %d done %d"), P->Step, P->Count, P->bDone) : FString(TEXT("CaveTroll not taken"));
		}
	}

	void Tick(UWorld* W, float Dt)
	{
		static FString Which;
		static const bool bOn = FParse::Value(FCommandLine::Get(), TEXT("PlayTest="), Which) && Which.Equals(TEXT("TrollQuest"), ESearchCase::IgnoreCase);
		if (!bOn || !W || W->GetNetMode() != NM_Standalone) return;
		TickFilm();
		R.Clock += Dt;
		APlayerController* PC = W->GetFirstPlayerController();
		AKnightCharacter* K = PC ? Cast<AKnightCharacter>(PC->GetPawn()) : nullptr;
		if (!K) return;
		const float InStage = R.Clock - R.StageAt;
		const JeebCaves::FCave* C = JeebCaves::Boss();
		ATrollBoss* B = ATrollBoss::Get(W);

		// our own health: every blow taken (and a film of the first ones)
		if (R.MyHpWas >= 0.f && K->GetHealth() < R.MyHpWas - 0.5f)
		{
			++R.HitsTaken;
			UE_LOG(LogTemp, Display, TEXT("JEEBPLAY hit taken %.0f -> %.0f (boss %s)"), R.MyHpWas, K->GetHealth(), B ? BossStateName(uint8(B->StateNow())) : TEXT("-"));
			Film(TEXT("hittaken"), 60);
		}
		if ((R.MyHpWas > 0.f && K->GetHealth() <= 0.f) || (R.MyHpWas >= 0.f && R.MyHpWas < 60.f && K->GetHealth() > R.MyHpWas + 60.f && FVector::Dist2D(K->GetActorLocation(), C ? C->Arena : FVector::ZeroVector) > 5000.f))
		{   /* (dead, or put back at full health on Oak Hill by the respawn) */
			++R.Deaths; UE_LOG(LogTemp, Warning, TEXT("JEEBPLAY we died (%d) at %s"), R.Deaths, *K->GetActorLocation().ToCompactString()); Still(TEXT("dead"));
			if (R.Stage == 6)
			{
				R.DeadAt = R.Clock;
				if (R.WokeAt >= 0.f) UE_LOG(LogTemp, Display, TEXT("JEEBPLAY attempt %d lost after %.0f s: boss at %d/%d"), R.Attempts, R.Clock - R.WokeAt, B && B->Hp ? B->Hp->Cur : 0, B && B->Hp ? B->Hp->Max : 0);
				// what death took: the pack now, and the sack in the chamber (Die: everything into a sack where you fell)
				TMap<int32, int32> Now; Pack(K, Now);
				int32 InPack = 0; for (const TPair<int32, int32>& P : Now) if (P.Key >= 0) InPack += P.Value;
				ALootDrop* Best = nullptr; float BestD = 1e9f;
				if (C) for (TActorIterator<ALootDrop> It(W); It; ++It) { const float D = FVector::Dist(It->GetActorLocation(), FVector(C->Arena.X, C->Arena.Y, K->GetActorLocation().Z)); if (FVector::Dist2D(It->GetActorLocation(), C->Arena) < C->ArenaR + 1500.f && D < BestD) { BestD = D; Best = *It; } }
				int32 InSack = 0; if (Best) for (const FInvSlot& S : Best->GetItems()) if (S.Id) InSack += S.Count;
				R.Sack = Best;
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY death drop: %d things left in the pack (the starting kit), sack %s with %d things at %s (boss floor z %.0f)"), InPack, Best ? TEXT("found in the chamber") : TEXT("NOT in the chamber"), InSack, Best ? *Best->GetActorLocation().ToCompactString() : TEXT("-"), B ? B->GetActorLocation().Z : 0.f);
			}
		}
		R.MyHpWas = K->GetHealth();

		switch (R.Stage)
		{
		case 0:   // the world settles
			if (R.Clock > 12.f)
			{
				WearKit(K, true);
				Pack(K, R.PackAtStart);
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY start: %s, health %.0f, at %s, %s, ingots %d"), *K->GetClass()->GetName(), K->GetHealth(), *K->GetActorLocation().ToCompactString(), *QuestLine(K), K->GetSkills() ? K->GetSkills()->GetIngots() : -1);
				Still(TEXT("start"));
				FParse::Value(FCommandLine::Get(), TEXT("PlayTestDeaths="), R.DeathLoop);
				if (R.DeathLoop > 0 || FParse::Param(FCommandLine::Get(), TEXT("PlayTestBossOnly")))   // (straight into the chamber: the crash check, or a balance run)
				{ SetCVar(TEXT("jeeb.Test.BossQuest"), TEXT("1")); SetCVar(TEXT("jeeb.Test.GoBoss"), TEXT("1")); Next(6, R.DeathLoop > 0 ? TEXT("chamber: death loop") : TEXT("chamber: boss only")); break; }
				Next(1, TEXT("walk to Edda"));
			}
			break;
		case 1:
		{
			ANpc* E = FindPerson(W, FName(TEXT("Edda")));
			if (!E) { if (InStage > 10.f) { UE_LOG(LogTemp, Error, TEXT("JEEBPLAY no Edda found")); Next(3, TEXT("no Edda: to the cave")); } break; }
			if (InStage < 0.1f && FVector::Dist2D(K->GetActorLocation(), E->GetActorLocation()) > 4000.f)
			{ Put(K, E->GetActorLocation() + FVector(1800.f, 600.f, 0.f)); UE_LOG(LogTemp, Display, TEXT("JEEBPLAY put 18 m from Edda")); }
			if (InStage > 2.f && InStage < 2.1f) { Film(TEXT("run"), 60); Still(TEXT("walk_plaza")); }
			if (InStage > 0.5f && WalkTo(PC, K, E->GetActorLocation(), 260.f, 8.f, TEXT("plaza")))
			{
				K->GetCharacterMovement()->StopMovementImmediately();
				Face(PC, K, E->GetActorLocation(), -8.f);
				Still(TEXT("edda_reached"));
				K->StartDialogue(E);
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY talking to Edda: dialogue open %d"), K->IsDialogueOpen());
				Next(2, TEXT("talk"));
			}
			break;
		}
		case 2:
			if (InStage > 1.2f)
			{
				if (K->IsDialogueOpen()) { Still(TEXT("edda_talk")); K->AdvanceDialogue(); R.StageAt = R.Clock; }
				else { UE_LOG(LogTemp, Display, TEXT("JEEBPLAY quest after talk: %s"), *QuestLine(K)); Still(TEXT("quest_taken")); Next(3, TEXT("to the cave")); }
			}
			break;
		case 3:
			if (!K->GetQuests() || !K->GetQuests()->Find(FName(TEXT("CaveTroll")))) { UE_LOG(LogTemp, Warning, TEXT("JEEBPLAY quest not taken by talking: jeeb.Test.BossQuest 1")); SetCVar(TEXT("jeeb.Test.BossQuest"), TEXT("1")); }
			if (!C) { UE_LOG(LogTemp, Error, TEXT("JEEBPLAY no boss cave")); Next(9, TEXT("end")); break; }
			SetCVar(TEXT("jeeb.Test.GoBoss"), TEXT("3"));
			// which station each chest sits beside
			for (const FTransform& X : C->Chests)
			{
				int32 Bi = 0; for (int32 i = 0; i < C->St.Num(); ++i) if (FVector2D::Distance(C->St[i].P, FVector2D(X.GetLocation())) < FVector2D::Distance(C->St[Bi].P, FVector2D(X.GetLocation()))) Bi = i;
				R.ChestStation.Add(Bi);
			}
			UE_LOG(LogTemp, Display, TEXT("JEEBPLAY cave: %d stations, %.0f m, %d chests, %d rooms"), C->St.Num(), C->Length / 100.f, C->Chests.Num(), C->Rooms.Num());
			Next(4, TEXT("outside the mouth"));
			break;
		case 4:
			if (InStage > 3.f) { Face(PC, K, FVector(C->Mouth, K->GetActorLocation().Z)); Still(TEXT("cave_mouth")); R.Station = 0; R.NextStillA = 2500.f; Next(5, TEXT("walk the passage")); }
			break;
		case 5:   // the passage, station by station, to the chamber's door
		{
			// a chest beside this station: walk to it, search it, back
			if (R.Chest < 0) for (int32 c = 0; c < R.ChestStation.Num(); ++c) if (R.ChestStation[c] == R.Station && R.ChestStation[c] >= 0)
			{
				R.Chest = c; R.ChestStation[c] = -1; R.ChestBack = K->GetActorLocation();
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY chest %d at %s"), c, *C->Chests[c].GetLocation().ToCompactString());
				break;
			}
			if (R.Chest >= 0)
			{
				const FVector At = C->Chests[R.Chest].GetLocation();
				JeebHouseLoot::FLootBox* Box = JeebHouseLoot::FindAt(W, At);
				const FVector Stand = Box ? Box->Stand : At;
				if (WalkTo(PC, K, Stand, 90.f, 8.f, *FString::Printf(TEXT("chest%d"), R.Chest)))
				{
					Face(PC, K, At, -25.f);
					TMap<int32, int32> A, Bm; Pack(K, A);
					if (Box && Box->Lock > 0) UE_LOG(LogTemp, Display, TEXT("JEEBPLAY chest %d locked (Lockpicking %d)"), R.Chest, Box->Lock);
					JeebHouseLoot::Search(K, At);
					Pack(K, Bm);
					UE_LOG(LogTemp, Display, TEXT("JEEBPLAY chest %d searched (%s): got%s"), R.Chest, Box ? TEXT("found") : TEXT("NOT FOUND at its spot"), *PackDiff(A, Bm));
					Still(FString::Printf(TEXT("chest%d"), R.Chest));
					R.Chest = -1;
				}
				break;
			}
			if (R.Station >= C->St.Num()) { Next(6, TEXT("chamber")); break; }
			const JeebCaves::FStation& S = C->St[R.Station];
			if (S.A > R.NextStillA) { R.NextStillA += 2500.f; Still(FString::Printf(TEXT("passage_%03dm"), int32(S.A / 100.f))); }
			if (FVector::Dist2D(FVector(S.P, 0.f), C->Arena) < C->ArenaR + 400.f) { Still(TEXT("chamber_door")); Next(6, TEXT("chamber")); break; }
			if (WalkTo(PC, K, FVector(S.P, S.Floor), 220.f, 6.f, *FString::Printf(TEXT("passage%d"), R.Station))) ++R.Station;
			if (R.Station == 30 && R.FilmLeft == 0) Film(TEXT("cave_run"), 60);
			break;
		}
		case 6:   // the fight
		{
			if (!B) { UE_LOG(LogTemp, Error, TEXT("JEEBPLAY no boss")); Next(8, TEXT("hand in")); break; }
			const int32 Hp = B->Hp ? B->Hp->Cur : 0;
			const uint8 St = uint8(B->StateNow());
			if (R.BossHpWas >= 0 && Hp < R.BossHpWas) UE_LOG(LogTemp, Display, TEXT("JEEBPLAY boss hurt %d -> %d (-%d) by %s"), R.BossHpWas, Hp, R.BossHpWas - Hp, (R.Rocks > 0 && R.Clock < R.NextRock - 7.f) ? TEXT("rock") : TEXT("club"));
			R.BossHpWas = Hp;
			if (R.SwN > 0 && K->LiveHitboxes().Num() > 0)
			{
				TArray<JeebHit::FCapsule> Hb; JeebHit::HurtOf(B->Hp, Hb);
				++R.SwLive;
				for (const JeebHit::FCapsule& X : K->LiveHitboxes()) for (const JeebHit::FCapsule& Y : Hb)
				{
					FVector P1, P2; FMath::SegmentDistToSegmentSafe(X.A, X.B, Y.A, Y.B, P1, P2);
					const float G = FVector::Dist(P1, P2) - X.R - Y.R;
					if (G < R.SwGap) { R.SwGap = G; R.SwGapZ = P1.Z - B->GetActorLocation().Z; R.SwDist = FVector::Dist2D(K->GetActorLocation(), B->GetActorLocation()); R.SwState = St; }
				}
			}
			if (St != R.BossStateWas)
			{
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY boss %s -> %s, health %d/%d, phase %d, dist %.0f"), R.BossStateWas == 255 ? TEXT("-") : BossStateName(R.BossStateWas), BossStateName(St), Hp, B->Hp ? B->Hp->Max : 0, B->PhaseNow(), FVector::Dist2D(K->GetActorLocation(), B->GetActorLocation()));
				const FString Sn = BossStateName(St);
				if (Sn.EndsWith(TEXT("Wind")) || St == uint8(EBossState::Wake) || St == uint8(EBossState::Enrage) || St == uint8(EBossState::Charging) || St == uint8(EBossState::Dead))
				{
					const FString Tag = FString::Printf(TEXT("boss_%s_p%d"), *Sn.ToLower(), B->PhaseNow());
					if (!R.Filmed.Contains(Tag) && R.FilmLeft == 0) Still(Tag);
					Film(Tag, St == uint8(EBossState::Dead) ? 120 : 72);
				}
				R.BossStateWas = St;
			}
			if (B->PhaseNow() != R.PhaseWas) { UE_LOG(LogTemp, Display, TEXT("JEEBPLAY boss phase %d at health %d"), B->PhaseNow(), Hp); R.PhaseWas = B->PhaseNow(); }
			if (R.Clock - R.StateLogAt > 5.f) { R.StateLogAt = R.Clock; UE_LOG(LogTemp, Display, TEXT("JEEBPLAY fight %.0f s: boss %d, me %.0f, swings %d, rocks %d, hits taken %d"), InStage, Hp, K->GetHealth(), R.Swings, R.Rocks, R.HitsTaken); }
			// attempts: from his waking to his fall or ours
			if (R.WokeAt < 0.f && St != uint8(EBossState::Sleep) && St != uint8(EBossState::Return) && St != uint8(EBossState::Dead)) { R.WokeAt = R.Clock; ++R.Attempts; UE_LOG(LogTemp, Display, TEXT("JEEBPLAY attempt %d: he wakes, health %d/%d; me %.0f/%d"), R.Attempts, Hp, B->Hp ? B->Hp->Max : 0, K->GetHealth(), K->GetMaxHealth()); }
			if ((St == uint8(EBossState::Sleep) || St == uint8(EBossState::Return)) && R.WokeAt >= 0.f && R.DeadAt >= 0.f) R.WokeAt = -1.f;   // (he gave up on us)
			if (St == uint8(EBossState::Dead))
			{
				R.KillTime = R.WokeAt >= 0.f ? R.Clock - R.WokeAt : -1.f;
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY boss killed in %.0f s on attempt %d (%d deaths, %d swings, %d rocks, %d potions, me %.0f/%d)"), R.KillTime, R.Attempts, R.Deaths, R.Swings, R.Rocks, R.Drinks, K->GetHealth(), K->GetMaxHealth());
				Next(7, TEXT("loot")); break;
			}
			if (K->GetHealth() <= 0.f) break;   // (waits for the respawn)
			// -PlayTestDeaths=N: die mid-fight N times, put back in the chamber in the same frame as the respawn (the 2026-12-05 crash)
			if (R.DeathLoop > 0)
			{
				if (R.Deaths >= R.DeathLoop) { UE_LOG(LogTemp, Display, TEXT("JEEBPLAY death loop done: %d deaths, no crash"), R.Deaths); Next(9, TEXT("end")); break; }
				if (InStage > 2.5f && FVector::Dist2D(K->GetActorLocation(), C->Arena) < C->ArenaR + 2500.f)
				{
					++R.Deaths; UE_LOG(LogTemp, Warning, TEXT("JEEBPLAY death loop: death %d"), R.Deaths);
					K->Die(); WearKit(K, true);   // (the death, the kit given and worn again, and back in the chamber, all in one frame)
					SetCVar(TEXT("jeeb.Test.GoBoss"), (R.Deaths & 1) ? TEXT("1") : TEXT("2"));
					R.StageAt = R.Clock;
					break;
				}
			}
			else if (FVector::Dist2D(K->GetActorLocation(), C->Arena) > C->ArenaR + 2500.f)
			{
				// after a death: wait as long as a walk back would take him to give up, then back in, to our sack
				if (R.DeadAt >= 0.f && R.Clock - R.DeadAt < 10.f) break;
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY back to the chamber after respawn")); SetCVar(TEXT("jeeb.Test.GoBoss"), TEXT("1")); R.DeadAt = -1.f; R.BackAt = R.Clock; break;
			}
			if (R.Sack.IsValid() && R.BackAt >= 0.f && R.Clock - R.BackAt > 0.5f)
			{
				if (!WalkTo(PC, K, R.Sack->GetActorLocation(), 250.f, 8.f, TEXT("sack"))) break;
				TMap<int32, int32> A, Bm; Pack(K, A);
				K->Inv(EInvOp::LootTakeAll, 0, 0, 0, R.Sack.Get());
				WearKit(K, false);
				Pack(K, Bm);
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY took our sack back:%s"), *PackDiff(A, Bm));
				R.Sack = nullptr; R.BackAt = -1.f;
				break;
			}
			if (InStage > 900.f) { UE_LOG(LogTemp, Warning, TEXT("JEEBPLAY fight not won in 900 s (boss %d, %d attempts)"), Hp, R.Attempts); Still(TEXT("fight_timeout")); Next(8, TEXT("hand in")); break; }
			const FVector BL = B->GetActorLocation();
			const float D = FVector::Dist2D(K->GetActorLocation(), BL);
			// a healing potion under 45% health
			if (K->GetHealth() < 0.45f * K->GetMaxHealth() && K->GetSkills() && K->GetSkills()->PotionSlot.Count > 0 && K->CanDrinkNow())
			{ K->DrinkPotion(); ++R.Drinks; UE_LOG(LogTemp, Display, TEXT("JEEBPLAY drink %d at %.0f/%d"), R.Drinks, K->GetHealth(), K->GetMaxHealth()); }
			// out of a tell's reach, as a player who has learnt them would: back off from the slam and the sweep, sidestep the charge and the rockfall
			{
				const EBossState Es = EBossState(St);
				const FVector Away = (K->GetActorLocation() - BL).GetSafeNormal2D();
				const float Clear = Es == EBossState::SlamWind ? JeebTune::V().BossSlamRadius * 1.25f + 100.f : 0.f;   // (the sweep is taken on the armour: backing out of its 5.6 m fan cost every chance to hit him, balance run 1)
				if (Clear > 0.f && D < Clear) { Face(PC, K, BL); K->AddMovementInput(Away, 1.f); break; }
				if (Es == EBossState::SlamHit && D > JeebTune::V().BossSlamRadius && !K->GetCharacterMovement()->IsFalling()) K->Jump();   // (over the shockwave)
				if (Es == EBossState::ChargeWind || Es == EBossState::Charging || Es == EBossState::RockWind) { K->AddMovementInput(FVector(-Away.Y, Away.X, 0.f), 1.f); break; }
			}
			// rocks from range every 10 s (first one early, filmed), the club up close
			if (R.Clock > R.NextRock && D > 500.f && InStage > 4.f)
			{
				Face(PC, K, BL, -6.f); TrollDo(TEXT("rockthrow125")); ++R.Rocks; R.NextRock = R.Clock + 10.f; R.NextSwing = R.Clock + 2.f;
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY rock throw %d at %.0f cm"), R.Rocks, D); Film(TEXT("rockthrow"), 200);
				break;
			}
			if (R.Rocks > 0 && R.Clock < R.NextRock - 8.f) break;   // (holding and throwing the rock: 2 s)
			if (D > 200.f) {   /* (2026-12-06: his body now blocks at 110 cm, so 150 was never reached and no swing came; 230 cm landed 17 hits in 3.5 min, balance run 1; 380 cm missed every swing in the first run) */ const FVector Dir = (BL - K->GetActorLocation()).GetSafeNormal2D(); Face(PC, K, BL); K->AddMovementInput(Dir, 1.f); }
			else if (R.Clock > R.NextSwing)
			{
				if (R.SwN > 0) UE_LOG(LogTemp, Display, TEXT("JEEBPLAY swing %d %s: live %d frames, nearest gap %.0f cm at %.0f cm up, stood %.0f cm off, boss %s"), R.SwN, Hp < R.SwHpAt ? TEXT("HIT") : TEXT("miss"), R.SwLive, R.SwGap > 1e8f ? -1.f : R.SwGap, R.SwGapZ, R.SwDist, BossStateName(R.SwState));
				Face(PC, K, BL); TrollDo(TEXT("jab1")); ++R.Swings; R.NextSwing = R.Clock + 1.1f; R.SwN = R.Swings; R.SwGap = 1e9f; R.SwLive = 0; R.SwHpAt = Hp;
				if (R.Swings == 2) Film(TEXT("swing"), 96);
				if (R.Swings == 1) Still(TEXT("first_swing"));
			}
			break;
		}
		case 7:   // his drops
			if (InStage > 3.f && InStage < 3.05f) Still(TEXT("boss_dead"));
			if (InStage > 6.f)
			{
				TMap<int32, int32> Now; Pack(K, Now);
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY loot since the start:%s; %s"), *PackDiff(R.PackAtStart, Now), *QuestLine(K));
				if (B) { Face(PC, K, B->GetActorLocation(), -20.f); }
				Still(TEXT("loot_view"));
				Next(8, TEXT("hand in"));
			}
			break;
		case 8:
			if (!R.bHandinPut) { R.bHandinPut = true; R.StageAt = R.Clock;   /* (once, not "in the first 0.1 s": a slow first frame after the loot still skipped it, and the hand-in was never tried, 2026-12-06) */ if (ANpc* E = FindPerson(W, FName(TEXT("Edda")))) Put(K, E->GetActorLocation() + FVector(900.f, 0.f, 0.f)); R.Chest = 0; }
			if (InStage > 3.f)
			{
				ANpc* E = FindPerson(W, FName(TEXT("Edda")));
				if (E && R.Chest == 0)   // (walk up to her: the server wants us beside her)
				{
					if (!WalkTo(PC, K, E->GetActorLocation(), 200.f, 8.f, TEXT("handin"))) { R.StageAt = R.Clock - 3.05f; break; }
					R.Chest = -1; K->GetCharacterMovement()->StopMovementImmediately(); Face(PC, K, E->GetActorLocation(), -8.f); K->StartDialogue(E);
				}
				if (K->IsDialogueOpen()) { if (FMath::Fmod(InStage, 1.2f) < Dt) { Still(TEXT("handin_talk")); K->AdvanceDialogue(); } }
				else if (InStage > 4.f)
				{
					TMap<int32, int32> Now; Pack(K, Now);
					UE_LOG(LogTemp, Display, TEXT("JEEBPLAY hand-in: %s; pack since the start:%s"), *QuestLine(K), *PackDiff(R.PackAtStart, Now));
					Still(TEXT("handed_in"));
					Next(9, TEXT("end"));
				}
			}
			break;
		case 9:
			if (InStage > 2.f && R.FilmLeft == 0)
			{
				UE_LOG(LogTemp, Display, TEXT("JEEBPLAY done: %.0f s game time, %d stills, %d films, %d stuck, %d hits taken, %d deaths, %d swings, %d rocks, %d attempts, kill time %.0f s, %d potions"), R.Clock, R.StillN, R.Filmed.Num(), R.Stucks, R.HitsTaken, R.Deaths, R.Swings, R.Rocks, R.Attempts, R.KillTime, R.Drinks);
				PC->ConsoleCommand(TEXT("quit"));
				R.Stage = 10;
			}
			break;
		default: break;
		}
	}
}
#endif
