#include "KnightCharacter.h"
#include "TrollGuards.h"
#include "KnightMovement.h"
#include "Messages.h"
#include "SkillComponent.h"
#include "Inventory.h"
#include "Store.h"
#include "Loot.h"
#include "JeebProps.h"
#include "Projectile.h"
#include "GearWall.h"
#include "EngineUtils.h"
#include "Npc.h"
#include "Terrain.h"
#include "OakHill.h"
#include "Cottage.h"
#include "HouseInterior.h"
#include "HouseLoot.h"
#include "ResourceNode.h"
#include "KnightHUD.h"
#include "KnightGameState.h"
#include "KnightGameMode.h"
#include "KnightPlayerController.h"
#include "JeebSave.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Pond.h"
#include "JeebRecords.h"
#include "Deeds.h"
#include "GameFramework/CharacterMovementComponent.h"

using namespace JeebItems;

// ---------------------------------------------------------------------------------------------------
// Requests: everything that changes a player's pack, gear or money goes through here.
// Online the player's machine only asks (ServerInv); the server checks the request against ITS copy of the world (is the
// player beside the banker, do they have the ingots, is that really the item in that slot?) and only then does it. The result
// reaches the player by replication (USkillComponent). In single player, or for the host of a listen server, it runs at once.
// ---------------------------------------------------------------------------------------------------
void AKnightCharacter::Inv(EInvOp Op, int32 A, int32 B, int32 C, AActor* Target, FVector At)
{
	if (HasAuthority()) DoInv(Op, A, B, C, Target, At);
	else ServerInv(Op, A, B, C, Target, At);
}

void AKnightCharacter::ServerInv_Implementation(EInvOp Op, int32 A, int32 B, int32 C, AActor* Target, FVector_NetQuantize At)
{
	DoInv(Op, A, B, C, Target, At);
}

void AKnightCharacter::SaveNow()
{
	if (!HasAuthority()) { ServerSaveNow(); return; }
	if (GetNetMode() == NM_Standalone) { if (Skills) UJeebSave::Save(Skills); return; }   // single player: the save on this PC
	ServerSaveNow_Implementation();
}

void AKnightCharacter::ServerSaveNow_Implementation()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastSaveAsk < 5.0) return;   // (it saves every minute anyway)
	LastSaveAsk = Now;
	if (AKnightGameMode* GM = GetWorld()->GetAuthGameMode<AKnightGameMode>()) GM->SaveCharacter(Cast<AKnightPlayerController>(GetController()));
}

bool AKnightCharacter::NearTrader(uint8 InRole) const
{
	for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
	{
		if (static_cast<uint8>(It->GetRole()) == InRole && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 800.f
			&& FMath::Abs(It->GetActorLocation().Z - GetActorLocation().Z) < 400.f) return true;   // (2026-12-06: never a keeper in a step-through room high above, or from it)
	}
	// Oak Hill's shop counters (no shopkeepers there yet): the same range from the counter, worked out from the town's fixed plan
	// on the server itself (OakHill.h), never from anything the player sent
	const ENpcRole AskRole = static_cast<ENpcRole>(InRole);
	const bool bShop = AskRole == ENpcRole::Shopkeeper || AskRole == ENpcRole::Blacksmith || AskRole == ENpcRole::Banker;
	if (bShop)
	{
		const JeebOakHill::EShop Shop = AskRole == ENpcRole::Blacksmith ? JeebOakHill::EShop::Smith : AskRole == ENpcRole::Banker ? JeebOakHill::EShop::Bank : JeebOakHill::EShop::Store;
		const FVector P = GetActorLocation();
		if (const JeebOakHill::FCounter* C = JeebOakHill::NearCounter(Shop, P.X, P.Y, 800.f))
			return FMath::Abs(P.Z - 90.f - JeebTerrain::HeightAt(C->At.X, C->At.Y)) < 400.f;
	}
	return false;
}

void AKnightCharacter::ShopNote(const FString& Text, float Seconds)
{
	if (IsLocallyControlled())
	{
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (AKnightHUD* H = PC ? Cast<AKnightHUD>(PC->GetHUD()) : nullptr) H->SetShopMsg(Text, Seconds);
	}
	else if (GetNetMode() != NM_Standalone) ClientShopNote(Text, Seconds);
}

void AKnightCharacter::ClientShopNote_Implementation(const FString& Text, float Seconds)
{
	ShopNote(Text, Seconds);
}

// The server started or stopped our gathering: play (or stop) the working animation here
void AKnightCharacter::ClientGather_Implementation(FVector_NetQuantize At, uint8 Skill, bool bStart)
{
	if (!bStart) { EndGathering(); return; }
	for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), At) < 5.f) { BeginGathering(*It, static_cast<ESkillType>(Skill)); return; }
	}
}

void AKnightCharacter::ClientDrank_Implementation(uint8 Type)
{
	ApplyPotion(Type);
}

void AKnightCharacter::ClientUnlockHut_Implementation(FVector_NetQuantize At)
{
	for (TActorIterator<ACottage> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), At) < 5.f) { if (It->IsLocked()) It->Unlock(); return; }
	}
}

void AKnightCharacter::ApplyPotion(int32 T)
{
	if (T < 0 || T >= NumPotions()) return;
	const FPotionRow& P = PotionRow(T);   // what it does and how strongly: Potions.csv
	const float Now = GetWorld()->GetTimeSeconds();
	switch (P.Effect)
	{
	case PE_Speed:  SpeedUntil = Now + P.Seconds; SpeedPotionMul = P.Amount; break;
	case PE_Heal:   Health = FMath::Min((float)MaxHealth, Health + MaxHealth * P.Amount); break;
	case PE_Vigour: VigourUntil = Now + P.Seconds; VigourMul = P.Amount; break;   // the bigger bar is worked out in Tick (the extra comes full)
	case PE_Radar:  RadarUntil = Now + P.Seconds; LastRadarScan = -10.0; break;
	case PE_Invis:  { const float Secs = JeebTune::V().InvisSeconds > 0.f ? JeebTune::V().InvisSeconds : P.Seconds; if (HasAuthority()) StartInvisible(Secs); else InvisUntil = Now + Secs; } break;   // (Tuning.ini [Invisibility] Seconds)
	default: break;
	}
	if (PotionReadyAt.Num() <= T) PotionReadyAt.SetNumZeroed(T + 1);
	PotionReadyAt[T] = Now + P.Cooldown;
}

