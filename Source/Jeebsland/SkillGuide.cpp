#include "SkillGuide.h"
#include "Inventory.h"
#include "JeebSpells.h"
#include "JeebTuning.h"
#include "KnightCharacter.h"
#include "Horse.h"
#include "Stealth.h"
#include "QuestData.h"
#include "QuestComponent.h"
#include "FoeData.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace JeebItems;

namespace
{
	FString Secs(float S)
	{
		FString F = FString::Printf(TEXT("%.1f"), S);
		if (F.EndsWith(TEXT(".0"))) F.LeftChopInline(2);
		return F + TEXT(" s");
	}
	FString Pct(float Share) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Share * 100.f)); }
	// "A", "A and B", "A, B and C"
	FString JoinAnd(const TArray<FString>& P)
	{
		if (P.Num() <= 1) return P.Num() ? P[0] : FString();
		FString S;
		for (int32 i = 0; i < P.Num(); ++i) S += (i == 0 ? TEXT("") : (i == P.Num() - 1 ? TEXT(" and ") : TEXT(", "))) + P[i];
		return S;
	}
	// Which gear a skill's level lets you use (CanEquip: weapons by Attack / Archery / Magic, shields and troll or wizard armour by
	// Defence, tools by their gathering skill; Knight's Armor is worn from level 1)
	const TCHAR* GearWhat(ESkillType S)
	{
		switch (S)
		{
		case ESkillType::Attack: return TEXT("melee weapons");
		case ESkillType::Defense: return TEXT("shields and armour");
		case ESkillType::Archery: return TEXT("bows");
		case ESkillType::Magic: return TEXT("wands and staffs");
		case ESkillType::Mining: return TEXT("pickaxes");
		case ESkillType::Woodcutting: return TEXT("axes");
		case ESkillType::Fishing: return TEXT("fishing rods");
		default: return nullptr;
		}
	}
	// Gathering by material group: what each skill gathers (Materials.csv Group), and its verb
	void GatherGroups(ESkillType S, int32& A, int32& B, const TCHAR*& Verb)
	{
		A = B = -1; Verb = TEXT("");
		if (S == ESkillType::Mining) { A = MG_Ore; B = MG_Gem; Verb = TEXT("Mine"); }
		else if (S == ESkillType::Woodcutting) { A = B = MG_Wood; Verb = TEXT("Chop"); }
		else if (S == ESkillType::Fishing) { A = B = MG_Fish; Verb = TEXT("Catch"); }
	}
	// The house containers' loot bands (HouseLoot.cpp AddBox: Tier = Lock < 10 ? 1 : Lock < 20 ? 2 : 3); keep in step with it
	constexpr int32 LockBand2 = 10, LockBand3 = 20;
}

namespace JeebGuide
{
	TArray<FUnlock> Unlocks(ESkillType Skill)
	{
		TArray<FUnlock> U;
		auto Add = [&](int32 Level, EKind Kind, const FString& Text) { FUnlock X; X.Level = FMath::Clamp(Level, 1, USkillComponent::MaxLevel); X.Kind = Kind; X.Text = Text; U.Add(X); };

		// Gear tiers this skill lets you use
		if (const TCHAR* What = GearWhat(Skill))
			for (int32 t = 0; t < NumTiers; ++t)
				if (!TierRow(t).bVaulted) Add(TierRow(t).EquipLevel, EKind::Gear, FString::Printf(TEXT("%s %s"), TierName(t), What));

		// What it gathers, one line per level ("Mine Iron Ore and Coal")
		{
			int32 GA, GB; const TCHAR* Verb;
			GatherGroups(Skill, GA, GB, Verb);
			if (GA >= 0)
			{
				TMap<int32, TArray<FString>> ByLevel;
				for (int32 i = 0; i < Tables().Materials.Num(); ++i)
				{
					const FMaterialRow& R = MaterialRow(static_cast<EItemType>(i));
					if (R.bVaulted || (R.Group != GA && R.Group != GB)) continue;
					ByLevel.FindOrAdd(R.GatherLevel).Add(R.Name);
				}
				for (const TPair<int32, TArray<FString>>& P : ByLevel) Add(P.Key, EKind::Gather, FString::Printf(TEXT("%s %s"), Verb, *JoinAnd(P.Value)));
			}
		}

		// Smithing: gear tiers, bars, arrows and the torch
		if (Skill == ESkillType::Smithing)
		{
			for (int32 t = 0; t < NumTiers; ++t)
				if (!TierRow(t).bVaulted) Add(TierRow(t).SmithLevel, EKind::Make, FString::Printf(TEXT("Smith %s gear"), TierName(t)));
			for (EItemType B : Bars()) Add(MaterialRow(B).SmeltLevel, EKind::Make, FString::Printf(TEXT("Smelt %s"), *MaterialRow(B).Name));
			for (const FArrowRow& A : Tables().Arrows)
				if (!A.bVaulted && A.Level > 0) Add(A.Level, EKind::Make, FString::Printf(TEXT("Make %s"), *A.Name));
			Add(FMath::RoundToInt(JeebTune::V().TorchSmithLevel), EKind::Make, TEXT("Make torches"));
		}

		// Magic: spells (Spells.csv LevelNeeded)
		if (Skill == ESkillType::Magic)
			for (const JeebSpells::FSpell& Sp : JeebSpells::All()) Add(Sp.LevelNeeded, EKind::Spell, FString::Printf(TEXT("Spell: %s"), *Sp.Name));

		// Lockpicking: the loot bands of the houses' locks
		if (Skill == ESkillType::Lockpicking)
		{
			Add(1, EKind::Lock, FString::Printf(TEXT("Pick locks up to your level (below %d: plain loot)"), LockBand2));
			Add(LockBand2, EKind::Lock, FString::Printf(TEXT("Locks of level %d-%d: better loot"), LockBand2, LockBand3 - 1));
			Add(LockBand3, EKind::Lock, FString::Printf(TEXT("Locks of level %d and up: the best loot"), LockBand3));
		}

		// Quests that need this skill (Quests.csv Needs)
		for (const JeebQuests::FQuestDef& Q : JeebQuests::Quests())
			for (const JeebQuests::FNeed& N : Q.Needs)
				if (N.Quest.IsNone() && N.Skill == Skill) Add(N.Level, EKind::Quest, FString::Printf(TEXT("Quest: %s"), *Q.Title));

		U.StableSort([](const FUnlock& A, const FUnlock& B) { return A.Level < B.Level; });
		return U;
	}

