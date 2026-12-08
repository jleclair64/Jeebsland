#include "SkillComponent.h"
#include "Messages.h"
#include "JeebTuning.h"
#include "Engine/Engine.h"
#include "Inventory.h"
#include "Lore.h"
#include "JeebSpells.h"
#include "Misc/ConfigCacheIni.h"
#include "Terrain.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/Pawn.h"
#include "KnightCharacter.h"

namespace
{
	// Levels ran 1 to 99 (2026-10-30) on RuneScape's curve shape: reaching level L takes the sum over l = 1 .. L-1 of
	// floor(l + 300 x 2^(l / 7)), divided by 4 (83 XP for level 2, about 13 million for 99), scaled so level 2 costs this
	// skill's Base XP (level 99 is then about 4.7 million XP for Attack). (The old curve, 20% more per level, could not reach 99.)
	// Since the cap of 29 (owner, 2026-11-26: "retune the XP curve for 29"), level L costs what that curve asked for its PowerLevel: the same as
	// before up to 10, then each level about two and a half old ones, so 29 takes what the old 60 took (Attack about 25,000 XP).
	double OldTotal(int32 L)
	{
		static double T[100] = {};
		static bool bMade = false;
		if (!bMade)
		{
			bMade = true;
			double Acc = 0.0;
			T[1] = 0.0;
			for (int32 l = 1; l < 99; ++l) { Acc += FMath::FloorToDouble(l + 300.0 * FMath::Pow(2.0, l / 7.0)); T[l + 1] = FMath::FloorToDouble(Acc / 4.0); }
		}
		return T[FMath::Clamp(L, 1, 99)];
	}
	double RSTotal(int32 L)
	{
		return OldTotal(FMath::RoundToInt(USkillComponent::PowerLevel(FMath::Clamp(L, 1, USkillComponent::MaxLevel))));
	}
	void ComputeLevel(float Base, int32 XP, int32& Level, float& IntoLevel, float& Needed)
	{
		const double K = Base / 83.0;
		Level = 1;
		// (2026-12-07) the same whole-XP threshold XPForLevel gives: RSTotal * (Base / 83) rounded a hair above it for some skills, so
		// exactly XPForLevel(L) XP (the test kit's levels, a level bought to the point) still read as L - 1 (seen with Fishing)
		while (Level < USkillComponent::MaxLevel && XP >= FMath::CeilToDouble(RSTotal(Level + 1) * Base / 83.0)) ++Level;
		if (Level >= USkillComponent::MaxLevel) { IntoLevel = 1.f; Needed = 1.f; return; }   // maxed: a full bar
		IntoLevel = float(XP - RSTotal(Level) * K);
		Needed = float((RSTotal(Level + 1) - RSTotal(Level)) * K);
	}
}

USkillComponent::USkillComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Slots.SetNum(JeebItems::NumSlots);
	Bank.SetNum(NumBankSlots);
	for (int32 i = 0; i < NumWornKinds; ++i) Worn[i] = 0;
	Known[static_cast<int32>(ESkillType::Attack)] = true;
	Known[static_cast<int32>(ESkillType::Defense)] = true;

	ResetToStartingKit();
}

// The kit you begin with (and wake up with after dying): a sword in hand and a bow on the weapon bar; an axe, pickaxe and fishing pole, 99
// wooden arrows in the pack (2026-11-26; broadheads and fire arrows are bought or made), a
// shield, a tin cape and a full suit of light tin armour
void USkillComponent::ResetToStartingKit()
{
	if (!HasAuth()) return;   // only the server changes the pack
	for (int32 i = 0; i < 5; ++i) Hotbar[i] = 0;
	for (int32 i = 0; i < NumWornKinds; ++i) Worn[i] = 0;
	RingB = 0;
	SetSelected(0);
	Hotbar[0] = JeebItems::GearId(JeebItems::K_Sword, 0);
	Hotbar[1] = JeebItems::GearId(JeebItems::K_Bow, 0);   // (the bow right of the sword; the knight keeps it, owner 2026-11-22: bows go from the wizard and troll only)
	AddInvItem(JeebItems::ArrowId(JeebItems::A_Wooden), StartIronArrows);   // (2026-11-26: wooden arrows to start; broadheads and fire are bought or made)
	UE_LOG(LogTemp, Log, TEXT("JEEBSTARTKIT arrows: wooden %d, broadhead %d, fire %d"), CountItem(JeebItems::ArrowId(JeebItems::A_Wooden)), CountItem(JeebItems::ArrowId(JeebItems::A_Broadhead)), CountItem(JeebItems::IdFireArrow));
	for (int32 K : { JeebItems::K_Axe, JeebItems::K_Pickaxe, JeebItems::K_Rod }) AddInvItem(JeebItems::GearId(K, 0), 1);   // (tools in the pack since 2026-11-03: equip one to gather)
	Worn[JeebItems::K_Shield] = JeebItems::GearId(JeebItems::K_Shield, 0);
	for (int32 K = JeebItems::K_Helmet; K <= JeebItems::K_Boots; ++K)   // a light tin suit, the tunic (2026-11-03; tin since the 2026-10-30 tier redo); no shoulders: the tunic has its own sleeves
		Worn[K] = JeebItems::ArmourId(K, JeebItems::AS_Light, JeebItems::T_Tin);   // (ArmourId gives the classic shoulders: Light has none of its own)
	// (no cape: owner, 2026-11-05, until it looks better. Capes are still bought and worn like any item.)
	// The playable troll (2026-11-19): the common club in hand in place of the sword, and nothing he can't use (the bow and the shield are
	// knights'). (In the constructor his class isn't known yet: AKnightCharacter::BeginPlay calls this again for a troll with no save.)
	if (JeebItems::OwnerIsTroll(this))
	{
		Hotbar[0] = JeebItems::GearId(JeebItems::K_Club, 0);
		for (int32 i = 0; i < 5; ++i) if (Hotbar[i] && !JeebItems::CanEquip(this, Hotbar[i])) Hotbar[i] = 0;
		for (int32 i = 0; i < NumWornKinds; ++i) if (Worn[i] && !JeebItems::CanEquip(this, Worn[i])) Worn[i] = 0;
		// (2026-11-22, owner: no bow or arrows for the troll; a sack of throwing rocks instead, and his own tin armour)
		for (FInvSlot& S : Slots) if (JeebItems::IsArrow(S.Id)) { S.Id = 0; S.Count = 0; S.Size = 0; }
		AddInvItem(JeebItems::IdRocks, StartRocks);
		for (int32 K = JeebItems::K_Helmet; K <= JeebItems::K_Boots; ++K) Worn[K] = JeebItems::ArmourId(K, JeebItems::AS_Troll, JeebItems::T_Tin);
	}
	// The wizard (2026-11-21): his staff, his tin hat, robe and boots, and a spell book; no bow, no shield (his guard is the orb)
	if (JeebItems::OwnerIsWizard(this))
	{
		for (int32 i = 0; i < 5; ++i) Hotbar[i] = 0;
		for (int32 i = 0; i < NumWornKinds; ++i) Worn[i] = 0;
		Hotbar[0] = JeebItems::GearId(JeebItems::K_Staff, 0);
		Hotbar[1] = JeebItems::GearId(JeebItems::K_Wand, 0);   // (owner 2026-11-22: staff and wand are his two weapons, the book in the shield spot)
		for (int32 K : { JeebItems::K_Helmet, JeebItems::K_Chest, JeebItems::K_Boots }) Worn[K] = JeebItems::ArmourId(K, JeebItems::AS_Wizard, JeebItems::T_Tin);
		Worn[JeebItems::K_Book] = JeebItems::GearId(JeebItems::K_Book, 0);
	}
}

