#pragma once

#include "CoreMinimal.h"
#include "SkillComponent.h"
#include "JeebItemData.h"
#include "HitBoxes.h"
#include "JeebTuning.h"
#include "JeebBroomData.h"

// ===================================================================================================
// Everything about items: ids, names, stack sizes, damage and defence numbers, prices, smithing recipes,
// rings and amulets. Shared by the character, the shops and the HUD. The NUMBERS AND TEXT live in the spreadsheets in
// Content/Data (see JeebItemData.h); this file holds the ids and the rules that use them.
//
// TIERS (weakest to strongest; six since 2026-11-04, owner): Tin, Iron, Silver, Gold, Emerald, Diamond, open to everyone.
// Each looks different at a glance: Tiers.csv gives its colours and shine (Metal, Rough). Class legendaries come later.
// Gear needs a skill level to equip (EquipLevel: 1, 10, 20, 30, 40, 50).
// ===================================================================================================
namespace JeebItems
{
	constexpr int32 NumSlots = 24;      // inventory slots (the side panel is 5 x 5: ingots in a fixed top-left cell, then these)
	constexpr int32 NumHotbar = 2;      // the weapon bar (2026-11-03): slot 0 the hand (any weapon or tool but a bow), slot 1 the bow (USkillComponent::Hotbar keeps room for 5: saves)
	constexpr int32 NumTiers = 6;
	enum ETier : int32 { T_Tin, T_Iron, T_Silver, T_Gold, T_Emerald, T_Diamond };
	constexpr int32 MaxPotions = 50;    // potion ids 950..999
	constexpr int32 MaxVariants = 10;   // rings, amulets and capes: the last digit of the id
	inline const FTierRow& TierRow(int32 T) { return Tables().Tiers[FMath::Clamp(T, 0, NumTiers - 1)]; }
	// Which class may use a tier: 0 everyone, 1 knights, 2 trolls, 3 wizards (every tier is 0 for now)
	inline int32 TierClass(int32 T) { return TierRow(T).Class; }
	inline bool KnightCanUseTier(int32 T) { const int32 C = TierClass(T); return C == 0 || C == 1; }
	// The skill level needed to wear or wield a tier
	inline int32 EquipLevel(int32 T) { return TierRow(T).EquipLevel; }
	constexpr int32 NumTiersKnight = NumTiers;   // the tiers a knight can use: all of them; what the smithy and the dictionary list

	// What kind of thing a piece of gear is
	enum EKind : int32
	{
		K_Sword, K_Axe, K_Pickaxe, K_Spear, K_Broadsword, K_BattleAxe, K_Katana, K_Wand, K_Staff, K_Bow, K_Rod,   // the weapon bar
		K_Shield,
		K_Helmet, K_Chest, K_Shoulders, K_Gauntlets, K_Boots,
		K_Cape,
		K_Ring, K_Amulet,
		K_Crest,          // a brush along the helm's crest: worn in a miscellaneous slot like a ring or amulet
		K_Longbow, K_Crossbow,   // (weapons, at the end so that no saved item's number moves)
		K_Club,           // the troll's club (2026-11-19; Class troll in Kinds.csv; fights like the sword)
		K_Book,           // the wizard's spell book (2026-11-21; Class wizard in Kinds.csv): worn in the slot where a knight wears gauntlets
		K_BoneClub,       // the spiked troll club (2026-11-27 bone club; 2026-11-28 the Meshy model is now a wooden club with leather straps and steel spikes, key kept so saves keep working; Class troll in Kinds.csv; held and swung exactly as K_Club)
		K_GoblinClub,     // the goblin club (2026-11-28, Meshy: a goblin lashed to a pole with straps and spikes; Class troll; held and swung exactly as K_Club)
		K_Dagger,         // the dagger (2026-11-28, Meshy; Class all in Kinds.csv; held and swung exactly as the sword, quicker and shorter)
		K_Count
	};

	// Ids: 0 = empty; 1..99 = materials and fish (EItemType + 1); 900..905 = arrows by tier, 906 fire arrows; 950..953 potions;
	// 1000 + kind * 100 + variant = gear (shields also carry a style: 1000 + kind * 100 + style * 10 + tier).
	// The variant is the tier (0-5, see ETier) for weapons and armour, the colour for capes, the particular piece for rings and amulets.
	constexpr int32 IdArrowBase = 900;
	constexpr int32 IdGearBase = 1000;

