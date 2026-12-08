#pragma once
// Progression (2026-12-07, Docs/Progression.md): what each skill opens up at each level, what it gives at a level, the skills' colours
// and order, the total level, and quest points. Everything is worked out from the data files on whichever machine asks (the same files
// on every machine), so the skills screen's guides, the level-up card and the goals never need anything from the server beyond the
// replicated XP and quest state.
#include "CoreMinimal.h"
#include "SkillComponent.h"

class UQuestComponent;

namespace JeebGuide
{
	enum class EKind : uint8 { Gear, Gather, Make, Spell, Quest, Lock };
	struct FUnlock
	{
		int32 Level = 1;
		EKind Kind = EKind::Gear;
		FString Text;     // "Steel weapons", "Mine Iron Ore and Coal", "Quest: Hearth and Home"
	};
	// Every unlock of a skill, sorted by level (rebuilt on each call from the item, quest and tuning tables; small)
	TArray<FUnlock> Unlocks(ESkillType Skill);
	// The unlocks with From < Level <= To (a level-up from From to To)
	TArray<FUnlock> UnlocksBetween(ESkillType Skill, int32 From, int32 To);
	// The first unlock above Level; false if the skill has none left
	bool NextUnlock(ESkillType Skill, int32 Level, FUnlock& Out);

	// What a skill gives at a level, as label and value ("Climbing stamina", "17.5 s"): the same numbers the hover tips show
	struct FAbility { FString Label, Value; };
	TArray<FAbility> Abilities(ESkillType Skill, int32 Level);

	// The order skills are shown in (fighting first, then gathering and making, then the rest) and each skill's colour
	const TArray<ESkillType>& Order();
	FLinearColor SkillColor(ESkillType Skill);

	int32 TotalLevel(const USkillComponent* S);
	int64 TotalXP(const USkillComponent* S);
	inline int32 MaxTotalLevel() { return JeebNumSkills * USkillComponent::MaxLevel; }

	// Quest points (Content/Data/QuestPoints.csv: Key, Points; a quest not listed there is worth 1)
	int32 QuestPointsOf(FName Quest);
	int32 QuestPoints(const UQuestComponent* Q);   // the points of the quests this character has finished
	int32 QuestPointsMax();                         // every quest in Quests.csv
}