// Dying: everything you own leaves you, sorted by where it was (0 pack, 1 weapon bar, 2 worn), plus all your ingots
void USkillComponent::TakeEverything(TArray<FInvSlot>& Out, TArray<uint8>& OutWhere, int32& OutIngots)
{
	if (!HasAuth()) return;   // only the server changes the pack
	auto Put = [&](int32 Id, int32 Count, uint8 W, int32 Size = 0) { if (Id != 0 && Count > 0) { FInvSlot D; D.Id = Id; D.Count = Count; D.Size = Size; Out.Add(D); OutWhere.Add(W); } };
	for (FInvSlot& S : Slots) { Put(S.Id, S.Count, 0, S.Size); S.Id = 0; S.Count = 0; S.Size = 0; }
	for (int32 i = 0; i < 5; ++i) { Put(Hotbar[i], 1, 1); Hotbar[i] = 0; }
	for (int32 i = 0; i < NumWornKinds; ++i) { Put(Worn[i], 1, 2); Worn[i] = 0; }
	Put(RingB, 1, 2); RingB = 0;
	Put(PotionSlot.Id, PotionSlot.Count, 0); PotionSlot = FInvSlot();
	OutIngots = Ingots;
	Ingots = 0;
}

float USkillComponent::BaseXP(ESkillType Skill)
{
	switch (Skill)
	{
	case ESkillType::Mining:      return 20.f;
	case ESkillType::Woodcutting: return 40.f;
	case ESkillType::Smithing:    return 30.f;
	case ESkillType::Attack:
	case ESkillType::Defense:
	case ESkillType::Archery:
	case ESkillType::Magic:       return 30.f;
	default:                      return 25.f;
	}
}

FString USkillComponent::SkillName(ESkillType Skill)
{
	switch (Skill)
	{
	case ESkillType::Mining:      return TEXT("Mining");
	case ESkillType::Woodcutting: return TEXT("Woodcutting");
	case ESkillType::Smithing:    return TEXT("Smithing");
	case ESkillType::Attack:      return TEXT("Attack");
	case ESkillType::Defense:     return TEXT("Defense");
	case ESkillType::Archery:     return TEXT("Archery");
	case ESkillType::Magic:       return TEXT("Magic");
	case ESkillType::Lockpicking: return TEXT("Lockpicking");
	case ESkillType::Climbing:    return TEXT("Climbing");
	case ESkillType::Swimming:    return TEXT("Swimming");
	case ESkillType::Stamina:     return TEXT("Stamina");
	case ESkillType::Riding:      return TEXT("Horse Riding");
	case ESkillType::Agility:     return TEXT("Agility");
	case ESkillType::Hunting:     return TEXT("Hunting");
	case ESkillType::Stealth:     return TEXT("Stealth");
	default:                      return TEXT("Fishing");
	}
}

int32 USkillComponent::XPForLevel(ESkillType Skill, int32 Level)
{
	return int32(FMath::CeilToDouble(RSTotal(Level) * BaseXP(Skill) / 83.0));
}

// Testing only (accounts listed under MaxLevelAccounts in DefaultGame.ini): every skill at the cap (29)
void USkillComponent::SetAllMaxLevel()
{
	if (!HasAuth()) return;
	for (int32 i = 0; i < NumSkills; ++i) { XP[i] = XPForLevel(static_cast<ESkillType>(i), MaxLevel); Known[i] = true; }
}

// TEMPORARY test kit (owner, 2026-11-13): every skill at the start of this level (1 to 29; the server checks who may ask)
void USkillComponent::SetAllLevels(int32 Level)
{
	if (!HasAuth()) return;
	Level = FMath::Clamp(Level, 1, MaxLevel);
	for (int32 i = 0; i < NumSkills; ++i) { XP[i] = Level <= 1 ? 0 : XPForLevel(static_cast<ESkillType>(i), Level); Known[i] = true; }
}

int32 USkillComponent::GetLevel(ESkillType Skill) const
{
	int32 Level; float Into; float Needed;
	ComputeLevel(BaseXP(Skill), GetXP(Skill), Level, Into, Needed);
	return Level;
}

void USkillComponent::GetProgress(ESkillType Skill, int32& Level, int32& XPIntoLevel, int32& XPNeeded) const
{
	float Into; float Needed;
	ComputeLevel(BaseXP(Skill), GetXP(Skill), Level, Into, Needed);
	XPIntoLevel = FMath::FloorToInt(Into);
	XPNeeded = FMath::RoundToInt(Needed);
}