	inline int32 MaterialId(EItemType T) { return static_cast<int32>(T) + 1; }
	inline bool IsMaterial(int32 Id) { return Id >= 1 && Id < 100; }
	inline EItemType MaterialType(int32 Id) { return static_cast<EItemType>(Id - 1); }
	// Arrows (2026-11-26, owner: Docs/ThursdayList.md item 13): distinct arrows that differ by job, one row each in Content/Data/Arrows.csv (id 900 + row).
	// The rows took over the old tier arrows' numbers so saves keep their counts: tin -> wooden, iron -> broadhead, silver -> bodkin, gold -> heavy,
	// emerald (retired) and diamond -> eagle, fire -> fire. Making them is gated by the Smithing level (the row's Level); anyone may fire any arrow.
	enum EArrow : int32 { A_Wooden = 0, A_Broadhead = 1, A_Bodkin = 2, A_Heavy = 3, A_RetiredEmerald = 4, A_Eagle = 5, A_Fire = 6 };
	inline int32 ArrowId(int32 Row) { return IdArrowBase + Row; }
	constexpr int32 IdFireArrow = IdArrowBase + A_Fire;   // 906
	inline bool IsFireArrow(int32 Id) { return Id == IdFireArrow; }
	inline bool IsArrow(int32 Id) { return Id >= IdArrowBase && Id < IdArrowBase + NumArrowRows; }
	inline int32 ArrowRowOf(int32 Id) { return FMath::Clamp(Id - IdArrowBase, 0, NumArrowRows - 1); }
	inline const FArrowRow& ArrowRow(int32 Row) { static const FArrowRow None; const TArray<FArrowRow>& A = Tables().Arrows; return A.IsValidIndex(Row) ? A[Row] : None; }
	inline const FArrowRow& ArrowRowFor(int32 Id) { return ArrowRow(ArrowRowOf(Id)); }
	inline bool IsRetiredArrow(int32 Id) { return Id == ArrowId(A_RetiredEmerald); }
	// Every arrow there is, in the order the arrow slot steps through them (F) and the smithy lists them: cheapest job first
	inline int32 NumArrowKinds() { return 6; }
	inline int32 ArrowKindId(int32 i) { static const int32 Order[6] = { A_Wooden, A_Broadhead, A_Bodkin, A_Heavy, A_Fire, A_Eagle }; return ArrowId(Order[FMath::Clamp(i, 0, 5)]); }
	// Throwing rocks (2026-11-22, owner): the troll's ammunition in place of the bow and arrows, thrown from the sack in his left hand
	// (KnightCharacterRock.cpp). One kind, stacks to 99 like arrows.
	constexpr int32 IdRocks = 940;
	inline bool IsRock(int32 Id) { return Id == IdRocks; }
	// The torch (2026-11-27, owner: "hold a torch (smithed from coal and wood) ... a general item that lights the way"): any class, smithed at the
	// smithy from coal and logs (Tuning.ini [Light]). L (or Equip on it in the pack) lights one in the free hand; it burns TorchBurnSeconds, then is used up.
	constexpr int32 IdTorch = 941;
	inline bool IsTorch(int32 Id) { return Id == IdTorch; }
	// Flying brooms (2026-11-22, owner): 930 + the row in Brooms.csv (JeebBroomData.h). One to a slot; T calls the best one you carry (wizards only).
	inline bool IsBroom(int32 Id) { return JeebBroom::IsBroomRange(Id) && Id - JeebBroom::IdBase < JeebBroom::NumBrooms(); }
	inline int32 BroomId(int32 Row) { return JeebBroom::IdBase + Row; }
	inline int32 BroomRowOf(int32 Id) { return Id - JeebBroom::IdBase; }
	// Potions: 950 + the row in Potions.csv. The first four rows are swiftness, healing, vigour and radar (the starting pack
	// and the practice pack name them by these numbers).
	constexpr int32 IdPotionBase = 950;
	inline int32 NumPotions() { return Tables().Potions.Num(); }
	enum EPotion : int32 { P_Speed = 0, P_Heal = 1, P_Vigour = 2, P_Radar = 3 };
	inline int32 PotionId(int32 Type) { return IdPotionBase + Type; }
	inline bool IsPotion(int32 Id) { return Id >= IdPotionBase && Id < IdPotionBase + NumPotions(); }
	// Any id in the potion range, even one the table no longer has (saves keep them, so a short table never loses potions)
	inline bool IsPotionRange(int32 Id) { return Id >= IdPotionBase && Id < IdPotionBase + MaxPotions; }
	inline int32 PotionType(int32 Id) { return Id - IdPotionBase; }
	inline const FPotionRow& PotionRow(int32 Type) { static const FPotionRow None; const TArray<FPotionRow>& P = Tables().Potions; return P.IsValidIndex(Type) ? P[Type] : None; }
	inline const TCHAR* PotionName(int32 Type) { return *PotionRow(Type).Name; }
	inline const TCHAR* PotionText(int32 Type) { return *PotionRow(Type).Text; }
	inline float PotionCooldown(int32 Type) { return PotionRow(Type).Cooldown; }
	inline int32 PotionPrice(int32 Type) { return PotionRow(Type).Price; }
	inline int32 GearId(int32 Kind, int32 Variant) { return IdGearBase + Kind * 100 + Variant; }
	inline bool IsGear(int32 Id) { return Id >= IdGearBase; }
	inline int32 KindOf(int32 Id) { return (Id - IdGearBase) / 100; }
	inline int32 VariantOf(int32 Id) { return (Id - IdGearBase) % 10; }   // the tier (or cape colour, or which ring)
	// Kinds taken out of the game (owner): never sold, smithed or handed out; any already owned turn into a sword of the same tier when a save loads. The katana since 2026-11-12.
	inline bool IsRetiredKind(int32 K) { return K == 6; }   // (K_Katana; the number, since EKind is declared below)
	// Shields come in three styles: 0 kite (the all-rounder), 1 round (a smaller guard that recovers twice as fast, and you move
	// quicker behind it), 2 tower (a guard half as big again, but slower to move behind)
	constexpr int32 NumShieldStyles = 3;
	inline int32 StyleOf(int32 Id) { return ((Id - IdGearBase) % 100) / 10; }
	inline int32 ShieldId(int32 Style, int32 Tier) { return IdGearBase + 11 * 100 + Style * 10 + Tier; }   // 11 = K_Shield
	// The wizard's off-hand items (2026-11-22, owner: "a glowing crystal ball ... an item that can be used in the book slot ... a wizard pipe to be another option
	// for this slot"): all are K_Book gear, told apart by the style digit as shields' and armour's are; the tier digit is their tier (the orb's strength).
	// Every one is held in his left hand (AKnightCharacter::UpdateWizardBook): 0 the spell book, open; 1 a crystal ball floating over the palm; 2 a pipe.
	enum EWizOff { WO_Book = 0, WO_Ball = 1, WO_Pipe = 2 };
	constexpr int32 NumWizOffStyles = 3;
	inline int32 WizOffId(int32 Style, int32 Tier) { return IdGearBase + K_Book * 100 + Style * 10 + Tier; }
	inline const TCHAR* WizOffName(int32 Style) { return Style == WO_Ball ? TEXT("Crystal Ball") : Style == WO_Pipe ? TEXT("Wizard Pipe") : TEXT("Spell Book"); }
	inline const FShieldStyleRow& ShieldStyleRow(int32 Style) { return Tables().ShieldStyles[FMath::Clamp(Style, 0, NumShieldStyles - 1)]; }
	inline const TCHAR* ShieldStyleName(int32 Style) { return *ShieldStyleRow(Style).Name; }
	inline float ShieldGuardMul(int32 Style) { return ShieldStyleRow(Style).GuardMul; }
	inline float ShieldMoveMul(int32 Style) { return ShieldStyleRow(Style).MoveMul; }
	inline float ShieldRecoverDelay(int32 Style) { return ShieldStyleRow(Style).RecoverDelay; }
	inline int32 TierOf(int32 Id) { return IsArrow(Id) ? 0 : VariantOf(Id); }   // (arrows have no tier since 2026-11-26)
	// Armour comes in three styles too (2026-11-03), packed the same way (variant = style x 10 + tier): 0 classic (the gold
	// armour model; every armour id before the styles is classic), 1 light (the crusader tunic: lighter, stops less), 2 heavy
	// (the original knight: stops more, heavier). Every tier comes in every style; the tier is only the colour. ArmourStyles.csv.
	// 3 Dark Plate (2026-11-21): its own model (/Game/DarkPlate, Tools/BuildDarkPlate.ps1), one colour whatever the tier; the tier still sets its numbers.
	// Only the Test kit hands it out for now: stores, loot and new characters roll among the first NumRolledArmourStyles.
	constexpr int32 NumArmourStyles = 6;
	constexpr int32 NumRolledArmourStyles = 3;
	enum EArmourStyle : int32 { AS_Classic, AS_Light, AS_Heavy, AS_Dark, AS_Wizard, AS_Troll };   // (AS_Troll, 2026-11-22: the troll's own iron, leather and fur set, his model only; only trolls wear it and trolls wear nothing else)
	// (AS_Wizard below)   // (AS_Wizard, 2026-11-21: the wizard's hat, robe and boots; no gauntlets or shoulders; only wizards wear it and wizards wear nothing else)
	// Light (the tunic) has no shoulder piece (owner, 2026-11-03: its sleeves are part of the chest): a style that has no piece
	// for a slot is never made; asked for anyway (an old save, a random roll), the Classic piece is made instead.
	inline bool StyleHasPiece(int32 Kind, int32 Style) { return !(Kind == K_Shoulders && Style == AS_Light) && !(Style == AS_Wizard && (Kind == K_Shoulders || Kind == K_Gauntlets)); }
	// KNIGHT'S ARMOR (owner, 2026-11-26): the knight's coloured armour tiers are gone. Every knight piece (Classic, Light or Heavy, any tier) is one
	// Knight's Armor piece: Classic style, the Silver tier's look (ArmourStyles.csv row 0 scales its numbers to about the old steel rank's), worn from
	// level 1. Dark Plate, the wizard's and the troll's sets keep their own styles and tiers. KnightArmourId is that one piece for a slot.
	inline bool IsKnightStyle(int32 Style) { return Style == AS_Classic || Style == AS_Light || Style == AS_Heavy; }
	inline int32 KnightArmourId(int32 Kind) { return IdGearBase + Kind * 100 + AS_Classic * 10 + T_Silver; }
	inline int32 ArmourId(int32 Kind, int32 Style, int32 Tier) { Style = FMath::Clamp(Style, 0, NumArmourStyles - 1); if (IsKnightStyle(Style)) return KnightArmourId(Kind); if (!StyleHasPiece(Kind, Style)) Style = AS_Classic; return IdGearBase + Kind * 100 + Style * 10 + Tier; }
	inline bool IsKnightArmour(int32 Id) { return IsGear(Id) && KindOf(Id) >= K_Helmet && KindOf(Id) <= K_Boots && IsKnightStyle(((Id - IdGearBase) % 100) / 10); }
	// Kinds and pieces taken out of the game (owner): any already owned change when a save loads. The katana (since 2026-11-12) becomes a sword of its tier;
	// the retired emerald arrows eagle arrows; every old knight armour piece (2026-11-26) Knight's Armor.
	inline int32 ReplaceRetired(int32 Id) { if (IsRetiredArrow(Id)) return ArrowId(A_Eagle); if (IsKnightArmour(Id)) return KnightArmourId(KindOf(Id)); return (IsGear(Id) && IsRetiredKind(KindOf(Id))) ? GearId(0, VariantOf(Id)) : Id; }   // (0 = K_Sword)
	inline const FArmourStyleRow& ArmourStyleRow(int32 Style) { return Tables().ArmourStyles[FMath::Clamp(Style, 0, NumArmourStyles - 1)]; }
	inline int32 FullVariant(int32 Id) { return (Id - IdGearBase) % 100; }   // style x 10 + tier (what the price, weight and protection of a piece need)