	TArray<FUnlock> UnlocksBetween(ESkillType Skill, int32 From, int32 To)
	{
		TArray<FUnlock> U = Unlocks(Skill);
		U.RemoveAll([&](const FUnlock& X) { return X.Level <= From || X.Level > To; });
		return U;
	}

	bool NextUnlock(ESkillType Skill, int32 Level, FUnlock& Out)
	{
		for (const FUnlock& X : Unlocks(Skill)) if (X.Level > Level) { Out = X; return true; }
		return false;
	}

	TArray<FAbility> Abilities(ESkillType Skill, int32 Level)
	{
		TArray<FAbility> A;
		auto Add = [&](const TCHAR* L, const FString& V) { A.Add({ FString(L), V }); };
		const int32 Bonus = FMath::FloorToInt(USkillComponent::PowerLevel(Level) / 5.f);   // (JeebItems::DamageRange: +1 per 5 power levels)
		switch (Skill)
		{
		case ESkillType::Attack: Add(TEXT("Melee damage"), FString::Printf(TEXT("+%d"), Bonus)); break;
		case ESkillType::Defense:
			Add(TEXT("Health"), FString::FromInt(100 + FMath::RoundToInt((USkillComponent::PowerLevel(Level) - 1.f) * 3.f)));
			Add(TEXT("Shield heals"), FString::Printf(TEXT("%.1f a second"), JeebItems::ShieldHeal(Level, 0)));
			break;
		case ESkillType::Archery:
			Add(TEXT("Bow draw"), Secs(AKnightCharacter::BowDrawSeconds(Level)));
			Add(TEXT("Arrow damage"), FString::Printf(TEXT("+%d"), Bonus));
			break;
		case ESkillType::Magic: Add(TEXT("Magic damage"), FString::Printf(TEXT("+%d"), Bonus)); break;
		case ESkillType::Climbing: Add(TEXT("Climbing stamina"), Secs(AKnightCharacter::ClimbSeconds(Level))); break;
		case ESkillType::Swimming:
			Add(TEXT("Swimming stamina"), Secs(AKnightCharacter::SwimSeconds(Level)));
			Add(TEXT("Breath under water"), Secs(AKnightCharacter::BreathSeconds(Level)));
			break;
		case ESkillType::Stamina: Add(TEXT("Troll rush"), Secs(AKnightCharacter::RushSeconds(Level))); break;
		case ESkillType::Agility:
			Add(TEXT("Sprint"), Secs(AKnightCharacter::AgilitySprintSecs(Level)));
			Add(TEXT("Refill"), Secs(AKnightCharacter::AgilityRefillSecs(Level)));
			break;
		case ESkillType::Riding:
			Add(TEXT("Horse speed"), FString::Printf(TEXT("x%.2f"), JeebHorse::SpeedMul(Level)));
			Add(TEXT("Gallop"), Secs(JeebHorse::GallopSecs(Level)));
			break;
		case ESkillType::Stealth:
			Add(TEXT("Noticed crouched at"), Pct(UStealthSense::CrouchShare(Level)));
			Add(TEXT("Straight ahead"), Pct(UStealthSense::ConeShare(Level)));
			break;
		case ESkillType::Lockpicking: Add(TEXT("Picks locks up to"), FString::Printf(TEXT("level %d"), Level)); break;
		case ESkillType::Hunting:
		{
			// the average of HuntDrops.csv's "Deer" table at this level (the same roll a kill makes), worked out once per level
			static TMap<int32, float> Avg;
			float* Have = Avg.Find(Level);
			if (!Have)
			{
				FRandomStream R(4242);
				int32 Sum = 0;
				for (int32 i = 0; i < 400; ++i) Sum += JeebFoes::HuntCount(FName(TEXT("Deer")), Level, R);
				Have = &Avg.Add(Level, Sum / 400.f);
			}
			Add(TEXT("Meat per deer"), FString::Printf(TEXT("%.1f on average"), *Have));
			break;
		}
		default: break;
		}
		return A;
	}