void USkillComponent::AddXP(ESkillType Skill, int32 Amount)
{
	if (!HasAuth()) return;   // only the server changes the pack
	const int32 OldLevel = GetLevel(Skill);
	// (the hard cap, owner 2026-11-26: XP stops counting at 29; what would pass it is not earned, and a maxed skill shows no pop-up)
	int32& Mine = XP[static_cast<int32>(Skill)];
	Amount = FMath::Clamp(Amount, 0, FMath::Max(0, MaxXP(Skill) - Mine));
	if (Amount <= 0) { Known[static_cast<int32>(Skill)] = true; return; }
	Mine += Amount;
	const int32 NewLevel = GetLevel(Skill);
	if (!Known[static_cast<int32>(Skill)])
	{
		Known[static_cast<int32>(Skill)] = true;
		Say(5.f, FColor(255, 215, 120), FString::Printf(TEXT("New skill discovered: %s!"), *SkillName(Skill)));
	}

	if (IsRemoteOwned()) ClientXP(static_cast<uint8>(Skill), Amount, uint8(OldLevel), uint8(NewLevel));
	else if (!GetOwner() || GetOwner()->GetNetMode() != NM_DedicatedServer) ShowXP(Skill, Amount, OldLevel, NewLevel);
	// (2026-12-07, Docs/Progression.md) a level gained: the celebration every player nearby sees, and the world's news at the top level
	if (NewLevel > OldLevel)
		if (AKnightCharacter* K = Cast<AKnightCharacter>(GetOwner())) K->OnLevelUp(Skill, OldLevel, NewLevel);
}

// The HUD shows a progress bar for the skill you last trained, for 30 seconds (but not for Attack and Defence: those level quietly)
void USkillComponent::ShowXP(ESkillType Skill, int32 Amount, int32 OldLevel, int32 NewLevel)
{
	const bool bLevelUp = NewLevel > OldLevel;
	const double Now = FPlatformTime::Seconds();
	const bool bQuiet = (Skill == ESkillType::Attack || Skill == ESkillType::Defense);
	// (owner 2026-11-23: skills trained by moving gain a little all the time. Add it up and pop up once every TrickleXPSeconds with the total, and at once on a level up)
	if (Skill == ESkillType::Stamina || Skill == ESkillType::Riding)
	{
		const int32 S = static_cast<int32>(Skill);
		if (TrickleXP[S] <= 0) TrickleStart[S] = Now;
		TrickleXP[S] += Amount;
		if (!bLevelUp && Now - TrickleStart[S] < JeebTune::V().TrickleXPSeconds) return;
		Amount = TrickleXP[S];
		TrickleXP[S] = 0;
	}
	if (!bQuiet)
	{
		LastSkill = Skill;
		LastSkillTime = Now;
		LastXPGain = Amount;
	}
	// XP drops (2026-12-07, Docs/Progression.md): the gain rises beside the knight; more of the same skill within XPDropMerge joins the last drop
	if (Amount > 0)
	{
		const uint8 S = static_cast<uint8>(Skill);
		FXPDrop* Last = nullptr;
		for (int32 i = XPDrops.Num() - 1; i >= 0; --i) if (XPDrops[i].Skill == S) { Last = &XPDrops[i]; break; }
		if (Last && Now - Last->Born < JeebTune::V().XPDropMerge) Last->Amount += Amount;
		else { FXPDrop D; D.Skill = S; D.Amount = Amount; D.Born = Now; XPDrops.Add(D); }
		if (XPDrops.Num() > 16) XPDrops.RemoveAt(0, XPDrops.Num() - 16);
	}
	if (bLevelUp)
	{
		if (!bQuiet) LevelUpTime = Now;
		JeebMsg::Post(5.f, FColor::Green, FString::Printf(TEXT("Level up! %s is now level %d."), *SkillName(Skill), NewLevel));
		// the card on the screen (KnightHUDProgress.cpp): a level-up of the same skill still waiting joins it
		FLevelNote* Same = LevelNotes.FindByPredicate([&](const FLevelNote& N) { return N.Skill == static_cast<uint8>(Skill); });
		if (Same) Same->To = FMath::Max(Same->To, NewLevel);
		else { FLevelNote N; N.Skill = static_cast<uint8>(Skill); N.From = OldLevel; N.To = NewLevel; N.Born = Now; LevelNotes.Add(N); }
		UE_LOG(LogTemp, Log, TEXT("JEEBLVLCARD %s %d -> %d (%d waiting)"), *SkillName(Skill), OldLevel, NewLevel, LevelNotes.Num());
	}
}

void USkillComponent::ClientXP_Implementation(uint8 Skill, int32 Amount, uint8 OldLevel, uint8 NewLevel)
{
	// (the XP itself arrives by replication and may land a moment after this: the levels come with the call)
	if (Skill < NumSkills) ShowXP(static_cast<ESkillType>(Skill), Amount, OldLevel, NewLevel);
}

void USkillComponent::ClientSay_Implementation(const FString& Text, FColor Color, float Seconds)
{
	JeebMsg::Post(Seconds, Color, Text);
}

bool USkillComponent::HasAuth() const
{
	const AActor* O = GetOwner();
	return !O || O->HasAuthority();
}

bool USkillComponent::IsRemoteOwned() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	return P && P->HasAuthority() && P->GetNetMode() != NM_Standalone && !P->IsLocallyControlled();
}

void USkillComponent::Say(float Seconds, const FColor& Color, const FString& Text)
{
	if (IsRemoteOwned()) ClientSay(Text, Color, Seconds);
	else if (!GetOwner() || GetOwner()->GetNetMode() != NM_DedicatedServer) JeebMsg::Post(Seconds, Color, Text);
}

void USkillComponent::SetSelected(int32 H)
{
	Selected = FMath::Clamp(H, 0, JeebItems::NumHotbar - 1);
	if (HasAuth()) RepSelected = Selected;
}

void USkillComponent::OnRep_Selected()
{
	// the server moved the hand (a tool picked for gathering, a death): follow it, unless the player has just chosen a slot
	if (FPlatformTime::Seconds() - LocalSelectTime < 1.0) return;
	if (Selected != RepSelected) { Selected = RepSelected; OnGearChanged.Broadcast(); }
}

