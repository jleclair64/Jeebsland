// Region deeds, keepsakes and the combat level (2026-12-08, Docs/Progression.md; Deeds.h). The data files are read once when the game
// starts; the server counts every task from hooks where the game already decides things, and the owner's machine only draws what it is sent.
#include "Deeds.h"
#include "KnightCharacter.h"
#include "KnightPlayerController.h"
#include "SkillComponent.h"
#include "QuestComponent.h"
#include "QuestData.h"
#include "FoeData.h"
#include "Inventory.h"
#include "JeebTuning.h"
#include "FastTravel.h"
#include "DeepCaves.h"
#include "Net/UnrealNetwork.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"

DEFINE_LOG_CATEGORY_STATIC(LogJeebDeeds, Log, All);

using namespace JeebDeeds;

namespace JeebDeeds
{
	const FName QuestPage(TEXT("Quests"));

	namespace
	{
		void Problem(const FString& What) { UE_LOG(LogJeebDeeds, Error, TEXT("Jeebsland deeds: %s"), *What); }

		// One CSV file, the same rules as the quests' and items' tables (QuestData.cpp): a header row naming the columns, rows starting
		// with # are notes, "quoted" cells may hold commas
		struct FSheet
		{
			TMap<FString, int32> Cols;
			TArray<TArray<FString>> Rows;
			bool Load(const TCHAR* Name)
			{
				FString Text;
				const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / Name;
				if (!FFileHelper::LoadFileToString(Text, *Path)) { Problem(FString::Printf(TEXT("cannot read %s"), *Path)); return false; }
				TArray<TArray<FString>> All;
				TArray<FString> Row;
				FString Cell;
				bool bQuoted = false, bStarted = false;
				auto EndCell = [&]() { Row.Add(Cell.TrimStartAndEnd()); Cell.Reset(); bStarted = false; };
				auto EndRow = [&]() { EndCell(); if (Row.Num() > 1 || !Row[0].IsEmpty()) All.Add(Row); Row.Reset(); };
				for (int32 i = 0; i < Text.Len(); ++i)
				{
					const TCHAR C = Text[i];
					if (bQuoted)
					{
						if (C == '"') { if (i + 1 < Text.Len() && Text[i + 1] == '"') { Cell.AppendChar('"'); ++i; } else bQuoted = false; }
						else Cell.AppendChar(C);
						continue;
					}
					if (C == '"' && !bStarted) { bQuoted = true; bStarted = true; }
					else if (C == ',') EndCell();
					else if (C == '\n') EndRow();
					else if (C == '\r' || C == 0xFEFF) continue;
					else { Cell.AppendChar(C); if (C != ' ') bStarted = true; }
				}
				if (!Cell.IsEmpty() || Row.Num() > 0) EndRow();
				All.RemoveAll([](const TArray<FString>& R) { return R.Num() > 0 && R[0].StartsWith(TEXT("#")); });
				if (All.Num() == 0) { Problem(FString::Printf(TEXT("%s is empty"), Name)); return false; }
				for (int32 c = 0; c < All[0].Num(); ++c) Cols.Add(All[0][c].ToLower(), c);
				All.RemoveAt(0);
				Rows = MoveTemp(All);
				return true;
			}
			FString S(int32 R, const TCHAR* Col) const
			{
				const int32* C = Cols.Find(FString(Col).ToLower());
				return (C && Rows[R].IsValidIndex(*C)) ? Rows[R][*C] : FString();
			}
			int32 I(int32 R, const TCHAR* Col, int32 Def) const { const FString V = S(R, Col); return V.IsEmpty() ? Def : FMath::RoundToInt(FCString::Atof(*V)); }
		};

		bool SkillFrom(FString Name, ESkillType& Out)
		{
			Name.TrimStartAndEndInline();
			if (Name.Equals(TEXT("Defence"), ESearchCase::IgnoreCase)) Name = TEXT("Defense");
			for (int32 s = 0; s < USkillComponent::NumSkills; ++s)
				if (USkillComponent::SkillName(static_cast<ESkillType>(s)).Equals(Name, ESearchCase::IgnoreCase)) { Out = static_cast<ESkillType>(s); return true; }
			return false;
		}

		int32 TierFrom(const FString& S)
		{
			for (int32 t = 0; t < NumTiers; ++t) if (S.Equals(TierName(t), ESearchCase::IgnoreCase)) return t;
			return S.IsNumeric() ? FCString::Atoi(*S) : -1;
		}

		bool KindFrom(const FString& S, EKind& Out)
		{
			for (uint8 k = 0; k <= uint8(EKind::Sell); ++k) if (S.Equals(KindName(EKind(k)), ESearchCase::IgnoreCase)) { Out = EKind(k); return true; }
			return false;
		}

		// "Healing Potion x2; Fire Arrows x15" -> items (unknown names are a problem in the log and left out)
		TArray<FInvSlot> ItemsFrom(const FString& S, const FString& Where)
		{
			TArray<FInvSlot> Out;
			TArray<FString> Parts;
			S.ParseIntoArray(Parts, TEXT(";"), true);
			for (FString P : Parts)
			{
				P.TrimStartAndEndInline();
				if (P.IsEmpty()) continue;
				int32 N = 1;
				int32 X = INDEX_NONE;
				if (P.FindLastChar(' ', X) && X + 1 < P.Len() && (P[X + 1] == 'x' || P[X + 1] == 'X') && P.Mid(X + 2).IsNumeric())
				{
					N = FMath::Max(1, FCString::Atoi(*P.Mid(X + 2)));
					P = P.Left(X).TrimEnd();
				}
				const int32 Id = JeebQuests::ItemFromName(P);
				if (Id <= 0) { Problem(FString::Printf(TEXT("%s: no item called \"%s\""), *Where, *P)); continue; }
				Out.Add(FInvSlot(Id, N));
			}
			return Out;
		}

		struct FAll
		{
			TArray<FRegion> Regions;
			TArray<FTask> Tasks;
			TMap<int32, FReward> Rewards;   // key TierBit(region, tier)
			TArray<FKeepPage> Pages;
			TArray<FFoeLevel> Levels;
		};

		int32 RegionOf(FAll& A, const FString& Name)
		{
			const FName Key(*Name.Replace(TEXT(" "), TEXT("")));
			for (int32 i = 0; i < A.Regions.Num(); ++i) if (A.Regions[i].Key == Key) return i;
			A.Regions.Add({ Key, Name });
			return A.Regions.Num() - 1;
		}

