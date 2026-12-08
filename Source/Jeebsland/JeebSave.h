#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SkillComponent.h"
#include "JeebSave.generated.h"

class USkillComponent;

// A player's character. Single player: written to Saved/SaveGames/Jeebsland_0.sav. Online: the SERVER writes one file per
// account (Saved/Characters/<name>.sav, see JeebAccounts). See Docs/SaveLoadPlan.md.
// RULES: never reorder JeebItems::EKind / EItemType (item ids are stored as numbers); when the layout of this class changes in a
// way old saves cannot be read, bump CurrentVersion and add a step to UJeebSave::Migrate. (Adding a new UPROPERTY is fine:
// old saves simply don't have it and it keeps its default.)
UCLASS()
class UJeebSave : public USaveGame
{
	GENERATED_BODY()

public:
	// 12 (2026-11-05): an empty shoulder slot gets tin shoulders once, a worn cape goes to the pack (Migrate). ApplyTo reads 11 and 12.
	static constexpr int32 CurrentVersion = 12;   // 11: the six tiers, when every save was reset (2026-11-04). 12: see Migrate
	static const FString SlotName;

	// 0 = "not in the file". (Unreal leaves out a value that equals its default, so while the default was CurrentVersion no
	// file ever stored it and every old save read as current. Since 2026-10-30 Capture always writes it; see Migrate.)
	UPROPERTY() int32 SaveVersion = 0;

	// The player (everything USkillComponent holds)
	UPROPERTY() TArray<int32> XP;
	UPROPERTY() TArray<uint8> Known;
	UPROPERTY() int32 Ingots = 0;
	UPROPERTY() TArray<int32> SlotIds;
	UPROPERTY() TArray<int32> SlotCounts;
	UPROPERTY() TArray<int32> BankIds;
	UPROPERTY() TArray<int32> BankCounts;
	// (2026-11-26, Docs/FishingPlan.md) a caught fish keeps its length, tenths of an inch, one per slot (0 = none). Older saves have none: their fish load as
	// plain stacks. No version bump needed: a missing array reads as all zero.
	UPROPERTY() TArray<int32> SlotSizes;
	UPROPERTY() TArray<int32> BankSizes;
	UPROPERTY() TArray<FString> MailDone;   // (2026-11-26) Market mail ids already delivered (JeebMarket::DeliverMail); a new field, no version bump
	UPROPERTY() TArray<int32> Hotbar;
	UPROPERTY() int32 Selected = 0;
	UPROPERTY() TArray<int32> Worn;
	UPROPERTY() int32 RingB = 0;
	UPROPERTY() int32 PotionId = 0;
	UPROPERTY() int32 PotionCount = 0;
	UPROPERTY() TArray<int32> LoreFound;
	UPROPERTY() TArray<uint8> Explored;   // map fog (USkillComponent::Explored)
	UPROPERTY() int64 LastGambleHour = -1;
	// Quests (UQuestComponent, 2026-11-18): one entry per quest started, by its key in Quests.csv. Older saves have none.
	UPROPERTY() TArray<FString> QuestKeys;
	UPROPERTY() TArray<int32> QuestSteps;
	UPROPERTY() TArray<int32> QuestCounts;
	UPROPERTY() TArray<uint8> QuestDone;
	// Region deeds and keepsakes (UDeedsComponent, 2026-12-08): tasks by their Deeds.csv Key; claimed tiers as "OakHill:Easy"; keepsakes by page and item. Older saves have none.
	UPROPERTY() TArray<FString> DeedKeys;
	UPROPERTY() TArray<int32> DeedCounts;
	UPROPERTY() TArray<FString> DeedClaimed;
	UPROPERTY() TArray<FString> KeepSources;
	UPROPERTY() TArray<int32> KeepItems;
	UPROPERTY() TArray<int32> KeepCounts;
	// Towns visited (UTravelComponent, 2026-11-18), by name. Older saves have none: the towns the map fog shows explored count (Restore).
	UPROPERTY() TArray<FString> TownsVisited;
	// The wizard's spell book (2026-11-22, USkillComponent::SpellLevels). Older saves have none: the starter spells are given (ApplyTo).
	UPROPERTY() TArray<uint8> SpellLevels;
	UPROPERTY() TArray<uint8> SpellEquip;
	UPROPERTY() int32 SpellPick = 0;
	// Your own horse (URiderComponent, 2026-11-22): whether you have one, and the stable it waits at
	UPROPERTY() bool bHasHorse = false;
	UPROPERTY() FString HorseStable;

	// Separate packs per class (2026-11-24): the arrays above (SlotIds, Hotbar, Worn, RingB, potion, Selected) are the pack of SavedClass (0 knight,
	// 1 troll, 2 wizard; -1 in an older save = whichever class loads it); Packs holds the other classes' sets. Bank, ingots and skills are shared.
	UPROPERTY() int32 SavedClass = -1;
	UPROPERTY() TArray<FJeebClassPack> Packs;

	// Where the knight stood (online: you log back in where you logged out)
	UPROPERTY() bool bHasPos = false;
	UPROPERTY() FVector Pos = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0.f;

	// Single player: writes the component's state to disk. False if the write failed.
	static bool Save(const USkillComponent* Skills);
	// Single player: reads the save and puts it into the component. False (component untouched) if there is no usable save.
	static bool Restore(USkillComponent* Skills);
	static bool Exists();

	// The building blocks (the server uses these per account). Body: the knight, for its position (may be null).
	static UJeebSave* Capture(const USkillComponent* Skills, const AActor* Body);
	bool ApplyTo(USkillComponent* Skills);   // checked on the way in; false (component untouched) if not written by this version
	// A file of its own: written to a temporary file first and then swapped in, so a crash mid-write can't destroy the save
	static bool WriteFile(UJeebSave* Save, const FString& Path);
	static UJeebSave* ReadFile(const FString& Path);   // null if missing or unreadable

private:
	// Brings an older save up to CurrentVersion (nothing to do yet)
	void Migrate();
	// Is this a real item id in this version of the game?
	static bool ValidId(int32 Id);
};