void USkillComponent::OnRep_Gear()
{
	OnGearChanged.Broadcast();   // the owner's knight redraws its armour and the weapon in hand
}

void USkillComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// all of it is private to the player who owns the knight (others see the knight's look through AKnightCharacter::RepLook)
	DOREPLIFETIME_CONDITION(USkillComponent, Slots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Bank, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Hotbar, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, RepSelected, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Worn, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, RingB, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, PotionSlot, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, XP, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Known, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Ingots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, LoreFound, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, Explored, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, LastGambleHour, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, SpellLevels, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, SpellEquip, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(USkillComponent, SpellPick, COND_OwnerOnly);
}

// ---- the wizard's spell book (JeebSpells.h) ----
bool USkillComponent::CanUseSpell(int32 Row) const
{
	return Row >= 0 && Row < JeebSpells::Num() && SpellLevel(Row) > 0 && GetLevel(ESkillType::Magic) >= JeebSpells::Get(Row).LevelNeeded;
}

int32 USkillComponent::SpellInCell(int32 Cell) const
{
	if (!SpellEquip.IsValidIndex(Cell) || SpellEquip[Cell] == 0) return -1;
	const int32 Row = SpellEquip[Cell] - 1;
	return CanUseSpell(Row) ? Row : -1;
}

int32 USkillComponent::NextSpellRow() const
{
	for (int32 s = 1; s <= SpellRows; ++s)
	{
		const int32 R = (SpellPick + s) % SpellRows;
		for (int32 k = 0; k < SpellSlots; ++k) if (SpellInCell(R * SpellSlots + k) >= 0) return R;   // (fully empty rows are skipped)
	}
	return SpellPick;
}

void USkillComponent::EnsureStarterSpells()
{
	if (!HasAuth()) return;
	SpellEquip.SetNum(SpellRows * SpellSlots);
	if (SpellLevels.Num() < JeebSpells::Num()) SpellLevels.SetNum(JeebSpells::Num());
	bool bAnyEquipped = false;
	for (uint8 E : SpellEquip) bAnyEquipped |= E > 0;
	// (owner, 2026-11-22: "I don't want players to start with zero spells") the standard damage spell, row 0 of Spells.csv, always learned
	if (SpellLevels.Num() > 0 && SpellLevels[0] == 0) SpellLevels[0] = 1;
	// TEMPORARY test setting (owner: "For testing for me, unlock them all as we create them"): [Jeebsland.Testing] UnlockAllSpells in
	// DefaultGame.ini learns every spell in Spells.csv, new rows too. Never in Shipping.
	bool bUnlockAll = false;
#if !UE_BUILD_SHIPPING
	if (GConfig) GConfig->GetBool(TEXT("Jeebsland.Testing"), TEXT("UnlockAllSpells"), bUnlockAll, GGameIni);
#endif
	if (bUnlockAll) for (int32 r = 0; r < JeebSpells::Num(); ++r) if (SpellLevels[r] == 0) SpellLevels[r] = 1;
	if (!bAnyEquipped) SpellEquip[0] = 1;   // (row 1, slot 1: the standard spell; slots may stay empty)
	if (SpellPick >= SpellRows) SpellPick = 0;
}

bool USkillComponent::LearnSpell(int32 Row)
{
	if (!HasAuth() || Row < 0 || Row >= JeebSpells::Num()) return false;
	if (SpellLevels.Num() < JeebSpells::Num()) SpellLevels.SetNum(JeebSpells::Num());
	if (SpellLevels[Row] > 0) return false;
	SpellLevels[Row] = 1;
	return true;
}

bool USkillComponent::UpgradeSpell(int32 Row)
{
	if (!HasAuth() || SpellLevel(Row) <= 0 || SpellLevel(Row) >= JeebSpells::Get(Row).MaxLevel) return false;
	++SpellLevels[Row];
	return true;
}

bool USkillComponent::SetSpellCell(int32 Cell, int32 RowPlusOne)
{
	if (!HasAuth() || Cell < 0 || Cell >= SpellRows * SpellSlots) return false;
	if (RowPlusOne != 0 && !CanUseSpell(RowPlusOne - 1)) return false;
	SpellEquip.SetNum(SpellRows * SpellSlots);
	SpellEquip[Cell] = uint8(RowPlusOne);
	return true;
}

bool USkillComponent::PickSpellRow(int32 Row)
{
	if (!HasAuth() || Row < 0 || Row >= SpellRows) return false;
	SpellPick = uint8(Row);
	return true;
}

bool USkillComponent::CanAdd(int32 Id, int32 Amount, int32 Size) const
{
	const int32 Stack = Size > 0 ? 1 : JeebItems::StackSize(Id);   // (a sized fish never stacks)
	int32 Room = 0;
	for (const FInvSlot& S : Slots)
	{
		if (S.Id == 0) Room += Stack;
		else if (S.Id == Id && Size <= 0 && S.Size <= 0) Room += Stack - S.Count;
	}
	return Room >= Amount;
}

bool USkillComponent::AddInvItem(int32 Id, int32 Amount, int32 Size)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!CanAdd(Id, Amount, Size)) return false;
	const int32 Stack = Size > 0 ? 1 : JeebItems::StackSize(Id);
	for (FInvSlot& S : Slots) // top up existing stacks first
	{
		if (Amount <= 0) break;
		if (S.Id == Id && Size <= 0 && S.Size <= 0 && S.Count < Stack)
		{
			const int32 N = FMath::Min(Stack - S.Count, Amount);
			S.Count += N; Amount -= N;
		}
	}
	for (FInvSlot& S : Slots) // then fill empty slots
	{
		if (Amount <= 0) break;
		if (S.Id == 0)
		{
			const int32 N = FMath::Min(Stack, Amount);
			S.Id = Id; S.Count = N; S.Size = Size > 0 ? Size : 0; Amount -= N;
		}
	}
	return true;
}

bool USkillComponent::AddItem(EItemType Item, int32 Amount)
{
	return AddInvItem(JeebItems::MaterialId(Item), Amount);
}

