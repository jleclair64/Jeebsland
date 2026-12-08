#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkillComponent.h"
#include "Deeds.generated.h"

// ===================================================================================================
// Round 2 of progression (2026-12-08, Docs/Progression.md): combat level, region deeds and keepsakes. All three are data:
//   Deeds.csv          the tasks of every region and tier (Oak Hill, Silver Point, Steele Creek, The Deeps; Easy, Medium, Hard)
//   DeedRewards.csv    what finishing a tier gives: a scholar's candle (XP in a skill of the player's choice), items, ingots
//   CombatLevels.csv   the combat level of every foe and beast, and whether its name tag shows from a distance or only once it is hurt
// The keepsake pages are made from the loot tables already in the game (Foes.csv, Animals.csv) and the quests' reward items (Quests.csv).
//
// ONLINE: the server owns all of it (UDeedsComponent below). The game's servers call the hooks (Note, NoteLoot) where things already
// happen (a rock gives ore, a foe is beaten, a quest person is spoken to, a bar is smelted, something is bought); the server counts, saves
// and replicates the progress to the owning player only. The combat level is the one thing every machine sees (over the head).
// The only request a player's machine sends is ServerClaim (a finished tier's reward, with the skill chosen for the candle's XP).
// ===================================================================================================
namespace JeebDeeds
{
	enum class EKind : uint8 { Gather, Craft, Kill, Visit, Quest, Talk, Level, Combat, Buy, Sell };
	constexpr int32 NumTiers = 3;
	const TCHAR* TierName(int32 Tier);          // "Easy", "Medium", "Hard"
	const TCHAR* KindName(EKind K);

	struct FRegion { FName Key; FString Name; };
	struct FTask
	{
		FName Key;                  // saves remember tasks by it
		int32 Region = 0, Tier = 0;
		EKind Kind = EKind::Gather;
		FString Target;             // what counts (see Deeds.csv); "*" anything of that kind
		int32 Count = 1;
		FString Where;              // gather / craft / kill / buy / sell: only there ("" anywhere); visit: the place itself
		FString Text;               // what the panel says
		ESkillType Skill = ESkillType::Attack;   // level: the skill
	};
	struct FReward
	{
		int32 CandleXP = 0;         // XP for the skill the player picks, as Attack XP (other skills get as much of their own curve)
		TArray<FInvSlot> Items;
		int32 Ingots = 0;
	};

	const TArray<FRegion>& Regions();
	const TArray<FTask>& Tasks();
	const FTask* FindTask(FName Key);
	int32 RegionIndex(FName Key);
	const FReward& Reward(int32 Region, int32 Tier);
	FString RewardText(int32 Region, int32 Tier);           // "a scholar's candle (400 XP), 2 Healing Potion"
	int32 CandleXPFor(int32 Base, ESkillType Skill);         // the candle's XP for that skill (scaled to its XP curve)
	inline int32 TierBit(int32 Region, int32 Tier) { return Region * NumTiers + Tier; }
	// Is P at the place (Deeds.csv Where): "" anywhere; "town:Silver Point" inside that town; "near:Steele Creek:250" within 250 m of its middle;
	// "deeps" inside The Deeps; "room:Lake" inside that room of The Deeps
	bool AtPlace(const FString& Where, const FVector& P);

	// ---- keepsakes: one page per foe or beast with loot, and one for the quests' rewards ----
	enum EPageGroup : uint8 { PG_Foes, PG_Bosses, PG_Beasts, PG_Quests, PG_Num };
	const TCHAR* GroupName(uint8 G);
	struct FKeepPage { FName Source; FString Title; uint8 Group = PG_Foes; TArray<int32> Items; };
	const TArray<FKeepPage>& KeepPages();
	const FKeepPage* FindPage(FName Source);
	int32 KeepTotal();
	extern const FName QuestPage;                            // the quest rewards' page ("Quests")

	// ---- combat level ----
	// From Attack, Defence, Archery and Magic (Tuning.ini [Progression] Combat*): 1 with every one at 1, 29 with every one at 29
	int32 CombatLevelOf(const USkillComponent* Sk);
	struct FFoeLevel { FName Key; FString Name; int32 Level = 1; bool bNear = true; };
	const FFoeLevel* FoeLevel(FName Key);
	const FFoeLevel* FoeLevelByName(const FString& Name);
	// Green below you, yellow about level, red above (Tuning LevelColourBand)
	FLinearColor LevelColour(int32 Theirs, int32 Mine);
	FString WithLevel(const FString& Name, FName Key);       // "Red Hal (level 18)", or the name alone if it has none
}

USTRUCT()
struct FDeedProgress
{
	GENERATED_BODY()
	UPROPERTY() FName Key;
	UPROPERTY() int32 Count = 0;
	bool operator==(const FDeedProgress& O) const { return Key == O.Key && Count == O.Count; }
};

