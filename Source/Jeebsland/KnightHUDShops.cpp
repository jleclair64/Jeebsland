#include "KnightHUD.h"
#include "SkillComponent.h"
#include "JeebTuning.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "KnightCharacter.h"
#include "Pig.h"
#include "FoeKnight.h"
#include "Loot.h"
#include "JeebProps.h"
#include "Npc.h"
#include "HealthComponent.h"
#include "Combat.h"
#include "Lore.h"
#include "Horse.h"
#include "MiningRock.h"
#include "Terrain.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Inventory.h"
#include "CanvasItem.h"
#include "Store.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "TextureResource.h"
#include "RenderUtils.h"
#include "Messages.h"
#include "KnightGameState.h"

using namespace JeebItems;

// ===================================================================================================
// The store: sell materials, fish, gear and arrows; buy tin and iron gear, arrows, rings and amulets
// ===================================================================================================
void AKnightHUD::DrawShopScreen(AKnightCharacter* Knight)
{
	USkillComponent* Skills = Knight->GetSkills();
	UFont* Font = GEngine->GetMediumFont();
	const float PW = 1190.f, PH = 690.f;
	const float PX = FMath::Max(0.f, Canvas->ClipX - PW - 30.f), PY = (Canvas->ClipY - PH) * 0.5f;   // right side, so the keeper the shop camera frames stands clear on the left (owner 2026-11-20)
	const float Now = GetWorld()->GetTimeSeconds();
	Panel(PX, PY, PW, PH);
	// (2026-11-26, Docs/EconomyPlan.md) what a shop sells depends on its town: JeebShops::Sells (the server checks the same)
	const JeebShops::ETown Town = JeebShops::TownAt(Knight->GetActorLocation().X, Knight->GetActorLocation().Y);
	WindowTitle(Knight->IsBroomShopOpen() ? TEXT("THE WIZARD'S SHOP") : TEXT("THE TRADING POST"), PX + 30.f, PY + 14.f, 1.8f);
	{
		const FString Bal = FString::Printf(TEXT("%d"), Skills->GetIngots());
		float TW = 0.f, TH = 0.f;
		HDTextSize(Bal, TW, TH, Font, 1.8f);
		HDText(Bal, FLinearColor(1.f, 0.85f, 0.3f), PX + PW - 100.f - TW, PY + 14.f, Font, 1.8f);
		DrawIngot(PX + PW - 92.f, PY + 10.f, 40.f);
	}
	if (CloseBtn(PX, PY, PW)) { Knight->CloseShop(); return; }

	// ----- Sell (left) -----
	WindowTitle(TEXT("SELL"), PX + 30.f, PY + 62.f, 1.3f);
		static const EItemType Sellable[] = { EItemType::Logs, EItemType::PineLogs, EItemType::RedwoodLogs, EItemType::TinOre, EItemType::IronOre,
			EItemType::SilverOre, EItemType::GoldOre, EItemType::Emerald, EItemType::Diamond, EItemType::Bacon, EItemType::Perch, EItemType::Trout, EItemType::GoldenCarp, EItemType::Hide, EItemType::Bones, EItemType::Venison, EItemType::Antlers, EItemType::GameMeat, EItemType::EagleFeather, EItemType::Salmon, EItemType::Bass, EItemType::CopperOre, EItemType::Coal, EItemType::BronzeBar, EItemType::SteelBar, EItemType::SilverBar };
	{
	// (only what you carry, up to ten rows: there are more kinds of material than fit since the new ores)
	int32 Row = 0;
	for (int32 m = 0; m < UE_ARRAY_COUNT(Sellable) && Row < 10; ++m)
	{
		const EItemType T = Sellable[m];
		const int32 N = Skills->GetItemCount(T);
		if (N <= 0) continue;
		const float RY = PY + 94.f + Row++ * 38.f;
		Tile(PX + 30.f, RY, 510.f, 34.f, FLinearColor(0.6f, 0.72f, 0.88f), 0.16f, false);
		DrawIcon(MaterialId(T), PX + 34.f, RY + 1.f, 32.f);
		HDText(MaterialName(T), FLinearColor::White, PX + 74.f, RY + 8.f, Font, 1.0f);
		HDText(FString::Printf(TEXT("x %d"), N), FLinearColor(0.85f, 0.85f, 0.85f), PX + 210.f, RY + 8.f, Font, 1.05f);
		DrawIngot(PX + 280.f, RY + 4.f, 24.f);
		HDText(FString::Printf(TEXT("%d each"), SellValue(T)), FLinearColor(1.f, 0.85f, 0.3f), PX + 310.f, RY + 8.f, Font, 1.0f);
		if (Btn(PX + 430.f, RY + 2.f, 104.f, 30.f, TEXT("SELL ALL"), N > 0, false, 1.0f)) Knight->Inv(EInvOp::SellAll, static_cast<int32>(T));
	}
	HDText(TEXT("Click gear or arrows in your pack to sell them:"), FLinearColor(0.75f, 0.75f, 0.75f), PX + 30.f, PY + 94.f + 10 * 38.f + 6.f, Font, 0.95f);
	for (int32 i = 0; i < NumSlots; ++i)
	{
		const float X = PX + 30.f + (i % 8) * 64.f, Y = PY + 94.f + 10 * 38.f + 32.f + (i / 8) * 62.f;
		const FInvSlot S = Skills->Slots[i];
		const bool bSellable = S.Id != 0 && (IsGear(S.Id) || IsArrow(S.Id) || (S.IsSized() && JeebProps::IsFishItem(S.Id)));   // (a sized fish sells on its own, one click)
		const bool bOver = Over(X, Y, 58.f, 58.f);
		Tile(X, Y, 58.f, 58.f, bOver && bSellable ? FLinearColor(0.85f, 0.93f, 1.f) : FLinearColor(0.6f, 0.72f, 0.88f), bOver && bSellable ? 0.38f : 0.2f);
		if (S.Id == 0) continue;
		DrawIconIn(S.Id, X + 5.f, Y + 3.f, 48.f, X, Y, 58.f, 58.f);
		if (StackSize(S.Id) > 1) HDText(FString::Printf(TEXT("%d"), S.Count), FLinearColor::White, X + 36.f, Y + 38.f, Font, 0.85f);
		if (bOver && bSellable)
		{
			const int32 Pay = IsArrow(S.Id) ? S.Count : IsMaterial(S.Id) ? SellValue(MaterialType(S.Id)) * S.Count : GearSellPrice(S.Id) * S.Count;
			TArray<FString> Tip;
			Tip.Add(ItemName(S.Id));
			if (S.IsSized()) Tip.Last() += FString::Printf(TEXT(" (%s)"), *JeebProps::FishSizeText(S.Id, S.Size));
			Tip.Add(FString::Printf(TEXT("Click to sell for %d ingots"), Pay));
			SetTip(Tip);
			if (bUIClick) Knight->Inv(EInvOp::SellSlot, i, S.Id);
		}
	}

	}
	// ----- Buy (right): this hour's random wares, and the mystery satchel -----
	{
		const float RX = PX + 574.f, RW = PW - 574.f - 30.f;
		HDText(TEXT("TODAY'S WARES"), FLinearColor(1.f, 0.85f, 0.3f), RX, PY + 62.f, Font, 1.3f);
		{
			const int32 Mins = JeebStore::MinutesToRestock();
			const FString Re = Mins <= 0 ? FString(TEXT("Restocking any moment")) : FString::Printf(TEXT("New stock in %d min"), Mins + 1);
			float TW = 0.f, TH = 0.f;
			HDTextSize(Re, TW, TH, Font, 1.0f);
			HDText(Re, FLinearColor(0.75f, 0.75f, 0.75f), RX + RW - TW, PY + 66.f, Font, 1.0f);
		}

		AKnightGameState::ApplyStore(GetWorld());   // online: what is left is the server's count
		// (2026-11-22) at Silver Point's broom stall the same screen sells brooms (Brooms.csv, every one with a price; the server sells them: EInvOp::BuyBroom)
		// (2026-11-26) Silver Point's shop (the old broom stall): its brooms first, then the hour's wares its town sells (wizard goods and everyone's)
		TArray<JeebStore::FWare> Wares;
		TArray<int32> WareIdx;   // the stock index of each card (-1: a broom)
		const bool bBrooms = Knight->IsBroomShopOpen();
		if (bBrooms) for (int32 b = 0; b < JeebBroom::NumBrooms(); ++b) if (JeebBroom::Row(b).Price > 0) { JeebStore::FWare W; W.Id = BroomId(b); W.Price = JeebBroom::Row(b).Price; W.Stock = 99; Wares.Add(W); WareIdx.Add(-1); }
		{
			const TArray<JeebStore::FWare>& All = JeebStore::Stock();
			for (int32 s = 0; s < All.Num(); ++s) if (JeebShops::Sells(bBrooms ? JeebShops::T_SilverPoint : Town, All[s].Id)) { Wares.Add(All[s]); WareIdx.Add(s); }
		}
		const int32 CardRows = FMath::Max(1, (Wares.Num() + 3) / 4);
		const float CardSpace = bBrooms ? PH - 96.f - 60.f : 3 * 150.f;   // (no satchel at Silver Point: the cards may use its room)
		const float CW = (RW - 3 * 8.f) / 4.f, CH = FMath::Min(142.f, CardSpace / CardRows - 8.f);
		for (int32 i = 0; i < Wares.Num(); ++i)
		{
			JeebStore::FWare& W = Wares[i];
			const float CX = RX + (i % 4) * (CW + 8.f), CY = PY + 96.f + (i / 4) * (CH + 8.f);
			const bool bSoldOut = W.Stock <= 0;
			const bool bAfford = Skills->GetIngots() >= W.Price;
			const bool bOver = !bSoldOut && Over(CX, CY, CW, CH);
			Tile(CX, CY, CW, CH, bOver ? FLinearColor(0.85f, 0.93f, 1.f) : FLinearColor(0.6f, 0.72f, 0.88f), bOver ? 0.34f : 0.18f);
			if (WareIdx[i] >= 8) DrawRect(FLinearColor(0.75f, 0.55f, 0.15f, 0.9f), CX, CY, CW, 3.f);       // the valuable row gets a gold edge
			DrawIconIn(W.Id, CX + 6.f, CY + 6.f, 58.f, CX, CY, CW, CH);
			FString Name = W.Count > 1 ? FString::Printf(TEXT("%d %s"), W.Count, *ItemName(W.Id)) : ItemName(W.Id);
			Wrapped(Name, CX + 70.f, CY + 8.f, CW - 76.f, 0.85f, bSoldOut ? FLinearColor(0.45f, 0.45f, 0.45f) : FLinearColor::White);
			FString Stat;
			if (IsGear(W.Id))
			{
				const int32 K = KindOf(W.Id), V = VariantOf(W.Id);
				if (IsWeaponKind(K)) { int32 A, B; WeaponDamage(K, V, A, B, V); Stat = FString::Printf(TEXT("Damage %d-%d"), A, B); }
				else if (K == K_Shield) Stat = FString::Printf(TEXT("Health %d, %s"), ShieldGuard(W.Id), *WeightText(ShieldWeight(W.Id)));
				else if (IsArmorKind(K)) Stat = FString::Printf(TEXT("Stops %d%%, %s"), ArmourProtect(FullVariant(W.Id)), *WeightText(PieceWeight(K, FullVariant(W.Id))));
				else if (IsAccessoryKind(K)) Stat = AccessoryText(K, V);
			}
			else if (IsArrow(W.Id)) { int32 A, B; WeaponDamage(K_Bow, T_Tin, A, B, ArrowRowOf(W.Id)); Stat = FString::Printf(TEXT("Bow damage %d-%d"), A, B); }
			else if (IsPotion(W.Id)) { Stat = *PotionRow(PotionType(W.Id)).Shop; }
			else if (IsBroom(W.Id)) Stat = FString::Printf(TEXT("Speed x%.1f, %.1f magic a second"), JeebBroom::Row(BroomRowOf(W.Id)).SpeedMul, JeebBroom::Row(BroomRowOf(W.Id)).Drain);
			if (!Stat.IsEmpty() && CH >= 120.f) Wrapped(Stat, CX + 8.f, CY + 70.f, CW - 16.f, 0.78f, FLinearColor(0.75f, 0.8f, 0.95f));
			DrawIngot(CX + 8.f, CY + CH - 30.f, 22.f);
			HDText(FString::Printf(TEXT("%d"), W.Price), bAfford ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(0.9f, 0.3f, 0.25f), CX + 36.f, CY + CH - 28.f, Font, 1.1f);
			const FString Left = bSoldOut ? FString(TEXT("Sold out")) : FString::Printf(TEXT("%d left"), W.Stock);
			float TW = 0.f, TH = 0.f;
			HDTextSize(Left, TW, TH, Font, 0.85f);
			HDText(Left, bSoldOut ? FLinearColor(0.9f, 0.35f, 0.3f) : FLinearColor(0.7f, 0.7f, 0.7f), CX + CW - TW - 8.f, CY + CH - 25.f, Font, 0.85f);
			if (bOver)
			{
				ItemTip(W.Id);
				if (bUIClick)
				{
					if (!bAfford) ShopMsg = TEXT("Not enough ingots.");
					else if (!Skills->CanAdd(W.Id, W.Count)) ShopMsg = TEXT("Your pack is full.");
					else if (WareIdx[i] < 0) Knight->Inv(EInvOp::BuyBroom, BroomRowOf(W.Id), W.Id);
					else Knight->Inv(EInvOp::Buy, WareIdx[i], W.Id);   // the server says how it went (and whether this town sells it)
					ShopMsgUntil = Now + 3.f;
				}
			}
		}

		// The mystery satchel
		if (!Knight->IsBroomShopOpen())   // (the broom seller has no satchel: the server only rolls one at the trading post)
		{
			const float BY = PY + 96.f + 3 * (CH + 8.f) + 4.f, BH = 74.f;
			const int64 Hour = JeebStore::HourNow();
			const bool bUsed = Skills->LastGambleHour == Hour;
			const bool bAfford = Skills->GetIngots() >= JeebStore::GamblePrice;
			Tile(RX, BY, RW, BH, FLinearColor(0.75f, 0.45f, 0.9f), 0.22f);
			DrawRect(FLinearColor(0.70f, 0.40f, 0.85f, 0.9f), RX, BY, RW, 3.f);
			// a little drawstring sack
			Disc(RX + 38.f, BY + 44.f, 22.f, 20.f, FLinearColor(0.55f, 0.36f, 0.18f));
			Disc(RX + 38.f, BY + 20.f, 9.f, 5.f, FLinearColor(0.45f, 0.28f, 0.14f));
			HDText(TEXT("?"), FLinearColor(1.f, 0.9f, 0.5f), RX + 33.f, BY + 32.f, Font, 1.3f);
			HDText(TEXT("MYSTERY SATCHEL"), FLinearColor(0.95f, 0.8f, 1.f), RX + 76.f, BY + 10.f, Font, 1.15f);
			HDText(bUsed ? FString::Printf(TEXT("Opened this hour. Another in %d min."), JeebStore::MinutesToRestock() + 1)
			               : FString::Printf(TEXT("Once an hour, %d ingots. Hover for the odds."), JeebStore::GamblePrice),
				FLinearColor(0.8f, 0.8f, 0.8f), RX + 76.f, BY + 38.f, Font, 0.9f);
			if (Over(RX, BY, RW - 140.f, BH))
			{
				TArray<FString> Tip;
				Tip.Add(TEXT("What the satchel might hold"));
				for (const JeebStore::FOdds& O : JeebStore::GambleTable())
					Tip.Add(FString::Printf(TEXT("%5.1f%%   %s"), O.Percent, O.Label));
				SetTip(Tip);
			}
			if (Btn(RX + RW - 128.f, BY + 20.f, 116.f, 36.f, TEXT("OPEN"), !bUsed && bAfford, false, 1.1f)) Knight->Inv(EInvOp::Gamble);   // the server rolls it
		}
		if (Now < ShopMsgUntil) HDText(ShopMsg, FLinearColor(0.6f, 1.f, 0.6f), RX, PY + PH - 30.f, Font, 1.05f);
	}
	HDText(TEXT("Press E or X to leave."), FLinearColor(0.7f, 0.7f, 0.7f), PX + 30.f, PY + PH - 30.f, Font, 1.0f);
}