int32 USkillComponent::SellAll(EItemType Item)
{
	if (!HasAuth()) return 0;   // only the server changes the pack
	const int32 Id = JeebItems::MaterialId(Item);
	int32 Total = 0;
	for (FInvSlot& S : Slots)
	{
		if (S.Id == Id) { Total += S.Count; S.Id = 0; S.Count = 0; S.Size = 0; }
	}
	const int32 Pay = Total * JeebItems::SellValue(Item);
	Ingots += Pay;
	return Pay;
}

bool USkillComponent::SpendIngots(int32 Amount)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (Ingots < Amount) return false;
	Ingots -= Amount;
	return true;
}

int32 USkillComponent::GetItemCount(EItemType Item) const
{
	return CountItem(JeebItems::MaterialId(Item));
}

int32 USkillComponent::CountItem(int32 Id) const
{
	int32 N = 0;
	for (const FInvSlot& S : Slots) if (S.Id == Id) N += S.Count;
	return N;
}

bool USkillComponent::RemoveItems(int32 Id, int32 Count)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (CountItem(Id) < Count) return false;
	// Take from the smallest stacks first so big stacks stay tidy
	while (Count > 0)
	{
		FInvSlot* Pick = nullptr;
		for (FInvSlot& S : Slots)
		{
			if (S.Id == Id && S.Count > 0 && (!Pick || (S.Size > 0) < (Pick->Size > 0) || ((S.Size > 0) == (Pick->Size > 0) && (S.Count < Pick->Count || (S.Count == Pick->Count && S.Size < Pick->Size))))) Pick = &S;   // (plain stacks first; the smallest sized fish go last)
		}
		if (!Pick) return false;
		const int32 N = FMath::Min(Pick->Count, Count);
		Pick->Count -= N; Count -= N;
		if (Pick->Count <= 0) { Pick->Id = 0; Pick->Count = 0; Pick->Size = 0; }
	}
	return true;
}

int32 USkillComponent::CountWood() const
{
	return GetItemCount(EItemType::Logs) + GetItemCount(EItemType::PineLogs) + GetItemCount(EItemType::RedwoodLogs);
}

bool USkillComponent::TakeWood(int32 Count)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (CountWood() < Count) return false;
	const EItemType Order[3] = { EItemType::Logs, EItemType::PineLogs, EItemType::RedwoodLogs };
	for (EItemType T : Order)
	{
		const int32 Have = GetItemCount(T);
		const int32 N = FMath::Min(Have, Count);
		if (N > 0) { RemoveItems(JeebItems::MaterialId(T), N); Count -= N; }
		if (Count <= 0) break;
	}
	return true;
}

int32 USkillComponent::BestArrowRow() const
{
	// the hardest-hitting arrow carried (Arrows.csv Steps), or -1
	int32 Best = -1;
	for (int32 i = 0; i < JeebItems::NumArrowKinds(); ++i)
	{
		const int32 Id = JeebItems::ArrowKindId(i);
		if (CountItem(Id) <= 0) continue;
		const int32 R = JeebItems::ArrowRowOf(Id);
		if (Best < 0 || JeebItems::ArrowRow(R).Steps > JeebItems::ArrowRow(Best).Steps) Best = R;
	}
	return Best;
}

bool USkillComponent::EquipFromSlot(int32 Idx)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(Idx)) return false;
	FInvSlot& S = Slots[Idx];
	if (!JeebItems::IsGear(S.Id)) return false;
	const int32 Id = S.Id;
	const int32 K = JeebItems::KindOf(Id);
	{ FString Why; if (!JeebItems::CanEquip(this, Id, &Why)) { Say(3.f, FColor::Orange, Why); return false; } }   // level gates

	auto Swap = [&](int32& Target)
	{
		S.Id = Target;
		S.Count = Target ? 1 : 0;
		Target = Id;
	};

	if (JeebItems::IsWeaponKind(K))
	{
		// (2026-11-22: a wizard's staff to slot 1 and wand to slot 2; a bow to its own slot; anything else into the slot in hand. What was there goes to the pack)
		const int32 H = JeebItems::OwnerIsWizard(this) && (K == JeebItems::K_Staff || K == JeebItems::K_Wand) ? (K == JeebItems::K_Wand ? 1 : 0)
			: JeebItems::IsShooter(K) ? 1 : FMath::Clamp(Selected, 0, JeebItems::NumHotbar - 1);
		Swap(Hotbar[H]);
		SetSelected(H);
		return true;
	}
	if (K < 0 || K >= NumWornKinds) return false;
	if (JeebItems::IsAccessoryKind(K))
	{
		// three miscellaneous slots hold any mix of rings and amulets: the first free one, or swap with the first
		int32* Misc[3] = { &Worn[JeebItems::K_Ring], &RingB, &Worn[JeebItems::K_Amulet] };
		for (int32* M : Misc) if (*M == 0) { Swap(*M); return true; }
		Swap(*Misc[0]);
		return true;
	}
	Swap(Worn[K]);
	return true;
}

bool USkillComponent::UnequipHotbar(int32 H)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (H < 0 || H >= JeebItems::NumHotbar || Hotbar[H] == 0) return false;
	if (!AddInvItem(Hotbar[H], 1)) return false;
	Hotbar[H] = 0;
	return true;
}

bool USkillComponent::UnequipWorn(int32 Kind, bool bSecondRing)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (Kind < 0 || Kind >= NumWornKinds) return false;
	int32& Target = (bSecondRing && Kind == JeebItems::K_Ring) ? RingB : Worn[Kind];
	if (Target == 0) return false;
	// (armour and capes come off since 2026-11-03: the chain mail underneath shows, and that slot stops nothing)
	if (!AddInvItem(Target, 1)) return false;
	Target = 0;
	return true;
}

bool USkillComponent::DiscoverLore(int32 Index)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	const TArray<JeebLore::FEntry>& E = JeebLore::Entries();
	if (!E.IsValidIndex(Index) || LoreFound.Contains(Index)) return false;
	LoreFound.Add(Index);
	Say(5.f, FColor(255, 200, 90), FString::Printf(TEXT("New lore: %s  (press Esc, Lore tab)"), E[Index].Title));
	return true;
}