void AKnightCharacter::DoInv(EInvOp Op, int32 A, int32 B, int32 C, AActor* Target, const FVector& At)
{
	if (!Skills || !HasAuthority()) return;
	USkillComponent* Sk = Skills;
	bool bGear = false;   // the worn gear or the weapon in hand may have changed: redraw the knight
	const FColor Warn = FColor::Orange;

	auto FindCottage = [&]() -> ACottage*
	{
		for (TActorIterator<ACottage> It(GetWorld()); It; ++It)
			if (FVector::Dist2D(It->GetActorLocation(), At) < 5.f && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 900.f) return *It;
		return nullptr;
	};
	auto Named = [](int32 Id, int32 Count) { return Count > 1 ? FString::Printf(TEXT("%d %s"), Count, *ItemName(Id)) : ItemName(Id); };
	auto ArmourBusy = [&](bool bArmour) { if (bArmour && (StunLeft > 0.f || MoveLocked())) { Sk->Say(2.f, Warn, TEXT("Not in the middle of a fight.")); return true; } return false; };

	// On a rock face, in a mantle or in the water (2026-11-13): his hands are busy, so no taking a weapon in hand and nothing done to the world
	// (the client refuses these too; this is the server's own check)
	if (InClimbMove() && (Op == EInvOp::Select || Op == EInvOp::Gather || Op == EInvOp::PickArrow || Op == EInvOp::PickLock
		|| Op == EInvOp::HutLoot || Op == EInvOp::ToggleDoor || Op == EInvOp::HouseDoor || Op == EInvOp::TakeFromWall || Op == EInvOp::BoxSearch || Op == EInvOp::BoxPick)) return;

	// (trollfill 2026-11-28, owner: "I want the NPCs in Steele Creek to not do business with knights") the server's own class flags and position
	if ((Op == EInvOp::BankDeposit || Op == EInvOp::BankWithdraw || Op == EInvOp::BankDepositHot || Op == EInvOp::SellAll || Op == EInvOp::SellSlot
		|| Op == EInvOp::Buy || Op == EInvOp::Gamble || Op == EInvOp::Smith || Op == EInvOp::Smelt) && JeebTrollGuards::ShopRefuses(this))
	{
		Sk->Say(4.f, Warn, TEXT("The trolls of Steele Creek don't deal with knights. \"Get out, tin-can.\""));
		UE_LOG(LogTemp, Log, TEXT("JEEBGUARD shop refuses knight %s (op %d)"), *GetName(), int32(Op));
		return;
	}

	switch (Op)
	{
	// ---- the pack, the weapon bar and worn gear ----
	// (2026-11-03: armour can be taken off, so changing it is refused while stunned or knocked down: no mid-combo gear tricks)
	case EInvOp::Equip:         if (Sk->Slots.IsValidIndex(A) && IsTorch(Sk->Slots[A].Id)) { ToggleTorch(); break; }   // (2026-11-27: equipping a torch lights it, KnightCharacterLight.cpp)
	                            if (ArmourBusy(Sk->Slots.IsValidIndex(A) && IsGear(Sk->Slots[A].Id) && IsArmorKind(KindOf(Sk->Slots[A].Id)))) break; bGear = Sk->EquipFromSlot(A); break;
	case EInvOp::UnequipHot:    if (Sk->UnequipHotbar(A)) bGear = true; else Sk->Say(2.f, Warn, TEXT("No room in your inventory.")); break;
	case EInvOp::UnequipWorn:   if (ArmourBusy(IsArmorKind(A))) break; if (Sk->UnequipWorn(A, B != 0)) bGear = true; else Sk->Say(2.f, Warn, TEXT("No room in your inventory.")); break;
	case EInvOp::SwapInvHot:    bGear = Sk->SwapInvHotbar(A, B); break;
	case EInvOp::SwapInv:       Sk->SwapInv(A, B); break;
	case EInvOp::SwapHot:       bGear = Sk->SwapHotbar(A, B); break;
	case EInvOp::SwapInvWorn:   if (ArmourBusy(IsArmorKind(B))) break; bGear = Sk->SwapInvWorn(A, B, C != 0); break;
	case EInvOp::SwapInvPotion:
		// (owner 2026-11-06: the slot stays as it is until the potion he just drank is ready again. Only this request is refused: the death kit and loot still work.)
		{
			float Wait = 0.f;
			for (int32 i = 0; i < PotionReadyAt.Num(); ++i) Wait = FMath::Max(Wait, GetPotionCooldownLeft(i));
			if (Wait > 0.f) { Sk->Say(2.f, FColor::Orange, FString::Printf(TEXT("You can't change potions yet: %d s more."), FMath::CeilToInt(Wait))); break; }
		}
		Sk->SwapInvPotion(A);
		break;
	case EInvOp::Select:
		if (A >= 0 && A < JeebItems::NumHotbar && A != Sk->Selected && Sk->Hotbar[A] != 0) { Sk->SetSelected(A); bAttacking = false; bCharging = false; bGear = true; }
		break;

	// ---- dropping things on the ground ----
	case EInvOp::DropPack:
	{
		if (!Sk->Slots.IsValidIndex(A)) break;
		FInvSlot& S = Sk->Slots[A];
		if (S.Id == 0 || S.Count <= 0) break;
		const int32 N = FMath::Clamp(B, 1, S.Count);
		TArray<FInvSlot> Items;
		Items.Add(FInvSlot(S.Id, N, S.Size));
		S.Count -= N;
		if (S.Count <= 0) { S.Id = 0; S.Count = 0; S.Size = 0; }
		DropBag(Items, 0);
		break;
	}
	case EInvOp::DropIngots:
	{
		const int32 N = FMath::Clamp(A, 0, Sk->GetIngots());
		if (N > 0 && Sk->SpendIngots(N)) DropBag(TArray<FInvSlot>(), N);
		break;
	}
	case EInvOp::DropHot:
	{
		if (A < 0 || A >= 5 || Sk->Hotbar[A] == 0) break;
		TArray<FInvSlot> Items;
		Items.Add(FInvSlot(Sk->Hotbar[A], 1));
		Sk->Hotbar[A] = 0;
		DropBag(Items, 0);
		bGear = true;
		break;
	}

	// ---- the bank (beside the banker) ----
	case EInvOp::BankDeposit:
		if (!NearTrader(static_cast<uint8>(ENpcRole::Banker))) break;
		if (A < 0) { for (int32 i = 0; i < Sk->Slots.Num(); ++i) Sk->BankDeposit(i); }
		else Sk->BankDeposit(A);
		break;
	case EInvOp::BankDepositHot:
		if (!NearTrader(static_cast<uint8>(ENpcRole::Banker))) break;
		if (Sk->BankDepositHot(A)) bGear = true;
		else Sk->Say(2.f, Warn, TEXT("The bank has no room for it."));
		break;
	case EInvOp::BankWithdraw:
		if (NearTrader(static_cast<uint8>(ENpcRole::Banker))) Sk->BankWithdraw(A);
		break;

	// ---- the trading post (beside the shopkeeper) ----
	case EInvOp::SellAll:
	{
		if (!(NearTrader(static_cast<uint8>(ENpcRole::Shopkeeper)) || NearBroomStall()) || A < 0 || A > static_cast<int32>(EItemType::Bass)) break;   // (2026-11-26: Silver Point's shop buys too)   // (the last material: before 2026-11-22 this stopped at Bones, so the newer ores could not be sold in one go)
		const int32 Pay = Sk->SellAll(static_cast<EItemType>(A));
		if (Pay > 0) UDeedsComponent::Note(this, JeebDeeds::EKind::Sell, MaterialName(static_cast<EItemType>(A)));   // (2026-12-08, Deeds.h)
		ShopNote(FString::Printf(TEXT("Sold for %d ingots."), Pay));
		break;
	}
	case EInvOp::SellSlot:
	{
		if (!(NearTrader(static_cast<uint8>(ENpcRole::Shopkeeper)) || NearBroomStall()) || !Sk->Slots.IsValidIndex(A)) break;
		FInvSlot& S = Sk->Slots[A];
		if (S.Id == 0 || S.Id != B || !(IsGear(S.Id) || IsArrow(S.Id) || (S.IsSized() && JeebProps::IsFishItem(S.Id)))) break;   // (the slot changed since the player clicked)
		const int32 Pay = IsArrow(S.Id) ? S.Count : IsMaterial(S.Id) ? SellValue(MaterialType(S.Id)) * S.Count : GearSellPrice(S.Id) * S.Count;
		Sk->AddIngots(Pay);
		ShopNote(FString::Printf(TEXT("Sold %s%s for %d ingots."), *ItemName(S.Id), S.IsSized() ? *FString::Printf(TEXT(" (%s)"), *JeebProps::FishSizeText(S.Id, S.Size)) : TEXT(""), Pay));
		UE_LOG(LogTemp, Log, TEXT("JEEBFISHSIZE sold %s size %d for %d"), *ItemName(S.Id), S.Size, Pay);
		UDeedsComponent::Note(this, JeebDeeds::EKind::Sell, ItemName(S.Id));   // (2026-12-08, Deeds.h)
		S.Id = 0; S.Count = 0; S.Size = 0;
		break;
	}
	case EInvOp::Buy:
	{
		const bool bStall = NearBroomStall();
		if (!NearTrader(static_cast<uint8>(ENpcRole::Shopkeeper)) && !bStall) break;
		TArray<JeebStore::FWare>& Wares = JeebStore::Stock();
		if (!Wares.IsValidIndex(A) || Wares[A].Id != B) { ShopNote(TEXT("The stock has just changed. Have another look.")); break; }
		JeebStore::FWare& W = Wares[A];
		// (2026-11-26, Docs/EconomyPlan.md) shops by town: wizard goods only at Silver Point, knight goods only at Oak Hill and Blackrock, troll goods at Steele Creek
		const JeebShops::ETown Town = bStall ? JeebShops::T_SilverPoint : JeebShops::TownAt(GetActorLocation().X, GetActorLocation().Y);
		if (!JeebShops::Sells(Town, W.Id)) { ShopNote(FString::Printf(TEXT("That isn't sold in %s."), JeebShops::TownName(Town))); UE_LOG(LogTemp, Log, TEXT("JEEBSHOP %s refused %s in %s"), *GetName(), *ItemName(W.Id), JeebShops::TownName(Town)); break; }
		if (W.Stock <= 0) ShopNote(TEXT("Sold out."));
		else if (Sk->GetIngots() < W.Price) ShopNote(TEXT("Not enough ingots."));
		else if (!Sk->CanAdd(W.Id, W.Count)) ShopNote(TEXT("Your pack is full."));
		else
		{
			Sk->SpendIngots(W.Price);
			Sk->AddInvItem(W.Id, W.Count);
			--W.Stock;
			ShopNote(FString::Printf(TEXT("Bought %s. It is in your pack (Tab)."), *Named(W.Id, W.Count)));
			UDeedsComponent::Note(this, JeebDeeds::EKind::Buy, ItemName(W.Id));   // (2026-12-08, Deeds.h)
			if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncStore();
		}
		break;
	}
	case EInvOp::BuyBroom:   // (Silver Point's broom stall, 2026-11-22: the price is the server's sheet, the stall's place the server's plan)
	{
		if (!NearBroomStall()) { UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s refused: not at the stall (%.0f cm off)"), *GetName(), FVector::Dist2D(GetActorLocation(), JeebBroom::StallSpot())); break; }
		const JeebBroom::FBroomRow& R = JeebBroom::Row(A);
		UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s asks for row %d id %d (expects %d, price %d, ingots %d, room %d)"), *GetName(), A, B, BroomId(A), R.Price, Sk->GetIngots(), Sk->CanAdd(B, 1) ? 1 : 0);
		if (A < 0 || A >= JeebBroom::NumBrooms() || BroomId(A) != B || R.Price <= 0) { ShopNote(TEXT("The stall has changed. Have another look.")); break; }
		if (Sk->GetIngots() < R.Price) ShopNote(TEXT("Not enough ingots."));
		else if (!Sk->CanAdd(B, 1)) ShopNote(TEXT("Your pack is full."));
		else
		{
			Sk->SpendIngots(R.Price);
			Sk->AddInvItem(B, 1);
			ShopNote(FString::Printf(TEXT("Bought %s. It is in your pack (Tab). Press T to ride it."), *ItemName(B)));
			UDeedsComponent::Note(this, JeebDeeds::EKind::Buy, { FString(TEXT("Broom")), ItemName(B) });   // (2026-12-08, Deeds.h)
			UE_LOG(LogTemp, Log, TEXT("JEEBBROOM %s bought %s for %d ingots"), *GetName(), *ItemName(B), R.Price);
		}
		break;
	}
	case EInvOp::Gamble:
	{
		if (!NearTrader(static_cast<uint8>(ENpcRole::Shopkeeper))) break;
		const int64 Hour = JeebStore::HourNow();
		if (Sk->LastGambleHour == Hour || Sk->GetIngots() < JeebStore::GamblePrice) break;
		FRandomStream R(static_cast<int32>(FPlatformTime::Cycles()));
		int32 Id = 0, Count = 0;
		const int32 Row = JeebStore::RollGamble(R, Id, Count);
		if (Id != 0 && !Sk->CanAdd(Id, Count)) { ShopNote(TEXT("Make room in your pack first."), 6.f); break; }
		Sk->SpendIngots(JeebStore::GamblePrice);
		Sk->LastGambleHour = Hour;
		if (Id == 0) Sk->AddIngots(Count);
		else Sk->AddInvItem(Id, Count);
		const FString Got = Id == 0 ? FString::Printf(TEXT("%d ingots"), Count) : Named(Id, Count);
		ShopNote(FString::Printf(TEXT("The satchel holds... %s!  (a %.1f%% chance)"), *Got, JeebStore::GambleTable()[Row].Percent), 6.f);
		break;
	}

	// ---- the smithy (beside the blacksmith): A kind (-1 arrows), B tier, C style (armour: classic/light/heavy; shields:
	// kite/round/tower; 0 for everything else) ----
	case EInvOp::Smith:
	{
		if (!NearTrader(static_cast<uint8>(ENpcRole::Blacksmith))) break;
		if (A == -3) { SmithTorchNow(); break; }   // (2026-11-27) torches: Tuning.ini [Light], KnightCharacterLight.cpp
		const bool bArrows = A < 0;
		if (bArrows) { SmithArrowsNow(B); break; }   // (2026-11-26) B is the arrow's row in Arrows.csv: its own recipe and Smithing level
		if (B < 0 || B >= NumTiers) break;
		if (!bArrows && (!(IsWeaponKind(A) || IsArmorKind(A) || A == K_Shield) || IsRetiredKind(A))) break;   // (no katanas: taken out of the game)
		const bool bStyled = !bArrows && (IsArmorKind(A) || A == K_Shield);
		if (C < 0 || C >= (bStyled ? (A == K_Shield ? NumShieldStyles : NumArmourStyles) : 1)) break;   // (never trust the style sent)
		if (IsArmorKind(A) && IsKnightStyle(C)) { C = AS_Classic; B = T_Silver; }   // (Knight's Armor, 2026-11-26: one piece, made of silver bars)
		if (IsVaulted(IsArmorKind(A) ? ArmourId(A, C, B) : A == K_Shield ? ShieldId(C, B) : GearId(A, B))) { ShopNote(TEXT("The smith doesn't make that any more.")); break; }   // (vaulted, 2026-11-27)
		const FRecipe R = SmithRecipe(bArrows ? K_Bow : A, B, bArrows, IsArmorKind(A) ? C : 0);
		const int32 Id = bArrows ? ArrowId(B) : IsArmorKind(A) ? ArmourId(A, C, B) : A == K_Shield ? ShieldId(C, B) : GearId(A, B);
		const int32 Count = bArrows ? ArrowBundle : 1;
		if (Sk->GetLevel(ESkillType::Smithing) < R.Level) { ShopNote(FString::Printf(TEXT("You need Smithing level %d."), R.Level)); break; }
		if (!KnightCanUseTier(B)) { ShopNote(FString::Printf(TEXT("%s is for %s; the smith won't make it for a knight."), TierName(B), TierClass(B) == 2 ? TEXT("trolls") : TEXT("wizards"))); break; }
		bool bHave = true;
		for (int32 i = 0; i < 2; ++i) if (R.Num[i] > 0 && Sk->GetItemCount(R.Mat[i]) < R.Num[i]) bHave = false;
		if (!bHave) { ShopNote(TEXT("You don't have the materials.")); break; }
		if (!Sk->CanAdd(Id, Count)) { ShopNote(TEXT("Your pack is full.")); break; }
		for (int32 i = 0; i < 2; ++i) if (R.Num[i] > 0) Sk->RemoveItems(MaterialId(R.Mat[i]), R.Num[i]);
		Sk->AddInvItem(Id, Count);
		Sk->AddXP(ESkillType::Smithing, R.XP);
		UDeedsComponent::Note(this, JeebDeeds::EKind::Craft, { FString(TEXT("Smith")), FString(TEXT("Gear")), ItemName(Id) });   // (2026-12-08, Deeds.h)
		ShopNote(FString::Printf(TEXT("Smithed %s. It is in your pack (Tab)."), bArrows ? *FString::Printf(TEXT("%d %s arrows"), ArrowBundle, TierName(B)) : *ItemName(Id)));
		break;
	}
	// ---- the furnace at the smithy (2026-11-27, the metals rework): A the bar's material, B how many. One of each of its two ores per bar (Materials.csv
	// Smelt1, Smelt2), at its Smithing level; Smithing XP per bar. The server makes as many as the ores and the pack allow (at most B, at most 28). ----
	case EInvOp::Smelt:
	{
		if (!NearTrader(static_cast<uint8>(ENpcRole::Blacksmith))) break;
		if (A < 0 || A >= Tables().Materials.Num()) break;
		const EItemType Bar = static_cast<EItemType>(A);
		const FMaterialRow& M = MaterialRow(Bar);
		if (!M.bSmelted || M.bVaulted) break;   // (never trust the bar sent)
		const int32 Lv = Sk->GetLevel(ESkillType::Smithing);
		if (Lv < M.SmeltLevel) { ShopNote(FString::Printf(TEXT("You need Smithing level %d to smelt %s."), M.SmeltLevel, *M.Name)); UE_LOG(LogTemp, Log, TEXT("JEEBSMELT %s refused %s: Smithing %d of %d"), *GetName(), *M.Name, Lv, M.SmeltLevel); break; }
		const int32 Have0 = Sk->GetItemCount(M.Smelt[0]), Have1 = Sk->GetItemCount(M.Smelt[1]);
		int32 N = FMath::Min3(FMath::Clamp(B, 1, 28), Have0, Have1);
		if (M.Smelt[0] == M.Smelt[1]) N = FMath::Min(N, Have0 / 2);
		if (N <= 0) { ShopNote(FString::Printf(TEXT("Each %s takes one %s and one %s."), *M.Name, MaterialName(M.Smelt[0]), MaterialName(M.Smelt[1]))); break; }
		while (N > 0 && !Sk->CanAdd(MaterialId(Bar), N)) --N;
		if (N <= 0) { ShopNote(TEXT("Your pack is full.")); break; }
		Sk->RemoveItems(MaterialId(M.Smelt[0]), N);
		Sk->RemoveItems(MaterialId(M.Smelt[1]), N);
		Sk->AddInvItem(MaterialId(Bar), N);
		Sk->AddXP(ESkillType::Smithing, M.SmeltXP * N);
		UDeedsComponent::Note(this, JeebDeeds::EKind::Craft, { FString(TEXT("Smelt")), M.Name }, N);   // (2026-12-08, Deeds.h)
		ShopNote(FString::Printf(TEXT("Smelted %d %s%s. They are in your pack (Tab)."), N, *M.Name, N > 1 ? TEXT("s") : TEXT("")));
		UE_LOG(LogTemp, Log, TEXT("JEEBSMELT %s smelted %d %s (Smithing %d, +%d XP): now %d bars, %d %s, %d %s"), *GetName(), N, *M.Name, Lv, M.SmeltXP * N, Sk->GetItemCount(Bar), Sk->GetItemCount(M.Smelt[0]), MaterialName(M.Smelt[0]), Sk->GetItemCount(M.Smelt[1]), MaterialName(M.Smelt[1]));
		break;
	}

	// ---- potions: the one in the potion slot, if that kind is ready ----
	case EInvOp::Drink:
	{
		FInvSlot& P = Sk->PotionSlot;
		if (P.Id == 0 || !IsPotion(P.Id) || P.Count <= 0) { Sk->Say(2.f, Warn, TEXT("No potion in the potion slot.")); ClientDrinkRefused(); break; }
		const int32 T = PotionType(P.Id);
		const float Left = GetPotionCooldownLeft(T);
		if (Left > 0.f)
		{
			Sk->Say(2.f, Warn, FString::Printf(TEXT("%s is not ready yet (%d s)."), PotionName(T), FMath::CeilToInt(Left)));
			ClientDrinkRefused();
			break;
		}
		// (it takes time now: TickDrink uses it up at the end, if he gets that far)
		if (CanDrinkNow()) MulticastDrink(static_cast<uint8>(T), true);
		else ClientDrinkRefused();
		break;
	}

	// ---- drops and sacks on the ground (within reach) ----
	case EInvOp::PickArrow:
	{
		AProjectile* Arrow = Cast<AProjectile>(Target);
		if (!Arrow || Arrow->IsActorBeingDestroyed() || !Arrow->CanPickUp() || FVector::Dist(Arrow->GetActorLocation(), GetActorLocation()) > 400.f) break;
		if (Skills->AddInvItem(Arrow->GetArrowId(), 1)) Arrow->Destroy();
		else Skills->Say(2.f, FColor::Orange, TEXT("Your pack is full."));
		break;
	}
	case EInvOp::ChooseArrows:
		if (A == 0 || (IsArrow(A) && Sk->CountItem(A) > 0)) ArrowPick = A;
		break;
	case EInvOp::ChooseSpell:   // (the server checks the slot holds a spell he has learned and has the Magic level for)
		if (bIsWizard) Sk->PickSpellRow(A);
		break;
	case EInvOp::EquipSpell:
		if (bIsWizard) Sk->SetSpellCell(A, B);
		break;
	case EInvOp::CastSlot:
		if (bIsWizard && A >= 0 && A < USkillComponent::SpellSlots) Sk->CastSlot = uint8(A);
		break;
	case EInvOp::TakeFromWall:
	{
#if !UE_BUILD_SHIPPING
		// The MoveLab gear wall (test builds only). The wall exists only in MoveLab, built by the server too: the item comes
		// from the server's own peg, and the knight must stand by it. A refused take does not use up the 0.2 s wait.
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastWallTake < 0.2) break;
		for (TActorIterator<AGearWall> It(GetWorld()); It; ++It)
		{
			if (!It->GetPegs().IsValidIndex(A)) continue;
			const AGearWall::FPeg& P = It->GetPegs()[A];
			if (FVector::Dist(P.Pos, GetActorLocation()) > 480.f) break;   // (the player's machine offers pegs within 450 cm; a little slack for lag)
			LastWallTake = Now;
			if (Sk->AddInvItem(P.Id, P.Count)) Sk->Say(1.5f, FColor::White, FString::Printf(TEXT("Took the %s."), *JeebItems::ItemName(P.Id)));
			else Sk->Say(2.f, Warn, TEXT("Your pack is full."));
			break;
		}
#endif
		break;
	}
	case EInvOp::LootTakeAll:
	case EInvOp::LootTakeOne:
	case EInvOp::LootEquip:
	{
		ALootDrop* Drop = Cast<ALootDrop>(Target);
		if (!Drop || Drop->IsActorBeingDestroyed() || FVector::Dist2D(Drop->GetActorLocation(), GetActorLocation()) > 500.f) break;
		if (Drop->bOneTaker)
		{
			if (Drop->ClaimedBy.IsValid() && Drop->ClaimedBy.Get() != this) { if (USkillComponent* SkC = FindComponentByClass<USkillComponent>()) SkC->Say(2.5f, FColor(255, 170, 120), TEXT("Someone else has already claimed this gift.")); break; }
			Drop->ClaimedBy = this;
		}
		if (Op == EInvOp::LootTakeAll) Drop->TakeAll(this);
		else if (Op == EInvOp::LootTakeOne) { if (A < 0) Drop->TakeIngots(this); else Drop->TakeOne(A, this); }
		else if (!ArmourBusy(true)) bGear = Drop->EquipTo(A, this, B, C % 100, C >= 100);   // (no changing gear from a sack mid-fight either)
		break;
	}

	// ---- (2026-11-26) the chests, cupboards and crates in town houses: HouseLoot.cpp checks reach, level, rate and emptiness ----
	case EInvOp::BoxSearch: JeebHouseLoot::Search(this, At); break;
	case EInvOp::BoxPick:   JeebHouseLoot::StartPick(this, At); break;

	// ---- cottages: a stash of ingots, and picking a lock ----
	case EInvOp::ToggleDoor:
		if (ACottage* Hut = FindCottage())
		{
			Hut->ToggleDoor();
			if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncDoor(Hut);
		}
		break;
	case EInvOp::HouseDoor:
		// an open house's door: the server's copy is the real one; it must be within 4 m of him (his E reach is 2 m from the doorway)
		for (TActorIterator<AHouseInterior> It(GetWorld()); It; ++It)
			if (FVector::Dist2D(It->DoorKey(), At) < 5.f)
			{
				if (It->bPortal) { It->PortalMove(this); break; }   // (a RuneScape-style room: through the door, never opened; Docs/InteriorsPlan.md)
				if (FVector::Dist2D(It->DoorHandle(), GetActorLocation()) < 400.f && FMath::Abs(It->DoorHandle().Z - GetActorLocation().Z) < 300.f && It->ToggleDoor())
					if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncDoor(*It);
				break;
			}
		break;
	case EInvOp::HutLoot:
		if (ACottage* Hut = FindCottage())
		{
			const int32 Got = Hut->TakeLoot();
			if (Got > 0) { Sk->AddIngots(Got); Sk->Say(3.f, FColor::Yellow, FString::Printf(TEXT("You take %d ingots."), Got)); }
		}
		break;
	case EInvOp::PickLock:
	{
		ACottage* Hut = FindCottage();
		if (!Hut || !Hut->IsLocked()) break;
		const float Now = GetWorld()->GetTimeSeconds();
		const int32 Need = Hut->GetLockLevel();
		const int32 Lv = Sk->GetLevel(ESkillType::Lockpicking);
		if (Lv < Need) { Sk->Say(3.f, Warn, FString::Printf(TEXT("The lock is too fine for you. Lockpicking level %d needed."), Need)); break; }
		if (Now < PickCooldownUntil) break;
		PickCooldownUntil = Now + 1.0f;
		// Better than the lock's level: easier. Always at least a one-in-three chance.
		const float Chance = FMath::Clamp(0.35f + 0.06f * (Lv - Need), 0.35f, 0.95f);
		if (FMath::FRand() < Chance)
		{
			Hut->Unlock();
			if (AKnightGameState* GS = GetWorld()->GetGameState<AKnightGameState>()) GS->SyncDoor(Hut);   // (everyone sees it open)
			Sk->AddXP(ESkillType::Lockpicking, 15 + 6 * Need);
			Sk->Say(3.f, FColor::Green, TEXT("Click. The lock gives way."));
		}
		else
		{
			Sk->AddXP(ESkillType::Lockpicking, 3);
			Sk->Say(2.f, Warn, TEXT("The pick slips. Try again."));
		}
		break;
	}


	// ---- gathering: the server runs it; the player's machine is told to play the animation (ClientGather) ----
	case EInvOp::Gather:
		if (ActiveNode.IsValid()) break;
		for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), At) >= 5.f) continue;
			if (It->IsA<AFishingSpot>()) break;   // (2026-12-09: a fishing spot is cast at, EInvOp::FishCast)
			if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) <= It->ReachRadius() + 150.f) It->StartGathering(this);
			break;
		}
		break;

	// ---- (2026-11-26) the click while fishing ----
	case EInvOp::Reel:
		if (AFishingSpot* Spot = Cast<AFishingSpot>(ActiveNode.Get())) Spot->Reel(this);
		break;

	// ---- (2026-12-09) the cast and frog bait: KnightCharacterFish.cpp ----
	case EInvOp::FishWind: DoFishWind(); break;
	case EInvOp::FishCancel: if (Fish == 1) SetFish(0); break;
	case EInvOp::FishCast: DoFishCast(At, FMath::Clamp(A, 0, 1000) / 1000.f); break;
	case EInvOp::CatchFrog: DoCatchFrog(At); break;

	// ---- a fragment of lore, heard from a villager ----
	case EInvOp::Lore:
		for (TActorIterator<ANpc> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 900.f) { Sk->DiscoverLore(A); break; }
		}
		break;
	}

	if (bGear) RefreshEquipment();
}