// ===================================================================================================
// The smithy: turn materials into gear
// ===================================================================================================
void AKnightHUD::DrawSmithScreen(AKnightCharacter* Knight)
{
	USkillComponent* Skills = Knight->GetSkills();
	UFont* Font = GEngine->GetMediumFont();
	const float PW = 1320.f, PH = 690.f;   // (narrower so the keeper stands clear on the left, owner 2026-11-20)
	const float PX = FMath::Max(0.f, Canvas->ClipX - PW - 30.f), PY = (Canvas->ClipY - PH) * 0.5f;   // right side, so the keeper the shop camera frames stands clear on the left (owner 2026-11-20)
	const float Now = GetWorld()->GetTimeSeconds();
	Panel(PX, PY, PW, PH);
	WindowTitle(TEXT("THE SMITHY"), PX + 30.f, PY + 14.f, 1.8f);
	if (CloseBtn(PX, PY, PW)) { Knight->CloseSmith(); return; }

	// Materials you carry (the ores and the bars a smith works with), and your smithing level
	{
		TArray<EItemType> Mats = { EItemType::CopperOre, EItemType::TinOre, EItemType::Coal, EItemType::IronOre, EItemType::SilverOre };
		Mats.Append(Bars());   // (2026-11-27, the metals rework: bronze, steel and silver bars)
		for (int32 m = 0; m < Mats.Num(); ++m)
		{
			const float X = PX + 30.f + m * 104.f;
			DrawIcon(MaterialId(Mats[m]), X, PY + 58.f, 32.f);
			HDText(FString::Printf(TEXT("%d"), Skills->GetItemCount(Mats[m])), FLinearColor::White, X + 38.f, PY + 64.f, Font, 1.1f);
			if (Over(X, PY + 58.f, 96.f, 34.f)) TipLines = { MaterialName(Mats[m]) };
		}
		int32 Lv, Into, Need;
		Skills->GetProgress(ESkillType::Smithing, Lv, Into, Need);
		HDText(FString::Printf(TEXT("Smithing  Lv %d"), Lv), FLinearColor(1.f, 0.7f, 0.4f), PX + PW - 330.f, PY + 56.f, Font, 1.2f);
		Gauge(PX + PW - 330.f, PY + 86.f, 290.f, 9.f, Need > 0 ? float(Into) / float(Need) : 0.f, FLinearColor(0.9f, 0.4f, 0.2f));
	}
	// Kind list (two columns): the furnace's bars first (-2), then every kind of gear, then arrows (-1)
	static const int32 Kinds[22] = { -2, K_Sword, K_Dagger, K_Axe, K_Pickaxe, K_Spear, K_Broadsword, K_BattleAxe, K_Wand, K_Staff, K_Bow, K_Longbow, K_Crossbow, K_Rod, K_Shield, K_Helmet, K_Chest, K_Shoulders, K_Gauntlets, K_Boots, -1, -3 };   // (-3: torches, 2026-11-27)
	SmithKindIdx = FMath::Clamp(SmithKindIdx, 0, 21);
	for (int32 i = 0; i < 22; ++i)
	{
		const float X = PX + 30.f + (i / 11) * 160.f, Y = PY + 118.f + (i % 11) * 37.f;
		const FString Nm = Kinds[i] == -3 ? FString(TEXT("Torches")) : Kinds[i] == -2 ? FString(TEXT("Bars (furnace)")) : Kinds[i] < 0 ? FString(TEXT("Arrows")) : FString(KindName(Kinds[i]));
		if (Btn(X, Y, 150.f, 33.f, Nm, true, SmithKindIdx == i, 1.0f)) SmithKindIdx = i;
	}
	const int32 Kind = Kinds[SmithKindIdx];
	if (Kind == -3)
	{
		// ---- torches (2026-11-27): coal and logs, Tuning.ini [Light]; the server checks it all (EInvOp::Smith with A -3, SmithTorchNow) ----
		const auto& TW = JeebTune::V();
		const int32 NCoal = FMath::Max(0, FMath::RoundToInt(TW.TorchCoal)), NLogs = FMath::Max(0, FMath::RoundToInt(TW.TorchLogs)), Makes = FMath::Max(1, FMath::RoundToInt(TW.TorchMakes));
		const int32 NeedLv = FMath::Max(1, FMath::RoundToInt(TW.TorchSmithLevel));
		const float CX = PX + 370.f, CY = PY + 112.f, CW = 300.f, CH = 500.f;
		Tile(CX, CY, CW, CH, FLinearColor(0.6f, 0.72f, 0.88f), 0.18f);
		DrawRect(FLinearColor(1.f, 0.5f, 0.12f), CX, CY, CW, 5.f);
		DrawIcon(IdTorch, CX + (CW - 90.f) * 0.5f, CY + 14.f, 90.f);
		float Y = CY + 120.f;
		Y += Wrapped(TEXT("Torch"), CX + 8.f, Y, CW - 14.f, 0.9f, FLinearColor(1.f, 0.9f, 0.6f));
		HDText(FString::Printf(TEXT("Makes %d torches"), Makes), FLinearColor(0.9f, 0.9f, 0.9f), CX + 8.f, Y, Font, 0.95f); Y += 20.f;
		HDText(FString::Printf(TEXT("Each burns %d minutes (L to light)"), FMath::Max(1, FMath::RoundToInt(TW.TorchBurnSeconds / 60.f))), FLinearColor(1.f, 0.75f, 0.45f), CX + 8.f, Y, Font, 0.85f); Y += 28.f;
		HDText(TEXT("MATERIALS"), FLinearColor(0.65f, 0.65f, 0.65f), CX + 8.f, Y, Font, 0.85f); Y += 20.f;
		bool bHaveAll = true;
		const EItemType M[2] = { EItemType::Coal, EItemType::Logs }; const int32 N[2] = { NCoal, NLogs };
		for (int32 i = 0; i < 2; ++i)
		{
			if (N[i] <= 0) continue;
			const int32 Have = Skills->GetItemCount(M[i]);
			if (Have < N[i]) bHaveAll = false;
			DrawIcon(MaterialId(M[i]), CX + 6.f, Y - 3.f, 24.f);
			HDText(FString::Printf(TEXT("%s %d/%d"), MaterialName(M[i]), Have, N[i]), Have >= N[i] ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 34.f, Y, Font, 0.85f);
			Y += 26.f;
		}
		const int32 SLv = Skills->GetLevel(ESkillType::Smithing);
		Y += 6.f;
		HDText(FString::Printf(TEXT("Needs Smithing %d"), NeedLv), SLv >= NeedLv ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 8.f, Y, Font, 0.95f); Y += 24.f;
		HDText(FString::Printf(TEXT("+%d XP"), FMath::RoundToInt(TW.TorchSmithXP)), FLinearColor(0.5f, 0.85f, 1.f), CX + 8.f, Y, Font, 0.95f);
		if (Btn(CX + 10.f, CY + CH - 50.f, CW - 20.f, 38.f, TEXT("SMITH"), bHaveAll && SLv >= NeedLv, false, 1.1f))
		{
			if (!Skills->CanAdd(IdTorch, Makes)) { ShopMsg = TEXT("Your pack is full."); ShopMsgUntil = Now + 3.f; }
			else Knight->Inv(EInvOp::Smith, -3, 0, 0);
		}
		if (Over(CX, CY, CW, CH - 56.f)) ItemTip(IdTorch);
		if (Now < ShopMsgUntil) HDText(ShopMsg, FLinearColor(0.6f, 1.f, 0.6f), PX + 370.f, PY + PH - 64.f, Font, 1.1f);
		HDText(TEXT("Torches: a stick of wood and a coal-pitch head. Anyone can carry one; L lights it in your free hand.   E or X to leave."), FLinearColor(0.7f, 0.7f, 0.7f), PX + 30.f, PY + PH - 30.f, Font, 0.95f);
		return;
	}
	const bool bBars = Kind == -2;
	const bool bArrows = Kind == -1;
	const int32 BKind = bArrows ? K_Bow : Kind;
	// the style picker under the kinds: shields kite / round / tower. (Armour has one style since 2026-11-26: Knight's Armor.)
	const bool bStyled = Kind == K_Shield;
	if (bStyled)
	{
		SmithStyle = FMath::Clamp(SmithStyle, 0, 2);
		for (int32 s = 0; s < 3; ++s)
		{
			const FString Nm = FString(ShieldStyleName(s)).Replace(TEXT(" Shield"), TEXT(""));
			if (Btn(PX + 30.f + s * 106.f, PY + 540.f, 100.f, 38.f, Nm, true, SmithStyle == s, 1.0f)) SmithStyle = s;
		}
	}
	const int32 Style = bStyled ? SmithStyle : 0;

	// The columns: a bar each (the furnace), an arrow each, Knight's Armor's one piece, or each rank in the game (Bronze, Steel, Silver; vaulted ranks are left out)
	TArray<int32> Cols;
	if (bBars) for (EItemType B : Bars()) Cols.Add(static_cast<int32>(B));
	else if (bArrows) { for (int32 i = 0; i < NumArrowKinds(); ++i) Cols.Add(i); }
	else if (IsArmorKind(Kind)) Cols.Add(T_Silver);
	else Cols = GameTiers();
	const int32 NC = FMath::Max(1, Cols.Num());
	const float CGap = 6.f, CH = 500.f;
	const float CX0 = PX + 370.f, CY = PY + 112.f;
	const float CW = FMath::Min(300.f, (PW - 370.f - 24.f - CGap * (NC - 1)) / NC);
	const int32 Lv = Skills->GetLevel(ESkillType::Smithing);
	for (int32 c = 0; c < Cols.Num(); ++c)
	{
		const float CX = CX0 + c * (CW + CGap);
		Tile(CX, CY, CW, CH, FLinearColor(0.6f, 0.72f, 0.88f), 0.18f);
		if (bBars)
		{
			// ---- a bar: one of each of its two ores, at its Smithing level (the server checks it all: EInvOp::Smelt) ----
			const EItemType Bar = static_cast<EItemType>(Cols[c]);
			const FMaterialRow& M = MaterialRow(Bar);
			const int32 Id = MaterialId(Bar);
			DrawRect(M.Color, CX, CY, CW, 5.f);
			DrawIcon(Id, CX + (CW - 90.f) * 0.5f, CY + 14.f, 90.f);
			float Y = CY + 120.f;
			Y += Wrapped(M.Name, CX + 8.f, Y, CW - 14.f, 0.9f, FLinearColor(1.f, 0.9f, 0.6f));
			HDText(TEXT("Smelt one bar from"), FLinearColor(0.9f, 0.9f, 0.9f), CX + 8.f, Y, Font, 0.9f); Y += 26.f;
			const int32 H0 = Skills->GetItemCount(M.Smelt[0]), H1 = Skills->GetItemCount(M.Smelt[1]);
			for (int32 i = 0; i < 2; ++i)
			{
				const int32 Have = i == 0 ? H0 : H1;
				DrawIcon(MaterialId(M.Smelt[i]), CX + 6.f, Y - 3.f, 24.f);
				HDText(FString::Printf(TEXT("%s %d/1"), MaterialName(M.Smelt[i]), Have), Have >= 1 ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 34.f, Y, Font, 0.85f);
				Y += 26.f;
			}
			const bool bLevelOk = Lv >= M.SmeltLevel;
			Y += 6.f;
			HDText(FString::Printf(TEXT("Needs Smithing %d"), M.SmeltLevel), bLevelOk ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 8.f, Y, Font, 0.95f); Y += 24.f;
			HDText(FString::Printf(TEXT("+%d XP a bar"), M.SmeltXP), FLinearColor(0.5f, 0.85f, 1.f), CX + 8.f, Y, Font, 0.95f);
			const int32 Most = FMath::Min(H0, H1);
			const bool bCan = bLevelOk && Most > 0;
			const float BW = (CW - 30.f) * 0.5f;
			if (Btn(CX + 10.f, CY + CH - 50.f, BW, 38.f, TEXT("SMELT 1"), bCan, false, 1.0f)) Knight->Inv(EInvOp::Smelt, Cols[c], 1);
			if (Btn(CX + 20.f + BW, CY + CH - 50.f, BW, 38.f, TEXT("ALL"), bCan && Most > 1, false, 1.0f)) Knight->Inv(EInvOp::Smelt, Cols[c], 28);
			if (Over(CX, CY, CW, CH - 56.f)) ItemTip(Id);
			continue;
		}
		const int32 t = Cols[c];
		// (2026-11-26) arrows: one column per arrow (ArrowKindId), its own recipe in Arrows.csv; gear: one column per rank
		const int32 ARow = bArrows ? ArrowRowOf(ArrowKindId(t)) : 0;
		FArrowRecipe R;
		if (bArrows) R = ArrowRecipe(ARow);
		else { const FRecipe G = SmithRecipe(BKind, t, false, 0); for (int32 i = 0; i < 2; ++i) { R.Mat[i] = G.Mat[i]; R.Num[i] = G.Num[i]; } R.Level = G.Level; R.XP = G.XP; }
		const int32 Id = bArrows ? ArrowId(ARow) : IsArmorKind(Kind) ? ArmourId(Kind, AS_Classic, t) : Kind == K_Shield ? ShieldId(Style, t) : GearId(Kind, t);
		DrawRect(bArrows ? ArrowFeatherColor(Id) : Palette(t, 0), CX, CY, CW, 5.f);
		DrawIcon(Id, CX + (CW - 90.f) * 0.5f, CY + 14.f, 90.f);
		float Y = CY + 120.f;
		Y += Wrapped(ItemName(Id), CX + 8.f, Y, CW - 14.f, 0.9f, FLinearColor(1.f, 0.9f, 0.6f)) - 26.f;
		Y += 26.f;
		if (bArrows)
		{
			int32 A, B; WeaponDamage(K_Bow, T_Tin, A, B, ARow);
			HDText(FString::Printf(TEXT("Makes %d arrows"), ArrowBundle), FLinearColor(0.9f, 0.9f, 0.9f), CX + 8.f, Y, Font, 0.95f); Y += 20.f;
			HDText(FString::Printf(TEXT("Bow damage %d-%d"), A, B), FLinearColor(1.f, 0.6f, 0.5f), CX + 8.f, Y, Font, 0.95f); Y += 26.f;
			HDText(ArrowJob(ARow), FLinearColor(0.95f, 0.85f, 0.55f), CX + 8.f, Y, Font, 0.85f); Y += 22.f;
		}
		else if (IsWeaponKind(Kind))
		{
			int32 A, B; WeaponDamage(Kind, t, A, B, t);
			HDText(FString::Printf(TEXT("Damage %d-%d"), A, B), FLinearColor(1.f, 0.6f, 0.5f), CX + 8.f, Y, Font, 0.95f); Y += 20.f;
			if (!AllowsShield(Kind)) { HDText(TEXT("Two-handed"), FLinearColor(0.7f, 0.7f, 0.7f), CX + 8.f, Y, Font, 0.85f); }
			Y += 20.f;
		}
		else
		{
			HDText(Kind == K_Shield ? FString::Printf(TEXT("Health %d, %s"), ShieldGuard(Id), *WeightText(ShieldWeight(Id))) : FString::Printf(TEXT("Stops %d%%, %s"), ArmourProtect(FullVariant(Id)), *WeightText(PieceWeight(Kind, FullVariant(Id)))), FLinearColor(0.6f, 0.78f, 1.f), CX + 8.f, Y, Font, 0.85f); Y += 20.f;
			if (Kind == K_Boots) HDText(FString::Printf(TEXT("Stamina x%.2f"), BootStaminaMult(t)), FLinearColor(0.6f, 0.9f, 0.6f), CX + 8.f, Y, Font, 0.85f);
			Y += 20.f;
		}

		// Materials: have / need
		HDText(TEXT("MATERIALS"), FLinearColor(0.65f, 0.65f, 0.65f), CX + 8.f, Y, Font, 0.85f); Y += 20.f;
		bool bHaveAll = true;
		for (int32 i = 0; i < 3; ++i)
		{
			if (R.Num[i] <= 0) continue;
			const int32 Have = Skills->GetItemCount(R.Mat[i]);
			const bool bOk = Have >= R.Num[i];
			if (!bOk) bHaveAll = false;
			DrawIcon(MaterialId(R.Mat[i]), CX + 6.f, Y - 3.f, 24.f);
			HDText(FString::Printf(TEXT("%s %d/%d"), MaterialName(R.Mat[i]), Have, R.Num[i]), bOk ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 34.f, Y, Font, 0.85f);
			Y += 26.f;
		}

		const bool bLevelOk = Lv >= R.Level;
		Y += 6.f;
		HDText(FString::Printf(TEXT("Needs Smithing %d"), R.Level), bLevelOk ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.45f, 0.4f), CX + 8.f, Y, Font, 0.95f); Y += 24.f;
		HDText(FString::Printf(TEXT("+%d XP"), R.XP), FLinearColor(0.5f, 0.85f, 1.f), CX + 8.f, Y, Font, 0.95f);

		const bool bCan = bHaveAll && bLevelOk;
		if (Btn(CX + 10.f, CY + CH - 50.f, CW - 20.f, 38.f, TEXT("SMITH"), bCan, false, 1.1f))
		{
			const int32 Count = bArrows ? ArrowBundle : 1;
			if (!Skills->CanAdd(Id, Count)) { ShopMsg = TEXT("Your pack is full."); ShopMsgUntil = Now + 3.f; }
			else Knight->Inv(EInvOp::Smith, bArrows ? -1 : Kind, bArrows ? ARow : t, Style);   // the server checks the recipe and makes it
		}
		if (Over(CX, CY, CW, CH - 56.f)) ItemTip(Id);
	}
	if (Now < ShopMsgUntil) HDText(ShopMsg, FLinearColor(0.6f, 1.f, 0.6f), PX + 370.f, PY + PH - 64.f, Font, 1.1f);
	HDText(bBars ? FString(TEXT("The furnace: bronze is copper and tin ore, steel iron ore and coal, silver silver ore and coal.   E or X to leave."))
		: bArrows ? FString(TEXT("Arrows: wood for the shaft, iron or silver for the head; eagle arrows need Eagle Feathers. Anyone can shoot any arrow.   E or X to leave."))
		: IsArmorKind(Kind) ? FString(TEXT("Knight's Armor: one silver look, smithed from silver bars and worn from level 1.   E or X to leave."))
		: FString(TEXT("Bronze, steel and silver gear: smithed from bars (smelt them first, top of the list).   E or X to leave.")), FLinearColor(0.7f, 0.7f, 0.7f), PX + 30.f, PY + PH - 30.f, Font, 0.95f);
}