// ---- Map fog ----
void USkillComponent::Explore(const FVector& At)
{
	if (!HasAuth()) return;   // the server decides what has been seen
	if (Explored.Num() != FogN * FogN / 8) Explored.SetNumZeroed(FogN * FogN / 8);
#if !UE_BUILD_SHIPPING
	// TEMPORARY test setting (owner, 2026-11-21): the left half of the map (low world Y = screen left) starts uncovered; -NoTestFog turns it off.
	static const bool bTestFog = !FParse::Param(FCommandLine::Get(), TEXT("NoTestFog"));
	if (bTestFog && !(Explored[0] & 1))
		for (int32 I = 0; I < FogN; ++I)
			for (int32 J = 0; J < FogN / 2; ++J) { const int32 Bit = I * FogN + J; Explored[Bit >> 3] |= uint8(1 << (Bit & 7)); }
#endif
	const float Side = FMath::Max(JeebWorld::MaxX - JeebWorld::MinX, JeebWorld::MaxY - JeebWorld::MinY), Cell = Side / FogN;
	const int32 R = FMath::CeilToInt(FogRevealRadius / Cell);
	const int32 CI = FMath::FloorToInt((At.X - JeebWorld::MinX) / Cell), CJ = FMath::FloorToInt((At.Y - JeebWorld::MinY) / Cell);
	for (int32 I = CI - R; I <= CI + R; ++I)
		for (int32 J = CJ - R; J <= CJ + R; ++J)
		{
			if (I < 0 || J < 0 || I >= FogN || J >= FogN) continue;
			const FVector2D Mid(JeebWorld::MinX + (I + 0.5f) * Cell, JeebWorld::MinY + (J + 0.5f) * Cell);
			if (FVector2D::DistSquared(Mid, FVector2D(At)) > FMath::Square(FogRevealRadius)) continue;
			const int32 Bit = I * FogN + J;
			const uint8 Mask = uint8(1 << (Bit & 7));
			if (!(Explored[Bit >> 3] & Mask)) Explored[Bit >> 3] |= Mask;   // (only touch it when it changes, so it replicates only then)
		}
}

bool USkillComponent::IsExplored(float X, float Y) const
{
	const float Side = FMath::Max(JeebWorld::MaxX - JeebWorld::MinX, JeebWorld::MaxY - JeebWorld::MinY), Cell = Side / FogN;
	const int32 I = FMath::FloorToInt((X - JeebWorld::MinX) / Cell), J = FMath::FloorToInt((Y - JeebWorld::MinY) / Cell);
	if (I < 0 || J < 0 || I >= FogN || J >= FogN) return false;
	const int32 Bit = I * FogN + J;
	return Explored.IsValidIndex(Bit >> 3) && (Explored[Bit >> 3] & (1 << (Bit & 7)));
}

namespace
{
	// Puts Count of Id into the slots (topping up stacks first). Returns how many did not fit.
	int32 PutInto(TArray<FInvSlot>& Arr, int32 Id, int32 Count, int32 Size = 0)
	{
		const int32 Stack = Size > 0 ? 1 : JeebItems::StackSize(Id);   // (a sized fish never stacks)
		for (FInvSlot& S : Arr)
		{
			if (Count <= 0) return 0;
			if (S.Id == Id && Size <= 0 && S.Size <= 0 && S.Count < Stack) { const int32 N = FMath::Min(Stack - S.Count, Count); S.Count += N; Count -= N; }
		}
		for (FInvSlot& S : Arr)
		{
			if (Count <= 0) return 0;
			if (S.Id == 0) { const int32 N = FMath::Min(Stack, Count); S.Id = Id; S.Count = N; S.Size = Size > 0 ? Size : 0; Count -= N; }
		}
		return Count;
	}
}

int32 USkillComponent::PutIntoArr(TArray<FInvSlot>& Arr, int32 Id, int32 Count, int32 Size) { return PutInto(Arr, Id, Count, Size); }

bool USkillComponent::BankDeposit(int32 PackIdx)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(PackIdx) || Slots[PackIdx].Id == 0) return false;
	FInvSlot& S = Slots[PackIdx];
	const int32 Left = PutInto(Bank, S.Id, S.Count, S.Size);
	if (Left == S.Count) return false;
	S.Count = Left;
	if (S.Count <= 0) { S.Id = 0; S.Count = 0; S.Size = 0; }
	return true;
}

// (server, after a save is read) Class switches (FitToClass): what the class can't use goes to the pack. Bows are the knight's again (owner 2026-11-22: only
// the wizard and the troll lose them). A wizard from before then with no wand anywhere gets a tin one in slot 2.
void USkillComponent::StowRetiredGear()
{
	if (!HasAuth()) return;
	FitToClass();
	if (JeebItems::OwnerIsTroll(this)) return;
	if (JeebItems::OwnerIsWizard(this))
	{
		bool bWand = false;
		for (int32 h = 0; h < 5; ++h) if (JeebItems::IsGear(Hotbar[h]) && JeebItems::KindOf(Hotbar[h]) == JeebItems::K_Wand) bWand = true;
		for (const FInvSlot& S : Slots) if (JeebItems::IsGear(S.Id) && JeebItems::KindOf(S.Id) == JeebItems::K_Wand) bWand = true;
		for (const FInvSlot& S : Bank) if (JeebItems::IsGear(S.Id) && JeebItems::KindOf(S.Id) == JeebItems::K_Wand) bWand = true;
		if (!bWand && Hotbar[1] == 0) { Hotbar[1] = JeebItems::GearId(JeebItems::K_Wand, 0); UE_LOG(LogTemp, Log, TEXT("JEEBSLOTS gave a wizard his tin wand")); }
	}
	if (Hotbar[FMath::Clamp(Selected, 0, JeebItems::NumHotbar - 1)] == 0) for (int32 h = 0; h < JeebItems::NumHotbar; ++h) if (Hotbar[h]) { SetSelected(h); break; }
}