// ---------------------------------------------------------------------------------------------------
// Combat and moves online. The player's own machine plays everything at once (so it feels instant); the server is told and
// does the same on its copy, where the blows actually land; everyone else is shown the swing (MulticastAttack) and the
// stance (RepMoveFlags).
// ---------------------------------------------------------------------------------------------------
void AKnightCharacter::SetBase(FMovementBaseInterfaceData* Data, const FName BoneName, bool bNotifyActor)
{
	if (Data)
	{
		const UObject* O = Data->GetMovementBaseObject();
		const UActorComponent* C = Cast<UActorComponent>(O);
		const AActor* A = C ? C->GetOwner() : Cast<AActor>(O);
		if (!A || !A->GetIsReplicated()) Data = nullptr;   // (world-space positions instead: they always match)
	}
	Super::SetBase(Data, BoneName, bNotifyActor);
}

void AKnightCharacter::ServerAttack_Implementation(uint8 Style, int8 Dir, float Charge)
{
	if (!Skills || Style > static_cast<uint8>(EAtkStyle::Dash) || Health <= 0.f || bKnockedDown || bDrinking || InClimbMove()) return;   // (InClimbMove: no swings on a rock face or in a mantle)
	if ((Style == static_cast<uint8>(EAtkStyle::Sweep) || Style == static_cast<uint8>(EAtkStyle::Dash)) && !FightsLikeSword(SelectedKind()) && !(Style == static_cast<uint8>(EAtkStyle::Dash) && WizardDashKind(SelectedKind()))) return;   // (the low sweep and the dash attack are sword moves)
	const double Now = FPlatformTime::Seconds();
	const bool bCombo = Style == static_cast<uint8>(EAtkStyle::Sweep) && IsKicking() && bKickLanded && StunLeft <= 0.f;   // (a landed kick cut short by the sweep)
	const int32 Held = SelectedKind();
	const float Fastest = FMath::Min(0.25f, 0.8f * (Held >= 0 ? JeebItems::WeaponBase(Held).Cooldown : 0.5f) * JeebTune::V().Jab1Share / (bIsTroll ? FMath::Clamp(JeebTune::V().TrollSwingSpeed, 0.5f, 3.f) : 1.f));   // (a little under the quickest swing this weapon has, the katana's first: a fixed limit dropped its second one)
	if (!bCombo && Now - LastServerAttack < Fastest) return;   // no weapon swings faster than this
	if (!bCombo && SmashTimeLeft() > 0.15f) return;   // nor before a smash attack's end lag, a kick, a sweep or hitstun is over (give or take the network)
	if (!bCombo && bAttacking && AttackDur + JabPause() - AttackT > 0.15f && JabPause() > 0.f) return;   // nor before this machine's own sword jab and the still moment after it are over (Tuning.ini Jab1Pause / Jab2Pause)
	LastServerAttack = Now;
	const EAtkStyle S = static_cast<EAtkStyle>(Style);
	if (S == EAtkStyle::Thrust) return;   // (the spear's charged thrust and its lunge are gone: Docs/ToRecreate.md)
	if (S == EAtkStyle::Cast && SelectedKind() != K_Wand && SelectedKind() != K_Staff) return;   // (only these cast; the bow shoots through ServerBowShoot)
	if (S == EAtkStyle::Slash && IsShooter(SelectedKind())) return;   // (a bow is never swung: no arrow, no reload and a shot's reach)
	const float C = S == EAtkStyle::Cast ? FMath::Min(FMath::Clamp(Charge, 0.f, 1.f), ServerCastChargeLimit()) : FMath::Clamp(Charge, 0.f, 1.f);   // (a cast never claims more charge than the server timed)
	StartAttack(S, Dir < 0 ? -1 : 1, C);
}

