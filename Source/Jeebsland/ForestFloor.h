#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ForestFloor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// The forest floor (2026-12-07, agent lights; owner: "keep working to make the game more like Skyrim for the nature stuff"; Docs/Polish/
// Nature.md). Under the woods the ground was bare grass between the trunks; a Skyrim forest floor is layered, ferns first. No pack in the
// project holds a fern, so they are made (Tools/BuildFerns.ps1: a painted frond picture and arching frond cards, /Game/Ferns, M_Fern):
//   SM_FernA  a lady-fern clump (about 1.2 m across, 0.65 m tall), bright green, the commoner one;
//   SM_FernB  a shield fern (lower, broader, darker), deeper in the shade and in its own patches.
// Where: under every tree's canopy (JeebCanopy: the forest round Oak Hill, the wilds, Steele Creek's woods, the old square's woods), in
// beds that come and go by two noises at unrelated sizes (dense in the beds, a few scattered elsewhere, none in the open), never in water
// or on its edge, on roads, on fill pieces, in Oak Hill's town box, Steele Creek's middle, a cave's rock frame, the stone circles or snow.
// Each 2.5 m cell draws its own numbers from its own seed (five tries each, every number drawn before any skip), so every client sees the
// same ferns and a change in one cell never moves another. Visual only: clients build it, never a dedicated server; no collision, no
// shadows (they stand in the trees' shade).
// Live: jeeb.Floor.Density (0 none, 1 as placed; rebuilds), jeeb.Floor.Reach (draw distance x 40 m), jeeb.Floor.FernTint / FernTintB
// (each kind's colour, "r g b"), jeeb.Floor.Shadows. Log JEEBFLOOR (counts, time; and test spots under -JeebShot).
//
// (2026-12-08, agent forest: "make it look AAA and more natural") Two more layers:
//  - the litter: a thin skin laid on the drawn ground wherever the canopy reaches (its own 2 m grid, on the ground mesh's own triangles,
//    3 cm up), in /Game/ForestFloor/M_ForestLitter (Tools/build_forest_litter.py): the Spruce Forest pack's forest-floor photo, needles
//    under conifers, warm leaves under broadleaves, moss patches, a ragged edge that follows the canopy. Built in 64 m pieces round the
//    camera as it moves (a few ms each), dropped again behind it. Live: jeeb.Floor.Litter, LitterReach, LitterNeedle, LitterLeaf, LitterLook.
//  - small mossy stones half sunk in the floor, in little clusters (no collision: ankle height). jeeb.Floor.Stones (rebuilds).
UCLASS()
class AForestFloor : public AActor
{
	GENERATED_BODY()
public:
	AForestFloor();
	void Rebuild();
	void ApplyLook();
	void ApplyLitterLook();
	void ClearLitter();
	virtual void Tick(float DeltaSeconds) override;
protected:
	virtual void BeginPlay() override;
private:
	bool BuildLitterChunk(const FIntPoint& K);   // (false: nothing to lay there)
	UPROPERTY() TArray<UHierarchicalInstancedStaticMeshComponent*> Sets;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> Mids;
	UPROPERTY() TMap<FIntPoint, UProceduralMeshComponent*> LitterChunks;
	UPROPERTY() UMaterialInstanceDynamic* LitterMid = nullptr;
	TSet<FIntPoint> LitterEmpty;
	TArray<int32> SetKind;
	bool bLitterWarned = false;
	double LitterMs = 0.0; int32 LitterBuilt = 0, LitterTris = 0;
};