		bool PlaceKnown(const FString& W)
		{
			const FString L = W.ToLower();
			if (L.IsEmpty() || L == TEXT("deeps")) return true;
			if (L.StartsWith(TEXT("town:"))) return JeebTravel::IndexOf(W.Mid(5).TrimStartAndEnd()) >= 0;
			if (L.StartsWith(TEXT("near:"))) { FString T, M; return W.Mid(5).Split(TEXT(":"), &T, &M, ESearchCase::IgnoreCase, ESearchDir::FromEnd) && JeebTravel::IndexOf(T.TrimStartAndEnd()) >= 0 && M.TrimStartAndEnd().IsNumeric(); }
			if (L.StartsWith(TEXT("room:")))
			{
				const FString R = W.Mid(5).TrimStartAndEnd();
				for (uint8 k = 0; k <= uint8(JeebDeep::ERoom::Crystal2); ++k) if (R.Equals(JeebDeep::RoomName(JeebDeep::ERoom(k)), ESearchCase::IgnoreCase)) return true;
				return false;
			}
			return false;
		}

		void LoadTasks(FAll& A)
		{
			FSheet Sh;
			if (!Sh.Load(TEXT("Deeds.csv"))) return;
			TSet<FName> Seen;
			for (int32 r = 0; r < Sh.Rows.Num(); ++r)
			{
				FTask T;
				T.Key = FName(*Sh.S(r, TEXT("Key")));
				const FString Where = FString::Printf(TEXT("Deeds.csv %s"), *T.Key.ToString());
				if (T.Key.IsNone()) { Problem(FString::Printf(TEXT("Deeds.csv row %d has no Key"), r + 2)); continue; }
				if (Seen.Contains(T.Key)) { Problem(Where + TEXT(": the Key is used twice; the second row is left out")); continue; }
				const FString Region = Sh.S(r, TEXT("Region"));
				if (Region.IsEmpty()) { Problem(Where + TEXT(": no Region")); continue; }
				T.Tier = TierFrom(Sh.S(r, TEXT("Tier")));
				if (T.Tier < 0 || T.Tier >= NumTiers) { Problem(Where + TEXT(": Tier must be Easy, Medium or Hard")); continue; }
				if (!KindFrom(Sh.S(r, TEXT("Kind")), T.Kind)) { Problem(Where + FString::Printf(TEXT(": unknown Kind \"%s\""), *Sh.S(r, TEXT("Kind")))); continue; }
				T.Target = Sh.S(r, TEXT("Target"));
				T.Count = FMath::Max(1, Sh.I(r, TEXT("Count"), 1));
				T.Where = Sh.S(r, TEXT("Where"));
				T.Text = Sh.S(r, TEXT("Text"));
				// checks against the other data files, so a mistyped name shows in the log, not as a task nobody can do
				bool bOk = true;
				switch (T.Kind)
				{
				case EKind::Level: bOk = SkillFrom(T.Target, T.Skill); break;
				case EKind::Quest: bOk = JeebQuests::FindQuest(FName(*T.Target)) != nullptr; break;
				case EKind::Talk: bOk = JeebQuests::FindPerson(FName(*T.Target)) != nullptr; break;
				case EKind::Visit: bOk = !T.Target.IsEmpty() && PlaceKnown(T.Target); break;
				case EKind::Kill:
				{
					bOk = JeebFoes::IsFoeTarget(T.Target) || T.Target.Equals(TEXT("PenKnight"), ESearchCase::IgnoreCase);
					for (const JeebFoes::FAnimalDef& D : JeebFoes::Animals()) if (T.Target.Equals(D.Key.ToString(), ESearchCase::IgnoreCase) || T.Target.Equals(D.Group.ToString(), ESearchCase::IgnoreCase)) bOk = true;
					break;
				}
				default: break;
				}
				if (!bOk) { Problem(Where + FString::Printf(TEXT(": nothing in the game is called \"%s\" for a %s task"), *T.Target, KindName(T.Kind))); continue; }
				if (T.Kind != EKind::Visit && !PlaceKnown(T.Where)) { Problem(Where + FString::Printf(TEXT(": unknown place \"%s\""), *T.Where)); continue; }
				T.Region = RegionOf(A, Region);
				Seen.Add(T.Key);
				A.Tasks.Add(T);
			}
		}

		void LoadRewards(FAll& A)
		{
			FSheet Sh;
			if (!Sh.Load(TEXT("DeedRewards.csv"))) return;
			for (int32 r = 0; r < Sh.Rows.Num(); ++r)
			{
				const FString Region = Sh.S(r, TEXT("Region"));
				const int32 Tier = TierFrom(Sh.S(r, TEXT("Tier")));
				if (Region.IsEmpty() || Tier < 0 || Tier >= NumTiers) { Problem(FString::Printf(TEXT("DeedRewards.csv row %d: needs a Region and a Tier"), r + 2)); continue; }
				FReward Rw;
				Rw.CandleXP = FMath::Max(0, Sh.I(r, TEXT("CandleXP"), 0));
				Rw.Items = ItemsFrom(Sh.S(r, TEXT("Items")), FString::Printf(TEXT("DeedRewards.csv %s %s"), *Region, TierName(Tier)));
				Rw.Ingots = FMath::Max(0, Sh.I(r, TEXT("Ingots"), 0));
				A.Rewards.Add(TierBit(RegionOf(A, Region), Tier), Rw);
			}
		}

		// The keepsake pages: every foe and beast whose loot holds items, and the quests' rewards
		void MakePages(FAll& A)
		{
			auto AddIds = [](TArray<int32>& Out, const TArray<JeebFoes::FLootRoll>& Loot) { for (const JeebFoes::FLootRoll& R : Loot) for (int32 Id : R.Ids) if (Id > 0) Out.AddUnique(Id); };
			for (const JeebFoes::FFoeDef& D : JeebFoes::Foes())
			{
				FKeepPage P; P.Source = D.Key; P.Title = D.Name; P.Group = D.Group == FName(TEXT("Boss")) ? PG_Bosses : PG_Foes;
				AddIds(P.Items, D.Loot);
				if (P.Items.Num() > 0) A.Pages.Add(P);
			}
			for (const JeebFoes::FAnimalDef& D : JeebFoes::Animals())
			{
				FKeepPage P; P.Source = D.Key; P.Title = D.Name; P.Group = PG_Beasts;
				AddIds(P.Items, D.Loot);
				if (D.MeatId > 0) P.Items.AddUnique(D.MeatId);
				if (D.BonesId > 0) P.Items.AddUnique(D.BonesId);
				if (P.Items.Num() > 0) A.Pages.Add(P);
			}
			FKeepPage Q; Q.Source = QuestPage; Q.Title = TEXT("Quest rewards"); Q.Group = PG_Quests;
			for (const JeebQuests::FQuestDef& D : JeebQuests::Quests()) for (const FInvSlot& I : D.RewardItems) if (I.Id > 0) Q.Items.AddUnique(I.Id);
			if (Q.Items.Num() > 0) A.Pages.Add(Q);
			A.Pages.StableSort([](const FKeepPage& X, const FKeepPage& Y) { return X.Group < Y.Group; });
		}