	inline bool IsWeaponKind(int32 K) { return (K >= K_Sword && K <= K_Rod) || K == K_Longbow || K == K_Crossbow || K == K_Club || K == K_BoneClub || K == K_GoblinClub || K == K_Dagger; }
	inline bool IsClubKind(int32 K) { return K == K_Club || K == K_BoneClub || K == K_GoblinClub; }   // (the troll's clubs: the wooden and the bone club hold, swing and block alike)
	inline bool IsDrawnBow(int32 K) { return K == K_Bow || K == K_Longbow; }            // a string pulled back by hand, as far as you like
	inline bool IsShooter(int32 K) { return IsDrawnBow(K) || K == K_Crossbow; }          // shoots arrows from the arrow slot
	// Everything with a blade or a point plays the sword's moves (owner, 2026-11-05: until they have their own), each with hit boxes as long as it reaches
	inline bool FightsLikeSword(int32 K) { return K == K_Sword || K == K_Dagger || K == K_Broadsword || K == K_Katana || K == K_BattleAxe || K == K_Spear || K == K_Axe || K == K_Pickaxe || K == K_Rod || K == K_Club || K == K_BoneClub || K == K_GoblinClub; }
	// Which weapon bar slot a weapon or tool goes in: the bow slot (1) for bows, the hand slot (0) for everything else
	inline int32 BarSlotFor(int32 K) { return IsShooter(K) ? 1 : 0; }
	// (2026-11-22, owner: bows are taken from knights and wizards. Both bar slots now take any weapon or tool: a knight's two weapons, a
	// wizard's staff and wand. A bow still only fits slot 1, for the troll's own rules.)
	inline bool FitsBarSlot(int32 H, int32 Id) { return Id == 0 || (IsGear(Id) && IsWeaponKind(KindOf(Id)) && (!IsShooter(KindOf(Id)) || H == 1)); }
	inline bool IsArmorKind(int32 K) { return K >= K_Helmet && K <= K_Boots; }
	inline bool IsAccessoryKind(int32 K) { return K == K_Ring || K == K_Amulet || K == K_Crest; }

	inline const FKindRow& KindRow(int32 K) { return Tables().Kinds[FMath::Clamp(K, 0, K_Count - 1)]; }
	// Two-handed weapons cannot be used with a shield
	inline bool AllowsShield(int32 K) { return !KindRow(K).bTwoHanded; }
	inline int32 KindClass(int32 K) { return KindRow(K).Class; }   // 0 all, 1 knight, 2 troll, 3 wizard (Kinds.csv Class; looks only for now)

	inline const FMaterialRow& MaterialRow(EItemType T) { const TArray<FMaterialRow>& M = Tables().Materials; return M[FMath::Clamp(static_cast<int32>(T), 0, M.Num() - 1)]; }
	inline int32 StackSize(int32 Id)
	{
		if (IsArrow(Id) || IsRock(Id)) return 99;   // (owner, 2026-11-01; was 30)
		if (IsTorch(Id)) return 10;
		if (IsPotionRange(Id)) return IsPotion(Id) ? PotionRow(PotionType(Id)).StackSize : 10;
		if (!IsMaterial(Id)) return 1;
		return MaterialRow(MaterialType(Id)).StackSize;
	}

	// Ingots paid by the store for one unit
	inline int32 SellValue(EItemType T) { return MaterialRow(T).SellValue; }
	inline const TCHAR* MaterialName(EItemType T) { return *MaterialRow(T).Name; }
	inline bool IsOreOrGem(EItemType T) { const int32 G = MaterialRow(T).Group; return G == MG_Ore || G == MG_Gem; }
	inline bool IsGem(EItemType T) { return MaterialRow(T).Group == MG_Gem; }
	// The colour of an ore's lumps or a gem's crystals (rocks, icons, dropped stacks)
	inline FLinearColor OreColor(EItemType T) { return MaterialRow(T).Color; }