void AKnightCharacter::MulticastAttack_Implementation(uint8 Style, int8 Dir, float Charge)
{
	if (HasAuthority() || IsLocallyControlled()) return;   // (the server and the swinging player already swing)
	if (Style > static_cast<uint8>(EAtkStyle::Dash)) return;
	StartAttack(static_cast<EAtkStyle>(Style), Dir < 0 ? -1 : 1, Charge);
}

void AKnightCharacter::SendState()
{
	if (HasAuthority() || !IsLocallyControlled()) return;
	const uint8 F = (bSprinting ? 1 : 0) | (bCrouched ? 2 : 0) | (bBlockHeld ? 4 : 0) | (bStrafeMode ? 8 : 0);
	if (F == SentState) return;
	SentState = F;
	ServerState(F);
}

void AKnightCharacter::ServerState_Implementation(uint8 Flags)
{
	bSprinting = (Flags & 1) != 0;
	if (bSprinting) bCrouched = false;
	const bool bCrouch = (Flags & 2) != 0;
	if (bCrouch != bCrouched) { if (bCrouch) StartCrouch(); else StopCrouch(); }
	const bool bHold = (Flags & 4) != 0;
	if (bHold != bBlockHeld) { if (bHold) StartBlock(); else StopBlock(); }
	bStrafeMode = (Flags & 8) != 0;
}