	const TArray<ESkillType>& Order()
	{
		static const TArray<ESkillType> O = { ESkillType::Attack, ESkillType::Defense, ESkillType::Archery, ESkillType::Magic,
			ESkillType::Mining, ESkillType::Woodcutting, ESkillType::Fishing, ESkillType::Smithing,
			ESkillType::Hunting, ESkillType::Lockpicking, ESkillType::Stealth, ESkillType::Climbing,
			ESkillType::Swimming, ESkillType::Agility, ESkillType::Stamina, ESkillType::Riding };
		return O;
	}

	FLinearColor SkillColor(ESkillType Skill)
	{
		switch (Skill)
		{
		case ESkillType::Attack:      return FLinearColor(1.f, 0.45f, 0.32f);
		case ESkillType::Defense:     return FLinearColor(0.5f, 0.72f, 1.f);
		case ESkillType::Archery:     return FLinearColor(0.62f, 0.9f, 0.4f);
		case ESkillType::Magic:       return FLinearColor(0.78f, 0.52f, 1.f);
		case ESkillType::Mining:      return FLinearColor(1.f, 0.66f, 0.3f);
		case ESkillType::Woodcutting: return FLinearColor(0.5f, 0.88f, 0.36f);
		case ESkillType::Fishing:     return FLinearColor(0.36f, 0.78f, 1.f);
		case ESkillType::Smithing:    return FLinearColor(1.f, 0.55f, 0.25f);
		case ESkillType::Hunting:     return FLinearColor(0.9f, 0.72f, 0.45f);
		case ESkillType::Lockpicking: return FLinearColor(1.f, 0.86f, 0.4f);
		case ESkillType::Stealth:     return FLinearColor(0.6f, 0.82f, 0.78f);
		case ESkillType::Climbing:    return FLinearColor(0.72f, 0.95f, 0.3f);
		case ESkillType::Swimming:    return FLinearColor(0.35f, 0.7f, 1.f);
		case ESkillType::Agility:     return FLinearColor(1.f, 0.82f, 0.3f);
		case ESkillType::Stamina:     return FLinearColor(0.7f, 0.95f, 0.45f);
		case ESkillType::Riding:      return FLinearColor(0.95f, 0.75f, 0.5f);
		default:                      return FLinearColor(1.f, 0.85f, 0.4f);
		}
	}

	int32 TotalLevel(const USkillComponent* S)
	{
		int32 T = 0;
		if (S) for (int32 i = 0; i < JeebNumSkills; ++i) T += S->GetLevel(static_cast<ESkillType>(i));
		return T;
	}

	int64 TotalXP(const USkillComponent* S)
	{
		int64 T = 0;
		if (S) for (int32 i = 0; i < JeebNumSkills; ++i) T += S->GetXPTotal(static_cast<ESkillType>(i));
		return T;
	}

	namespace
	{
		const TMap<FName, int32>& PointsTable()
		{
			static TMap<FName, int32> Map;
			static bool bRead = false;
			if (bRead) return Map;
			bRead = true;
			FString Text;
			const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("QuestPoints.csv");
			if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Warning, TEXT("Jeebsland quests: cannot read %s (every quest is worth 1 point)"), *Path); return Map; }
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines);
			for (int32 i = 1; i < Lines.Num(); ++i)   // (line 0: the column names)
			{
				const FString L = Lines[i].TrimStartAndEnd();
				if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
				FString K, V;
				if (!L.Split(TEXT(","), &K, &V)) { UE_LOG(LogTemp, Warning, TEXT("Jeebsland quests: QuestPoints.csv line %d has no comma"), i + 1); continue; }
				V = V.TrimStartAndEnd();
				int32 Comma; if (V.FindChar(TEXT(','), Comma)) V.LeftInline(Comma);
				Map.Add(FName(*K.TrimStartAndEnd()), FMath::Max(0, FCString::Atoi(*V)));
			}
			return Map;
		}
	}

	int32 QuestPointsOf(FName Quest)
	{
		const int32* P = PointsTable().Find(Quest);
		return P ? *P : 1;
	}

	int32 QuestPoints(const UQuestComponent* Q)
	{
		int32 T = 0;
		if (Q) for (const FQuestProgress& P : Q->Quests) if (P.bDone && JeebQuests::FindQuest(P.Key)) T += QuestPointsOf(P.Key);
		return T;
	}

	int32 QuestPointsMax()
	{
		int32 T = 0;
		for (const JeebQuests::FQuestDef& Q : JeebQuests::Quests()) T += QuestPointsOf(Q.Key);
		return T;
	}
}