		void LoadLevels(FAll& A)
		{
			FSheet Sh;
			if (!Sh.Load(TEXT("CombatLevels.csv"))) return;
			for (int32 r = 0; r < Sh.Rows.Num(); ++r)
			{
				FFoeLevel L;
				L.Key = FName(*Sh.S(r, TEXT("Key")));
				if (L.Key.IsNone()) continue;
				L.Name = Sh.S(r, TEXT("Name"));
				L.Level = FMath::Max(1, Sh.I(r, TEXT("Level"), 1));
				L.bNear = !Sh.S(r, TEXT("Tag")).Equals(TEXT("hit"), ESearchCase::IgnoreCase);
				A.Levels.Add(L);
			}
		}

		const FAll& Data()
		{
			static FAll A = []()
			{
				FAll D;
				LoadTasks(D);
				LoadRewards(D);
				MakePages(D);
				LoadLevels(D);
				int32 Items = 0; for (const FKeepPage& P : D.Pages) Items += P.Items.Num();
				UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED data: %d regions, %d tasks, %d rewards, %d keepsake pages (%d keepsakes), %d combat levels"), D.Regions.Num(), D.Tasks.Num(), D.Rewards.Num(), D.Pages.Num(), Items, D.Levels.Num());
				return D;
			}();
			return A;
		}
	}

	const TCHAR* TierName(int32 Tier) { static const TCHAR* N[NumTiers] = { TEXT("Easy"), TEXT("Medium"), TEXT("Hard") }; return (Tier >= 0 && Tier < NumTiers) ? N[Tier] : TEXT("?"); }
	const TCHAR* KindName(EKind K)
	{
		static const TCHAR* N[] = { TEXT("gather"), TEXT("craft"), TEXT("kill"), TEXT("visit"), TEXT("quest"), TEXT("talk"), TEXT("level"), TEXT("combat"), TEXT("buy"), TEXT("sell") };
		return uint8(K) < UE_ARRAY_COUNT(N) ? N[uint8(K)] : TEXT("?");
	}
	const TCHAR* GroupName(uint8 G) { static const TCHAR* N[PG_Num] = { TEXT("FOES"), TEXT("BOSSES"), TEXT("BEASTS"), TEXT("QUESTS") }; return G < PG_Num ? N[G] : TEXT(""); }

	const TArray<FRegion>& Regions() { return Data().Regions; }
	const TArray<FTask>& Tasks() { return Data().Tasks; }
	const FTask* FindTask(FName Key) { for (const FTask& T : Tasks()) if (T.Key == Key) return &T; return nullptr; }
	int32 RegionIndex(FName Key) { for (int32 i = 0; i < Regions().Num(); ++i) if (Regions()[i].Key == Key) return i; return INDEX_NONE; }
	const FReward& Reward(int32 Region, int32 Tier) { static const FReward None; const FReward* R = Data().Rewards.Find(TierBit(Region, Tier)); return R ? *R : None; }

	int32 CandleXPFor(int32 Base, ESkillType Skill)
	{
		const double Ref = FMath::Max(1, USkillComponent::MaxXP(ESkillType::Attack));
		return FMath::Max(0, FMath::RoundToInt(double(Base) * USkillComponent::MaxXP(Skill) / Ref));
	}

	FString RewardText(int32 Region, int32 Tier)
	{
		const FReward& R = Reward(Region, Tier);
		TArray<FString> P;
		if (R.CandleXP > 0) P.Add(FString::Printf(TEXT("a scholar's candle (%d XP in a skill you choose)"), R.CandleXP));
		for (const FInvSlot& I : R.Items) P.Add(I.Count > 1 ? FString::Printf(TEXT("%s x%d"), *JeebItems::ItemName(I.Id), I.Count) : JeebItems::ItemName(I.Id));
		if (R.Ingots > 0) P.Add(FString::Printf(TEXT("%d ingots"), R.Ingots));
		return P.Num() ? FString::Join(P, TEXT(", ")) : FString(TEXT("nothing"));
	}

	bool AtPlace(const FString& Where, const FVector& P)
	{
		if (Where.IsEmpty()) return true;
		const FString L = Where.ToLower();
		if (L.StartsWith(TEXT("town:"))) { const int32 T = JeebTravel::IndexOf(Where.Mid(5).TrimStartAndEnd()); return T >= 0 && JeebTravel::TownAt(FVector2D(P)) == T; }
		if (L.StartsWith(TEXT("near:")))
		{
			FString Town, M;
			if (!Where.Mid(5).Split(TEXT(":"), &Town, &M, ESearchCase::IgnoreCase, ESearchDir::FromEnd)) return false;
			const int32 T = JeebTravel::IndexOf(Town.TrimStartAndEnd());
			return T >= 0 && FVector2D::Distance(FVector2D(P), JeebTravel::Centre(T)) < FCString::Atof(*M) * 100.f;
		}
		if (L == TEXT("deeps")) return JeebDeep::Ready() && JeebDeep::InsideAt(P) > 0.5f;
		if (L.StartsWith(TEXT("room:")))
		{
			if (!JeebDeep::Ready()) return false;
			const FString R = Where.Mid(5).TrimStartAndEnd();
			for (const JeebDeep::FRoom& Rm : JeebDeep::Rooms())
				if (R.Equals(JeebDeep::RoomName(Rm.Kind), ESearchCase::IgnoreCase) && Rm.Box.ExpandBy(150.f).IsInside(P)) return true;
			return false;
		}
		return false;
	}