void AKnightCharacter::ServerRoll_Implementation(FVector_NetQuantizeNormal Dir)
{
	if (bRolling || InClimbMove()) return;
	PendingRollDir = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
	RollCooldown = 0.f;                         // (the player's machine already checked; small timing differences must not refuse it)
	Stamina = FMath::Max(Stamina, 20.f);
	StartRoll();
	PendingRollDir = FVector::ZeroVector;
}

void AKnightCharacter::ServerSlide_Implementation(FVector_NetQuantizeNormal Dir, float Speed)
{
	if (bSliding || bRolling || bMounted || bClimbing || bSitting || InClimbMove()) return;
	BeginSlide(Dir, Speed);
}

void AKnightCharacter::ServerClimb_Implementation(bool bOn)
{
	// On the ladder the knight is moved by the player's machine; the server follows it instead of pulling it back
	if (bOn && bIsTroll) return;   // (trolls don't climb: the server never trusts a troll on a ladder)
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// (2026-11-29: only at a ladder. The server took any player's word that he was climbing, anywhere, and then his word for where he was;
	// now it looks the ladder up itself, with 4 m of slack for lag, and Tick ends the climb if he leaves its line)
	JeebTerrain::FLadder At;
	if (bOn && !LadderNear(GetActorLocation(), 400.f, At))
	{
		UE_LOG(LogTemp, Warning, TEXT("JEEBLADDER the server refused a climb with no ladder near %s"), *GetActorLocation().ToCompactString());
		return;
	}
	bClimbing = bOn;
	ClimbOffFor = 0.f;
	if (bOn)
	{
		ClimbPos = At.Pos; ClimbOut = At.Out; ClimbGround = At.Bottom; ClimbDeckTop = At.Top; ClimbLean = At.Lean;
		GetWorldTimerManager().ClearTimer(ClimbTrustTimer);
		Move->bIgnoreClientMovementErrorChecksAndCorrection = true;
		Move->bServerAcceptClientAuthoritativePosition = true;
	}
	else
	{
		// Keep trusting it until the knight has stood on solid ground for half a second (at most 10 s): stepping off the top,
		// walking about up there and jumping down are all still the player's machine's word
		TWeakObjectPtr<AKnightCharacter> Self(this);
		const double Since = FPlatformTime::Seconds();
		ClimbGroundedFor = 0.f;
		GetWorldTimerManager().SetTimer(ClimbTrustTimer, FTimerDelegate::CreateLambda([Self, Since]()
		{
			if (!Self.IsValid() || Self->bClimbing) return;
			UCharacterMovementComponent* M = Self->GetCharacterMovement();
			Self->ClimbGroundedFor = M->IsMovingOnGround() ? Self->ClimbGroundedFor + 0.25f : 0.f;
			if (Self->ClimbGroundedFor < 0.5f && FPlatformTime::Seconds() - Since < 10.0) return;
			M->bIgnoreClientMovementErrorChecksAndCorrection = false;
			M->bServerAcceptClientAuthoritativePosition = false;
			Self->GetWorldTimerManager().ClearTimer(Self->ClimbTrustTimer);
		}), 0.25f, true);
	}
	if (bOn) { bCrouched = false; bBlocking = false; bAttacking = false; }
}