	// ---------------------------------------------------------------- vaulted (owner, 2026-11-26/27)
	// "Vaulted" items stay in the files (and in saves: what a player owns keeps working) but are off in the game: no shop sells them, no drop, loot,
	// satchel, rock or recipe makes them. The Vaulted column of Kinds.csv, Tiers.csv, ArmourStyles.csv, Materials.csv and Arrows.csv says which.
	// Gear is vaulted when its kind, its tier or (armour) its style is. Potions are never vaulted (Docs/PotionVault.md lists them for the owner).
	inline bool IsVaulted(int32 Id)
	{
		if (Id <= 0) return false;
		if (IsMaterial(Id)) return Tables().Materials.IsValidIndex(Id - 1) && MaterialRow(MaterialType(Id)).bVaulted;
		if (IsArrow(Id)) return IsRetiredArrow(Id) || ArrowRowFor(Id).bVaulted;
		if (!IsGear(Id)) return false;
		const int32 K = KindOf(Id);
		if (K < 0 || K >= K_Count) return true;
		if (IsRetiredKind(K) || KindRow(K).bVaulted) return true;
		if (IsAccessoryKind(K)) return false;
		if (IsArmorKind(K) && ArmourStyleRow(StyleOf(Id)).bVaulted) return true;
		return TierRow(VariantOf(Id)).bVaulted;
	}
	inline bool InGame(int32 Id) { return !IsVaulted(Id); }
	inline bool IsTierInGame(int32 T) { return !TierRow(T).bVaulted; }
	// The tiers in the game, weakest first (Bronze, Steel, Silver since the metals rework)
	inline TArray<int32> GameTiers() { TArray<int32> A; for (int32 T = 0; T < NumTiers; ++T) if (IsTierInGame(T)) A.Add(T); if (A.Num() == 0) A.Add(0); return A; }
	inline int32 TopGameTier() { return GameTiers().Last(); }
	// Bars (2026-11-27, the metals rework): smelted at the smithy (EInvOp::Smelt), one each of two ores (Materials.csv Smelt1, Smelt2)
	inline bool IsBar(EItemType T) { return MaterialRow(T).bSmelted; }
	inline TArray<EItemType> Bars() { TArray<EItemType> A; for (int32 m = 0; m < Tables().Materials.Num(); ++m) { const EItemType T = static_cast<EItemType>(m); if (IsBar(T) && !MaterialRow(T).bVaulted) A.Add(T); } return A; }

	// ---------------------------------------------------------------- names
	inline const TCHAR* TierName(int32 T) { return *TierRow(T).Name; }
	inline const TCHAR* KindName(int32 K) { return *KindRow(K).Name; }
	// Capes (an ordinary item since 2026-11-03; they showed the PvP rank before): the variant is the tier, its colour that
	// tier's CapeColor (Tiers.csv). Just for looks: no defence, no weight.
	inline FLinearColor CapeColor(int32 Rank) { return TierRow(Rank).CapeColor; }

	// Rings and amulets (and the helm brush)
	inline int32 NumRings() { return Tables().Rings.Num(); }
	inline int32 NumAmulets() { return Tables().Amulets.Num(); }
	inline const FAccessoryRow& AccessoryRow(int32 K, int32 V)
	{
		static const FAccessoryRow None;
		const FItemTables& T = Tables();
		if (K == K_Crest) return T.Crest;
		const TArray<FAccessoryRow>& A = (K == K_Ring) ? T.Rings : T.Amulets;
		return A.IsValidIndex(V) ? A[V] : None;
	}
	inline const TCHAR* AccessoryName(int32 K, int32 V) { return *AccessoryRow(K, V).Name; }

	inline FString ItemName(int32 Id)
	{
		if (IsFireArrow(Id)) return TEXT("Fire Arrows");
		if (IsRock(Id)) return TEXT("Throwing Rocks");
		if (IsTorch(Id)) return TEXT("Torch");
		if (IsBroom(Id)) return JeebBroom::Row(BroomRowOf(Id)).Name;
		if (IsArrow(Id)) return ArrowRowFor(Id).Name;
		if (IsPotion(Id)) return PotionName(PotionType(Id));
		if (IsMaterial(Id) && Tables().Materials.IsValidIndex(Id - 1)) return MaterialName(MaterialType(Id));   // (the wall's prompt names ores and fish too)
		if (!IsGear(Id)) return FString();
		const int32 K = KindOf(Id), V = VariantOf(Id);
		if (K == K_Cape) return FString::Printf(TEXT("%s Cape"), TierName(V));
		if (K == K_Shield) return FString::Printf(TEXT("%s %s"), TierName(V), ShieldStyleName(StyleOf(Id)));
		if (K == K_Book) return FString::Printf(TEXT("%s %s"), TierName(V), WizOffName(StyleOf(Id)));   // (spell book, crystal ball or pipe)
		if (IsAccessoryKind(K)) return AccessoryName(K, V);
		if (IsArmorKind(K) && StyleOf(Id) == AS_Wizard) return FString::Printf(TEXT("%s Wizard %s"), TierName(V), K == K_Helmet ? TEXT("Hat") : K == K_Chest ? TEXT("Robe") : TEXT("Boots"));
		if (IsArmorKind(K) && StyleOf(Id) == AS_Classic) return FString::Printf(TEXT("%s %s"), *ArmourStyleRow(AS_Classic).Name, KindName(K));   // "Knight's Armor Helmet" (one look, 2026-11-26)
		if (IsArmorKind(K) && StyleOf(Id) != AS_Classic) return FString::Printf(TEXT("%s %s %s"), TierName(V), *ArmourStyleRow(StyleOf(Id)).Name, KindName(K));   // "Iron Light Helmet"
		return FString::Printf(TEXT("%s %s"), TierName(V), KindName(K));
	}

	// ---------------------------------------------------------------- tier colours (Tiers.csv)
	// Roles follow EArmorRole: Plate, Under, Trim, Cloth, Accent, Leather, BootBody.
	inline FLinearColor Palette(int32 T, int32 Role) { return TierRow(T).Palette[FMath::Clamp(Role, 0, 6)]; }
	// An arrow's head and feathers (Arrows.csv Head and Feather; a Head above 1 glows: the fire arrow), flying, nocked, in the quiver and in the icon
	inline FLinearColor ArrowTipColor(int32 Id) { return ArrowRowFor(Id).Head; }
	inline FLinearColor ArrowFeatherColor(int32 Id) { return ArrowRowFor(Id).Feather; }
	inline FLinearColor GemColor(int32 T) { return TierRow(T).Gem; }
	// Shine (Tiers.csv Metal, Rough; owner, 2026-11-04): tin and iron have none, the other four shine
	inline float TierMetal(int32 T) { return TierRow(T).Metal; }
	inline float TierRough(int32 T) { return TierRow(T).Rough; }
	inline bool TierIsMetal(int32 T) { return TierMetal(T) > 0.5f; }