USTRUCT()
struct FKeepsake
{
	GENERATED_BODY()
	UPROPERTY() FName Source;
	UPROPERTY() int32 Item = 0;
	UPROPERTY() int32 Count = 0;
	bool operator==(const FKeepsake& O) const { return Source == O.Source && Item == O.Item && Count == O.Count; }
};

// A character's deeds, keepsakes and combat level. Lives on the knight beside USkillComponent and UQuestComponent, saved with them (JeebSave).
UCLASS()
class UDeedsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDeedsComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(Replicated) uint8 CombatLevel = 1;                       // (everyone: over his head)
	UPROPERTY(ReplicatedUsing = OnRep_Deeds) TArray<FDeedProgress> Progress;   // (the owner only, as all below)
	UPROPERTY(Replicated) uint32 ClaimedMask = 0;                      // bit TierBit(region, tier): that tier's reward was taken
	UPROPERTY(ReplicatedUsing = OnRep_Keep) TArray<FKeepsake> Keepsakes;

	// ---- the server's hooks (anything else: nothing happens). By: the player, or an arrow (its shooter counts) ----
	static void Note(AActor* By, JeebDeeds::EKind Kind, const TArray<FString>& Tags, int32 N = 1);
	static void Note(AActor* By, JeebDeeds::EKind Kind, const FString& Tag, int32 N = 1) { Note(By, Kind, TArray<FString>{ Tag }, N); }
	static void NoteLoot(AActor* By, FName Source, const TArray<FInvSlot>& Items);   // drops rolled for By, or a quest's reward
	static void NoteGather(AActor* By, EItemType Item, int32 N);                     // (the tags of a material: its name and group)

	// ---- questions (every machine that has the state) ----
	int32 CountOf(FName Task) const;
	bool IsDone(const JeebDeeds::FTask& T) const { return CountOf(T.Key) >= T.Count; }
	int32 ShownCount(const JeebDeeds::FTask& T) const;     // (level tasks show the level reached)
	int32 TierDone(int32 Region, int32 Tier, int32& OutOf) const;
	bool TierComplete(int32 Region, int32 Tier) const { int32 Of = 0; return TierDone(Region, Tier, Of) >= Of && Of > 0; }
	bool IsClaimed(int32 Region, int32 Tier) const { return (ClaimedMask >> JeebDeeds::TierBit(Region, Tier)) & 1u; }
	int32 KeepCount(FName Source, int32 Item) const;
	int32 KeepFound() const;
	int32 KeepFoundOn(const JeebDeeds::FKeepPage& P) const;
	int32 CombatLevelNow() const;   // (the replicated one; the server's own count in single player)

	// ---- the reward: the player's machine asks ----
	void AskClaim(int32 Region, int32 Tier, ESkillType Skill);
	UFUNCTION(Server, Reliable) void ServerClaim(uint8 Region, uint8 Tier, uint8 Skill);
	UFUNCTION(Client, Reliable) void ClientTierDone(uint8 Region, uint8 Tier);
	UFUNCTION(Client, Reliable) void ClientKeepsake(FName Source, int32 Item);

	// ---- this machine's screen ----
	FString TitleText, TitleSub; double TitleTime = -100.0;   // "OAK HILL DEEDS: EASY" / "COMPLETE"
	int32 ToastItem = 0; FString ToastText; double ToastTime = -100.0;   // "New keepsake"

	// ---- saving (JeebSave) ----
	void Capture(TArray<FString>& OutKeys, TArray<int32>& OutCounts, TArray<FString>& OutClaimed, TArray<FString>& OutKeepSources, TArray<int32>& OutKeepItems, TArray<int32>& OutKeepCounts) const;
	void Restore(const TArray<FString>& Keys, const TArray<int32>& Counts, const TArray<FString>& Claimed, const TArray<FString>& KeepSources, const TArray<int32>& KeepItems, const TArray<int32>& KeepCounts);

private:
	bool HasAuth() const;
	USkillComponent* Skills() const;
	static UDeedsComponent* Of(AActor* By);
	void Add(const JeebDeeds::FTask& T, int32 N, bool bQuiet);
	void TickServer();
	void DoClaim(int32 Region, int32 Tier, int32 Skill);
	UFUNCTION() void OnRep_Deeds();
	UFUNCTION() void OnRep_Keep() {}
	float Clock = 0.f;
	double LastClaim = -10.0;
	double QuietUntil = 0.0;     // (server: tasks found already done just after loading are told as one line)
	int32 QuietCount = 0;
	TArray<FName> SeenDone;      // (this machine: tasks it has already logged as done)
#if !UE_BUILD_SHIPPING
	void TickTest(float Dt);     // -DeedsTest (server) / -DeedsDo (players): Tools/deeds_net.sh
#endif
	friend struct FDeedsTestDriver;
};