void AKnightCharacter::OnRep_MoveFlags()
{
	if (HasAuthority() || IsLocallyControlled()) return;
	bClimbing = (RepMoveFlags & 16) != 0;
	// another player's knight: copy the stance so it is drawn the same way
	bCrouched = (RepMoveFlags & 1) != 0;
	bBlocking = (RepMoveFlags & 2) != 0;
	const bool bRoll = (RepMoveFlags & 4) != 0, bSlide = (RepMoveFlags & 8) != 0;
	if (bRoll && !bRolling) { bRolling = true; RollT = 0.f; RollDir = GetActorForwardVector().GetSafeNormal2D(); }
	if (bSlide && !bSliding) { bSliding = true; SlideT = 0.f; SlideSpeed = 800.f; SlideDir = GetActorForwardVector().GetSafeNormal2D(); }
	else if (!bSlide) bSliding = false;
	// (a tool at work: others see the swing, and the shield on his back)
	const bool bTool = (RepMoveFlags & 32) != 0;
	if (bTool && !bSwinging) SwingTime = 0.f;
	bSwinging = bTool;
	bSideways = (RepMoveFlags & 64) != 0;
	SwingPeriod = bSideways ? 1.25f : 1.f;
	bFishing = (RepMoveFlags & 128) != 0;
}