// ---------------------------------------------------------------------------------------------------
// The bank: your pack on the left, 300 bank slots (5 pages) on the right. Click to move a stack across.
// ---------------------------------------------------------------------------------------------------
void AKnightHUD::DrawBankScreen(AKnightCharacter* Knight)
{
	USkillComponent* Sk = Knight->GetSkills();
	UFont* Font = GEngine->GetMediumFont();
	const float PW = 1090.f, PH = BankTab == 1 ? 730.f : 640.f;   // (the Market tab is a little taller)
	const float PX = FMath::Max(0.f, Canvas->ClipX - PW - 30.f), PY = (Canvas->ClipY - PH) * 0.5f;   // right side, so the keeper the shop camera frames stands clear on the left (owner 2026-11-20)
	Panel(PX, PY, PW, PH);
	WindowTitle(BankTab == 1 ? TEXT("THE MARKET") : TEXT("THE VAULT"), PX + 30.f, PY + 14.f, 1.8f);
	if (CloseBtn(PX, PY, PW)) { Knight->CloseBank(); return; }
	// (2026-11-26, Docs/EconomyPlan.md) two tabs: the vault (the account's, shared by the knight, troll and wizard) and the game-wide Market
	if (Btn(PX + PW - 380.f, PY + 16.f, 140.f, 34.f, TEXT("VAULT"), true, BankTab == 0, 1.0f)) BankTab = 0;
	if (Btn(PX + PW - 230.f, PY + 16.f, 140.f, 34.f, TEXT("MARKET"), true, BankTab == 1, 1.0f) && BankTab != 1) { BankTab = 1; MktAskAt = -100.0; }
	if (BankTab == 1) { DrawMarketTab(Knight, PX, PY, PW, PH); return; }

	auto SlotBox = [&](float X, float Y, float S, bool bOver)
	{
		Tile(X, Y, S, S, bOver ? FLinearColor(0.85f, 0.93f, 1.f) : FLinearColor(0.6f, 0.72f, 0.88f), bOver ? 0.36f : 0.2f);
	};

	// ----- Your pack -----
	HDText(TEXT("YOUR PACK  (click to deposit)"), FLinearColor(1.f, 0.85f, 0.3f), PX + 30.f, PY + 62.f, Font, 1.1f);
	const float SS = 74.f, Gap = 6.f;
	const float GX = PX + 30.f, GY = PY + 94.f;
	for (int32 i = 0; i < NumSlots; ++i)
	{
		const float X = GX + (i % 4) * (SS + Gap), Y = GY + (i / 4) * (SS + Gap);
		const bool bOver = Over(X, Y, SS, SS);
		SlotBox(X, Y, SS, bOver);
		const FInvSlot S = Sk->Slots[i];
		if (S.Id == 0) continue;
		DrawIconIn(S.Id, X + 8.f, Y + 6.f, SS - 16.f, X, Y, SS, SS);
		if (StackSize(S.Id) > 1) HDText(FString::Printf(TEXT("%d"), S.Count), FLinearColor::White, X + SS - 28.f, Y + SS - 22.f, Font, 1.0f);
		if (bOver)
		{
			ItemTip(S.Id, S.Size);
			if (bUIClick) Knight->Inv(EInvOp::BankDeposit, i);
		}
	}
	if (Btn(GX, GY + 4 * (SS + Gap) + 8.f, 4 * (SS + Gap) - Gap, 34.f, TEXT("DEPOSIT EVERYTHING"), true, false, 1.0f))
	{
		Knight->Inv(EInvOp::BankDeposit, -1);
	}

	// ----- The bank: 10 x 6 per page -----
	const int32 Cols = 10, Rows = 6, PerPage = Cols * Rows;
	const int32 Pages = (USkillComponent::NumBankSlots + PerPage - 1) / PerPage;
	BankPage = FMath::Clamp(BankPage, 0, Pages - 1);
	if (APlayerController* PC = GetOwningPlayerController())
	{
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) BankPage = FMath::Min(Pages - 1, BankPage + 1);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) BankPage = FMath::Max(0, BankPage - 1);
	}
	const float BX0 = PX + 400.f, BS = 58.f, BG = 6.f;
	HDText(FString::Printf(TEXT("BANK  %d / %d slots used   (click to take out)"), Sk->BankUsed(), USkillComponent::NumBankSlots), FLinearColor(1.f, 0.85f, 0.3f), BX0, PY + 62.f, Font, 1.1f);
	for (int32 k = 0; k < PerPage; ++k)
	{
		const int32 Idx = BankPage * PerPage + k;
		const float X = BX0 + (k % Cols) * (BS + BG), Y = GY + (k / Cols) * (BS + BG);
		const bool bOver = Over(X, Y, BS, BS);
		SlotBox(X, Y, BS, bOver);
		if (!Sk->Bank.IsValidIndex(Idx)) continue;
		const FInvSlot S = Sk->Bank[Idx];
		if (S.Id == 0) continue;
		DrawIconIn(S.Id, X + 6.f, Y + 4.f, BS - 12.f, X, Y, BS, BS);
		if (StackSize(S.Id) > 1) HDText(FString::Printf(TEXT("%d"), S.Count), FLinearColor::White, X + BS - 26.f, Y + BS - 20.f, Font, 0.85f);
		if (bOver)
		{
			ItemTip(S.Id, S.Size);
			if (bUIClick) Knight->Inv(EInvOp::BankWithdraw, Idx);
		}
	}
	const float PgY = GY + Rows * (BS + BG) + 10.f;
	if (Btn(BX0, PgY, 90.f, 32.f, TEXT("< PREV"), BankPage > 0, false, 1.0f)) BankPage = FMath::Max(0, BankPage - 1);
	if (Btn(BX0 + 100.f, PgY, 90.f, 32.f, TEXT("NEXT >"), BankPage < Pages - 1, false, 1.0f)) BankPage = FMath::Min(Pages - 1, BankPage + 1);
	HDText(FString::Printf(TEXT("Page %d / %d   (mouse wheel also turns pages)"), BankPage + 1, Pages), FLinearColor(0.8f, 0.8f, 0.8f), BX0 + 210.f, PgY + 6.f, Font, 1.0f);
	// Weapons can be dragged from the weapon bar (at the bottom of the screen) onto the bank
	if (bHotCells && bUIClick && BankDragHot < 0)
		for (int32 h = 0; h < 5; ++h)
			if (Sk->Hotbar[h] != 0 && Over(HotCellX[h], HotCellY[h], HotCellS, HotCellS)) BankDragHot = h;
	if (BankDragHot >= 0)
	{
		if (Sk->Hotbar[BankDragHot] != 0) DrawIcon(Sk->Hotbar[BankDragHot], UIMouseX - 28.f, UIMouseY - 28.f, 56.f);
		if (bUIRelease || !bUIWasDown)
		{
			if (Over(PX, PY, PW, PH)) Knight->Inv(EInvOp::BankDepositHot, BankDragHot);
			BankDragHot = -1;
		}
	}
	HDText(TEXT("Worn gear stays on you. Drag weapons from your weapon bar onto the bank to store them. Press E to close."), FLinearColor(0.7f, 0.7f, 0.7f), PX + 30.f, PY + PH - 34.f, Font, 1.0f);
}


