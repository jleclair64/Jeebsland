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
// Round 3 (2026-12-08, agent water: the ribbon fitted to the ground read as flat white panels with the rock cutting through): a set
// piece instead. The face is measured densely (the drawn ground every 25 cm, 5 m either side of the water) and the water comes out of a
// spring mouth in the cliff at the highest point from which it can fall free (where the face bulges out the curtain is pushed out to
// clear it, never into it), framed by a mouth of chiselled rocks (two cheeks, a lintel, a back wall in shade, a lip slab the water
// rolls over; M_Ground's own rock, so they match the cliff). The water is layered: the main curtain (bowed, widening as it falls), a
// thinner, faster veil in front of it, a side spill from a notch beside the mouth, a foam pool where it lands that streams away
// downstream, a ring of rising spray and a soft spray mist (a local fog volume, only within 250 m). M_Waterfall
// (Tools/water_material.py): see-through, unlit (lit by the light of the hour), streaks that speed up as the water falls (their texture
// coordinate is the time since the water left the lip, so they stretch like real falling water), ragged edges, Pixel Animation and
// Responsive AA so TSR does not smear it. Visual only, no collision (rock that only clients drew would fight the server's movement):
// clients build it, never a dedicated server; the same on every machine (fixed seeds, the terrain's own heights and meshes).
// The same actor lays the rivers' and lake's wet bank band (JeebWaterLook::BuildShore).
// Live: jeeb.Fall.Show (0 hides), jeeb.Fall.Bright, jeeb.Fall.Mist. Log JEEBFALL (every candidate, the face, the chosen spring height
// and how far the face pushed the curtain; -FallDump: the ground along every river every 20 m).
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
	UPROPERTY() TArray<class UInstancedStaticMeshComponent*> Boulders;   // (water round 2: the game's mossy boulder for the cheeks, ribs and pool stones)
	UPROPERTY() TArray<ULocalFogVolumeComponent*> Mists;
	UPROPERTY() TArray<UDecalComponent*> Shore;
	UPROPERTY() UMaterialInstanceDynamic* Mid = nullptr;
	int32 ShowNow = -1;
	float MistNow = -1.f;
};
