#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkillComponent.generated.h"

UENUM(BlueprintType)
enum class ESkillType : uint8
{
	Mining,
	Woodcutting,
	Smithing,
	Fishing,
	Attack,
	Defense,
	Archery,
	Magic,
	Lockpicking,
	Climbing,     // (owner 2026-11-12: a skill now, its mechanics later; always add new skills at the end, saves store them by number)
	Swimming,     // (2026-11-13: how long the swimming bar and the breath last, KnightMovementSwim.cpp)
	Stamina,      // (2026-11-22: the troll's rush, how long his rush bar lasts; trained by rushing, KnightCharacterTroll.cpp)
	Riding,       // (2026-11-22: Horse Riding; XP by distance ridden, a little more speed and gallop per level, Horse.cpp)
	Agility,      // (2026-11-23: the knight and wizard running stamina bar: bigger and quicker to refill per level; XP for sprinting, KnightCharacterMovement.cpp)
	Hunting,      // (2026-11-24: XP for bringing down game animals; more meat and bones per kill, Deer.cpp, Content/Data/HuntDrops.csv)
	Stealth       // (2026-11-26: XP for sneaking near animals and bandits unnoticed while crouched; shrinks the crouched detection range, Stealth.cpp)
};

UENUM(BlueprintType)
enum class EItemType : uint8
{
	CopperOre,
	Coal,
	Logs,
	Diamond,
	Bacon,
	PineLogs,
	RedwoodLogs,
	Perch,
	Trout,
		GoldenCarp,
	Hide,
	Bones,
	// (2026-10-30, the tier redo: new ores and gems; always add at the END, saves store these as numbers)
	TinOre,
	IronOre,
	SilverOre,
	GoldOre,
	Onyx,
	Emerald,
	// (2026-11-22, the deer: Docs/DeerPlan.md)
	Venison,
	Antlers,
	// (2026-11-24, more animals: Docs/AnimalsPlan2.md)
	GameMeat,
	EagleFeather,
	// (2026-11-26, the fishing redo: Docs/FishingPlan.md)
	Salmon,
	Bass,
	// (2026-11-27, the metals rework: smelted at the smithy from two ores; smiths make bronze, steel and silver gear from them. Ingots stay the money)
	BronzeBar,
	SteelBar,
	SilverBar,
	// (2026-12-09, frog bait: Docs/FishingPlan.md) caught with E beside the water, hooked by the next cast
	Frog
};

// Sizes of the skill and worn-gear arrays (outside the class so the replication code generator can see them)
constexpr int32 JeebNumSkills = 16;
constexpr int32 JeebNumWornKinds = 25;

// One class's own pack and worn gear (2026-11-24, owner: knight, troll and wizard each keep their own). The class being played lives in the
// component (Slots, Hotbar, Worn ...); the other classes' sets wait in ClassPacks and in the save. Bank, ingots and skills are shared.
USTRUCT()
struct FJeebClassPack
{
	GENERATED_BODY()
	UPROPERTY() bool bUsed = false;   // false: this class has never been played (it gets its starter kit)
	UPROPERTY() TArray<int32> SlotIds;
	UPROPERTY() TArray<int32> SlotCounts;
	UPROPERTY() TArray<int32> SlotSizes;   // (2026-11-26) fish lengths, tenths of an inch, one per slot; older saves have none
	UPROPERTY() TArray<int32> Hotbar;
	UPROPERTY() int32 Selected = 0;
	UPROPERTY() TArray<int32> Worn;
	UPROPERTY() int32 RingB = 0;
	UPROPERTY() int32 PotionId = 0;
	UPROPERTY() int32 PotionCount = 0;
};

// One inventory slot: what is in it (see Inventory.h for ids), how many, and (2026-11-26, Docs/FishingPlan.md) a size.
// Size: a caught trout, salmon or bass keeps its length, in TENTHS of an inch (0 = none: every other item, and fish caught before sizes). A sized fish
// never stacks (its own slot, Count 1); an unsized one stacks as before. It travels with the fish through the pack, the bank, drops, sacks and saves.
USTRUCT()
struct FInvSlot
{
	GENERATED_BODY()
	FInvSlot() {}
	FInvSlot(int32 InId, int32 InCount, int32 InSize = 0) : Id(InId), Count(InCount), Size(InSize) {}
	UPROPERTY() int32 Id = 0;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() int32 Size = 0;
	bool operator==(const FInvSlot& O) const { return Id == O.Id && Count == O.Count && Size == O.Size; }
	bool IsSized() const { return Id != 0 && Size > 0; }
};