// The server says we fell: wake up on Oak Hill's plaza here too
void AKnightCharacter::ClientDied_Implementation(FVector_NetQuantize Wake, float Yaw)
{
	if (bMounted && !HasAuthority()) ApplyMount(false);   // (the server already put us down; RideHorse follows)
	if (bClimbing) ExitClimb(false, false);
	if (bSitting) StandUp();
	if (EmoteId) StopEmote(TEXT("died"));
	EndGathering();
	CloseLoot();
	bAttacking = false; bCharging = false; bBlocking = false; bBlockHeld = false; bAimHeld = false; bRolling = false; bSliding = false;
	SpeedUntil = -1.f; VigourUntil = -1.f; RadarUntil = -1.f;
	CrossReloadLeft = 0.f; bCrossQueued = false;
	if (Bow != EBow::None) SetBow(EBow::None);
	if (UKnightMovement* KM = KnightMove())   // (out of the water with full bars, as the server did: ForceDrop)
	{
		if (KM->InWater()) KM->SetMovementMode(MOVE_Falling);
		KM->ResetWater();
	}
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	SetActorLocation(Wake);
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
	if (AController* C = GetController()) C->SetControlRotation(FRotator(0.f, Yaw, 0.f));
	JeebMsg::Post(5.f, FColor::Red, TEXT("You fell. Everything you had is in a sack where you fell. You wake up in Oak Hill."));
}