bool USkillComponent::BankDepositHot(int32 H)
{
	if (!HasAuth() || H < 0 || H >= JeebItems::NumHotbar || Hotbar[H] == 0) return false;
	if (PutInto(Bank, Hotbar[H], 1) > 0) return false;   // the bank is full
	Hotbar[H] = 0;
	return true;
}

bool USkillComponent::BankWithdraw(int32 BankIdx)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Bank.IsValidIndex(BankIdx) || Bank[BankIdx].Id == 0) return false;
	FInvSlot& S = Bank[BankIdx];
	const int32 Left = PutInto(Slots, S.Id, S.Count, S.Size);
	if (Left == S.Count) return false;
	S.Count = Left;
	if (S.Count <= 0) { S.Id = 0; S.Count = 0; S.Size = 0; }
	return true;
}

int32 USkillComponent::BankUsed() const
{
	int32 N = 0;
	for (const FInvSlot& S : Bank) if (S.Id != 0) ++N;
	return N;
}

bool USkillComponent::SwapInvHotbar(int32 InvIdx, int32 H)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(InvIdx) || H < 0 || H >= JeebItems::NumHotbar) return false;
	FInvSlot& S = Slots[InvIdx];
	if (!JeebItems::FitsBarSlot(H, S.Id)) return false;   // a bow only in the bow slot, any other weapon or tool only in the hand
	if (S.Id != 0) { FString Why; if (!JeebItems::CanEquip(this, S.Id, &Why)) { Say(3.f, FColor::Orange, Why); return false; } }   // level gates
	if (S.Id == 0 && Hotbar[H] == 0) return false;
	const int32 FromBar = Hotbar[H];
	Hotbar[H] = S.Id;
	S.Id = FromBar;
	S.Count = FromBar ? 1 : 0;
	return true;
}

bool USkillComponent::SwapInv(int32 A, int32 B)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(A) || !Slots.IsValidIndex(B) || A == B) return false;
	Swap(Slots[A], Slots[B]);
	return true;
}

bool USkillComponent::SwapHotbar(int32 A, int32 B)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (A < 0 || B < 0 || A >= JeebItems::NumHotbar || B >= JeebItems::NumHotbar || A == B) return false;
	if (!JeebItems::FitsBarSlot(A, Hotbar[B]) || !JeebItems::FitsBarSlot(B, Hotbar[A])) return false;   // (the hand and the bow slot never trade)
	Swap(Hotbar[A], Hotbar[B]);
	return true;
}

void USkillComponent::FillPracticePack()
{
	if (!HasAuth()) return;   // only the server changes the pack
	FRandomStream R(5150);
	using namespace JeebItems;
	static const int32 Kinds[] = { K_Sword, K_Axe, K_Pickaxe, K_Spear, K_Broadsword, K_BattleAxe, K_Wand, K_Staff, K_Bow, K_Longbow, K_Crossbow,
		K_Shield, K_Helmet, K_Chest, K_Shoulders, K_Gauntlets, K_Boots, K_Ring, K_Amulet };
	// (the starting kit's tools are in the pack since 2026-11-03: kept, and put back after the fixed slots below)
	TArray<int32> KeepGear;
	for (FInvSlot& S : Slots) if (IsGear(S.Id)) { KeepGear.Add(S.Id); S.Id = 0; S.Count = 0; S.Size = 0; }
	// a full stack of iron and fire arrows first (this used to write over the starting kit's arrows)
	Slots[0].Id = JeebItems::ArrowId(JeebItems::A_Broadhead); Slots[0].Count = StartIronArrows;
	Slots[1].Id = JeebItems::IdFireArrow; Slots[1].Count = StartFireArrows;
	for (int32 i = 2; i < Slots.Num(); ++i) if (JeebItems::IsArrow(Slots[i].Id)) { Slots[i].Id = 0; Slots[i].Count = 0; Slots[i].Size = 0; }
	// three of each potion: swiftness and vigour in the pack, healing in the potion slot
	Slots[2].Id = JeebItems::PotionId(JeebItems::P_Speed); Slots[2].Count = 3;
	Slots[3].Id = JeebItems::PotionId(JeebItems::P_Vigour); Slots[3].Count = 3;
	PotionSlot.Id = JeebItems::PotionId(JeebItems::P_Heal); PotionSlot.Count = 3;
	// and one of each new shield style to try (iron)
	Slots[4].Id = JeebItems::ShieldId(1, JeebItems::T_Iron); Slots[4].Count = 1;
	Slots[5].Id = JeebItems::ShieldId(2, JeebItems::T_Iron); Slots[5].Count = 1;
	Slots[6].Id = JeebItems::PotionId(JeebItems::P_Radar); Slots[6].Count = 3;   // (to try the radar)
	for (int32 Id : KeepGear) AddInvItem(Id, 1);
	for (int32 i = 0; i < Slots.Num() - 3; ++i)   // the last three pack slots stay empty
	{
		if (Slots[i].Id != 0) continue;
		const int32 K = Kinds[R.RandRange(0, UE_ARRAY_COUNT(Kinds) - 1)];
		Slots[i].Id = IsArmorKind(K) ? ArmourId(K, R.RandRange(0, NumRolledArmourStyles - 1), R.RandRange(T_Tin, TopGameTier())) : GearId(K, R.RandRange(T_Tin, TopGameTier()));   // (vaulted ranks left out, 2026-11-27)   // (some will need higher levels to use: the level gates; armour in any style)
		Slots[i].Count = 1;
	}
}

int32* USkillComponent::WornSlotPtr(int32 Kind, bool bSecond)
{
	if (Kind == JeebItems::K_Ring) return bSecond ? &RingB : &Worn[JeebItems::K_Ring];
	if (Kind < 0 || Kind >= NumWornKinds) return nullptr;
	return &Worn[Kind];
}

