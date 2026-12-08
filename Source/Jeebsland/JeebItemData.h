#pragma once

#include "CoreMinimal.h"
#include "SkillComponent.h"

// ===================================================================================================
// The item tables: every number and line of text about items lives in spreadsheet files (CSV: open them in Excel or Google
// Sheets) in Content/Data/, read once when the game starts. Inventory.h answers every question about items from them.
//   Tiers.csv         the six ranks (Tin ... Diamond): levels, damage and defence steps, prices, smithing, colours
//   Kinds.csv         each kind of gear (sword, helmet, ...): damage, reach, defence, price, smithing mass, description
//   Materials.csv     ores, gems, logs, fish, animal drops: names, stack sizes, prices, gathering levels
//   Potions.csv       potions: effect, strength, cooldown, price, colour, text
//   Accessories.csv   rings, amulets and the helm brush: their effects
//   ShieldStyles.csv  kite, round, tower
//   ArmourStyles.csv  classic, light, heavy: how much each armour style stops, weighs and costs
// Each file says at its top which rows must stay as they are (saves remember items by number). Change a file, then restart the
// game (and the world servers): the server's copy decides everything, so a world uses its own files; players' copies only
// change what their screens show. A file that cannot be read keeps the game going with plain defaults and writes the problem
// to the log ("Jeebsland items:").
// ===================================================================================================
namespace JeebItems
{
	// What rings, amulets and the brush change
	struct FMods
	{
		float AttackMul = 1.f, DefenseMul = 1.f;
		float CritChance = 0.f, CritBonus = 0.5f;   // chance, and extra damage on a crit
		int32 FloorDelta = 0, CeilDelta = 0;        // moves the lowest / highest damage
		bool bWild = false;                         // each hit is multiplied by a random 0.5 - 2.0
		float SpeedMul = 1.f;                       // running and walking speed
		int32 MaxHealthBonus = 0;
	};