	const TArray<FKeepPage>& KeepPages() { return Data().Pages; }
	const FKeepPage* FindPage(FName Source) { for (const FKeepPage& P : KeepPages()) if (P.Source == Source) return &P; return nullptr; }
	int32 KeepTotal() { static const int32 N = []() { int32 C = 0; for (const FKeepPage& P : KeepPages()) C += P.Items.Num(); return C; }(); return N; }

	int32 CombatLevelOf(const USkillComponent* Sk)
	{
		if (!Sk) return 1;
		const JeebTune::FValues& T = JeebTune::V();
		const int32 A = Sk->GetLevel(ESkillType::Attack), D = Sk->GetLevel(ESkillType::Defense), R = Sk->GetLevel(ESkillType::Archery), M = Sk->GetLevel(ESkillType::Magic);
		const int32 Best = FMath::Max3(A, R, M);
		const float L = T.CombatDefence * D + T.CombatBest * Best + T.CombatOther * (A + R + M - Best);
		return FMath::Clamp(FMath::FloorToInt(L + 0.001f), 1, 99);
	}

	const FFoeLevel* FoeLevel(FName Key) { for (const FFoeLevel& L : Data().Levels) if (L.Key == Key) return &L; return nullptr; }
	const FFoeLevel* FoeLevelByName(const FString& Name)
	{
		for (const FFoeLevel& L : Data().Levels) if (L.Name.Equals(Name, ESearchCase::IgnoreCase)) return &L;
		for (const JeebFoes::FFoeDef& D : JeebFoes::Foes()) if (D.Name.Equals(Name, ESearchCase::IgnoreCase)) return FoeLevel(D.Key);
		return nullptr;
	}

	FLinearColor LevelColour(int32 Theirs, int32 Mine)
	{
		const int32 Band = FMath::Max(1, FMath::RoundToInt(JeebTune::V().LevelColourBand));
		const int32 D = Theirs - Mine;
		if (D <= -Band) return FLinearColor(0.45f, 0.95f, 0.4f);   // green: well below you
		if (D >= Band) return FLinearColor(1.f, 0.36f, 0.3f);      // red: well above you
		return FLinearColor(1.f, 0.86f, 0.3f);                      // yellow: a fair fight
	}

	FString WithLevel(const FString& Name, FName Key)
	{
		const FFoeLevel* L = FoeLevel(Key);
		if (!L) L = FoeLevelByName(Name);
		return L ? FString::Printf(TEXT("%s (level %d)"), *Name, L->Level) : Name;
	}
}

// ===================================================================================================
// The component
// ===================================================================================================
UDeedsComponent::UDeedsComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
}

void UDeedsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDeedsComponent, CombatLevel);   // (every machine: "Name (level N)" over his head)
	DOREPLIFETIME_CONDITION(UDeedsComponent, Progress, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDeedsComponent, ClaimedMask, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDeedsComponent, Keepsakes, COND_OwnerOnly);
}

void UDeedsComponent::BeginPlay()
{
	Super::BeginPlay();
	(void)Data();   // (read the files now, not mid-fight)
	bool bTick = HasAuth();
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("DeedsDo"))) bTick = true;
#endif
	SetComponentTickEnabled(bTick);
	QuietUntil = FPlatformTime::Seconds() + 20.0;
}

bool UDeedsComponent::HasAuth() const { const AActor* O = GetOwner(); return O && O->HasAuthority(); }
USkillComponent* UDeedsComponent::Skills() const { return GetOwner() ? GetOwner()->FindComponentByClass<USkillComponent>() : nullptr; }

namespace
{
	// The server is talking to a player on another machine (else: single player or the host's own knight, drawn here)
	bool RemoteOwned(const UActorComponent* C)
	{
		const APawn* P = C ? Cast<APawn>(C->GetOwner()) : nullptr;
		return P && P->HasAuthority() && P->GetNetMode() != NM_Standalone && !P->IsLocallyControlled();
	}
	bool DrawsHere(const UActorComponent* C) { return C && C->GetOwner() && C->GetOwner()->GetNetMode() != NM_DedicatedServer; }
	const FColor DeedGold(255, 215, 120);
}

UDeedsComponent* UDeedsComponent::Of(AActor* By)
{
	if (By && !By->IsA<APawn>()) By = By->GetInstigator() ? (AActor*)By->GetInstigator() : By->GetOwner();   // (an arrow: whoever shot it)
	UDeedsComponent* C = By ? By->FindComponentByClass<UDeedsComponent>() : nullptr;
	return (C && C->HasAuth()) ? C : nullptr;
}

int32 UDeedsComponent::CountOf(FName Task) const
{
	for (const FDeedProgress& P : Progress) if (P.Key == Task) return P.Count;
	return 0;
}

int32 UDeedsComponent::ShownCount(const FTask& T) const
{
	if (IsDone(T)) return T.Count;
	if (T.Kind == EKind::Level) { const USkillComponent* Sk = Skills(); return Sk ? FMath::Min(Sk->GetLevel(T.Skill), T.Count) : 0; }
	if (T.Kind == EKind::Combat) return FMath::Min(CombatLevelNow(), T.Count);
	return FMath::Min(CountOf(T.Key), T.Count);
}

int32 UDeedsComponent::CombatLevelNow() const
{
	return FMath::Max<int32>(1, CombatLevel);
}

int32 UDeedsComponent::TierDone(int32 Region, int32 Tier, int32& OutOf) const
{
	int32 Done = 0; OutOf = 0;
	for (const FTask& T : Tasks())
		if (T.Region == Region && T.Tier == Tier) { ++OutOf; if (IsDone(T)) ++Done; }
	return Done;
}

int32 UDeedsComponent::KeepCount(FName Source, int32 Item) const
{
	for (const FKeepsake& K : Keepsakes) if (K.Source == Source && K.Item == Item) return K.Count;
	return 0;
}

int32 UDeedsComponent::KeepFoundOn(const FKeepPage& P) const
{
	int32 N = 0;
	for (int32 Id : P.Items) if (KeepCount(P.Source, Id) > 0) ++N;
	return N;
}

int32 UDeedsComponent::KeepFound() const
{
	int32 N = 0;
	for (const FKeepPage& P : KeepPages()) N += KeepFoundOn(P);
	return N;
}