// Tracks skill XP, the inventory and what you wear / hold. Lives on the character.
// ONLINE: the server owns all of it. Only the server changes it (every changing function below does nothing on a client);
// it replicates to the owning player only. Players ask for changes through AKnightCharacter::Inv (a request the server checks).
//
// Levels: level 1 costs a base amount of XP (Mining 20, Woodcutting 40, Smithing 30, Fishing 25) and every level after
// costs 20% more than the one before it.
UCLASS()
class USkillComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkillComponent();

	static constexpr int32 NumSkills = JeebNumSkills;
	static constexpr int32 NumWornKinds = JeebNumWornKinds;   // indexed by JeebItems::EKind

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// True where changes are allowed: the server, or a single-player game
	bool HasAuth() const;
	// A message for this player: shown here, or sent down to their machine when the server is running it for someone else
	void Say(float Seconds, const FColor& Color, const FString& Text);

	void AddXP(ESkillType Skill, int32 Amount);

	// The skill trained most recently (for the HUD's pop-up progress bar); times are FPlatformTime::Seconds()
	ESkillType LastSkill = ESkillType::Mining;
	double LastSkillTime = -1000.0;
	double LevelUpTime = -1000.0;
	int32 LastXPGain = 0;
	int32 TrickleXP[JeebNumSkills] = {};       // XP gained by moving, waiting for its once-a-minute popup (ShowXP)
	double TrickleStart[JeebNumSkills] = {};   // when the first of it came
	// (2026-12-07, Docs/Progression.md) the owner's machine only: XP drops rising beside the knight, and level-ups waiting for their card
	struct FXPDrop { uint8 Skill = 0; int32 Amount = 0; double Born = 0.0; };
	TArray<FXPDrop> XPDrops;
	struct FLevelNote { uint8 Skill = 0; int32 From = 1, To = 1; double Born = 0.0; };
	TArray<FLevelNote> LevelNotes;

	// The store's mystery satchel can be opened once per real-world hour (hours since 1970)
	UPROPERTY(Replicated) int64 LastGambleHour = -1;
	bool AddItem(EItemType Item, int32 Amount = 1);   // false (and nothing added) if it does not fit
	bool CanAdd(int32 Id, int32 Amount, int32 Size = 0) const;   // Size > 0: a sized fish, one to a slot
	bool AddInvItem(int32 Id, int32 Amount = 1, int32 Size = 0);
	int32 SellAll(EItemType Item);                    // removes every unit, pays ingots, returns the payment
	// Skills are discovered by doing: only Attack and Defence are known at the start; the rest appear in the skills window the
	// first time you earn XP in them.
	UPROPERTY(Replicated) uint8 Known[JeebNumSkills] = {};
	bool IsKnown(ESkillType S) const { return Known[static_cast<int32>(S)] != 0; }
	int32 GetIngots() const { return Ingots; }
	bool SpendIngots(int32 Amount);
	void AddIngots(int32 Amount) { if (HasAuth()) Ingots += Amount; }

	// Lore fragments heard so far (indices into JeebLore::Entries()). Returns true the first time.
	UPROPERTY(Replicated) TArray<int32> LoreFound;
	bool DiscoverLore(int32 Index);

	// The wizard's spell book (2026-11-22; JeebSpells.h, Content/Data/Spells.csv). SpellLevels: one per spell row, 0 not learned, else its
	// upgrade level. SpellEquip: the book's 3x3 grid (owner: "Something similar to Hogwarts game"), three loadout rows of three slots
	// (cell = row * 3 + slot), each a spell row + 1 (0 empty; a spell may sit in several cells). SpellPick: the active loadout row (F: the
	// next). Slot 1 is left click and key 1, slot 2 mouse button 4 and key 2, slot 3 mouse button 5 and key 3.
	// The server changes them (EInvOp::ChooseSpell / EquipSpell / CastSlot, and the hooks below); saved with the character.
	static constexpr int32 SpellSlots = 3, SpellRows = 3;
	UPROPERTY(Replicated) TArray<uint8> SpellLevels;
	UPROPERTY(Replicated) TArray<uint8> SpellEquip;
	UPROPERTY(Replicated) uint8 SpellPick = 0;
	uint8 CastSlot = 0;                  // which of the active row's slots the cast being charged is (the server's copy: EInvOp::CastSlot)
	int32 SpellLevel(int32 Row) const { return SpellLevels.IsValidIndex(Row) ? SpellLevels[Row] : 0; }
	int32 SpellInCell(int32 Cell) const; // the spell row in a grid cell if it is usable; -1 if empty or not usable
	int32 SpellAt(int32 Slot) const { return SpellInCell(int32(SpellPick) * SpellSlots + Slot); }   // the active row's slot
	bool CanUseSpell(int32 Row) const;   // learned, and your Magic level is high enough
	void EnsureStarterSpells();          // TEMPORARY (test setup): every spell in Spells.csv learned at level 1, and a default grid
	// Hooks for quests and XP to call later (server only): learn a spell, raise it a level. False if nothing changed.
	bool LearnSpell(int32 Row);
	bool UpgradeSpell(int32 Row);
	bool SetSpellCell(int32 Cell, int32 RowPlusOne);   // put a learned spell (row + 1) in a grid cell, or 0 to empty it
	bool PickSpellRow(int32 Row);
	int32 NextSpellRow() const;          // F: the next loadout row holding any spell (after the third, the first); SpellPick if none

	// Map fog: the ground this character has seen, as a FogN x FogN grid over the whole world (JeebWorld bounds; about 12 m
	// cells). The server marks it as the knight walks (Explore); it is saved with the character and never lost on death.
	static constexpr int32 FogN = 192;
	static constexpr float FogRevealRadius = 4500.f;   // how far around you the fog clears
	UPROPERTY(Replicated) TArray<uint8> Explored;
	void Explore(const FVector& At);
	bool IsExplored(float X, float Y) const;
	int32 GetXPTotal(ESkillType Skill) const { return XP[static_cast<int32>(Skill)]; }

	// The bank: 300 slots, kept at the vault. Click a pack item to deposit it, click a bank item to take it out.
	static constexpr int32 NumBankSlots = 300;
	UPROPERTY(Replicated) TArray<FInvSlot> Bank;
	bool BankDeposit(int32 PackIdx);     // the whole stack; false if the bank has no room
	bool BankWithdraw(int32 BankIdx);    // the whole stack (or as much as fits in the pack)
	bool BankDepositHot(int32 H);        // a weapon straight from the weapon bar
	// The other classes' packs (server only; 0 knight, 1 troll, 2 wizard; the played class's entry is unused) and the class the live pack belongs to
	TArray<FJeebClassPack> ClassPacks;
	int32 PackClass = -1;
	void StowRetiredGear();             // (server, after a save is read) bows off the bar into the pack or bank; a wizard's missing wand
	void FitToClass();                   // (server, after a save is read) gear this class cannot use goes into the pack, and the class gets back its own or a starter piece (class switches)
	int32 BankUsed() const;
	// (2026-11-26, Docs/EconomyPlan.md) puts Count of Id into any slot array (topping up stacks first; a sized fish one to a slot); returns how many did not fit
	static int32 PutIntoArr(TArray<FInvSlot>& Arr, int32 Id, int32 Count, int32 Size = 0);
	// (server) Market mail already delivered to this account (JeebMarket::DeliverMail; saved, so a crash before the file goes never pays twice)
	TArray<FString> MailDone;
	bool bMailFullSaid = false;

	// The 16 inventory slots (drawn by the HUD, changed by the shops and equipping)
	UPROPERTY(Replicated) TArray<FInvSlot> Slots;

	// The weapon bar (5 slots, keys 1-5) and what is worn, by kind. Rings use Worn[K_Ring] and RingB.
	UPROPERTY(ReplicatedUsing = OnRep_Gear) int32 Hotbar[5] = { 0, 0, 0, 0, 0 };
	// Which weapon-bar slot is in hand. The player's own machine changes it straight away (keys 1-5) and tells the server;
	// the server's choice comes back in RepSelected (and wins unless the player has just picked one themselves).
	int32 Selected = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Selected) int32 RepSelected = 0;
	double LocalSelectTime = -100.0;
	void SetSelected(int32 H);   // server: also sends it down
	// Fires on the owning player's machine when worn gear, the weapon bar or the hand changes (the knight redraws itself)
	DECLARE_MULTICAST_DELEGATE(FOnGearChanged);
	FOnGearChanged OnGearChanged;
	UPROPERTY(ReplicatedUsing = OnRep_Gear) int32 Worn[JeebNumWornKinds] = {};
	UPROPERTY(ReplicatedUsing = OnRep_Gear) int32 RingB = 0;
	int32 SelectedItem() const { return Hotbar[Selected]; }

	bool EquipFromSlot(int32 InvIdx);                 // hold or wear the gear in that inventory slot (swaps with what is there)
	bool UnequipHotbar(int32 H);                      // back into the inventory
	// Drag and drop between the pack and the weapon bar (and within each). Only weapons and tools can go on the bar.
	bool SwapInvHotbar(int32 InvIdx, int32 H);   // the bar slot and the pack slot trade places (either may be empty)
	bool SwapInv(int32 A, int32 B);
	bool SwapHotbar(int32 A, int32 B);
	// Armour and other worn gear: the pack item and the worn slot trade places if the item belongs there
	int32* WornSlotPtr(int32 Kind, bool bSecond);   // the int that holds that worn slot (the three misc slots are Worn[K_Ring], RingB and Worn[K_Amulet])
	bool SwapInvWorn(int32 InvIdx, int32 Kind, bool bSecond);
	void FillPracticePack();                     // stocks the pack with random weapons and armour (for trying out swaps)
	// Dying: everything you own (pack, weapon bar, worn gear, potions, ingots) leaves you, sorted by where it was
	// (0 pack, 1 weapon bar, 2 worn); then you start again with the default kit. (Skills and levels are kept.)
	void TakeEverything(TArray<FInvSlot>& Out, TArray<uint8>& OutWhere, int32& OutIngots);
	void ResetToStartingKit();
	static constexpr int32 StartIronArrows = 99, StartFireArrows = 99;   // (the arrows in the starting kit)
	static constexpr int32 StartRocks = 40;   // (the troll's throwing rocks in his starting kit, 2026-11-22)
	// Loading a save: puts back XP, which skills are known and the ingots (the rest is public)
	void RestoreSkills(const TArray<int32>& InXP, const TArray<uint8>& InKnown, int32 InIngots);
	// The potion slot (beside the weapon bar): one stack of potions ready to drink with Q
	UPROPERTY(Replicated) FInvSlot PotionSlot;
	bool SwapInvPotion(int32 InvIdx);   // a pack slot and the potion slot trade places (only potions go in it)
	bool UnequipWorn(int32 Kind, bool bSecondRing = false);

	// Counting and taking items by id
	int32 CountItem(int32 Id) const;
	bool RemoveItems(int32 Id, int32 Count);
	int32 CountWood() const;                          // any logs
	bool TakeWood(int32 Count);                       // takes ordinary logs first, then pine, then redwood
	int32 BestArrowRow() const;                       // the hardest-hitting arrow you carry (its Arrows.csv row); -1 if none

	int32 GetItemCount(EItemType Item) const;
	// Skills cap at 29 (owner, 2026-11-26: a HARD cap; XP stops counting at 29). Unlocks come at levels 1, 10 and 20; 29 is only each level's small gain.
	static constexpr int32 MaxLevel = 29;
	// What a level is worth to the abilities written for the old 1-99 scale (Tuning.ini At1 / At10 / At30 / At99 numbers, the old (Level - 1) / 98
	// blends): the same up to 10, then 10 + (Level - 10) x 50 / 19, so 29 counts as the old 60. Good, but well short of the old 99 numbers (no power creep).
	static float PowerLevel(int32 Level) { Level = FMath::Clamp(Level, 1, MaxLevel); return Level <= 10 ? float(Level) : 10.f + (Level - 10) * 50.f / 19.f; }
	float GetPower(ESkillType Skill) const { return PowerLevel(GetLevel(Skill)); }
	// The 0..1 blend the old (Level - 1) / 98 code used, from PowerLevel (29: 0.6)
	static float PowerBlend(int32 Level) { return FMath::Clamp((PowerLevel(Level) - 1.f) / 98.f, 0.f, 1.f); }
	static int32 XPForLevel(ESkillType Skill, int32 Level);   // total XP needed to reach a level
	static int32 MaxXP(ESkillType Skill) { return XPForLevel(Skill, MaxLevel); }   // XP stops counting here
	void SetAllMaxLevel();   // testing only: every skill at the cap, 29 (see MaxLevelAccounts in DefaultGame.ini)
	void SetAllLevels(int32 Level);   // TEMPORARY test kit (AKnightPlayerController::ServerTestLevels): every skill at exactly this level
	int32 GetLevel(ESkillType Skill) const;
	// XPIntoLevel / XPNeeded describe progress through the current level
	void GetProgress(ESkillType Skill, int32& Level, int32& XPIntoLevel, int32& XPNeeded) const;
	static FString SkillName(ESkillType Skill);

	// Down to the owning player: a message, and the XP pop-up (the server earns the XP; their HUD shows it)
	UFUNCTION(Client, Reliable) void ClientSay(const FString& Text, FColor Color, float Seconds);
	UFUNCTION(Client, Reliable) void ClientXP(uint8 Skill, int32 Amount, uint8 OldLevel, uint8 NewLevel);   // (levels since 2026-12-07: the card names them, never a stale replicated level)

private:
	int32 GetXP(ESkillType Skill) const { return XP[static_cast<int32>(Skill)]; }
	static float BaseXP(ESkillType Skill);
	bool IsRemoteOwned() const;   // the server is running this for a player on another machine
	void ShowXP(ESkillType Skill, int32 Amount, int32 OldLevel, int32 NewLevel);
	UFUNCTION() void OnRep_Gear();
	UFUNCTION() void OnRep_Selected();

	UPROPERTY(Replicated) int32 XP[JeebNumSkills] = {};
	UPROPERTY(Replicated, VisibleAnywhere, Category = "Inventory") int32 Ingots = 500; // testing money: lower or remove later
};