// ---------------------------------------------------------------------------------------------------
// Fishing and trophy records (2026-11-26, Docs/FishingPlan.md). The server runs the cast (Pond.cpp); these carry what the
// player's own machine shows: the float going under, the fish on the line. The records live on the server (JeebRecords.h).
// ---------------------------------------------------------------------------------------------------
static AFishingSpot* SpotAt(UWorld* W, const FVector& At)
{
	for (TActorIterator<AFishingSpot> It(W); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), At) < 5.f) return *It;
	return nullptr;
}

void AKnightCharacter::FishBite(AFishingSpot* Spot)
{
	if (!Spot) return;
	if (IsLocallyControlled()) Spot->ShowBite();
	else ClientFishBite(Spot->GetActorLocation());
}

void AKnightCharacter::FishCaught(AFishingSpot* Spot, EItemType Item, float Size)
{
	if (!Spot) return;
	if (IsLocallyControlled()) Spot->ShowCatch(this, Item, Size);
	else ClientFishCatch(Spot->GetActorLocation(), static_cast<uint8>(Item), Size);
}

void AKnightCharacter::ClientFishBite_Implementation(FVector_NetQuantize At)
{
	if (AFishingSpot* S = SpotAt(GetWorld(), At)) S->ShowBite();
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("FishSizeDo")) || FCString::Strifind(FCommandLine::Get(), TEXT("FishCastDo=A"))) Inv(EInvOp::Reel);   // (the fish-size test clicks the moment the float goes under)
#endif
}

void AKnightCharacter::ClientFishCatch_Implementation(FVector_NetQuantize At, uint8 Item, float Size)
{
	if (Item > static_cast<uint8>(EItemType::Bass)) return;
	if (AFishingSpot* S = SpotAt(GetWorld(), At)) S->ShowCatch(this, static_cast<EItemType>(Item), Size);
}

void AKnightCharacter::AskRecords()
{
	RecordsAskedAt = GetWorld()->GetTimeSeconds();
	if (HasAuthority()) { FString Key, Name; JeebRecords::WhoIs(this, Key, Name); RecordsText = JeebRecords::Report(GetWorld(), Key); }
	else ServerAskRecords();
}

void AKnightCharacter::ServerAskRecords_Implementation()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastRecordsServe < 2.0) return;   // (at most one answer every 2 s per player)
	LastRecordsServe = Now;
	FString Key, Name;
	JeebRecords::WhoIs(this, Key, Name);
	ClientRecords(JeebRecords::Report(GetWorld(), Key));
}

void AKnightCharacter::ClientRecords_Implementation(const FString& Text)
{
	RecordsText = Text.Left(8000);
}
