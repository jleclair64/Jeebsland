#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Waterfalls.generated.h"

class UProceduralMeshComponent;
class ULocalFogVolumeComponent;
class UMaterialInstanceDynamic;
class UDecalComponent;

// Waterfalls (2026-12-08, agent lights; the owner's nature list: "one or two waterfalls where the terrain drops"; Roadmap: "Head of the
// river: a waterfall"). The rivers lie level, so a fall can only be where high ground stands over a river: walking each river in 2 m
// steps, every spot where its middle turns from under high ground to open water is a candidate, and the ground behind it gives the drop
// and how steep it is. Only where a river runs IN under a hill (walking upstream), so the face stands open over the water: where one
// comes OUT, a rock dome covers the mouth (drawn, but neither in the terrain's heights nor solid) and the first try ran inside it. The
// best (drop x steepness; at least 6 m, rising at least 0.7 m a metre; up to two, 150 m apart) get a fall. Today one qualifies: on the
// main river where it runs in under the mountainside east of Silver Point (82081, 44974).
//
// The set piece (2026-12-08, agent lights; four rounds of tuning a noise curtain fitted to the bare face failed at 20 m: a striped
// panel, and borrowed boulders at the cleft read as piled helmets). A sculpted rock outcrop with a real channel, made once in Blender
// (Tools/fall_rock.py) from the drawn ground round the fall (measured by a run with -FallSite) and kept in Content/Data
// (FallRock<i>.bin, FallPiece<i>.csv): the rock hugs the drawn cliff (about half a metre proud, sinking under it at its edges) and is
// chiselled into flat faces and strata, painted with the ground's own M_Ground stone, so it runs on into the cliff without a seam. The
// water follows it: a spring from a cleft high on the slope, a narrowing chute with one step, a lip that throws a 6 m fall into a basin
// on a jutting ledge, and two strands of unequal width from notches in the ledge's rim into the pool; foam, spray and a soft mist where
// each lands. M_Waterfall (Tools/water_material.py): see-through, unlit (lit by the light of the hour), streaks that speed up as the
// water falls, Pixel Animation and Responsive AA so TSR does not smear it. Visual only, no collision (rock that only clients drew would
// fight the server's movement): clients build it, never a dedicated server; the same on every machine (fixed data, the terrain's own
// heights and meshes). If the ground under it changes, the game logs a JEEBFALL warning and the rock must be made again.
// The same actor lays the rivers' and lake's wet bank band (JeebWaterLook::BuildShore).
// Live: jeeb.Fall.Show (0 hides), jeeb.Fall.Bright, jeeb.Fall.Mist. Log JEEBFALL (every candidate and the set piece).
UCLASS()
class AWaterfalls : public AActor
{
	GENERATED_BODY()
public:
	AWaterfalls();
	virtual void Tick(float DeltaSeconds) override;
	// (for test pictures) the chosen falls' feet and spring mouths, in order, and the way each runs (downstream)
	static TArray<FVector> Feet, Lips;
	static TArray<FVector2D> Downs;
protected:
	virtual void BeginPlay() override;
private:
	void Build();
	UPROPERTY() TArray<UProceduralMeshComponent*> Meshes;
	UPROPERTY() TArray<UProceduralMeshComponent*> Rocks;
	UPROPERTY() TArray<ULocalFogVolumeComponent*> Mists;
	UPROPERTY() TArray<UDecalComponent*> Shore;
	UPROPERTY() TArray<UMaterialInstanceDynamic*> Mids;   // (one per height the water lands at: its churning foam is over the last 3.5 m)
	TArray<FVector> MistAt;
	int32 ShowNow = -1;
	float MistNow = -1.f;
};