bool USkillComponent::SwapInvWorn(int32 InvIdx, int32 Kind, bool bSecond)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(InvIdx)) return false;
	FInvSlot& S = Slots[InvIdx];
	if (S.Id == 0 || !JeebItems::IsGear(S.Id)) return false;
	const int32 IK = JeebItems::KindOf(S.Id);
	const bool bMiscSlot = (Kind == JeebItems::K_Ring || Kind == JeebItems::K_Amulet);
	if (bMiscSlot ? !JeebItems::IsAccessoryKind(IK) : IK != Kind) return false;   // the item has to belong in that slot
	{ FString Why; if (!JeebItems::CanEquip(this, S.Id, &Why)) { Say(3.f, FColor::Orange, Why); return false; } }   // level gates
	int32* Target = WornSlotPtr(Kind, bSecond);
	if (!Target) return false;
	const int32 Old = *Target;
	*Target = S.Id;
	S.Id = Old;
	S.Count = Old ? 1 : 0;
	return true;
}

bool USkillComponent::SwapInvPotion(int32 InvIdx)
{
	if (!HasAuth()) return false;   // only the server changes the pack
	if (!Slots.IsValidIndex(InvIdx)) return false;
	FInvSlot& S = Slots[InvIdx];
	if (S.Id != 0 && !JeebItems::IsPotion(S.Id)) return false;   // only potions go in the potion slot
	if (S.Id == 0 && PotionSlot.Id == 0) return false;
	Swap(S, PotionSlot);
	return true;
}

void USkillComponent::RestoreSkills(const TArray<int32>& InXP, const TArray<uint8>& InKnown, int32 InIngots)
{
	if (!HasAuth()) return;   // only the server changes the pack
	for (int32 i = 0; i < NumSkills; ++i)
	{
		XP[i] = InXP.IsValidIndex(i) ? FMath::Clamp(InXP[i], 0, MaxXP(static_cast<ESkillType>(i))) : 0;   // (a save from before the cap of 29 loads at 29)
		Known[i] = (InKnown.IsValidIndex(i) && InKnown[i] != 0) || i == static_cast<int32>(ESkillType::Attack) || i == static_cast<int32>(ESkillType::Defense);
	}
	Ingots = InIngots;
}

// The class switch (owner 2026-11-22: "after switching between the knight/troll/wizard, the assigned weapons get confused"). The pack is one
// character's whatever class it plays, so a switch loads the last class's gear on the new body: a knight in the wizard's book, a troll in a
// sword, nothing in hand. After every load: whatever this class cannot use (CanEquip) goes to the pack or bank; then, only if something had to
// come off (a class change, never a normal login), the class's own essentials are put back on: a weapon in hand, its armour, shield or book,
// taken from the pack (the best that fits) or, if there is none, a starter piece, so no class ever ends up with an empty hand or a foreign kit.
void USkillComponent::FitToClass()
{
	if (!HasAuth()) return;
	using namespace JeebItems;
	bool bMoved = false;
	auto Stow = [&](int32& Id, const TCHAR* Where)
	{
		if (!IsGear(Id) || CanEquip(this, Id)) return;
		if (PutInto(Slots, Id, 1) == 0 || PutInto(Bank, Id, 1) == 0) { UE_LOG(LogTemp, Log, TEXT("JEEBCLASS stowed %s from %s"), *ItemName(Id), Where); Id = 0; bMoved = true; }
	};
	for (int32 h = 0; h < NumHotbar; ++h) Stow(Hotbar[h], TEXT("the weapon bar"));
	for (int32 k = 0; k < NumWornKinds; ++k) Stow(Worn[k], TEXT("worn"));
	if (bMoved)
	{
		// the best matching piece in the pack (a wanted kind that this class may equip), else a starter one
		auto TakeFor = [&](int32 Kind, int32 Starter) -> int32
		{
			int32 Best = -1;
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				const int32 Id = Slots[i].Id;
				if (!IsGear(Id) || KindOf(Id) != Kind || !CanEquip(this, Id)) continue;
				if (Best < 0 || VariantOf(Id) > VariantOf(Slots[Best].Id)) Best = i;
			}
			if (Best >= 0) { const int32 Id = Slots[Best].Id; Slots[Best].Id = 0; Slots[Best].Count = 0; Slots[Best].Size = 0; return Id; }
			return Starter;
		};
		const bool bTroll = OwnerIsTroll(this), bWiz = OwnerIsWizard(this);
		auto Hand = [&](int32 H, int32 Kind) { if (Hotbar[H] == 0) { Hotbar[H] = TakeFor(Kind, GearId(Kind, 0)); UE_LOG(LogTemp, Log, TEXT("JEEBCLASS bar %d: %s"), H + 1, *ItemName(Hotbar[H])); } };
		auto Wear = [&](int32 Kind, int32 Style) { if (Worn[Kind] == 0) Worn[Kind] = TakeFor(Kind, ArmourId(Kind, Style, T_Tin)); };
		if (bWiz)
		{
			Hand(0, K_Staff); Hand(1, K_Wand);
			for (int32 K : { K_Helmet, K_Chest, K_Boots }) Wear(K, AS_Wizard);
			if (Worn[K_Book] == 0) Worn[K_Book] = TakeFor(K_Book, GearId(K_Book, 0));
		}
		else if (bTroll)
		{
			Hand(0, K_Club);
			for (int32 K = K_Helmet; K <= K_Boots; ++K) Wear(K, AS_Troll);
			bool bRocks = false;
			for (const FInvSlot& S : Slots) if (IsRock(S.Id)) bRocks = true;
			if (!bRocks) AddInvItem(IdRocks, StartRocks);
		}
		else
		{
			Hand(0, K_Sword); Hand(1, K_Bow);
			bool bArrows = false;
			for (const FInvSlot& S : Slots) if (IsArrow(S.Id)) bArrows = true;
			if (!bArrows) AddInvItem(ArrowId(A_Wooden), StartIronArrows);
			if (Worn[K_Shield] == 0) Worn[K_Shield] = TakeFor(K_Shield, GearId(K_Shield, 0));
			for (int32 K = K_Helmet; K <= K_Boots; ++K) Wear(K, AS_Light);
		}
	}
	if (Hotbar[FMath::Clamp(Selected, 0, NumHotbar - 1)] == 0) for (int32 h = 0; h < NumHotbar; ++h) if (Hotbar[h]) { SetSelected(h); break; }
	if (bMoved) OnGearChanged.Broadcast();
}
