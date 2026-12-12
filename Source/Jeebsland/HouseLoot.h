#pragma once

// House loot (2026-11-26, Docs/LootPlan.md): the chests, cupboards and crates already standing in the walk-in town houses
// (Content/Data/Interior_<PlotId>.csv) hold things to take: potions, arrows, ore, ingots (Content/Data/HouseLoot.csv).
//  - Built from the room lists in AHouseInterior::Build on the server and every client alike, so every machine knows the same
//    containers, their locks and their places with nothing replicated. Requests name a container by its world spot.
//  - Locked ones need the Lockpicking skill: a short pick (the server holds the timer), a chance that rises with level, and a failed
//    pick may be heard by a townsperson nearby (the container is barred to you for a while; stealth-sensing NPCs in range are alerted).
//    Higher locks hold better loot.
//  - The server decides everything (EInvOp::BoxSearch / BoxPick, AKnightCharacter::FinishBoxPick): reach, level, rate, emptiness.
//    A container emptied by anyone refills after [Loot] LootRefillSeconds (per container: one shared world).

#include "CoreMinimal.h"

class AHouseInterior;
class AKnightCharacter;

namespace JeebHouseLoot
{
	enum class EBoxKind : uint8 { Chest, Cupboard, Crate };

	// (2026-12-11) the one loot chest model everywhere: the community Ironbound Treasure Chest (110 x 75 x 90 cm, origin at the middle of its foot),
	// drawn at 0.8 so it stands about as big as the old chests did (95 x 77 x 55). Houses, caves, the Deeps, the Delve and the outposts use these.
	inline const TCHAR* LootChestMesh() { return TEXT("/Game/Community/TreasureChest/SM_TreasureChest.SM_TreasureChest"); }
	constexpr float LootChestScale = 0.8f;
	inline FTransform LootChestXf(const FTransform& Xf) { return FTransform(Xf.GetRotation(), Xf.GetLocation(), Xf.GetScale3D() * LootChestScale); }

	struct FLootBox
	{
		TWeakObjectPtr<AActor> House;     // (its house; or the Deeps, DeepCaves.h, 2026-11-28)
		FString Key;                       // "<PlotId>#<n>": its house and its number among that house's containers
		FVector At = FVector::ZeroVector;  // its foot in the world (the request names it by this)
		FVector Top = FVector::ZeroVector; // where the E prompt hangs
		FVector Stand = FVector::ZeroVector; // a spot in the room in front of it (tests)
		EBoxKind Kind = EBoxKind::Chest;
		int32 Lock = 0;                    // Lockpicking level needed; 0 = not locked
		int32 Tier = 0;                    // loot tier (HouseLoot.csv)
		float RefillSecs = 0.f;            // (2026-12-09, outposts) its own refill time; 0: [Loot] LootRefillSeconds
		bool bSpoils = false;              // (outposts) a garrison's hoard, not a townsman's things: taking it is no theft (no guard takes it back)
		// (server)
		double RefillAt = -1.0;            // world time it is full again; before then it is empty
		TMap<TWeakObjectPtr<AKnightCharacter>, double> BarredUntil;
	};

	// Whether a room-list mesh is a container, and which kind
	bool IsContainerMesh(const FString& Mesh, EBoxKind& OutKind);
	// AHouseInterior::Build: one container (Nth of its house), its world transform, and the room's middle in the world
	void AddBox(AActor* House, const FString& PlotId, int32 N, EBoxKind Kind, const FTransform& Xf, const FVector& RoomMid, float FloorWorldZ, int32 LockOverride = -1, int32 TierOverride = -1, float RefillSecs = 0.f);   // (LockOverride >= 0: that lock, 0 open, instead of the hash's; TierOverride >= 0: that loot tier whatever the lock, with its own refill time: an outpost's hoard, Outposts.h)
	void RemoveHouse(const AActor* House);
	// The container this knight can use now (nearest in reach, roughly in front of him), or null
	FLootBox* InReach(const AActor* Knight);
	FLootBox* FindAt(const UWorld* World, const FVector& At);
	const TCHAR* KindName(EBoxKind K);
	int32 NumBoxes(const UWorld* World);

	// (server) the requests
	void Search(AKnightCharacter* K, const FVector& At);
	void StartPick(AKnightCharacter* K, const FVector& At);

	// (test builds) the online test: -LootNetTest on the server, -LootNetA / -LootNetB on the two players (Tools/loot_net.sh)
	void TestTick(AHouseInterior* House, float Dt);
}