	// ---------------------------------------------------------------- weapon and armour numbers (Kinds.csv, Tiers.csv)
	// Damage is a range: every hit is a random whole number from Min to Max.
	struct FWeaponBase { int32 Min, Max; float Range; float Cooldown; };
	// Numbers are for TIN, the lowest tier; better tiers add steps (TierSteps).
	inline FWeaponBase WeaponBase(int32 K) { const FKindRow& R = KindRow(K); return { R.DamageMin, R.DamageMax, R.Range, R.Cooldown }; }
	inline float TierMult(int32 T) { return TierRow(T).DefenceMult; }
	// How many damage steps a tier adds (narrow gaps, so skill can beat a tier of gear; the three legendaries are equal)
	inline float TierSteps(int32 T) { return TierRow(T).DamageSteps; }
	// Each step adds to both ends of the range: a quarter of the weapon's tin range
	// (sword, a step is 5: tin 8-12, iron 13-17, silver 19-23, gold 25-29, emerald 30-34, diamond 35-39).
	inline int32 TierStep(int32 K)
	{
		const FWeaponBase B = WeaponBase(K);
		return FMath::Max(1, FMath::RoundToInt((B.Min + B.Max) * 0.25f));
	}
	// Plain damage range of a weapon (before rings, amulets and skill). Bows add the arrow's steps fully (Arrows.csv Steps) and the bow tier's by half.
	inline void WeaponDamage(int32 K, int32 T, int32& OutMin, int32& OutMax, int32 ArrowRowForBow = 0)
	{
		const FWeaponBase B = WeaponBase(K);
		const float Steps = IsShooter(K) ? (ArrowRow(ArrowRowForBow).Steps + 0.5f * TierSteps(T)) : TierSteps(T);
		const int32 Add = FMath::RoundToInt(TierStep(K) * Steps);
		OutMin = B.Min + Add;
		OutMax = B.Max + Add;
	}
	// Which skill a weapon trains and is boosted by
	inline ESkillType CombatSkillFor(int32 K)
	{
		if (IsShooter(K)) return ESkillType::Archery;
		if (K == K_Wand || K == K_Staff) return ESkillType::Magic;
		return ESkillType::Attack;
	}
	// Defence points of a shield (flat damage blocked) or armour piece (adds to the total)
	inline int32 DefenseOf(int32 K, int32 T) { return FMath::RoundToInt(KindRow(K).Defence * TierMult(T)); }
	// Shields (owner, 2026-11-06): a shield has health. Its tier's ShieldHealth x its style's GuardMul: a gold kite shield 200. Holding it up costs Tuning.ini ShieldDrainPerSecond whatever the
	// shield, a blow on it costs its damage one for one, and it heals by the holder's Defence level (ShieldHeal). The shield's size never changes.
	inline float ShieldHealth(int32 ShieldItemId)
	{
		if (!IsGear(ShieldItemId) || KindOf(ShieldItemId) != K_Shield) return 0.f;
		return TierRow(VariantOf(ShieldItemId)).ShieldHealth * FMath::Max(0.1f, ShieldGuardMul(StyleOf(ShieldItemId)));
	}
	// The number a shield shows (badges, tooltips, the store)
	inline int32 ShieldGuard(int32 ShieldItemId) { return FMath::RoundToInt(ShieldHealth(ShieldItemId)); }
	static_assert(K_Shield == 11, "ShieldId assumes the shield is kind 11");
	// Health a second it heals, lowered: by the Defence level (the two ends: Tuning.ini [Guard]) x the style's HealMul
	inline float ShieldHeal(int32 DefenceLevel, int32 Style) { return FMath::Lerp(JeebTune::V().ShieldHealAtLevel1, JeebTune::V().ShieldHealAtLevel99, USkillComponent::PowerBlend(DefenceLevel)) * ShieldStyleRow(Style).HealMul; }
	inline float ShieldWeight(int32 ShieldItemId) { return ShieldStyleRow(StyleOf(ShieldItemId)).Weight * TierRow(VariantOf(ShieldItemId)).WeightMult; }
	// Boots: stamina comes back faster and drains slower
	inline float BootStaminaMult(int32 T) { return TierRow(T).BootStamina; }
	// Tools make gathering faster: 1.0 for a tin tool, down to 0.6 for a diamond one
	inline float ToolTimeMult(int32 T) { const float Top = TierSteps(T_Diamond); return Top > 0.f ? 1.f - 0.4f * TierSteps(T) / Top : 1.f; }

	// ---------------------------------------------------------------- rings and amulets (Accessories.csv)
	inline FMods AccessoryMods(int32 K, int32 V) { return AccessoryRow(K, V).Mods; }
	inline const TCHAR* AccessoryText(int32 K, int32 V) { return *AccessoryRow(K, V).Text; }
	// Turn a plain damage range into the range with rings and amulets
	inline void ApplyAttackMods(const FMods& M, int32& Min, int32& Max)
	{
		Min = FMath::Max(1, FMath::RoundToInt(Min * M.AttackMul) + M.FloorDelta);
		Max = FMath::Max(Min, FMath::RoundToInt(Max * M.AttackMul) + M.CeilDelta);
	}

	// ---------------------------------------------------------------- prices (ingots)
	// The store sells tin and iron gear, and now and then a silver piece. Better has to be smithed.
	inline int32 BaseBuyPrice(int32 K) { return KindRow(K).BuyPrice; }
	inline float TierPriceMult(int32 T) { return TierRow(T).PriceMult; }
	inline int32 AccessoryPrice(int32 K, int32 V) { return AccessoryRow(K, V).Price; }
	constexpr int32 StoreMaxTier = T_Iron;   // what the store normally sells
	// Variant: the tier, or for armour style x 10 + tier (FullVariant), so a style's PriceMul counts
	inline int32 BuyPrice(int32 K, int32 Variant)
	{
		if (IsAccessoryKind(K)) return AccessoryPrice(K, Variant);
		const float StyleMul = IsArmorKind(K) ? ArmourStyleRow(Variant / 10).PriceMul : 1.f;
		return FMath::Max(1, FMath::RoundToInt(BaseBuyPrice(K) * TierPriceMult(Variant % 10) * StyleMul));
	}
	constexpr int32 ArrowBundle = 10;
	inline int32 ArrowBundlePrice(int32 Row) { return FMath::Max(1, ArrowRow(Row).Price); }

