#pragma once

#include "CoreMinimal.h"
#include "SkillComponent.h"

// ===================================================================================================
// Quests are data (2026-11-18): every quest, step and quest giver lives in spreadsheet files in Content/Data/, read once when the
// game starts (like the item tables, JeebItemData.h):
//   Quests.csv         one row per quest: title, giver, what it needs, what is said, the reward
//   QuestsSteps.csv    the steps of each quest, in order: talk, bring, kill, visit
//   QuestsPeople.csv   the people who give quests: name, where they stand, how they look, their greetings
// Each file explains its columns at its top. The SERVER's copy decides everything (what a quest needs, what it gives); players' copies
// only change what their screens show. A row that cannot be read is left out and the reason goes to the log ("Jeebsland quests:").
// The quest state of a character is UQuestComponent (QuestComponent.h); the people are ANpc (role QuestGiver), placed by AQuestPeople.
// ===================================================================================================
namespace JeebQuests
{
	enum class EStep : uint8 { Talk, Bring, Kill, Visit, Tame, Find };   // (Tame, 2026-11-22: ride a wild horse until it calms, Horse.cpp; Find, 2026-12-07: pick up a quest thing lying at a spot)

	struct FNeed
	{
		FName Quest;                              // set: that quest must be finished
		ESkillType Skill = ESkillType::Mining;    // otherwise: this skill at Level
		int32 Level = 1;
	};

	struct FStepDef
	{
		EStep Type = EStep::Talk;
		FName At;                 // the person (talk, bring)
		int32 ItemId = 0;         // bring: the item
		FString Target;           // kill: what (PenKnight); visit: "Ruin" or a place
		bool bRuin = false;       // visit: any forest ruin
		FVector2D Place = FVector2D::ZeroVector;   // visit a place: world cm
		FString Deep;             // (2026-12-07) visit or find a spot in The Deeps: "Room:kind" (CaveSpots.csv; the spot's height counts too)
		FString Prop;             // find: what lies there (a mesh path, drawn on every machine by AQuestPeople)
		float Radius = 1200.f;    // visit, find: cm
		int32 Count = 1;
		FString Mark;             // where the map points while the step isn't ready (see QuestsSteps.csv)
		FString Log;
		TArray<FString> Lines;    // said by At when the step is done (visit: the message on arriving)
		TArray<FString> Waiting;  // bring: said by At when you haven't enough
	};

	struct FQuestDef
	{
		FName Key;
		FString Title, Summary;
		FName Giver;
		TArray<FNeed> Needs;
		TArray<FString> Offer, Reminder, NotYet, Done;
		TArray<TPair<ESkillType, int32>> RewardXP;
		int32 RewardIngots = 0;
		TArray<FInvSlot> RewardItems;
		int32 Points = 0;         // (2026-12-07) quest points for finishing it (Quests.csv Points; the journal adds them up)
		TArray<FStepDef> Steps;
	};

	struct FPersonDef
	{
		FName Key;
		FString Name;
		FVector2D Pos = FVector2D::ZeroVector;    // world cm (before stepping aside from anything standing there)
		float Yaw = 0.f;
		FLinearColor Tunic = FLinearColor(0.4f, 0.3f, 0.2f), Hair = FLinearColor(0.3f, 0.2f, 0.1f);
		int32 Hat = -1;           // the villagers' hats (ANpc::Setup): -1 none, 0 herbalist, 3 cap, 4 baker, 7 cowl, 8 feather
		bool bApron = false;
		float Scale = 1.f;
		TArray<FString> Greeting;
		// (2026-12-07) people outside Oak Hill: Anchor "silver:<plot>" / "steele:<plot>" (in front of that building's door; North along the
		// door's way out, East to its right) or "deep:<Room>:<kind>" (a spot in The Deeps, CaveSpots.csv). Worked out once the world is built
		// (ResolvePeople); bDeep: they stand at Z on the cave's floor, not on the ground above
		FString Anchor; float North = 0.f, East = 0.f; FString FacingS;
		float Z = 0.f; bool bDeep = false, bLate = false;
	};

	const TArray<FQuestDef>& Quests();
	const TArray<FPersonDef>& People();
	const FQuestDef* FindQuest(FName Key);
	const FPersonDef* FindPerson(FName Key);
	FString PersonName(FName Key);
	FString NeedText(const FNeed& N);
	FString RewardText(const FQuestDef& Q);   // "120 Woodcutting XP, 40 ingots, 2 Healing Potion"

	// A mark (QuestsSteps.csv Mark) as a world spot; false if it names nothing known (people are found by the caller)
	bool MarkSpot(const FString& Mark, FVector2D& Out);
	// (2026-12-07) people anchored to Silver Point, Steele Creek or The Deeps: their spots once the world is built (AQuestPeople::BeginPlay,
	// the same on every machine); false if any of them could not be placed
	bool ResolvePeople();
	// A spot of The Deeps by "Room:kind" (CaveSpots.csv room and kind); false if there is none (no Deeps)
	bool DeepSpot(const FString& RoomKind, FVector& Out, float* OutYaw = nullptr);
	// Where a visit or find step is (bDeep: in The Deeps, Z counts), false if nowhere known
	bool PlaceOf(const FStepDef& S, FVector& Out, bool& bDeep);
	// Is Who at a visit or find step's place (in The Deeps within Radius in 3D, so the levels above and below don't count)
	bool AtPlace(const FStepDef& S, const FVector& Who);
	// How close to a quest giver the server lets a request count (cm; players talk from 2.3 m, the rest is lag)
	constexpr float TalkReach = 650.f;
	// An item by its name or key as the CSV files write it ("Healing Potion", "Iron Arrows", "TinOre", or a number); 0 empty, -1 unknown
	int32 ItemFromName(const FString& Name);
}
