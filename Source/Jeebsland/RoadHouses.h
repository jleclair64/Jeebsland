#pragma once

#include "CoreMinimal.h"

// Roadside houses (2026-11-28, agent roadhouses; owner: "add some wizard houses and knight houses with the straw ceiling along the road
// sporadically between Oak Hill and Silver Point ... 5-8 each with an NPC just to fill in space a little", and the same with straw Oak Hill
// houses and troll houses on the road between Oak Hill and Steele Creek).
//  - Two roads: the Silver road (Oak Hill's north road and the open road on to the mountain's foot; never on the mountain itself) and the
//    Steele road (Steele Creek's long road north to the fork by Oak Hill; never inside the troll town's box).
//  - Up to 7 of each kind per road, walked from the Oak Hill end with a fixed seed: wizard houses lean to the Silver Point end, troll houses to
//    the Steele Creek end, Oak Hill (thatched) houses to the Oak Hill end. Each sits set back beside the road, its door facing it, on its own
//    level pad (JeebTerrain::BuildingPads: the walls and 7 m round the back and sides, level, blending into the land), off the water, the
//    roads, the towns and the mountain. Pure functions of the fixed world, so every machine has the same houses (log JEEBROADHOUSE hash).
//  - AOpenWorld::BuildHouses draws them and their collision; AOakForest leaves out trees on them; each has one person (Townsfolk.csv, Town
//    "Silver Road" or "Steele Road", Place "wizard N" / "knight N" / "troll N" / "oakhill N").
namespace JeebTerrain { struct FBuildingPad; }
namespace JeebRoad
{
	enum EKind : uint8 { Wizard, Knight, Troll, OakHill };
	struct FHouse
	{
		FString Id;                                   // "SR3" (the Silver road's third), "SC5"
		int32 Road = 0;                               // 0 the Silver road, 1 the Steele road
		EKind Kind = Knight;
		int32 KindNum = 0;                            // 1.. among its kind on its road ("wizard 2")
		const TCHAR* Model = nullptr;                 // JeebOakHill::Models() row
		const TCHAR* Mesh = nullptr;                  // its static mesh's package path (its solid: + "_Col")
		float Scale = 1.f;
		FVector2D Centre = FVector2D::ZeroVector;     // the model's origin (game cm)
		float Yaw = 0.f, DoorYaw = 0.f;
		FVector2D WallLo = FVector2D::ZeroVector, WallHi = FVector2D::ZeroVector;   // the walls' box in the model's frame (cm, scaled)
		float Level = 0.f;                            // its pad's level (the house stands on it)
		float Reach = 0.f;
	};
	// Works them out (KnightGameState, after the mountain); until then there are none and no pads
	void Prepare();
	bool Ready();
	// (2026-12-09) other buildings' pads joined to the houses' (the outposts, Outposts.h): on the ground with them; an empty list takes them off
	void SetExtraPads(const TArray<JeebTerrain::FBuildingPad>& Pads, const FBox2D& Box);
	const TArray<FHouse>& Houses();
	const FHouse* Find(int32 Road, EKind Kind, int32 Num);
	// Signed distance (cm) to a house's walls (negative inside)
	float WallSD(const FHouse& H, float X, float Y);
	bool OnBuilding(float X, float Y, float MarginM = 0.f);
	// A spot Out cm in front of its door, and the way out of it
	FVector2D DoorSpot(const FHouse& H, float Out, float* OutYaw = nullptr);
}