// ---------------------------------------------------------------------------------------------------
// Counting (server)
// ---------------------------------------------------------------------------------------------------
void UDeedsComponent::Add(const FTask& T, int32 N, bool bQuiet)
{
	FDeedProgress* P = Progress.FindByPredicate([&](const FDeedProgress& X) { return X.Key == T.Key; });
	if (!P) { FDeedProgress NewP; NewP.Key = T.Key; Progress.Add(NewP); P = &Progress.Last(); }
	const int32 Was = P->Count;
	P->Count = FMath::Clamp(Was + N, 0, T.Count);
	if (P->Count == Was || P->Count < T.Count) return;
	const FRegion& R = Regions()[T.Region];
	UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: done %s (%s, %s)%s"), *GetOwner()->GetName(), *T.Key.ToString(), *R.Name, TierName(T.Tier), bQuiet ? TEXT(" (already earned)") : TEXT(""));
	USkillComponent* Sk = Skills();
	if (bQuiet) { ++QuietCount; }
	else if (Sk) Sk->Say(5.f, DeedGold, FString::Printf(TEXT("Deed done: %s  (%s, %s)"), *T.Text, *R.Name, TierName(T.Tier)));
	if (TierComplete(T.Region, T.Tier) && !IsClaimed(T.Region, T.Tier))
	{
		UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: tier complete %s %s"), *GetOwner()->GetName(), *R.Name, TierName(T.Tier));
		if (bQuiet) return;
		if (Sk) Sk->Say(7.f, FColor(255, 200, 80), FString::Printf(TEXT("Every %s deed of %s is done!  Claim your reward in the journal (J), DEEDS."), TierName(T.Tier), *R.Name));
		if (RemoteOwned(this)) ClientTierDone(uint8(T.Region), uint8(T.Tier));
		else if (DrawsHere(this)) ClientTierDone_Implementation(uint8(T.Region), uint8(T.Tier));
	}
}

void UDeedsComponent::Note(AActor* By, EKind Kind, const TArray<FString>& Tags, int32 N)
{
	UDeedsComponent* C = Of(By);
	if (!C || N <= 0) return;
	if (const AKnightCharacter* K = Cast<AKnightCharacter>(C->GetOwner())) if (K->GetHealth() <= 0.f && Kind != EKind::Kill) return;
	const FVector At = C->GetOwner()->GetActorLocation();
	for (const FTask& T : Tasks())
	{
		if (T.Kind != Kind || C->IsDone(T)) continue;
		bool bMatch = T.Target == TEXT("*");
		for (const FString& Tag : Tags) if (!bMatch && !Tag.IsEmpty() && T.Target.Equals(Tag, ESearchCase::IgnoreCase)) bMatch = true;
		if (!bMatch || !AtPlace(T.Where, At)) continue;
		C->Add(T, N, false);
		UE_LOG(LogJeebDeeds, Verbose, TEXT("JEEBDEED %s: %s %s +%d -> %d/%d"), *C->GetOwner()->GetName(), KindName(Kind), *T.Key.ToString(), N, C->CountOf(T.Key), T.Count);
	}
}

void UDeedsComponent::NoteGather(AActor* By, EItemType Item, int32 N)
{
	if (!Of(By)) return;
	static const TCHAR* Groups[] = { TEXT("ore"), TEXT("gem"), TEXT("wood"), TEXT("fish"), TEXT("animal"), TEXT("bar") };
	const JeebItems::FMaterialRow& M = JeebItems::MaterialRow(Item);
	TArray<FString> Tags = { M.Name };
	if (M.Group >= 0 && M.Group < int32(UE_ARRAY_COUNT(Groups))) Tags.Add(Groups[M.Group]);
	if (M.Group == JeebItems::MG_Gem) Tags.Add(TEXT("ore"));   // (a gem comes out of an ore rock: the quarry's "5 ore" counts it)
	Note(By, EKind::Gather, Tags, N);
}

void UDeedsComponent::NoteLoot(AActor* By, FName Source, const TArray<FInvSlot>& Items)
{
	UDeedsComponent* C = Of(By);
	const FKeepPage* Page = FindPage(Source);
	if (!C || !Page) return;
	for (const FInvSlot& I : Items)
	{
		if (I.Id <= 0 || I.Count <= 0 || !Page->Items.Contains(I.Id)) continue;
		FKeepsake* K = C->Keepsakes.FindByPredicate([&](const FKeepsake& X) { return X.Source == Source && X.Item == I.Id; });
		if (K) { K->Count += I.Count; continue; }
		FKeepsake NewK; NewK.Source = Source; NewK.Item = I.Id; NewK.Count = I.Count;
		C->Keepsakes.Add(NewK);
		const int32 Found = C->KeepFound();
		UE_LOG(LogJeebDeeds, Log, TEXT("JEEBKEEP %s: new keepsake %s from %s (%d of %d)"), *C->GetOwner()->GetName(), *JeebItems::ItemName(I.Id), *Page->Title, Found, KeepTotal());
		if (USkillComponent* Sk = C->Skills()) Sk->Say(5.f, FColor(190, 225, 255), FString::Printf(TEXT("New keepsake: %s  (%s)   %d of %d found"), *JeebItems::ItemName(I.Id), *Page->Title, Found, KeepTotal()));
		if (RemoteOwned(C)) C->ClientKeepsake(Source, I.Id);
		else if (DrawsHere(C)) C->ClientKeepsake_Implementation(Source, I.Id);
	}
}

// Visits, levels, the combat level and finished quests are states: checked twice a second (they also count what was done before deeds existed)
void UDeedsComponent::TickServer()
{
	USkillComponent* Sk = Skills();
	AActor* Me = GetOwner();
	if (!Sk || !Me) return;
	CombatLevel = uint8(FMath::Clamp(CombatLevelOf(Sk), 1, 255));
	const UQuestComponent* Qc = Me->FindComponentByClass<UQuestComponent>();
	const FVector At = Me->GetActorLocation();
	const double Now = FPlatformTime::Seconds();
	const bool bQuiet = Now < QuietUntil;
	for (const FTask& T : Tasks())
	{
		if (IsDone(T)) continue;
		bool bMet = false;
		switch (T.Kind)
		{
		case EKind::Visit: bMet = AtPlace(T.Target, At); break;
		case EKind::Level: bMet = Sk->GetLevel(T.Skill) >= T.Count; break;
		case EKind::Combat: bMet = CombatLevel >= T.Count; break;
		case EKind::Quest: { const FQuestProgress* P = Qc ? Qc->Find(FName(*T.Target)) : nullptr; bMet = P && P->bDone; break; }
		default: break;
		}
		if (bMet) Add(T, T.Count, bQuiet);
	}
	if (!bQuiet && QuietCount > 0)
	{
		Sk->Say(7.f, DeedGold, FString::Printf(TEXT("Deeds: %d task%s already done by what you had achieved. See the journal (J), DEEDS."), QuietCount, QuietCount == 1 ? TEXT(" was") : TEXT("s were")));
		UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: %d tasks found done on loading"), *Me->GetName(), QuietCount);
		QuietCount = 0;
	}
}

void UDeedsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (HasAuth())
	{
		Clock += DeltaTime;
		if (Clock >= 0.5f) { Clock = 0.f; TickServer(); }
	}
#if !UE_BUILD_SHIPPING
	TickTest(DeltaTime);
#endif
}

// ---------------------------------------------------------------------------------------------------
// The reward
// ---------------------------------------------------------------------------------------------------
void UDeedsComponent::AskClaim(int32 Region, int32 Tier, ESkillType Skill)
{
	if (!TierComplete(Region, Tier) || IsClaimed(Region, Tier)) return;
	if (HasAuth()) DoClaim(Region, Tier, int32(Skill));
	else ServerClaim(uint8(Region), uint8(Tier), uint8(Skill));
}

void UDeedsComponent::ServerClaim_Implementation(uint8 Region, uint8 Tier, uint8 Skill)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastClaim < 0.3) return;   // (one click; nobody claims faster than this)
	LastClaim = Now;
	DoClaim(Region, Tier, Skill);
}

void UDeedsComponent::DoClaim(int32 Region, int32 Tier, int32 Skill)
{
	USkillComponent* Sk = Skills();
	if (!HasAuth() || !Sk) return;
	const FString Who = GetOwner()->GetName();
	if (!Regions().IsValidIndex(Region) || Tier < 0 || Tier >= NumTiers) return;
	const FRegion& R = Regions()[Region];
	if (!TierComplete(Region, Tier)) { UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: claim %s %s refused: not every task is done"), *Who, *R.Name, TierName(Tier)); return; }
	if (IsClaimed(Region, Tier)) { UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: claim %s %s refused: already claimed"), *Who, *R.Name, TierName(Tier)); return; }
	const FReward& Rw = Reward(Region, Tier);
	const ESkillType S = static_cast<ESkillType>(FMath::Clamp(Skill, 0, USkillComponent::NumSkills - 1));
	if (Rw.CandleXP > 0 && (Skill < 0 || Skill >= USkillComponent::NumSkills || !Sk->IsKnown(S) || Sk->GetLevel(S) >= USkillComponent::MaxLevel))
	{
		Sk->Say(4.f, FColor::Orange, TEXT("Choose a skill you have discovered that is not yet at the top level."));
		UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: claim %s %s refused: skill %d"), *Who, *R.Name, TierName(Tier), Skill);
		return;
	}
	TArray<FInvSlot> Try = Sk->Slots;   // (all the items together, as the quests' rewards: two potions and a ring need two free slots)
	for (const FInvSlot& I : Rw.Items) if (USkillComponent::PutIntoArr(Try, I.Id, I.Count) > 0) { Sk->Say(4.f, FColor::Orange, TEXT("Make room in your pack for your reward first.")); return; }
	ClaimedMask |= (1u << TierBit(Region, Tier));
	const int32 XP = Rw.CandleXP > 0 ? CandleXPFor(Rw.CandleXP, S) : 0;
	if (XP > 0) Sk->AddXP(S, XP);
	for (const FInvSlot& I : Rw.Items) Sk->AddInvItem(I.Id, I.Count);
	if (Rw.Ingots > 0) Sk->AddIngots(Rw.Ingots);
	TArray<FString> Got;
	if (XP > 0) Got.Add(FString::Printf(TEXT("%d %s XP"), XP, *USkillComponent::SkillName(S)));
	for (const FInvSlot& I : Rw.Items) Got.Add(I.Count > 1 ? FString::Printf(TEXT("%d %s"), I.Count, *JeebItems::ItemName(I.Id)) : JeebItems::ItemName(I.Id));
	if (Rw.Ingots > 0) Got.Add(FString::Printf(TEXT("%d ingots"), Rw.Ingots));
	Sk->Say(6.f, FColor(255, 215, 90), FString::Printf(TEXT("%s deeds, %s: reward claimed!  %s."), *R.Name, TierName(Tier), *FString::Join(Got, TEXT(", "))));
	UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED %s: claimed %s %s: %s"), *Who, *R.Name, TierName(Tier), *FString::Join(Got, TEXT(", ")));
}

void UDeedsComponent::ClientTierDone_Implementation(uint8 Region, uint8 Tier)
{
	if (!Regions().IsValidIndex(Region)) return;
	TitleText = FString::Printf(TEXT("%s DEEDS: %s"), *Regions()[Region].Name.ToUpper(), *FString(TierName(Tier)).ToUpper());
	TitleSub = TEXT("Every task done. Claim your reward in the journal (J), DEEDS.");
	TitleTime = FPlatformTime::Seconds();
	UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEEDTIER this machine shows %s"), *TitleText);
}

void UDeedsComponent::ClientKeepsake_Implementation(FName Source, int32 Item)
{
	const FKeepPage* P = FindPage(Source);
	ToastItem = Item;
	ToastText = P ? P->Title : Source.ToString();
	ToastTime = FPlatformTime::Seconds();
	UE_LOG(LogJeebDeeds, Log, TEXT("JEEBKEEPSHOW new keepsake on this machine: %s (%s)"), *JeebItems::ItemName(Item), *ToastText);
}

void UDeedsComponent::OnRep_Deeds()
{
	for (const FDeedProgress& P : Progress)
	{
		const FTask* T = FindTask(P.Key);
		if (!T || P.Count < T->Count || SeenDone.Contains(P.Key)) continue;
		SeenDone.Add(P.Key);
		UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEEDCL this machine sees %s done (%d/%d)"), *P.Key.ToString(), P.Count, T->Count);
	}
}

// ---------------------------------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------------------------------
void UDeedsComponent::Capture(TArray<FString>& OutKeys, TArray<int32>& OutCounts, TArray<FString>& OutClaimed, TArray<FString>& OutKeepSources, TArray<int32>& OutKeepItems, TArray<int32>& OutKeepCounts) const
{
	for (const FDeedProgress& P : Progress) { OutKeys.Add(P.Key.ToString()); OutCounts.Add(P.Count); }
	for (int32 r = 0; r < Regions().Num(); ++r)
		for (int32 t = 0; t < NumTiers; ++t)
			if (IsClaimed(r, t)) OutClaimed.Add(FString::Printf(TEXT("%s:%s"), *Regions()[r].Key.ToString(), TierName(t)));
	for (const FKeepsake& K : Keepsakes) { OutKeepSources.Add(K.Source.ToString()); OutKeepItems.Add(K.Item); OutKeepCounts.Add(K.Count); }
}

void UDeedsComponent::Restore(const TArray<FString>& Keys, const TArray<int32>& Counts, const TArray<FString>& Claimed, const TArray<FString>& KeepSources, const TArray<int32>& KeepItems, const TArray<int32>& KeepCounts)
{
	if (!HasAuth()) return;
	Progress.Reset(); ClaimedMask = 0; Keepsakes.Reset();
	for (int32 i = 0; i < Keys.Num(); ++i)
	{
		const FTask* T = FindTask(FName(*Keys[i]));
		if (!T) { UE_LOG(LogJeebDeeds, Warning, TEXT("JEEBDEED a saved task \"%s\" is no longer in Deeds.csv; left out"), *Keys[i]); continue; }
		FDeedProgress P; P.Key = T->Key; P.Count = FMath::Clamp(Counts.IsValidIndex(i) ? Counts[i] : 0, 0, T->Count);
		if (P.Count > 0 && CountOf(P.Key) == 0) Progress.Add(P);
	}
	for (const FString& C : Claimed)
	{
		FString Rg, Tr;
		if (!C.Split(TEXT(":"), &Rg, &Tr)) continue;
		const int32 R = RegionIndex(FName(*Rg));
		const int32 T = TierFrom(Tr);
		if (R >= 0 && T >= 0 && T < NumTiers) ClaimedMask |= (1u << TierBit(R, T));
	}
	for (int32 i = 0; i < KeepSources.Num(); ++i)
	{
		const FName S(*KeepSources[i]);
		const FKeepPage* P = FindPage(S);
		const int32 Id = KeepItems.IsValidIndex(i) ? KeepItems[i] : 0;
		if (!P || !P->Items.Contains(Id) || KeepCount(S, Id) > 0) continue;
		FKeepsake K; K.Source = S; K.Item = Id; K.Count = FMath::Max(1, KeepCounts.IsValidIndex(i) ? KeepCounts[i] : 1);
		Keepsakes.Add(K);
	}
	QuietUntil = FPlatformTime::Seconds() + 20.0;
	UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEED restored %d tasks under way or done, claimed mask %u, %d keepsakes"), Progress.Num(), ClaimedMask, Keepsakes.Num());
}

// ---------------------------------------------------------------------------------------------------
// Online test (not in Shipping): Tools/deeds_net.sh. Server -DeedsTest, players -DeedsDo, accounts dla and dlb.
// The server raises dla's combat skills (dlb's machine must draw "dla (level N)" over him: JEEBTAG, KnightHUDDeeds.cpp), counts Oak Hill's
// easy tasks for dla through the same hooks the game calls, waits for dla's machine to claim the reward through ServerClaim, checks a
// refused claim for dlb, and gives dla a keepsake. Lines JEEBDEEDTEST PASS/FAIL.
// ---------------------------------------------------------------------------------------------------
#if !UE_BUILD_SHIPPING
namespace
{
	int32 DPass = 0, DFail = 0;
	void DCheck(bool bOk, const FString& What) { UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEEDTEST %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); (bOk ? DPass : DFail)++; }
	AKnightCharacter* DByKey(UWorld* W, const TCHAR* Key)
	{
		for (TActorIterator<AKnightCharacter> It(W); It; ++It)
			if (const AKnightPlayerController* PC = Cast<AKnightPlayerController>(It->GetController())) if (PC->bLoggedIn && PC->AccountKey == Key) return *It;
		return nullptr;
	}
}

void UDeedsComponent::TickTest(float Dt)
{
	static const bool bServer = FParse::Param(FCommandLine::Get(), TEXT("DeedsTest"));
	static const bool bPlayer = FParse::Param(FCommandLine::Get(), TEXT("DeedsDo"));
	// A player's machine: claim Oak Hill's easy reward (Defence for the candle: a new account has not discovered Mining) once it is complete, as a click on CLAIM would
	if (bPlayer && !HasAuth())
	{
		const APawn* P = Cast<APawn>(GetOwner());
		static double Asked = 0.0;
		if (P && P->IsLocallyControlled() && TierComplete(0, 0) && !IsClaimed(0, 0) && FPlatformTime::Seconds() - Asked > 5.0)
		{
			Asked = FPlatformTime::Seconds();
			UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEEDTEST player asks to claim Oak Hill Easy (Defence)"));
			AskClaim(0, 0, ESkillType::Defense);
		}
		return;
	}
	if (!bServer || !HasAuth() || GetNetMode() == NM_Standalone) return;
	static uint64 LastFrame = 0;   // (one step a frame, whichever component ticks first)
	if (GFrameCounter == LastFrame) return;
	LastFrame = GFrameCounter;
	static int32 Stage = 0; static float T = 0.f, StageT = 0.f;
	static int32 CandleBefore = 0, PotionsBefore = 0;
	T += Dt; StageT += Dt;
	if (Stage >= 9999) return;
	auto Next = [&]() { ++Stage; StageT = 0.f; };
	auto Done = [&]() { UE_LOG(LogJeebDeeds, Log, TEXT("JEEBDEEDTEST DONE: %d passed, %d failed"), DPass, DFail); Stage = 9999; };
	UWorld* W = GetWorld();
	AKnightCharacter* A = DByKey(W, TEXT("dla"));
	AKnightCharacter* B = DByKey(W, TEXT("dlb"));
	if (!A || !B) { if (T > 900.f) { DCheck(false, TEXT("both players logged in")); Done(); } return; }
	USkillComponent* SA = A->GetSkills();
	UDeedsComponent* DA = A->FindComponentByClass<UDeedsComponent>();
	UDeedsComponent* DB = B->FindComponentByClass<UDeedsComponent>();
	if (!SA || !DA || !DB) return;
	const int32 HealId = JeebQuests::ItemFromName(TEXT("Healing Potion"));
	switch (Stage)
	{
	case 0:
	{
		static float LiveT = 0.f;   // (both machines built and talking smoothly for 8 s: ReviewLessons, level-ups seen by everyone)
		auto Live = [](AKnightCharacter* K) { const APlayerController* PC = Cast<APlayerController>(K->GetController()); const UNetConnection* C = PC ? PC->GetNetConnection() : nullptr; return C && FPlatformTime::Seconds() - C->LastReceiveRealtime < 0.25; };
		LiveT = (Live(A) && Live(B)) ? LiveT + Dt : 0.f;
		if (LiveT < 8.f) { if (T > 900.f) { DCheck(false, TEXT("both players' machines running smoothly")); Done(); } return; }
		const FVector At = A->GetActorLocation();
		const FVector Fw = A->GetActorForwardVector().GetSafeNormal2D();
		B->TeleportTo(At + Fw * 500.f + FVector(0.f, 0.f, 30.f), (-Fw).Rotation(), false, true);
		if (APlayerController* C = Cast<APlayerController>(B->GetController())) { C->SetControlRotation(FRotator(-8.f, (-Fw).Rotation().Yaw, 0.f)); C->ClientSetRotation(FRotator(-8.f, (-Fw).Rotation().Yaw, 0.f)); }
		DCheck(true, TEXT("dlb placed 5 m in front of dla, facing him"));
		Next(); return;
	}
	case 1:
		if (StageT < 4.f) return;
		SA->AddXP(ESkillType::Attack, FMath::Max(0, USkillComponent::XPForLevel(ESkillType::Attack, 20) - SA->GetXPTotal(ESkillType::Attack)));
		SA->AddXP(ESkillType::Defense, FMath::Max(0, USkillComponent::XPForLevel(ESkillType::Defense, 15) - SA->GetXPTotal(ESkillType::Defense)));
		Next(); return;
	case 2:
		if (StageT < 1.5f) return;
		DCheck(DA->CombatLevel == CombatLevelOf(SA) && DA->CombatLevel >= 15, FString::Printf(TEXT("dla's combat level on the server: %d (Attack %d, Defence %d, Archery %d, Magic %d)"), DA->CombatLevel,
			SA->GetLevel(ESkillType::Attack), SA->GetLevel(ESkillType::Defense), SA->GetLevel(ESkillType::Archery), SA->GetLevel(ESkillType::Magic)));
		Next(); return;
	case 3:
		if (StageT < 8.f) return;   // (dlb's machine draws the tag meanwhile)
		// Oak Hill, Easy, through the game's own hooks: a word with Marta, logs, tin, perch, the pen knight, and Kindling finished
		CandleBefore = SA->GetXPTotal(ESkillType::Defense);
		PotionsBefore = SA->CountItem(HealId);
		Note(A, EKind::Talk, TEXT("Marta"));
		NoteGather(A, EItemType::Logs, 10);
		NoteGather(A, EItemType::TinOre, 2);
		DCheck(DA->CountOf(TEXT("OH_E_Tin")) == 2 && DA->IsDone(*FindTask(TEXT("OH_E_Logs"))), FString::Printf(TEXT("counting: tin %d/5, logs %d/10"), DA->CountOf(TEXT("OH_E_Tin")), DA->CountOf(TEXT("OH_E_Logs"))));
		NoteGather(A, EItemType::TinOre, 3);
		NoteGather(A, EItemType::Perch, 3);
		NoteGather(A, EItemType::Logs, 1);   // (past done: nothing)
		UQuestComponent::OnFoeBeaten(A, TEXT("PenKnight"));
		if (UQuestComponent* Q = A->GetQuests()) { FQuestProgress P; P.Key = TEXT("Kindling"); P.Step = 1; P.bDone = true; Q->Quests.Add(P); }
		Next(); return;
	case 4:
		if (StageT < 1.5f) return;
		{
			int32 Of = 0; const int32 D = DA->TierDone(0, 0, Of);
			DCheck(D == Of && Of == 6, FString::Printf(TEXT("Oak Hill Easy complete on the server: %d of %d"), D, Of));
			DCheck(!DB->TierComplete(0, 0), TEXT("dlb's deeds untouched"));
			DB->DoClaim(0, 0, int32(ESkillType::Defense));
			DCheck(!DB->IsClaimed(0, 0), TEXT("a claim for an unfinished tier is refused"));
		}
		Next(); return;
	case 5:
		if (!DA->IsClaimed(0, 0)) { if (StageT > 40.f) { DCheck(false, TEXT("dla's machine claimed the reward through ServerClaim")); Next(); } return; }
		{
			const int32 Gain = SA->GetXPTotal(ESkillType::Defense) - CandleBefore;
			DCheck(true, TEXT("dla's machine claimed the reward through ServerClaim"));
			DCheck(Gain == CandleXPFor(Reward(0, 0).CandleXP, ESkillType::Defense), FString::Printf(TEXT("the candle gave %d Defence XP (expected %d)"), Gain, CandleXPFor(Reward(0, 0).CandleXP, ESkillType::Defense)));
			DCheck(SA->CountItem(HealId) == PotionsBefore + 2, FString::Printf(TEXT("healing potions %d -> %d"), PotionsBefore, SA->CountItem(HealId)));
			const int32 Ing = SA->GetIngots();
			DA->DoClaim(0, 0, int32(ESkillType::Defense));
			DCheck(SA->GetIngots() == Ing, TEXT("a second claim is refused"));
		}
		Next(); return;
	case 6:
	{
		const int32 Sword = JeebQuests::ItemFromName(TEXT("Steel Sword"));
		NoteLoot(A, TEXT("RedHal"), { FInvSlot(Sword, 1) });
		NoteLoot(A, TEXT("RedHal"), { FInvSlot(Sword, 1) });
		DCheck(DA->KeepCount(TEXT("RedHal"), Sword) == 2 && DA->KeepFound() == 1, FString::Printf(TEXT("keepsake: Steel Sword from Red Hal x%d, %d of %d found"), DA->KeepCount(TEXT("RedHal"), Sword), DA->KeepFound(), KeepTotal()));
		NoteLoot(A, TEXT("RedHal"), { FInvSlot(HealId + 100000, 1) });   // (not on the page: nothing)
		DCheck(DA->Keepsakes.Num() == 1, TEXT("an item that is not on the page is not recorded"));
		Next(); return;
	}
	case 7:
		if (StageT < 8.f) return;
		Done(); return;
	default: return;
	}
}
#endif