	// ---------------------------------------------------------------- smithing (Kinds.csv Mass and SmithExtraLevel, Tiers.csv)
	// How much raw material a piece takes ("mass"), and which materials each tier uses (2026-10-30):
	//   Tin: tin ore.  Iron: iron ore.  Silver: silver ore.  Gold: gold ore.
	//   Emerald / Diamond: their gem + gold ore.
	inline bool CanSmith(int32 K) { return IsWeaponKind(K) || K == K_Shield || IsArmorKind(K); }
	inline int32 Mass(int32 K) { return KindRow(K).Mass; }
	// A recipe: up to two materials (Num 0 = unused), the Smithing level it needs and the XP it gives
	struct FRecipe { EItemType Mat[2] = { EItemType::TinOre, EItemType::TinOre }; int32 Num[2] = { 0, 0 }; int32 Level = 1; int32 XP = 0; };
	// ArmourStyle: armour only; the style's WeightMul scales the mass (a light piece takes less metal, a heavy one more)
	inline FRecipe SmithRecipe(int32 K, int32 T, bool bArrows = false, int32 ArmourStyle = 0)
	{
		FRecipe R;
		const FTierRow& TR = TierRow(T);
		const int32 M = bArrows ? 2 : IsArmorKind(K) ? FMath::Max(1, FMath::CeilToInt(Mass(K) * ArmourStyleRow(ArmourStyle).WeightMul - 0.001f)) : Mass(K);   // arrows: a bundle of 10 costs 2 mass
		for (int32 i = 0; i < 2; ++i)
		{
			R.Mat[i] = TR.Mat[i];
			R.Num[i] = TR.Share[i] > 0.f ? FMath::Max(1, FMath::CeilToInt(M * TR.Share[i] - 0.001f)) : 0;
		}
		R.Level = TR.SmithLevel + ((T == T_Tin || bArrows) ? 0 : KindRow(K).SmithExtraLevel);
		R.XP = M * TR.SmithXP;
		return R;
	}
	// An arrow bundle (ArrowBundle of them) at the smithy: up to three materials, the row's Smithing level and XP (Arrows.csv)
	struct FArrowRecipe { EItemType Mat[3] = { EItemType::Logs, EItemType::Logs, EItemType::Logs }; int32 Num[3] = { 0, 0, 0 }; int32 Level = 1; int32 XP = 0; };
	inline FArrowRecipe ArrowRecipe(int32 Row)
	{
		const FArrowRow& A = ArrowRow(Row);
		FArrowRecipe R;
		for (int32 i = 0; i < 3; ++i) { R.Mat[i] = A.Mat[i]; R.Num[i] = A.Num[i]; }
		R.Level = A.Level; R.XP = A.XP;
		return R;
	}
	inline bool CanSmithArrow(int32 Row) { return Row >= 0 && Row < NumArrowRows && !IsRetiredArrow(ArrowId(Row)) && ArrowRow(Row).Level > 0; }
	// One line on what an arrow is for, from its numbers (the smithy and tooltips)
	inline FString ArrowJob(int32 Row)
	{
		const FArrowRow& A = ArrowRow(Row);
		TArray<FString> P;
		if (A.AnimalMul > 1.01f) P.Add(FString::Printf(TEXT("x%.1f vs animals"), A.AnimalMul));
		if (A.Pierce > 0.01f) P.Add(FString::Printf(TEXT("pierces %d%% of armour"), FMath::RoundToInt(A.Pierce * 100.f)));
		if (A.Knock > 0.f) P.Add(TEXT("knocks back"));
		if (A.Burn > 0.f) P.Add(FString::Printf(TEXT("burns for %d"), FMath::RoundToInt(A.Burn)));
		if (A.SpeedMul > 1.01f) P.Add(TEXT("flies faster"));
		else if (A.SpeedMul < 0.99f) P.Add(TEXT("flies slower"));
		if (P.Num() == 0) P.Add(TEXT("cheap and plain"));
		return FString::Join(P, TEXT(", "));
	}

	// Levels needed to gather things (Materials.csv GatherLevel), and Fishing XP per catch
	inline int32 MiningLevelFor(EItemType T) { return MaterialRow(T).GatherLevel; }
	inline int32 WoodcuttingLevelFor(EItemType T) { return MaterialRow(T).GatherLevel; }
	inline int32 FishingLevelFor(EItemType T) { return MaterialRow(T).GatherLevel; }
	inline int32 FishXP(EItemType T) { return MaterialRow(T).FishXP; }