	struct FTierRow
	{
		FString Name, Blurb;
		int32 Class = 0;                 // 0 everyone, 1 knights, 2 trolls, 3 wizards
		int32 EquipLevel = 1;
		float DefenceMult = 1.f, DamageSteps = 0.f, BootStamina = 1.f, PriceMult = 1.f;
		int32 SmithLevel = 1, SmithXP = 0;
		EItemType Mat[2] = { EItemType::TinOre, EItemType::TinOre };
		float Share[2] = { 0.f, 0.f };   // share of the piece's mass (0 = unused)
		FLinearColor Gem = FLinearColor::White;
		FLinearColor Palette[7];         // EArmorRole order: Plate, Under, Trim, Cloth, Accent, Leather, BootBody
		FLinearColor CapeColor = FLinearColor(0.5f, 0.5f, 0.5f);   // the colour of this tier's cape
		float ArmourTakes = 1.f;   // share of a blow that gets through an armour piece of this tier, where it covers
		float ShieldHealth = 100.f;   // a kite shield of this tier's health
		float WeightMult = 1.f;    // x an armour piece's Weight: how heavy this material is
		float Metal = 1.f, Rough = 0.3f;   // how shiny it is: 1 metal or 0 none; how polished, 0 a mirror to 1 dull
		bool bVaulted = false;      // (2026-11-27, owner) kept in the files but off in the game: no shop, drop, loot or recipe makes gear of this tier
	};
	struct FKindRow
	{
		FString Name, Blurb;
		int32 DamageMin = 1, DamageMax = 2;
		float Range = 200.f, Cooldown = 1.f;
		int32 Defence = 0, BuyPrice = 0, Mass = 0, SmithExtraLevel = 0;
		float Weight = 0.f;   // an armour piece's weight in kg before its material (x the tier's WeightMult)
		bool bTwoHanded = false;
		int32 Class = 0;      // who may wield it (Kinds.csv Class): 0 all, 1 knights, 2 trolls, 3 wizards. Shown on the icon and tooltip only; nothing enforces it yet
		bool bVaulted = false;   // (2026-11-27) kept in the files but off in the game
	};
	enum EMaterialGroup : int32 { MG_Ore, MG_Gem, MG_Wood, MG_Fish, MG_Animal, MG_Bar };   // (MG_Bar: smelted metal bars, 2026-11-27)
	struct FMaterialRow
	{
		FString Name;
		int32 Group = MG_Animal;
		int32 StackSize = 5, SellValue = 1;
		FLinearColor Color = FLinearColor(0.5f, 0.5f, 0.5f);
		int32 GatherLevel = 1, FishXP = 8;
		// (2026-11-27) a bar: smelted from one each of Smelt[0] and Smelt[1] at Smithing SmeltLevel for SmeltXP (bSmelted false: not a bar)
		bool bSmelted = false;
		EItemType Smelt[2] = { EItemType::CopperOre, EItemType::TinOre };
		int32 SmeltLevel = 1, SmeltXP = 0;
		bool bVaulted = false;   // kept in the file but off in the game (no rocks, loot, drops or recipes)
	};
	enum EPotionEffect : int32 { PE_None, PE_Speed, PE_Heal, PE_Vigour, PE_Radar, PE_Invis };
	struct FPotionRow
	{
		FString Name, Text, Shop;
		int32 Effect = PE_None;
		float Amount = 1.f, Seconds = 0.f, Cooldown = 60.f;
		int32 Price = 10, StackSize = 10;
		FLinearColor Color = FLinearColor::White;
	};
	struct FAccessoryRow
	{
		FString Name, Text;
		int32 Price = 100;
		FMods Mods;
		FLinearColor Band = FLinearColor::White, Gem = FLinearColor::White;
		bool bShop = true;   // (2026-12-07, Accessories.csv Shop: no = a quest reward, never in a shop's stock)
	};
	struct FShieldStyleRow { FString Name, Note; float GuardMul = 1.f, MoveMul = 1.f, RecoverDelay = 6.25f, HealMul = 1.f, Weight = 5.f; };
	struct FArmourStyleRow { FString Name, Note; float StopMul = 1.f, WeightMul = 1.f, PriceMul = 1.f; bool bVaulted = false; };
	// An arrow (Arrows.csv, 2026-11-26): one row per arrow id (900 + row), in the file's order
	constexpr int32 NumArrowRows = 7;
	struct FArrowRow
	{
		FString Key, Name, Model, Text;
		float Steps = 0.f, AnimalMul = 1.f, Pierce = 0.f, Knock = 0.f, Burn = 0.f, SpeedMul = 1.f;
		int32 Level = 1, XP = 0, Price = 8;
		EItemType Mat[3] = { EItemType::Logs, EItemType::Logs, EItemType::Logs };
		int32 Num[3] = { 0, 0, 0 };
		FLinearColor Head = FLinearColor(0.4f, 0.4f, 0.4f), Feather = FLinearColor(0.8f, 0.8f, 0.8f);
		bool bShop = false;
		bool bVaulted = false;   // (2026-11-27) off in the game: never made, sold or dropped
	};

	struct FItemTables
	{
		TArray<FTierRow> Tiers;          // always NumTiers rows, in ETier order
		TArray<FKindRow> Kinds;          // always K_Count rows, in EKind order
		TArray<FMaterialRow> Materials;  // always one row per EItemType, in its order
		TArray<FPotionRow> Potions;      // row = potion number (id 950 + row)
		TArray<FAccessoryRow> Rings, Amulets;
		FAccessoryRow Crest;
		TArray<FShieldStyleRow> ShieldStyles;   // always 3 rows (kite, round, tower)
		TArray<FArmourStyleRow> ArmourStyles;   // always 3 rows (classic, light, heavy)
		TArray<FArrowRow> Arrows;               // always NumArrowRows rows (Arrows.csv)
	};

	// The tables (read from Content/Data the first time they are needed)
	const FItemTables& Tables();
}