	// ---------------------------------------------------------------- equipping: level gates (2026-10-30)
	// Weapons need their combat skill (Attack; Archery for bows; Magic for wands and staffs); the gathering tools need their
	// gathering skill (axe Woodcutting, pickaxe Mining, fishing pole Fishing); armour and shields need Defence.
	inline ESkillType EquipSkill(int32 Kind)
	{
		switch (Kind)
		{
		case K_Axe:     return ESkillType::Woodcutting;
		case K_Pickaxe: return ESkillType::Mining;
		case K_Rod:     return ESkillType::Fishing;
		case K_Bow: case K_Longbow: case K_Crossbow: return ESkillType::Archery;
		case K_Wand: case K_Staff: return ESkillType::Magic;
		default:        return IsWeaponKind(Kind) ? ESkillType::Attack : ESkillType::Defense;
		}
	}
	inline const TCHAR* SkillNameOf(ESkillType S)
	{
		static const TCHAR* N[] = { TEXT("Mining"), TEXT("Woodcutting"), TEXT("Smithing"), TEXT("Fishing"), TEXT("Attack"), TEXT("Defence"), TEXT("Archery"), TEXT("Magic"), TEXT("Lockpicking"), TEXT("Climbing") };
		return N[FMath::Clamp(static_cast<int32>(S), 0, int32(UE_ARRAY_COUNT(N)) - 1)];
	}
	// (2026-11-19) Is this pack a playable troll's? (KnightCharacterTroll.cpp)
	bool OwnerIsTroll(const USkillComponent* S);
	bool OwnerIsWizard(const USkillComponent* S);   // (2026-11-21, KnightCharacterWizard.cpp)
	// Which class an item belongs to (2026-11-24, owner: each class holds only its own gear): 0 every class (materials, potions, ingots, capes, rings,
	// amulets, the helm brush, and every tool or weapon whose Kinds.csv Class is "all"), 1 knight, 2 troll, 3 wizard. Only EQUIPPING is gated by it
	// (CanEquip); picking up, carrying and banking any item is fine. Weapons come from Kinds.csv's Class column; armour from its style (the wizard's
	// and troll's sets are theirs, every other style the knight's); shields, arrows and fire arrows are the knight's, rocks the troll's, brooms and the book the wizard's.
	inline int32 ItemClass(int32 Id)
	{
		if (IsArrow(Id)) return 1;
		if (IsRock(Id)) return 2;
		if (IsBroom(Id)) return 3;
		if (!IsGear(Id)) return 0;
		const int32 K = KindOf(Id);
		if (K == K_Shield) return 1;
		if (IsArmorKind(K)) return StyleOf(Id) == AS_Wizard ? 3 : StyleOf(Id) == AS_Troll ? 2 : 1;
		if (K == K_Book) return 3;
		return KindClass(K);
	}
	inline int32 OwnerClass(const USkillComponent* S) { return OwnerIsWizard(S) ? 3 : OwnerIsTroll(S) ? 2 : 1; }
	// Can this player wear or wield this item? If not, OutWhy says why. (Capes, rings, amulets and the brush have no gate.)
	inline bool CanEquip(const USkillComponent* S, int32 Id, FString* OutWhy = nullptr)
	{
		if (!IsGear(Id)) return true;
		const int32 K = KindOf(Id);
		{
			const int32 IC = ItemClass(Id), Me = OwnerClass(S);
			if (IC != 0 && IC != Me)
			{
				if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is made for %ss. A %s can't use it."), *ItemName(Id), IC == 1 ? TEXT("knight") : IC == 2 ? TEXT("troll") : TEXT("wizard"), Me == 1 ? TEXT("knight") : Me == 2 ? TEXT("troll") : TEXT("wizard"));
				return false;
			}
		}
		// The wizard (2026-11-21): the spell book and the wizard's hat, robe and boots are his alone; he wears no other armour and no shield
		// (his guard is the orb), and wields wizards' and everyone's weapons. Unequipping never asks here.
		const bool bWizard = OwnerIsWizard(S);
		const bool bWizardGear = K == K_Book || (IsArmorKind(K) && StyleOf(Id) == AS_Wizard);
		if (bWizardGear && !bWizard)
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is made for wizards."), *ItemName(Id));
			return false;
		}
		if (bWizard && !bWizardGear && (IsArmorKind(K) || K == K_Shield || (IsWeaponKind(K) && KindClass(K) != 0 && KindClass(K) != 3)))
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is not made for wizards."), *ItemName(Id));
			return false;
		}
		if (IsShooter(K) && (bWizard || OwnerIsTroll(S)))   // (owner 2026-11-22: bows are the knight's alone; wizards and trolls don't use them)
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is a knight's weapon: wizards and trolls don't use bows."), *ItemName(Id));
			return false;
		}
		if (K == K_Book) return true;
		// The troll's own armour (2026-11-22): his model alone wears it, and he wears no other armour (the knight's plates don't fit him)
		if (IsArmorKind(K) && (StyleOf(Id) == AS_Troll) != OwnerIsTroll(S))
		{
			if (OutWhy) *OutWhy = StyleOf(Id) == AS_Troll ? FString::Printf(TEXT("%s is made for trolls."), *ItemName(Id)) : FString::Printf(TEXT("%s doesn't fit a troll. Trolls wear troll armour."), *ItemName(Id));
			return false;
		}
		if (!IsWeaponKind(K) && !IsArmorKind(K) && K != K_Shield) return true;
		// (class switches, 2026-11-22: a knight doesn't carry the troll's club or the wizard's staff and wand; they stay in his pack)
		if (IsWeaponKind(K) && !bWizard && !OwnerIsTroll(S) && (KindClass(K) == 2 || KindClass(K) == 3))
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is made for %s. A knight can't use it."), *ItemName(Id), KindClass(K) == 2 ? TEXT("trolls") : TEXT("wizards"));
			return false;
		}
		const int32 T = VariantOf(Id);
		// The playable troll (2026-11-19): only troll-class and "all" gear (Kinds.csv Class), and only common or troll tiers. Knights are not held to their class yet.
		// (an old save's sword or other knight's gear stays where it is and can still be taken off: unequipping never asks here)
		if (OwnerIsTroll(S))
		{
			const int32 Cls = KindClass(K);
			if (Cls != 0 && Cls != 2)
			{
				if (OutWhy) *OutWhy = FString::Printf(TEXT("%s is made for %s. A troll can't use it."), *ItemName(Id), Cls == 3 ? TEXT("wizards") : TEXT("knights"));
				return false;
			}
			if (TierClass(T) != 0 && TierClass(T) != 2)
			{
				if (OutWhy) *OutWhy = FString::Printf(TEXT("%s gear is made for %s. A troll can't use it."), TierName(T), TierClass(T) == 1 ? TEXT("knights") : TEXT("wizards"));
				return false;
			}
		}
		else if (!KnightCanUseTier(T))
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("%s gear is made for %s. A knight can't use it."), TierName(T), TierClass(T) == 2 ? TEXT("trolls") : TEXT("wizards"));
			return false;
		}
		const ESkillType Sk = EquipSkill(K);
		const int32 Need = (IsArmorKind(K) && StyleOf(Id) == AS_Classic) ? 1 : EquipLevel(T);   // (Knight's Armor: worn from level 1, owner 2026-11-26)
		if (S && S->GetLevel(Sk) < Need)
		{
			if (OutWhy) *OutWhy = FString::Printf(TEXT("You need %s level %d to use %s."), SkillNameOf(Sk), Need, *ItemName(Id));
			return false;
		}
		return true;
	}
	// ---------------------------------------------------------------- selling gear back
	inline int32 GearSellPrice(int32 Id)
	{
		if (IsArrow(Id) || IsRock(Id)) return 1;
		if (IsTorch(Id)) return 3;
		if (IsBroom(Id)) return FMath::Max(1, JeebBroom::Row(BroomRowOf(Id)).Price / 2);
		if (!IsGear(Id)) return 0;
		return FMath::Max(1, BuyPrice(KindOf(Id), IsArmorKind(KindOf(Id)) ? FullVariant(Id) : VariantOf(Id)) / 2);
	}

	// ---------------------------------------------------------------- what you carry adds up
	inline FMods CombinedMods(const USkillComponent* S)
	{
		FMods M;
		if (!S) return M;
		const int32 Ids[3] = { S->Worn[K_Ring], S->RingB, S->Worn[K_Amulet] };
		for (int32 Id : Ids)
		{
			if (Id == 0) continue;
			const FMods A = AccessoryMods(KindOf(Id), VariantOf(Id));
			M.AttackMul *= A.AttackMul;
			M.DefenseMul *= A.DefenseMul;
			M.CritChance += A.CritChance;
			M.FloorDelta += A.FloorDelta;
			M.CeilDelta += A.CeilDelta;
			M.bWild = M.bWild || A.bWild;
			M.MaxHealthBonus += A.MaxHealthBonus;
			M.SpeedMul *= A.SpeedMul;
		}
		return M;
	}
	// ---------------------------------------------------------------- armour by body part (owner, 2026-11-02)
	// A blow that lands on the body goes through the piece covering where it hit (JeebHit::EZone): helmet the head, chestplate
	// the body, shoulders the upper arms, gauntlets the forearms and hands, boots the legs. That piece's tier says how much of the
	// blow gets through (Tiers.csv ArmourTakes: Tin 80%, down to 50% for a legendary). Rings and amulets with a defence bonus
	// cut the part that is stopped further, but never below MinTake: even the best armour lets half of a blow through.
	// The damage number shows what got through.
	inline float MinTake() { return JeebTune::V().MinTake; }   // (Tuning.ini [Armour])
	inline int32 ZoneArmour(uint8 Zone)
	{
		switch (Zone)
		{
		case JeebHit::Z_Head:     return K_Helmet;
		case JeebHit::Z_UpperArm: return K_Shoulders;
		case JeebHit::Z_Forearm:  return K_Gauntlets;
		case JeebHit::Z_Leg:      return K_Boots;
		default:                  return K_Chest;
		}
	}
	// What one piece lets through, with a defence multiplier from rings (1 = none). Variant: the tier, or for armour
	// style x 10 + tier (the style's StopMul scales what the tier stops). MinTake caps only what the rings add (2026-11-03):
	// a heavy piece's own stop may pass it, so a heavy legendary stops more than a classic one.
	inline float TierTake(int32 Variant, float DefenseMul = 1.f)
	{
		const float Stop = FMath::Clamp((1.f - TierRow(Variant % 10).ArmourTakes) * ArmourStyleRow(Variant / 10).StopMul, 0.f, 0.95f);
		return FMath::Clamp(1.f - Stop * DefenseMul, FMath::Min(MinTake(), 1.f - Stop), 1.f);
	}
	// What gets through this player's armour at Zone. Z_None (blows without hit boxes): the average of all five pieces.
	inline float ZoneTake(const USkillComponent* S, uint8 Zone)
	{
		if (!S) return 1.f;
		const float Mul = CombinedMods(S).DefenseMul;
		auto PieceTake = [&](int32 K) { return S->Worn[K] ? TierTake(FullVariant(S->Worn[K]), Mul) : 1.f; };
		if (Zone != JeebHit::Z_None) return PieceTake(ZoneArmour(Zone));
		float Sum = 0.f;
		for (int32 K = K_Helmet; K <= K_Boots; ++K) Sum += PieceTake(K);
		return Sum / float(K_Boots - K_Helmet + 1);
	}
	// An armour piece's protection as shown in badges and tooltips: the share of a blow it stops, in percent (classic Tin 20,
	// Gold 45). Variant as for TierTake (pass FullVariant of an armour id).
	inline int32 ArmourProtect(int32 Variant) { return FMath::RoundToInt((1.f - TierTake(Variant)) * 100.f); }
	// The protection total shown on screen: the average share of a blow stopped over the five pieces, rings counted, in percent.
	// (bShield is ignored now: shields keep their own guard.)
	inline int32 TotalDefense(const USkillComponent* S, bool bShield)
	{
		if (!S) return 0;
		return FMath::RoundToInt((1.f - ZoneTake(S, JeebHit::Z_None)) * 100.f);
	}
	// ---------------------------------------------------------------- armour weight (owner, 2026-11-02)
	// Each armour piece weighs its kind's Weight (Kinds.csv, kg) x its tier's WeightMult (Tiers.csv). Strength and weight are
	// not tied together on purpose, so pieces are worth having for different reasons: gold stops the most but is the heaviest,
	// silver nearly as much and light, iron heavy for what it stops. A suit heavier than FreeWeight (Tuning.ini [Weight]) slows
	// walking, sprinting and crouching by SlowPerKg for each kg over, at most MaxSlow. Shields, weapons and the pack weigh nothing.
	// (2026-11-03: x the armour style's WeightMul too; Variant = style x 10 + tier, as FullVariant gives it)
	inline float PieceWeight(int32 Kind, int32 Variant) { return IsArmorKind(Kind) ? KindRow(Kind).Weight * TierRow(Variant % 10).WeightMult * ArmourStyleRow(Variant / 10).WeightMul : 0.f; }
	inline float ItemWeight(int32 Id) { return Id < IdGearBase ? 0.f : KindOf(Id) == K_Shield ? ShieldWeight(Id) : PieceWeight(KindOf(Id), FullVariant(Id)); }
	inline float TotalWeight(const USkillComponent* S)
	{
		if (!S) return 0.f;
		float Kg = 0.f;
		for (int32 K = K_Helmet; K <= K_Boots; ++K) Kg += ItemWeight(S->Worn[K]);
		Kg += ItemWeight(S->Worn[K_Shield]);
		return Kg;
	}
	// The share of speed a suit this heavy takes away (0.1 = 10% slower)
	inline float WeightSlow(float Kg)
	{
		const JeebTune::FValues& T = JeebTune::V();
		return FMath::Clamp((Kg - T.FreeWeight) * T.SlowPerKg, 0.f, FMath::Min(T.MaxSlow, 0.9f));
	}
	inline float WeightSpeedMul(const USkillComponent* S) { return 1.f - WeightSlow(TotalWeight(S)); }
	// Text for tooltips and the store: "4.5 kg"
	inline FString WeightText(float Kg) { return FString::Printf(TEXT("%.1f kg"), Kg); }
	// Full damage range: weapon, then rings and amulets, then + (skill level / 5) on both ends. Kind -1 = bare fists.
	inline void DamageRange(const USkillComponent* S, int32 Kind, int32 Tier, int32 ArrowTier, int32& Min, int32& Max)
	{
		if (Kind < 0) { Min = 1; Max = 3; }
		else WeaponDamage(Kind, Tier, Min, Max, ArrowTier);
		ApplyAttackMods(CombinedMods(S), Min, Max);
		const int32 Bonus = S ? FMath::FloorToInt(S->GetPower(CombatSkillFor(Kind < 0 ? K_Sword : Kind)) / 5.f) : 0;   // (the cap of 29: by PowerLevel)
		Min += Bonus;
		Max += Bonus;
	}
	// One actual hit: a random whole number in the range, x0.5-2 with the Emerald Necklace, then a chance of +50% (crit)
	inline int32 RollDamage(const USkillComponent* S, int32 Kind, int32 Tier, int32 ArrowTier, bool& bOutCrit, float Mul = 1.f)
	{
		int32 Min, Max;
		DamageRange(S, Kind, Tier, ArrowTier, Min, Max);
		const FMods M = CombinedMods(S);
		float D = (float)FMath::RandRange(Min, Max);
		if (M.bWild) D *= FMath::FRandRange(0.5f, 2.f);
		bOutCrit = FMath::FRand() < M.CritChance;
		if (bOutCrit) D *= (1.f + M.CritBonus);
		return FMath::Max(1, FMath::RoundToInt(D * Mul));
	}
	// Damage range of the weapon in a hotbar slot, including rings and amulets
	inline bool HotbarDamage(const USkillComponent* S, int32 H, int32& Min, int32& Max)
	{
		Min = Max = 0;
		if (!S || H < 0 || H > 4 || S->Hotbar[H] == 0) return false;
		const int32 Id = S->Hotbar[H];
		DamageRange(S, KindOf(Id), VariantOf(Id), FMath::Max(0, S->BestArrowRow()), Min, Max);
		return true;
	}
	inline float StaminaMult(const USkillComponent* S)
	{
		return (S && S->Worn[K_Boots]) ? BootStaminaMult(VariantOf(S->Worn[K_Boots])) : 1.f;
	}

	// ---------------------------------------------------------------- dictionary text (Kinds.csv and Tiers.csv Blurb)
	inline const TCHAR* KindBlurb(int32 K) { return *KindRow(K).Blurb; }
	inline const TCHAR* TierBlurb(int32 T) { return *TierRow(T).Blurb; }
	// Short material text for a recipe, e.g. "6 Copper"
	inline FString RecipeText(const FRecipe& R)
	{
		FString S;
		auto Add = [&](int32 N, const TCHAR* Name) { if (N > 0) { if (!S.IsEmpty()) S += TEXT(", "); S += FString::Printf(TEXT("%d %s"), N, Name); } };
		for (int32 i = 0; i < 2; ++i) Add(R.Num[i], MaterialName(R.Mat[i]));
		return S;
	}
	inline FString RecipeText(const FArrowRecipe& R)
	{
		FString S;
		for (int32 i = 0; i < 3; ++i) if (R.Num[i] > 0) { if (!S.IsEmpty()) S += TEXT(", "); S += FString::Printf(TEXT("%d %s"), R.Num[i], MaterialName(R.Mat[i])); }
		return S;
	}
}
